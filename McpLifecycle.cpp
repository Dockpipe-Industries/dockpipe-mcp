// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#include "McpLifecycle.hpp"
#include "McpDiscovery.hpp"

#include <pipelang/json/DocumentWriter.hpp>

#include <string>
#include <string_view>

namespace dockpipe::mcp_http {
namespace {

namespace json = pipelang::json;
using pipelang::model::ByteBuffer;
constexpr std::string_view protocolVersion = "2025-11-25";
constexpr std::int64_t requestLimit = 16 << 10;

bool accepts(std::string_view choices, std::string_view mediaType) {
    while (!choices.empty()) {
        const auto separator = choices.find(',');
        auto item = choices.substr(0, separator);
        const auto first = item.find_first_not_of(" \t");
        if (first != std::string_view::npos) {
            item.remove_prefix(first);
            item = item.substr(0, item.find_last_not_of(" \t") + 1);
            if (item == mediaType)
                return true;
        }
        if (separator == std::string_view::npos)
            break;
        choices.remove_prefix(separator + 1);
    }
    return false;
}

std::optional<std::string> text(json::Reader& reader, json::NodeHandle object, std::string_view field) {
    const auto value = reader.find(object, std::string(field));
    if (!value || reader.kind(*value) != json::Kind::String)
        return std::nullopt;
    const auto bytes = reader.scalarSlice(*value, 0, reader.scalarLength(*value));
    return std::string(bytes.begin(), bytes.end());
}

bool validInitialization(json::Reader& reader, json::NodeHandle request) {
    const auto parameters = reader.find(request, "params");
    if (!parameters || reader.kind(*parameters) != json::Kind::Object)
        return false;
    const auto requestedProtocol = text(reader, *parameters, "protocolVersion");
    const auto clientInfo = reader.find(*parameters, "clientInfo");
    const auto capabilities = reader.find(*parameters, "capabilities");
    return requestedProtocol == protocolVersion &&
           clientInfo && reader.kind(*clientInfo) == json::Kind::Object &&
           text(reader, *clientInfo, "name") && text(reader, *clientInfo, "version") &&
           capabilities && reader.kind(*capabilities) == json::Kind::Object;
}

pipeserve::HttpResponse reply(json::Reader& reader, json::NodeHandle id, bool initializing) {
    json::DocumentValueWriter output(reader, 1024);
    auto& writer = output.writer();
    writer.beginObject();
    writer.name("jsonrpc");
    writer.text("2.0");
    writer.name("id");
    writer.borrowed(id);
    writer.name("result");
    writer.beginObject();
    if (initializing) {
        writer.name("protocolVersion");
        writer.text(protocolVersion);
        writer.name("capabilities");
        writer.beginObject();
        writer.name("tools");
        writer.beginObject();
        writer.endObject();
        writer.endObject();
        writer.name("serverInfo");
        writer.beginObject();
        writer.name("name");
        writer.text("dockpipe");
        writer.name("version");
        writer.text("1");
        writer.endObject();
    }
    writer.endObject();
    writer.endObject();
    return pipeserve::HttpResponse{200, "application/json", ByteBuffer(output.finish())};
}

} // namespace

std::optional<pipeserve::HttpResponse> handleMcpLifecycle(
    const pipeserve::HttpRequest& request, BearerRole role, const Dispatch& dispatch) {
    const auto contentType = request.headers.tryGet("content-type");
    const auto accept = request.headers.tryGet("accept");
    if (request.method != "POST" || !contentType.has_value() || contentType.value() != "application/json" ||
        !accept.has_value() || !accepts(accept.value(), "application/json") ||
        !accepts(accept.value(), "text/event-stream") || request.headers.containsKey("mcp-session-id"))
        return std::nullopt;

    try {
        json::Reader reader;
        const auto document = reader.begin({requestLimit, 2048, 16, requestLimit, 4096, 1 << 20});
        reader.append(document, request.body.values());
        const auto message = reader.complete(document);
        if (reader.kind(message) != json::Kind::Object || text(reader, message, "jsonrpc") != "2.0")
            return std::nullopt;

        const auto method = text(reader, message, "method");
        const auto id = reader.find(message, "id");
        if (method == "initialize" && id &&
            (reader.kind(*id) == json::Kind::String || reader.kind(*id) == json::Kind::Number) &&
            validInitialization(reader, message))
            return reply(reader, *id, true);

        const auto version = request.headers.tryGet("mcp-protocol-version");
        if (!version.has_value() || version.value() != protocolVersion)
            return std::nullopt;
        if (method == "notifications/initialized" && !id)
            return pipeserve::HttpResponse{202, "application/json", ByteBuffer{}};
        if (method == "ping" && id && (reader.kind(*id) == json::Kind::String || reader.kind(*id) == json::Kind::Number))
            return reply(reader, *id, false);
        if (method == "tools/list" && id &&
            (reader.kind(*id) == json::Kind::String || reader.kind(*id) == json::Kind::Number)) {
            const auto parameters = reader.find(message, "params");
            if (parameters && reader.kind(*parameters) != json::Kind::Object)
                return std::nullopt;
            auto cursor = parameters ? text(reader, *parameters, "cursor") : std::nullopt;
            if (parameters && !cursor && reader.find(*parameters, "cursor"))
                return std::nullopt;
            return discoverTools(request, role, dispatch, reader, *id, cursor.value_or(""));
        }
    } catch (const json::ReadFailure&) {
        return std::nullopt;
    }
    return std::nullopt;
}

} // namespace dockpipe::mcp_http
