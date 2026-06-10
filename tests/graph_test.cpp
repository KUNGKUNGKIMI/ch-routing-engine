#include <gtest/gtest.h>
#include "libch/graph/dijkstra.h"
#include "libch/graph/graph.h"
#include "libch/graph/graph_io.h"
#include "libch/graph/serialization.h"
#include "libch/util/graph_generator.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <set>
#include <stdexcept>
#include <vector>

// =============================================================================
// Graph construction — empty graph
// =============================================================================
TEST(GraphTest, EmptyGraph) {
  ch::Graph g;
  EXPECT_EQ(0, g.num_nodes());
  EXPECT_EQ(0, g.num_edges());
}

// =============================================================================
// Build from undirected edges (each Edge creates TWO directed arcs)
// =============================================================================
TEST(GraphTest, BuildFromUndirectedEdges) {
  ch::Graph g;
  std::vector<ch::Graph::Edge> edges = {{0, 1, 1.0f}, {1, 2, 2.0f}, {0, 2, 3.0f}};
  g.BuildFromEdgeList(edges);

  // 3 undirected edges → 6 directed arcs
  EXPECT_EQ(3, g.num_nodes());
  EXPECT_EQ(6, g.num_edges());

  // Node 0 → Node 1, Node 2
  auto e0 = g.edges(0);
  ASSERT_EQ(2, e0.size());
  EXPECT_EQ(1, e0[0].target);
  EXPECT_FLOAT_EQ(1.0f, e0[0].weight);
  EXPECT_EQ(2, e0[1].target);
  EXPECT_FLOAT_EQ(3.0f, e0[1].weight);

  // Node 1 → Node 0, Node 2
  auto e1 = g.edges(1);
  ASSERT_EQ(2, e1.size());
  EXPECT_EQ(0, e1[0].target);
  EXPECT_FLOAT_EQ(1.0f, e1[0].weight);
  EXPECT_EQ(2, e1[1].target);
  EXPECT_FLOAT_EQ(2.0f, e1[1].weight);

  // Node 2 → Node 0, Node 1
  auto e2 = g.edges(2);
  ASSERT_EQ(2, e2.size());
  EXPECT_EQ(0, e2[0].target);
  EXPECT_FLOAT_EQ(3.0f, e2[0].weight);
  EXPECT_EQ(1, e2[1].target);
  EXPECT_FLOAT_EQ(2.0f, e2[1].weight);
}

// =============================================================================
// Build from directed edges (creates only specified arcs)
// =============================================================================
TEST(GraphTest, BuildFromDirectedEdges) {
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges = {{0, 1, 1.0f}, {1, 2, 2.0f}};
  g.BuildFromEdgeList(edges);

  EXPECT_EQ(3, g.num_nodes());
  EXPECT_EQ(2, g.num_edges());

  // Node 0 → Node 1 only
  auto e0 = g.edges(0);
  ASSERT_EQ(1, e0.size());
  EXPECT_EQ(1, e0[0].target);

  // Node 1 → Node 2 only
  auto e1 = g.edges(1);
  ASSERT_EQ(1, e1.size());
  EXPECT_EQ(2, e1[0].target);

  // Node 2 has no outgoing
  EXPECT_EQ(0, g.edges(2).size());
}

// =============================================================================
// Self-loop detection
// =============================================================================
TEST(GraphTest, SelfLoopThrowsForUndirected) {
  ch::Graph g;
  std::vector<ch::Graph::Edge> edges = {{0, 0, 1.0f}};
  EXPECT_THROW(g.BuildFromEdgeList(edges), std::invalid_argument);
}

TEST(GraphTest, SelfLoopThrowsForDirected) {
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges = {{1, 1, 1.0f}};
  EXPECT_THROW(g.BuildFromEdgeList(edges), std::invalid_argument);
}

// =============================================================================
// Duplicate edge detection
// =============================================================================
TEST(GraphTest, DuplicateUndirectedEdgeThrows) {
  ch::Graph g;
  std::vector<ch::Graph::Edge> edges = {{0, 1, 1.0f}, {0, 1, 2.0f}};
  EXPECT_THROW(g.BuildFromEdgeList(edges), std::invalid_argument);
}

TEST(GraphTest, DuplicateDirectedEdgeThrows) {
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges = {{0, 1, 1.0f}, {0, 1, 2.0f}};
  EXPECT_THROW(g.BuildFromEdgeList(edges), std::invalid_argument);
}

// Edge that is duplicate reverse is NOT a duplicate for directed
TEST(GraphTest, ReverseDirectedEdgeIsNotDuplicate) {
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges = {{0, 1, 1.0f}, {1, 0, 2.0f}};
  EXPECT_NO_THROW(g.BuildFromEdgeList(edges));
  EXPECT_EQ(2, g.num_edges());
}

// =============================================================================
// num_nodes returns max node id + 1
// =============================================================================
TEST(GraphTest, NonContiguousNodeIds) {
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges = {{0, 5, 1.0f}};
  g.BuildFromEdgeList(edges);

  EXPECT_EQ(6, g.num_nodes());  // max id (5) + 1
  EXPECT_EQ(1, g.num_edges());
}

// =============================================================================
// Edge accessors: target() and weight()
// =============================================================================
TEST(GraphTest, EdgeAccessors) {
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges = {{0, 1, 10.0f}, {1, 2, 20.0f}};
  g.BuildFromEdgeList(edges);

  EXPECT_EQ(1, g.target(0));
  EXPECT_FLOAT_EQ(10.0f, g.weight(0));
  EXPECT_EQ(2, g.target(1));
  EXPECT_FLOAT_EQ(20.0f, g.weight(1));
}

