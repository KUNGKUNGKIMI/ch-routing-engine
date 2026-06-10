#include "weight_handler.h"

#include <drogon/HttpTypes.h>
#include <drogon/drogon.h>
#include <shared_mutex>
#include <string>

namespace ch_server::handlers {

void WeightHandler::Handle(
    ServerState& state,
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
    using namespace drogon;
    Json::Value body;

    if (!state.initialized) {
        body["status"] = "error";
        body["message"] = "Server not initialized";
        auto resp = HttpResponse::newHttpJsonResponse(body);
        resp->setStatusCode(k503ServiceUnavailable);
        callback(resp);
        return;
    }

    auto json = req->getJsonObject();
    if (!json) {
        body["status"] = "error";
        body["message"] = "Invalid JSON body";
        auto resp = HttpResponse::newHttpJsonResponse(body);
        resp->setStatusCode(k400BadRequest);
        callback(resp);
        return;
    }

    if (!json->isMember("updates") || !(*json)["updates"].isArray()) {
        body["status"] = "error";
        body["message"] = "Missing or invalid 'updates' array";
        auto resp = HttpResponse::newHttpJsonResponse(body);
        resp->setStatusCode(k400BadRequest);
        callback(resp);
        return;
    }

    const auto& updates = (*json)["updates"];

    using EdgeWeight = ch::Graph::EdgeWeight;
    using EdgeId = ch::Graph::EdgeId;

    std::vector<std::pair<EdgeId, EdgeWeight>> edge_updates;
    edge_updates.reserve(updates.size());

    EdgeId max_edge_id = state.base_graph.num_edges();

    for (const auto& item : updates) {
        if (!item.isMember("edge_id") || !item.isMember("weight")) {
            body["status"] = "error";
            body["message"] = "Each update must have 'edge_id' and 'weight'";
            auto resp = HttpResponse::newHttpJsonResponse(body);
            resp->setStatusCode(k400BadRequest);
            callback(resp);
            return;
        }
        EdgeId eid = item["edge_id"].asUInt64();
        EdgeWeight w = static_cast<EdgeWeight>(item["weight"].asDouble());

        if (max_edge_id == 0 || eid >= max_edge_id) {
            body["status"] = "error";
            body["message"] = "Invalid edge_id: " + std::to_string(eid);
            auto resp = HttpResponse::newHttpJsonResponse(body);
            resp->setStatusCode(k400BadRequest);
            callback(resp);
            return;
        }
        edge_updates.emplace_back(eid, w);
    }

    {
        std::unique_lock<std::shared_mutex> lock(state.mutex);

        auto new_weights = state.current_weights;
        for (const auto& [eid, w] : edge_updates) {
            new_weights[eid] = w;
        }

        state.cch.CustomizeWeightsLinear(new_weights);
        state.current_weights = std::move(new_weights);
    }

    double customization_ms = state.cch.LastCustomizationMs();

    body["status"] = "success";
    body["updated_edges"] = static_cast<int>(edge_updates.size());
    body["customization_time_ms"] = customization_ms;
    auto resp = HttpResponse::newHttpJsonResponse(body);
    resp->setStatusCode(k200OK);
    callback(resp);
}

} // namespace ch_server::handlers
