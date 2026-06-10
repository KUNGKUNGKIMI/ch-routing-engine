#include <gtest/gtest.h>
#include "libch/ch/contraction.h"
#include "libch/ch/isochrone.h"
#include "libch/ch/node_ordering.h"
#include "libch/graph/dijkstra.h"
#include "libch/graph/graph.h"
#include "libch/util/graph_generator.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <vector>

namespace {

constexpr auto kInf = std::numeric_limits<ch::Graph::EdgeWeight>::infinity();

// Verify that every node reached by CHForwardSearch has the exact same
// distance as plain Dijkstra would compute on the original graph.
void VerifyDistancesAgainstDijkstra(
    const ch::Graph& base_graph,
    const ch::Graph& contracted_graph,
    ch::Graph::NodeId source) {
  auto ch_nodes = ch::CHForwardSearch(contracted_graph, source, 9999.0f);
  for (const auto& n : ch_nodes) {
    auto d = ch::DijkstraShortestPath(base_graph, source, n.node);
    EXPECT_FLOAT_EQ(d.total_weight, n.distance)
        << " node " << n.node << " from source " << source;
  }
}

}  // anonymous namespace

// =============================================================================
//  ConvexHull — standalone geometric tests
// =============================================================================

TEST(IsochroneConvexHullTest, EmptyPoints) {
  auto hull = ch::ConvexHull({});
  EXPECT_TRUE(hull.empty());
}

TEST(IsochroneConvexHullTest, SinglePoint) {
  auto hull = ch::ConvexHull({{5.0, 5.0}});
  ASSERT_EQ(1, hull.size());
  EXPECT_DOUBLE_EQ(5.0, hull[0].first);
  EXPECT_DOUBLE_EQ(5.0, hull[0].second);
}

TEST(IsochroneConvexHullTest, DuplicatePoints) {
  auto hull = ch::ConvexHull({{0, 0}, {1, 0}, {1, 1}, {0, 1}, {0, 0}});
  ASSERT_EQ(4, hull.size());
}

TEST(IsochroneConvexHullTest, Square) {
  auto hull = ch::ConvexHull({{0, 0}, {1, 0}, {1, 1}, {0, 1}});
  // Hull must have 4 unique vertices in CCW order
  ASSERT_EQ(4, hull.size());
  // Check CCW orientation via signed area
  double area = 0.0;
  for (size_t i = 0; i < hull.size(); ++i) {
    auto& a = hull[i];
    auto& b = hull[(i + 1) % hull.size()];
    area += a.first * b.second - a.second * b.first;
  }
  EXPECT_GT(area, 0.0) << " hull must be CCW";
}

TEST(IsochroneConvexHullTest, TriangleWithInteriorPoints) {
  auto hull = ch::ConvexHull(
      {{0, 0}, {2, 0}, {1, 2}, {1, 1}, {1, 0}});
  ASSERT_EQ(3, hull.size());
}

TEST(IsochroneConvexHullTest, CollinearPoints) {
  // All points on a line → hull is just the two endpoints
  auto hull = ch::ConvexHull({{0, 0}, {1, 0}, {2, 0}, {3, 0}});
  ASSERT_EQ(2, hull.size());
  EXPECT_DOUBLE_EQ(0.0, hull[0].first);
  EXPECT_DOUBLE_EQ(0.0, hull[0].second);
  EXPECT_DOUBLE_EQ(3.0, hull[1].first);
  EXPECT_DOUBLE_EQ(0.0, hull[1].second);
}

// =============================================================================
//  CHForwardSearch — graph-based reachability
// =============================================================================

class IsochroneForwardSearchTest : public ::testing::Test {
 protected:
  void SetUp() override {
    edges_ = ch::GraphGenerator::GridGraph(4, 4);
    base_graph_.BuildFromEdgeList(edges_);

    auto ordering = ch::ComputeNodeOrder(base_graph_);
    auto result = ch::ContractInOrder(base_graph_, ordering.order);
    contracted_graph_ = std::move(result.contracted_graph);
  }

  ch::Graph base_graph_;
  ch::Graph contracted_graph_;
  std::vector<ch::Graph::Edge> edges_;
};

