#ifndef LIBCH_GRAPH_GRAPH_H_
#define LIBCH_GRAPH_GRAPH_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <type_traits>
#include <vector>

// ─────────────────────────────────────────────────────────────────────────────
//  ch — CH Routing Engine namespace
// ─────────────────────────────────────────────────────────────────────────────
namespace ch {

// ─────────────────────────────────────────────────────────────────────────────
//  span — lightweight non-owning view (C++17 polyfill for ch::span)
// ─────────────────────────────────────────────────────────────────────────────
template <typename T>
class span {
 public:
  using element_type    = T;
  using value_type      = std::remove_cv_t<T>;
  using size_type       = std::size_t;
  using difference_type = std::ptrdiff_t;
  using reference       = T&;
  using const_reference = const T&;
  using pointer         = T*;
  using const_pointer   = const T*;
  using iterator        = T*;

  constexpr span() noexcept : data_(nullptr), size_(0) {}
  constexpr span(pointer data, size_type size) noexcept : data_(data), size_(size) {}
  template <typename U>
  constexpr span(U* data, size_type size) noexcept : data_(data), size_(size) {}

  // Implicit conversion from contiguous containers with compatible element type
  template <typename Container,
            typename Cv = typename Container::value_type,
            typename = std::enable_if_t<
                std::is_same_v<std::remove_cv_t<Cv>, std::remove_cv_t<value_type>>>,
            typename = decltype(std::declval<const Container>().data()),
            typename = decltype(std::declval<const Container>().size())>
  constexpr span(const Container& c) noexcept
      : data_(c.data()), size_(c.size()) {}

  constexpr pointer   data() const noexcept { return data_; }
  constexpr size_type size() const noexcept  { return size_; }
  constexpr bool      empty() const noexcept { return size_ == 0; }

  constexpr reference operator[](size_type i) const { return data_[i]; }

  constexpr iterator begin() const noexcept { return data_; }
  constexpr iterator end()   const noexcept { return data_ + size_; }

 private:
  pointer  data_;
  size_type size_;
};

// ─────────────────────────────────────────────────────────────────────────────
//  Graph — CSR (Compressed Sparse Row) adjacency storage
//
//  Stores a directed graph using three parallel CSR arrays so the
//  representation is compact, cache-friendly, and memory-mappable.
//  Undirected edges are expanded into two directed arcs at build time.
// ─────────────────────────────────────────────────────────────────────────────
class Graph {
 public:
  // ---------------------------------------------------------------------------
  //  Public type aliases
  // ---------------------------------------------------------------------------
  using NodeId      = uint32_t;
  using EdgeId      = uint64_t;
  using EdgeWeight  = float;

  // ---------------------------------------------------------------------------
  //  Public data structures
  // ---------------------------------------------------------------------------
  struct Edge {
    NodeId     from;
    NodeId     to;
    EdgeWeight weight;
  };

  struct DirectedEdge {
    NodeId     from;
    NodeId     to;
    EdgeWeight weight;
  };

  struct IncidentEdge {
    NodeId     target;
    EdgeWeight weight;
    EdgeId     id;
  };

  // ---------------------------------------------------------------------------
  //  Construction
  // ---------------------------------------------------------------------------
  void BuildFromEdgeList(ch::span<const Edge> edges);
  void BuildFromEdgeList(ch::span<const DirectedEdge> edges);

  // ---------------------------------------------------------------------------
  //  Accessors
  // ---------------------------------------------------------------------------
  [[nodiscard]] NodeId num_nodes() const noexcept { return num_nodes_; }
  [[nodiscard]] EdgeId num_edges() const noexcept {
    return (adjacency_count_ == 0) ? 0 : adjacency_ptr_[num_nodes_];
  }

  [[nodiscard]] ch::span<const IncidentEdge> edges(NodeId u) const noexcept;
  [[nodiscard]] NodeId   target(EdgeId e) const noexcept { return edges_ptr_[e].target; }
  [[nodiscard]] EdgeWeight weight(EdgeId e) const noexcept { return edges_ptr_[e].weight; }

  // ---------------------------------------------------------------------------
  //  CSR iteration support
  // ---------------------------------------------------------------------------
  [[nodiscard]] EdgeId node_begin(NodeId u) const noexcept { return adjacency_ptr_[u]; }
  [[nodiscard]] EdgeId node_end(NodeId u) const noexcept   { return adjacency_ptr_[u + 1]; }

