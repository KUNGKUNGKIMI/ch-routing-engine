#include <gtest/gtest.h>
#include "libch/cch/cch.h"
#include "libch/ch/contraction.h"
#include "libch/ch/node_ordering.h"
#include "libch/ch/query.h"
#include "libch/graph/dijkstra.h"
#include "libch/graph/graph.h"
#include "libch/util/graph_generator.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <set>
#include <unordered_set>
#include <vector>

// =============================================================================
// CCH Basic Tests
// =============================================================================

TEST(CCHTest, EmptyGraph) {
  ch::CCH cch;
  ch::Graph g;
  std::vector<ch::Graph::NodeId> order;

  cch.BuildTopology(g, order);
  EXPECT_TRUE(cch.contracted_graph().num_nodes() == 0);
  EXPECT_TRUE(cch.shortcuts().empty());
  EXPECT_TRUE(cch.rank().empty());
}

TEST(CCHTest, SingleNodeGraph) {
  ch::CCH cch;
  ch::Graph g;
  g.BuildFromEdgeList(std::vector<ch::Graph::Edge>{});
  std::vector<ch::Graph::NodeId> order;

  cch.BuildTopology(g, order);
  EXPECT_EQ(0, cch.contracted_graph().num_nodes());
  EXPECT_TRUE(cch.shortcuts().empty());
}

TEST(CCHTest, TwoNodeGraph) {
  ch::CCH cch;
  ch::Graph g;
  std::vector<ch::Graph::Edge> edges = {{0, 1, 5.0f}};
  g.BuildFromEdgeList(edges);

  std::vector<ch::Graph::NodeId> order = {0, 1};
  cch.BuildTopology(g, order);

  EXPECT_TRUE(cch.shortcuts().empty());
  EXPECT_EQ(2, cch.contracted_graph().num_nodes());
}

// =============================================================================
// CCH vs CH — same weights should produce identical query results
// =============================================================================

TEST(CCHTest, MatchesCHWithSameWeights) {
  auto edges = ch::GraphGenerator::GridGraph(4, 4);
  ch::Graph original;
  original.BuildFromEdgeList(edges);

  auto ordering = ch::ComputeNodeOrder(original);
  auto contract = ch::ContractInOrder(original, ordering.order);

  ch::CCH cch;
  cch.BuildTopology(original, ordering.order);

  std::vector<ch::Graph::EdgeWeight> orig_wts(original.num_edges());
  for (ch::Graph::NodeId u = 0; u < original.num_nodes(); ++u) {
    for (const auto& e : original.edges(u)) {
      orig_wts[e.id] = e.weight;
    }
  }
  cch.CustomizeWeights(orig_wts);

  for (ch::Graph::NodeId s = 0; s < 16; ++s) {
    for (ch::Graph::NodeId t = 0; t < 16; ++t) {
      if (s == t) continue;

      auto ch_res = ch::CHQuery(contract.contracted_graph, contract.shortcuts,
                                s, t, ordering.rank);
      auto cch_res = cch.Query(s, t);

      EXPECT_FLOAT_EQ(ch_res.total_weight, cch_res.total_weight)
          << "Weight mismatch for (" << s << "->" << t << ")"
          << " CH=" << ch_res.total_weight << " CCH=" << cch_res.total_weight;

      ASSERT_FALSE(cch_res.path.empty())
          << "CCH returned empty path for (" << s << "->" << t << ")";
      EXPECT_EQ(s, cch_res.path.front());
      EXPECT_EQ(t, cch_res.path.back());
    }
  }
}

// =============================================================================
// CCH weight update — change all edge weights and verify against Dijkstra
// =============================================================================

