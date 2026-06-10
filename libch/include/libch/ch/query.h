#ifndef LIBCH_CH_QUERY_H_
#define LIBCH_CH_QUERY_H_

#include "libch/ch/contraction.h"
#include "libch/graph/graph.h"

#include <cstdint>
#include <vector>

namespace ch {

// ── CH query result ─────────────────────────────────────────────────────────
struct CHQueryResult {
  std::vector<Graph::NodeId> path;            // full path (shortcuts expanded)
  Graph::EdgeWeight          total_weight;    // total path weight (INF if unreachable)
  uint64_t                   settled_forward; // nodes settled in forward search
  uint64_t                   settled_backward;// nodes settled in backward search
};

// Bidirectional CH query on a contracted graph.
//
// Runs forward search from source (only edges to higher-rank nodes) and
// backward search from target (only reverse edges to higher-rank nodes),
// finding the shortest path.
//
// The returned path has all shortcuts expanded into original edges.
//
// Parameters:
//   contracted_graph — graph with original edges + shortcuts merged in
//   shortcuts        — list of all shortcuts added during contraction
//   source           — source node ID
//   target           — target node ID
//   rank             — rank[v] = position of node v in contraction order
//
// Returns:
//   CHQueryResult with expanded path and total weight, or empty path +
//   INF weight if unreachable.
CHQueryResult CHQuery(const Graph& contracted_graph,
                      const std::vector<Shortcut>& shortcuts,
                      Graph::NodeId source, Graph::NodeId target,
                      const std::vector<Graph::NodeId>& rank);

}  // namespace ch

#endif  // LIBCH_CH_QUERY_H_
