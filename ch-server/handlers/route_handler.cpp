#include "route_handler.h"
#include "libch/ch/query.h"

#include <cmath>
#include <drogon/HttpTypes.h>
#include <drogon/drogon.h>
#include <limits>
#include <shared_mutex>
#include <string>
#include <vector>

namespace ch_server::handlers {

namespace {

ch::Graph::NodeId LatLonToNodeId(double lat, double lon, int grid_width,
                                 int grid_height) {
  int row = static_cast<int>(std::round(lat / 0.01));
  int col = static_cast<int>(std::round(lon / 0.01));
  if (row < 0 || row >= grid_height || col < 0 || col >= grid_width) {
    return static_cast<ch::Graph::NodeId>(-1);
  }
  return static_cast<ch::Graph::NodeId>(row * grid_width + col);
}

void BuildCoordinateArray(const std::vector<ch::Graph::NodeId>& path,
                          int grid_width, Json::Value& arr) {
  for (auto node : path) {
    int row = static_cast<int>(node) / grid_width;
    int col = static_cast<int>(node) % grid_width;
    Json::Value point;
    point["lat"] = row * 0.01;
    point["lon"] = col * 0.01;
    arr.append(point);
  }
}

void BuildInstructions(const std::vector<ch::Graph::NodeId>& path,
                       int grid_width, Json::Value& arr) {
  const int n = static_cast<int>(path.size());
  if (n == 0) return;

  int prev_dr = 0;
  int prev_dc = 0;

  for (int i = 0; i < n; ++i) {
    int row = static_cast<int>(path[i]) / grid_width;
    int col = static_cast<int>(path[i]) % grid_width;
    Json::Value inst;
    inst["lat"] = row * 0.01;
    inst["lon"] = col * 0.01;

    if (i == 0) {
      inst["instruction"] = "起点";
    } else if (i == n - 1) {
      inst["instruction"] = "到达";
    } else {
      int dr = row - static_cast<int>(path[i - 1]) / grid_width;
      int dc = col - static_cast<int>(path[i - 1]) % grid_width;

      if (i > 1 && (dr != prev_dr || dc != prev_dc)) {
        inst["instruction"] = "转弯";
      } else {
        inst["instruction"] = "直行";
      }
      prev_dr = dr;
      prev_dc = dc;
    }
    arr.append(inst);
  }
}

void SendError(const std::string& message, drogon::HttpStatusCode code,
               std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
  Json::Value body;
  body["status"] = "error";
  body["message"] = message;
  auto resp = drogon::HttpResponse::newHttpJsonResponse(body);
  resp->setStatusCode(code);
  callback(resp);
}

}  // namespace

void RouteHandler::Handle(
    ServerState& state, const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
  using namespace drogon;

  if (!state.initialized) {
    SendError("Server not initialized", k503ServiceUnavailable,
              std::move(callback));
    return;
  }

  auto json = req->getJsonObject();
  if (!json) {
    SendError("Invalid JSON body", k400BadRequest, std::move(callback));
    return;
  }

  if (!json->isMember("source") || !json->isMember("target")) {
    SendError("Request must contain 'source' and 'target'",
              k400BadRequest, std::move(callback));
    return;
  }

  const auto& src = (*json)["source"];
  const auto& tgt = (*json)["target"];

  if (!src.isObject() || !tgt.isObject() || !src.isMember("lat") ||
      !src.isMember("lon") || !tgt.isMember("lat") ||
      !tgt.isMember("lon")) {
    SendError("source and target must have 'lat' and 'lon' fields",
              k400BadRequest, std::move(callback));
    return;
  }

  double src_lat = src["lat"].asDouble();
  double src_lon = src["lon"].asDouble();
  double tgt_lat = tgt["lat"].asDouble();
  double tgt_lon = tgt["lon"].asDouble();

  ch::Graph::NodeId source =
      LatLonToNodeId(src_lat, src_lon, state.grid_width, state.grid_height);
  ch::Graph::NodeId target =
      LatLonToNodeId(tgt_lat, tgt_lon, state.grid_width, state.grid_height);

  if (source == static_cast<ch::Graph::NodeId>(-1)) {
    SendError("source coordinates out of bounds", k400BadRequest,
              std::move(callback));
    return;
  }
  if (target == static_cast<ch::Graph::NodeId>(-1)) {
    SendError("target coordinates out of bounds", k400BadRequest,
              std::move(callback));
    return;
  }

  if (source >= state.base_graph.num_nodes() ||
      target >= state.base_graph.num_nodes()) {
    SendError("source or target node out of range", k400BadRequest,
              std::move(callback));
    return;
  }

  std::string objective = "distance";
  if (json->isMember("objective")) {
    objective = (*json)["objective"].asString();
  }

  ch::CHQueryResult result;
  {
    std::shared_lock<std::shared_mutex> lock(state.mutex);
    result = state.cch.Query(source, target);
  }

  if (result.path.empty() ||
      result.total_weight >= std::numeric_limits<float>::max()) {
    SendError("No route found between source and target", k400BadRequest,
              std::move(callback));
    return;
  }

  double base_weight = static_cast<double>(result.total_weight);
  double distance_meters = base_weight;
  double time_seconds = base_weight / 10.0;

  if (objective == "time") {
    time_seconds = base_weight;
    distance_meters = base_weight * 10.0;
  } else if (objective == "balanced") {
    double d = base_weight;
    double t = base_weight / 10.0;
    distance_meters = (d + t * 10.0) / 2.0;
    time_seconds = (t + d / 10.0) / 2.0;
  }

  Json::Value body;
  body["status"] = "success";

  Json::Value path_arr(Json::arrayValue);
  BuildCoordinateArray(result.path, state.grid_width, path_arr);
  body["path"] = path_arr;

  body["distance_meters"] = distance_meters;
  body["time_seconds"] = time_seconds;

  Json::Value instructions(Json::arrayValue);
  BuildInstructions(result.path, state.grid_width, instructions);
  body["instructions"] = instructions;

  auto resp = HttpResponse::newHttpJsonResponse(body);
  resp->setStatusCode(k200OK);
  callback(resp);
}

}  // namespace ch_server::handlers