TEST(CCHTest, WeightUpdateAllEdges) {
  auto edges = ch::GraphGenerator::GridGraph(3, 3);
  ch::Graph original;
  original.BuildFromEdgeList(edges);

  auto ordering = ch::ComputeNodeOrder(original);

  ch::CCH cch;
  cch.BuildTopology(original, ordering.order);

  std::vector<ch::Graph::EdgeWeight> orig_wts(original.num_edges());
  for (ch::Graph::NodeId u = 0; u < original.num_nodes(); ++u) {
    for (const auto& e : original.edges(u)) {
      orig_wts[e.id] = e.weight;
    }
  }
  cch.CustomizeWeights(orig_wts);

  std::vector<ch::Graph::EdgeWeight> new_wts(original.num_edges());
  for (ch::Graph::NodeId u = 0; u < original.num_nodes(); ++u) {
    for (const auto& e : original.edges(u)) {
      new_wts[e.id] = e.weight * 2.0f;
    }
  }
  cch.CustomizeWeights(new_wts);

  // Build modified Dijkstra graph from unique undirected edges
  std::unordered_set<uint64_t> seen;
  std::vector<ch::Graph::Edge> mod_edges;
  for (ch::Graph::NodeId u = 0; u < original.num_nodes(); ++u) {
    for (const auto& e : original.edges(u)) {
      uint64_t a = static_cast<uint64_t>(u);
      uint64_t b = static_cast<uint64_t>(e.target);
      uint64_t key = (std::min(a, b) << 32) | std::max(a, b);
      if (seen.insert(key).second) {
        mod_edges.push_back({u, e.target, e.weight * 2.0f});
      }
    }
  }
  ch::Graph modified;
  modified.BuildFromEdgeList(mod_edges);

  for (ch::Graph::NodeId s = 0; s < 9; ++s) {
    for (ch::Graph::NodeId t = 0; t < 9; ++t) {
      if (s == t) continue;

      auto cch_res = cch.Query(s, t);
      auto dij_res = ch::DijkstraShortestPath(modified, s, t);

      EXPECT_FLOAT_EQ(dij_res.total_weight, cch_res.total_weight)
          << "Weight mismatch after update for (" << s << "->" << t << ")"
          << " Dijkstra=" << dij_res.total_weight << " CCH=" << cch_res.total_weight;

      EXPECT_EQ(s, cch_res.path.front());
      EXPECT_EQ(t, cch_res.path.back());
    }
  }
}

// =============================================================================
// Partial weight update — change only some edges
// =============================================================================

TEST(CCHTest, PartialWeightUpdate) {
  std::vector<ch::Graph::Edge> edges = {
      {0, 1, 1.0f}, {1, 2, 1.0f}, {2, 3, 1.0f}, {0, 3, 10.0f}
  };
  ch::Graph original;
  original.BuildFromEdgeList(edges);

  auto ordering = ch::ComputeNodeOrder(original);

  ch::CCH cch;
  cch.BuildTopology(original, ordering.order);

  std::vector<ch::Graph::EdgeWeight> base_wts(original.num_edges());
  for (ch::Graph::NodeId u = 0; u < original.num_nodes(); ++u) {
    for (const auto& e : original.edges(u)) {
      base_wts[e.id] = e.weight;
    }
  }
  cch.CustomizeWeights(base_wts);

  std::vector<ch::Graph::EdgeWeight> partial_wts = base_wts;
  for (ch::Graph::NodeId u = 0; u < original.num_nodes(); ++u) {
    for (const auto& e : original.edges(u)) {
      if ((u == 0 && e.target == 1) || (u == 1 && e.target == 0)) {
        partial_wts[e.id] = 100.0f;
      }
    }
  }
  cch.CustomizeWeights(partial_wts);

  std::vector<ch::Graph::Edge> mod_edges = {
      {0, 1, 100.0f}, {1, 2, 1.0f}, {2, 3, 1.0f}, {0, 3, 10.0f}
  };
  ch::Graph modified;
  modified.BuildFromEdgeList(mod_edges);

  auto cch_res = cch.Query(0, 3);
  auto dij_res = ch::DijkstraShortestPath(modified, 0, 3);

  EXPECT_FLOAT_EQ(dij_res.total_weight, cch_res.total_weight)
      << "After partial update: Dijkstra=" << dij_res.total_weight
      << " CCH=" << cch_res.total_weight;
  EXPECT_FLOAT_EQ(10.0f, cch_res.total_weight);
}

// =============================================================================
// Multiple customizations — weight set A, query, weight set B, query, back to A
// =============================================================================