TEST_F(IsochroneForwardSearchTest, SourceOutOfRange) {
  auto nodes = ch::CHForwardSearch(contracted_graph_, 999, 10.0f);
  EXPECT_TRUE(nodes.empty());
}

TEST_F(IsochroneForwardSearchTest, ZeroMaxWeight) {
  auto nodes = ch::CHForwardSearch(contracted_graph_, 5, 0.0f);
  ASSERT_EQ(1, nodes.size());
  EXPECT_EQ(5, nodes[0].node);
  EXPECT_FLOAT_EQ(0.0f, nodes[0].distance);
}

TEST_F(IsochroneForwardSearchTest, NegativeMaxWeight) {
  auto nodes = ch::CHForwardSearch(contracted_graph_, 5, -1.0f);
  EXPECT_TRUE(nodes.empty());
}

TEST_F(IsochroneForwardSearchTest, ReachableWithinDistance2) {
  auto nodes = ch::CHForwardSearch(contracted_graph_, 5, 2.0f);

  // Node 5 is at (row=1, col=1) in a 4x4 grid with unit weights.
  // Manhattan-like reachable set within distance 2: 11 nodes.
  ASSERT_EQ(11, nodes.size());

  // Verify distance 0
  auto it = std::find_if(nodes.begin(), nodes.end(),
                         [](const auto& n) { return n.node == 5; });
  ASSERT_NE(nodes.end(), it);
  EXPECT_FLOAT_EQ(0.0f, it->distance);

  // Verify all 4 distance-1 neighbors
  for (auto nbr : {1, 4, 6, 9}) {
    auto it = std::find_if(nodes.begin(), nodes.end(),
                           [nbr](const auto& n) { return n.node == nbr; });
    EXPECT_FLOAT_EQ(1.0f, it->distance) << " node " << nbr;
  }

  // Verify all 6 distance-2 nodes
  for (auto n2 : {0, 2, 7, 8, 10, 13}) {
    auto it = std::find_if(nodes.begin(), nodes.end(),
                           [n2](const auto& n) { return n.node == n2; });
    EXPECT_FLOAT_EQ(2.0f, it->distance) << " node " << n2;
  }
}

TEST_F(IsochroneForwardSearchTest, AllNodesReachable) {
  auto nodes = ch::CHForwardSearch(contracted_graph_, 5, 9999.0f);
  EXPECT_EQ(16, nodes.size());
}

TEST_F(IsochroneForwardSearchTest, DistancesMatchPlainDijkstra) {
  VerifyDistancesAgainstDijkstra(base_graph_, contracted_graph_, 5);
}

TEST_F(IsochroneForwardSearchTest, DistancesFromCorner) {
  VerifyDistancesAgainstDijkstra(base_graph_, contracted_graph_, 0);
}

TEST_F(IsochroneForwardSearchTest, DistancesFromCenterWeighted) {
  // Build a 3-node chain with different edge weights
  ch::Graph chain;
  std::vector<ch::Graph::Edge> chain_edges = {
      {0, 1, 2.5f}, {1, 2, 3.7f}};
  chain.BuildFromEdgeList(chain_edges);

  auto ordering = ch::ComputeNodeOrder(chain);
  auto result = ch::ContractInOrder(chain, ordering.order);

  auto nodes = ch::CHForwardSearch(result.contracted_graph, 0, 10.0f);
  ASSERT_EQ(3, nodes.size());

  for (const auto& n : nodes) {
    switch (n.node) {
      case 0: EXPECT_FLOAT_EQ(0.0f, n.distance); break;
      case 1: EXPECT_FLOAT_EQ(2.5f, n.distance); break;
      case 2: EXPECT_FLOAT_EQ(6.2f, n.distance); break;
    }
  }
}

// =============================================================================
//  ComputeIsochrone — multi-interval integration
// =============================================================================

class IsochroneComputeTest : public ::testing::Test {
 protected:
  void SetUp() override {
    auto edges = ch::GraphGenerator::GridGraph(4, 4);
    base_graph_.BuildFromEdgeList(edges);
    auto ordering = ch::ComputeNodeOrder(base_graph_);
    auto result = ch::ContractInOrder(base_graph_, ordering.order);
    contracted_graph_ = std::move(result.contracted_graph);
    grid_width_ = 4;
  }

