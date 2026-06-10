#include "match_handler.h"
#include "libch/ch/map_match.h"

#include <drogon/HttpTypes.h>
#include <drogon/drogon.h>
#include <shared_mutex>
#include <string>
#include <vector>

namespace ch_server::handlers {

void MatchHandler::Handle(
    ServerState& state,
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
    using namespace drogon;

    if (!state.initialized) {
        Json::Value body;
        body["status"] = "error";
        body["message"] = "Server not initialized";
        auto resp = HttpResponse::newHttpJsonResponse(body);
        resp->setStatusCode(k503ServiceUnavailable);
        callback(resp);
        return;
    }

    auto json = req->getJsonObject();
    if (!json) {
        Json::Value body;
        body["status"] = "error";
        body["message"] = "Invalid JSON body";
        auto resp = HttpResponse::newHttpJsonResponse(body);
        resp->setStatusCode(k400BadRequest);
        callback(resp);
        return;
    }

    if (!json->isMember("trace") || !(*json)["trace"].isArray()) {
        Json::Value body;
        body["status"] = "error";
        body["message"] = "Request must contain 'trace' array";
        auto resp = HttpResponse::newHttpJsonResponse(body);
        resp->setStatusCode(k400BadRequest);
        callback(resp);
        return;
    }

    const auto& trace_json = (*json)["trace"];
    if (trace_json.empty()) {
        Json::Value body;
        body["status"] = "error";
        body["message"] = "'trace' array must not be empty";
        auto resp = HttpResponse::newHttpJsonResponse(body);
        resp->setStatusCode(k400BadRequest);
        callback(resp);
        return;
    }

    // Parse trace
    std::vector<std::pair<double, double>> gps_trace;
    gps_trace.reserve(trace_json.size());

    for (const auto& pt : trace_json) {
        if (!pt.isObject() || !pt.isMember("lat") || !pt.isMember("lon")) {
            Json::Value body;
            body["status"] = "error";
            body["message"] = "Each trace point must have 'lat' and 'lon'";
            auto resp = HttpResponse::newHttpJsonResponse(body);
            resp->setStatusCode(k400BadRequest);
            callback(resp);
            return;
        }
        gps_trace.emplace_back(pt["lat"].asDouble(), pt["lon"].asDouble());
    }

    double max_gps_error = 50.0;
    if (json->isMember("max_gps_error_meters")) {
        max_gps_error = (*json)["max_gps_error_meters"].asDouble();
        if (max_gps_error <= 0.0) {
            Json::Value body;
            body["status"] = "error";
            body["message"] = "max_gps_error_meters must be positive";
            auto resp = HttpResponse::newHttpJsonResponse(body);
            resp->setStatusCode(k400BadRequest);
            callback(resp);
            return;
        }
    }

    ch::MapMatchResult mm_result;
    {
        std::shared_lock<std::shared_mutex> lock(state.mutex);

        // Build node coordinates from grid state
        std::vector<std::pair<double, double>> node_coords(
            state.base_graph.num_nodes());
        for (ch::Graph::NodeId n = 0; n < state.base_graph.num_nodes(); ++n) {
            int row = static_cast<int>(n) / state.grid_width;
            int col = static_cast<int>(n) % state.grid_width;
            // The grid uses: lat = row * 0.01, lon = col * 0.01
            node_coords[n] = {row * 0.01, col * 0.01};
        }

        // Edge weights in the CCH graph match coordinate spacing (0.01 deg ≈ 1110m),
        // but the CCH weight is 1.0 per edge, so route_dist won't be in meters.
        // For a uniform grid the relative comparison still works — we use
        // max_gps_error_meters as the search radius for candidate discovery
        // (emission probability via actual physical coordinates), while
        // transition uses graph edge weights as approximate route cost.
        mm_result = ch::MapMatch(state.base_graph, node_coords,
                                  gps_trace, max_gps_error);
    }

    // Build response
    Json::Value body;
    body["status"] = "success";

    Json::Value path_arr(Json::arrayValue);
    for (auto node : mm_result.matched_path) {
        int row = static_cast<int>(node) / state.grid_width;
        int col = static_cast<int>(node) % state.grid_width;
        Json::Value pt;
        pt["lat"] = row * 0.01;
        pt["lon"] = col * 0.01;
        path_arr.append(pt);
    }
    body["matched_path"] = path_arr;
    body["confidence"] = mm_result.confidence;

    Json::Value unmatched_arr(Json::arrayValue);
    for (auto idx : mm_result.unmatched_indices) {
        unmatched_arr.append(static_cast<Json::Value::UInt64>(idx));
    }
    body["unmatched_indices"] = unmatched_arr;

    auto resp = HttpResponse::newHttpJsonResponse(body);
    resp->setStatusCode(k200OK);
    callback(resp);
}

} // namespace ch_server::handlers
