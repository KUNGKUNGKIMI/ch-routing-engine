#include "libch/cluster/path_stitch.h"

#include <cstddef>
#include <limits>
#include <vector>

namespace ch {

namespace {

constexpr Graph::EdgeWeight kInf =
    std::numeric_limits<Graph::EdgeWeight>::infinity();

}  // anonymous namespace

StitchedPath StitchSegments(
    const std::vector<PathSegment>& segments,
    const std::vector<CrossPartitionEdge>& border_edges) {
  StitchedPath result;
  result.total_weight = kInf;

  // Empty input — valid empty result
  if (segments.empty()) {
    if (border_edges.empty()) {
      result.total_weight = 0.0f;
    }
    return result;
  }

  // For N segments we need exactly N-1 border edges (when N > 1).
  // A single segment must have zero border edges.
  if (segments.size() != border_edges.size() + 1) {
    return result;
  }

  std::vector<Graph::NodeId> stitched;
  Graph::EdgeWeight total = 0.0f;

  // Copy the first segment's full path
  const auto& first = segments[0].global_path;
  stitched.reserve(first.size());
  stitched.assign(first.begin(), first.end());
  total += segments[0].weight;

  for (size_t i = 0; i < border_edges.size(); ++i) {
    const auto& be = border_edges[i];
    const auto& seg = segments[i + 1];

    // Continuity check: last node of previous segment must match border source
    if (stitched.back() != be.from_global) {
      result.total_weight = kInf;
      result.global_path.clear();
      return result;
    }

    // Continuity check: first node of current segment must match border target
    if (seg.global_path.empty() || seg.global_path.front() != be.to_global) {
      result.total_weight = kInf;
      result.global_path.clear();
      return result;
    }

    // Append border edge weight
    total += be.weight;

    // Append current segment's path, omitting the border node at the
    // front since it was already placed by the previous segment's endpoint
    // (the border edge connects the two endpoints).
    stitched.reserve(stitched.size() + seg.global_path.size());
    stitched.insert(stitched.end(),
                    seg.global_path.begin(), seg.global_path.end());

    total += seg.weight;
  }

  result.global_path = std::move(stitched);
  result.total_weight = total;
  return result;
}

}  // namespace ch
