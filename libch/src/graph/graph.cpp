#include "libch/graph/graph.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <stdexcept>
#include <type_traits>
#include <vector>

namespace ch {

// ── Type traits to distinguish undirected from directed edges ───────────────
namespace {

template <typename EdgeT>
struct IsUndirected : std::false_type {};

template <>
struct IsUndirected<Graph::Edge> : std::true_type {};

}  // namespace

// ── Generic build implementation ─────────────────────────────────────────────
template <typename EdgeT>
void Graph::BuildFromEdgeListImpl(ch::span<const EdgeT> edges) {
  // Reset state
  num_nodes_ = 0;
  adjacency_owned_.clear();
  edges_owned_.clear();
  is_borrowed_ = false;

  if (edges.empty()) {
    SyncOwnedPointers();
    return;
  }

  // ── 1. Find maximum node ID ──────────────────────────────────────────────
  NodeId max_node = 0;
  for (const auto& e : edges) {
    max_node = std::max(max_node, std::max(e.from, e.to));
  }
  num_nodes_ = max_node + 1;

  // ── 2. Count degree per node & validate ──────────────────────────────────
  std::vector<EdgeId> degree(num_nodes_, 0);

  for (const auto& e : edges) {
    if (e.from == e.to) {
      throw std::invalid_argument("Graph::BuildFromEdgeList: self-loop detected");
    }

    degree[e.from]++;

    if constexpr (IsUndirected<EdgeT>::value) {
      degree[e.to]++;
    }
  }

  // ── 3. Build CSR pointer array via prefix sum ──────────────────────────
  adjacency_owned_.resize(num_nodes_ + 1, 0);
  for (NodeId u = 0; u < num_nodes_; ++u) {
    adjacency_owned_[u + 1] = adjacency_owned_[u] + degree[u];
  }
  const EdgeId total_edges = adjacency_owned_.back();

  // ── 4. Temporary storage for arc placement ────────────────────────────
  struct TempArc {
    NodeId     target;
    EdgeWeight weight;
  };
  std::vector<TempArc> temp(total_edges);

  // Position cursor per node (copy of adjacency_ without the sentinel)
  std::vector<EdgeId> pos(adjacency_owned_.begin(),
                          adjacency_owned_.begin() + num_nodes_);

  // ── 5. Place arcs ─────────────────────────────────────────────────────
  for (const auto& e : edges) {
    const NodeId from   = e.from;
    const NodeId to     = e.to;
    const EdgeWeight w  = e.weight;

    const EdgeId p = pos[from]++;
    temp[p] = {to, w};

    if constexpr (IsUndirected<EdgeT>::value) {
      const EdgeId p2 = pos[to]++;
      temp[p2] = {from, w};
    }
  }

  // ── 6. Sort per node, check duplicates, flatten to edges_ ────────────
  edges_owned_.resize(total_edges);

  for (NodeId u = 0; u < num_nodes_; ++u) {
    const EdgeId begin = adjacency_owned_[u];
    const EdgeId end   = adjacency_owned_[u + 1];

    // Sort outgoing arcs of node u by target NodeId
    std::sort(temp.begin() + static_cast<std::ptrdiff_t>(begin),
              temp.begin() + static_cast<std::ptrdiff_t>(end),
              [](const TempArc& a, const TempArc& b) {
                return a.target < b.target;
              });

    // Duplicate check (targets are now sorted — adjacent = duplicate)
    for (EdgeId i = begin; i < end; ++i) {
      if (i > begin && temp[i].target == temp[i - 1].target) {
        throw std::invalid_argument(
            "Graph::BuildFromEdgeList: duplicate edge detected");
      }
    }

    // Copy to final packed storage, assigning global EdgeId = position
    for (EdgeId i = begin; i < end; ++i) {
      edges_owned_[static_cast<std::ptrdiff_t>(i)] = {
          temp[i].target, temp[i].weight, i};
    }
  }

  SyncOwnedPointers();
}

// ── Public API ───────────────────────────────────────────────────────────────
void Graph::BuildFromEdgeList(ch::span<const Edge> edges) {
  BuildFromEdgeListImpl(edges);
}

void Graph::BuildFromEdgeList(ch::span<const DirectedEdge> edges) {
  BuildFromEdgeListImpl(edges);
}

ch::span<const Graph::IncidentEdge> Graph::edges(NodeId u) const noexcept {
  return ch::span<const IncidentEdge>(
      edges_ptr_ + static_cast<std::ptrdiff_t>(adjacency_ptr_[u]),
      static_cast<std::size_t>(adjacency_ptr_[u + 1] - adjacency_ptr_[u]));
}

}  // namespace ch