TEST(CCHTest, MultipleCustomizations) {
  auto edges = ch::GraphGenerator::GridGraph(3, 3);
  ch::Graph original;
  original.BuildFromEdgeList(edges);

  auto ordering = ch::ComputeNodeOrder(original);

  ch::CCH cch;
  cch.BuildTopology(original, ordering.order);

  std::vector<ch::Graph::EdgeWeight> wts_a(original.num_edges());
  for (ch::Graph::NodeId u = 0; u < original.num_nodes(); ++u) {
    for (const auto& e : original.edges(u)) {
      wts_a[e.id] = e.weight;
    }
  }
  cch.CustomizeWeights(wts_a);

  auto res_a = cch.Query(0, 4);
  auto dij_a = ch::DijkstraShortestPath(original, 0, 4);
  EXPECT_FLOAT_EQ(dij_a.total_weight, res_a.total_weight)
      << "Weight set A";

  std::vector<ch::Graph::EdgeWeight> wts_b = wts_a;
  for (ch::Graph::NodeId u = 0; u < original.num_nodes(); ++u) {
    for (const auto& e : original.edges(u)) {
      if ((u == 0 && e.target == 1) || (u == 1 && e.target == 0)) {
        wts_b[e.id] = 100.0f;
      }
    }
  }
  cch.CustomizeWeights(wts_b);

  std::unordered_set<uint64_t> seen_b;
  std::vector<ch::Graph::Edge> mod_edges_b;
  for (ch::Graph::NodeId u = 0; u < original.num_nodes(); ++u) {
    for (const auto& e : original.edges(u)) {
      uint64_t a = static_cast<uint64_t>(u);
      uint64_t b = static_cast<uint64_t>(e.target);
      uint64_t key = (std::min(a, b) << 32) | std::max(a, b);
      if (seen_b.insert(key).second) {
        float w = ((u == 0 && e.target == 1) || (u == 1 && e.target == 0))
                      ? 100.0f
                      : e.weight;
        mod_edges_b.push_back({u, e.target, w});
      }
    }
  }
  ch::Graph modified_b;
  modified_b.BuildFromEdgeList(mod_edges_b);

  auto res_b = cch.Query(0, 4);
  auto dij_b = ch::DijkstraShortestPath(modified_b, 0, 4);
  EXPECT_FLOAT_EQ(dij_b.total_weight, res_b.total_weight)
      << "Weight set B";

  cch.CustomizeWeights(wts_a);
  auto res_a2 = cch.Query(0, 4);
  EXPECT_FLOAT_EQ(dij_a.total_weight, res_a2.total_weight)
      << "Back to weight set A";
}

// =============================================================================
// Weight update on path graph — CCH query matches Dijkstra after changes
// =============================================================================

TEST(CCHTest, PathGraphWeightUpdates) {
  // Path of 5 nodes: 0-1-2-3-4, weight 1.0 each
  std::vector<ch::Graph::Edge> edges = {
    {0, 1, 1.0f}, {1, 2, 1.0f}, {2, 3, 1.0f}, {3, 4, 1.0f}
  };
  ch::Graph original;
  original.BuildFromEdgeList(edges);

  auto ordering = ch::ComputeNodeOrder(original);

  ch::CCH cch;
  cch.BuildTopology(original, ordering.order);

  // Customize with original weights and verify
  std::vector<ch::Graph::EdgeWeight> orig_wts(original.num_edges());
  for (ch::Graph::NodeId u = 0; u < original.num_nodes(); ++u) {
    for (const auto& e : original.edges(u)) {
      orig_wts[e.id] = e.weight;
    }
  }
  cch.CustomizeWeights(orig_wts);
  EXPECT_FLOAT_EQ(4.0f, cch.Query(0, 4).total_weight);

  // Change middle edge to heavy weight
  std::vector<ch::Graph::EdgeWeight> new_wts = orig_wts;
  for (ch::Graph::NodeId u = 0; u < original.num_nodes(); ++u) {
    for (const auto& e : original.edges(u)) {
      if ((u == 1 && e.target == 2) || (u == 2 && e.target == 1)) {
        new_wts[e.id] = 100.0f;
      }
    }
  }
  cch.CustomizeWeights(new_wts);
  EXPECT_FLOAT_EQ(103.0f, cch.Query(0, 4).total_weight);

  // Change back to original and verify
  cch.CustomizeWeights(orig_wts);
  EXPECT_FLOAT_EQ(4.0f, cch.Query(0, 4).total_weight);
}

// =============================================================================
// CustomizeWeightsLinear — same results as full rebuild, O(|shortcuts|)
// =============================================================================

