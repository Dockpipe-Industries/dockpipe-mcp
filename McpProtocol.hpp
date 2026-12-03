// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "PipeServe.hpp"

#include <pipelang/json/DocumentWriter.hpp>

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace dockpipe::mcp_http {

inline constexpr std::string_view modernProtocolVersion = "2026-07-28";
inline constexpr std::array<std::string_view, 5> supportedProtocolVersions{
    modernProtocolVersion, "2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05",
};

bool modernMcpRequest(const pipeserve::HttpRequest& request);
void writeModernResultFields(pipelang::json::DocumentWriter& writer);
void writeSupportedVersions(pipelang::json::DocumentWriter& writer);

std::optional<std::string> mcpText(pipelang::json::Reader& reader, pipelang::json::NodeHandle object,
                                   std::string_view field);

std::optional<pipeserve::HttpResponse> validateProtocolMetadata(
    const pipeserve::HttpRequest& request, pipelang::json::Reader& reader, pipelang::json::NodeHandle message,
    const std::optional<pipelang::json::NodeHandle>& id, std::string_view method);

pipeserve::HttpResponse mcpRpcError(pipelang::json::Reader& reader,
    const std::optional<pipelang::json::NodeHandle>& id, int status, int code, std::string_view message);

} // namespace dockpipe::mcp_http
