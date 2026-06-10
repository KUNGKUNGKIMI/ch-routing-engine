#include "libch/util/graph_generator.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <random>
#include <set>
#include <vector>

namespace ch {

// =============================================================================
// GridGraph
// =============================================================================
std::vector<Graph::Edge> GraphGenerator::GridGraph(int width, int height) {
  std::vector<Graph::Edge> edges;
  int total_nodes = width * height;
  edges.reserve(2 * (width * (height - 1) + (width - 1) * height));

  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      uint32_t u = static_cast<uint32_t>(y * width + x);
      // Right neighbor
      if (x + 1 < width) {
        uint32_t v = static_cast<uint32_t>(y * width + (x + 1));
        edges.push_back({u, v, 1.0f});
      }
      // Down neighbor
      if (y + 1 < height) {
        uint32_t v = static_cast<uint32_t>((y + 1) * width + x);
        edges.push_back({u, v, 1.0f});
      }
    }
  }

  return edges;
}

// =============================================================================
// RandomGraph
// =============================================================================
std::vector<Graph::Edge> GraphGenerator::RandomGraph(int nodes, int avg_degree,
                                                      unsigned seed) {
  std::vector<Graph::Edge> edges;
  if (nodes <= 0) return edges;

  std::mt19937 rng(seed);
  std::uniform_real_distribution<float> weight_dist(1.0f, 10.0f);

  // Each node gets roughly avg_degree random connections
  int target_edges = (nodes * avg_degree) / 2;
  edges.reserve(static_cast<size_t>(target_edges));

  // Use a set to avoid duplicates
  std::set<std::pair<uint32_t, uint32_t>> edge_set;

  // First, create a spanning tree to ensure connectivity
  std::uniform_int_distribution<int> node_dist(0, nodes - 1);
  for (int i = 1; i < nodes; ++i) {
    uint32_t u = static_cast<uint32_t>(i);
    uint32_t v = static_cast<uint32_t>(node_dist(rng) % i);
    float w = weight_dist(rng);
    edge_set.insert({std::min(u, v), std::max(u, v)});
    edges.push_back({u, v, w});
  }

  // Add remaining random edges
  int remaining = target_edges - (nodes - 1);
  if (remaining > 0) {
    std::uniform_int_distribution<int> all_node_dist(0, nodes - 1);
    int attempts = 0;
    int max_attempts = remaining * 10;  // avoid infinite loop
    while (static_cast<int>(edges.size()) < target_edges && attempts < max_attempts) {
      ++attempts;
      uint32_t u = static_cast<uint32_t>(all_node_dist(rng));
      uint32_t v = static_cast<uint32_t>(all_node_dist(rng));
      if (u == v) continue;
      auto [min_n, max_n] = std::minmax(u, v);
      if (edge_set.count({min_n, max_n})) continue;
      edge_set.insert({min_n, max_n});
      float w = weight_dist(rng);
      edges.push_back({u, v, w});
    }
  }

  return edges;
}

// =============================================================================
// RoadLikeGraph
// =============================================================================
std::vector<Graph::Edge> GraphGenerator::RoadLikeGraph(int nodes,
                                                        unsigned seed) {
  std::vector<Graph::Edge> edges;
  if (nodes <= 0) return edges;

  std::mt19937 rng(seed);
  std::uniform_real_distribution<float> pos_dist(0.0f, 1000.0f);

  // Generate random 2D positions
  struct Point {
    float x, y;
  };
  std::vector<Point> points(nodes);
  for (int i = 0; i < nodes; ++i) {
    points[i] = {pos_dist(rng), pos_dist(rng)};
  }

  // For each node, connect to its 4 nearest neighbors (by Euclidean distance)
  // This creates a planar-ish graph resembling a road network
  std::set<std::pair<uint32_t, uint32_t>> edge_set;

  for (int i = 0; i < nodes; ++i) {
    // Compute distances to all other nodes
    std::vector<std::pair<float, uint32_t>> dists;
    dists.reserve(static_cast<size_t>(nodes) - 1);
    for (int j = 0; j < nodes; ++j) {
      if (i == j) continue;
      float dx = points[i].x - points[j].x;
      float dy = points[i].y - points[j].y;
      float d = std::sqrt(dx * dx + dy * dy);
      dists.push_back({d, static_cast<uint32_t>(j)});
    }

    // Sort by distance and connect to 4 nearest
    std::sort(dists.begin(), dists.end());
    int k = std::min(4, static_cast<int>(dists.size()));
    for (int n = 0; n < k; ++n) {
      uint32_t u = static_cast<uint32_t>(i);
      uint32_t v = dists[n].second;
      auto [min_n, max_n] = std::minmax(u, v);
      if (edge_set.insert({min_n, max_n}).second) {
        edges.push_back({u, v, dists[n].first});
      }
    }
  }

  return edges;
}

// =============================================================================
// PathologicalGraph
// =============================================================================
std::vector<Graph::Edge> GraphGenerator::PathologicalGraph(int nodes) {
  std::vector<Graph::Edge> edges;
  if (nodes <= 0) return edges;

  // Fully connected: every pair (i,j) with i < j
  size_t num_edges = static_cast<size_t>(nodes) * (nodes - 1) / 2;
  edges.reserve(num_edges);

  for (int i = 0; i < nodes; ++i) {
    for (int j = i + 1; j < nodes; ++j) {
      edges.push_back({static_cast<uint32_t>(i), static_cast<uint32_t>(j), 1.0f});
    }
  }

  return edges;
}

}  // namespace ch
