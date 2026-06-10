#ifndef LIBCH_CLUSTER_COORDINATOR_H_
#define LIBCH_CLUSTER_COORDINATOR_H_

#include "libch/ch/contraction.h"
#include "libch/cluster/partition.h"
#include "libch/graph/graph.h"

#include <cstdint>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>

namespace ch {

// ── Coordinator configuration ──────────────────────────────────────────────
struct CoordinatorConfig {
  // Network addresses for remote partitions (e.g. "host:port")
  std::vector<std::string> partition_addresses;

  // Sub-graphs for each locally-held partition, with local node IDs
  // (0 … N-1 per partition, from PartitionResult::partitions)
  std::vector<Graph> local_partitions;

  // Mapping: global node ID → partition ID (from PartitionResult::node_partition)
  std::vector<PartitionId> node_partition;

  // Global IDs of all border nodes (from PartitionResult::border_nodes)
  std::vector<Graph::NodeId> border_nodes;

  // Original full graph (used to extract cross-partition edges)
  Graph original_graph;
};

// ── Coordinator query result ───────────────────────────────────────────────
struct CoordinatorResult {
  std::vector<Graph::NodeId> path;        // stitched path using global node IDs
  Graph::EdgeWeight total_weight =
      std::numeric_limits<Graph::EdgeWeight>::infinity();
  bool cross_partition = false;
};

// ── Query coordinator ──────────────────────────────────────────────────────
//
// Coordinates shortest-path queries across a partitioned graph.
// For same-partition queries it forwards to the local CH engine.
// For cross-partition queries it finds border nodes, routes through the
// source partition to a border, crosses to the target partition, and
// routes to the destination.
class QueryCoordinator {
 public:
  explicit QueryCoordinator(CoordinatorConfig config);

  // Route a query from source to target (both in global node IDs).
  // Returns the best path found, which may cross partition boundaries.
  CoordinatorResult Route(Graph::NodeId source, Graph::NodeId target);

 private:
  // Determine which partition a global node belongs to.
  PartitionId GetPartition(Graph::NodeId node) const;

  // Find border nodes in a given partition, optionally preferring those
  // near the specified global node.
  std::vector<Graph::NodeId> FindBorderNodes(
      PartitionId pid, Graph::NodeId near_node) const;

  // Convert between local and global node IDs for a given partition.
  Graph::NodeId LocalToGlobal(PartitionId pid, Graph::NodeId local) const;
  Graph::NodeId GlobalToLocal(PartitionId pid, Graph::NodeId global) const;

  CoordinatorConfig config_;

  // Per-partition CH data (built from local_partitions during construction)
  std::vector<Graph> contracted_partitions_;
  std::vector<std::vector<Shortcut>> partition_shortcuts_;
  std::vector<std::vector<Graph::NodeId>> partition_ranks_;

  // Per-partition ID mappings.
  // local_to_global_[p][local_id] = global_id
  std::vector<std::vector<Graph::NodeId>> local_to_global_;
  // global_to_local_[p][global_id] = local_id
  std::vector<std::unordered_map<Graph::NodeId, Graph::NodeId>> global_to_local_;

  // Cross-partition edge catalog.
  // For each border global node, a list of (neighbor_global_id, weight) pairs
  // where the neighbor lies in a different partition.
  std::unordered_map<Graph::NodeId,
      std::vector<std::pair<Graph::NodeId, Graph::EdgeWeight>>>
      cross_partition_edges_;
};

}  // namespace ch

#endif  // LIBCH_CLUSTER_COORDINATOR_H_
