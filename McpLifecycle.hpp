// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "Application.hpp"

#include <optional>

namespace dockpipe::mcp_http {

bool acceptsMcpPost(const HttpRequest& request);
bool supportedMcpRequestVersion(const HttpRequest& request);
HttpResponse rejectUnhandledMcpRequest(const HttpRequest& request);

std::optional<HttpResponse> handleMcpLifecycle(
    const HttpRequest& request, BearerRole role, const Dispatch& dispatch);

} // namespace dockpipe::mcp_http
