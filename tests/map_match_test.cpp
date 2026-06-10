#include <gtest/gtest.h>
#include "libch/ch/map_match.h"
#include "libch/graph/graph.h"

#include <cmath>
#include <utility>
#include <vector>

namespace {

// ── Helper: build a horizontal line graph (4 nodes, 3 edges) ──────────────
std::pair<ch::Graph, std::vector<std::pair<double,double>>> BuildLineGraph() {
  ch::Graph g;
  std::vector<ch::Graph::Edge> edges = {
    {0, 1, 100.0f},
    {1, 2, 100.0f},
    {2, 3, 100.0f},
  };
  g.BuildFromEdgeList(edges);

  std::vector<std::pair<double,double>> coords = {
    {0.0, 0.0},     // node 0
    {0.0, 100.0},   // node 1
    {0.0, 200.0},   // node 2
    {0.0, 300.0},   // node 3
  };

  return {std::move(g), std::move(coords)};
}

// ── Helper: build a 3×3 grid graph (9 nodes, grid edges) ─────────────────
std::pair<ch::Graph, std::vector<std::pair<double,double>>> BuildGridGraph() {
  ch::Graph g;
  constexpr int W = 3;
  constexpr int H = 3;

  std::vector<ch::Graph::Edge> edges;
  for (int y = 0; y < H; ++y) {
    for (int x = 0; x < W; ++x) {
      auto u = static_cast<uint32_t>(y * W + x);
      if (x + 1 < W) {
        auto v = static_cast<uint32_t>(y * W + x + 1);
        edges.push_back({u, v, 100.0f});
      }
      if (y + 1 < H) {
        auto v = static_cast<uint32_t>((y + 1) * W + x);
        edges.push_back({u, v, 100.0f});
      }
    }
  }
  g.BuildFromEdgeList(edges);

  std::vector<std::pair<double,double>> coords(9);
  for (int y = 0; y < H; ++y) {
    for (int x = 0; x < W; ++x) {
      coords[y * W + x] = {static_cast<double>(y * 100),
                           static_cast<double>(x * 100)};
    }
  }

  return {std::move(g), std::move(coords)};
}

}  // anonymous namespace

// ============================================================================
// Exact trace match along a straight horizontal road
// ============================================================================
TEST(MapMatchTest, ExactMatchOnLine) {
  auto [graph, coords] = BuildLineGraph();

  std::vector<std::pair<double,double>> trace = {
    {0.0, 0.0}, {0.0, 100.0}, {0.0, 200.0}, {0.0, 300.0},
  };

  auto result = ch::MapMatch(graph, coords, trace, 50.0);

  EXPECT_GT(result.confidence, 0.5);
  EXPECT_EQ(4, result.matched_path.size());
  EXPECT_EQ(0, result.matched_path[0]);
  EXPECT_EQ(1, result.matched_path[1]);
  EXPECT_EQ(2, result.matched_path[2]);
  EXPECT_EQ(3, result.matched_path[3]);
  EXPECT_TRUE(result.unmatched_indices.empty());
}

// ============================================================================
// Offset trace: GPS points near but not exactly on the road
// ============================================================================
TEST(MapMatchTest, OffsetTraceMatches) {
  auto [graph, coords] = BuildLineGraph();

  // Points 30m from the centerline — still within max_gps_error (50m)
  std::vector<std::pair<double,double>> trace = {
    {30.0, 0.0}, {30.0, 100.0}, {30.0, 200.0}, {30.0, 300.0},
  };

  auto result = ch::MapMatch(graph, coords, trace, 50.0);

  EXPECT_FALSE(result.matched_path.empty());
  EXPECT_TRUE(result.unmatched_indices.empty());
  EXPECT_GT(result.confidence, 0.01);
}

// ============================================================================
// Outlier detection: one GPS point far from any road
// ============================================================================
TEST(MapMatchTest, OutlierDetection) {
  auto [graph, coords] = BuildLineGraph();

  // The third point is far from any edge
  std::vector<std::pair<double,double>> trace = {
    {0.0, 0.0}, {0.0, 100.0}, {5000.0, 5000.0}, {0.0, 300.0},
  };

  auto result = ch::MapMatch(graph, coords, trace, 50.0);

  ASSERT_FALSE(result.unmatched_indices.empty());
  EXPECT_EQ(1, result.unmatched_indices.size());
  EXPECT_EQ(2, result.unmatched_indices[0]);
}

// ============================================================================
// Empty trace
// ============================================================================
TEST(MapMatchTest, EmptyTrace) {
  auto [graph, coords] = BuildLineGraph();

  std::vector<std::pair<double,double>> trace;

  auto result = ch::MapMatch(graph, coords, trace, 50.0);

  EXPECT_TRUE(result.matched_path.empty());
  EXPECT_TRUE(result.unmatched_indices.empty());
  EXPECT_DOUBLE_EQ(0.0, result.confidence);
}

// ============================================================================
// Grid path with a turn at an intersection
// ============================================================================
TEST(MapMatchTest, GridTurnPath) {
  auto [graph, coords] = BuildGridGraph();

  // Trace: right along top row (0→1→2), then down (2→5→8)
  std::vector<std::pair<double,double>> trace = {
    {0.0, 0.0}, {0.0, 100.0}, {0.0, 200.0},
    {100.0, 200.0}, {200.0, 200.0},
  };

  auto result = ch::MapMatch(graph, coords, trace, 50.0);

  EXPECT_FALSE(result.matched_path.empty());
  EXPECT_TRUE(result.unmatched_indices.empty());
  EXPECT_EQ(0, result.matched_path.front());
  EXPECT_EQ(8, result.matched_path.back());
}

// ============================================================================
// All GPS points have no candidate edges (all far away)
// ============================================================================
TEST(MapMatchTest, AllPointsUnmatched) {
  auto [graph, coords] = BuildLineGraph();

  std::vector<std::pair<double,double>> trace = {
    {10000.0, 10000.0}, {20000.0, 20000.0},
  };

  auto result = ch::MapMatch(graph, coords, trace, 50.0);

  EXPECT_TRUE(result.matched_path.empty());
  EXPECT_EQ(2, result.unmatched_indices.size());
  EXPECT_DOUBLE_EQ(0.0, result.confidence);
}
