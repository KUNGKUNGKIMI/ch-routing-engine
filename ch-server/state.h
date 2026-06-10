#pragma once

#include "libch/cch/cch.h"
#include "libch/graph/graph.h"

#include <memory>
#include <shared_mutex>
#include <vector>

namespace ch_server {

/// Shared state for the HTTP routing server.
/// Owns the CCH engine, base graph, and current edge weights.
/// Protected by a shared_mutex: queries take a shared_lock (read),
/// weight updates take a unique_lock (write).
struct ServerState {
    ch::CCH cch;
    ch::Graph base_graph;

    /// Grid dimensions for coordinate mapping (node at row,col → lat=row*0.01, lon=col*0.01).
    int grid_width = 0;
    int grid_height = 0;

    /// Current edge weights, indexed by directed edge ID.
    std::vector<ch::Graph::EdgeWeight> current_weights;

    mutable std::shared_mutex mutex;
    bool initialized = false;
};

using ServerStatePtr = std::shared_ptr<ServerState>;

/// Build the server state: create a test grid graph, compute node order,
/// build CCH topology, and initialize weight vector.
ServerStatePtr CreateServerState();

} // namespace ch_server
