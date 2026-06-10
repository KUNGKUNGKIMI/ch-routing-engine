#include "libch/util/osm_parser.h"

#include <cstdlib>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <unordered_map>

#include <osmium/handler.hpp>
#include <osmium/io/any_input.hpp>
#include <osmium/osm/node.hpp>
#include <osmium/osm/way.hpp>
#include <osmium/osm/types.hpp>
#include <osmium/visitor.hpp>

namespace ch {

namespace {

OsmProfile CarProfile() {
  OsmProfile p;
  p.allowed_highways = {"motorway", "motorway_link", "trunk", "trunk_link",
                        "primary", "primary_link", "secondary", "secondary_link",
                        "tertiary", "tertiary_link", "unclassified",
                        "residential", "living_street", "service", "road"};
  p.default_speed_kmh = 50.0;
  return p;
}

OsmProfile BicycleProfile() {
  OsmProfile p;
  p.allowed_highways = {"cycleway", "residential", "living_street",
                        "unclassified", "tertiary", "secondary",
                        "primary", "track", "path", "service", "road"};
  p.default_speed_kmh = 15.0;
  return p;
}

OsmProfile PedestrianProfile() {
  OsmProfile p;
  p.allowed_highways = {"footway", "pedestrian", "path", "sidewalk",
                        "steps", "living_street", "residential",
                        "service", "track", "road", "unclassified",
                        "cycleway"};
  p.default_speed_kmh = 5.0;
  return p;
}

class OsmHandler : public osmium::handler::Handler {
 public:
  explicit OsmHandler(const OsmProfile& profile) : profile_(profile) {}

  void node(const osmium::Node& node) {
    int64_t id = static_cast<int64_t>(node.id());
    osmium::Location loc = node.location();
    if (!loc.valid()) return;
    node_map_[id] = OsmNode{id, loc.lon(), loc.lat()};
  }

  void way(const osmium::Way& way) {
    const char* highway = way.tags()["highway"];
    if (!highway) return;

    std::string highway_str(highway);
    if (profile_.allowed_highways.find(highway_str) == profile_.allowed_highways.end()) {
      return;
    }

    OsmWay osm_way;
    osm_way.id = static_cast<int64_t>(way.id());
    osm_way.highway_tag = highway_str;

    osm_way.oneway = false;
    osm_way.oneway_reverse = false;
    const char* oneway_tag = way.tags()["oneway"];
    if (oneway_tag) {
      std::string ow(oneway_tag);
      if (ow == "yes" || ow == "true" || ow == "1") {
        osm_way.oneway = true;
      } else if (ow == "-1" || ow == "reverse") {
        osm_way.oneway_reverse = true;
      }
    }

    osm_way.maxspeed_kmh = 0;
    const char* maxspeed_tag = way.tags()["maxspeed"];
    if (maxspeed_tag) {
      char* end = nullptr;
      long val = std::strtol(maxspeed_tag, &end, 10);
      if (end != maxspeed_tag && *end == '\0' && val > 0) {
        osm_way.maxspeed_kmh = static_cast<int>(val);
      }
    }

    const char* name_tag = way.tags()["name"];
    if (name_tag) {
      osm_way.name = std::string(name_tag);
    }

    for (const auto& nd : way.nodes()) {
      osm_way.node_refs.push_back(static_cast<int64_t>(nd.ref()));
    }

    if (osm_way.node_refs.size() >= 2) {
      ways_.push_back(std::move(osm_way));
    }
  }

  const std::vector<OsmWay>& ways() const { return ways_; }
  const std::unordered_map<int64_t, OsmNode>& node_map() const { return node_map_; }

 private:
  const OsmProfile& profile_;
  std::unordered_map<int64_t, OsmNode> node_map_;
  std::vector<OsmWay> ways_;
};

}

OsmProfile OsmProfile::Car() { return CarProfile(); }
OsmProfile OsmProfile::Bicycle() { return BicycleProfile(); }
OsmProfile OsmProfile::Pedestrian() { return PedestrianProfile(); }

void OsmImporter::Parse(const std::string& path) {
  std::ifstream check(path);
  if (!check.good()) {
    throw std::runtime_error("OsmImporter: cannot open file '" + path + "'");
  }
  check.close();

  osmium::io::File input_file(path);
  OsmHandler handler(profile_);
  osmium::io::Reader reader(input_file);
  osmium::apply(reader, handler);
  reader.close();

  const auto& ways = handler.ways();
  const auto& node_map = handler.node_map();

  ways_processed_ = ways.size();

  if (ways.empty()) {
    nodes_processed_ = 0;
    edges_created_ = 0;
    graph_ = Graph();
    return;
  }

  std::unordered_map<int64_t, Graph::NodeId> node_id_to_index;
  std::vector<int64_t> node_ids;

  for (const auto& way : ways) {
    for (int64_t ref : way.node_refs) {
      if (node_id_to_index.find(ref) == node_id_to_index.end()) {
        Graph::NodeId idx = static_cast<Graph::NodeId>(node_ids.size());
        node_id_to_index[ref] = idx;
        node_ids.push_back(ref);
      }
    }
  }
  nodes_processed_ = node_ids.size();

  std::vector<Graph::DirectedEdge> edges;

  for (const auto& way : ways) {
    if (way.node_refs.size() < 2) continue;

    int speed_kmh = way.maxspeed_kmh;
    if (speed_kmh <= 0) {
      speed_kmh = static_cast<int>(profile_.default_speed_kmh);
    }
    double speed_ms = static_cast<double>(speed_kmh) / 3.6;

    for (size_t i = 0; i + 1 < way.node_refs.size(); ++i) {
      int64_t from_osm = way.node_refs[i];
      int64_t to_osm = way.node_refs[i + 1];

      auto fit = node_id_to_index.find(from_osm);
      auto tit = node_id_to_index.find(to_osm);
      if (fit == node_id_to_index.end() || tit == node_id_to_index.end()) {
        continue;
      }

      Graph::NodeId from_idx = fit->second;
      Graph::NodeId to_idx = tit->second;

      double distance = 0.0;
      auto nf = node_map.find(from_osm);
      auto nt = node_map.find(to_osm);
      if (nf != node_map.end() && nt != node_map.end()) {
        double dlat = (nt->second.lat - nf->second.lat) * (M_PI / 180.0);
        double dlon = (nt->second.lon - nf->second.lon) * (M_PI / 180.0);
        double lat1 = nf->second.lat * (M_PI / 180.0);
        double lat2 = nt->second.lat * (M_PI / 180.0);
        double a = std::sin(dlat / 2.0) * std::sin(dlat / 2.0) +
                   std::cos(lat1) * std::cos(lat2) *
                       std::sin(dlon / 2.0) * std::sin(dlon / 2.0);
        double c = 2.0 * std::atan2(std::sqrt(a), std::sqrt(1.0 - a));
        distance = 6371000.0 * c;
      } else {
        distance = 100.0;
      }

      Graph::EdgeWeight weight = static_cast<Graph::EdgeWeight>(distance / speed_ms);

      if (way.oneway) {
        edges.push_back({from_idx, to_idx, weight});
      } else if (way.oneway_reverse) {
        edges.push_back({to_idx, from_idx, weight});
      } else {
        edges.push_back({from_idx, to_idx, weight});
        edges.push_back({to_idx, from_idx, weight});
      }
    }
  }

  edges_created_ = edges.size();
  graph_ = Graph();
  if (!edges.empty()) {
    graph_.BuildFromEdgeList(ch::span<const Graph::DirectedEdge>(edges));
  }
}

}  // namespace ch

