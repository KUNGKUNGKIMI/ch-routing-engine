#include "libch/ch/map_match.h"
#include "libch/graph/dijkstra.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <set>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ch {

namespace {

using NodeId = Graph::NodeId;
using Point = std::pair<double, double>;

double SquaredEuclidean(const Point& a, const Point& b) {
  double dx = a.first - b.first;
  double dy = a.second - b.second;
  return dx * dx + dy * dy;
}

// Grid-based spatial index for fast node candidate lookup.
// Each cell stores the node IDs whose coordinates fall within it.
//
// Thread-safety: not required — built once per MapMatch call, used only
// within that call.
class GridIndex {
 public:
  GridIndex(const std::vector<Point>& node_coords, double cell_size) {
    double min_x = std::numeric_limits<double>::max();
    double min_y = std::numeric_limits<double>::max();
    double max_x = -std::numeric_limits<double>::max();
    double max_y = -std::numeric_limits<double>::max();

    for (const auto& [x, y] : node_coords) {
      min_x = (std::min)(min_x, x);
      max_x = (std::max)(max_x, x);
      min_y = (std::min)(min_y, y);
      max_y = (std::max)(max_y, y);
    }

    // Handle degenerate bounding box
    if (max_x <= min_x) { min_x -= cell_size; max_x += cell_size; }
    if (max_y <= min_y) { min_y -= cell_size; max_y += cell_size; }

    origin_x_ = min_x;
    origin_y_ = min_y;
    cell_size_ = cell_size;
    grid_w_ = static_cast<int>((max_x - min_x) / cell_size) + 1;
    grid_h_ = static_cast<int>((max_y - min_y) / cell_size) + 1;
    cells_.resize(static_cast<size_t>(grid_w_) * grid_h_);

    for (NodeId id = 0; id < static_cast<NodeId>(node_coords.size()); ++id) {
      const auto& [x, y] = node_coords[id];
      int cx = static_cast<int>((x - origin_x_) / cell_size);
      int cy = static_cast<int>((y - origin_y_) / cell_size);
      cx = (std::max)(0, (std::min)(grid_w_ - 1, cx));
      cy = (std::max)(0, (std::min)(grid_h_ - 1, cy));
      cells_[static_cast<size_t>(cy) * grid_w_ + cx].push_back(id);
    }
  }

  // Return node IDs whose cell is within `radius` cells of (x, y).
  std::vector<NodeId> Query(double x, double y, int radius = 1) const {
    int cx = static_cast<int>((x - origin_x_) / cell_size_);
    int cy = static_cast<int>((y - origin_y_) / cell_size_);

    std::set<NodeId> dedup;
    for (int dy = -radius; dy <= radius; ++dy) {
      for (int dx = -radius; dx <= radius; ++dx) {
        int nx = cx + dx;
        int ny = cy + dy;
        if (nx < 0 || nx >= grid_w_ || ny < 0 || ny >= grid_h_) continue;
        const auto& cell = cells_[static_cast<size_t>(ny) * grid_w_ + nx];
        dedup.insert(cell.begin(), cell.end());
      }
    }
    return {dedup.begin(), dedup.end()};
  }

 private:
  double origin_x_ = 0, origin_y_ = 0, cell_size_ = 1;
  int grid_w_ = 0, grid_h_ = 0;
  std::vector<std::vector<NodeId>> cells_;
};

double EmissionLogProb(double dist_sq, double sigma) {
  return -dist_sq / (2.0 * sigma * sigma);
}

double TransitionLogProb(double route_dist, double gps_dist, double beta) {
  double delta = std::abs(route_dist - gps_dist);
  return -(delta * delta) / (2.0 * beta * beta);
}

}  // anonymous namespace

