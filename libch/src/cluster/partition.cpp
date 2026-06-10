#include "libch/cluster/partition.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <utility>
#include <vector>

namespace ch {

namespace {

// Compute bounding box from coordinates and return {min_x, max_x, min_y, max_y}.
// When all coordinates are identical, returns sentinel values that map all
// points to a single cell.
struct BoundingBox {
  double min_x, max_x, min_y, max_y;
};

BoundingBox ComputeBoundingBox(
    const std::vector<std::pair<double, double>>& coords) {
  if (coords.empty()) return {0, 0, 0, 0};

  double min_x = std::numeric_limits<double>::max();
  double max_x = std::numeric_limits<double>::lowest();
  double min_y = std::numeric_limits<double>::max();
  double max_y = std::numeric_limits<double>::lowest();

  for (const auto& [x, y] : coords) {
    min_x = std::min(min_x, x);
    max_x = std::max(max_x, x);
    min_y = std::min(min_y, y);
    max_y = std::max(max_y, y);
  }

  return {min_x, max_x, min_y, max_y};
}

// Normalize a coordinate value within [min, max] to [0, 1).
// When range is zero (all coords same), returns 0.5 so all points fall into
// the middle cell.
double Normalize(double val, double min_val, double max_val) {
  if (max_val <= min_val) return 0.5;
  return (val - min_val) / (max_val - min_val);
}

// Interleave the bits of two 16-bit values to produce a 32-bit z-order value.
// This is the core of the geohash / space-filling curve approach.
uint32_t InterleaveBits(uint32_t x, uint32_t y) {
  uint32_t z = 0;
  for (int i = 0; i < 16; ++i) {
    z |= ((x >> i) & 1) << (2 * i);
    z |= ((y >> i) & 1) << (2 * i + 1);
  }
  return z;
}

}  // anonymous namespace

PartitionResult PartitionGraph(
    const Graph& graph, int num_partitions,
    PartitionStrategy strategy,
    const std::vector<std::pair<double, double>>& coords) {

  PartitionResult result;
  const Graph::NodeId N = graph.num_nodes();

  if (N == 0 || coords.empty()) {
    return result;
  }

  if (num_partitions < 1) num_partitions = 1;

  result.node_partition.resize(N, 0);
  const int dim = static_cast<int>(
      std::ceil(std::sqrt(static_cast<double>(num_partitions))));
  const int num_cells = dim * dim;

  // Phase 1: Assign each node to a partition based on strategy.
  if (strategy == PartitionStrategy::Grid) {
    // Assign each node to its grid cell partition.
    const BoundingBox bb = ComputeBoundingBox(coords);

    for (Graph::NodeId i = 0; i < N; ++i) {
      const double nx = Normalize(coords[i].first, bb.min_x, bb.max_x);
      const double ny = Normalize(coords[i].second, bb.min_y, bb.max_y);

      int cell_x = std::min(dim - 1,
                            static_cast<int>(nx * dim));
      int cell_y = std::min(dim - 1,
                            static_cast<int>(ny * dim));

      int cell_id = cell_y * dim + cell_x;
      // Scale the cell id to the requested number of partitions
      // so locality is preserved.
      PartitionId pid = static_cast<PartitionId>(
          cell_id * num_partitions / num_cells);
      if (pid >= static_cast<PartitionId>(num_partitions)) {
        pid = static_cast<PartitionId>(num_partitions) - 1;
      }
      result.node_partition[i] = pid;
    }
  } else {
    // Geohash strategy: assign via space-filling curve order.
    const BoundingBox bb = ComputeBoundingBox(coords);
    // Use a finer grid for the geohash (256×256 = 65536 cells).
    constexpr int kGeohashDim = 256;

    // Compute geohash (z-order) for each node.
    std::vector<std::pair<uint32_t, Graph::NodeId>> zorder(N);
    for (Graph::NodeId i = 0; i < N; ++i) {
      const double nx = Normalize(coords[i].first, bb.min_x, bb.max_x);
      const double ny = Normalize(coords[i].second, bb.min_y, bb.max_y);

      uint32_t gx = std::min(255U,
                             static_cast<uint32_t>(nx * kGeohashDim));
      uint32_t gy = std::min(255U,
                             static_cast<uint32_t>(ny * kGeohashDim));

      uint32_t z = InterleaveBits(gx, gy);
      zorder[i] = {z, i};
    }

    // Sort by z-order to impose a spatial ordering.
    std::sort(zorder.begin(), zorder.end());

    // Assign partitions by dividing the sorted nodes evenly.
    for (Graph::NodeId sorted_idx = 0; sorted_idx < N; ++sorted_idx) {
      Graph::NodeId node = zorder[sorted_idx].second;
      PartitionId pid = static_cast<PartitionId>(
          sorted_idx * num_partitions / N);
      if (pid >= static_cast<PartitionId>(num_partitions)) {
        pid = static_cast<PartitionId>(num_partitions) - 1;
      }
      result.node_partition[node] = pid;
    }
  }

  // Phase 2: Identify border nodes.
  // A node is a border node if any of its directed arcs connects to a node
  // in a different partition.
  std::vector<bool> is_border(N, false);
  for (Graph::NodeId u = 0; u < N; ++u) {
    auto u_edges = graph.edges(u);
    PartitionId pu = result.node_partition[u];
    for (const auto& e : u_edges) {
      if (result.node_partition[e.target] != pu) {
        is_border[u] = true;
        break;
      }
    }
  }
  for (Graph::NodeId u = 0; u < N; ++u) {
    if (is_border[u]) {
      result.border_nodes.push_back(u);
    }
  }

  // Phase 3: Build sub-graphs for each partition.
  // Collect global node IDs per partition.
  std::vector<std::vector<Graph::NodeId>> partition_nodes(num_partitions);
  for (Graph::NodeId i = 0; i < N; ++i) {
    PartitionId pid = result.node_partition[i];
    partition_nodes[pid].push_back(i);
  }

  result.partitions.resize(num_partitions);
  for (int p = 0; p < num_partitions; ++p) {
    const auto& nodes = partition_nodes[p];
    if (nodes.empty()) continue;

    // Build local ID mapping: global node id → local node id.
    std::map<Graph::NodeId, Graph::NodeId> global_to_local;
    for (size_t local = 0; local < nodes.size(); ++local) {
      global_to_local[nodes[local]] = static_cast<Graph::NodeId>(local);
    }

    // Collect edges internal to this partition.
    // Use u < e.target to add each undirected edge only once (the Graph
    // stores undirected edges as two directed arcs; BuildFromEdgeList
    // would reject the duplicate).
    std::vector<Graph::Edge> internal_edges;
    for (Graph::NodeId u : nodes) {
      auto u_edges = graph.edges(u);
      for (const auto& e : u_edges) {
        if (u < e.target &&
            result.node_partition[e.target] == static_cast<PartitionId>(p)) {
          internal_edges.push_back({
            global_to_local[u],
            global_to_local[e.target],
            e.weight
          });
        }
      }
    }

    if (!internal_edges.empty()) {
      result.partitions[p].BuildFromEdgeList(internal_edges);
    }
  }

  return result;
}

}  // namespace ch
