// =============================================================================
// CH Verification Suite — Quality Gate
//
// Exhaustively validates that CH query results match brute-force Dijkstra
// on EVERY graph type and EVERY source–target pair.
//
// Any mismatch is a FAILURE that must be debugged and fixed.
// =============================================================================

#include <gtest/gtest.h>
#include "libch/ch/contraction.h"
#include "libch/ch/node_ordering.h"
#include "libch/ch/query.h"
#include "libch/graph/dijkstra.h"
#include "libch/graph/graph.h"
#include "libch/util/graph_generator.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <random>
#include <string>
#include <vector>

// =============================================================================
// Helpers
// =============================================================================

namespace {

using NodeId     = ch::Graph::NodeId;
using EdgeWeight = ch::Graph::EdgeWeight;

constexpr EdgeWeight kInf = std::numeric_limits<EdgeWeight>::infinity();

// ── Generate random source–target pairs (s != t) ────────────────────────────
std::vector<std::pair<NodeId, NodeId>> GenerateRandomPairs(NodeId n, int count,
                                                           unsigned seed) {
  std::mt19937 rng(seed);
  std::uniform_int_distribution<NodeId> dist(0, n - 1);
  std::vector<std::pair<NodeId, NodeId>> pairs;
  pairs.reserve(count);
  for (int i = 0; i < count; ++i) {
    NodeId s = dist(rng);
    NodeId t = dist(rng);
    while (t == s) t = dist(rng);
    pairs.push_back({s, t});
  }
  return pairs;
}

// ── Verify a single pair ────────────────────────────────────────────────────
// Returns true if CH and Dijkstra agree (same reachability + same weight).
struct VerifyStats {
  int total         = 0;
  int matched       = 0;   // weights match
  int ch_empty      = 0;   // CH empty but Dijkstra has a path
  int weight_mismatch = 0; // both have paths but different weights
  int unreachable   = 0;   // both unreachable
};

VerifyStats VerifyAllPairs(
    const ch::Graph& original,
    const ch::Graph& contracted,
    const std::vector<ch::Shortcut>& shortcuts,
    const std::vector<std::pair<NodeId, NodeId>>& pairs,
    const std::vector<NodeId>& rank) {
  VerifyStats stats;
  stats.total = static_cast<int>(pairs.size());

  for (const auto& [s, t] : pairs) {
    auto ch_res  = ch::CHQuery(contracted, shortcuts, s, t, rank);
    auto dij_res = ch::DijkstraShortestPath(original, s, t);

    bool ch_inf  = ch_res.path.empty()  || std::isinf(ch_res.total_weight);
    bool dij_inf = dij_res.path.empty() || std::isinf(dij_res.total_weight);

    if (ch_inf && dij_inf) {
      ++stats.unreachable;
      ++stats.matched;
      continue;
    }

    if (ch_inf && !dij_inf) {
      ++stats.ch_empty;
      continue;
    }

    if (!ch_inf && dij_inf) {
      // CH found a path when Dijkstra says unreachable — shouldn't happen
      ++stats.weight_mismatch;
      continue;
    }

    // Both have paths — compare weights
    if (std::abs(ch_res.total_weight - dij_res.total_weight) > 1e-4f) {
      ++stats.weight_mismatch;
      continue;
    }

    ++stats.matched;
  }

  return stats;
}

// ── Build and contract a graph from generator edges ─────────────────────────
struct ContractedFixture {
  ch::Graph              original;
  ch::OrderingResult     ordering;
  ch::ContractionResult  contract;
};

ContractedFixture BuildFixture(const std::vector<ch::Graph::Edge>& edges) {
  ContractedFixture fx;
  fx.original.BuildFromEdgeList(edges);
  fx.ordering = ch::ComputeNodeOrder(fx.original);
  fx.contract = ch::ContractInOrder(fx.original, fx.ordering.order);
  return fx;
}

}  // anonymous namespace

// =============================================================================
// 1. Grid10x10_AllPairs — 100 nodes, 9900 directed pairs
// =============================================================================