// Test that linear customization matches full-rebuild on a grid
TEST(CCHTest, LinearMatchesFullRebuild) {
  auto edges = ch::GraphGenerator::GridGraph(5, 5);
  ch::Graph original;
  original.BuildFromEdgeList(edges);

  auto ordering = ch::ComputeNodeOrder(original);

  ch::CCH cch_full;
  cch_full.BuildTopology(original, ordering.order);

  ch::CCH cch_linear;
  cch_linear.BuildTopology(original, ordering.order);

  // Get original weights
  std::vector<ch::Graph::EdgeWeight> wts(original.num_edges());
  for (ch::Graph::NodeId u = 0; u < original.num_nodes(); ++u) {
    for (const auto& e : original.edges(u)) {
      wts[e.id] = e.weight;
    }
  }

  // First: customise both with original weights
  cch_full.CustomizeWeights(wts);
  cch_linear.CustomizeWeightsLinear(wts);

  // Query all pairs, results must match
  for (ch::Graph::NodeId s = 0; s < 25; ++s) {
    for (ch::Graph::NodeId t = 0; t < 25; ++t) {
      if (s == t) continue;
      auto res_full = cch_full.Query(s, t);
      auto res_lin  = cch_linear.Query(s, t);
      EXPECT_FLOAT_EQ(res_full.total_weight, res_lin.total_weight)
          << "Linear vs Full mismatch for (" << s << "->" << t
          << "): full=" << res_full.total_weight
          << " linear=" << res_lin.total_weight;
    }
  }

  // Second: customise both with random weights
  std::vector<ch::Graph::EdgeWeight> wts2(original.num_edges());
  for (ch::Graph::NodeId u = 0; u < original.num_nodes(); ++u) {
    for (const auto& e : original.edges(u)) {
      wts2[e.id] = e.weight * (1.0f + ((e.id * 7 + 3) % 10) * 0.1f);
    }
  }

  cch_full.CustomizeWeights(wts2);
  cch_linear.CustomizeWeightsLinear(wts2);

  for (ch::Graph::NodeId s = 0; s < 25; ++s) {
    for (ch::Graph::NodeId t = 0; t < 25; ++t) {
      if (s == t) continue;
      auto res_full = cch_full.Query(s, t);
      auto res_lin  = cch_linear.Query(s, t);
      EXPECT_FLOAT_EQ(res_full.total_weight, res_lin.total_weight)
          << "After random weights: (" << s << "->" << t
          << "): full=" << res_full.total_weight
          << " linear=" << res_lin.total_weight;
    }
  }
}

// Test linear customization on path graph with multiple weight changes
TEST(CCHTest, LinearPathGraphUpdates) {
  // Path of 5 nodes: 0-1-2-3-4, weight 1.0 each
  std::vector<ch::Graph::Edge> edges = {
    {0, 1, 1.0f}, {1, 2, 1.0f}, {2, 3, 1.0f}, {3, 4, 1.0f}
  };
  ch::Graph original;
  original.BuildFromEdgeList(edges);

  auto ordering = ch::ComputeNodeOrder(original);

  ch::CCH cch;
  cch.BuildTopology(original, ordering.order);

  // Customise with original weights
  std::vector<ch::Graph::EdgeWeight> wts(original.num_edges());
  for (ch::Graph::NodeId u = 0; u < original.num_nodes(); ++u) {
    for (const auto& e : original.edges(u)) {
      wts[e.id] = e.weight;
    }
  }
  cch.CustomizeWeightsLinear(wts);
  EXPECT_FLOAT_EQ(4.0f, cch.Query(0, 4).total_weight);

  // Change middle edge to heavy weight
  std::vector<ch::Graph::EdgeWeight> wts2 = wts;
  for (ch::Graph::NodeId u = 0; u < original.num_nodes(); ++u) {
    for (const auto& e : original.edges(u)) {
      if ((u == 1 && e.target == 2) || (u == 2 && e.target == 1)) {
        wts2[e.id] = 100.0f;
      }
    }
  }
  cch.CustomizeWeightsLinear(wts2);
  EXPECT_FLOAT_EQ(103.0f, cch.Query(0, 4).total_weight);

  // Change back to originals
  cch.CustomizeWeightsLinear(wts);
  EXPECT_FLOAT_EQ(4.0f, cch.Query(0, 4).total_weight);
}