  // ---------------------------------------------------------------------------
  //  Mutation (for CCH phase) — only valid in owned mode
  // ---------------------------------------------------------------------------
  void UpdateEdgeWeight(EdgeId e, EdgeWeight new_weight) noexcept {
    edges_owned_[e].weight = new_weight;
  }

  // ---------------------------------------------------------------------------
  //  Zero-copy factory — borrows pre-built CSR arrays (no copy)
  //
  //  The graph points directly into external memory. The caller must ensure
  //  the underlying memory outlives this Graph. No mutation is allowed on a
  //  borrowed graph (UpdateEdgeWeight will silently no-op).
  //
  //  Optional memory_keeper: a shared pointer to an object whose lifetime
  //  keeps the borrowed memory alive (e.g., a mmap region).
  // ---------------------------------------------------------------------------
  static Graph BorrowFromExternal(
      NodeId num_nodes,
      const EdgeId* adjacency,
      const IncidentEdge* edges,
      std::shared_ptr<const void> memory_keeper = nullptr) noexcept {
    Graph g;
    g.num_nodes_        = num_nodes;
    g.adjacency_ptr_    = adjacency;
    g.adjacency_count_  = num_nodes + 1;
    g.edges_ptr_        = edges;
    g.edges_count_      = adjacency ? adjacency[num_nodes] : 0;
    g.is_borrowed_      = true;
    g.memory_keeper_    = std::move(memory_keeper);
    return g;
  }

  // ---------------------------------------------------------------------------
  //  Check whether this graph owns its storage
  // ---------------------------------------------------------------------------
  [[nodiscard]] bool is_borrowed() const noexcept { return is_borrowed_; }

 private:
  // ── CSR storage (two modes) ────────────────────────────────────────────────
  NodeId num_nodes_ = 0;

  // Owned storage (default mode — populated by BuildFromEdgeList)
  std::vector<EdgeId>      adjacency_owned_;
  std::vector<IncidentEdge> edges_owned_;

  // Pointers to the effective data — in owned mode they alias the vectors
  // above; in borrowed mode they point into external (mmap'ed) memory.
  const EdgeId*      adjacency_ptr_ = nullptr;
  size_t             adjacency_count_ = 0;
  const IncidentEdge* edges_ptr_   = nullptr;
  size_t             edges_count_  = 0;

  bool is_borrowed_ = false;

  // Keeps external memory (e.g., mmap region) alive for borrowed graphs
  std::shared_ptr<const void> memory_keeper_;

  // Ensure pointers are valid after copy/assignment of owned graphs
  void FixupAfterCopy() {
    if (!is_borrowed_) {
      adjacency_ptr_ = adjacency_owned_.data();
      adjacency_count_ = adjacency_owned_.size();
      edges_ptr_ = edges_owned_.data();
      edges_count_ = edges_owned_.size();
    }
  }

 public:
  Graph() = default;
  Graph(const Graph& other)
      : num_nodes_(other.num_nodes_),
        adjacency_owned_(other.adjacency_owned_),
        edges_owned_(other.edges_owned_),
        is_borrowed_(other.is_borrowed_),
        memory_keeper_(other.memory_keeper_) {
    FixupAfterCopy();
  }
  Graph& operator=(const Graph& other) {
    if (this != &other) {
      num_nodes_       = other.num_nodes_;
      adjacency_owned_ = other.adjacency_owned_;
      edges_owned_     = other.edges_owned_;
      is_borrowed_     = other.is_borrowed_;
      memory_keeper_   = other.memory_keeper_;
      FixupAfterCopy();
    }
    return *this;
  }
  Graph(Graph&&) = default;
  Graph& operator=(Graph&&) = default;

 private:
  template <typename EdgeT>
  void BuildFromEdgeListImpl(ch::span<const EdgeT> edges);

  // Ensure internal pointers are synchronised with owned vectors
  void SyncOwnedPointers() noexcept {
    adjacency_ptr_ = adjacency_owned_.data();
    adjacency_count_ = adjacency_owned_.size();
    edges_ptr_ = edges_owned_.data();
    edges_count_ = edges_owned_.size();
  }
};

}  // namespace ch

#endif  // LIBCH_GRAPH_GRAPH_H_
