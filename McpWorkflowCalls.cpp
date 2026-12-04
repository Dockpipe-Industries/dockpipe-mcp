// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#include "McpWorkflowCalls.hpp"
#include "McpArguments.hpp"
#include "McpLifecycle.hpp"
#include "McpProtocol.hpp"

#include <pipelang/json/DocumentWriter.hpp>
#include <pipelang/json/ReaderAdapter.hpp>

#include <memory>
#include <string_view>
#include <utility>

namespace dockpipe::mcp_http {
namespace {

namespace generated = dockpipe_mcp_routes::source;
namespace json = pipelang::json;
namespace json_api = generated::PipeLang::Json;
using Reader = json::ReaderAdapter<json_api::JsonReader, json_api::JsonReadLimits, json_api::JsonNode, json_api::JsonKind>;
using generated::Dockpipe::Mcp::Http::McpWorkflowCall;
using generated::Dockpipe::Mcp::Http::McpWorkflowCallDecoder;
using pipelang::model::ByteBuffer;

constexpr std::int64_t responseLimit = 64 << 10;

bool mutation(const McpWorkflowCall& call) {
    return call.operation == Operation::StartRun || call.operation == Operation::StartEnvironmentApply ||
           call.operation == Operation::CancelRun || call.operation == Operation::ValidateWorkflow ||
           call.operation == Operation::PrepareCommand || call.operation == Operation::EditDocument ||
           call.capability == "dockpipe.run.monitor.cancel" || call.registryCapability;
}

std::string scalarString(json::Reader& reader, json::NodeHandle value) {
    const auto bytes = reader.scalarSlice(value, 0, reader.scalarLength(value));
    return std::string(bytes.begin(), bytes.end());
}

pipeserve::HttpResponse writeEnvelope(json::Reader& reader, const McpWorkflowCall& call,
                                     std::string_view text, std::optional<json::NodeHandle> result,
                                     bool modern, std::string_view image = {}) {
    json::DocumentValueWriter output(reader, responseLimit);
    auto& writer = output.writer();
    writer.beginObject();
    writer.name("jsonrpc");
    writer.text("2.0");
    writer.name("id");
    if (call.integerId)
        writer.integer(call.numberId);
    else
        writer.text(call.textId);
    writer.name("result");
    writer.beginObject();
    if (modern)
        writeModernResultFields(writer);
    writer.name("content");
    writer.beginArray();
    if (!image.empty()) {
        writer.beginObject();
        writer.name("type");
        writer.text("image");
        writer.name("mimeType");
        writer.text("image/png");
        writer.name("data");
        writer.text(image);
        writer.endObject();
    }
    writer.beginObject();
    writer.name("type");
    writer.text("text");
    writer.name("text");
    writer.text(text);
    writer.endObject();
    writer.endArray();
    if (result) {
        writer.name("structuredContent");
        if (call.operation == Operation::InvokeCapability) {
            writer.beginObject();
            writer.name("result");
            writer.borrowed(*result);
            writer.endObject();
        } else {
            writer.borrowed(*result);
        }
    } else {
        writer.name("isError");
        writer.boolean(true);
    }
    writer.endObject();
    writer.endObject();
    return pipeserve::HttpResponse{200, "application/json", ByteBuffer(output.finish())};
}

pipeserve::HttpResponse writeImageReply(json::Reader& reader, const McpWorkflowCall& call,
                                           json::NodeHandle result, std::string_view field, bool modern) {
    json::DocumentValueWriter metadata(reader, responseLimit);
    auto& writer = metadata.writer();
    std::string image;
    writer.beginObject();
    for (std::int64_t index = 0; index < reader.count(result); ++index) {
        const auto entry = reader.at(result, index);
        const auto name = reader.nameSlice(entry, 0, reader.nameLength(entry));
        const std::string key(name.begin(), name.end());
        if (key != field) {
            writer.name(key);
            writer.borrowed(entry);
        } else if (reader.kind(entry) == json::Kind::String) {
            image = scalarString(reader, entry);
        } else if (reader.kind(entry) != json::Kind::Null) {
            return writeEnvelope(reader, call, "DockPipe returned invalid image data", std::nullopt, modern);
        }
    }
    writer.endObject();
    const auto encoded = metadata.finish();
    const auto document = reader.begin({responseLimit, 2048, 16, responseLimit, 4096, 1 << 20});
    reader.append(document, encoded);
    return writeEnvelope(reader, call, std::string(encoded.begin(), encoded.end()), reader.complete(document), modern, image);
}

std::optional<pipeserve::HttpResponse> writeReply(const McpWorkflowCall& call, const pipeserve::HttpResponse& reply,
                                                  std::string_view imageField, bool modern) {
    if (reply.contentType != "application/json" || reply.body.length() > responseLimit)
        return std::nullopt;
    try {
        json::Reader reader;
        json::ReadLimits limits{responseLimit, 2048, 16, responseLimit, 4096, 1 << 20};
        const auto document = reader.begin(limits);
        reader.append(document, reply.body.values());
        const auto result = reader.complete(document);
        const bool accepted = call.operation == Operation::StartRun || call.operation == Operation::StartEnvironmentApply ||
                              call.operation == Operation::CancelRun;
        const int successStatus = accepted ? 202 : 200;
        if (reply.status != successStatus) {
            if (reader.kind(result) != json::Kind::Object || reply.status < 400 || reply.status >= 600)
                return std::nullopt;
            const auto failure = reader.find(result, "error");
            const auto runId = reader.find(result, "run_id");
            if (!failure || reader.kind(*failure) != json::Kind::String ||
                reader.count(result) != (runId ? 2 : 1))
                return std::nullopt;
            auto message = scalarString(reader, *failure);
            if (runId) {
                if (reader.kind(*runId) != json::Kind::String)
                    return std::nullopt;
                const auto identity = scalarString(reader, *runId);
                if (identity.empty() || identity.size() > 128)
                    return std::nullopt;
                const auto recover = "run ID " + identity;
                if (!message.ends_with(recover))
                    message += " (" + recover + ")";
            }
            return writeEnvelope(reader, call, message, std::nullopt, modern);
        }

        const bool artifactList = call.capability == "dockpipe.run.artifacts.list";
        if (!call.registryCapability && reader.kind(result) != (artifactList ? json::Kind::Array : json::Kind::Object))
            return std::nullopt;

        const char* listField = nullptr;
        if (call.operation == Operation::ValidateWorkflow || call.operation == Operation::PrepareCommand)
            listField = "diagnostics";
        else if (call.operation == Operation::ListRuns)
            listField = "runs";
        else if (call.operation == Operation::ListCommands)
            listField = "sections";
        if (listField) {
            const auto entries = reader.find(result, listField);
            if (!entries)
                return std::nullopt;

            const auto kind = reader.kind(*entries);
            const bool emptyRunInventory = call.operation == Operation::ListRuns && kind == json::Kind::Null;
            if (kind != json::Kind::Array && !emptyRunInventory)
                return std::nullopt;
        } else if (!artifactList && !call.registryCapability && call.operation != Operation::EditDocument) {
            const char* identityField = "id";
            std::string_view identity = call.resource;
            if (call.operation == Operation::StartRun || call.operation == Operation::StartEnvironmentApply) {
                identityField = "revision_id";
                identity = call.payload.revisionId;
            } else if (call.operation == Operation::ReadRunEvents) {
                identityField = "run_id";
            } else if (call.operation == Operation::PlanWorkflow || call.operation == Operation::ReadApproval) {
                identityField = "revision_id";
            } else if (call.capability == "dockpipe.run.artifacts.read") {
                identityField = "path";
                identity = call.artifactPath;
                const auto offset = reader.find(result, "offset");
                if (!offset || reader.kind(*offset) != json::Kind::Number || reader.integer(*offset) != call.offset)
                    return std::nullopt;
            }
            const auto returned = reader.find(result, identityField);
            if (!returned || reader.kind(*returned) != json::Kind::String || scalarString(reader, *returned) != identity)
                return std::nullopt;
        }
        if (!imageField.empty() && reader.kind(result) == json::Kind::Object)
            return writeImageReply(reader, call, result, imageField, modern);
        std::string text = reply.body.decodeUtf8();
        if (!text.empty() && text.back() == '\n')
            text.pop_back();
        return writeEnvelope(reader, call, text, result, modern);
    } catch (const json::ReadFailure&) {
        return std::nullopt;
    }
}

ByteBuffer startBody(const WorkflowMutation& start) {
    json::Reader reader;
    json::DocumentValueWriter output(reader, 4096);
    auto& writer = output.writer();
    writer.beginObject();
    writer.name("revision_id");
    writer.text(start.revisionId);
    writer.name("target");
    writer.text(start.target);
    writer.name("approval_id");
    writer.text(start.approvalId);
    writer.name("idempotency_key");
    writer.text(start.idempotencyKey);
    writer.endObject();
    return ByteBuffer(output.finish());
}

ByteBuffer validationBody(const WorkflowMutation& input) {
    json::Reader reader;
    json::DocumentValueWriter output(reader, 16384);
    auto& writer = output.writer();
    writer.beginObject();
    writer.name("yaml");
    writer.text(input.yaml);
    if (input.artifacts.count() != 0) {
        writer.name("artifacts");
        writer.beginArray();
        for (std::int64_t index = 0; index < input.artifacts.count(); ++index)
            writer.text(input.artifacts.at(index));
        writer.endArray();
    }
    writer.endObject();
    return ByteBuffer(output.finish());
}

ByteBuffer commandBody(const McpWorkflowCall& call) {
    json::Reader reader;
    json::DocumentValueWriter output(reader, 16384);
    auto& writer = output.writer();
    writer.beginObject();
    writer.name("arguments");
    writer.beginArray();
    for (std::int64_t index = 0; index < call.arguments.count(); ++index)
        writer.text(call.arguments.at(index));
    writer.endArray();
    writer.endObject();
    return ByteBuffer(output.finish());
}

bool commandToolsEnabled(const pipeserve::HttpRequest& incoming, BearerRole role, const Dispatch& dispatch) {
    pipeserve::HttpRequest support;
    support.method = "HEAD";
    support.path = "/api/v1/cli/commands";
    support.peerFingerprint = incoming.peerFingerprint;
    const Route route{Operation::ListCommands, "", ""};
    const auto enabled = dispatch(route, role, std::nullopt, support);
    return enabled.is_success() && enabled.value().status == 200;
}

std::optional<std::string> capabilityImageField(const McpWorkflowCall& call, const pipeserve::HttpRequest& incoming,
                                                 BearerRole role, const Dispatch& dispatch) {
    pipeserve::HttpRequest metadata;
    metadata.method = "GET";
    metadata.path = "/api/v1/capabilities/" + call.capability;
    metadata.peerFingerprint = incoming.peerFingerprint;
    metadata.headers.add("accept", "application/json");
    const Route route{Operation::ReadCapability, call.capability, ""};
    const auto found = dispatch(route, role, std::nullopt, metadata);
    if (!found.is_success() || found.value().status != 200 || found.value().contentType != "application/json")
        return std::nullopt;
    try {
        json::Reader reader;
        json::ReadLimits limits{responseLimit, 4096, 64, responseLimit, responseLimit, 1 << 20};
        const auto document = reader.begin(limits);
        reader.append(document, found.value().body.values());
        const auto descriptor = reader.complete(document);
        if (reader.kind(descriptor) != json::Kind::Object)
            return std::nullopt;
        const auto imageField = reader.find(descriptor, "output_image_field");
        const auto name = reader.find(descriptor, "name");
        if (!name || reader.kind(*name) != json::Kind::String || scalarString(reader, *name) != call.capability)
            return std::nullopt;
        if (!imageField)
            return std::string{};
        if (reader.kind(*imageField) != json::Kind::String)
            return std::nullopt;
        return scalarString(reader, *imageField);
    } catch (const json::ReadFailure&) {
        return std::nullopt;
    }
}

ByteBuffer capabilityBody(const McpWorkflowCall& call) {
    json::Reader reader;
    json::DocumentValueWriter output(reader, 16384);
    auto& writer = output.writer();
    writer.beginObject();
    const bool artifact = call.capability == "dockpipe.run.artifacts.list" ||
                          call.capability == "dockpipe.run.artifacts.read";
    writer.name(artifact ? "id" : "run_id");
    writer.text(call.resource);
    if (call.summary) {
        writer.name("summary");
        writer.boolean(true);
    }
    if (call.capability == "dockpipe.run.artifacts.read") {
        writer.name("path");
        writer.text(call.artifactPath);
        if (call.offset != 0) {
            writer.name("offset");
            writer.integer(call.offset);
        }
        if (call.limit != 0) {
            writer.name("limit");
            writer.integer(call.limit);
        }
    }
    writer.endObject();
    return ByteBuffer(output.finish());
}

pipeserve::HttpRequest restRequest(const McpWorkflowCall& call, const pipeserve::HttpRequest& incoming,
                                  const Route& route, const std::optional<ByteBuffer>& original) {
    pipeserve::HttpRequest rest;
    rest.method = mutation(call) || !call.capability.empty() ? "POST" : "GET";
    rest.path = "/api/v1/runs";
    rest.peerFingerprint = incoming.peerFingerprint;
    rest.headers.add("accept", "application/json");

    switch (call.operation) {
        case Operation::InvokeCapability:
            rest.path = "/api/v1/capabilities/" + call.capability;
            rest.body = original ? *original : capabilityBody(call);
            rest.headers.add("content-type", "application/json");
            break;
        case Operation::EditDocument:
            rest.path = "/api/v1/workflow-documents";
            rest.body = *original;
            rest.headers.add("content-type", "application/json");
            break;
        case Operation::StartEnvironmentApply:
            rest.path = "/api/v1/environment-applies";
            [[fallthrough]];
        case Operation::StartRun:
            rest.body = startBody(call.payload);
            rest.headers.add("content-type", "application/json");
            break;
        case Operation::ValidateWorkflow:
            rest.path = "/api/v1/workflow-revisions";
            rest.body = validationBody(call.payload);
            rest.headers.add("content-type", "application/json");
            break;
        case Operation::ListCommands:
            rest.path = "/api/v1/cli/commands";
            break;
        case Operation::PrepareCommand:
            rest.path = "/api/v1/command-revisions";
            rest.body = commandBody(call);
            rest.headers.add("content-type", "application/json");
            break;
        case Operation::ReadRevision:
            rest.path = "/api/v1/workflow-revisions/" + call.resource;
            break;
        case Operation::PlanWorkflow:
            rest.path = "/api/v1/workflow-plans/" + call.resource;
            break;
        case Operation::ReadApproval:
            rest.path = "/api/v1/approval-requests/" + call.resource;
            break;
        case Operation::ReadRun:
            rest.path += "/" + call.resource;
            break;
        case Operation::ReadRunEvents:
            rest.path += "/" + call.resource + "/events?" + route.query;
            break;
        case Operation::CancelRun:
            rest.path += "/" + call.resource + "/cancel";
            break;
        default:
            break;
    }
    return rest;
}

} // namespace

std::optional<pipeserve::HttpResponse> tryMcpWorkflowCall(
    const pipeserve::HttpRequest& request, BearerRole role, const Dispatch& dispatch) {
    if (!acceptsMcpPost(request) || !supportedMcpRequestVersion(request) || request.headers.containsKey("mcp-session-id"))
        return std::nullopt;
    McpWorkflowCallDecoder decoder(std::make_shared<Reader>());
    const auto decoded = decoder.Decode(request.body, {});
    if (!decoded.is_success())
        return std::nullopt;

    const auto& call = decoded.value();
    if (call.requiresCommandTools && !commandToolsEnabled(request, role, dispatch))
        return std::nullopt;
    std::optional<ByteBuffer> original;
    if (call.registryCapability || call.operation == Operation::EditDocument) {
        if (call.implicitArguments)
            original = ByteBuffer::FromUtf8("{}");
        else
            original = originalMcpArguments(request.body);
        if (!original)
            return std::nullopt;
    }
    std::string imageField;
    if (call.registryCapability) {
        auto contract = capabilityImageField(call, request, role, dispatch);
        if (!contract)
            return std::nullopt;
        imageField = std::move(*contract);
    }

    const auto query = call.operation == Operation::ReadRunEvents ? "after=" + std::to_string(call.after) : "";
    const Route route{call.operation, call.capability.empty() ? call.resource : call.capability, query};
    pipeserve::HttpRequest rest;
    try {
        rest = restRequest(call, request, route, original);
    } catch (const json::ReadFailure&) {
        return std::nullopt;
    }
    const auto payload = call.operation == Operation::StartRun || call.operation == Operation::StartEnvironmentApply ||
                         call.operation == Operation::ValidateWorkflow
        ? std::optional<WorkflowMutation>(call.payload) : std::nullopt;
    const auto result = dispatch(route, role, payload, rest);
    if (result.is_success()) {
        auto reply = writeReply(call, result.value(), imageField, modernMcpRequest(request));
        if (reply)
            return reply;
    }
    if (!mutation(call))
        return std::nullopt;

    // The backend might have committed a mutation before the
    // reply became unavailable. Give the caller an error without replaying it.
    json::Reader reader;
    return writeEnvelope(reader, call, "workflow REST service is unavailable", std::nullopt, modernMcpRequest(request));
}

} // namespace dockpipe::mcp_http