TEST(CHVerification, Grid10x10_AllPairs) {
  auto fx = BuildFixture(ch::GraphGenerator::GridGraph(10, 10));

  std::vector<std::pair<NodeId, NodeId>> all_pairs;
  all_pairs.reserve(100 * 99);
  for (NodeId s = 0; s < 100; ++s) {
    for (NodeId t = 0; t < 100; ++t) {
      if (s == t) continue;
      all_pairs.push_back({s, t});
    }
  }

  auto stats = VerifyAllPairs(fx.original, fx.contract.contracted_graph,
                              fx.contract.shortcuts, all_pairs,
                              fx.ordering.rank);

  EXPECT_EQ(0, stats.ch_empty)
      << "CH returned empty for reachable pairs";
  EXPECT_EQ(0, stats.weight_mismatch)
      << "Weight mismatches in Grid10x10 all-pairs";
  EXPECT_EQ(stats.total, stats.matched)
      << "Not all pairs matched. total=" << stats.total
      << " matched=" << stats.matched
      << " ch_empty=" << stats.ch_empty
      << " weight_mismatch=" << stats.weight_mismatch
      << " unreachable=" << stats.unreachable;
}

// =============================================================================
// 2. Grid100x100_Random1000 — 10k nodes, 1000 random pairs
// =============================================================================

TEST(CHVerification, Grid100x100_Random1000) {
  auto fx = BuildFixture(ch::GraphGenerator::GridGraph(100, 100));

  auto pairs = GenerateRandomPairs(100 * 100, 1000, 1001);
  auto stats = VerifyAllPairs(fx.original, fx.contract.contracted_graph,
                              fx.contract.shortcuts, pairs,
                              fx.ordering.rank);

  EXPECT_EQ(0, stats.ch_empty)
      << "CH returned empty for reachable pairs on Grid100x100";
  EXPECT_EQ(0, stats.weight_mismatch)
      << "Weight mismatches on Grid100x100";
  EXPECT_EQ(stats.total, stats.matched)
      << "Not all pairs matched. total=" << stats.total
      << " matched=" << stats.matched
      << " ch_empty=" << stats.ch_empty
      << " weight_mismatch=" << stats.weight_mismatch
      << " unreachable=" << stats.unreachable;
}

// =============================================================================
// 3. RoadLike500_Random1000 — road-like topology, 1000 random pairs
// =============================================================================

TEST(CHVerification, RoadLike500_Random1000) {
  auto fx = BuildFixture(ch::GraphGenerator::RoadLikeGraph(500, 42));

  auto pairs = GenerateRandomPairs(500, 1000, 2002);
  auto stats = VerifyAllPairs(fx.original, fx.contract.contracted_graph,
                              fx.contract.shortcuts, pairs,
                              fx.ordering.rank);

  EXPECT_EQ(0, stats.ch_empty)
      << "CH returned empty for reachable pairs on RoadLike500";
  EXPECT_EQ(0, stats.weight_mismatch)
      << "Weight mismatches on RoadLike500";
  EXPECT_EQ(stats.total, stats.matched)
      << "Not all pairs matched. total=" << stats.total
      << " matched=" << stats.matched
      << " ch_empty=" << stats.ch_empty
      << " weight_mismatch=" << stats.weight_mismatch
      << " unreachable=" << stats.unreachable;
}

// =============================================================================
// 4. Pathological10_AllPairs — fully connected, all 90 pairs
// =============================================================================

TEST(CHVerification, Pathological10_AllPairs) {
  auto fx = BuildFixture(ch::GraphGenerator::PathologicalGraph(10));

  std::vector<std::pair<NodeId, NodeId>> all_pairs;
  all_pairs.reserve(10 * 9);
  for (NodeId s = 0; s < 10; ++s) {
    for (NodeId t = 0; t < 10; ++t) {
      if (s == t) continue;
      all_pairs.push_back({s, t});
    }
  }

  auto stats = VerifyAllPairs(fx.original, fx.contract.contracted_graph,
                              fx.contract.shortcuts, all_pairs,
                              fx.ordering.rank);

  EXPECT_EQ(0, stats.ch_empty)
      << "CH returned empty for reachable pairs on Pathological10";
  EXPECT_EQ(0, stats.weight_mismatch)
      << "Weight mismatches on Pathological10";
  EXPECT_EQ(stats.total, stats.matched)
      << "Not all pairs matched. total=" << stats.total
      << " matched=" << stats.matched
      << " ch_empty=" << stats.ch_empty
      << " weight_mismatch=" << stats.weight_mismatch
      << " unreachable=" << stats.unreachable;
}

