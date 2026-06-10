#include "libch/ch/witness_search.h"

#include <limits>
#include <queue>
#include <utility>
#include <vector>

namespace ch {

namespace {

using EdgeWeight = Graph::EdgeWeight;
using NodeId = Graph::NodeId;

constexpr EdgeWeight kInf = std::numeric_limits<EdgeWeight>::infinity();

}  // namespace

WitnessResult FindWitness(const Graph& graph, NodeId u, NodeId w, NodeId via,
                          EdgeWeight max_weight,
                          const std::vector<NodeId>& rank,
                          int max_settled) {
  const NodeId n = graph.num_nodes();
  if (n == 0) return {false, 0.0f};

  std::vector<EdgeWeight> dist(n, kInf);
  std::vector<bool> visited(n, false);

  dist[u] = 0;

  using DistPair = std::pair<EdgeWeight, NodeId>;
  std::priority_queue<DistPair, std::vector<DistPair>, std::greater<DistPair>> pq;
  pq.push({0.0f, u});

  int num_settled = 0;

  while (!pq.empty()) {
    auto [d, cur] = pq.top();
    pq.pop();

    if (visited[cur]) continue;
    visited[cur] = true;
    ++num_settled;

    if (cur == w) {
      return {d <= max_weight, d};
    }

    if (d > max_weight) break;

    if (num_settled >= max_settled) break;

    for (const auto& edge : graph.edges(cur)) {
      const NodeId v = edge.target;

      if (v == via) continue;
      if (visited[v]) continue;

      // CH-consistent per-step constraint: each edge must go UP in rank
      // (matches CHQuery forward search at line 148).
      if (!rank.empty() && rank[v] <= rank[cur]) continue;

      const EdgeWeight nd = d + edge.weight;
      if (nd > max_weight) continue;

      if (nd < dist[v]) {
        dist[v] = nd;
        pq.push({nd, v});
      }
    }
  }

  return {false, 0.0f};
}

}  // namespace ch