// =============================================================================
// CSR iteration support: node_begin / node_end
// =============================================================================
TEST(GraphTest, CSRNodeIteration) {
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges = {{0, 1, 1.0f}, {0, 2, 2.0f}};
  g.BuildFromEdgeList(edges);

  EXPECT_EQ(0, g.node_begin(0));
  EXPECT_EQ(2, g.node_end(0));
  // Node 1 has no outgoing edges
  EXPECT_EQ(2, g.node_begin(1));
  EXPECT_EQ(2, g.node_end(1));
  // Node 2 has no outgoing edges
  EXPECT_EQ(2, g.node_begin(2));
  EXPECT_EQ(2, g.node_end(2));
}

TEST(GraphTest, CSRNodeIterationUndirected) {
  ch::Graph g;
  std::vector<ch::Graph::Edge> edges = {{0, 1, 1.0f}, {1, 2, 2.0f}};
  g.BuildFromEdgeList(edges);

  // edges: (0,1) creates arcs 0→1 and 1→0; (1,2) creates arcs 1→2 and 2→1
  // Node 0: 0→1 (1 arc)
  // Node 1: 1→0, 1→2 (2 arcs)
  // Node 2: 2→1 (1 arc)
  EXPECT_EQ(4, g.num_edges());  // 2 undirected = 4 directed

  EXPECT_EQ(0, g.node_begin(0));
  EXPECT_EQ(1, g.node_end(0));
  EXPECT_EQ(1, g.node_begin(1));
  EXPECT_EQ(3, g.node_end(1));
  EXPECT_EQ(3, g.node_begin(2));
  EXPECT_EQ(4, g.node_end(2));
}

// =============================================================================
// UpdateEdgeWeight
// =============================================================================
TEST(GraphTest, UpdateEdgeWeight) {
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges = {{0, 1, 1.0f}};
  g.BuildFromEdgeList(edges);

  g.UpdateEdgeWeight(0, 99.0f);
  EXPECT_FLOAT_EQ(99.0f, g.weight(0));

  // Verify the incident edge view also reflects the update
  auto incident = g.edges(0);
  ASSERT_EQ(1, incident.size());
  EXPECT_FLOAT_EQ(99.0f, incident[0].weight);
}

// =============================================================================
// Sorted order per node (targets sorted by NodeId)
// =============================================================================
TEST(GraphTest, TargetsSortedPerNode) {
  ch::Graph g;
  // Insert in arbitrary order — CSR must sort per node
  std::vector<ch::Graph::DirectedEdge> edges = {
      {0, 3, 1.0f}, {0, 1, 2.0f}, {0, 2, 3.0f}, {1, 0, 4.0f}, {1, 5, 5.0f}};
  g.BuildFromEdgeList(edges);

  auto incident0 = g.edges(0);
  ASSERT_EQ(3, incident0.size());
  EXPECT_EQ(1, incident0[0].target);
  EXPECT_EQ(2, incident0[1].target);
  EXPECT_EQ(3, incident0[2].target);

  auto incident1 = g.edges(1);
  ASSERT_EQ(2, incident1.size());
  EXPECT_EQ(0, incident1[0].target);
  EXPECT_EQ(5, incident1[1].target);
}

// =============================================================================
// Edge IDs are consistent between accessors
// =============================================================================
TEST(GraphTest, EdgeIdConsistency) {
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges = {{0, 1, 1.0f}, {0, 2, 2.0f}};
  g.BuildFromEdgeList(edges);

  auto incident = g.edges(0);
  for (const auto& ie : incident) {
    EXPECT_EQ(ie.target, g.target(ie.id));
    EXPECT_FLOAT_EQ(ie.weight, g.weight(ie.id));
  }
}

// =============================================================================
// Graph with single node and edges to itself (not self-loop, different nodes)
// =============================================================================
TEST(GraphTest, SingleNodeNoEdges) {
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges = {{0, 1, 1.0f}};
  g.BuildFromEdgeList(edges);

  // Node 0 is not isolated but node 0 connects to node 1
  EXPECT_EQ(2, g.num_nodes());
  EXPECT_EQ(1, g.num_edges());
}

// =============================================================================
// Build with no edges is valid
// =============================================================================
TEST(GraphTest, BuildWithEmptyEdgeList) {
  ch::Graph g;
  g.BuildFromEdgeList(std::vector<ch::Graph::Edge>());
  EXPECT_EQ(0, g.num_nodes());
  EXPECT_EQ(0, g.num_edges());
}

// =============================================================================
// Many edges
// =============================================================================
TEST(GraphTest, ManyEdges) {
  ch::Graph g;
  constexpr size_t N = 100;
  std::vector<ch::Graph::DirectedEdge> edges;
  for (size_t i = 0; i < N; ++i) {
    edges.push_back({static_cast<uint32_t>(i), static_cast<uint32_t>(i + 1), static_cast<float>(i)});
  }
  g.BuildFromEdgeList(edges);

  EXPECT_EQ(N + 1, g.num_nodes());  // 0..N
  EXPECT_EQ(N, g.num_edges());

  // Verify edges
  for (size_t i = 0; i < N; ++i) {
    EXPECT_EQ(static_cast<uint32_t>(i + 1), g.target(static_cast<ch::Graph::EdgeId>(i)));
    EXPECT_FLOAT_EQ(static_cast<float>(i), g.weight(static_cast<ch::Graph::EdgeId>(i)));
  }
}

// =============================================================================
// Duplicate detection for reversed undirected edges
// For undirected, Edge(0,1) and Edge(1,0) are the SAME edge
// =============================================================================
TEST(GraphTest, ReverseUndirectedEdgeIsDuplicate) {
  ch::Graph g;
  std::vector<ch::Graph::Edge> edges = {{0, 1, 1.0f}, {1, 0, 2.0f}};
  EXPECT_THROW(g.BuildFromEdgeList(edges), std::invalid_argument);
}

