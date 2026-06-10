#include "libch/graph/dijkstra.h"

#include <algorithm>
#include <limits>
#include <queue>
#include <utility>
#include <vector>

namespace ch {

namespace {

using EdgeWeight = Graph::EdgeWeight;
using NodeId = Graph::NodeId;

constexpr EdgeWeight kInf = std::numeric_limits<EdgeWeight>::infinity();

DijkstraResult DijkstraImpl(const Graph& graph, NodeId source, NodeId target,
                             EdgeWeight max_weight) {
  const NodeId n = graph.num_nodes();

  // Distance to each node from source, initialized to INF
  std::vector<EdgeWeight> dist(n, kInf);
  // Predecessor node on shortest path
  std::vector<NodeId> prev(n, source);
  // Visited — tracks nodes whose shortest distance is finalized
  std::vector<bool> visited(n, false);

  dist[source] = 0;

  // Min-heap ordered by (distance, node)
  using DistPair = std::pair<EdgeWeight, NodeId>;
  std::priority_queue<DistPair, std::vector<DistPair>, std::greater<DistPair>> pq;
  pq.push({0.0f, source});

  std::vector<NodeId> order;
  order.reserve(n);

  while (!pq.empty()) {
    auto [d, u] = pq.top();
    pq.pop();

    if (visited[u]) continue;
    visited[u] = true;
    order.push_back(u);

    // Early termination: target found
    if (u == target) break;

    // No remaining node can be within the bound
    if (d > max_weight) break;

    for (const auto& edge : graph.edges(u)) {
      const NodeId v = edge.target;
      if (visited[v]) continue;

      const EdgeWeight nd = d + edge.weight;
      if (nd > max_weight) continue;

      if (nd < dist[v]) {
        dist[v] = nd;
        prev[v] = u;
        pq.push({nd, v});
      }
    }
  }

  DijkstraResult result;
  result.order = std::move(order);

  if (!visited[target]) {
    result.total_weight = kInf;
    return result;
  }

  // Reconstruct path by walking back from target to source
  std::vector<NodeId> path;
  for (NodeId u = target;; u = prev[u]) {
    path.push_back(u);
    if (u == source) break;
  }
  std::reverse(path.begin(), path.end());

  result.path = std::move(path);
  result.total_weight = dist[target];
  return result;
}

}  // anonymous namespace

DijkstraResult DijkstraShortestPath(const Graph& graph, NodeId source,
                                     NodeId target) {
  return DijkstraImpl(graph, source, target, kInf);
}

DijkstraResult DijkstraShortestPath(const Graph& graph, NodeId source,
                                     NodeId target, EdgeWeight max_weight) {
  return DijkstraImpl(graph, source, target, max_weight);
}

}  // namespace ch
