// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "Application.hpp"

#include <pipelang/json/Reader.hpp>

namespace dockpipe::mcp_http {

std::optional<pipeserve::HttpResponse> discoverTools(
    const pipeserve::HttpRequest& request, BearerRole role, const Dispatch& dispatch,
    pipelang::json::Reader& reader, pipelang::json::NodeHandle id, std::string_view cursor);

} // namespace dockpipe::mcp_http
