#include "libch/ch/contraction.h"
#include "libch/ch/witness_search.h"

#include <algorithm>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ch {

ContractionResult ContractInOrder(const Graph& graph,
                                  const std::vector<Graph::NodeId>& order) {
  using NodeId = Graph::NodeId;
  using EdgeWeight = Graph::EdgeWeight;

  const NodeId N = graph.num_nodes();
  ContractionResult result;

  if (N == 0 || order.empty()) {
    result.contracted_graph = graph;
    return result;
  }

  // ── Build rank from order ──────────────────────────────────────────────
  // Nodes not in order get rank = N (sentinel larger than any actual rank).
  std::vector<NodeId> rank(N, N);
  for (size_t i = 0; i < order.size(); ++i) {
    rank[order[i]] = static_cast<NodeId>(i);
  }

  // ── Build incoming + outgoing adjacency + witness graph ───────────────
  // incoming[v] = list of (u, weight) where u→v exists.
  // outgoing[v] = list of (w, weight) where v→w exists.
  // Both are dynamic: shortcuts added during contraction are inserted into
  // both structures so subsequent iterations see them.
  //
  // The witness_graph is built from edge_map and updated whenever a
  // shortcut is added, so the witness search sees all edges.
  std::vector<std::vector<std::pair<NodeId, EdgeWeight>>> incoming(N);
  std::vector<std::vector<std::pair<NodeId, EdgeWeight>>> outgoing(N);
  for (NodeId u = 0; u < N; ++u) {
    for (const auto& e : graph.edges(u)) {
      incoming[e.target].emplace_back(u, e.weight);
      outgoing[u].emplace_back(e.target, e.weight);
    }
  }

  // Build a quick weight lookup for original edges: flat map keyed by
  // (from << 32 | to). Since NodeId is uint32_t, we pack into uint64_t.
  // This avoids O(deg(u)) linear scans per pair.
  auto make_key = [](NodeId u, NodeId w) -> uint64_t {
    return (static_cast<uint64_t>(u) << 32) | static_cast<uint64_t>(w);
  };

  // We'll maintain a dynamic adjacency set that includes original edges
  // plus shortcuts added during contraction. This way subsequent iterations
  // can see previously added shortcuts.
  // key = (from << 32 | to), value = weight. We keep the minimum weight.
  struct EdgeInfo {
    EdgeWeight weight;
    bool       is_original;
  };
  std::unordered_map<uint64_t, EdgeInfo> edge_map;
  edge_map.reserve(graph.num_edges() + 128);

  for (NodeId u = 0; u < N; ++u) {
    for (const auto& e : graph.edges(u)) {
      uint64_t k = make_key(u, e.target);
      auto it = edge_map.find(k);
      if (it == edge_map.end() || e.weight < it->second.weight) {
        edge_map[k] = {e.weight, true};
      }
    }
  }

  // Witness graph: original edges + shortcuts added during contraction.
  std::vector<Graph::DirectedEdge> witness_dedges;
  witness_dedges.reserve(edge_map.size());
  for (const auto& [key, info] : edge_map) {
    NodeId from = static_cast<NodeId>(key >> 32);
    NodeId to   = static_cast<NodeId>(key & 0xFFFFFFFF);
    witness_dedges.push_back({from, to, info.weight});
  }
  Graph witness_graph;
  witness_graph.BuildFromEdgeList(witness_dedges);

  // ── Contraction loop ───────────────────────────────────────────────────
  // Process nodes in order (lowest rank = 0 first).
  for (NodeId v : order) {
    if (v >= N) continue;  // safety: skip invalid node IDs

    const auto& inc = incoming[v];  // (u, uv_weight)
    if (inc.empty()) continue;

    // Gather outgoing neighbors of v filtered by higher rank.
    // Uses the dynamic outgoing[] that includes previously-added shortcuts.
    std::vector<std::pair<NodeId, EdgeWeight>> out;
    for (const auto& [w, wgt] : outgoing[v]) {
      if (rank[w] > rank[v]) {
        out.emplace_back(w, wgt);
      }
    }
    if (out.empty()) continue;

    // For each incoming (u) with higher rank and each outgoing (w) with
    // higher rank, check if a shortcut is needed.
    for (const auto& [u, uv_w] : inc) {
      if (rank[u] <= rank[v]) continue;

      for (const auto& [w, vw_w] : out) {
        if (u == w) continue;  // no self-loops

        const EdgeWeight shortcut_weight = uv_w + vw_w;

        // Check if a direct edge u→w already exists with adequate weight.
        const uint64_t key = make_key(u, w);
        auto it = edge_map.find(key);
        if (it != edge_map.end() && it->second.weight <= shortcut_weight) {
          continue;  // existing edge is good enough
        }

        // Run witness search including previously-added shortcuts.
        auto witness = FindWitness(witness_graph, u, w, v, shortcut_weight, rank);
        if (!witness.has_witness) {
          result.shortcuts.push_back({u, w, shortcut_weight, v});

          // Add the shortcut to the edge map so later iterations see it.
          uint64_t sk = make_key(u, w);
          auto sit = edge_map.find(sk);
          if (sit == edge_map.end() || shortcut_weight < sit->second.weight) {
            edge_map[sk] = {shortcut_weight, false};
          }

          // Make the shortcut visible in outgoing[u] and incoming[w].
          outgoing[u].emplace_back(w, shortcut_weight);
          incoming[w].emplace_back(u, shortcut_weight);

          // Rebuild from edge_map to avoid duplicate edges.
          witness_dedges.clear();
          for (const auto& [k, info] : edge_map) {
            NodeId f = static_cast<NodeId>(k >> 32);
            NodeId t = static_cast<NodeId>(k & 0xFFFFFFFF);
            witness_dedges.push_back({f, t, info.weight});
          }
          witness_graph.BuildFromEdgeList(witness_dedges);
        }
      }
    }
  }

  // ── Build contracted graph ─────────────────────────────────────────────
  // Collect all directed edges: original edges (from edge_map) + shortcuts.
  // We prefer original edges where they exist (same weight or better),
  // and add shortcut edges where original edges don't already cover them.
  //
  // Since BuildFromEdgeList(DirectedEdge) preserves directionality, we
  // just emit all unique directed edges with their minimum weight.
  std::vector<Graph::DirectedEdge> all_dedges;
  all_dedges.reserve(edge_map.size());

  for (const auto& [key, info] : edge_map) {
    NodeId from = static_cast<NodeId>(key >> 32);
    NodeId to   = static_cast<NodeId>(key & 0xFFFFFFFF);
    all_dedges.push_back({from, to, info.weight});
  }

  result.contracted_graph.BuildFromEdgeList(all_dedges);

  return result;
}

}  // namespace ch
