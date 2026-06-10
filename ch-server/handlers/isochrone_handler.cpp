#include "isochrone_handler.h"
#include "libch/ch/isochrone.h"

#include <cmath>
#include <drogon/HttpTypes.h>
#include <drogon/drogon.h>
#include <shared_mutex>
#include <string>
#include <vector>

namespace ch_server::handlers {

namespace {

struct LatLon {
    double lat;
    double lon;
};

LatLon NodeIdToLatLon(ch::Graph::NodeId node, int grid_width) {
    int col = static_cast<int>(node) % grid_width;
    int row = static_cast<int>(node) / grid_width;
    return {row * 0.01, col * 0.01};
}

} // anonymous namespace

void IsochroneHandler::Handle(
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

    if (!(*json).isMember("source") || !(*json)["source"].isObject()) {
        Json::Value body;
        body["status"] = "error";
        body["message"] = "Request must contain 'source' with 'lat' and 'lon'";
        auto resp = HttpResponse::newHttpJsonResponse(body);
        resp->setStatusCode(k400BadRequest);
        callback(resp);
        return;
    }

    const auto& src = (*json)["source"];
    if (!src.isMember("lat") || !src.isMember("lon")) {
        Json::Value body;
        body["status"] = "error";
        body["message"] = "source must have 'lat' and 'lon' fields";
        auto resp = HttpResponse::newHttpJsonResponse(body);
        resp->setStatusCode(k400BadRequest);
        callback(resp);
        return;
    }

    double src_lat = src["lat"].asDouble();
    double src_lon = src["lon"].asDouble();

    int row = static_cast<int>(std::round(src_lat / 0.01));
    int col = static_cast<int>(std::round(src_lon / 0.01));
    if (row < 0 || row >= state.grid_height ||
        col < 0 || col >= state.grid_width) {
        Json::Value body;
        body["status"] = "error";
        body["message"] = "source coordinates out of bounds";
        auto resp = HttpResponse::newHttpJsonResponse(body);
        resp->setStatusCode(k400BadRequest);
        callback(resp);
        return;
    }

    ch::Graph::NodeId source =
        static_cast<ch::Graph::NodeId>(row * state.grid_width + col);

    if (source >= state.base_graph.num_nodes()) {
        Json::Value body;
        body["status"] = "error";
        body["message"] = "source node out of range";
        auto resp = HttpResponse::newHttpJsonResponse(body);
        resp->setStatusCode(k400BadRequest);
        callback(resp);
        return;
    }

    // Parse intervals (default: 300, 600, 900 seconds)
    std::vector<double> intervals;
    if ((*json).isMember("intervals") && (*json)["intervals"].isArray()) {
        for (const auto& v : (*json)["intervals"]) {
            intervals.push_back(v.asDouble());
        }
    } else {
        intervals = {300.0, 600.0, 900.0};
    }

    if (intervals.empty()) {
        Json::Value body;
        body["status"] = "error";
        body["message"] = "intervals array must not be empty";
        auto resp = HttpResponse::newHttpJsonResponse(body);
        resp->setStatusCode(k400BadRequest);
        callback(resp);
        return;
    }

    // Sort intervals ascending
    std::sort(intervals.begin(), intervals.end());

    ch::IsochroneResult result;
    {
        std::shared_lock<std::shared_mutex> lock(state.mutex);

        auto node_to_coord =
            [grid_width = state.grid_width,
             grid_height = state.grid_height](ch::Graph::NodeId n)
            -> std::pair<double, double> {
                auto ll = NodeIdToLatLon(n, grid_width);
                return {ll.lon, ll.lat};  // GeoJSON: (lon, lat)
            };

        result = ch::ComputeIsochrone(
            state.cch.contracted_graph(),
            source,
            intervals,
            node_to_coord);
    }

    // Build GeoJSON FeatureCollection
    Json::Value features(Json::arrayValue);
    for (const auto& interval : result.intervals) {
        Json::Value feature;
        feature["type"] = "Feature";

        Json::Value props;
        props["max_weight"] = interval.max_weight;
        feature["properties"] = props;

        Json::Value geometry;
        geometry["type"] = "Polygon";

        Json::Value coords(Json::arrayValue);
        Json::Value ring(Json::arrayValue);
        for (const auto& pt : interval.polygon) {
            Json::Value coord(Json::arrayValue);
            coord.append(pt.first);   // lon
            coord.append(pt.second);  // lat
            ring.append(coord);
        }
        coords.append(ring);
        geometry["coordinates"] = coords;
        feature["geometry"] = geometry;

        features.append(feature);
    }

    Json::Value response;
    response["type"] = "FeatureCollection";
    response["features"] = features;

    auto resp = HttpResponse::newHttpJsonResponse(response);
    resp->setStatusCode(k200OK);
    callback(resp);
}

} // namespace ch_server::handlers
