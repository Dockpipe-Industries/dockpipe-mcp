// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#include "McpProtocol.hpp"

#include <openssl/evp.h>

#include <algorithm>
#include <string>
#include <vector>

namespace dockpipe::mcp_http {
namespace {

namespace json = pipelang::json;
using pipelang::model::ByteBuffer;
constexpr std::string_view metadataProtocol = "io.modelcontextprotocol/protocolVersion";

std::optional<json::NodeHandle> memberObject(json::Reader& reader, json::NodeHandle node, const std::string& field) {
    const auto value = reader.find(node, field);
    if (!value || reader.kind(*value) != json::Kind::Object)
        return std::nullopt;
    return value;
}

bool sameHeaderValue(std::string_view encoded, std::string_view expected) {
    if (!encoded.starts_with("=?base64?") || !encoded.ends_with("?="))
        return encoded == expected;
    encoded.remove_prefix(9);
    encoded.remove_suffix(2);
    if (encoded.empty() || encoded.size() > 1024 || encoded.size() % 4 != 0)
        return false;
    std::vector<unsigned char> bytes(encoded.size() / 4 * 3);
    int size = EVP_DecodeBlock(bytes.data(), reinterpret_cast<const unsigned char*>(encoded.data()),
                               static_cast<int>(encoded.size()));
    if (size < 0)
        return false;
    if (encoded.ends_with("=="))
        size -= 2;
    else if (encoded.ends_with("="))
        --size;
    return std::string_view(reinterpret_cast<const char*>(bytes.data()), static_cast<std::size_t>(size)) == expected;
}

pipeserve::HttpResponse writeError(json::Reader& reader, const std::optional<json::NodeHandle>& id,
                                  int status, int code, std::string_view message, std::string_view unsupported = {}) {
    json::DocumentValueWriter output(reader, 2048);
    auto& writer = output.writer();
    writer.beginObject();
    writer.name("jsonrpc");
    writer.text("2.0");
    writer.name("id");
    if (id && (reader.kind(*id) == json::Kind::Number || reader.kind(*id) == json::Kind::String))
        writer.borrowed(*id);
    else
        writer.nullValue();
    writer.name("error");
    writer.beginObject();
    writer.name("code");
    writer.integer(code);
    writer.name("message");
    writer.text(message);
    if (code == -32022) {
        writer.name("data");
        writer.beginObject();
        writer.name("supported");
        writeSupportedVersions(writer);
        writer.name("requested");
        writer.text(unsupported);
        writer.endObject();
    }
    writer.endObject();
    writer.endObject();
    return pipeserve::HttpResponse{status, "application/json", ByteBuffer(output.finish())};
}

} // namespace

bool modernMcpRequest(const pipeserve::HttpRequest& request) {
    const auto version = request.headers.tryGet("mcp-protocol-version");
    return version.has_value() && version.value() == modernProtocolVersion;
}

std::optional<std::string> mcpText(json::Reader& reader, json::NodeHandle object, std::string_view field) {
    const auto value = reader.find(object, std::string(field));
    if (!value || reader.kind(*value) != json::Kind::String)
        return std::nullopt;
    const auto bytes = reader.scalarSlice(*value, 0, reader.scalarLength(*value));
    return std::string(bytes.begin(), bytes.end());
}

void writeModernResultFields(json::DocumentWriter& writer) {
    writer.name("resultType");
    writer.text("complete");
    writer.name("_meta");
    writer.beginObject();
    writer.name("io.modelcontextprotocol/serverInfo");
    writer.beginObject();
    writer.name("name");
    writer.text("dockpipe");
    writer.name("version");
    writer.text("1");
    writer.endObject();
    writer.endObject();
}

void writeSupportedVersions(json::DocumentWriter& writer) {
    writer.beginArray();
    for (const auto version : supportedProtocolVersions)
        writer.text(version);
    writer.endArray();
}

std::optional<pipeserve::HttpResponse> validateProtocolMetadata(
    const pipeserve::HttpRequest& request, json::Reader& reader, json::NodeHandle message,
    const std::optional<json::NodeHandle>& id, std::string_view method) {
    const auto versionHeader = request.headers.tryGet("mcp-protocol-version");
    const auto methodHeader = request.headers.tryGet("mcp-method");
    const auto params = memberObject(reader, message, "params");
    const auto metadata = params ? memberObject(reader, *params, "_meta") : std::nullopt;
    const auto declared = metadata ? mcpText(reader, *metadata, metadataProtocol) : std::nullopt;

    if (versionHeader.has_value() && std::ranges::find(supportedProtocolVersions, versionHeader.value()) == supportedProtocolVersions.end())
        return writeError(reader, id, 400, -32022, "Unsupported protocol version", versionHeader.value());
    if (!modernMcpRequest(request) && !methodHeader.has_value() && !declared && !request.headers.containsKey("mcp-name"))
        return std::nullopt;
    if (!versionHeader.has_value() || !methodHeader.has_value() || methodHeader.value() != method ||
        (declared && *declared != versionHeader.value()))
        return writeError(reader, id, 400, -32020, "MCP headers do not match the request");
    if (!modernMcpRequest(request))
        return std::nullopt;
    if (!declared || !metadata || !memberObject(reader, *metadata, "io.modelcontextprotocol/clientCapabilities"))
        return writeError(reader, id, 400, -32602, "Missing required MCP request metadata");

    if (method == "tools/call" || method == "prompts/get" || method == "resources/read") {
        const auto name = params ? mcpText(reader, *params, method == "resources/read" ? "uri" : "name") : std::nullopt;
        const auto nameHeader = request.headers.tryGet("mcp-name");
        if (!name || !nameHeader.has_value() || !sameHeaderValue(nameHeader.value(), *name))
            return writeError(reader, id, 400, -32020, "Mcp-Name does not match the request");
    }
    return std::nullopt;
}

pipeserve::HttpResponse mcpRpcError(json::Reader& reader, const std::optional<json::NodeHandle>& id,
                                  int status, int code, std::string_view message) {
    return writeError(reader, id, status, code, message);
}

} // namespace dockpipe::mcp_http
