#include "libch/ch/turn_restrictions.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <queue>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ch {

namespace {

using EdgeWeight = Graph::EdgeWeight;
using NodeId = Graph::NodeId;

constexpr EdgeWeight kInf = std::numeric_limits<EdgeWeight>::infinity();
constexpr NodeId kInvalid = static_cast<NodeId>(-1);

// Recursively expand a shortcut edge (from → to) into its constituent
// original edges.  Returns the full node sequence including both endpoints.
// Duplicated from query.cpp to keep turn_restrictions.cpp self-contained.
std::vector<NodeId> ExpandShortcut(
    NodeId from, NodeId to,
    const std::unordered_map<uint64_t, NodeId>& via_map) {
  uint64_t key = (static_cast<uint64_t>(from) << 32) | static_cast<uint64_t>(to);
  auto it = via_map.find(key);
  if (it == via_map.end()) {
    return {from, to};
  }

  NodeId via = it->second;
  auto left  = ExpandShortcut(from, via, via_map);
  auto right = ExpandShortcut(via, to, via_map);

  left.pop_back();
  left.insert(left.end(), right.begin(), right.end());
  return left;
}

}  // anonymous namespace

// ── RestrictionMap construction ──────────────────────────────────────────

RestrictionMap BuildRestrictionMap(
    const std::vector<TurnRestriction>& restrictions) {
  RestrictionMap map;
  for (const auto& r : restrictions) {
    map[r.via_node][r.from_node].insert(r.to_node);
  }
  return map;
}

// ── RestrictedQuery implementation ───────────────────────────────────────

void RestrictedQuery::SetRestrictions(
    const std::vector<TurnRestriction>& restrictions) {
  restriction_map_ = BuildRestrictionMap(restrictions);
}

