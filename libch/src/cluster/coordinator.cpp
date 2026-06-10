#include "libch/cluster/coordinator.h"
#include "libch/ch/node_ordering.h"
#include "libch/ch/query.h"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ch {

namespace {

constexpr Graph::EdgeWeight kInf =
    std::numeric_limits<Graph::EdgeWeight>::infinity();
constexpr Graph::NodeId kInvalid = static_cast<Graph::NodeId>(-1);

}  // anonymous namespace

// -----------------------------------------------------------------------------
// Construction
// -----------------------------------------------------------------------------
QueryCoordinator::QueryCoordinator(CoordinatorConfig config)
    : config_(std::move(config)) {
  const size_t num_partitions = config_.local_partitions.size();

  // Phase 1 — Build per-partition ID mappings from the node_partition array.
  std::vector<std::vector<Graph::NodeId>> partition_global_nodes(num_partitions);
  for (Graph::NodeId gid = 0;
       gid < static_cast<Graph::NodeId>(config_.node_partition.size());
       ++gid) {
    PartitionId pid = config_.node_partition[gid];
    if (pid < num_partitions) {
      partition_global_nodes[pid].push_back(gid);
    }
  }

  local_to_global_.resize(num_partitions);
  global_to_local_.resize(num_partitions);

  for (size_t p = 0; p < num_partitions; ++p) {
    local_to_global_[p] = partition_global_nodes[p];
    for (size_t local = 0; local < partition_global_nodes[p].size(); ++local) {
      global_to_local_[p][partition_global_nodes[p][local]] =
          static_cast<Graph::NodeId>(local);
    }
  }

  // Phase 2 — Contract each local partition.
  contracted_partitions_.resize(num_partitions);
  partition_shortcuts_.resize(num_partitions);
  partition_ranks_.resize(num_partitions);

  for (size_t p = 0; p < num_partitions; ++p) {
    if (config_.local_partitions[p].num_nodes() > 1) {
      auto order_result = ComputeNodeOrder(config_.local_partitions[p]);
      auto contract_result = ContractInOrder(
          config_.local_partitions[p], order_result.order);
      contracted_partitions_[p] = std::move(contract_result.contracted_graph);
      partition_shortcuts_[p] = std::move(contract_result.shortcuts);
      partition_ranks_[p] = std::move(order_result.rank);
    } else if (config_.local_partitions[p].num_nodes() == 1) {
      // Single-node partition: no contraction needed, store empty CH data.
      contracted_partitions_[p] = config_.local_partitions[p];
    }
  }

  // Phase 3 — Extract cross-partition edges from the original graph.
  for (Graph::NodeId u = 0; u < config_.original_graph.num_nodes(); ++u) {
    PartitionId pu = GetPartition(u);
    if (pu >= num_partitions) continue;
    auto u_edges = config_.original_graph.edges(u);
    for (const auto& e : u_edges) {
      PartitionId pv = GetPartition(e.target);
      if (pu != pv && pv < num_partitions) {
        cross_partition_edges_[u].push_back({e.target, e.weight});
      }
    }
  }
}

// -----------------------------------------------------------------------------
// Private helpers
// -----------------------------------------------------------------------------
PartitionId QueryCoordinator::GetPartition(Graph::NodeId node) const {
  if (node >= config_.node_partition.size()) {
    return static_cast<PartitionId>(-1);
  }
  return config_.node_partition[node];
}

std::vector<Graph::NodeId> QueryCoordinator::FindBorderNodes(
    PartitionId pid, Graph::NodeId /*near_node*/) const {
  std::vector<Graph::NodeId> result;
  for (auto bn : config_.border_nodes) {
    if (GetPartition(bn) == pid) {
      result.push_back(bn);
    }
  }
  return result;
}

Graph::NodeId QueryCoordinator::LocalToGlobal(
    PartitionId pid, Graph::NodeId local) const {
  if (pid >= local_to_global_.size() ||
      local >= local_to_global_[pid].size()) {
    return kInvalid;
  }
  return local_to_global_[pid][local];
}

Graph::NodeId QueryCoordinator::GlobalToLocal(
    PartitionId pid, Graph::NodeId global) const {
  if (pid >= global_to_local_.size()) return kInvalid;
  auto it = global_to_local_[pid].find(global);
  return it != global_to_local_[pid].end() ? it->second : kInvalid;
}