// =============================================================================
// Memory-mappable layout - verify IncidentEdge has no padding
// =============================================================================
TEST(GraphTest, IncidentEdgeIsPacked) {
  EXPECT_EQ(sizeof(ch::Graph::NodeId) + sizeof(ch::Graph::EdgeWeight) + sizeof(ch::Graph::EdgeId),
            sizeof(ch::Graph::IncidentEdge));
}

// =============================================================================
// Multiple builds reset the graph
// =============================================================================
TEST(GraphTest, BuildTwiceResets) {
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges1 = {{0, 1, 1.0f}};
  g.BuildFromEdgeList(edges1);
  EXPECT_EQ(2, g.num_nodes());
  EXPECT_EQ(1, g.num_edges());

  std::vector<ch::Graph::DirectedEdge> edges2 = {{2, 3, 2.0f}};
  g.BuildFromEdgeList(edges2);
  EXPECT_EQ(4, g.num_nodes());  // max(2,3)+1 = 4
  EXPECT_EQ(1, g.num_edges());
  EXPECT_EQ(3, g.target(0));
}

// =============================================================================
// GraphGenerator — GridGraph
// =============================================================================
TEST(GraphGeneratorTest, GridGraph_2x2) {
  auto edges = ch::GraphGenerator::GridGraph(2, 2);
  ch::Graph g;
  g.BuildFromEdgeList(edges);

  // 2x2 = 4 nodes
  EXPECT_EQ(4, g.num_nodes());
  // Grid edges: (0→1), (0→2), (1→3), (2→3) = 4 undirected → 8 directed
  EXPECT_EQ(8, g.num_edges());
}

TEST(GraphGeneratorTest, GridGraph_3x4) {
  auto edges = ch::GraphGenerator::GridGraph(3, 4);
  ch::Graph g;
  g.BuildFromEdgeList(edges);

  EXPECT_EQ(12, g.num_nodes());
  // Horizontal edges: 3 * (4-1) * 2 = 18 directed
  // Vertical edges:   (3-1) * 4 * 2 = 16 directed
  // Total: 34 directed
  EXPECT_EQ(34, g.num_edges());
}

TEST(GraphGeneratorTest, GridGraph_1x1) {
  auto edges = ch::GraphGenerator::GridGraph(1, 1);
  // No edges → BuildFromEdgeList produces 0 nodes (no max id)
  EXPECT_EQ(0u, edges.size());
}

TEST(GraphGeneratorTest, GridGraph_1xN) {
  auto edges = ch::GraphGenerator::GridGraph(1, 5);
  ch::Graph g;
  g.BuildFromEdgeList(edges);

  EXPECT_EQ(5, g.num_nodes());
  // 1 row, 5 cols: 4 horizontal edges → 8 directed
  EXPECT_EQ(8, g.num_edges());
}

TEST(GraphGeneratorTest, GridGraph_Connectivity) {
  // DFS from (0,0) must visit all nodes
  auto edges = ch::GraphGenerator::GridGraph(10, 10);
  ch::Graph g;
  g.BuildFromEdgeList(edges);

  std::vector<bool> visited(g.num_nodes(), false);
  std::vector<uint32_t> stack = {0};
  visited[0] = true;
  while (!stack.empty()) {
    auto u = stack.back();
    stack.pop_back();
    for (auto& ie : g.edges(u)) {
      if (!visited[ie.target]) {
        visited[ie.target] = true;
        stack.push_back(ie.target);
      }
    }
  }

  for (uint32_t i = 0; i < g.num_nodes(); ++i) {
    EXPECT_TRUE(visited[i]) << "Node " << i << " not reachable from (0,0)";
  }
}

TEST(GraphGeneratorTest, GridGraph_UnitWeights) {
  auto edges = ch::GraphGenerator::GridGraph(3, 3);
  ch::Graph g;
  g.BuildFromEdgeList(edges);

  for (uint32_t u = 0; u < g.num_nodes(); ++u) {
    for (auto& ie : g.edges(u)) {
      EXPECT_FLOAT_EQ(1.0f, ie.weight);
    }
  }
}

// =============================================================================
// GraphGenerator — RandomGraph
// =============================================================================
TEST(GraphGeneratorTest, RandomGraph_Basic) {
  auto edges = ch::GraphGenerator::RandomGraph(10, 3, 42);
  ch::Graph g;
  g.BuildFromEdgeList(edges);

  EXPECT_EQ(10, g.num_nodes());
  // No self-loops
  for (auto& e : edges) {
    EXPECT_NE(e.from, e.to) << "Self-loop detected";
  }
}

TEST(GraphGeneratorTest, RandomGraph_DeterministicSeed) {
  auto e1 = ch::GraphGenerator::RandomGraph(20, 4, 123);
  auto e2 = ch::GraphGenerator::RandomGraph(20, 4, 123);
  ASSERT_EQ(e1.size(), e2.size());
  for (size_t i = 0; i < e1.size(); ++i) {
    EXPECT_EQ(e1[i].from, e2[i].from);
    EXPECT_EQ(e1[i].to, e2[i].to);
    EXPECT_FLOAT_EQ(e1[i].weight, e2[i].weight);
  }
}

TEST(GraphGeneratorTest, RandomGraph_DifferentSeed) {
  auto e1 = ch::GraphGenerator::RandomGraph(20, 4, 123);
  auto e2 = ch::GraphGenerator::RandomGraph(20, 4, 456);
  // Very unlikely to produce identical edges with different seeds
  bool same = (e1.size() == e2.size());
  if (same) {
    for (size_t i = 0; i < e1.size(); ++i) {
      if (e1[i].from != e2[i].from || e1[i].to != e2[i].to) {
        same = false;
        break;
      }
    }
  }
  EXPECT_FALSE(same) << "Different seeds produced identical graphs";
}

