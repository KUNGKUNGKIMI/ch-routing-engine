#ifndef LIBCH_CH_MAP_MATCH_H_
#define LIBCH_CH_MAP_MATCH_H_

#include "libch/graph/graph.h"

#include <cstddef>
#include <utility>
#include <vector>

namespace ch {

// Result of map-matching a GPS trace against a road network.
struct MapMatchResult {
  std::vector<Graph::NodeId> matched_path;    // most likely node sequence
  double                     confidence;      // [0, 1] — 1 = perfect match
  std::vector<size_t>        unmatched_indices;  // indices of GPS points with no candidate edge
};

// Hidden Markov Model (HMM) map-matching via Viterbi.
//
// For each GPS point, candidate road edges within max_gps_error_meters are
// found using a grid-based spatial index.  Emission probabilities use
// exp(-d²/2σ²) where σ = max_gps_error_meters / 2.  Transition probabilities
// compare graph-route distance against GPS inter-point distance.  The Viterbi
// algorithm then finds the most likely path through the network.
//
// Parameters:
//   graph                 — directed / undirected road network
//   node_coords           — (lat, lon) per node, indexed by NodeId
//   gps_trace             — input GPS trace as (lat, lon) pairs
//   max_gps_error_meters  — search radius for candidate edges (default 50 m)
//
// Returns:
//   MapMatchResult with the matched node path, confidence score, and indices
//   of any GPS points that could not be matched.
MapMatchResult MapMatch(const Graph& graph,
                         const std::vector<std::pair<double,double>>& node_coords,
                         const std::vector<std::pair<double,double>>& gps_trace,
                         double max_gps_error_meters = 50.0);

}  // namespace ch

#endif  // LIBCH_CH_MAP_MATCH_H_
