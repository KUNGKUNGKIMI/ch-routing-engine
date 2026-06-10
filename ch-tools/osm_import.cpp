#include "libch/graph/graph_io.h"
#include "libch/util/osm_parser.h"

#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

int main(int argc, char* argv[]) {
  std::string input_path;
  std::string output_path;
  std::string profile_name = "car";

  for (int i = 1; i < argc; ++i) {
    std::string arg(argv[i]);
    if (arg == "--input" && i + 1 < argc) {
      input_path = argv[++i];
    } else if (arg == "--output" && i + 1 < argc) {
      output_path = argv[++i];
    } else if (arg == "--profile" && i + 1 < argc) {
      profile_name = argv[++i];
    } else if (arg == "--help" || arg == "-h") {
      std::cout << "ch-osm-import — Import OpenStreetMap data into CH graph format\n\n"
                << "Usage: ch-osm-import --input <file.osm.pbf> --output <file.chgraph> "
                   "[--profile car|bicycle|pedestrian]\n\n"
                << "  --input <path>    Input OSM file (.osm or .osm.pbf)\n"
                << "  --output <path>   Output .chgraph binary file\n"
                << "  --profile <name>   Travel profile: car, bicycle, pedestrian (default: car)\n"
                << "  --help, -h         Show this help message\n";
      return 0;
    }
  }

  if (input_path.empty()) {
    std::cerr << "Error: --input is required\n";
    std::cerr << "Usage: ch-osm-import --input <file.osm.pbf> --output <file.chgraph> "
                 "[--profile car|bicycle|pedestrian]\n";
    return 1;
  }

  if (output_path.empty()) {
    std::cerr << "Error: --output is required\n";
    return 1;
  }

  ch::OsmProfile profile;
  if (profile_name == "car") {
    profile = ch::OsmProfile::Car();
  } else if (profile_name == "bicycle") {
    profile = ch::OsmProfile::Bicycle();
  } else if (profile_name == "pedestrian") {
    profile = ch::OsmProfile::Pedestrian();
  } else {
    std::cerr << "Error: unknown profile '" << profile_name
              << "'. Use car, bicycle, or pedestrian.\n";
    return 1;
  }

  ch::OsmImporter importer;
  importer.SetProfile(profile);

  try {
    std::cout << "Parsing OSM file: " << input_path << "\n";
    importer.Parse(input_path);

    const auto& graph = importer.GetGraph();
    std::cout << "  Nodes: " << graph.num_nodes() << "\n";
    std::cout << "  Edges: " << graph.num_edges() << "\n";
    std::cout << "  Ways processed: " << importer.GetWaysProcessed() << "\n";
    std::cout << "  OSM nodes: " << importer.GetNodesProcessed() << "\n";
    std::cout << "  Directed edges created: " << importer.GetEdgesCreated() << "\n";

    std::cout << "Writing graph to: " << output_path << "\n";
    ch::WriteGraph(graph, output_path);

    std::cout << "Done.\n";
  } catch (const std::exception& e) {
    std::cerr << "Error: " << e.what() << "\n";
    return 1;
  }

  return 0;
}
