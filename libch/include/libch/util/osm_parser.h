#ifndef LIBCH_UTIL_OSM_PARSER_H_
#define LIBCH_UTIL_OSM_PARSER_H_

#include "libch/graph/graph.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ch {

struct OsmNode {
  int64_t id;
  double lon;
  double lat;
};

struct OsmWay {
  int64_t id;
  std::vector<int64_t> node_refs;
  std::string highway_tag;
  bool oneway = false;
  bool oneway_reverse = false;
  int maxspeed_kmh = 0;
  std::string name;
};

struct OsmProfile {
  std::unordered_set<std::string> allowed_highways;
  double default_speed_kmh = 50.0;

  static OsmProfile Car();
  static OsmProfile Bicycle();
  static OsmProfile Pedestrian();
};

class OsmImporter {
 public:
  void SetProfile(const OsmProfile& profile) { profile_ = profile; }

  void Parse(const std::string& path);

  const Graph& GetGraph() const { return graph_; }

  size_t GetWaysProcessed() const { return ways_processed_; }
  size_t GetNodesProcessed() const { return nodes_processed_; }
  size_t GetEdgesCreated() const { return edges_created_; }

 private:
  OsmProfile profile_{OsmProfile::Car()};
  Graph graph_;
  size_t ways_processed_ = 0;
  size_t nodes_processed_ = 0;
  size_t edges_created_ = 0;
};

}

#endif
