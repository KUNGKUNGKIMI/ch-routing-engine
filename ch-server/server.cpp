#include "server.h"
#include "handlers/isochrone_handler.h"
#include "handlers/match_handler.h"
#include "handlers/route_handler.h"
#include "handlers/weight_handler.h"

#include <drogon/HttpAppFramework.h>
#include <drogon/HttpRequest.h>
#include <drogon/HttpResponse.h>
#include <drogon/HttpTypes.h>
#include <drogon/drogon.h>  // for Json::Value

namespace ch_server {

// ──────────────────────────────────────────────────────────────────────────────
// Lifecycle
// ──────────────────────────────────────────────────────────────────────────────

RouterServer::~RouterServer() { Stop(); }

void RouterServer::Init(const std::string& config_path) {
    drogon::app().loadConfigFile(config_path);

    state_ = CreateServerState();

    SetupCors();
    RegisterHandlers();
}

void RouterServer::Start() {
    running_ = true;
    drogon::app().run();
}

void RouterServer::Stop() {
    if (!running_) return;
    drogon::app().quit();
    running_ = false;
}

// ──────────────────────────────────────────────────────────────────────────────
// CORS (development mode — allow all origins)
// ──────────────────────────────────────────────────────────────────────────────

void RouterServer::SetupCors() {
    using namespace drogon;

    // Intercept OPTIONS preflight before routing.
    app().registerPreRoutingAdvice(
        [](const HttpRequestPtr& req,
           AdviceCallback&& acb,
           AdviceChainCallback&& accb) {
            if (req->method() == Options) {
                auto resp = HttpResponse::newHttpResponse();
                resp->setContentTypeCode(CT_TEXT_PLAIN);
                resp->addHeader("Access-Control-Allow-Origin", "*");
                resp->addHeader("Access-Control-Allow-Methods",
                                "GET, POST, PUT, DELETE, OPTIONS");
                resp->addHeader("Access-Control-Allow-Headers",
                                "Content-Type, Authorization");
                resp->addHeader("Access-Control-Max-Age", "3600");
                resp->setStatusCode(k200OK);
                acb(resp);
                return;
            }
            accb();
        });

    // Append CORS headers to every non-OPTIONS response.
    app().registerHttpResponseCreationAdvice(
        [](const HttpResponsePtr& resp) {
            resp->addHeader("Access-Control-Allow-Origin", "*");
            resp->addHeader("Access-Control-Allow-Methods",
                            "GET, POST, PUT, DELETE, OPTIONS");
            resp->addHeader("Access-Control-Allow-Headers",
                            "Content-Type, Authorization");
        });
}

// ──────────────────────────────────────────────────────────────────────────────
// Endpoints
// ──────────────────────────────────────────────────────────────────────────────

void RouterServer::RegisterHandlers() {
    using namespace drogon;

    // GET /health → { "status": "ok" }
    app().registerHandler(
        "/health",
        [](const HttpRequestPtr& req,
           std::function<void(const HttpResponsePtr&)>&& callback) {
            Json::Value body;
            body["status"] = "ok";
            auto resp = HttpResponse::newHttpJsonResponse(body);
            callback(resp);
        },
        {Get});

    // POST /route → compute optimal route via CCH
    app().registerHandler(
        "/route",
        [this](const HttpRequestPtr& req,
               std::function<void(const HttpResponsePtr&)>&& callback) {
            handlers::RouteHandler::Handle(*state_, req, std::move(callback));
        },
        {Post});

    // POST /isochrone → compute reachability polygons
    app().registerHandler(
        "/isochrone",
        [this](const HttpRequestPtr& req,
               std::function<void(const HttpResponsePtr&)>&& callback) {
            handlers::IsochroneHandler::Handle(*state_, req, std::move(callback));
        },
        {Post});

    // POST /weights/update → update edge weights, re-customize CCH
    app().registerHandler(
        "/weights/update",
        [this](const HttpRequestPtr& req,
               std::function<void(const HttpResponsePtr&)>&& callback) {
            handlers::WeightHandler::Handle(*state_, req, std::move(callback));
        },
        {Post});

    // POST /match → HMM map-matching of GPS trace to road network
    app().registerHandler(
        "/match",
        [this](const HttpRequestPtr& req,
               std::function<void(const HttpResponsePtr&)>&& callback) {
            handlers::MatchHandler::Handle(*state_, req, std::move(callback));
        },
        {Post});
}

} // namespace ch_server
