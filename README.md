# CH Routing Engine

A high-performance shortest-path routing engine using **Customizable Contraction Hierarchies (CCH)**. Built in C++17 with a focus on fast queries, dynamic weight updates, and cluster-scale deployment.

## Features

- **CCH routing** — Separate topology building from weight customization. Update edge weights in milliseconds without rebuilding the contraction hierarchy.
- **Bidirectional CH queries** — Sub-millisecond shortest-path lookups on large graphs.
- **Dynamic weight updates** — Change edge weights at runtime via API or CLI. The engine recalculates only the affected shortcuts.
- **Isochrone computation** — Find all reachable areas within a cost threshold. Returns convex hull polygons.
- **Map matching** — Hidden Markov Model (HMM) map matching via Viterbi. Snap noisy GPS traces to the road network.
- **Turn restrictions** — Query engine respects no-turn, no-left, no-right restrictions at intersections.
- **Clustered deployment** — Partition large graphs across multiple servers. The coordinator stitches cross-partition paths together.
- **OSM import** — Import OpenStreetMap data with configurable travel profiles (car, bicycle, pedestrian).
- **HTTP API** — RESTful server built on Drogon. JSON in, JSON out.
- **CSR graph storage** — Compressed Sparse Row format for cache-friendly, memory-mappable graphs.

## Quick Start

### Prerequisites

- CMake 3.20+
- C++17 compiler (GCC 9+, Clang 10+)
- Drogon (for the HTTP server)
- Google Test & Google Benchmark (for tests, fetched automatically)
- libosmium & protozero (for OSM import, optional)

### Build

```bash
# Configure (debug build with server and tests)
cmake --preset debug

# Build everything
cmake --build --preset debug

# Run tests
ctest --preset debug
```

### Run the server

```bash
# Start the HTTP server (uses a 6x6 grid graph by default)
./build/debug/ch-server/ch-server ch-server/config.json

# Query a route
curl -X POST http://localhost:8080/route \
  -H "Content-Type: application/json" \
  -d '{"source":{"lat":0.01,"lon":0.01},"target":{"lat":0.03,"lon":0.03},"objective":"distance"}'
```

### Import OSM data

```bash
# Build with tools enabled
cmake -B build/tools -DCH_BUILD_TOOLS=ON
cmake --build build/tools

# Import an OSM file
./build/tools/ch-tools/ch-osm-import \
  --input map.osm.pbf \
  --output map.chgraph \
  --profile car
```

## Project Structure

```
ch-routing-engine/
├── CMakeLists.txt          # Top-level build configuration
├── CMakePresets.json       # Build presets (debug, release, sanitize)
├── libch/                  # Core routing library
│   ├── include/libch/
│   │   ├── cch/            # CCH engine (topology + customization)
│   │   ├── ch/             # CH algorithms (contraction, query, isochrone, map match)
│   │   ├── graph/          # CSR graph data structure
│   │   ├── cluster/        # Partitioning and distributed routing
│   │   └── util/           # OSM parser, graph generators
│   └── src/                # Implementation files
├── ch-server/              # HTTP API server (Drogon)
│   ├── handlers/           # Route, weight, isochrone, match handlers
│   ├── server.h/cpp        # Server lifecycle and CORS setup
│   ├── state.h/cpp         # Shared server state (CCH engine + weights)
│   └── config.json         # Drogon server configuration
├── ch-tools/               # CLI tools
│   └── osm_import.cpp      # OSM data importer
├── tests/                  # Unit tests and benchmarks
└── docs/                   # Documentation
    ├── architecture.md     # Algorithm explanations
    ├── api.md              # API reference
    └── deployment.md       # Build and deployment guide
```

## Performance

The CCH design separates preprocessing into two phases:

1. **Topology building** — One-time cost. Creates the contraction hierarchy structure.
2. **Weight customization** — Fast. Recomputes shortcut weights when edge costs change.

This means you can update traffic data, toll costs, or other weight factors without rebuilding the entire index. Queries run in sub-millisecond time on graphs with millions of nodes.

## License

MIT