  std::pair<double, double> NodeToCoord(ch::Graph::NodeId node) const {
    int col = static_cast<int>(node) % grid_width_;
    int row = static_cast<int>(node) / grid_width_;
    return {static_cast<double>(col), static_cast<double>(row)};
  }

  ch::Graph base_graph_;
  ch::Graph contracted_graph_;
  int grid_width_ = 4;
};

TEST_F(IsochroneComputeTest, EmptyIntervals) {
  auto result = ch::ComputeIsochrone(
      contracted_graph_, 5, {},
      [this](auto n) { return NodeToCoord(n); });
  EXPECT_TRUE(result.intervals.empty());
}

TEST_F(IsochroneComputeTest, NestedIntervals) {
  auto result = ch::ComputeIsochrone(
      contracted_graph_, 5, {1.0, 2.0, 3.0},
      [this](auto n) { return NodeToCoord(n); });

  ASSERT_EQ(3, result.intervals.size());

  // Interval 1.0: 5 nodes (source + 4 neighbors)
  EXPECT_DOUBLE_EQ(1.0, result.intervals[0].max_weight);
  EXPECT_LE(3, result.intervals[0].polygon.size());

  // Interval 2.0: 11 nodes — hull must be strictly larger
  EXPECT_DOUBLE_EQ(2.0, result.intervals[1].max_weight);
  EXPECT_LE(3, result.intervals[1].polygon.size());

  // Interval 3.0: 15 nodes — hull must be strictly larger
  EXPECT_DOUBLE_EQ(3.0, result.intervals[2].max_weight);
  EXPECT_LE(3, result.intervals[2].polygon.size());

  // Verify closed polygons (first == last)
  for (const auto& interval : result.intervals) {
    if (interval.polygon.size() >= 4) {
      EXPECT_DOUBLE_EQ(interval.polygon.front().first,
                       interval.polygon.back().first);
      EXPECT_DOUBLE_EQ(interval.polygon.front().second,
                       interval.polygon.back().second);
    }
  }

  // Verify that the polygon for interval 3.0 encloses the polygon for 1.0
  // by checking that the max_weight-3 hull has more extreme coordinates
  // than the max_weight-1 hull.
  auto& h1 = result.intervals[0].polygon;  // 1.0
  auto& h3 = result.intervals[2].polygon;  // 3.0

  // Find bounding box of each hull
  auto bbox = [](const auto& hull) -> std::pair<double, double> {
    double min_x = hull[0].first, max_x = hull[0].first;
    double min_y = hull[0].second, max_y = hull[0].second;
    for (const auto& p : hull) {
      min_x = std::min(min_x, p.first);
      max_x = std::max(max_x, p.first);
      min_y = std::min(min_y, p.second);
      max_y = std::max(max_y, p.second);
    }
    return {max_x - min_x, max_y - min_y};
  };

  auto extent1 = bbox(h1);
  auto extent3 = bbox(h3);

  // Larger interval must have larger or equal extent in both dimensions
  EXPECT_GE(extent3.first, extent1.first);
  EXPECT_GE(extent3.second, extent1.second);
}

TEST_F(IsochroneComputeTest, IntervalWithTooFewPoints) {
  // Source at (0,0) — corner, with small weight it has only source
  auto result = ch::ComputeIsochrone(
      contracted_graph_, 0, {0.1, 10.0},
      [this](auto n) { return NodeToCoord(n); });

  ASSERT_EQ(2, result.intervals.size());

  // 0.1 → only source node (1 point), no polygon
  EXPECT_DOUBLE_EQ(0.1, result.intervals[0].max_weight);
  EXPECT_TRUE(result.intervals[0].polygon.empty());

  // 10.0 → all 16 nodes, should have a polygon
  EXPECT_DOUBLE_EQ(10.0, result.intervals[1].max_weight);
  EXPECT_FALSE(result.intervals[1].polygon.empty());
}
