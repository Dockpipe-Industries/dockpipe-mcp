// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "Application.hpp"

#include <dockpipe/rest/Client.hpp>

#include <cstdint>
#include <string>

namespace dockpipe::mcp_http {

// Sends translated MCP requests to the runtime using its caller credential.
class LoopbackDispatch {
public:
    LoopbackDispatch(std::uint16_t servicePort, std::string callerToken);

    pipelang::model::Result<pipeserve::HttpResponse> operator()(
        const Route& route, BearerRole role, const std::optional<WorkflowMutation>& decoded,
        const pipeserve::HttpRequest& request) const;

private:
    rest::v1::Client caller_;
};

} // namespace dockpipe::mcp_http