// Test that linear customization matches Dijkstra for verification
TEST(CCHTest, LinearMatchesDijkstra) {
  auto edges = ch::GraphGenerator::GridGraph(4, 4);
  ch::Graph original;
  original.BuildFromEdgeList(edges);

  auto ordering = ch::ComputeNodeOrder(original);

  ch::CCH cch;
  cch.BuildTopology(original, ordering.order);

  std::vector<ch::Graph::EdgeWeight> wts(original.num_edges());
  for (ch::Graph::NodeId u = 0; u < original.num_nodes(); ++u) {
    for (const auto& e : original.edges(u)) {
      wts[e.id] = e.weight;
    }
  }
  cch.CustomizeWeightsLinear(wts);

  for (ch::Graph::NodeId s = 0; s < 16; ++s) {
    for (ch::Graph::NodeId t = 0; t < 16; ++t) {
      if (s == t) continue;
      auto cch_res = cch.Query(s, t);
      auto dij_res = ch::DijkstraShortestPath(original, s, t);
      EXPECT_FLOAT_EQ(dij_res.total_weight, cch_res.total_weight)
          << "Linear CCH vs Dijkstra mismatch for (" << s << "->" << t << ")";
    }
  }
}

// =============================================================================
// PartialCustomize — update only some edges
// =============================================================================

TEST(CCHTest, PartialCustomizeBasic) {
  std::vector<ch::Graph::Edge> edges = {
      {0, 1, 1.0f}, {1, 2, 1.0f}, {2, 3, 1.0f}, {0, 3, 10.0f}
  };
  ch::Graph original;
  original.BuildFromEdgeList(edges);

  auto ordering = ch::ComputeNodeOrder(original);

  ch::CCH cch;
  cch.BuildTopology(original, ordering.order);

  // Customise with original weights
  std::vector<ch::Graph::EdgeWeight> wts(original.num_edges());
  for (ch::Graph::NodeId u = 0; u < original.num_nodes(); ++u) {
    for (const auto& e : original.edges(u)) {
      wts[e.id] = e.weight;
    }
  }
  cch.CustomizeWeights(wts);

  // Partial update: change edge 0-1 to weight 100
  // Find the EdgeId for edge 0-1
  ch::Graph::EdgeId edge_id = 0;
  for (ch::Graph::NodeId u = 0; u < original.num_nodes(); ++u) {
    for (const auto& e : original.edges(u)) {
      if ((u == 0 && e.target == 1) || (u == 1 && e.target == 0)) {
        edge_id = e.id;
      }
    }
  }

  cch.PartialCustomize({{edge_id, 100.0f}});

  // The direct edge 0-3 (weight 10) should now be shorter than 0-1-2-3 (102)
  auto cch_res = cch.Query(0, 3);
  EXPECT_FLOAT_EQ(10.0f, cch_res.total_weight);
}

// Test that PartialCustomize produces same result as full CustomizeWeightsLinear
TEST(CCHTest, PartialCustomizeMatchesFull) {
  auto edges = ch::GraphGenerator::GridGraph(3, 3);
  ch::Graph original;
  original.BuildFromEdgeList(edges);

  auto ordering = ch::ComputeNodeOrder(original);

  // Two CCH instances: one for full update, one for partial
  ch::CCH cch_full;
  cch_full.BuildTopology(original, ordering.order);

  ch::CCH cch_partial;
  cch_partial.BuildTopology(original, ordering.order);

  // Initial customisation on both
  std::vector<ch::Graph::EdgeWeight> base_wts(original.num_edges());
  for (ch::Graph::NodeId u = 0; u < original.num_nodes(); ++u) {
    for (const auto& e : original.edges(u)) {
      base_wts[e.id] = e.weight;
    }
  }
  cch_full.CustomizeWeightsLinear(base_wts);
  cch_partial.CustomizeWeightsLinear(base_wts);

  // Collect both directed arc EdgeIds for the undirected edge 0-1
  ch::Graph::EdgeId arc_fwd = 0, arc_rev = 0;
  for (ch::Graph::NodeId u = 0; u < original.num_nodes(); ++u) {
    for (const auto& e : original.edges(u)) {
      if (u == 0 && e.target == 1) arc_fwd = e.id;
      if (u == 1 && e.target == 0) arc_rev = e.id;
    }
  }

  // Full update — both arcs must be updated in new_wts to match
  // PartialCustomize (which updates both directions automatically)
  std::vector<ch::Graph::EdgeWeight> new_wts = base_wts;
  new_wts[arc_fwd] = 100.0f;
  new_wts[arc_rev] = 100.0f;
  cch_full.CustomizeWeightsLinear(new_wts);

  // Partial update — passing one arc ID updates both directions
  cch_partial.PartialCustomize({{arc_fwd, 100.0f}});

  // Compare queries
  for (ch::Graph::NodeId s = 0; s < 9; ++s) {
    for (ch::Graph::NodeId t = 0; t < 9; ++t) {
      if (s == t) continue;
      auto res_full = cch_full.Query(s, t);
      auto res_part = cch_partial.Query(s, t);
      EXPECT_FLOAT_EQ(res_full.total_weight, res_part.total_weight)
          << "Partial vs Full mismatch for (" << s << "->" << t << ")";
    }
  }
}

