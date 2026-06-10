#include "libch/ch/node_ordering.h"
#include "libch/graph/graph.h"

#include <algorithm>
#include <queue>
#include <set>
#include <vector>

namespace ch {
namespace {

int ComputeImportance(Graph::NodeId v,
                      const std::vector<std::set<Graph::NodeId>>& adj,
                      const std::vector<bool>& contracted,
                      const std::vector<int>& depth) {
  std::vector<Graph::NodeId> unranked_neighbors;
  for (Graph::NodeId u : adj[v]) {
    if (!contracted[u]) {
      unranked_neighbors.push_back(u);
    }
  }

  int degree = static_cast<int>(unranked_neighbors.size());
  int existing_edges = 0;
  for (size_t i = 0; i < unranked_neighbors.size(); ++i) {
    Graph::NodeId u = unranked_neighbors[i];
    for (size_t j = i + 1; j < unranked_neighbors.size(); ++j) {
      Graph::NodeId w = unranked_neighbors[j];
      if (adj[u].count(w)) {
        ++existing_edges;
      }
    }
  }

  int total_pairs = degree * (degree - 1) / 2;
  int shortcuts = total_pairs - existing_edges;
  int edge_diff = shortcuts - degree;

  int contracted_neighbors = 0;
  for (Graph::NodeId u : adj[v]) {
    if (contracted[u]) ++contracted_neighbors;
  }

  return edge_diff + depth[v] + contracted_neighbors;
}

struct PQItem {
  int importance;
  Graph::NodeId node;
};

struct ComparePQItem {
  bool operator()(const PQItem& a, const PQItem& b) const {
    if (a.importance != b.importance) return a.importance > b.importance;
    return a.node > b.node;
  }
};

}  // namespace

OrderingResult ComputeNodeOrder(const Graph& graph) {
  Graph::NodeId N = graph.num_nodes();
  if (N == 0) return {};

  OrderingResult result;
  result.order.reserve(N);
  result.rank.assign(N, N);

  std::vector<std::set<Graph::NodeId>> adj(N);
  for (Graph::NodeId u = 0; u < N; ++u) {
    for (const auto& e : graph.edges(u)) {
      adj[u].insert(e.target);
    }
  }

  std::vector<bool> contracted(N, false);
  std::vector<int> depth(N, 0);
  std::vector<int> importance(N, 0);

  std::priority_queue<PQItem, std::vector<PQItem>, ComparePQItem> pq;

  for (Graph::NodeId v = 0; v < N; ++v) {
    importance[v] = ComputeImportance(v, adj, contracted, depth);
    pq.push({importance[v], v});
  }

  Graph::NodeId rank_counter = 0;
  while (!pq.empty()) {
    auto [imp, v] = pq.top();
    pq.pop();

    if (imp != importance[v]) {
      importance[v] = ComputeImportance(v, adj, contracted, depth);
      pq.push({importance[v], v});
      continue;
    }

    if (result.rank[v] != N) continue;

    result.rank[v] = rank_counter++;
    result.order.push_back(v);
    contracted[v] = true;

    for (Graph::NodeId u : adj[v]) {
      if (!contracted[u]) {
        depth[u] = std::max(depth[u], depth[v] + 1);
        importance[u] = ComputeImportance(u, adj, contracted, depth);
        pq.push({importance[u], u});
      }
    }
  }

  return result;
}

}  // namespace ch
