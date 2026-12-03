// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#include "McpLifecycle.hpp"
#include "McpDiscovery.hpp"

#include <pipelang/json/DocumentWriter.hpp>

#include <array>
#include <string>
#include <string_view>

namespace dockpipe::mcp_http {
namespace {

namespace json = pipelang::json;
using pipelang::model::ByteBuffer;
constexpr std::string_view protocolVersion = "2025-11-25";
constexpr std::array<std::string_view, 4> handshakeVersions{
    protocolVersion, "2025-06-18", "2025-03-26", "2024-11-05",
};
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

bool supportsHandshakeVersion(std::string_view version) {
    for (const auto supported : handshakeVersions)
        if (supported == version)
            return true;
    return false;
}

std::optional<std::string> initializeVersion(json::Reader& reader, json::NodeHandle request) {
    const auto parameters = reader.find(request, "params");
    if (!parameters || reader.kind(*parameters) != json::Kind::Object)
        return std::nullopt;
    const auto requestedProtocol = text(reader, *parameters, "protocolVersion");
    const auto clientInfo = reader.find(*parameters, "clientInfo");
    const auto capabilities = reader.find(*parameters, "capabilities");
    if (!requestedProtocol || requestedProtocol->empty() ||
        !clientInfo || reader.kind(*clientInfo) != json::Kind::Object ||
        !text(reader, *clientInfo, "name") || !text(reader, *clientInfo, "version") ||
        !capabilities || reader.kind(*capabilities) != json::Kind::Object)
        return std::nullopt;
    if (supportsHandshakeVersion(*requestedProtocol))
        return requestedProtocol;
    return std::string(protocolVersion);
}

bool requestId(json::Reader& reader, const std::optional<json::NodeHandle>& id) {
    return id && (reader.kind(*id) == json::Kind::String || reader.kind(*id) == json::Kind::Number);
}

pipeserve::HttpResponse reply(json::Reader& reader, json::NodeHandle id, std::string_view version = {}) {
    json::DocumentValueWriter output(reader, 1024);
    auto& writer = output.writer();
    writer.beginObject();
    writer.name("jsonrpc");
    writer.text("2.0");
    writer.name("id");
    writer.borrowed(id);
    writer.name("result");
    writer.beginObject();
    if (!version.empty()) {
        writer.name("protocolVersion");
        writer.text(version);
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

bool acceptsMcpPost(const pipeserve::HttpRequest& request) {
    const auto contentType = request.headers.tryGet("content-type");
    const auto accept = request.headers.tryGet("accept");
    return request.method == "POST" && contentType.has_value() &&
           std::string_view(contentType.value()).substr(0, contentType.value().find(';')) == "application/json" &&
           accept.has_value() && accepts(accept.value(), "application/json") &&
           accepts(accept.value(), "text/event-stream");
}

bool supportedMcpRequestVersion(const pipeserve::HttpRequest& request) {
    const auto version = request.headers.tryGet("mcp-protocol-version");
    return !version.has_value() || supportsHandshakeVersion(version.value());
}

std::optional<pipeserve::HttpResponse> handleMcpLifecycle(
    const pipeserve::HttpRequest& request, BearerRole role, const Dispatch& dispatch) {
    if (!acceptsMcpPost(request) || request.headers.containsKey("mcp-session-id"))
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
        if (method == "initialize" && requestId(reader, id)) {
            const auto version = initializeVersion(reader, message);
            if (version)
                return reply(reader, *id, *version);
        }

        if (!supportedMcpRequestVersion(request))
            return std::nullopt;
        if (method == "notifications/initialized" && !id)
            return pipeserve::HttpResponse{202, "application/json", ByteBuffer{}};
        if (method == "ping" && requestId(reader, id))
            return reply(reader, *id);
        if (method == "tools/list" && requestId(reader, id)) {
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

namespace {

pipeserve::HttpResponse rpcError(json::Reader& reader, const std::optional<json::NodeHandle>& id,
                                 int status, int code, std::string_view message) {
    json::DocumentValueWriter output(reader, 1024);
    auto& writer = output.writer();
    writer.beginObject();
    writer.name("jsonrpc");
    writer.text("2.0");
    writer.name("id");
    if (requestId(reader, id))
        writer.borrowed(*id);
    else
        writer.nullValue();
    writer.name("error");
    writer.beginObject();
    writer.name("code");
    writer.integer(code);
    writer.name("message");
    writer.text(message);
    writer.endObject();
    writer.endObject();
    return pipeserve::HttpResponse{status, "application/json", ByteBuffer(output.finish())};
}

} // namespace

pipeserve::HttpResponse rejectUnhandledMcpRequest(const pipeserve::HttpRequest& request) {
    if (request.method != "POST") {
        pipeserve::HttpResponse response{405, "text/plain; charset=utf-8", ByteBuffer::FromUtf8("Method Not Allowed\n")};
        response.headers.add("Allow", "POST");
        return response;
    }
    json::Reader reader;
    if (!supportedMcpRequestVersion(request))
        return rpcError(reader, {}, 400, -32600, "Unsupported MCP protocol version");
    if (!acceptsMcpPost(request))
        return rpcError(reader, {}, 400, -32600, "Expected an MCP Streamable HTTP JSON POST");
    if (request.headers.containsKey("mcp-session-id"))
        return rpcError(reader, {}, 404, -32600, "MCP session not found");
    try {
        const auto document = reader.begin({requestLimit, 2048, 16, requestLimit, 4096, 1 << 20});
        reader.append(document, request.body.values());
        const auto message = reader.complete(document);
        if (reader.kind(message) != json::Kind::Object || text(reader, message, "jsonrpc") != "2.0")
            return rpcError(reader, {}, 400, -32600, "Invalid Request");
        const auto id = reader.find(message, "id");
        const auto method = text(reader, message, "method");
        if (!method)
            return rpcError(reader, id, 400, -32600, "Invalid Request");
        if (!id)
            return pipeserve::HttpResponse{202, "application/json", ByteBuffer{}};
        if (*method == "tools/call" || *method == "tools/list" || *method == "initialize")
            return rpcError(reader, id, 200, -32602, "Invalid params or unavailable tool");
        return rpcError(reader, id, 200, -32601, "Method not found");
    } catch (const json::ReadFailure&) {
        return rpcError(reader, {}, 400, -32700, "Parse error");
    }
}

} // namespace dockpipe::mcp_http
