#ifndef LIBCH_CLUSTER_PARTITION_H_
#define LIBCH_CLUSTER_PARTITION_H_

#include "libch/graph/graph.h"

#include <cstdint>
#include <utility>
#include <vector>

namespace ch {

using PartitionId = uint32_t;

enum class PartitionStrategy { Grid, Geohash };

struct PartitionResult {
  std::vector<PartitionId> node_partition;
  std::vector<Graph> partitions;
  std::vector<Graph::NodeId> border_nodes;
};

PartitionResult PartitionGraph(const Graph& graph, int num_partitions,
                               PartitionStrategy strategy,
                               const std::vector<std::pair<double, double>>& coords);

}  // namespace ch

#endif  // LIBCH_CLUSTER_PARTITION_H_
