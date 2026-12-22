// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#include "McpLifecycle.hpp"
#include "McpDiscovery.hpp"
#include "McpProtocol.hpp"

#include <pipelang/json/DocumentWriter.hpp>

#include <algorithm>
#include <string>
#include <string_view>

namespace dockpipe::mcp_http {
namespace {

namespace json = pipelang::json;
using pipelang::model::ByteBuffer;
constexpr std::string_view protocolVersion = "2025-11-25";
constexpr std::int64_t requestLimit = 16 << 10;

std::string_view trimWhitespace(std::string_view value) {
    const auto first = value.find_first_not_of(" \t");
    if (first == std::string_view::npos)
        return {};

    return value.substr(first, value.find_last_not_of(" \t") - first + 1);
}

std::string_view takeToken(std::string_view& value, char delimiter) {
    const auto end = value.find(delimiter);
    const auto token = trimWhitespace(value.substr(0, end));
    value = end == std::string_view::npos ? std::string_view{} : value.substr(end + 1);
    return token;
}

bool equalsIgnoreCase(std::string_view value, std::string_view lowercase) {
    return std::ranges::equal(value, lowercase, [](char actual, char expected) {
        return (actual >= 'A' && actual <= 'Z' ? actual + ('a' - 'A') : actual) == expected;
    });
}

bool positiveQuality(std::string_view value) {
    if (value.empty() || (value.front() != '0' && value.front() != '1'))
        return false;

    const bool whole = value.front() == '1';
    value.remove_prefix(1);
    if (value.empty())
        return whole;
    if (value.front() != '.' || value.size() > 4)
        return false;

    value.remove_prefix(1);
    bool positive = whole;
    for (const char digit : value) {
        if (digit < '0' || digit > '9' || (whole && digit != '0'))
            return false;
        positive = positive || digit != '0';
    }
    return positive;
}

bool accepts(std::string_view choices, std::string_view mediaType) {
    while (!choices.empty()) {
        auto item = takeToken(choices, ',');
        if (!equalsIgnoreCase(takeToken(item, ';'), mediaType))
            continue;

        bool allowed = true;
        while (!item.empty()) {
            auto parameter = takeToken(item, ';');
            if (equalsIgnoreCase(takeToken(parameter, '='), "q"))
                allowed = allowed && positiveQuality(trimWhitespace(parameter));
        }
        if (allowed)
            return true;
    }
    return false;
}

bool supportsHandshakeVersion(std::string_view version) {
    return version != modernProtocolVersion &&
           std::ranges::find(supportedProtocolVersions, version) != supportedProtocolVersions.end();
}

std::optional<std::string> initializeVersion(json::Reader& reader, json::NodeHandle request) {
    const auto parameters = reader.find(request, "params");
    if (!parameters || reader.kind(*parameters) != json::Kind::Object)
        return std::nullopt;
    const auto requestedProtocol = mcpText(reader, *parameters, "protocolVersion");
    const auto clientInfo = reader.find(*parameters, "clientInfo");
    const auto capabilities = reader.find(*parameters, "capabilities");
    if (!requestedProtocol || requestedProtocol->empty() ||
        !clientInfo || reader.kind(*clientInfo) != json::Kind::Object ||
        !mcpText(reader, *clientInfo, "name") || !mcpText(reader, *clientInfo, "version") ||
        !capabilities || reader.kind(*capabilities) != json::Kind::Object)
        return std::nullopt;
    if (supportsHandshakeVersion(*requestedProtocol))
        return requestedProtocol;
    return std::string(protocolVersion);
}

bool requestId(json::Reader& reader, const std::optional<json::NodeHandle>& id) {
    return id && (reader.kind(*id) == json::Kind::String || reader.kind(*id) == json::Kind::Number);
}

pipeserve::HttpResponse reply(json::Reader& reader, json::NodeHandle id, std::string_view version = {}, bool modern = false, bool discovery = false) {
    json::DocumentValueWriter output(reader, 1024);
    auto& writer = output.writer();
    writer.beginObject();
    writer.name("jsonrpc");
    writer.text("2.0");
    writer.name("id");
    writer.borrowed(id);
    writer.name("result");
    writer.beginObject();
    if (modern)
        writeModernResultFields(writer);
    if (discovery) {
        writer.name("supportedVersions");
        writeSupportedVersions(writer);
    }
    if (!version.empty() || discovery) {
        if (!version.empty()) {
            writer.name("protocolVersion");
            writer.text(version);
        }
        writer.name("capabilities");
        writer.beginObject();
        writer.name("tools");
        writer.beginObject();
        writer.endObject();
        writer.endObject();
        if (!modern) {
            writer.name("serverInfo");
            writer.beginObject();
            writer.name("name");
            writer.text("dockpipe");
            writer.name("version");
            writer.text("1");
            writer.endObject();
        }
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
           equalsIgnoreCase(trimWhitespace(std::string_view(contentType.value()).substr(0, contentType.value().find(';'))),
                            "application/json") &&
           accept.has_value() && accepts(accept.value(), "application/json") &&
           accepts(accept.value(), "text/event-stream");
}

bool supportedMcpRequestVersion(const pipeserve::HttpRequest& request) {
    const auto version = request.headers.tryGet("mcp-protocol-version");
    return !version.has_value() || modernMcpRequest(request) || supportsHandshakeVersion(version.value());
}

std::optional<pipeserve::HttpResponse> handleMcpLifecycle(
    const pipeserve::HttpRequest& request, BearerRole role, const Dispatch& dispatch) {
    if (!acceptsMcpPost(request) || request.headers.containsKey("mcp-session-id"))
        return std::nullopt;

    json::Reader reader;
    try {
        const auto document = reader.begin({requestLimit, 8192, 32, requestLimit, requestLimit, 1 << 21});
        reader.append(document, request.body.values());
        const auto message = reader.complete(document);
        if (reader.kind(message) != json::Kind::Object || mcpText(reader, message, "jsonrpc") != "2.0")
            return mcpRpcError(reader, {}, 400, -32600, "Invalid Request");

        const auto method = mcpText(reader, message, "method");
        const auto id = reader.find(message, "id");
        if (!method || (id && !requestId(reader, id)))
            return mcpRpcError(reader, id, 400, -32600, "Invalid Request");
        if (auto error = validateProtocolMetadata(request, reader, message, id, *method))
            return error;
        const bool modern = modernMcpRequest(request);
        if (modern && method == "server/discover" && requestId(reader, id))
            return reply(reader, *id, {}, true, true);
        if (!modern && method == "initialize" && requestId(reader, id)) {
            const auto version = initializeVersion(reader, message);
            if (version)
                return reply(reader, *id, *version);
        }

        if (!supportedMcpRequestVersion(request))
            return std::nullopt;
        if (method == "notifications/initialized" && !id)
            return pipeserve::HttpResponse{202, "application/json", ByteBuffer{}};
        if (method == "ping" && requestId(reader, id))
            return reply(reader, *id, {}, modern);
        if (method == "tools/list" && requestId(reader, id)) {
            const auto parameters = reader.find(message, "params");
            if (parameters && reader.kind(*parameters) != json::Kind::Object)
                return std::nullopt;
            auto cursor = parameters ? mcpText(reader, *parameters, "cursor") : std::nullopt;
            if (parameters && !cursor && reader.find(*parameters, "cursor"))
                return std::nullopt;
            return discoverTools(request, role, dispatch, reader, *id, cursor.value_or(""));
        }
    } catch (const json::ReadFailure&) {
        return mcpRpcError(reader, {}, 400, -32700, "Parse error");
    }
    return std::nullopt;
}

pipeserve::HttpResponse rejectUnhandledMcpRequest(const pipeserve::HttpRequest& request) {
    if (request.method != "POST") {
        pipeserve::HttpResponse response{405, "text/plain; charset=utf-8", ByteBuffer::FromUtf8("Method Not Allowed\n")};
        response.headers.add("Allow", "POST");
        return response;
    }
    json::Reader reader;
    if (!supportedMcpRequestVersion(request))
        return mcpRpcError(reader, {}, 400, -32600, "Unsupported MCP protocol version");
    if (!acceptsMcpPost(request))
        return mcpRpcError(reader, {}, 400, -32600, "Expected an MCP Streamable HTTP JSON POST");
    if (request.headers.containsKey("mcp-session-id"))
        return mcpRpcError(reader, {}, 404, -32600, "MCP session not found");
    try {
        const auto document = reader.begin({requestLimit, 2048, 16, requestLimit, 4096, 1 << 20});
        reader.append(document, request.body.values());
        const auto message = reader.complete(document);
        if (reader.kind(message) != json::Kind::Object || mcpText(reader, message, "jsonrpc") != "2.0")
            return mcpRpcError(reader, {}, 400, -32600, "Invalid Request");
        const auto id = reader.find(message, "id");
        const auto method = mcpText(reader, message, "method");
        if (!method || (id && !requestId(reader, id)))
            return mcpRpcError(reader, id, 400, -32600, "Invalid Request");
        if (!id)
            return pipeserve::HttpResponse{202, "application/json", ByteBuffer{}};
        const bool modern = modernMcpRequest(request);
        if (*method == "tools/call" || *method == "tools/list" || (!modern && *method == "initialize"))
            return mcpRpcError(reader, id, modern ? 400 : 200, -32602, "Invalid params or unavailable tool");
        return mcpRpcError(reader, id, modern ? 404 : 200, -32601, "Method not found");
    } catch (const json::ReadFailure&) {
        return mcpRpcError(reader, {}, 400, -32700, "Parse error");
    }
}

} // namespace dockpipe::mcp_http
