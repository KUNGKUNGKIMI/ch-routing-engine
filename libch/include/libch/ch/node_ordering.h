#ifndef LIBCH_CH_NODE_ORDERING_H_
#define LIBCH_CH_NODE_ORDERING_H_

#include "libch/graph/graph.h"

#include <vector>

namespace ch {

// Result of CH node ordering computation.
struct OrderingResult {
  // order[i] = node ID at position i (lower rank first)
  std::vector<Graph::NodeId> order;

  // rank[node] = position of node in order
  std::vector<Graph::NodeId> rank;
};

// Compute CH node ordering using the edge-difference heuristic.
//
// For each node the edge_difference approximates how many shortcuts would
// be added if the node were contracted. Combined with contraction depth
// and number of already-contracted neighbors, this forms a greedy importance
// metric that guides the ordering.
//
// The function does NOT create shortcuts or modify the graph — it only
// simulates edge differences to determine a good ordering.
//
// The result is deterministic: same graph always produces the same ordering.
OrderingResult ComputeNodeOrder(const Graph& graph);

}  // namespace ch

#endif  // LIBCH_CH_NODE_ORDERING_H_
