// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#include "McpDiscovery.hpp"
#include "CoreTools.hpp"
#include "McpProtocol.hpp"

#include <pipelang/json/DocumentWriter.hpp>

#include <openssl/sha.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <string>
#include <vector>

namespace dockpipe::mcp_http {
namespace {

namespace json = pipelang::json;
using pipelang::model::ByteBuffer;
constexpr std::size_t pageSize = 24;
constexpr std::int64_t registryLimit = 256 << 10;
constexpr std::int64_t replyLimit = 64 << 10;
constexpr std::string_view cursorVersion = "dockpipe-tools-v2:";

struct Tool {
    std::string name;
    json::NodeHandle descriptor;
    bool core;
};

std::string inventoryCursorPrefix(const ByteBuffer& registry, bool commands, bool environment) {
    const auto& bytes = registry.values();
    std::array<unsigned char, SHA256_DIGEST_LENGTH> digest{};
    if (!SHA256(bytes.data(), bytes.size(), digest.data()))
        return {};

    constexpr std::string_view hex = "0123456789abcdef";
    std::string prefix(cursorVersion);
    for (const auto byte : digest) {
        prefix += hex[byte >> 4];
        prefix += hex[byte & 15];
    }
    prefix += commands ? '1' : '0';
    prefix += environment ? '1' : '0';
    prefix += ':';
    return prefix;
}

std::optional<std::size_t> parseCursor(std::string_view cursor, std::string_view cursorPrefix) {
    if (cursor.empty())
        return 0;
    if (!cursor.starts_with(cursorPrefix))
        return std::nullopt;
    cursor.remove_prefix(cursorPrefix.size());
    std::size_t offset = 0;
    const auto result = std::from_chars(cursor.data(), cursor.data() + cursor.size(), offset);
    if (result.ec != std::errc{} || result.ptr != cursor.data() + cursor.size())
        return std::nullopt;
    return offset;
}

pipeserve::HttpRequest restRequest(const pipeserve::HttpRequest& request, std::string method, std::string path) {
    pipeserve::HttpRequest rest;
    rest.method = std::move(method);
    rest.path = std::move(path);
    rest.peerFingerprint = request.peerFingerprint;
    rest.headers.add("accept", "application/json");
    return rest;
}

std::optional<bool> commandToolsEnabled(const pipeserve::HttpRequest& request, BearerRole role, const Dispatch& dispatch) {
    const Route route{Operation::ListCommands, "", ""};
    const auto reply = dispatch(route, role, std::nullopt, restRequest(request, "HEAD", "/api/v1/cli/commands"));
    if (!reply.is_success())
        return std::nullopt;

    if (reply.value().status == 404)
        return false;
    if (reply.value().status == 200)
        return true;
    return std::nullopt;
}

std::optional<bool> environmentApplyEnabled(const pipeserve::HttpRequest& request, BearerRole role, const Dispatch& dispatch) {
    const Route route{Operation::StartEnvironmentApply, "", ""};
    const auto reply = dispatch(route, role, std::nullopt, restRequest(request, "HEAD", "/api/v1/environment-applies"));
    if (!reply.is_success())
        return std::nullopt;

    if (reply.value().status == 404)
        return false;
    if (reply.value().status != 405)
        return std::nullopt;
    const auto allow = reply.value().headers.tryGet("allow");
    return allow.has_value() && allow.value() == "POST";
}

std::string stringField(json::Reader& reader, json::NodeHandle node, const std::string& name) {
    const auto member = reader.find(node, name);
    if (!member || reader.kind(*member) != json::Kind::String)
        return {};
    const auto bytes = reader.scalarSlice(*member, 0, reader.scalarLength(*member));
    return std::string(bytes.begin(), bytes.end());
}

json::NodeHandle parseArray(json::Reader& reader, const ByteBuffer& bytes) {
    const auto document = reader.begin({registryLimit, 32768, 32, registryLimit, 8192, 1 << 21});
    reader.append(document, bytes.values());
    return reader.complete(document);
}

void appendTools(json::Reader& reader, json::NodeHandle list, std::vector<Tool>& tools, bool core,
                 bool commands, bool environment) {
    for (std::int64_t index = 0; index < reader.count(list); ++index) {
        const auto item = reader.at(list, index);
        auto name = stringField(reader, item, "name");
        if (name.empty())
            continue;
        if (core && ((name.starts_with("dockpipe.cli.") && !commands) ||
                     (name == "dockpipe.environment.apply" && !environment)))
            continue;
        tools.push_back(Tool{std::move(name), item, core});
    }
}

void writeTool(json::Reader& reader, json::DocumentWriter& writer, const Tool& tool) {
    if (tool.core) {
        writer.borrowed(tool.descriptor);
        return;
    }
    const auto schema = reader.find(tool.descriptor, "input_schema");
    writer.beginObject();
    writer.name("description");
    writer.text(stringField(reader, tool.descriptor, "description"));
    writer.name("name");
    writer.text(tool.name);
    writer.name("inputSchema");
    if (schema) {
        writer.borrowed(*schema);
    } else {
        writer.beginObject();
        writer.name("type");
        writer.text("object");
        writer.endObject();
    }
    writer.endObject();
}

pipeserve::HttpResponse page(json::Reader& reader, json::NodeHandle id, const std::vector<Tool>& tools, std::size_t offset,
                             std::size_t count, std::string_view cursorPrefix, bool modern) {
    json::DocumentValueWriter output(reader, replyLimit);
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
    writer.name("tools");
    writer.beginArray();
    for (std::size_t index = offset; index < offset + count; ++index)
        writeTool(reader, writer, tools[index]);
    writer.endArray();
    if (offset + count < tools.size()) {
        writer.name("nextCursor");
        writer.text(std::string(cursorPrefix) + std::to_string(offset + count));
    }
    writer.endObject();
    writer.endObject();
    return pipeserve::HttpResponse{200, "application/json", ByteBuffer(output.finish())};
}

} // namespace

std::optional<pipeserve::HttpResponse> discoverTools(
    const pipeserve::HttpRequest& request, BearerRole role, const Dispatch& dispatch,
    json::Reader& reader, json::NodeHandle id, std::string_view cursor) {
    const bool modern = modernMcpRequest(request);
    const auto discoveryFailure = [&] {
        return mcpRpcError(reader, id, modern ? 502 : 200, -32603, "DockPipe tool discovery failed");
    };

    if (!cursor.empty() && !cursor.starts_with(cursorVersion))
        return std::nullopt;

    const Route route{Operation::ListCapabilities, "", ""};
    const auto reply = dispatch(route, role, std::nullopt, restRequest(request, "GET", "/api/v1/capabilities"));
    if (!reply.is_success() || reply.value().status != 200 || reply.value().contentType != "application/json" ||
        reply.value().body.length() > registryLimit)
        return discoveryFailure();

    const auto commands = commandToolsEnabled(request, role, dispatch);
    const auto environment = environmentApplyEnabled(request, role, dispatch);

    // Unknown support omits only that family. Never advance an existing cursor
    // across a transient change in the advertised tools.
    const bool includeCommands = commands.value_or(false);
    const bool includeEnvironment = environment.value_or(false);
    const auto cursorPrefix = inventoryCursorPrefix(reply.value().body, includeCommands, includeEnvironment);
    if (cursorPrefix.empty())
        return discoveryFailure();
    const auto offset = parseCursor(cursor, cursorPrefix);
    if (!offset && (!commands || !environment))
        return discoveryFailure();
    if (!offset)
        return std::nullopt;

    std::vector<Tool> tools;
    try {
        const auto registry = parseArray(reader, reply.value().body);
        const auto builtin = parseArray(reader, ByteBuffer::FromUtf8(coreTools));
        if (reader.kind(registry) != json::Kind::Array || reader.kind(builtin) != json::Kind::Array)
            return discoveryFailure();

        appendTools(reader, builtin, tools, true, includeCommands, includeEnvironment);
        appendTools(reader, registry, tools, false, false, false);
    } catch (const json::ReadFailure&) {
        return discoveryFailure();
    }

    std::ranges::sort(tools, {}, &Tool::name);
    if (*offset > tools.size())
        return std::nullopt;

    for (std::size_t count = std::min(pageSize, tools.size() - *offset);; count /= 2) {
        try {
            return page(reader, id, tools, *offset, count, cursorPrefix, modern);
        } catch (const json::ReadFailure&) {
            if (count < 2)
                return discoveryFailure();
        }
    }
}

} // namespace dockpipe::mcp_http
