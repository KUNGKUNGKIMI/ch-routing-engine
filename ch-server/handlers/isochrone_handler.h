#pragma once

#include "state.h"

#include <drogon/HttpRequest.h>
#include <drogon/HttpResponse.h>
#include <functional>

namespace ch_server::handlers {

class IsochroneHandler {
public:
    static void Handle(
        ServerState& state,
        const drogon::HttpRequestPtr& req,
        std::function<void(const drogon::HttpResponsePtr&)>&& callback);
};

} // namespace ch_server::handlers
