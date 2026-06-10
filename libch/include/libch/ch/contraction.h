#ifndef LIBCH_CH_CONTRACTION_H_
#define LIBCH_CH_CONTRACTION_H_

#include "libch/graph/graph.h"

#include <vector>

namespace ch {

// ── Shortcut metadata ─────────────────────────────────────────────────────
struct Shortcut {
  Graph::NodeId     from;
  Graph::NodeId     to;
  Graph::EdgeWeight weight;
  Graph::NodeId     via;   // the contracted node that this shortcut bypasses
};

// ── Contraction result ────────────────────────────────────────────────────
struct ContractionResult {
  std::vector<Shortcut> shortcuts;        // all added shortcuts
  Graph                 contracted_graph; // original graph + shortcuts merged
};

// Contract the graph following the given node order.
//
// For each node v (from lowest rank to highest):
//   1. Consider all pairs (u, w) where:
//      - u is an incoming neighbor of v with rank[u] > rank[v]
//      - w is an outgoing neighbor of v with rank[w] > rank[v]
//      - u != w
//   2. If no adequate direct edge u→w exists, run FindWitness.
//   3. If no witness is found, add shortcut (u, w, weight(u→v)+weight(v→w), via=v).
//
// After all nodes are contracted, the result contains all added shortcuts
// and the contracted graph (original + shortcut edges merged).
ContractionResult ContractInOrder(const Graph& graph,
                                  const std::vector<Graph::NodeId>& order);

}  // namespace ch

#endif  // LIBCH_CH_CONTRACTION_H_
