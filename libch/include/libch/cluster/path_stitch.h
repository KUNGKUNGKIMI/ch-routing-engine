#ifndef LIBCH_CLUSTER_PATH_STITCH_H_
#define LIBCH_CLUSTER_PATH_STITCH_H_

#include "libch/cluster/partition.h"
#include "libch/graph/graph.h"

#include <cstdint>
#include <limits>
#include <vector>

namespace ch {

// ── Path segment ─────────────────────────────────────────────────────────────
//
// A contiguous path within a single partition expressed in global node IDs.
struct PathSegment {
  PartitionId              partition_id;
  std::vector<Graph::NodeId> global_path;   // path nodes in global IDs
  Graph::EdgeWeight          weight = 0.0f;
};

// ── Cross-partition edge ─────────────────────────────────────────────────────
//
// An edge whose endpoints lie in different partitions.
struct CrossPartitionEdge {
  Graph::NodeId     from_global;
  Graph::NodeId     to_global;
  Graph::EdgeWeight weight = 0.0f;
};

// ── Stitching result ─────────────────────────────────────────────────────────
struct StitchedPath {
  std::vector<Graph::NodeId> global_path;
  Graph::EdgeWeight          total_weight =
      std::numeric_limits<Graph::EdgeWeight>::infinity();
};

// Stitch path segments from multiple partitions into a single coherent global
// path by inserting cross-partition border edges between consecutive segments.
//
// segments[0] ... segments[N-1]  — one path per partition
// border_edges[0] ... border_edges[N-2] — edges that connect the partitions
//
// Every border edge is validated:
//   last node of segments[i]   == border_edges[i].from_global
//   first node of segments[i+1] == border_edges[i].to_global
//
// On violation the result is empty with INF weight.
StitchedPath StitchSegments(
    const std::vector<PathSegment>& segments,
    const std::vector<CrossPartitionEdge>& border_edges);

}  // namespace ch

#endif  // LIBCH_CLUSTER_PATH_STITCH_H_
