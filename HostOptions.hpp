// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "Model.hpp"

#include <pipelang/json/ReaderAdapter.hpp>

#include <cstdlib>
#include <memory>
#include <string>
#include <string_view>

namespace dockpipe::mcp_http {

namespace models = dockpipe_mcp_routes::source::Dockpipe::Mcp::Http;
namespace json = dockpipe_mcp_routes::source::PipeLang::Json;
using JsonReader = pipelang::json::ReaderAdapter<json::JsonReader, json::JsonReadLimits, json::JsonNode, json::JsonKind>;

/// Decode direct and packaged workflow arguments through the same PipeLang contract.
inline pipelang::model::Result<models::HostOptions> readOptions(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--workflow-arguments") {
        const char* encoded = std::getenv("DOCKPIPE_ARGS_JSON");
        models::WorkflowArguments decoder(std::make_shared<JsonReader>());
        return decoder.DecodeOptions(pipelang::model::ByteBuffer::FromUtf8(encoded ? encoded : "[]"), {});
    }

    auto arguments = pipelang::model::List<std::string>::Empty();
    for (int index = 1; index < argc; ++index)
        arguments.add(argv[index]);
    return models::HostOptionsDecoder().Decode(arguments);
}

} // namespace dockpipe::mcp_http