// -----------------------------------------------------------------------------
// Route — public query API
// -----------------------------------------------------------------------------
CoordinatorResult QueryCoordinator::Route(
    Graph::NodeId source, Graph::NodeId target) {
  CoordinatorResult result;
  result.total_weight = kInf;

  if (source >= config_.node_partition.size() ||
      target >= config_.node_partition.size()) {
    return result;
  }

  const size_t num_partitions = config_.local_partitions.size();
  PartitionId src_part = GetPartition(source);
  PartitionId tgt_part = GetPartition(target);

  if (src_part >= num_partitions || tgt_part >= num_partitions) {
    return result;
  }

  // ── Single-partition case ──────────────────────────────────────────────
  if (src_part == tgt_part) {
    if (source == target) {
      result.path = {source};
      result.total_weight = 0.0f;
      result.cross_partition = false;
      return result;
    }

    Graph::NodeId src_local = GlobalToLocal(src_part, source);
    Graph::NodeId tgt_local = GlobalToLocal(src_part, target);

    if (src_local == kInvalid || tgt_local == kInvalid) return result;
    if (contracted_partitions_[src_part].num_nodes() == 0) return result;

    auto ch_result = CHQuery(
        contracted_partitions_[src_part],
        partition_shortcuts_[src_part],
        src_local, tgt_local,
        partition_ranks_[src_part]);

    if (ch_result.total_weight >= kInf) return result;

    result.path.clear();
    result.path.reserve(ch_result.path.size());
    for (auto nid : ch_result.path) {
      result.path.push_back(LocalToGlobal(src_part, nid));
    }
    result.total_weight = ch_result.total_weight;
    result.cross_partition = false;
    return result;
  }

  // ── Cross-partition case ───────────────────────────────────────────────
  result.cross_partition = true;

  auto src_borders = FindBorderNodes(src_part, source);
  if (src_borders.empty()) return result;

  Graph::EdgeWeight best_total = kInf;
  std::vector<Graph::NodeId> best_path;
  Graph::NodeId src_local = GlobalToLocal(src_part, source);
  Graph::NodeId tgt_local = GlobalToLocal(tgt_part, target);
  if (src_local == kInvalid || tgt_local == kInvalid) return result;

  for (auto src_border_global : src_borders) {
    Graph::NodeId src_border_local = GlobalToLocal(src_part, src_border_global);
    if (src_border_local == kInvalid) continue;

    // Source partition: source → border
    auto src_ch = CHQuery(
        contracted_partitions_[src_part],
        partition_shortcuts_[src_part],
        src_local, src_border_local,
        partition_ranks_[src_part]);

    if (src_ch.total_weight >= kInf) continue;

    // Cross edges from this border node
    auto cross_it = cross_partition_edges_.find(src_border_global);
    if (cross_it == cross_partition_edges_.end()) continue;

    for (const auto& [tgt_border_global, cross_weight] : cross_it->second) {
      PartitionId border_part = GetPartition(tgt_border_global);
      if (border_part != tgt_part) continue;

      Graph::NodeId tgt_border_local =
          GlobalToLocal(tgt_part, tgt_border_global);
      if (tgt_border_local == kInvalid) continue;

      // Target partition: border → target
      auto tgt_ch = CHQuery(
          contracted_partitions_[tgt_part],
          partition_shortcuts_[tgt_part],
          tgt_border_local, tgt_local,
          partition_ranks_[tgt_part]);

      if (tgt_ch.total_weight >= kInf) continue;

      Graph::EdgeWeight total =
          src_ch.total_weight + cross_weight + tgt_ch.total_weight;

      if (total < best_total) {
        best_total = total;

        best_path.clear();
        // Source path: global IDs, omit duplicate border at end
        for (size_t i = 0; i + 1 < src_ch.path.size(); ++i) {
          best_path.push_back(LocalToGlobal(src_part, src_ch.path[i]));
        }
        // Cross edge
        best_path.push_back(src_border_global);
        best_path.push_back(tgt_border_global);
        // Target path: global IDs, skip first node (border, already added)
        for (size_t i = 1; i < tgt_ch.path.size(); ++i) {
          best_path.push_back(LocalToGlobal(tgt_part, tgt_ch.path[i]));
        }
      }
    }
  }

  if (best_total < kInf) {
    result.path = std::move(best_path);
    result.total_weight = best_total;
  }

  return result;
}

}  // namespace ch
