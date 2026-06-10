#include "libch/ch/isochrone.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <utility>
#include <vector>

namespace ch {

namespace {

constexpr Graph::EdgeWeight kInf =
    std::numeric_limits<Graph::EdgeWeight>::infinity();

// 2D cross product of vectors (b - a) × (c - a).
// Positive = CCW turn, negative = CW turn, zero = collinear.
double Cross(const std::pair<double, double>& a,
             const std::pair<double, double>& b,
             const std::pair<double, double>& c) {
  return (b.first - a.first) * (c.second - a.second) -
         (b.second - a.second) * (c.first - a.first);
}

}  // namespace

// =============================================================================
//  CHForwardSearch — one-to-all Dijkstra on the contracted graph
// =============================================================================
std::vector<IsochroneNode> CHForwardSearch(
    const Graph& contracted_graph,
    Graph::NodeId source,
    Graph::EdgeWeight max_weight) {
  std::vector<IsochroneNode> result;
  const Graph::NodeId N = contracted_graph.num_nodes();

  if (source >= N || max_weight < 0.0f) return result;

  // Include source at distance 0 even when max_weight is 0
  if (max_weight == 0.0f) {
    result.push_back({source, 0.0f});
    return result;
  }

  std::vector<Graph::EdgeWeight> dist(N, kInf);
  std::vector<bool> settled(N, false);

  using DistPair = std::pair<Graph::EdgeWeight, Graph::NodeId>;
  std::priority_queue<DistPair, std::vector<DistPair>, std::greater<DistPair>>
      pq;

  dist[source] = 0.0f;
  pq.push({0.0f, source});

  while (!pq.empty()) {
    auto [d, u] = pq.top();
    pq.pop();

    if (settled[u]) continue;
    settled[u] = true;

    // Dijkstra processes in increasing distance — once d exceeds max_weight
    // all remaining unsettled nodes are beyond the bound.
    if (d > max_weight) break;

    result.push_back({u, d});

    for (const auto& e : contracted_graph.edges(u)) {
      Graph::NodeId v = e.target;
      Graph::EdgeWeight nd = d + e.weight;
      if (nd < dist[v] && nd <= max_weight) {
        dist[v] = nd;
        pq.push({nd, v});
      }
    }
  }

  return result;
}

// =============================================================================
//  ConvexHull — Andrew's Monotone Chain
// =============================================================================
std::vector<std::pair<double, double>> ConvexHull(
    std::vector<std::pair<double, double>> points) {
  if (points.size() <= 1) return points;

  std::sort(points.begin(), points.end());
  auto last = std::unique(points.begin(), points.end());
  points.erase(last, points.end());

  if (points.size() <= 2) return points;

  // Lower hull — left to right
  std::vector<std::pair<double, double>> lower;
  for (const auto& p : points) {
    while (lower.size() >= 2 &&
           Cross(lower[lower.size() - 2], lower.back(), p) <= 0) {
      lower.pop_back();
    }
    lower.push_back(p);
  }

  // Upper hull — right to left
  std::vector<std::pair<double, double>> upper;
  for (int i = static_cast<int>(points.size()) - 1; i >= 0; --i) {
    const auto& p = points[i];
    while (upper.size() >= 2 &&
           Cross(upper[upper.size() - 2], upper.back(), p) <= 0) {
      upper.pop_back();
    }
    upper.push_back(p);
  }

  // Remove duplicated endpoints
  lower.pop_back();
  upper.pop_back();

  lower.insert(lower.end(), upper.begin(), upper.end());
  return lower;
}

// =============================================================================
//  ComputeIsochrone — multi-interval isochrone
// =============================================================================
IsochroneResult ComputeIsochrone(
    const Graph& contracted_graph,
    Graph::NodeId source,
    const std::vector<double>& intervals,
    const std::function<std::pair<double, double>(Graph::NodeId)>&
        node_to_coord) {
  if (intervals.empty() || source >= contracted_graph.num_nodes()) {
    return {};
  }

  double max_weight = intervals.back();
  auto reachable = CHForwardSearch(
      contracted_graph, source,
      static_cast<Graph::EdgeWeight>(max_weight));

  if (reachable.empty()) return {};

  IsochroneResult result;
  result.intervals.reserve(intervals.size());

  std::sort(reachable.begin(), reachable.end(),
            [](const IsochroneNode& a, const IsochroneNode& b) {
              return a.distance < b.distance;
            });

  size_t idx = 0;
  for (double interval_weight : intervals) {
    std::vector<std::pair<double, double>> coords;
    while (idx < reachable.size() &&
           static_cast<double>(reachable[idx].distance) <= interval_weight) {
      coords.push_back(node_to_coord(reachable[idx].node));
      ++idx;
    }

    if (coords.size() < 3) {
      result.intervals.push_back({interval_weight, {}});
      continue;
    }

    auto hull = ConvexHull(std::move(coords));

    // Close the polygon
    if (!hull.empty() && hull.front() != hull.back()) {
      hull.push_back(hull.front());
    }

    result.intervals.push_back({interval_weight, std::move(hull)});
  }

  return result;
}

}  // namespace ch