TEST(GraphGeneratorTest, RandomGraph_Connectivity) {
  // avg_degree >= 2 should produce a connected graph
  auto edges = ch::GraphGenerator::RandomGraph(50, 3, 42);
  ch::Graph g;
  g.BuildFromEdgeList(edges);

  std::vector<bool> visited(g.num_nodes(), false);
  std::vector<uint32_t> stack = {0};
  visited[0] = true;
  while (!stack.empty()) {
    auto u = stack.back();
    stack.pop_back();
    for (auto& ie : g.edges(u)) {
      if (!visited[ie.target]) {
        visited[ie.target] = true;
        stack.push_back(ie.target);
      }
    }
  }

  for (uint32_t i = 0; i < g.num_nodes(); ++i) {
    EXPECT_TRUE(visited[i]) << "Node " << i << " not reachable";
  }
}

TEST(GraphGeneratorTest, RandomGraph_WeightsInRange) {
  auto edges = ch::GraphGenerator::RandomGraph(30, 4, 42);
  for (auto& e : edges) {
    EXPECT_GE(e.weight, 1.0f);
    EXPECT_LE(e.weight, 10.0f);
  }
}

// =============================================================================
// GraphGenerator — RoadLikeGraph
// =============================================================================
TEST(GraphGeneratorTest, RoadLikeGraph_Basic) {
  auto edges = ch::GraphGenerator::RoadLikeGraph(20, 42);
  ch::Graph g;
  g.BuildFromEdgeList(edges);

  EXPECT_EQ(20, g.num_nodes());
  // No self-loops
  for (auto& e : edges) {
    EXPECT_NE(e.from, e.to) << "Self-loop detected";
  }
}

TEST(GraphGeneratorTest, RoadLikeGraph_Deterministic) {
  auto e1 = ch::GraphGenerator::RoadLikeGraph(30, 99);
  auto e2 = ch::GraphGenerator::RoadLikeGraph(30, 99);
  ASSERT_EQ(e1.size(), e2.size());
  for (size_t i = 0; i < e1.size(); ++i) {
    EXPECT_EQ(e1[i].from, e2[i].from);
    EXPECT_EQ(e1[i].to, e2[i].to);
  }
}

TEST(GraphGeneratorTest, RoadLikeGraph_Connectivity) {
  auto edges = ch::GraphGenerator::RoadLikeGraph(50, 42);
  ch::Graph g;
  g.BuildFromEdgeList(edges);

  std::vector<bool> visited(g.num_nodes(), false);
  std::vector<uint32_t> stack = {0};
  visited[0] = true;
  while (!stack.empty()) {
    auto u = stack.back();
    stack.pop_back();
    for (auto& ie : g.edges(u)) {
      if (!visited[ie.target]) {
        visited[ie.target] = true;
        stack.push_back(ie.target);
      }
    }
  }

  for (uint32_t i = 0; i < g.num_nodes(); ++i) {
    EXPECT_TRUE(visited[i]) << "Node " << i << " not reachable";
  }
}

TEST(GraphGeneratorTest, RoadLikeGraph_PositiveWeights) {
  auto edges = ch::GraphGenerator::RoadLikeGraph(30, 42);
  for (auto& e : edges) {
    EXPECT_GT(e.weight, 0.0f) << "Non-positive weight for edge " << e.from << "→" << e.to;
  }
}

// =============================================================================
// GraphGenerator — PathologicalGraph
// =============================================================================
TEST(GraphGeneratorTest, PathologicalGraph_Basic) {
  auto edges = ch::GraphGenerator::PathologicalGraph(5);
  ch::Graph g;
  g.BuildFromEdgeList(edges);

  EXPECT_EQ(5, g.num_nodes());
  // Fully connected: each of 5 nodes connects to 4 others
  // Undirected edges: 5*4/2 = 10 → 20 directed
  EXPECT_EQ(20, g.num_edges());
}

TEST(GraphGeneratorTest, PathologicalGraph_EdgeCount) {
  constexpr int N = 10;
  auto edges = ch::GraphGenerator::PathologicalGraph(N);
  ch::Graph g;
  g.BuildFromEdgeList(edges);

  // Fully connected: N*(N-1)/2 undirected edges → N*(N-1) directed
  EXPECT_EQ(N * (N - 1), g.num_edges());
}

TEST(GraphGeneratorTest, PathologicalGraph_UnitWeights) {
  auto edges = ch::GraphGenerator::PathologicalGraph(6);
  for (auto& e : edges) {
    EXPECT_FLOAT_EQ(1.0f, e.weight);
  }
}

TEST(GraphGeneratorTest, PathologicalGraph_NoSelfLoops) {
  auto edges = ch::GraphGenerator::PathologicalGraph(8);
  for (auto& e : edges) {
    EXPECT_NE(e.from, e.to) << "Self-loop detected";
  }
}

TEST(GraphGeneratorTest, PathologicalGraph_AllPairs) {
  auto edges = ch::GraphGenerator::PathologicalGraph(4);
  // Check every pair (i,j) with i<j appears exactly once
  std::set<std::pair<uint32_t, uint32_t>> pairs;
  for (auto& e : edges) {
    auto a = e.from;
    auto b = e.to;
    if (a > b) std::swap(a, b);
    pairs.insert({a, b});
  }
  EXPECT_EQ(6u, pairs.size());  // 4*3/2 = 6
  for (uint32_t i = 0; i < 4; ++i) {
    for (uint32_t j = i + 1; j < 4; ++j) {
      EXPECT_TRUE(pairs.count({i, j})) << "Missing pair (" << i << "," << j << ")";
    }
  }
}

