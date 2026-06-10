#ifndef LIBCH_UTIL_GRAPH_GENERATOR_H_
#define LIBCH_UTIL_GRAPH_GENERATOR_H_

#include "libch/graph/graph.h"

#include <vector>

namespace ch {

class GraphGenerator {
 public:
  // Grid graph: width×height nodes connected in a grid, unit weights
  static std::vector<Graph::Edge> GridGraph(int width, int height);

  // Random graph: nodes with avg_degree random connections, random weights
  static std::vector<Graph::Edge> RandomGraph(int nodes, int avg_degree,
                                               unsigned seed = 42);

  // Road-like graph: nodes placed in 2D space, edges connect nearby nodes
  // with weight = Euclidean distance, forming a planar-ish topology
  static std::vector<Graph::Edge> RoadLikeGraph(int nodes, unsigned seed = 42);

  // Pathological graph: worst-case for CH (fully connected with uniform weights)
  static std::vector<Graph::Edge> PathologicalGraph(int nodes);
};

}  // namespace ch

#endif  // LIBCH_UTIL_GRAPH_GENERATOR_H_
