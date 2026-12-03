// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "Application.hpp"

#include <optional>

namespace dockpipe::mcp_http {

bool acceptsMcpPost(const pipeserve::HttpRequest& request);
bool supportedMcpRequestVersion(const pipeserve::HttpRequest& request);
pipeserve::HttpResponse rejectUnhandledMcpRequest(const pipeserve::HttpRequest& request);

std::optional<pipeserve::HttpResponse> handleMcpLifecycle(
    const pipeserve::HttpRequest& request, BearerRole role, const Dispatch& dispatch);

} // namespace dockpipe::mcp_http
