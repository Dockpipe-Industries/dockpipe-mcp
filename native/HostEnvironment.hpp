// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#pragma once

#include <array>

namespace dockpipe::mcp_http {

inline constexpr std::array hostEnvironment{
    "DOCKPIPE_MCP_HOST_CERTIFICATE",
    "DOCKPIPE_MCP_HOST_KEY",
    "DOCKPIPE_MCP_HOST_CLIENT_CA",
    "DOCKPIPE_MCP_HOST_CLIENT_FINGERPRINT",
    "DOCKPIPE_MCP_HOST_RUNTIME_PORT",
    "DOCKPIPE_MCP_HOST_LISTENER_PORT",
};

} // namespace dockpipe::mcp_http