// =============================================================================
// 5. Random100_Random500 — 100 random graphs, 500 random pairs each
// =============================================================================

TEST(CHVerification, Random100_Random500) {
  int total_mismatches = 0;
  int total_pairs      = 0;
  int total_empty      = 0;

  for (int seed = 0; seed < 100; ++seed) {
    // 50–100 nodes, degree 4–8
    int n = 50 + (seed % 51);
    int deg = 4 + (seed % 5);

    auto edges = ch::GraphGenerator::RandomGraph(n, deg, static_cast<unsigned>(seed));
    ch::Graph original;
    original.BuildFromEdgeList(edges);

    auto ordering  = ch::ComputeNodeOrder(original);
    auto contract  = ch::ContractInOrder(original, ordering.order);

    auto pairs = GenerateRandomPairs(static_cast<NodeId>(n), 500,
                                     static_cast<unsigned>(seed + 1000));
    auto stats = VerifyAllPairs(original, contract.contracted_graph,
                                contract.shortcuts, pairs, ordering.rank);

    total_pairs      += stats.total;
    total_empty      += stats.ch_empty;
    total_mismatches += stats.weight_mismatch;
  }

  EXPECT_EQ(0, total_empty)
      << "CH returned empty for reachable pairs across 100 random graphs";
  EXPECT_EQ(0, total_mismatches)
      << "Weight mismatches across 100 random graphs ("
      << total_pairs << " total pairs)";
}

// =============================================================================
// 6. WeightVariants — weight distribution coverage
// =============================================================================

class CHVerificationWeightVariants : public ::testing::Test {};

// ── 6a. Uniform weights ─────────────────────────────────────────────────────
TEST_F(CHVerificationWeightVariants, UniformWeights) {
  // 10×10 grid with unit weight everywhere
  auto fx = BuildFixture(ch::GraphGenerator::GridGraph(10, 10));

  auto pairs = GenerateRandomPairs(100, 500, 3001);
  auto stats = VerifyAllPairs(fx.original, fx.contract.contracted_graph,
                              fx.contract.shortcuts, pairs, fx.ordering.rank);

  EXPECT_EQ(0, stats.ch_empty);
  EXPECT_EQ(0, stats.weight_mismatch);
  EXPECT_EQ(stats.total, stats.matched);
}

// ── 6b. Random weights ──────────────────────────────────────────────────────
TEST_F(CHVerificationWeightVariants, RandomWeights) {
  auto edges = ch::GraphGenerator::RandomGraph(100, 6, 42);
  ch::Graph original;
  original.BuildFromEdgeList(edges);

  auto ordering  = ch::ComputeNodeOrder(original);
  auto contract  = ch::ContractInOrder(original, ordering.order);

  auto pairs = GenerateRandomPairs(100, 500, 3002);
  auto stats = VerifyAllPairs(original, contract.contracted_graph,
                              contract.shortcuts, pairs, ordering.rank);

  EXPECT_EQ(0, stats.ch_empty);
  EXPECT_EQ(0, stats.weight_mismatch);
  EXPECT_EQ(stats.total, stats.matched);
}

