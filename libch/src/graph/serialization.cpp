#include "libch/graph/serialization.h"

#include <array>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace ch {

namespace {

constexpr uint32_t kCrc32Polynomial = 0xEDB88320u;

constexpr auto MakeCrc32Table() -> std::array<uint32_t, 256> {
  std::array<uint32_t, 256> table{};
  for (uint32_t i = 0; i < 256; ++i) {
    uint32_t crc = i;
    for (int j = 0; j < 8; ++j) {
      crc = (crc & 1u) ? ((crc >> 1) ^ kCrc32Polynomial) : (crc >> 1);
    }
    table[i] = crc;
  }
  return table;
}

uint32_t Crc32(const uint8_t* data, size_t size) {
  static const auto kTable = MakeCrc32Table();
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < size; ++i) {
    crc = kTable[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
  }
  return crc ^ 0xFFFFFFFFu;
}

template <typename T>
void WriteLittleEndian(uint8_t* dst, T value) {
  std::memcpy(dst, &value, sizeof(T));
}

}  // namespace

std::vector<uint8_t> SerializeGraph(const Graph& graph) {
  const uint64_t num_nodes = static_cast<uint64_t>(graph.num_nodes());
  const uint64_t num_edges = static_cast<uint64_t>(graph.num_edges());

  // New v2 format: adjacency (uint64_t[]) + edges (IncidentEdge[])
  // This matches Graph's in-memory layout exactly, enabling zero-copy mmap.
  const size_t adjacency_bytes =
      static_cast<size_t>(num_nodes + 1) * sizeof(uint64_t);
  const size_t edges_bytes =
      static_cast<size_t>(num_edges) * sizeof(Graph::IncidentEdge);
  const size_t payload_bytes = adjacency_bytes + edges_bytes;

  std::vector<uint8_t> buffer(sizeof(GraphHeader) + payload_bytes);
  auto* header = reinterpret_cast<GraphHeader*>(buffer.data());

  std::memcpy(header->magic, "CHGR", 4);
  header->version = 2;
  header->num_nodes = num_nodes;
  header->num_edges = num_edges;
  header->checksum = 0;

  uint8_t* payload = buffer.data() + sizeof(GraphHeader);

  // Adjacency: (num_nodes+1) uint64_t CSR pointer array
  auto* adj_out = reinterpret_cast<uint64_t*>(payload);
  if (num_nodes == 0) {
    adj_out[0] = 0;
  } else {
    for (uint32_t u = 0; u < num_nodes; ++u) {
      adj_out[u] = graph.node_begin(u);
    }
    adj_out[num_nodes] = graph.node_end(static_cast<uint32_t>(num_nodes - 1));
  }

  // Edges: num_edges × IncidentEdge (raw copy — matches Graph's internal format)
  auto* edges_out = reinterpret_cast<Graph::IncidentEdge*>(
      payload + adjacency_bytes);
  for (uint64_t e = 0; e < num_edges; ++e) {
    edges_out[e] = {graph.target(static_cast<Graph::EdgeId>(e)),
                    graph.weight(static_cast<Graph::EdgeId>(e)),
                    e};
  }

  header->checksum = Crc32(payload, payload_bytes);
  return buffer;
}

Graph DeserializeGraph(ch::span<const uint8_t> data) {
  GraphHeader header = ReadGraphHeader(data);

  const uint64_t num_nodes = header.num_nodes;
  const uint64_t num_edges = header.num_edges;

  const size_t adjacency_bytes =
      static_cast<size_t>(num_nodes + 1) * sizeof(uint64_t);
  const size_t payload_bytes =
      adjacency_bytes + static_cast<size_t>(num_edges) * sizeof(Graph::IncidentEdge);

  if (data.size() < sizeof(GraphHeader) + payload_bytes) {
    throw std::runtime_error(
        "Graph deserialization failed: data too small for payload");
  }

  const uint8_t* payload = data.data() + sizeof(GraphHeader);
  const uint32_t computed_checksum = Crc32(payload, payload_bytes);
  if (computed_checksum != header.checksum) {
    throw std::runtime_error(
        "Graph deserialization failed: checksum mismatch");
  }

  const auto* adj_in = reinterpret_cast<const uint64_t*>(payload);
  const auto* edges_in = reinterpret_cast<const Graph::IncidentEdge*>(
      payload + adjacency_bytes);

  std::vector<Graph::DirectedEdge> dedges;
  dedges.reserve(static_cast<size_t>(num_edges));
  for (uint32_t u = 0; u < num_nodes; ++u) {
    for (uint64_t e = adj_in[u]; e < adj_in[u + 1]; ++e) {
      dedges.push_back(
          {u, edges_in[e].target, edges_in[e].weight});
    }
  }

  Graph g;
  g.BuildFromEdgeList(ch::span<const Graph::DirectedEdge>(dedges));
  return g;
}

Graph DeserializeGraphBorrowed(ch::span<const uint8_t> data) {
  GraphHeader header = ReadGraphHeader(data);

  const uint64_t num_nodes = header.num_nodes;
  const uint64_t num_edges = header.num_edges;

  const size_t adjacency_bytes =
      static_cast<size_t>(num_nodes + 1) * sizeof(uint64_t);
  const size_t payload_bytes =
      adjacency_bytes + static_cast<size_t>(num_edges) * sizeof(Graph::IncidentEdge);

  if (data.size() < sizeof(GraphHeader) + payload_bytes) {
    throw std::runtime_error(
        "DeserializeGraphBorrowed failed: data too small for payload");
  }

  const uint8_t* payload = data.data() + sizeof(GraphHeader);
  const uint32_t computed_checksum = Crc32(payload, payload_bytes);
  if (computed_checksum != header.checksum) {
    throw std::runtime_error(
        "DeserializeGraphBorrowed failed: checksum mismatch");
  }

  const auto* adj_in = reinterpret_cast<const Graph::EdgeId*>(payload);
  const auto* edges_in = reinterpret_cast<const Graph::IncidentEdge*>(
      payload + adjacency_bytes);

  return Graph::BorrowFromExternal(
      static_cast<Graph::NodeId>(num_nodes), adj_in, edges_in);
}

GraphHeader ReadGraphHeader(ch::span<const uint8_t> data) {
  if (data.size() < sizeof(GraphHeader)) {
    throw std::runtime_error("ReadGraphHeader: data too small");
  }
  GraphHeader header;
  std::memcpy(&header, data.data(), sizeof(GraphHeader));

  if (header.magic[0] != 'C' || header.magic[1] != 'H' ||
      header.magic[2] != 'G' || header.magic[3] != 'R') {
    throw std::runtime_error("ReadGraphHeader: invalid magic bytes");
  }

  if (header.version < 1 || header.version > 2) {
    throw std::runtime_error(
        "ReadGraphHeader: unsupported version " +
        std::to_string(header.version));
  }

  return header;
}

}  // namespace ch
