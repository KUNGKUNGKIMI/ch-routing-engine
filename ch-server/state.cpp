#include "state.h"

#include "libch/ch/node_ordering.h"
#include "libch/util/graph_generator.h"
#include "libch/graph/graph.h"

namespace ch_server {

ServerStatePtr CreateServerState() {
    auto state = std::make_shared<ServerState>();

    constexpr int kGridSize = 6;
    state->grid_width = kGridSize;
    state->grid_height = kGridSize;

    auto edges = ch::GraphGenerator::GridGraph(kGridSize, kGridSize);
    state->base_graph.BuildFromEdgeList(edges);

    auto ordering = ch::ComputeNodeOrder(state->base_graph);
    state->cch.BuildTopology(state->base_graph, ordering.order);

    state->current_weights.resize(state->base_graph.num_edges());
    for (ch::Graph::NodeId u = 0; u < state->base_graph.num_nodes(); ++u) {
        for (const auto& e : state->base_graph.edges(u)) {
            state->current_weights[e.id] = e.weight;
        }
    }

    state->cch.CustomizeWeightsLinear(state->current_weights);

    state->initialized = true;
    return state;
}

} // namespace ch_server