// =============================================================================
// Dijkstra — Reference Shortest Path (Baseline)
// =============================================================================
TEST(DijkstraTest, GridGraph_4x4_ShortestPath) {
  // 4×4 grid from (0,0) to (3,3): 6 edges of weight 1 each = total 6
  auto edges = ch::GraphGenerator::GridGraph(4, 4);
  ch::Graph g;
  g.BuildFromEdgeList(edges);

  // Node mapping: (x,y) → y*width + x, so (0,0)→0, (3,3)→15
  auto result = ch::DijkstraShortestPath(g, 0, 15);

  // Must be reachable
  EXPECT_FALSE(result.path.empty());
  EXPECT_LT(result.total_weight, std::numeric_limits<ch::Graph::EdgeWeight>::infinity());

  // Shortest path in a 4×4 grid from top-left to bottom-right is 6 edges
  // (3 right + 3 down, in any order, each weight 1)
  EXPECT_EQ(7u, result.path.size());       // 7 nodes = 6 edges
  EXPECT_FLOAT_EQ(6.0f, result.total_weight);

  // Path must start at source and end at target
  EXPECT_EQ(0u, result.path.front());
  EXPECT_EQ(15u, result.path.back());

  // Path must exist — every consecutive pair must be an actual edge in the graph
  for (size_t i = 0; i + 1 < result.path.size(); ++i) {
    ch::Graph::NodeId u = result.path[i];
    ch::Graph::NodeId v = result.path[i + 1];
    bool found = false;
    for (auto& ie : g.edges(u)) {
      if (ie.target == v) {
        found = true;
        break;
      }
    }
    EXPECT_TRUE(found) << "Edge " << u << "→" << v << " does not exist in graph";
  }

  // Order vector should not be empty and should include the target
  EXPECT_FALSE(result.order.empty());
  EXPECT_TRUE(std::find(result.order.begin(), result.order.end(), 15) != result.order.end());
}

TEST(DijkstraTest, RandomGraph_VerifyPath) {
  // Random connected graph — verify every edge in the result path exists
  auto edges = ch::GraphGenerator::RandomGraph(100, 4, 42);
  ch::Graph g;
  g.BuildFromEdgeList(edges);

  auto result = ch::DijkstraShortestPath(g, 0, 99);

  ASSERT_FALSE(result.path.empty());
  ASSERT_GE(result.path.size(), 2u);  // at least source and target

  // Check path endpoints
  EXPECT_EQ(0u, result.path.front());
  EXPECT_EQ(99u, result.path.back());

  // Verify every consecutive pair is an actual edge in the graph
  for (size_t i = 0; i + 1 < result.path.size(); ++i) {
    ch::Graph::NodeId u = result.path[i];
    ch::Graph::NodeId v = result.path[i + 1];
    bool found = false;
    for (auto& ie : g.edges(u)) {
      if (ie.target == v) {
        found = true;
        break;
      }
    }
    EXPECT_TRUE(found) << "Edge " << u << "→" << v << " does not exist in graph";
  }

  // Total weight must be positive (all edges have weight ≥ 1)
  EXPECT_GT(result.total_weight, 0.0f);
  EXPECT_LT(result.total_weight, std::numeric_limits<ch::Graph::EdgeWeight>::infinity());
}

TEST(DijkstraTest, SameSourceAndTarget) {
  ch::Graph g;
  std::vector<ch::Graph::Edge> edges = {{0, 1, 5.0f}, {1, 2, 3.0f}};
  g.BuildFromEdgeList(edges);

  auto result = ch::DijkstraShortestPath(g, 1, 1);

  ASSERT_EQ(1u, result.path.size());
  EXPECT_EQ(1u, result.path[0]);
  EXPECT_FLOAT_EQ(0.0f, result.total_weight);
}

TEST(DijkstraTest, UnreachableTarget) {
  // Two disconnected components
  ch::Graph g;
  std::vector<ch::Graph::Edge> edges = {{0, 1, 1.0f}, {2, 3, 1.0f}};
  g.BuildFromEdgeList(edges);

  auto result = ch::DijkstraShortestPath(g, 0, 2);

  EXPECT_TRUE(result.path.empty());
  EXPECT_EQ(std::numeric_limits<ch::Graph::EdgeWeight>::infinity(), result.total_weight);
}

TEST(DijkstraTest, VisitationOrder) {
  // Graph: 0→1 (w=5), 0→2 (w=1), 2→1 (w=1), 2→3 (w=1)
  // Dijkstra from 0 to 1:
  //   Pop 0 (dist=0) → push (5,1), (1,2)
  //   Pop 2 (dist=1) → push (2,1), (2,3)
  //   Pop 1 (dist=2) → target reached, stop
  // Order: [0, 2, 1]
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges = {
      {0, 1, 5.0f}, {0, 2, 1.0f}, {2, 1, 1.0f}, {2, 3, 1.0f}};
  g.BuildFromEdgeList(edges);

  auto result = ch::DijkstraShortestPath(g, 0, 1);

  ASSERT_EQ(3u, result.path.size());
  EXPECT_EQ(0u, result.path[0]);
  EXPECT_EQ(2u, result.path[1]);  // path goes via node 2
  EXPECT_EQ(1u, result.path[2]);
  EXPECT_FLOAT_EQ(2.0f, result.total_weight);

  // Order: 0 popped first, then 2, then 1 (target found)
  ASSERT_EQ(3u, result.order.size());
  EXPECT_EQ(0u, result.order[0]);
  EXPECT_EQ(2u, result.order[1]);
  EXPECT_EQ(1u, result.order[2]);
}

TEST(DijkstraTest, MaxWeightBound) {
  // Graph: 0→1 (w=5), 0→2 (w=1), 2→1 (w=1)
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges = {
      {0, 1, 5.0f}, {0, 2, 1.0f}, {2, 1, 1.0f}};
  g.BuildFromEdgeList(edges);

  // With max_weight=10, path via 0→2→1 (weight=2) should be found
  auto result_loose = ch::DijkstraShortestPath(g, 0, 1, 10.0f);
  ASSERT_FALSE(result_loose.path.empty());
  EXPECT_FLOAT_EQ(2.0f, result_loose.total_weight);
  EXPECT_EQ(3u, result_loose.path.size());

  // With max_weight=1, no path should be found (shortest path is 2.0 > 1.0)
  auto result_tight = ch::DijkstraShortestPath(g, 0, 1, 1.0f);
  EXPECT_TRUE(result_tight.path.empty());
  EXPECT_EQ(std::numeric_limits<ch::Graph::EdgeWeight>::infinity(), result_tight.total_weight);

  // With max_weight=2 exactly, path should be found
  auto result_exact = ch::DijkstraShortestPath(g, 0, 1, 2.0f);
  ASSERT_FALSE(result_exact.path.empty());
  EXPECT_FLOAT_EQ(2.0f, result_exact.total_weight);
}

