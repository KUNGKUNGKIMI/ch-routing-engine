#include "libch/cch/cch.h"
#include "libch/ch/contraction.h"

#include <algorithm>
#include <chrono>
#include <limits>
#include <unordered_map>
#include <utility>

namespace ch {

// =============================================================================
//  BuildTopology — Phase 1: weight-independent contraction
// =============================================================================
void CCH::BuildTopology(const Graph& graph,
                        const std::vector<NodeId>& order) {
  base_graph_ = graph;
  order_ = order;
  weights_customized_ = false;
  weights_dirty_ = false;

  const NodeId N = graph.num_nodes();
  rank_.assign(N, N);
  for (size_t i = 0; i < order.size(); ++i) {
    rank_[order[i]] = static_cast<NodeId>(i);
  }

  auto result = ContractInOrder(graph, order);
  shortcuts_ = std::move(result.shortcuts);
  contracted_graph_ = std::move(result.contracted_graph);

  // Initialise shortcut weights from topology weights
  shortcut_weights_.resize(shortcuts_.size());
  for (size_t i = 0; i < shortcuts_.size(); ++i) {
    shortcut_weights_[i] = shortcuts_[i].weight;
  }

  // Precompute via-rank order: indices sorted by via rank ascending.
  // Shortcuts with lower via rank are processed first so that their weights
  // are available when processing shortcuts with higher via rank (which may
  // depend on lower-via shortcut edges).
  via_rank_order_.resize(shortcuts_.size());
  for (size_t i = 0; i < shortcuts_.size(); ++i) via_rank_order_[i] = i;
  std::sort(via_rank_order_.begin(), via_rank_order_.end(), [&](size_t a, size_t b) {
    return rank_[shortcuts_[a].via] < rank_[shortcuts_[b].via];
  });

  topology_built_ = true;
}

// =============================================================================
//  CustomizeWeights — Phase 2: rebuild contracted graph from scratch
// =============================================================================
void CCH::CustomizeWeights(const std::vector<EdgeWeight>& new_weights) {
  using NodeId = Graph::NodeId;
  using EdgeWeight = Graph::EdgeWeight;

  if (!topology_built_) return;

  for (NodeId u = 0; u < base_graph_.num_nodes(); ++u) {
    for (const auto& e : base_graph_.edges(u)) {
      base_graph_.UpdateEdgeWeight(e.id, new_weights[e.id]);
    }
  }

  // Build fresh edge_map from base edges with new weights
  auto make_key = [](NodeId u, NodeId w) -> uint64_t {
    return (static_cast<uint64_t>(u) << 32) | static_cast<uint64_t>(w);
  };
  edge_map_.clear();
  for (NodeId u = 0; u < base_graph_.num_nodes(); ++u) {
    for (const auto& e : base_graph_.edges(u)) {
      edge_map_[make_key(u, e.target)] = e.weight;
    }
  }

  // Process shortcuts in ascending via-rank order.
  // Shortcut (u,w,via=v) depends on edges u->v and v->w.
  // If those edges are themselves shortcuts via x, rank[x] < rank[v], so
  // they have been processed already.
  for (size_t idx : via_rank_order_) {
    const auto& sc = shortcuts_[idx];
    uint64_t k_uv = make_key(sc.from, sc.via);
    uint64_t k_vw = make_key(sc.via, sc.to);

    auto it_uv = edge_map_.find(k_uv);
    auto it_vw = edge_map_.find(k_vw);
    if (it_uv == edge_map_.end() || it_vw == edge_map_.end()) {
      continue;
    }

    EdgeWeight new_w = it_uv->second + it_vw->second;

    uint64_t k_uw = make_key(sc.from, sc.to);
    auto it_uw = edge_map_.find(k_uw);
    if (it_uw == edge_map_.end() || new_w < it_uw->second) {
      edge_map_[k_uw] = new_w;
    }

    shortcut_weights_[idx] = new_w;
  }

  // Build new contracted graph from the merged edge_map
  std::vector<Graph::DirectedEdge> all_dedges;
  all_dedges.reserve(edge_map_.size());
  for (const auto& [key, w] : edge_map_) {
    NodeId from = static_cast<NodeId>(key >> 32);
    NodeId to   = static_cast<NodeId>(key & 0xFFFFFFFF);
    all_dedges.push_back({from, to, w});
  }
  contracted_graph_.BuildFromEdgeList(all_dedges);

  weights_customized_ = true;
  weights_dirty_ = false;
}

// =============================================================================
//  CustomizeWeightsLinear — O(|shortcuts|) weight propagation, lazy graph
// =============================================================================
//
// Algorithm:
//   1. Update base graph edge weights
//   2. Build fresh edge_map from base edges (O(|edges|))
//   3. Process shortcuts in ascending via-rank order, updating edge_map and
//      shortcut_weights_ (O(|shortcuts|))
//   4. Set dirty flag — graph is rebuilt lazily on first Query
//
void CCH::CustomizeWeightsLinear(const std::vector<EdgeWeight>& new_weights) {
  if (!topology_built_) return;

  auto start = std::chrono::steady_clock::now();

  // 1. Update base graph edge weights
  for (NodeId u = 0; u < base_graph_.num_nodes(); ++u) {
    for (const auto& e : base_graph_.edges(u)) {
      base_graph_.UpdateEdgeWeight(e.id, new_weights[e.id]);
    }
  }

  // 2. Build fresh edge_map from base edges
  auto make_key = [](NodeId u, NodeId w) -> uint64_t {
    return (static_cast<uint64_t>(u) << 32) | static_cast<uint64_t>(w);
  };
  edge_map_.clear();
  for (NodeId u = 0; u < base_graph_.num_nodes(); ++u) {
    for (const auto& e : base_graph_.edges(u)) {
      edge_map_[make_key(u, e.target)] = e.weight;
    }
  }

  // 3. Process shortcuts in ascending via-rank order
  for (size_t idx : via_rank_order_) {
    const auto& sc = shortcuts_[idx];
    uint64_t k_uv = make_key(sc.from, sc.via);
    uint64_t k_vw = make_key(sc.via, sc.to);

    auto it_uv = edge_map_.find(k_uv);
    auto it_vw = edge_map_.find(k_vw);
    if (it_uv == edge_map_.end() || it_vw == edge_map_.end()) {
      continue;
    }

    EdgeWeight new_w = it_uv->second + it_vw->second;

    uint64_t k_uw = make_key(sc.from, sc.to);
    auto it_uw = edge_map_.find(k_uw);
    if (it_uw == edge_map_.end() || new_w < it_uw->second) {
      edge_map_[k_uw] = new_w;
    }

    shortcut_weights_[idx] = new_w;
  }

  weights_dirty_ = true;
  weights_customized_ = true;

  auto end = std::chrono::steady_clock::now();
  last_customization_ms_ =
      std::chrono::duration<double, std::milli>(end - start).count();
}

// =============================================================================
//  PartialCustomize — update specific base edges, re-run linear pass
// =============================================================================
//
// For each changed edge:
//   1. Update the base graph edge weight
//   2. Re-process all shortcuts via the linear propagation (O(|shortcuts|))
//
// This avoids building a full new_weights vector when only a few edges change.
//
void CCH::PartialCustomize(
    const std::vector<std::pair<EdgeId, EdgeWeight>>& edge_updates) {
  if (!topology_built_) return;

  auto start = std::chrono::steady_clock::now();

  // 1. Apply edge updates to base graph. Each undirected edge creates two
  //    directed arcs with distinct EdgeIds; update both directions.
  for (const auto& [eid, w] : edge_updates) {
    base_graph_.UpdateEdgeWeight(eid, w);

    NodeId tgt = base_graph_.target(eid);
    NodeId src = 0;
    bool found = false;
    for (NodeId u = 0; u < base_graph_.num_nodes() && !found; ++u) {
      for (const auto& e : base_graph_.edges(u)) {
        if (e.id == eid) {
          src = u;
          found = true;
          break;
        }
      }
    }

    for (const auto& e : base_graph_.edges(tgt)) {
      if (e.target == src) {
        base_graph_.UpdateEdgeWeight(e.id, w);
        break;
      }
    }
  }

  // 2. Build fresh edge_map from updated base edges
  auto make_key = [](NodeId u, NodeId w) -> uint64_t {
    return (static_cast<uint64_t>(u) << 32) | static_cast<uint64_t>(w);
  };
  edge_map_.clear();
  for (NodeId u = 0; u < base_graph_.num_nodes(); ++u) {
    for (const auto& e : base_graph_.edges(u)) {
      edge_map_[make_key(u, e.target)] = e.weight;
    }
  }

  // 3. Re-process all shortcuts in ascending via-rank order
  for (size_t idx : via_rank_order_) {
    const auto& sc = shortcuts_[idx];
    uint64_t k_uv = make_key(sc.from, sc.via);
    uint64_t k_vw = make_key(sc.via, sc.to);

    auto it_uv = edge_map_.find(k_uv);
    auto it_vw = edge_map_.find(k_vw);
    if (it_uv == edge_map_.end() || it_vw == edge_map_.end()) {
      continue;
    }

    EdgeWeight new_w = it_uv->second + it_vw->second;

    uint64_t k_uw = make_key(sc.from, sc.to);
    auto it_uw = edge_map_.find(k_uw);
    if (it_uw == edge_map_.end() || new_w < it_uw->second) {
      edge_map_[k_uw] = new_w;
    }

    shortcut_weights_[idx] = new_w;
  }

  weights_dirty_ = true;
  weights_customized_ = true;

  auto end = std::chrono::steady_clock::now();
  last_customization_ms_ =
      std::chrono::duration<double, std::milli>(end - start).count();
}

// =============================================================================
//  RebuildContractedGraph — (lazy) build CSR from base edges + shortcuts
// =============================================================================
//
// Takes the minimum weight for each directed edge (from,to) across:
//   - base graph edges (current weights from base_graph_)
//   - shortcuts (current weights from shortcut_weights_)
//
void CCH::RebuildContractedGraph() {
  auto make_key = [](NodeId u, NodeId w) -> uint64_t {
    return (static_cast<uint64_t>(u) << 32) | static_cast<uint64_t>(w);
  };

  // Build from base edges
  edge_map_.clear();
  for (NodeId u = 0; u < base_graph_.num_nodes(); ++u) {
    for (const auto& e : base_graph_.edges(u)) {
      edge_map_[make_key(u, e.target)] = e.weight;
    }
  }

  // Merge shortcut weights (take min where both exist)
  for (size_t i = 0; i < shortcuts_.size(); ++i) {
    const auto& sc = shortcuts_[i];
    uint64_t key = make_key(sc.from, sc.to);
    EdgeWeight sc_w = shortcut_weights_[i];
    auto it = edge_map_.find(key);
    if (it == edge_map_.end() || sc_w < it->second) {
      edge_map_[key] = sc_w;
    }
  }

  // Build CSR
  std::vector<Graph::DirectedEdge> all_dedges;
  all_dedges.reserve(edge_map_.size());
  for (const auto& [key, w] : edge_map_) {
    NodeId from = static_cast<NodeId>(key >> 32);
    NodeId to   = static_cast<NodeId>(key & 0xFFFFFFFF);
    all_dedges.push_back({from, to, w});
  }
  contracted_graph_.BuildFromEdgeList(all_dedges);

  weights_dirty_ = false;
}

// =============================================================================
//  Query — standard CH query with lazy graph rebuild if needed
// =============================================================================
CHQueryResult CCH::Query(NodeId source, NodeId target) {
  if (!weights_customized_) {
    return {};
  }

  if (weights_dirty_) {
    RebuildContractedGraph();
  }

  return CHQuery(contracted_graph_, shortcuts_, source, target, rank_);
}

}  // namespace ch