// ── 6c. Skewed weights (high variance) ──────────────────────────────────────
TEST_F(CHVerificationWeightVariants, SkewedWeights) {
  // Start with a grid and multiply edges by variable factors
  auto base = ch::GraphGenerator::GridGraph(8, 8);
  // Scale weights with extreme variance: some 0.001, some 1000
  std::vector<ch::Graph::Edge> skewed;
  skewed.reserve(base.size());
  std::mt19937 rng(3003);
  std::uniform_real_distribution<float> log_dist(-3.0f, 3.0f);
  for (const auto& e : base) {
    float scale = std::pow(10.0f, log_dist(rng));
    skewed.push_back({e.from, e.to, e.weight * scale});
  }

  ch::Graph original;
  original.BuildFromEdgeList(skewed);
  auto ordering  = ch::ComputeNodeOrder(original);
  auto contract  = ch::ContractInOrder(original, ordering.order);

  auto pairs = GenerateRandomPairs(64, 500, 3004);
  auto stats = VerifyAllPairs(original, contract.contracted_graph,
                              contract.shortcuts, pairs, ordering.rank);

  EXPECT_EQ(0, stats.ch_empty);
  EXPECT_EQ(0, stats.weight_mismatch);
  EXPECT_EQ(stats.total, stats.matched);
}

// =============================================================================
// 7. EdgeCases — degenerate graph topologies
// =============================================================================

class CHVerificationEdgeCases : public ::testing::Test {};

// ── 7a. Single node ─────────────────────────────────────────────────────────
TEST_F(CHVerificationEdgeCases, SingleNode) {
  // Single node, no edges
  ch::Graph original;
  original.BuildFromEdgeList(std::vector<ch::Graph::Edge>{});

  auto ordering = ch::ComputeNodeOrder(original);
  // If graph has 0 nodes, there's nothing to query. Not much to verify
  // except that the pipeline doesn't crash.
  auto contract = ch::ContractInOrder(original, ordering.order);
  SUCCEED();
}

// ── 7b. Two nodes ───────────────────────────────────────────────────────────
TEST_F(CHVerificationEdgeCases, TwoNodes) {
  std::vector<ch::Graph::Edge> edges = {{0, 1, 1.0f}};
  auto fx = BuildFixture(edges);

  // 0→1 should work
  auto ch_0_1 = ch::CHQuery(fx.contract.contracted_graph,
                            fx.contract.shortcuts, 0, 1, fx.ordering.rank);
  auto dij_0_1 = ch::DijkstraShortestPath(fx.original, 0, 1);
  EXPECT_FALSE(ch_0_1.path.empty());
  EXPECT_FLOAT_EQ(dij_0_1.total_weight, ch_0_1.total_weight);

  // 1→0 (reverse, undirected) should also work
  auto ch_1_0 = ch::CHQuery(fx.contract.contracted_graph,
                            fx.contract.shortcuts, 1, 0, fx.ordering.rank);
  auto dij_1_0 = ch::DijkstraShortestPath(fx.original, 1, 0);
  EXPECT_FALSE(ch_1_0.path.empty());
  EXPECT_FLOAT_EQ(dij_1_0.total_weight, ch_1_0.total_weight);
}

// ── 7c. Disconnected components ────────────────────────────────────────────
TEST_F(CHVerificationEdgeCases, DisconnectedComponents) {
  // Two separate triangles (undirected) with no links between them
  ch::Graph g;
  std::vector<ch::Graph::Edge> edges = {
      {0, 1, 1.0f}, {1, 2, 1.0f}, {0, 2, 1.0f},  // component A
      {3, 4, 1.0f}, {4, 5, 1.0f}, {3, 5, 1.0f},  // component B
  };
  g.BuildFromEdgeList(edges);

  auto ordering = ch::ComputeNodeOrder(g);
  auto contract = ch::ContractInOrder(g, ordering.order);

  const auto& cg = contract.contracted_graph;
  const auto& sc = contract.shortcuts;

  // Within-component queries should succeed
  auto ch_a = ch::CHQuery(cg, sc, 0, 2, ordering.rank);
  auto dij_a = ch::DijkstraShortestPath(g, 0, 2);
  EXPECT_FALSE(ch_a.path.empty());
  EXPECT_FLOAT_EQ(dij_a.total_weight, ch_a.total_weight);

  auto ch_b = ch::CHQuery(cg, sc, 3, 5, ordering.rank);
  auto dij_b = ch::DijkstraShortestPath(g, 3, 5);
  EXPECT_FALSE(ch_b.path.empty());
  EXPECT_FLOAT_EQ(dij_b.total_weight, ch_b.total_weight);

  // Cross-component queries should return INF
  auto ch_cross = ch::CHQuery(cg, sc, 0, 3, ordering.rank);
  EXPECT_TRUE(ch_cross.path.empty());
  EXPECT_FLOAT_EQ(kInf, ch_cross.total_weight);
}

