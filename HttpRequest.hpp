// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#pragma once

#include <pipelang/model/byte_buffer.hpp>
#include <pipelang/model/extended_collections.hpp>

#include <string>

namespace dockpipe::mcp_http {

struct HttpRequest {
    std::string method;
    std::string path;
    pipelang::model::ByteBuffer body;
    std::string peerFingerprint;
    pipelang::model::Dictionary<std::string, std::string> headers;
};

} // namespace dockpipe::mcp_http
