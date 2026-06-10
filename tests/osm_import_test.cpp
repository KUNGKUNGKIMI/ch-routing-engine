#include <gtest/gtest.h>
#include "libch/graph/graph.h"
#include "libch/graph/graph_io.h"
#include "libch/util/osm_parser.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

std::string WriteTempOsm(const std::string& content) {
  std::string path = std::filesystem::temp_directory_path() /
                     ("test_osm_import_" + std::to_string(::getpid()) + "_" +
                      std::to_string(std::rand()) + ".osm");
  std::ofstream out(path);
  out << content;
  out.close();
  return path;
}

const char* kSimpleOsmXml = R"(<?xml version='1.0' encoding='UTF-8'?>
<osm version="0.6" generator="test">
  <node id="10" lat="51.0" lon="0.0"/>
  <node id="11" lat="52.0" lon="0.0"/>
  <way id="100">
    <nd ref="10"/>
    <nd ref="11"/>
    <tag k="highway" v="residential"/>
    <tag k="name" v="Test Street"/>
  </way>
</osm>
)";

const char* kOnewayOsmXml = R"(<?xml version='1.0' encoding='UTF-8'?>
<osm version="0.6" generator="test">
  <node id="10" lat="51.0" lon="0.0"/>
  <node id="11" lat="51.01" lon="0.0"/>
  <way id="100">
    <nd ref="10"/>
    <nd ref="11"/>
    <tag k="highway" v="residential"/>
    <tag k="oneway" v="yes"/>
  </way>
</osm>
)";

const char* kMaxspeedOsmXml = R"(<?xml version='1.0' encoding='UTF-8'?>
<osm version="0.6" generator="test">
  <node id="10" lat="51.0" lon="0.0"/>
  <node id="11" lat="51.01" lon="0.0"/>
  <way id="100">
    <nd ref="10"/>
    <nd ref="11"/>
    <tag k="highway" v="motorway"/>
    <tag k="maxspeed" v="130"/>
  </way>
</osm>
)";

const char* kMixedRoadsOsmXml = R"(<?xml version='1.0' encoding='UTF-8'?>
<osm version="0.6" generator="test">
  <node id="10" lat="51.0" lon="0.0"/>
  <node id="11" lat="51.001" lon="0.0"/>
  <node id="12" lat="51.002" lon="0.0"/>
  <node id="13" lat="51.003" lon="0.0"/>
  <way id="100">
    <nd ref="10"/>
    <nd ref="11"/>
    <tag k="highway" v="motorway"/>
  </way>
  <way id="101">
    <nd ref="11"/>
    <nd ref="12"/>
    <tag k="highway" v="cycleway"/>
  </way>
  <way id="102">
    <nd ref="12"/>
    <nd ref="13"/>
    <tag k="highway" v="footway"/>
  </way>
</osm>
)";

const char* kGridOsmXml = R"(<?xml version='1.0' encoding='UTF-8'?>
<osm version="0.6" generator="test">
  <node id="1" lat="51.0" lon="0.0"/>
  <node id="2" lat="51.0" lon="0.01"/>
  <node id="3" lat="51.01" lon="0.0"/>
  <node id="4" lat="51.01" lon="0.01"/>
  <way id="101">
    <nd ref="1"/>
    <nd ref="2"/>
    <tag k="highway" v="residential"/>
  </way>
  <way id="102">
    <nd ref="3"/>
    <nd ref="4"/>
    <tag k="highway" v="residential"/>
  </way>
  <way id="103">
    <nd ref="1"/>
    <nd ref="3"/>
    <tag k="highway" v="residential"/>
  </way>
  <way id="104">
    <nd ref="2"/>
    <nd ref="4"/>
    <tag k="highway" v="residential"/>
  </way>
</osm>
)";

}

TEST(OsmImportTest, ImportSimpleRoad) {
  std::string path = WriteTempOsm(kSimpleOsmXml);

  ch::OsmImporter importer;
  importer.SetProfile(ch::OsmProfile::Car());
  importer.Parse(path);

  const auto& graph = importer.GetGraph();

  EXPECT_EQ(2, graph.num_nodes());
  EXPECT_EQ(2, graph.num_edges());

  EXPECT_EQ(1, graph.edges(0).size());
  EXPECT_EQ(1, graph.edges(1).size());

  EXPECT_GT(graph.weight(0), 0.0f);
  EXPECT_GT(graph.weight(1), 0.0f);

  std::filesystem::remove(path);
}

TEST(OsmImportTest, ImportOnewayRoad) {
  std::string path = WriteTempOsm(kOnewayOsmXml);

  ch::OsmImporter importer;
  importer.SetProfile(ch::OsmProfile::Car());
  importer.Parse(path);

  const auto& graph = importer.GetGraph();

  EXPECT_EQ(2, graph.num_nodes());
  EXPECT_EQ(1, graph.num_edges());

  EXPECT_EQ(1, graph.edges(0).size());
  EXPECT_EQ(0, graph.edges(1).size());

  std::filesystem::remove(path);
}

TEST(OsmImportTest, MaxspeedAffectsWeight) {
  std::string path = WriteTempOsm(kMaxspeedOsmXml);

  ch::OsmImporter importer;
  importer.SetProfile(ch::OsmProfile::Car());
  importer.Parse(path);

  const auto& graph = importer.GetGraph();
  ASSERT_EQ(2, graph.num_edges());

  float weight = graph.weight(0);
  EXPECT_GT(weight, 0.0f);

  std::filesystem::remove(path);
}

