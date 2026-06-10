#pragma once

#include "state.h"

#include <memory>
#include <string>

namespace ch_server {

/// Thin wrapper over Drogon's HTTP application framework.
/// Owns handler registration, CORS setup, and lifecycle.
class RouterServer {
public:
    RouterServer() = default;
    ~RouterServer();

    // ── Move-only (owns app registration) ─────────────────────────────────
    RouterServer(const RouterServer&) = delete;
    RouterServer& operator=(const RouterServer&) = delete;
    RouterServer(RouterServer&&) = default;
    RouterServer& operator=(RouterServer&&) = default;

    /// Load config, create server state, register endpoints, enable CORS.
    /// @param config_path  Path to Drogon JSON config file.
    void Init(const std::string& config_path);

    /// Enter the event loop (blocking).
    void Start();

    /// Signal shutdown.  Safe to call from signal handler.
    void Stop();

private:
    void RegisterHandlers();
    void SetupCors();

    ServerStatePtr state_;
    bool running_ = false;
};

} // namespace ch_server
