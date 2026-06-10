# Architecture

## Overview

The CH Routing Engine implements **Customizable Contraction Hierarchies (CCH)**, an evolution of the classic Contraction Hierarchies (CH) algorithm. CCH separates the preprocessing into two independent phases: topology building and weight customization. This separation allows fast weight updates without rebuilding the entire index.

## Contraction Hierarchies (CH)

### Core Idea

Contraction Hierarchies speed up shortest-path queries by adding **shortcut edges** to the graph during preprocessing. A shortcut bypasses a node, directly connecting two of its neighbors. During a query, the search only follows edges that go "up" in the hierarchy (toward higher-rank nodes), dramatically reducing the search space.

### Node Ordering

The first step is to assign each node a rank. Nodes that are more "important" (high degree, central in the graph) get higher ranks. The engine uses an **edge-difference heuristic**:

```
importance(v) = edge_difference(v) + contraction_depth(v) + neighbor_count(v)
```

Where `edge_difference` estimates how many shortcuts would be added if `v` were contracted. Nodes with lower importance are contracted first (lower rank).

### Contraction

For each node `v` (from lowest to highest rank):

```
For every pair (u, w) where:
  - u is an incoming neighbor of v with rank[u] > rank[v]
  - w is an outgoing neighbor of v with rank[w] > rank[v]
  - u != w

  1. Check if a direct edge u -> w already exists
  2. If not, run a witness search to find an alternative path
  3. If no witness path exists, add shortcut (u -> w, via=v)
```

```
Before contraction:          After contracting v:

    u ---\                        u ---\
    |     \                       |     \
    |      w                      |      w
    |     /                       |     /
    v ---/                        [shortcut u->w added]
```

### Bidirectional Query

A CH query runs two simultaneous Dijkstra searches:

- **Forward search** from the source, following only edges to higher-rank nodes
- **Backward search** from the target, following only reverse edges to higher-rank nodes

When both searches meet at a common node, the shortest path is found. The result is orders of magnitude faster than plain Dijkstra on large graphs.

```
     Forward search          Backward search
     (upward edges)          (upward reverse edges)

     source                      target
       |                           |
       v                           v
      n1  <---- meeting node ---> n5
       |                           |
       v                           v
      n2                          n6
       |                           |
       v                           v
      n3 ----------> n4 <--------- n7
```

## Customizable Contraction Hierarchies (CCH)

### The Problem with Classic CH

In classic CH, the shortcut weights are baked into the contraction. If edge weights change (traffic, tolls, time of day), the entire contraction must be recomputed. This is expensive.

### CCH Separation

CCH splits the process into two independent phases:

```
┌─────────────────────────────────────────────────────┐
│  Phase 1: BuildTopology                              │
│                                                      │
│  Input:  base_graph, node_order                      │
│  Output: shortcut list (weight-independent)          │
│  Cost:   One-time, expensive                         │
│                                                      │
│  During this phase, shortcuts are created with       │
│  placeholder weights. The topology (which shortcuts  │
│  exist) depends only on graph structure, not on      │
│  edge weights.                                       │
└─────────────────────────────────────────────────────┘
          │
          │  (any number of times)
          v
┌─────────────────────────────────────────────────────┐
│  Phase 2: CustomizeWeights                           │
│                                                      │
│  Input:  new edge weights                            │
│  Output: updated shortcut weights                    │
│  Cost:   Fast (O(|shortcuts|) with linear method)    │
│                                                      │
│  Recomputes shortcut weights using the current       │
│  base edge weights. No topology changes.             │
└─────────────────────────────────────────────────────┘
```

### Linear Weight Customization

The optimized `CustomizeWeightsLinear` method processes shortcuts in ascending via-rank order. For each shortcut `(u -> w, via=v)`:

```
weight(u -> w) = weight(u -> v) + weight(v -> w)
```

Since shortcuts are processed in rank order, the constituent edges `(u -> v)` and `(v -> w)` are guaranteed to already have their final weights (either original edge weights or previously computed shortcut weights).

### Partial Customization

