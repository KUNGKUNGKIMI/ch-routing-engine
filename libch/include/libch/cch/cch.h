#ifndef LIBCH_CCH_CCH_H_
#define LIBCH_CCH_CCH_H_

#include "libch/ch/contraction.h"
#include "libch/ch/query.h"
#include "libch/graph/graph.h"

#include <chrono>
#include <unordered_map>
#include <vector>

namespace ch {

// Customizable Contraction Hierarchies (CCH)
//
// Separates CH into two phases:
//   1. BuildTopology      — creates a weight-independent CH topology
//   2. CustomizeWeights   — rebuilds shortcut weights when edge weights change
//
// BuildTopology delegates to standard CH contraction (ContractInOrder).
//
// CustomizeWeights (original) rebuilds the contracted graph from scratch.
// CustomizeWeightsLinear (optimized) computes shortcut weights in O(|shortcuts|)
// time via linear-weight propagation: process shortcuts in ascending via-rank
// order, computing each shortcut's weight from its two constituent edge weights.
// The contracted graph is rebuilt lazily on first query after customization.
//
// PartialCustomize updates only the shortcuts affected by specific edge changes,
// reusing the linear propagation for all affected shortcuts.
class CCH {
 public:
  using EdgeWeight = Graph::EdgeWeight;
  using EdgeId     = Graph::EdgeId;
  using NodeId     = Graph::NodeId;

  void BuildTopology(const Graph& base_graph,
                     const std::vector<NodeId>& order);

  // Original: rebuild contracted graph from scratch with new weight vector
  void CustomizeWeights(const std::vector<EdgeWeight>& new_weights);

  // Optimized: linear-time weight propagation (no graph rebuild).
  // Processes shortcuts in ascending via-rank order, updating shortcut_weights_
  // in place. Sets dirty flag — contracted graph is rebuilt lazily on Query.
  void CustomizeWeightsLinear(const std::vector<EdgeWeight>& new_weights);

  // Partial customization: update only affected shortcuts.
  // Each pair is (EdgeId, new_weight). Updates base graph edges, then
  // re-processes all shortcuts (O(|shortcuts|) — same as linear full update)
  // but avoids building a full new_weights vector.
  void PartialCustomize(
      const std::vector<std::pair<EdgeId, EdgeWeight>>& edge_updates);

  // Benchmark helper — returns ms from last CustomizeWeightsLinear/PartialCustomize
  double LastCustomizationMs() const { return last_customization_ms_; }

  CHQueryResult Query(NodeId source, NodeId target);

  const Graph& contracted_graph() const { return contracted_graph_; }
  const std::vector<Shortcut>& shortcuts() const { return shortcuts_; }
  const std::vector<NodeId>& rank() const { return rank_; }

 private:
  // Rebuild contracted_graph_ from base edges + shortcut_weights_ (min per pair)
  void RebuildContractedGraph();

  Graph base_graph_;
  std::vector<NodeId> order_;
  std::vector<NodeId> rank_;
  Graph contracted_graph_;
  std::vector<Shortcut> shortcuts_;

  // Shortcut weight storage (parallel to shortcuts_)
  std::vector<EdgeWeight> shortcut_weights_;

  // Cached shortcut order by via-rank ascending (computed in BuildTopology)
  std::vector<size_t> via_rank_order_;

  // Hash map for O(1) edge-weight lookup during customization
  std::unordered_map<uint64_t, EdgeWeight> edge_map_;

  double last_customization_ms_ = 0.0;
  bool topology_built_ = false;
  bool weights_customized_ = false;
  bool weights_dirty_ = false;
};

}  // namespace ch

#endif  // LIBCH_CCH_CCH_H_
