#ifndef LIBCH_CH_TURN_RESTRICTIONS_H_
#define LIBCH_CH_TURN_RESTRICTIONS_H_

#include "libch/ch/contraction.h"
#include "libch/ch/query.h"
#include "libch/graph/graph.h"

#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ch {

// ── Turn restriction ──────────────────────────────────────────────────────
//
// Represents a turn restriction at an intersection:
//   "No turn from `from_node` → `via_node` → `to_node`"
//
// The from_node is where the vehicle enters the intersection, via_node is
// the intersection itself, and to_node is where the vehicle would exit.
struct TurnRestriction {
  Graph::NodeId from_node;
  Graph::NodeId via_node;
  Graph::NodeId to_node;
};

// Efficient hash map for turn restriction lookups.
// Key: (via_node, from_node) → set of restricted to_nodes.
using RestrictionMap = std::unordered_map<
    Graph::NodeId,
    std::unordered_map<Graph::NodeId, std::unordered_set<Graph::NodeId>>>;

// Build a RestrictionMap from a vector of TurnRestriction entries.
RestrictionMap BuildRestrictionMap(
    const std::vector<TurnRestriction>& restrictions);

// Check if a specific turn (from → via → to) is restricted.
inline bool IsTurnRestricted(const RestrictionMap& map,
                             Graph::NodeId from,
                             Graph::NodeId via,
                             Graph::NodeId to) {
  auto via_it = map.find(via);
  if (via_it == map.end()) return false;
  auto from_it = via_it->second.find(from);
  if (from_it == via_it->second.end()) return false;
  return from_it->second.count(to) > 0;
}

// ── RestrictedQuery ───────────────────────────────────────────────────────
//
// Contraction-Hierarchy query that respects turn restrictions.
//
// Usage:
//   RestrictedQuery rq;
//   rq.SetRestrictions({...});
//   auto result = rq.Query(contracted_graph, shortcuts, source, target, rank);
//
// Restrictions are checked during edge expansion:
//   Forward search: when settling u and expanding edge u→v, checks if
//   (parent_fwd[u] → u → v) is restricted. If u→v is a shortcut (via w),
//   also checks (u → w → v) at the via node.
//
//   Backward search: when settling u and expanding incoming edge v→u,
//   checks if (v → u → parent_bwd[u]) is restricted. If v→u is a shortcut
//   (via w), also checks (v → w → u) at the via node.
class RestrictedQuery {
 public:
  // Set turn restrictions (replaces any previous set).
  void SetRestrictions(const std::vector<TurnRestriction>& restrictions);

  // Run restricted CH query.
  // Respects all active turn restrictions during edge expansion.
  // If no path exists that respects all restrictions, returns empty path
  // with INF weight.
  CHQueryResult Query(const Graph& contracted_graph,
                      const std::vector<Shortcut>& shortcuts,
                      Graph::NodeId source, Graph::NodeId target,
                      const std::vector<Graph::NodeId>& rank);

 private:
  RestrictionMap restriction_map_;
};

}  // namespace ch

#endif  // LIBCH_CH_TURN_RESTRICTIONS_H_