When only a subset of edges change weight, `PartialCustomize` updates only the affected shortcuts. It marks changed base edges, then propagates changes through the shortcut DAG. This is useful for real-time traffic updates.

## Data Flow

```
                    ┌─────────────┐
                    │  OSM File   │
                    └──────┬──────┘
                           │ ch-osm-import
                           v
                    ┌─────────────┐
                    │  CSR Graph  │
                    │  (.chgraph) │
                    └──────┬──────┘
                           │
                           v
                    ┌─────────────┐
                    │ Node Order  │
                    │ (edge-diff  │
                    │  heuristic) │
                    └──────┬──────┘
                           │
                           v
                    ┌─────────────┐
                    │ CCH Topology│
                    │ (shortcuts) │
                    └──────┬──────┘
                           │
              ┌────────────┴────────────┐
              │                         │
              v                         v
     ┌─────────────────┐     ┌─────────────────┐
     │ CustomizeWeights │     │  HTTP API / CLI │
     │ (weight update)  │◄────│  (weight change)│
     └────────┬─────────┘     └─────────────────┘
              │
              v
     ┌─────────────────┐
     │ Contracted Graph│
     │ (ready to query)│
     └────────┬─────────┘
              │
     ┌────────┴────────┬───────────┬──────────────┐
     v                 v           v              v
  ┌────────┐   ┌───────────┐ ┌──────────┐ ┌──────────┐
  │ Route  │   │ Isochrone │ │Map Match │ │ Turn     │
  │ Query  │   │           │ │          │ │Restrict  │
  └────────┘   └───────────┘ └──────────┘ └──────────┘
```

## Clustered Architecture

For very large graphs, the engine supports partitioning across multiple servers:

```
┌──────────────────────────────────────────────────────┐
│                    Coordinator                        │
│                                                      │
│  Receives query → identifies partitions →            │
│  routes through source partition → crosses border →  │
│  routes through target partition → stitches result   │
└──────┬──────────────────────────────────────┬────────┘
       │                                      │
       v                                      v
┌──────────────┐                    ┌──────────────┐
│  Partition 0 │                    │  Partition 1 │
│  (CH engine) │                    │  (CH engine) │
│              │                    │              │
│  Nodes 0-999 │                    │  Nodes 1000+ │
└──────────────┘                    └──────────────┘
       │                                      │
       └────────── border edges ──────────────┘
```

The partitioner supports two strategies:
- **Grid** — Divide the bounding box into a regular grid
- **Geohash** — Use geohash prefixes for natural spatial clustering

## Graph Storage

The graph uses **Compressed Sparse Row (CSR)** format:

```
Nodes:  [0] [1] [2] ... [N]
          │   │   │
          v   v   v
Edges:  [e0,e1] [e2,e3,e4] [e5] ...
          │       │
          v       v
Targets: [n3, n5, n1, n7, n2, n0, ...]
Weights: [1.2, 3.4, 0.5, 2.1, 1.8, 4.0, ...]
```

This layout is cache-friendly and can be memory-mapped for zero-copy loading.

## Key Components

| Component | File | Purpose |
|-----------|------|---------|
| `Graph` | `libch/graph/graph.h` | CSR graph data structure |
| `ComputeNodeOrder` | `libch/ch/node_ordering.h` | Edge-difference heuristic ordering |
| `ContractInOrder` | `libch/ch/contraction.h` | Shortcut creation |
| `CHQuery` | `libch/ch/query.h` | Bidirectional CH query |
| `CCH` | `libch/cch/cch.h` | Customizable CH (topology + customization) |
| `CHForwardSearch` | `libch/ch/isochrone.h` | Isochrone computation |
| `MapMatch` | `libch/ch/map_match.h` | HMM map matching |
| `RestrictedQuery` | `libch/ch/turn_restrictions.h` | Turn-restricted queries |
| `QueryCoordinator` | `libch/cluster/coordinator.h` | Distributed query coordinator |
| `OsmImporter` | `libch/util/osm_parser.h` | OSM data import |
