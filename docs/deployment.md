# Deployment Guide

## Prerequisites

### Required

| Dependency | Version | Notes |
|------------|---------|-------|
| CMake | 3.20+ | Build system |
| C++ compiler | C++17 | GCC 9+, Clang 10+, MSVC 2019+ |
| Drogon | 1.9+ | HTTP server framework |
| Zlib | any | OSM PBF decompression |
| BZip2 | any | OSM PBF decompression |
| Expat | any | OSM XML parsing |

### Optional

| Dependency | Version | Needed for |
|------------|---------|------------|
| libosmium | 2.20+ | OSM data import |
| protozero | 1.7+ | OSM PBF format support |
| Google Test | 1.15+ | Running tests (auto-fetched) |
| Google Benchmark | 1.9+ | Running benchmarks (auto-fetched) |

## Building from Source

### Quick Build

```bash
# Clone the repository
git clone <repo-url> ch-routing-engine
cd ch-routing-engine

# Configure with debug preset (includes server and tests)
cmake --preset debug

# Build
cmake --build --preset debug

# Run tests
ctest --preset debug
```

### Build Presets

The project includes four CMake presets:

| Preset | Build Type | Optimizations | Server | Tests | Use Case |
|--------|------------|---------------|--------|-------|----------|
| `debug` | Debug | `-g -O0` | ON | ON | Development |
| `release` | Release | `-O3 -march=native` | OFF | ON | Production (library only) |
| `relwithdebinfo` | RelWithDebInfo | `-O2 -g` | OFF | ON | Profiling |
| `sanitize` | Debug | `-O1 + ASan/UBSan/LSan` | ON | ON | Debugging memory errors |

### Custom Build

```bash
# Build only the library
cmake -B build/release \
  -DCMAKE_BUILD_TYPE=Release \
  -DCH_BUILD_TESTS=OFF \
  -DCH_BUILD_SERVER=OFF \
  -DCH_BUILD_TOOLS=OFF
cmake --build build/release

# Build with server and tools
cmake -B build/prod \
  -DCMAKE_BUILD_TYPE=Release \
  -DCH_BUILD_SERVER=ON \
  -DCH_BUILD_TOOLS=ON \
  -DCH_BUILD_TESTS=OFF
cmake --build build/prod
```

### Build Options

| Option | Default | Description |
|--------|---------|-------------|
| `CH_BUILD_TESTS` | `ON` | Build unit tests and benchmarks |
| `CH_BUILD_SERVER` | `OFF` | Build HTTP API server |
| `CH_BUILD_TOOLS` | `OFF` | Build CLI tools |

## Server Configuration

The server uses a Drogon JSON config file. Example at `ch-server/config.json`:

```json
{
    "listeners": [
        {
            "address": "0.0.0.0",
            "port": 8080,
            "ssl": {
                "enable": false
            }
        }
    ],
    "app": {
        "threads_num": 4,
        "log": {
            "log_level": "DEBUG"
        }
    }
}
```

### Configuration Options

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `listeners[].address` | string | `"0.0.0.0"` | Bind address |
| `listeners[].port` | integer | `8080` | HTTP port |
| `listeners[].ssl.enable` | bool | `false` | Enable HTTPS |
| `app.threads_num` | integer | `1` | Number of event loop threads |
| `app.log.log_level` | string | `"DEBUG"` | Log level: `TRACE`, `DEBUG`, `INFO`, `WARN`, `ERROR` |

### Running the Server

```bash
# Default config path (relative to cwd)
./build/debug/ch-server/ch-server

# Custom config path
./build/debug/ch-server/ch-server /path/to/config.json
```

The server starts with a 6x6 grid graph by default. For production use, modify `ch-server/state.cpp` to load a real graph from an OSM import.

## OSM Data Import

### Import a Map

```bash
# Build with tools enabled
cmake -B build/tools -DCH_BUILD_TOOLS=ON
cmake --build build/tools

# Import OSM PBF file
./build/tools/ch-tools/ch-osm-import \
  --input /path/to/map.osm.pbf \
  --output /path/to/output.chgraph \
  --profile car
```

### CLI Options

| Flag | Required | Description |
|------|----------|-------------|
| `--input` | yes | Input OSM file (.osm or .osm.pbf) |
| `--output` | yes | Output .chgraph binary file |
| `--profile` | no | Travel profile: `car`, `bicycle`, `pedestrian` (default: `car`) |
| `--help` | no | Show help message |

### Travel Profiles

| Profile | Allowed Roads | Default Speed |
|---------|---------------|---------------|
| `car` | Motorways, trunks, primary, secondary, tertiary, residential, service | 50 km/h |
| `bicycle` | Cycleways, residential, tertiary, secondary, primary (with caution) | 15 km/h |
| `pedestrian` | Footways, pedestrian streets, residential, paths | 5 km/h |

## Clustered Deployment

For very large graphs, partition across multiple servers.

### Partitioning

The `QueryCoordinator` class handles distributed routing. Configure it with:

1. **Partition addresses** — Network locations of each partition server
2. **Local partitions** — Sub-graphs held by this server
3. **Node-to-partition mapping** — Which partition owns each node
4. **Border nodes** — Nodes that connect partitions

### Architecture

```
                   ┌──────────────┐
                   │  Coordinator │
                   │  (port 8080) │
                   └──────┬───────┘
                          │
          ┌───────────────┼───────────────┐
          │               │               │
          v               v               v
   ┌──────────┐    ┌──────────┐    ┌──────────┐
   │Partition │    │Partition │    │Partition │
   │ 0        │    │ 1        │    │ 2        │
   │:9090     │    │:9091     │    │:9092     │
   └──────────┘    └──────────┘    └──────────┘
```

### Partition Strategies

- **Grid** — Divide the bounding box into a regular grid. Simple and predictable.
- **Geohash** — Use geohash prefixes. Better for unevenly distributed data.

## Docker Deployment

See the `Dockerfile` at the project root for a containerized build.

```bash
# Build the image
docker build -t ch-routing-engine .

# Run the server
docker run -p 8080:8080 ch-routing-engine
```

## Performance Tuning

### Thread Count

Set `app.threads_num` in the config to match your CPU core count. Each thread runs its own event loop. For I/O-bound workloads, more threads help. For CPU-bound routing queries, match the physical core count.

### Build Flags

For maximum query performance, use the release preset:

```bash
cmake --preset release
cmake --build --preset release
```

This enables `-O3 -march=native -DNDEBUG`, which auto-vectorizes hot loops and enables CPU-specific optimizations.

### Memory Mapping

The CSR graph format supports memory-mapped loading via `MMapGraph()`. This allows multiple processes to share the same graph pages in RAM, reducing memory usage in clustered deployments.

## Verification

After building, run the test suite:

```bash
ctest --preset debug --output-on-failure
```

Or run individual tests:

```bash
./build/debug/tests/graph_test
./build/debug/tests/ch_test
./build/debug/tests/cch_test
./build/debug/tests/ch_verification_test
./build/debug/tests/map_match_test
./build/debug/tests/isochrone_test
./build/debug/tests/osm_import_test
```

Run benchmarks:

```bash
./build/debug/tests/ch_benchmark
```