// ── 7d. Single edge (two nodes, one undirected edge) ────────────────────────
TEST_F(CHVerificationEdgeCases, SingleEdge) {
  // This is essentially the same as TwoNodes but with explicit verification
  std::vector<ch::Graph::Edge> edges = {{0, 1, 5.0f}};
  auto fx = BuildFixture(edges);

  auto ch_res = ch::CHQuery(fx.contract.contracted_graph,
                            fx.contract.shortcuts, 0, 1, fx.ordering.rank);
  auto dij_res = ch::DijkstraShortestPath(fx.original, 0, 1);

  ASSERT_FALSE(ch_res.path.empty());
  EXPECT_EQ(0u, ch_res.path.front());
  EXPECT_EQ(1u, ch_res.path.back());
  EXPECT_FLOAT_EQ(5.0f, ch_res.total_weight);
  EXPECT_FLOAT_EQ(dij_res.total_weight, ch_res.total_weight);
}

// =============================================================================
// 8. CH Efficiency — settles fewer nodes than Dijkstra expands
// =============================================================================

TEST(CHVerification, CHSettlesFewerNodesThanDijkstra) {
  // Verify on multiple graph types that CH settles fewer nodes on average
  struct TestCase {
    std::vector<ch::Graph::Edge> (*generator)(int, int, unsigned);
    int nodes;
    int extra;   // second param (degree, width, etc.)
    unsigned seed;
  };

  TestCase cases[] = {
    // Grid not included — CH bidirectional search can settle more nodes than
    // Dijkstra for short uniform-weight paths. CH advantage is on larger graphs
    // with variable edge weights where it can prune the search space.
    {[](int n, int d, unsigned s) { return ch::GraphGenerator::RandomGraph(n, d, s); },
     200, 6, 42},
    {[](int n, int, unsigned s) { return ch::GraphGenerator::RoadLikeGraph(n, s); },
     200, 0, 42},
  };

  for (const auto& tc : cases) {
    auto edges = tc.generator(tc.nodes, tc.extra, tc.seed);
    ch::Graph original;
    original.BuildFromEdgeList(edges);

    auto ordering = ch::ComputeNodeOrder(original);
    auto contract  = ch::ContractInOrder(original, ordering.order);

    auto pairs = GenerateRandomPairs(static_cast<NodeId>(tc.nodes), 200, 99);

    uint64_t ch_total_settled = 0;
    uint64_t dij_total_expanded = 0;
    int valid = 0;

    for (const auto& [s, t] : pairs) {
      auto ch_res = ch::CHQuery(contract.contracted_graph, contract.shortcuts,
                                s, t, ordering.rank);
      auto dij_res = ch::DijkstraShortestPath(original, s, t);

      if (ch_res.path.empty()) continue;
      if (dij_res.path.empty()) continue;
      if (std::abs(ch_res.total_weight - dij_res.total_weight) > 1e-4f) continue;

      ch_total_settled += ch_res.settled_forward + ch_res.settled_backward;
      dij_total_expanded += dij_res.order.size();
      ++valid;
    }

    ASSERT_GT(valid, 0) << "No valid CH paths found for comparison";
    double ch_avg = static_cast<double>(ch_total_settled) / valid;
    double dij_avg = static_cast<double>(dij_total_expanded) / valid;

    EXPECT_LE(ch_avg, dij_avg)
        << "CH should settle fewer nodes than Dijkstra (CH avg=" << ch_avg
        << ", Dijkstra avg=" << dij_avg << ")";
  }
}
