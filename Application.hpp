// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "BearerCredentials.hpp"
#include "HttpRequest.hpp"
#include "HttpResponse.hpp"

#include <functional>
#include <optional>
#include <string>

namespace dockpipe::mcp_http {

using dockpipe_mcp_routes::source::Dockpipe::Mcp::Http::Operation;
using dockpipe_mcp_routes::source::Dockpipe::Mcp::Http::Route;
using dockpipe_mcp_routes::source::Dockpipe::Mcp::Http::WorkflowMutation;
using Dispatch = std::function<pipelang::model::Result<HttpResponse>(
    const Route&, BearerRole, const std::optional<WorkflowMutation>&, const HttpRequest&)>;

// PipeServe authenticates the transport peer. MCP requests require the caller bearer.
class Application final {
public:
    Application(std::string authority, BearerCredentials credentials, Dispatch dispatch);

    pipelang::model::Result<HttpResponse> Handle(HttpRequest request);

private:
    std::string authority_;
    std::string origin_;
    BearerCredentials credentials_;
    Dispatch dispatch_;
};

} // namespace dockpipe::mcp_http