TEST(DijkstraTest, MultiplePaths) {
  // Graph with multiple paths of different lengths
  // 0→1 (w=10), 0→2 (w=1), 2→3 (w=1), 3→1 (w=1)
  // Shortest: 0→2→3→1 (weight=3)
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges = {
      {0, 1, 10.0f}, {0, 2, 1.0f}, {2, 3, 1.0f}, {3, 1, 1.0f}};
  g.BuildFromEdgeList(edges);

  auto result = ch::DijkstraShortestPath(g, 0, 1);

  ASSERT_FALSE(result.path.empty());
  EXPECT_FLOAT_EQ(3.0f, result.total_weight);
  EXPECT_EQ(4u, result.path.size());
  EXPECT_EQ(0u, result.path[0]);
  EXPECT_EQ(2u, result.path[1]);
  EXPECT_EQ(3u, result.path[2]);
  EXPECT_EQ(1u, result.path[3]);
}

// =============================================================================
// Serialization — Round-trip small graph
// =============================================================================
TEST(GraphSerializationTest, RoundTripSmall) {
  ch::Graph original;
  std::vector<ch::Graph::DirectedEdge> edges = {
      {0, 1, 1.0f}, {1, 2, 2.0f}, {0, 3, 3.0f}};
  original.BuildFromEdgeList(edges);

  auto data = ch::SerializeGraph(original);
  ch::Graph restored = ch::DeserializeGraph(data);

  EXPECT_EQ(original.num_nodes(), restored.num_nodes());
  EXPECT_EQ(original.num_edges(), restored.num_edges());
}

// =============================================================================
// Serialization — Content verification (undirected edges)
// =============================================================================
TEST(GraphSerializationTest, RoundTripContent) {
  ch::Graph original;
  std::vector<ch::Graph::Edge> edges = {
      {0, 1, 1.0f}, {1, 2, 2.0f}, {2, 0, 3.0f}};
  original.BuildFromEdgeList(edges);

  auto data = ch::SerializeGraph(original);
  ch::Graph restored = ch::DeserializeGraph(data);

  ASSERT_EQ(original.num_nodes(), restored.num_nodes());
  ASSERT_EQ(original.num_edges(), restored.num_edges());

  for (uint32_t u = 0; u < original.num_nodes(); ++u) {
    auto orig_edges = original.edges(u);
    auto rest_edges = restored.edges(u);
    ASSERT_EQ(orig_edges.size(), rest_edges.size());

    // Sort both by target for comparison
    std::vector<ch::Graph::IncidentEdge> orig_sorted(orig_edges.begin(),
                                                      orig_edges.end());
    std::vector<ch::Graph::IncidentEdge> rest_sorted(rest_edges.begin(),
                                                      rest_edges.end());
    auto by_target = [](const ch::Graph::IncidentEdge& a,
                        const ch::Graph::IncidentEdge& b) {
      return a.target < b.target;
    };
    std::sort(orig_sorted.begin(), orig_sorted.end(), by_target);
    std::sort(rest_sorted.begin(), rest_sorted.end(), by_target);

    for (size_t i = 0; i < orig_sorted.size(); ++i) {
      EXPECT_EQ(orig_sorted[i].target, rest_sorted[i].target)
          << "Node " << u << " edge " << i;
      EXPECT_FLOAT_EQ(orig_sorted[i].weight, rest_sorted[i].weight)
          << "Node " << u << " edge " << i;
    }
  }
}

// =============================================================================
// Serialization — Content verification (directed edges)
// =============================================================================
TEST(GraphSerializationTest, RoundTripDirected) {
  ch::Graph original;
  std::vector<ch::Graph::DirectedEdge> edges = {
      {0, 1, 1.0f}, {0, 2, 2.0f}, {1, 2, 3.0f}};
  original.BuildFromEdgeList(edges);

  auto data = ch::SerializeGraph(original);
  ch::Graph restored = ch::DeserializeGraph(data);

  ASSERT_EQ(original.num_nodes(), restored.num_nodes());
  ASSERT_EQ(original.num_edges(), restored.num_edges());

  // Directed edges preserve exact order
  for (uint32_t u = 0; u < original.num_nodes(); ++u) {
    auto orig_edges = original.edges(u);
    auto rest_edges = restored.edges(u);
    ASSERT_EQ(orig_edges.size(), rest_edges.size());
    for (size_t i = 0; i < orig_edges.size(); ++i) {
      EXPECT_EQ(orig_edges[i].target, rest_edges[i].target);
      EXPECT_FLOAT_EQ(orig_edges[i].weight, rest_edges[i].weight);
    }
  }
}

// =============================================================================
// Serialization — Checksum validation (flip a payload byte)
// =============================================================================
TEST(GraphSerializationTest, ChecksumValidation) {
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges = {{0, 1, 1.0f}};
  g.BuildFromEdgeList(edges);

  auto data = ch::SerializeGraph(g);
  // Valid data should deserialize
  EXPECT_NO_THROW(ch::DeserializeGraph(data));

  // Flip a byte in the payload (after header)
  data[sizeof(ch::GraphHeader) + 1] ^= 0xFF;
  EXPECT_THROW(ch::DeserializeGraph(data), std::runtime_error);
}

