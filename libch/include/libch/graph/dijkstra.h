#ifndef LIBCH_GRAPH_DIJKSTRA_H_
#define LIBCH_GRAPH_DIJKSTRA_H_

#include "libch/graph/graph.h"

#include <limits>
#include <vector>

namespace ch {

// ── Dijkstra result ───────────────────────────────────────────────────────────
struct DijkstraResult {
  std::vector<Graph::NodeId> path;    // nodes from source to target
  Graph::EdgeWeight total_weight;     // INF if unreachable
  std::vector<Graph::NodeId> order;   // node visitation order (for debugging)
};

// Standard shortest path from source to target
DijkstraResult DijkstraShortestPath(const Graph& graph, Graph::NodeId source,
                                     Graph::NodeId target);

// Shortest path with maximum weight bound (search stops early)
DijkstraResult DijkstraShortestPath(const Graph& graph, Graph::NodeId source,
                                     Graph::NodeId target,
                                     Graph::EdgeWeight max_weight);

}  // namespace ch

#endif  // LIBCH_GRAPH_DIJKSTRA_H_
