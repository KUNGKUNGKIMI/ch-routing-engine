#ifndef LIBCH_CH_ISOCHRONE_H_
#define LIBCH_CH_ISOCHRONE_H_

#include "libch/graph/graph.h"

#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace ch {

// ── CH forward search result ────────────────────────────────────────────────
struct IsochroneNode {
  Graph::NodeId     node;
  Graph::EdgeWeight distance;  // distance from source
};

// CH-constrained forward search (one-to-all Dijkstra).
//
// Runs a Dijkstra on the contracted graph, traversing ALL edges
// (not just up-rank edges), limited to max_weight.
// The contracted graph includes shortcuts, making the search faster
// than on the original graph while preserving correct distances.
//
// Returns all nodes reachable from source within max_weight,
// along with their shortest-path distances.
std::vector<IsochroneNode> CHForwardSearch(
    const Graph& contracted_graph,
    Graph::NodeId source,
    Graph::EdgeWeight max_weight);

// ── Convex hull (Andrew's Monotone Chain) ───────────────────────────────────
//
// Computes the convex hull of a set of 2D points.
// Input: vector of (x, y) coordinate pairs (may contain duplicates).
// Output: hull vertices in counter-clockwise order, NOT closed
//         (first point is NOT repeated at the end).
//         Returns empty vector if fewer than 3 unique points.
std::vector<std::pair<double, double>> ConvexHull(
    std::vector<std::pair<double, double>> points);

// ── Isochrone result ────────────────────────────────────────────────────────
struct IsochroneInterval {
  double max_weight;
  // Polygon vertices in (lon, lat) order, CLOSED (first == last).
  // Empty if fewer than 3 reachable nodes for this interval.
  std::vector<std::pair<double, double>> polygon;
};

struct IsochroneResult {
  std::vector<IsochroneInterval> intervals;
};

// Compute isochrone polygons from a source node.
//
// For each interval weight in intervals (sorted ascending), collects all
// nodes reachable within that weight via CHForwardSearch, maps them to
// coordinates via node_to_coord, and computes the convex hull.
//
// Parameters:
//   contracted_graph  — CH-contracted graph with original edges and shortcuts
//   source            — center node ID
//   intervals         — sorted max_weight values (e.g., {300.0, 600.0, 900.0})
//   node_to_coord     — callback mapping NodeId → (lon, lat) pair
//
// Returns:
//   IsochroneResult with one closed polygon per interval.
IsochroneResult ComputeIsochrone(
    const Graph& contracted_graph,
    Graph::NodeId source,
    const std::vector<double>& intervals,
    const std::function<std::pair<double, double>(Graph::NodeId)>& node_to_coord);

}  // namespace ch

#endif  // LIBCH_CH_ISOCHRONE_H_