// =============================================================================
// Serialization — Bad magic
// =============================================================================
TEST(GraphSerializationTest, BadMagic) {
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges = {{0, 1, 1.0f}};
  g.BuildFromEdgeList(edges);

  auto data = ch::SerializeGraph(g);
  data[0] = 'X';  // corrupt magic
  EXPECT_THROW(ch::DeserializeGraph(data), std::runtime_error);
}

// =============================================================================
// Serialization — Version mismatch
// =============================================================================
TEST(GraphSerializationTest, VersionMismatch) {
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges = {{0, 1, 1.0f}};
  g.BuildFromEdgeList(edges);

  auto data = ch::SerializeGraph(g);
  // Version is at bytes 4-7 (after 4-byte magic)
  auto* version_ptr = reinterpret_cast<uint32_t*>(data.data() + 4);
  *version_ptr = 99;
  EXPECT_THROW(ch::DeserializeGraph(data), std::runtime_error);
}

// =============================================================================
// Serialization — Empty graph
// =============================================================================
TEST(GraphSerializationTest, EmptyGraph) {
  ch::Graph g;  // default-constructed, empty

  auto data = ch::SerializeGraph(g);
  ch::Graph restored = ch::DeserializeGraph(data);

  EXPECT_EQ(0u, restored.num_nodes());
  EXPECT_EQ(0u, restored.num_edges());
}

// =============================================================================
// Serialization — Large round-trip (RoadLikeGraph)
// =============================================================================
TEST(GraphSerializationTest, LargeRoundTrip) {
  auto edges = ch::GraphGenerator::RoadLikeGraph(10000);
  ch::Graph original;
  original.BuildFromEdgeList(edges);

  auto data = ch::SerializeGraph(original);
  ch::Graph restored = ch::DeserializeGraph(data);

  EXPECT_EQ(original.num_nodes(), restored.num_nodes());
  EXPECT_EQ(original.num_edges(), restored.num_edges());

  // Spot-check first 100 nodes
  uint32_t check_nodes = std::min(original.num_nodes(), 100u);
  for (uint32_t u = 0; u < check_nodes; ++u) {
    auto orig_edges = original.edges(u);
    auto rest_edges = restored.edges(u);
    ASSERT_EQ(orig_edges.size(), rest_edges.size());
    for (size_t i = 0; i < orig_edges.size(); ++i) {
      EXPECT_EQ(orig_edges[i].target, rest_edges[i].target);
      EXPECT_FLOAT_EQ(orig_edges[i].weight, rest_edges[i].weight);
    }
  }
}

// =============================================================================
// Serialization — ReadGraphHeader returns correct values
// =============================================================================
TEST(GraphSerializationTest, ReadHeader) {
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges = {
      {0, 1, 1.0f}, {1, 2, 2.0f}, {0, 3, 3.0f}};
  g.BuildFromEdgeList(edges);

  auto data = ch::SerializeGraph(g);
  auto header = ch::ReadGraphHeader(data);

  EXPECT_EQ('C', header.magic[0]);
  EXPECT_EQ('H', header.magic[1]);
  EXPECT_EQ('G', header.magic[2]);
  EXPECT_EQ('R', header.magic[3]);
  EXPECT_EQ(2u, header.version);
  EXPECT_EQ(static_cast<uint64_t>(g.num_nodes()), header.num_nodes);
  EXPECT_EQ(static_cast<uint64_t>(g.num_edges()), header.num_edges);
  EXPECT_NE(0u, header.checksum);
}

// =============================================================================
// Serialization — ReadGraphHeader with too-small data
// =============================================================================
TEST(GraphSerializationTest, ReadHeaderTooSmall) {
  std::vector<uint8_t> small_data(10, 0);
  EXPECT_THROW(
      ch::ReadGraphHeader(ch::span<const uint8_t>(small_data.data(), small_data.size())),
      std::runtime_error);
}

// =============================================================================
// Serialization — Deserialize with truncated data
// =============================================================================
TEST(GraphSerializationTest, DeserializeTruncated) {
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges = {{0, 1, 1.0f}, {1, 2, 2.0f}};
  g.BuildFromEdgeList(edges);

  auto data = ch::SerializeGraph(g);
  // Truncate to header only (no payload)
  std::vector<uint8_t> truncated(data.data(),
                                  data.data() + sizeof(ch::GraphHeader));
  EXPECT_THROW(ch::DeserializeGraph(truncated), std::runtime_error);
}

// =============================================================================
// Serialization — Non-contiguous node IDs survive round-trip
// =============================================================================
TEST(GraphSerializationTest, NonContiguousNodeIds) {
  ch::Graph original;
  std::vector<ch::Graph::DirectedEdge> edges = {{0, 5, 1.0f}, {5, 10, 2.0f}};
  original.BuildFromEdgeList(edges);

  auto data = ch::SerializeGraph(original);
  ch::Graph restored = ch::DeserializeGraph(data);

  EXPECT_EQ(original.num_nodes(), restored.num_nodes());
  EXPECT_EQ(original.num_edges(), restored.num_edges());

  for (uint32_t u = 0; u < original.num_nodes(); ++u) {
    auto orig_edges = original.edges(u);
    auto rest_edges = restored.edges(u);
    ASSERT_EQ(orig_edges.size(), rest_edges.size());
    for (size_t i = 0; i < orig_edges.size(); ++i) {
      EXPECT_EQ(orig_edges[i].target, rest_edges[i].target);
      EXPECT_FLOAT_EQ(orig_edges[i].weight, rest_edges[i].weight);
    }
  }
}

