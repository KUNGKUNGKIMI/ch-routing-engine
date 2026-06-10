#ifndef LIBCH_GRAPH_SERIALIZATION_H_
#define LIBCH_GRAPH_SERIALIZATION_H_

#include "libch/graph/graph.h"

#include <cstdint>
#include <vector>

namespace ch {

#pragma pack(push, 1)
struct GraphHeader {
  char     magic[4];       // "CHGR"
  uint32_t version;        // format version (1)
  uint64_t num_nodes;
  uint64_t num_edges;
  uint32_t checksum;       // CRC32 of payload
};
#pragma pack(pop)

std::vector<uint8_t> SerializeGraph(const Graph& graph);

// Decode into an owned Graph (copies from the buffer).
Graph DeserializeGraph(ch::span<const uint8_t> data);

// Zero-copy: create a Graph that references data directly.
// The caller must keep the underlying buffer alive for the Graph's lifetime.
Graph DeserializeGraphBorrowed(ch::span<const uint8_t> data);

GraphHeader ReadGraphHeader(ch::span<const uint8_t> data);

}  // namespace ch

#endif  // LIBCH_GRAPH_SERIALIZATION_H_