MapMatchResult MapMatch(const Graph& graph,
                         const std::vector<std::pair<double, double>>& node_coords,
                         const std::vector<std::pair<double, double>>& gps_trace,
                         double max_gps_error_meters) {
  MapMatchResult result;

  // If weights are all 1.0 (grid graph) we convert them so route distances
  // are in the same units as GPS coordinates (using edge-length lookup).
  // For a grid with edge_weight = 100 and spacing = 100, no conversion needed.
  // We use raw Dijkstra distances and compare with GPS Euclidean distance.

  const size_t n = gps_trace.size();
  if (n == 0) {
    result.confidence = 0.0;
    return result;
  }

  const double sigma = max_gps_error_meters / 2.0;
  const double beta  = max_gps_error_meters / 3.0;
  const double max_dist_sq = max_gps_error_meters * max_gps_error_meters;

  // Build spatial index over node positions
  GridIndex index(node_coords, max_gps_error_meters);

  // For each GPS point, find candidate NODES within range
  struct Candidate {
    NodeId node_id;
    double emission_lp;
  };

  std::vector<std::vector<Candidate>> candidates(n);
  std::vector<bool> has_candidates(n, false);

  for (size_t i = 0; i < n; ++i) {
    const auto& [lat, lon] = gps_trace[i];

    auto nearby = index.Query(lat, lon, 1);

    for (NodeId node_id : nearby) {
      double dist_sq = SquaredEuclidean({lat, lon}, node_coords[node_id]);
      if (dist_sq <= max_dist_sq) {
        candidates[i].push_back(
            {node_id, EmissionLogProb(dist_sq, sigma)});
      }
    }

    has_candidates[i] = !candidates[i].empty();
  }

  // Record unmatched indices
  for (size_t i = 0; i < n; ++i) {
    if (!has_candidates[i]) {
      result.unmatched_indices.push_back(i);
    }
  }

  // If no point has candidates, return early
  if (std::none_of(has_candidates.begin(), has_candidates.end(),
                   [](bool v) { return v; })) {
    result.confidence = 0.0;
    return result;
  }

  // Build list of valid (non-gapped) indices
  std::vector<size_t> valid_idx;
  valid_idx.reserve(n);
  for (size_t i = 0; i < n; ++i) {
    if (has_candidates[i]) valid_idx.push_back(i);
  }
  const size_t m = valid_idx.size();

  // Viterbi (log-space) over node sequences
  std::vector<std::vector<double>> viterbi(m);
  std::vector<std::vector<int>> backptr(m);

  // Shortest-path distance cache per GPS-pair
  std::unordered_map<uint64_t, double> sp_cache;
  auto sp_key = [](NodeId a, NodeId b) {
    return (static_cast<uint64_t>(a) << 32) | static_cast<uint64_t>(b);
  };

  // Initialise: first valid point
  {
    size_t p0 = valid_idx[0];
    size_t k0 = candidates[p0].size();
    viterbi[0].resize(k0);
    backptr[0].resize(k0, -1);
    for (size_t k = 0; k < k0; ++k) {
      viterbi[0][k] = candidates[p0][k].emission_lp;
    }
  }

  // Recurrence
  for (size_t s = 1; s < m; ++s) {
    size_t pi = valid_idx[s - 1];
    size_t pj = valid_idx[s];

    const auto& prev = candidates[pi];
    const auto& curr = candidates[pj];
    size_t k_prev = prev.size();
    size_t k_curr = curr.size();

    viterbi[s].assign(k_curr, -std::numeric_limits<double>::infinity());
    backptr[s].assign(k_curr, -1);

    double gps_dist = std::sqrt(SquaredEuclidean(gps_trace[pi], gps_trace[pj]));
    sp_cache.clear();

    for (size_t k = 0; k < k_curr; ++k) {
      double best = -std::numeric_limits<double>::infinity();
      int best_j = -1;

      for (size_t j = 0; j < k_prev; ++j) {
        NodeId from = prev[j].node_id;
        NodeId to   = curr[k].node_id;

        uint64_t key = sp_key(from, to);
        auto it = sp_cache.find(key);
        double sp_dist;
        if (it != sp_cache.end()) {
          sp_dist = it->second;
        } else {
          DijkstraResult dijk = DijkstraShortestPath(graph, from, to);
          if (dijk.total_weight >= std::numeric_limits<Graph::EdgeWeight>::infinity()) {
            sp_dist = max_gps_error_meters * 20.0;
          } else {
            sp_dist = static_cast<double>(dijk.total_weight);
          }
          sp_cache[key] = sp_dist;
        }

        double value = viterbi[s - 1][j] +
                       TransitionLogProb(sp_dist, gps_dist, beta);

        if (value > best) {
          best = value;
          best_j = static_cast<int>(j);
        }
      }

      viterbi[s][k] = curr[k].emission_lp + best;
      backptr[s][k] = best_j;
    }
  }

  // Termination: find best final candidate
  int best_k = 0;
  double best_val = -std::numeric_limits<double>::infinity();
  for (size_t k = 0; k < viterbi[m - 1].size(); ++k) {
    if (viterbi[m - 1][k] > best_val) {
      best_val = viterbi[m - 1][k];
      best_k = static_cast<int>(k);
    }
  }

  // Backtrack
  std::vector<int> chosen(m);
  int cur = best_k;
  for (int s = static_cast<int>(m) - 1; s >= 0; --s) {
    chosen[s] = cur;
    cur = backptr[s][cur];
  }

  // Build node path from matched nodes, de-duplicating consecutive repeats
  // and inserting shortest-path waypoints between non-adjacent matches.
  std::vector<NodeId> path;
  NodeId prev_node = candidates[valid_idx[0]][chosen[0]].node_id;
  path.push_back(prev_node);

  for (size_t s = 1; s < m; ++s) {
    NodeId curr_node = candidates[valid_idx[s]][chosen[s]].node_id;

    if (curr_node == prev_node) continue;  // skip duplicates

    // Check if nodes are directly connected (adjacent in graph)
    bool adjacent = false;
    for (const auto& edge : graph.edges(prev_node)) {
      if (edge.target == curr_node) {
        adjacent = true;
        break;
      }
    }

    if (adjacent) {
      path.push_back(curr_node);
    } else {
      // Insert shortest path waypoints
      DijkstraResult dijk = DijkstraShortestPath(graph, prev_node, curr_node);
      if (dijk.total_weight < std::numeric_limits<Graph::EdgeWeight>::infinity() &&
          dijk.path.size() > 1) {
        // Skip the first node (already in path)
        for (size_t p = 1; p < dijk.path.size(); ++p) {
          path.push_back(dijk.path[p]);
        }
      } else {
        path.push_back(curr_node);
      }
    }

    prev_node = curr_node;
  }

  result.matched_path = std::move(path);

  // Confidence: normalised average log-probability
  double avg_lp = best_val / static_cast<double>(m);
  result.confidence = std::clamp(std::exp(avg_lp), 0.0, 1.0);

  return result;
}

}  // namespace ch