// =============================================================================
// Graph I/O — WriteGraph / ReadGraph round-trip
// =============================================================================
TEST(GraphIOTest, WriteReadRoundTrip) {
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges = {
      {0, 1, 1.0f}, {1, 2, 2.0f}, {2, 0, 3.0f}, {1, 3, 4.0f}};
  g.BuildFromEdgeList(edges);

  const std::string path = "test_write_read_roundtrip.bin";
  ch::WriteGraph(g, path);

  ch::Graph restored = ch::ReadGraph(path);

  EXPECT_EQ(g.num_nodes(), restored.num_nodes());
  EXPECT_EQ(g.num_edges(), restored.num_edges());
  for (uint32_t u = 0; u < g.num_nodes(); ++u) {
    auto orig_edges = g.edges(u);
    auto rest_edges = restored.edges(u);
    ASSERT_EQ(orig_edges.size(), rest_edges.size());
    for (size_t i = 0; i < orig_edges.size(); ++i) {
      EXPECT_EQ(orig_edges[i].target, rest_edges[i].target);
      EXPECT_FLOAT_EQ(orig_edges[i].weight, rest_edges[i].weight);
    }
  }

  std::filesystem::remove(path);
}

// =============================================================================
// Graph I/O — MMapGraph loads successfully and queries work
// =============================================================================
TEST(GraphIOTest, MMapGraphLoadsAndQueries) {
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges = {{0, 1, 1.0f}, {1, 2, 2.0f}};
  g.BuildFromEdgeList(edges);

  const std::string path = "test_mmap_queries.bin";
  ch::WriteGraph(g, path);

  ch::Graph mmap_g = ch::MMapGraph(path);

  EXPECT_EQ(g.num_nodes(), mmap_g.num_nodes());
  EXPECT_EQ(g.num_edges(), mmap_g.num_edges());

  // Query edges from each node
  for (uint32_t u = 0; u < g.num_nodes(); ++u) {
    auto orig_edges = g.edges(u);
    auto mmap_edges = mmap_g.edges(u);
    ASSERT_EQ(orig_edges.size(), mmap_edges.size());
    for (size_t i = 0; i < orig_edges.size(); ++i) {
      EXPECT_EQ(orig_edges[i].target, mmap_edges[i].target);
      EXPECT_FLOAT_EQ(orig_edges[i].weight, mmap_edges[i].weight);
    }
  }

  std::filesystem::remove(path);
}

// =============================================================================
// Graph I/O — MMapGraph and ReadGraph produce same Dijkstra results
// =============================================================================
TEST(GraphIOTest, MMapAndReadProduceSameDijkstra) {
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges = {
      {0, 1, 4.0f}, {0, 2, 2.0f}, {1, 2, 1.0f}, {1, 3, 5.0f},
      {2, 3, 8.0f}, {2, 4, 3.0f}, {3, 4, 1.0f}};
  g.BuildFromEdgeList(edges);

  const std::string path = "test_mmap_dijkstra.bin";
  ch::WriteGraph(g, path);

  ch::Graph read_g = ch::ReadGraph(path);
  ch::Graph mmap_g = ch::MMapGraph(path);

  auto read_result = ch::DijkstraShortestPath(read_g, 0, 4);
  auto mmap_result = ch::DijkstraShortestPath(mmap_g, 0, 4);

  ASSERT_FALSE(read_result.path.empty());
  ASSERT_FALSE(mmap_result.path.empty());
  EXPECT_EQ(read_result.total_weight, mmap_result.total_weight);
  ASSERT_EQ(read_result.path.size(), mmap_result.path.size());
  for (size_t i = 0; i < read_result.path.size(); ++i) {
    EXPECT_EQ(read_result.path[i], mmap_result.path[i]);
  }

  std::filesystem::remove(path);
}

// =============================================================================
// Graph I/O — Error on non-existent file
// =============================================================================
TEST(GraphIOTest, ReadNonExistentFile) {
  EXPECT_THROW(ch::ReadGraph("nonexistent_file_xyz.bin"), std::runtime_error);
}

TEST(GraphIOTest, MMapNonExistentFile) {
  EXPECT_THROW(ch::MMapGraph("nonexistent_file_xyz.bin"), std::runtime_error);
}

// =============================================================================
// Graph I/O — Error on invalid file (truncated)
// =============================================================================
TEST(GraphIOTest, ReadTruncatedFile) {
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges = {{0, 1, 1.0f}};
  g.BuildFromEdgeList(edges);

  const std::string path = "test_truncated.bin";
  ch::WriteGraph(g, path);

  // Truncate the file to just the header
  std::error_code ec;
  std::filesystem::resize_file(path, sizeof(ch::GraphHeader) - 4, ec);
  ASSERT_FALSE(ec) << "resize_file failed: " << ec.message();

  EXPECT_THROW(ch::ReadGraph(path), std::runtime_error);

  std::filesystem::remove(path);
}

TEST(GraphIOTest, MMapTruncatedFile) {
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges = {{0, 1, 1.0f}};
  g.BuildFromEdgeList(edges);

  const std::string path = "test_mmap_truncated.bin";
  ch::WriteGraph(g, path);

  // Truncate the file to just the header
  std::error_code ec;
  std::filesystem::resize_file(path, sizeof(ch::GraphHeader) - 4, ec);
  ASSERT_FALSE(ec) << "resize_file failed: " << ec.message();

  EXPECT_THROW(ch::MMapGraph(path), std::runtime_error);

  std::filesystem::remove(path);
}

// =============================================================================
// Graph I/O — Write to temporary directory, verify .tmp files are cleaned up
// =============================================================================
TEST(GraphIOTest, TempFileCleanedUp) {
  ch::Graph g;
  std::vector<ch::Graph::DirectedEdge> edges = {{0, 1, 1.0f}};
  g.BuildFromEdgeList(edges);

  const std::string path = "test_temp_cleanup.bin";
  ch::WriteGraph(g, path);

  // The .tmp file should NOT exist after WriteGraph completes
  EXPECT_FALSE(std::filesystem::exists("test_temp_cleanup.bin.tmp"));

  // The actual file should exist
  EXPECT_TRUE(std::filesystem::exists(path));

  std::filesystem::remove(path);
}
