#ifndef LIBCH_CH_WITNESS_SEARCH_H_
#define LIBCH_CH_WITNESS_SEARCH_H_

#include "libch/graph/graph.h"

#include <cstdint>
#include <vector>

namespace ch {

// ── Witness result ────────────────────────────────────────────────────────────
struct WitnessResult {
  bool has_witness;           // true if a shorter alternative path exists
  Graph::EdgeWeight witness_weight;  // weight of the witness path (0 if no witness)
};

// Find witness path from u to w avoiding 'via' node, limited by max_weight.
//
// Uses CH-constrained Dijkstra: only settles (expands from) nodes whose rank
// is strictly greater than rank[via]. The via node itself is always excluded
// from expansion.  When rank is empty the search is unconstrained (no rank
// filtering).
//
// Parameters:
//   graph       — read-only CSR graph
//   u           — source node
//   w           — target node
//   via         — node to avoid (the shortcut intermediary)
//   max_weight  — distance bound (typically weight(u→via) + weight(via→w))
//   rank        — node rank vector (empty ⇒ unconstrained)
//   max_settled — maximum nodes to settle before giving up (default 1000)
WitnessResult FindWitness(const Graph& graph, Graph::NodeId u, Graph::NodeId w,
                          Graph::NodeId via, Graph::EdgeWeight max_weight,
                          const std::vector<Graph::NodeId>& rank,
                          int max_settled = 1000);

}  // namespace ch

#endif  // LIBCH_CH_WITNESS_SEARCH_H_