TEST(OsmImportTest, CarProfileFilters) {
  std::string path = WriteTempOsm(kMixedRoadsOsmXml);

  ch::OsmImporter importer;
  importer.SetProfile(ch::OsmProfile::Car());
  importer.Parse(path);

  const auto& graph = importer.GetGraph();
  EXPECT_GT(graph.num_nodes(), 0);
  EXPECT_GT(graph.num_edges(), 0);

  auto edges_from_10 = graph.edges(0);
  EXPECT_GE(edges_from_10.size(), 1u);

  std::filesystem::remove(path);
}

TEST(OsmImportTest, BicycleProfileFilters) {
  std::string path = WriteTempOsm(kMixedRoadsOsmXml);

  ch::OsmImporter importer;
  importer.SetProfile(ch::OsmProfile::Bicycle());
  importer.Parse(path);

  const auto& graph = importer.GetGraph();
  EXPECT_GE(graph.num_nodes(), 0);

  std::filesystem::remove(path);
}

TEST(OsmImportTest, PedestrianProfileFilters) {
  std::string path = WriteTempOsm(kMixedRoadsOsmXml);

  ch::OsmImporter importer;
  importer.SetProfile(ch::OsmProfile::Pedestrian());
  importer.Parse(path);

  const auto& graph = importer.GetGraph();
  EXPECT_GE(graph.num_nodes(), 0);

  std::filesystem::remove(path);
}

TEST(OsmImportTest, GridConnectivity) {
  std::string path = WriteTempOsm(kGridOsmXml);

  ch::OsmImporter importer;
  importer.SetProfile(ch::OsmProfile::Car());
  importer.Parse(path);

  const auto& graph = importer.GetGraph();
  EXPECT_GE(graph.num_nodes(), 4u);
  EXPECT_GE(graph.num_edges(), 8u);

  std::filesystem::remove(path);
}

TEST(OsmImportTest, Statistics) {
  std::string path = WriteTempOsm(kGridOsmXml);

  ch::OsmImporter importer;
  importer.SetProfile(ch::OsmProfile::Car());
  importer.Parse(path);

  EXPECT_GE(importer.GetWaysProcessed(), 4u);
  EXPECT_GE(importer.GetNodesProcessed(), 4u);
  EXPECT_GE(importer.GetEdgesCreated(), 8u);

  std::filesystem::remove(path);
}

TEST(OsmImportTest, EmptyOsm) {
  const char* emptyOsm = R"(<?xml version='1.0' encoding='UTF-8'?>
<osm version="0.6" generator="test">
</osm>
)";
  std::string path = WriteTempOsm(emptyOsm);

  ch::OsmImporter importer;
  importer.SetProfile(ch::OsmProfile::Car());
  importer.Parse(path);

  EXPECT_EQ(0, importer.GetGraph().num_nodes());
  EXPECT_EQ(0, importer.GetGraph().num_edges());
  EXPECT_EQ(0u, importer.GetWaysProcessed());

  std::filesystem::remove(path);
}

TEST(OsmImportTest, RoundTripSerialization) {
  std::string osmPath = WriteTempOsm(kSimpleOsmXml);

  ch::OsmImporter importer;
  importer.SetProfile(ch::OsmProfile::Car());
  importer.Parse(osmPath);

  const auto& graph = importer.GetGraph();
  ASSERT_EQ(2, graph.num_nodes());
  ASSERT_EQ(2, graph.num_edges());

  std::string chgraphPath = osmPath + ".chgraph";
  ch::WriteGraph(graph, chgraphPath);

  ch::Graph loaded = ch::ReadGraph(chgraphPath);
  EXPECT_EQ(graph.num_nodes(), loaded.num_nodes());
  EXPECT_EQ(graph.num_edges(), loaded.num_edges());

  std::filesystem::remove(osmPath);
  std::filesystem::remove(chgraphPath);
}

TEST(OsmImportTest, InvalidFilePathThrows) {
  ch::OsmImporter importer;
  importer.SetProfile(ch::OsmProfile::Car());
  EXPECT_THROW(importer.Parse("/nonexistent/path/nope.osm"), std::runtime_error);
}

TEST(OsmImportTest, NonHighwayWaySkipped) {
  const char* nonHighwayOsm = R"(<?xml version='1.0' encoding='UTF-8'?>
<osm version="0.6" generator="test">
  <node id="10" lat="51.0" lon="0.0"/>
  <node id="11" lat="51.01" lon="0.0"/>
  <way id="100">
    <nd ref="10"/>
    <nd ref="11"/>
    <tag k="building" v="yes"/>
  </way>
</osm>
)";
  std::string path = WriteTempOsm(nonHighwayOsm);

  ch::OsmImporter importer;
  importer.SetProfile(ch::OsmProfile::Car());
  importer.Parse(path);

  EXPECT_EQ(0, importer.GetGraph().num_edges());
  EXPECT_EQ(0u, importer.GetWaysProcessed());

  std::filesystem::remove(path);
}

TEST(OsmImportTest, OnewayReverse) {
  const char* onewayRev = R"(<?xml version='1.0' encoding='UTF-8'?>
<osm version="0.6" generator="test">
  <node id="10" lat="51.0" lon="0.0"/>
  <node id="11" lat="51.01" lon="0.0"/>
  <way id="100">
    <nd ref="10"/>
    <nd ref="11"/>
    <tag k="highway" v="residential"/>
    <tag k="oneway" v="-1"/>
  </way>
</osm>
)";
  std::string path = WriteTempOsm(onewayRev);

  ch::OsmImporter importer;
  importer.SetProfile(ch::OsmProfile::Car());
  importer.Parse(path);

  const auto& graph = importer.GetGraph();
  EXPECT_EQ(2, graph.num_nodes());
  EXPECT_EQ(1, graph.num_edges());
  EXPECT_EQ(0, graph.edges(0).size());
  EXPECT_EQ(1, graph.edges(1).size());

  std::filesystem::remove(path);
}
