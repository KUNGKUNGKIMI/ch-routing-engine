#include "libch/graph/graph_io.h"
#include "libch/graph/serialization.h"

#include <cerrno>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace ch {

namespace {

struct MmapRegion {
  void*  addr;
  size_t size;

  MmapRegion(const std::string& path) {
    struct stat sb;
    int fd = ::open(path.c_str(), O_RDONLY);
    if (fd == -1) {
      throw std::runtime_error("MMapGraph: failed to open file '" + path +
                               "': " + std::strerror(errno));
    }

    if (::fstat(fd, &sb) == -1) {
      ::close(fd);
      throw std::runtime_error("MMapGraph: failed to stat file '" + path +
                               "': " + std::strerror(errno));
    }

    size = static_cast<size_t>(sb.st_size);
    addr = ::mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
    ::close(fd);

    if (addr == MAP_FAILED) {
      throw std::runtime_error("MMapGraph: mmap failed for file '" + path +
                               "': " + std::strerror(errno));
    }
  }

  ~MmapRegion() {
    if (addr != nullptr && addr != MAP_FAILED) {
      ::munmap(addr, size);
    }
  }

  MmapRegion(const MmapRegion&) = delete;
  MmapRegion& operator=(const MmapRegion&) = delete;

  MmapRegion(MmapRegion&& other) noexcept
      : addr(other.addr), size(other.size) {
    other.addr = nullptr;
    other.size = 0;
  }

  MmapRegion& operator=(MmapRegion&& other) noexcept {
    if (this != &other) {
      if (addr != nullptr && addr != MAP_FAILED) {
        ::munmap(addr, size);
      }
      addr = other.addr;
      size = other.size;
      other.addr = nullptr;
      other.size = 0;
    }
    return *this;
  }
};

}  // namespace

void WriteGraph(const Graph& graph, const std::string& path) {
  std::vector<uint8_t> data = SerializeGraph(graph);

  const std::string tmp_path = path + ".tmp";

  std::ofstream out(tmp_path, std::ios::binary);
  if (!out) {
    throw std::runtime_error("WriteGraph: failed to open '" + tmp_path +
                             "' for writing");
  }

  out.write(reinterpret_cast<const char*>(data.data()),
            static_cast<std::streamsize>(data.size()));
  if (!out) {
    out.close();
    std::filesystem::remove(tmp_path);
    throw std::runtime_error("WriteGraph: write error for '" + tmp_path + "'");
  }

  out.close();

  if (std::rename(tmp_path.c_str(), path.c_str()) != 0) {
    std::filesystem::remove(tmp_path);
    throw std::runtime_error("WriteGraph: rename failed from '" + tmp_path +
                             "' to '" + path + "': " + std::strerror(errno));
  }
}

Graph ReadGraph(const std::string& path) {
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  if (!in) {
    throw std::runtime_error("ReadGraph: failed to open file '" + path + "'");
  }

  std::streamsize file_size = in.tellg();
  if (file_size <= 0) {
    throw std::runtime_error("ReadGraph: empty or unreadable file '" + path +
                             "'");
  }

  in.seekg(0, std::ios::beg);

  std::vector<uint8_t> buffer(static_cast<size_t>(file_size));
  if (!in.read(reinterpret_cast<char*>(buffer.data()), file_size)) {
    throw std::runtime_error("ReadGraph: read error for file '" + path + "'");
  }

  return DeserializeGraph(buffer);
}

Graph MMapGraph(const std::string& path) {
  auto region = std::make_shared<MmapRegion>(path);
  auto data = ch::span<const uint8_t>(
      static_cast<const uint8_t*>(region->addr), region->size);

  GraphHeader header = ReadGraphHeader(data);
  if (header.version != 2) {
    throw std::runtime_error(
        "MMapGraph: unsupported format version " +
        std::to_string(header.version) + " for file: " + path +
        " (expected version 2 for zero-copy mmap)");
  }

  const uint64_t num_nodes = header.num_nodes;
  const uint64_t num_edges = header.num_edges;

  const size_t adjacency_bytes =
      static_cast<size_t>(num_nodes + 1) * sizeof(uint64_t);
  const size_t edges_bytes =
      static_cast<size_t>(num_edges) * sizeof(Graph::IncidentEdge);
  const size_t payload_bytes = adjacency_bytes + edges_bytes;

  if (data.size() < sizeof(GraphHeader) + payload_bytes) {
    throw std::runtime_error(
        "MMapGraph: file too small for payload: " + path);
  }

  const uint8_t* payload = data.data() + sizeof(GraphHeader);
  const auto* adj_in = reinterpret_cast<const Graph::EdgeId*>(payload);
  const auto* edges_in = reinterpret_cast<const Graph::IncidentEdge*>(
      payload + adjacency_bytes);

  // Zero-copy: borrow the mmaped memory directly.
  // The shared_ptr<MmapRegion> keeps the mapping alive for the Graph's lifetime.
  return Graph::BorrowFromExternal(
      static_cast<Graph::NodeId>(num_nodes), adj_in, edges_in,
      std::shared_ptr<const void>(std::move(region)));
}

}  // namespace ch