CHQueryResult RestrictedQuery::Query(
    const Graph& contracted_graph,
    const std::vector<Shortcut>& shortcuts,
    NodeId source, NodeId target,
    const std::vector<NodeId>& rank) {
  CHQueryResult result = {};
  result.total_weight = kInf;

  const NodeId N = contracted_graph.num_nodes();

  if (N == 0) return result;
  if (source >= N || target >= N) return result;
  if (source == target) {
    result.path = {source};
    result.total_weight = 0.0f;
    return result;
  }

  // ── Data structures ──────────────────────────────────────────────────
  std::vector<EdgeWeight> dist_fwd(N, kInf);
  std::vector<EdgeWeight> dist_bwd(N, kInf);
  std::vector<NodeId> parent_fwd(N, kInvalid);
  std::vector<NodeId> parent_bwd(N, kInvalid);
  std::vector<bool> settled_fwd(N, false);
  std::vector<bool> settled_bwd(N, false);

  using DistPair = std::pair<EdgeWeight, NodeId>;
  std::priority_queue<DistPair, std::vector<DistPair>, std::greater<DistPair>>
      pq_fwd, pq_bwd;

  // ── Build incoming adjacency for backward search ──────────────────────
  std::vector<std::vector<std::pair<NodeId, EdgeWeight>>> incoming(N);
  for (NodeId u = 0; u < N; ++u) {
    for (const auto& e : contracted_graph.edges(u)) {
      incoming[e.target].emplace_back(u, e.weight);
    }
  }

  // ── Build shortcut lookup for path reconstruction and via-node checks ─
  std::unordered_map<uint64_t, NodeId> via_map;
  via_map.reserve(shortcuts.size());
  for (const auto& sc : shortcuts) {
    uint64_t key = (static_cast<uint64_t>(sc.from) << 32) |
                   static_cast<uint64_t>(sc.to);
    via_map[key] = sc.via;
  }

  // ── Initialize ───────────────────────────────────────────────────────
  dist_fwd[source] = 0;
  parent_fwd[source] = source;
  pq_fwd.push({0.0f, source});

  dist_bwd[target] = 0;
  parent_bwd[target] = target;
  pq_bwd.push({0.0f, target});

  EdgeWeight best      = kInf;
  NodeId     best_meet = kInvalid;

  // ── Helper: is a turn restricted? ──────────────────────────────────
  const auto& restr = restriction_map_;

  // ── Bidirectional search ─────────────────────────────────────────────
  while (!pq_fwd.empty() || !pq_bwd.empty()) {
    const bool fwd_avail = !pq_fwd.empty();
    const bool bwd_avail = !pq_bwd.empty();

    if (best != kInf) {
      EdgeWeight fw = fwd_avail ? pq_fwd.top().first : kInf;
      EdgeWeight bw = bwd_avail ? pq_bwd.top().first : kInf;
      bool fwd_exhausted = !fwd_avail || fw >= best;
      bool bwd_exhausted = !bwd_avail || bw >= best;
      if (fwd_exhausted && bwd_exhausted) break;
    }

    EdgeWeight fwd_key = fwd_avail ? pq_fwd.top().first : kInf;
    EdgeWeight bwd_key = bwd_avail ? pq_bwd.top().first : kInf;

    if (fwd_avail && (!bwd_avail || fwd_key <= bwd_key)) {
      // ── Forward step ─────────────────────────────────────────────
      auto [d, u] = pq_fwd.top();
      pq_fwd.pop();
      if (settled_fwd[u]) continue;
      settled_fwd[u] = true;
      ++result.settled_forward;

      if (dist_bwd[u] != kInf) {
        EdgeWeight candidate = d + dist_bwd[u];
        if (candidate < best) {
          // Check restriction at the meet point:
          // (parent_fwd[u] → u → parent_bwd[u])
          bool meet_ok = true;
          if (parent_fwd[u] != u && parent_fwd[u] != kInvalid &&
              parent_bwd[u] != u && parent_bwd[u] != kInvalid) {
            if (IsTurnRestricted(restr, parent_fwd[u], u, parent_bwd[u])) {
              meet_ok = false;
            }
          }
          if (meet_ok) {
            best      = candidate;
            best_meet = u;
          }
        }
      }

      // Relax outgoing edges to higher-ranked nodes, with restriction
      // checks.
      for (const auto& e : contracted_graph.edges(u)) {
        NodeId v = e.target;
        if (rank[v] <= rank[u]) continue;

        // ── Turn restriction check ────────────────────────────────
        // Check (parent_fwd[u] → u → v)
        if (parent_fwd[u] != u && parent_fwd[u] != kInvalid) {
          if (IsTurnRestricted(restr, parent_fwd[u], u, v)) continue;
        }

        // If this edge is a shortcut, also check at the via node:
        // (u → via → v)
        uint64_t edge_key = (static_cast<uint64_t>(u) << 32) |
                            static_cast<uint64_t>(v);
        auto sc_it = via_map.find(edge_key);
        if (sc_it != via_map.end()) {
          NodeId via = sc_it->second;
          if (IsTurnRestricted(restr, u, via, v)) continue;
        }

        EdgeWeight nd = d + e.weight;
        if (nd < dist_fwd[v]) {
          dist_fwd[v]  = nd;
          parent_fwd[v] = u;
          pq_fwd.push({nd, v});
        }
      }
    } else {
      // ── Backward step ─────────────────────────────────────────────
      auto [d, u] = pq_bwd.top();
      pq_bwd.pop();
      if (settled_bwd[u]) continue;
      settled_bwd[u] = true;
      ++result.settled_backward;

      if (dist_fwd[u] != kInf) {
        EdgeWeight candidate = dist_fwd[u] + d;
        if (candidate < best) {
          // Check restriction at the meet point:
          // (parent_fwd[u] → u → parent_bwd[u])
          bool meet_ok = true;
          if (parent_fwd[u] != u && parent_fwd[u] != kInvalid &&
              parent_bwd[u] != u && parent_bwd[u] != kInvalid) {
            if (IsTurnRestricted(restr, parent_fwd[u], u, parent_bwd[u])) {
              meet_ok = false;
            }
          }
          if (meet_ok) {
            best      = candidate;
            best_meet = u;
          }
        }
      }

      // Relax incoming edges in reverse direction.
      // Edge (v → u) in forward direction.
      for (const auto& [v, w] : incoming[u]) {
        if (rank[v] <= rank[u]) continue;

        // ── Turn restriction check ────────────────────────────────
        // Check (v → u → parent_bwd[u]) — the turn at u when
        // arriving from v and continuing toward parent_bwd[u].
        if (parent_bwd[u] != u && parent_bwd[u] != kInvalid) {
          if (IsTurnRestricted(restr, v, u, parent_bwd[u])) continue;
        }

        // If the incoming edge v→u is a shortcut (via node w),
        // also check the turn at the via node: (v → via → u).
        uint64_t edge_key = (static_cast<uint64_t>(v) << 32) |
                            static_cast<uint64_t>(u);
        auto sc_it = via_map.find(edge_key);
        if (sc_it != via_map.end()) {
          NodeId via = sc_it->second;
          if (IsTurnRestricted(restr, v, via, u)) continue;
        }

        EdgeWeight nd = d + w;
        if (nd < dist_bwd[v]) {
          dist_bwd[v]  = nd;
          parent_bwd[v] = u;
          pq_bwd.push({nd, v});
        }
      }
    }
  }

  // ── Path reconstruction ──────────────────────────────────────────────
  if (best_meet == kInvalid) {
    return result;
  }

  std::vector<NodeId> raw_path;

  // Forward part: source → ... → meet
  {
    std::vector<NodeId> fwd_seg;
    NodeId u = best_meet;
    while (u != source) {
      fwd_seg.push_back(u);
      u = parent_fwd[u];
    }
    fwd_seg.push_back(source);
    std::reverse(fwd_seg.begin(), fwd_seg.end());
    raw_path = std::move(fwd_seg);
  }

  // Backward part: meet → ... → target
  {
    std::vector<NodeId> bwd_seg;
    NodeId u = best_meet;
    while (u != target) {
      u = parent_bwd[u];
      bwd_seg.push_back(u);
    }
    raw_path.insert(raw_path.end(), bwd_seg.begin(), bwd_seg.end());
  }

  // Expand all shortcuts in the raw path
  std::vector<NodeId> expanded_path;
  expanded_path.reserve(raw_path.size() + shortcuts.size());
  expanded_path.push_back(raw_path[0]);

  for (size_t i = 0; i + 1 < raw_path.size(); ++i) {
    NodeId u = raw_path[i];
    NodeId v = raw_path[i + 1];
    uint64_t key = (static_cast<uint64_t>(u) << 32) | static_cast<uint64_t>(v);
    auto it = via_map.find(key);
    if (it == via_map.end()) {
      expanded_path.push_back(v);
    } else {
      auto seg = ExpandShortcut(u, v, via_map);
      expanded_path.insert(expanded_path.end(), seg.begin() + 1, seg.end());
    }
  }

  result.path         = std::move(expanded_path);
  result.total_weight = best;

  return result;
}

}  // namespace ch