// =============================================================================
// Sequential customisations — verify consistency through multiple updates
// =============================================================================

TEST(CCHTest, LinearMultipleCustomizations) {
  auto edges = ch::GraphGenerator::GridGraph(3, 3);
  ch::Graph original;
  original.BuildFromEdgeList(edges);

  auto ordering = ch::ComputeNodeOrder(original);

  ch::CCH cch;
  cch.BuildTopology(original, ordering.order);

  // Weight set A (original)
  std::vector<ch::Graph::EdgeWeight> wts_a(original.num_edges());
  for (ch::Graph::NodeId u = 0; u < original.num_nodes(); ++u) {
    for (const auto& e : original.edges(u)) {
      wts_a[e.id] = e.weight;
    }
  }
  cch.CustomizeWeightsLinear(wts_a);

  auto res_a = cch.Query(0, 4);
  auto dij_a = ch::DijkstraShortestPath(original, 0, 4);
  EXPECT_FLOAT_EQ(dij_a.total_weight, res_a.total_weight)
      << "Weight set A (linear)";

  // Weight set B (one edge changed)
  std::vector<ch::Graph::EdgeWeight> wts_b = wts_a;
  for (ch::Graph::NodeId u = 0; u < original.num_nodes(); ++u) {
    for (const auto& e : original.edges(u)) {
      if ((u == 0 && e.target == 1) || (u == 1 && e.target == 0)) {
        wts_b[e.id] = 100.0f;
      }
    }
  }
  cch.CustomizeWeightsLinear(wts_b);

  // Build modified graph for Dijkstra
  std::unordered_set<uint64_t> seen_b;
  std::vector<ch::Graph::Edge> mod_edges_b;
  for (ch::Graph::NodeId u = 0; u < original.num_nodes(); ++u) {
    for (const auto& e : original.edges(u)) {
      uint64_t a = static_cast<uint64_t>(u);
      uint64_t b = static_cast<uint64_t>(e.target);
      uint64_t key = (std::min(a, b) << 32) | std::max(a, b);
      if (seen_b.insert(key).second) {
        float w = ((u == 0 && e.target == 1) || (u == 1 && e.target == 0))
                      ? 100.0f
                      : e.weight;
        mod_edges_b.push_back({u, e.target, w});
      }
    }
  }
  ch::Graph modified_b;
  modified_b.BuildFromEdgeList(mod_edges_b);

  auto res_b = cch.Query(0, 4);
  auto dij_b = ch::DijkstraShortestPath(modified_b, 0, 4);
  EXPECT_FLOAT_EQ(dij_b.total_weight, res_b.total_weight)
      << "Weight set B (linear)";

  // Back to A
  cch.CustomizeWeightsLinear(wts_a);
  auto res_a2 = cch.Query(0, 4);
  EXPECT_FLOAT_EQ(dij_a.total_weight, res_a2.total_weight)
      << "Back to weight set A (linear)";
}

// =============================================================================
// Benchmark helper test — verify LastCustomizationMs is set
// =============================================================================

TEST(CCHTest, BenchmarkTimingRecorded) {
  auto edges = ch::GraphGenerator::GridGraph(10, 10);
  ch::Graph original;
  original.BuildFromEdgeList(edges);

  auto ordering = ch::ComputeNodeOrder(original);

  ch::CCH cch;
  cch.BuildTopology(original, ordering.order);

  std::vector<ch::Graph::EdgeWeight> wts(original.num_edges());
  for (ch::Graph::NodeId u = 0; u < original.num_nodes(); ++u) {
    for (const auto& e : original.edges(u)) {
      wts[e.id] = e.weight;
    }
  }

  cch.CustomizeWeightsLinear(wts);
  double time_ms = cch.LastCustomizationMs();
  EXPECT_GT(time_ms, 0.0) << "Timing should be positive after customization";

  cch.PartialCustomize({{0, 5.0f}});
  double time_partial = cch.LastCustomizationMs();
  EXPECT_GT(time_partial, 0.0)
      << "Timing should be positive after partial customization";
}
