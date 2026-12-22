// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#pragma once

#include <pipelang/model/byte_buffer.hpp>
#include <pipelang/model/extended_collections.hpp>

#include <cstdint>
#include <string>

namespace dockpipe::mcp_http {

struct HttpResponse {
    std::int64_t status = 200;
    std::string contentType = "application/octet-stream";
    pipelang::model::ByteBuffer body;
    pipelang::model::Dictionary<std::string, std::string> headers;
};

} // namespace dockpipe::mcp_http
