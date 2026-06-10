#ifndef LIBCH_GRAPH_GRAPH_IO_H_
#define LIBCH_GRAPH_GRAPH_IO_H_

#include "libch/graph/graph.h"

#include <string>

namespace ch {

void WriteGraph(const Graph& graph, const std::string& path);

Graph ReadGraph(const std::string& path);

Graph MMapGraph(const std::string& path);

}  // namespace ch

#endif  // LIBCH_GRAPH_GRAPH_IO_H_
