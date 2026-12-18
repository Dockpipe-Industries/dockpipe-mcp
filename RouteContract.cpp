// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#include "Application.hpp"
#include "LegacyPipeServeApplication.hpp"
#include "McpProtocol.hpp"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

using dockpipe::mcp_http::Application;
using dockpipe::mcp_http::BearerCredentials;
using dockpipe::mcp_http::BearerRole;
using dockpipe::mcp_http::HttpRequest;
using dockpipe::mcp_http::HttpResponse;
using dockpipe::mcp_http::LegacyPipeServeApplication;
using dockpipe::mcp_http::Operation;
using dockpipe::mcp_http::Route;
using dockpipe::mcp_http::WorkflowMutation;
using pipeserve::AcceptedConnection;
using pipeserve::ITlsTransport;
using pipeserve::Server;
using namespace pipelang::model;

namespace {

void require(bool condition, std::string_view detail) {
    if (!condition)
        throw std::runtime_error(std::string(detail));
}

class FixtureTransport final : public ITlsTransport {
public:
    std::string fingerprint = std::string(64, 'a');
    ByteBuffer input;
    ByteBuffer output;
    int closes = 0;

    Result<AcceptedConnection> Accept(CancellationToken) override {
        return Result<AcceptedConnection>::Success(AcceptedConnection{1, fingerprint});
    }

    Result<ByteBuffer> Read(std::int64_t connection, std::int64_t maximum, CancellationToken) override {
        require(connection == 1 && maximum > 0, "invalid transport read");
        const auto size = std::min(maximum, input.length());
        const auto chunk = input.slice(0, size);
        input = input.slice(size, input.length() - size);
        return Result<ByteBuffer>::Success(chunk);
    }

    Result<std::int64_t> Write(std::int64_t connection, ByteBuffer bytes, CancellationToken) override {
        require(connection == 1, "invalid transport write");
        const auto size = bytes.length();
        output = std::move(bytes);
        return Result<std::int64_t>::Success(size);
    }

    Result<void> Close(std::int64_t connection) override {
        require(connection == 1, "invalid transport close");
        ++closes;
        return Result<void>::Success();
    }
};

std::int64_t send(Server& server) {
    auto task = server.ProcessNext({});
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (!task.completed() && std::chrono::steady_clock::now() < deadline)
        server.poll();
    require(task.completed() && task.result().is_success(), "the PipeServe request did not complete");
    return task.result().value();
}

void serveRoute() {
    const std::string callerToken = "fixture-caller-token-000000000000";
    const std::string operatorToken = "fixture-operator-token-0000000000";
    auto transport = std::make_shared<FixtureTransport>();
    int calls = 0;
    int cliStarts = 0;
    bool cliEnabled = true;
    auto app = Application("fixture", BearerCredentials(callerToken),
        [&](const Route& route, BearerRole role, const std::optional<WorkflowMutation>& decoded,
            const HttpRequest& request) {
            ++calls;
            require(request.peerFingerprint == transport->fingerprint &&
                    !request.headers.containsKey("authorization") &&
                    (request.method == "GET" || request.method == "HEAD" ||
                     route.operation == Operation::CancelRun || request.body.length() > 0),
                    "the dispatcher did not receive a sanitized request");
            switch (route.operation) {
                case Operation::StartRun:
                    require(request.method == "POST" && request.path == "/api/v1/runs" && decoded.has_value(),
                            "start was not routed to the exact REST endpoint");
                    if (decoded->idempotencyKey == "ambiguous") {
                        return Result<HttpResponse>::Failure("lost response after posting");
                    }
                    if (decoded->idempotencyKey == "cli-key") {
                        require(cliEnabled && decoded->revisionId == "command-revision" && decoded->approvalId == "approval",
                                "CLI admission was dispatched without the live listener grant");
                        ++cliStarts;
                        return Result<HttpResponse>::Success(HttpResponse{
                            202, "application/json", ByteBuffer::FromUtf8("{\"id\":\"cli-run\",\"revision_id\":\"command-revision\"}\n"),
                        });
                    }
                    if (decoded->idempotencyKey == "native-key") {
                        require(decoded->revisionId == "rev" && decoded->target == "local" &&
                                decoded->approvalId == "approval" &&
                                request.body.decodeUtf8().find("\"idempotency_key\":\"native-key\"") != std::string::npos,
                                "native MCP start changed its admitted REST payload");
                        return Result<HttpResponse>::Success(HttpResponse{
                            202, "application/json", ByteBuffer::FromUtf8("{\"id\":\"existing-run\",\"revision_id\":\"rev\"}\n"),
                        });
                    }
                    require(decoded.has_value() && decoded->revisionId == "rev" && decoded->target == "local" &&
                            decoded->approvalId == "approval" && decoded->idempotencyKey == "key",
                            "typed start lost exact worker intent or idempotency key");
                    break;
                case Operation::ValidateWorkflow:
                    require(decoded.has_value() && request.method == "POST" && request.path == "/api/v1/workflow-revisions",
                            "typed validation did not use the workflow REST route");
                    if (decoded->yaml.size() == 15 * 1024) {
                        require(decoded->yaml == std::string(15 * 1024, 'x') && decoded->artifacts.count() == 0,
                                "the near-limit workflow source changed during validation");
                    } else {
                        require(decoded->yaml == "name: sample\n" && decoded->artifacts.count() == 1 &&
                                decoded->artifacts.at(0) == "out.txt", "typed validation lost workflow source or artifact selection");
                    }
                    return Result<HttpResponse>::Success(HttpResponse{
                        200, "application/json", ByteBuffer::FromUtf8("{\"revision_id\":\"fixture-revision\",\"diagnostics\":[]}\n"),
                    });
                case Operation::ReadRun:
                    require(role == BearerRole::Caller && !decoded.has_value() && request.method == "GET" &&
                            request.body.length() == 0 && request.path == "/api/v1/runs/" + route.resource,
                            "MCP run lookup did not use the scoped REST endpoint");
                    if (route.resource == "missing")
                        return Result<HttpResponse>::Success(HttpResponse{
                            404, "application/json", ByteBuffer::FromUtf8("{\"error\":\"run not found\"}\n"),
                        });
                    if (route.resource == "unconfirmed")
                        return Result<HttpResponse>::Success(HttpResponse{
                            503, "application/json",
                            ByteBuffer::FromUtf8(R"({"error":"completion unconfirmed","run_id":"unconfirmed"})"),
                        });
                    require(route.resource == "existing-run", "run lookup changed the supplied run ID");
                    return Result<HttpResponse>::Success(HttpResponse{
                        200, "application/json", ByteBuffer::FromUtf8("{\"id\":\"existing-run\",\"status\":\"succeeded\"}\n"),
                    });
                case Operation::ReadRunEvents:
                    require(route.resource == "existing-run" && route.query == "after=1" &&
                            request.method == "GET" && request.path == "/api/v1/runs/existing-run/events?after=1",
                            "MCP lifecycle read changed its cursor");
                    return Result<HttpResponse>::Success(HttpResponse{
                        200, "application/json", ByteBuffer::FromUtf8("{\"run_id\":\"existing-run\",\"events\":[],\"next_after\":1}\n"),
                    });
                case Operation::CancelRun:
                    require(route.resource == "existing-run" && request.method == "POST" &&
                            request.path == "/api/v1/runs/existing-run/cancel" && request.body.length() == 0,
                            "MCP cancellation changed the admitted run");
                    return Result<HttpResponse>::Success(HttpResponse{
                        202, "application/json", ByteBuffer::FromUtf8("{\"id\":\"existing-run\",\"cancel_requested\":true}\n"),
                    });
                case Operation::ListCapabilities:
                    require(request.method == "GET" && request.path == "/api/v1/capabilities",
                            "MCP tool discovery did not use the REST capability registry");
                    return Result<HttpResponse>::Success(HttpResponse{
                        200, "application/json",
                        ByteBuffer::FromUtf8(R"([{"name":"dockpipe.fixture","description":"Fixture","input_schema":{"type":"object"}}])"),
                    });
                case Operation::StartEnvironmentApply:
                    require(request.path == "/api/v1/environment-applies", "environment apply changed its REST path");
                    if (request.method == "HEAD")
                        return Result<HttpResponse>::Success(HttpResponse{404, "application/json", {}});

                    require(request.method == "POST" &&
                            decoded && decoded->revisionId == "environment-review" && decoded->approvalId == "approval",
                            "environment apply did not use the approved REST operation");
                    return Result<HttpResponse>::Success(HttpResponse{
                        202, "application/json", ByteBuffer::FromUtf8(R"({"id":"environment-run","revision_id":"environment-review","started_at":"2026-01-01T00:00:00Z","status":"running"})"),
                    });
                case Operation::EditDocument:
                    require(request.path == "/api/v1/workflow-documents" && request.method == "POST" &&
                            request.body.decodeUtf8() == R"({ "source" : "name: \"edited}\"", "edits" : [] })",
                            "workflow document editing changed the original arguments");
                    return Result<HttpResponse>::Success(HttpResponse{
                        200, "application/json", ByteBuffer::FromUtf8(R"({"source":"name: edited","document":{}})"),
                    });
                case Operation::ReadCapability:
                    require(request.method == "GET" && request.path == "/api/v1/capabilities/" + route.resource,
                            "generic MCP dispatch did not read the exact live capability contract");
                    if (route.resource == "dockpipe.browser.action")
                        return Result<HttpResponse>::Success(HttpResponse{
                            200, "application/json", ByteBuffer::FromUtf8(R"({"name":"dockpipe.browser.action","output_image_field":"image"})"),
                        });
                    if (route.resource == "dockpipe.disabled")
                        return Result<HttpResponse>::Success(HttpResponse{404, "application/json", {}});
                    require(route.resource == "dockpipe.environment.list" || route.resource == "dockpipe.environment.save",
                            "unexpected capability descriptor");
                    return Result<HttpResponse>::Success(HttpResponse{
                        200, "application/json", ByteBuffer::FromUtf8("{\"name\":\"" + route.resource + "\"}"),
                    });
                case Operation::InvokeCapability: {
                    require(role == BearerRole::Caller && !decoded.has_value() && request.method == "POST" &&
                            request.path == "/api/v1/capabilities/" + route.resource, "MCP capability changed its REST operation");
                    const auto body = request.body.decodeUtf8();
                    if (route.resource == "dockpipe.environment.list") {
                        require(body == R"({"z": [1, {"label":"brace } and quote \" "}], "a": true})",
                                "generic adapter changed opaque argument bytes");
                        return Result<HttpResponse>::Success(HttpResponse{
                            200, "application/json", ByteBuffer::FromUtf8(R"([{"name":"local"}])"),
                        });
                    }
                    if (route.resource == "dockpipe.browser.action") {
                        if (body == R"({"id":"browser-fixture","command":{"kind":"capture"}})")
                            return Result<HttpResponse>::Success(HttpResponse{
                                200, "application/json", ByteBuffer::FromUtf8(R"({"image":"iVBORw0KGgo=","ready":true})"),
                            });
                        if (body == "{}" || body == R"({"id":"browser-fixture","command":{"kind":"viewport","Kind":"capture"}})")
                            return Result<HttpResponse>::Success(HttpResponse{
                                400, "application/json", ByteBuffer::FromUtf8(R"({"error":"invalid browser action"})"),
                            });
                        require(body == R"({"id":"browser-fixture","command":{"kind":"viewport"}})" ||
                                body == R"({"id":"browser-fixture","command":{"kind":"viewport-resize","width":640,"height":480}})",
                                "unbounded browser command reached the REST adapter");
                        return Result<HttpResponse>::Success(HttpResponse{
                            200, "application/json", ByteBuffer::FromUtf8(R"({"viewport":{"width":640,"height":480},"ready":true})"),
                        });
                    }
                    if (route.resource == "dockpipe.environment.save")
                        return Result<HttpResponse>::Failure("lost capability mutation response");

                    require(body.find("existing-run") != std::string::npos, "MCP capability changed its run scope");
                    if (route.resource == "dockpipe.run.monitor") {
                        require(body.find("\"summary\":true") != std::string::npos, "monitor lost its bounded summary flag");
                        return Result<HttpResponse>::Success(HttpResponse{
                            200, "application/json", ByteBuffer::FromUtf8("{\"id\":\"existing-run\",\"status\":\"success\"}\n"),
                        });
                    }
                    if (route.resource == "dockpipe.run.monitor.log")
                        return Result<HttpResponse>::Success(HttpResponse{
                            200, "application/json", ByteBuffer::FromUtf8("{\"id\":\"existing-run\",\"log\":{\"data\":\"b2s=\"}}\n"),
                        });
                    if (route.resource == "dockpipe.run.monitor.cancel")
                        return Result<HttpResponse>::Success(HttpResponse{
                            200, "application/json", ByteBuffer::FromUtf8("{\"id\":\"existing-run\",\"cancel_requested\":true}\n"),
                        });
                    if (route.resource == "dockpipe.run.artifacts.list")
                        return Result<HttpResponse>::Success(HttpResponse{
                            200, "application/json", ByteBuffer::FromUtf8("[{\"path\":\"result.txt\",\"size\":51}]\n"),
                        });
                    require(route.resource == "dockpipe.run.artifacts.read" &&
                            body.find("\"path\":\"result.txt\"") != std::string::npos &&
                            body.find("\"offset\":32") != std::string::npos && body.find("\"limit\":16") != std::string::npos,
                            "artifact read lost its file identity or byte range");
                    return Result<HttpResponse>::Success(HttpResponse{
                        200, "application/json", ByteBuffer::FromUtf8("{\"path\":\"result.txt\",\"offset\":32,\"next_offset\":48,\"data\":\"b2s=\"}\n"),
                    });
                }
                case Operation::ReadApproval:
                    require(route.resource == "fixture-revision" && request.path == "/api/v1/approval-requests/fixture-revision",
                            "approval request lost its revision");
                    require(role == BearerRole::Caller, "review audience was lost");
                    return Result<HttpResponse>::Success(HttpResponse{
                        200, "application/json", ByteBuffer::FromUtf8("{\"revision_id\":\"fixture-revision\",\"status\":\"pending\"}\n"),
                    });
                case Operation::ReadRevision:
                    require(request.method == "GET" && request.path == "/api/v1/workflow-revisions/fixture-revision",
                            "revision read did not preserve its scope");
                    return Result<HttpResponse>::Success(HttpResponse{
                        200, "application/json", ByteBuffer::FromUtf8("{\"id\":\"fixture-revision\",\"digest\":\"digest\"}\n"),
                    });
                case Operation::PlanWorkflow:
                    require(request.method == "GET" && request.path == "/api/v1/workflow-plans/fixture-revision",
                            "plan read did not preserve its scope");
                    return Result<HttpResponse>::Success(HttpResponse{
                        200, "application/json", ByteBuffer::FromUtf8("{\"revision_id\":\"fixture-revision\",\"steps\":[]}\n"),
                    });
                case Operation::ListCommands:
                    require(request.path == "/api/v1/cli/commands", "CLI guide changed its REST route");
                    if (!cliEnabled)
                        return Result<HttpResponse>::Success(HttpResponse{404, "text/plain", {}});
                    if (request.method == "HEAD")
                        return Result<HttpResponse>::Success(HttpResponse{200, "application/json", {}});
                    require(request.method == "GET", "CLI guide used an unexpected method");
                    return Result<HttpResponse>::Success(HttpResponse{
                        200, "application/json", ByteBuffer::FromUtf8("{\"sections\":[{\"title\":\"Fixture\"}]}\n"),
                    });
                case Operation::PrepareCommand:
                    require(cliEnabled && request.method == "POST" && request.path == "/api/v1/command-revisions" &&
                            request.body.decodeUtf8() == R"({"arguments":["--help","two words"]})",
                            "CLI preparation changed the exact argument vector");
                    return Result<HttpResponse>::Success(HttpResponse{
                        200, "application/json", ByteBuffer::FromUtf8("{\"revision_id\":\"command-revision\",\"diagnostics\":[]}\n"),
                    });
                case Operation::ListRuns:
                    require(request.method == "GET" && request.path == "/api/v1/runs", "run listing changed the REST route");
                    return Result<HttpResponse>::Success(HttpResponse{
                        200, "application/json", ByteBuffer::FromUtf8("{\"runs\":[]}\n"),
                    });
                default:
                    throw std::runtime_error("unexpected dispatch");
            }
            return Result<HttpResponse>::Success(HttpResponse{200, "application/json", request.body});
        });
    auto allowed = List<std::string>::Empty();
    allowed.add(transport->fingerprint);
    Server server(transport, std::make_shared<LegacyPipeServeApplication>(std::move(app)), allowed);
    const auto request = [&](std::string method, const std::string& path, const std::string& header,
                             std::string origin = "", std::string host = "fixture", std::string body = "{}",
                             std::string extraHeaders = "") {
        std::string raw = std::move(method) + " " + path + " HTTP/1.1\r\nHost: " + host + "\r\n";
        if (!header.empty())
            raw += "Authorization: " + header + "\r\n";
        if (!origin.empty())
            raw += "Origin: " + origin + "\r\n";
        raw += extraHeaders + "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
        transport->input = ByteBuffer::FromUtf8(raw);
        return send(server);
    };
    const auto caller = "Bearer " + callerToken;
    const auto operatorBearer = "Bearer " + operatorToken;
    const std::string initializationHeaders =
        "Accept: text/event-stream, application/json\r\nContent-Type: application/json\r\n";
    const std::string initialize =
        R"({"jsonrpc":"2.0","id":"session","method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"fixture","version":"1"}}})";
    const int beforeLifecycle = calls;
    require(request("POST", "/mcp", caller, "", "fixture", initialize, initializationHeaders) == 200 &&
            transport->output.decodeUtf8().find(R"("id":"session")") != std::string::npos &&
            transport->output.decodeUtf8().find(R"("protocolVersion":"2025-11-25")") != std::string::npos,
            "MCP initialization did not negotiate the standalone protocol");
    require(request("POST", "/mcp", caller, "", "fixture", initialize,
                    "Accept: Application/JSON;q=0.9, TEXT/EVENT-STREAM;Q=1.00\r\nContent-Type: Application/JSON ; charset=utf-8\r\n") == 200,
            "MCP rejected case-insensitive media types or a positive quality weight");
    for (const auto* quality : {"0", "0.000", "1.001", "0.0001", "invalid"}) {
        const std::string headers = "Content-Type: application/json\r\nAccept: text/event-stream, application/json;q=" +
                                    std::string(quality) + "\r\n";
        require(request("POST", "/mcp", caller, "", "fixture", initialize, headers) == 400,
                "MCP accepted a zero or invalid media quality weight");
    }
    const std::string initializedHeaders = initializationHeaders + "MCP-Protocol-Version: 2025-11-25\r\n";
    require(request("POST", "/mcp", caller, "", "fixture",
                    R"({"jsonrpc":"2.0","method":"notifications/initialized"})", initializedHeaders) == 202,
            "standalone MCP did not accept the initialization notification");
    require(request("POST", "/mcp", caller, "", "fixture",
                    R"({"jsonrpc":"2.0","id":17,"method":"ping"})", initializedHeaders) == 200 &&
            transport->output.decodeUtf8().find(R"("id":17,"result":{})") != std::string::npos,
            "standalone MCP ping did not preserve the JSON-RPC request identity");
    require(request("POST", "/mcp", operatorBearer, "", "fixture", initialize, initializationHeaders) == 401 &&
            calls == beforeLifecycle, "MCP lifecycle bypassed authorization or reached DockPipe");

    const int beforeDiscovery = calls;
    require(request("POST", "/mcp", caller, "", "fixture",
                    R"({"jsonrpc":"2.0","id":18,"method":"tools/list"})", initializedHeaders) == 200 &&
            calls == beforeDiscovery + 3 &&
            transport->output.decodeUtf8().find("dockpipe.fixture") != std::string::npos &&
            transport->output.decodeUtf8().find("dockpipe.workflow.validate") != std::string::npos &&
            transport->output.decodeUtf8().find("dockpipe.environment.apply") == std::string::npos,
            "standalone tool discovery omitted a REST operation or exposed an unavailable tool");
    require(request("POST", "/api/v1/approvals", operatorBearer) == 404 &&
            request("GET", "/api/v1/runs", caller) == 404 && calls == beforeDiscovery + 3,
            "the MCP listener forwarded an external REST request");
    require(request("POST", "/mcp", caller, "https://fixture") == 400, "invalid MCP input did not fail in the adapter");
    require(request("POST", "/mcp", operatorBearer) == 401, "a bearer was accepted by a different role");
    const auto unauthenticated = transport->output.decodeUtf8();
    require(unauthenticated.find("WWW-Authenticate: Bearer\r\n") != std::string::npos &&
            unauthenticated.ends_with("{\"error\":\"authorization required\"}\n"), "authorization error shape changed");
    require(request("POST", "/mcp", "") == 401 &&
            request("POST", "/mcp", "bearer " + callerToken) == 401 &&
            request("POST", "/mcp", "Bearer " + std::string(32, 'x')) == 401,
            "missing, malformed, or invalid bearer was accepted");
    require(request("POST", "/mcp", caller + "\r\nAuthorization: " + operatorBearer) == 400,
            "duplicate authorization framing reached the application");
    require(request("POST", "/api/v1/does-not-exist", "") == 404, "unknown route changed status");
    require(request("POST", "/mcp", caller, "https://other.example") == 403 &&
            transport->output.decodeUtf8().ends_with("invalid Origin\n"), "cross-origin request reached dispatch");
    require(request("POST", "/mcp", caller, "", "other.example") == 403 &&
            transport->output.decodeUtf8().ends_with("invalid Host\n"), "unexpected Host reached dispatch");

    const std::string protocolHeaders =
        "Content-Type: application/json\r\nAccept: application/json, text/event-stream\r\n"
        "MCP-Protocol-Version: 2025-11-25\r\n";
    require(request("POST", "/mcp", caller, "", "fixture",
                    R"({"jsonrpc":"2.0","id":7,"method":"tools/call","params":{"name":"dockpipe.run.get","arguments":{"run_id":"existing-run"}}})",
                    protocolHeaders) == 200, "native MCP run lookup did not complete");
    const auto lookupResponse = transport->output.decodeUtf8();
    require(lookupResponse.find("\"id\":7") != std::string::npos &&
            lookupResponse.find("\"structuredContent\":{\"id\":\"existing-run\",\"status\":\"succeeded\"}") != std::string::npos,
            "native MCP run lookup lost its JSON-RPC ID or structured result");

    require(request("POST", "/mcp", caller, "", "fixture",
                    R"({"jsonrpc":"2.0","id":"lookup","method":"tools/call","params":{"name":"dockpipe.run.get","arguments":{"run_id":"missing"}}})",
                    protocolHeaders) == 200, "missing run did not return an MCP tool error");
    const auto missingResponse = transport->output.decodeUtf8();
    require(missingResponse.find("\"id\":\"lookup\"") != std::string::npos &&
            missingResponse.find("\"isError\":true") != std::string::npos &&
            missingResponse.find("run not found") != std::string::npos, "native missing run changed the tool error");

    require(request("POST", "/mcp", caller, "", "fixture",
                    R"({"jsonrpc":"2.0","id":"recover","method":"tools/call","params":{"name":"dockpipe.run.get","arguments":{"run_id":"unconfirmed"}}})",
                    protocolHeaders) == 200, "unconfirmed completion did not return an MCP tool error");
    const auto unconfirmedResponse = transport->output.decodeUtf8();
    require(unconfirmedResponse.find(R"("isError":true)") != std::string::npos &&
            unconfirmedResponse.find("run ID unconfirmed") != std::string::npos,
            "the MCP tool error lost the resumable run ID");

    require(request("POST", "/mcp", caller, "", "fixture",
                    R"({"jsonrpc":"2.0","id":8,"method":"tools/call","params":{"name":"dockpipe.workflow.run","arguments":{"revision_id":"rev","target":"local","approval_id":"approval","idempotency_key":"native-key"}}})",
                    protocolHeaders) == 200 &&
            transport->output.decodeUtf8().find("\"structuredContent\":{\"id\":\"existing-run\"") != std::string::npos,
            "native start lost the stable run ID");
    require(request("POST", "/mcp", caller, "", "fixture",
                    R"({"jsonrpc":"2.0","id":9,"method":"tools/call","params":{"name":"dockpipe.run.events","arguments":{"run_id":"existing-run","after":1}}})",
                    protocolHeaders) == 200 &&
            transport->output.decodeUtf8().find("\"next_after\":1") != std::string::npos, "native event read lost its cursor");
    require(request("POST", "/mcp", caller, "", "fixture",
                    R"({"jsonrpc":"2.0","id":10,"method":"tools/call","params":{"name":"dockpipe.run.cancel","arguments":{"run_id":"existing-run"}}})",
                    protocolHeaders) == 200 &&
            transport->output.decodeUtf8().find("\"cancel_requested\":true") != std::string::npos,
            "native cancellation lost its acknowledgement");

    const int beforeAmbiguousStart = calls;
    require(request("POST", "/mcp", caller, "", "fixture",
                    R"({"jsonrpc":"2.0","id":11,"method":"tools/call","params":{"name":"dockpipe.workflow.run","arguments":{"revision_id":"rev","target":"local","approval_id":"approval","idempotency_key":"ambiguous"}}})",
                    protocolHeaders) == 200 && calls == beforeAmbiguousStart + 1 &&
            transport->output.decodeUtf8().find("\"isError\":true") != std::string::npos,
            "the adapter replayed a mutation after losing the backend reply");

    require(request("POST", "/mcp", caller, "", "fixture",
                    R"({"jsonrpc":"2.0","id":12,"method":"tools/call","params":{"name":"dockpipe.workflow.validate","arguments":{"yaml":"name: sample\n","artifacts":["out.txt"]}}})",
                    protocolHeaders) == 200 &&
            transport->output.decodeUtf8().find("\"structuredContent\":{\"diagnostics\":[]") != std::string::npos,
            "MCP validation did not use the typed REST result");

    const std::string nearLimit = "{\"jsonrpc\":\"2.0\",\"id\":15,\"method\":\"tools/call\",\"params\":{"
        "\"name\":\"dockpipe.workflow.validate\",\"arguments\":{\"yaml\":\"" + std::string(15 * 1024, 'x') + "\"}}}";
    require(request("POST", "/mcp", caller, "", "fixture", nearLimit, protocolHeaders) == 200 &&
            transport->output.decodeUtf8().find("\"structuredContent\":{\"diagnostics\":[]") != std::string::npos,
            "near-limit MCP workflow validation did not use the typed path");

    for (const auto* tool : {"dockpipe.workflow.revision.get", "dockpipe.workflow.plan", "dockpipe.approval.status"}) {
        const std::string input = "{\"jsonrpc\":\"2.0\",\"id\":13,\"method\":\"tools/call\",\"params\":{\"name\":\"" +
            std::string(tool) + "\",\"arguments\":{\"revision_id\":\"fixture-revision\"}}}";
        require(request("POST", "/mcp", caller, "", "fixture", input, protocolHeaders) == 200 &&
                transport->output.decodeUtf8().find("\"structuredContent\":{") != std::string::npos,
                "MCP review did not return a typed REST result");
    }
    require(request("POST", "/mcp", caller, "", "fixture",
                    R"({"jsonrpc":"2.0","id":14,"method":"tools/call","params":{"name":"dockpipe.run.list","arguments":{}}})",
                    protocolHeaders) == 200 &&
            transport->output.decodeUtf8().find("\"structuredContent\":{\"runs\":[]}") != std::string::npos,
            "MCP list lost its run inventory");

    struct CapabilityCase {
        const char* name;
        const char* arguments;
        const char* result;
    };
    const CapabilityCase capabilities[] = {
        {"dockpipe.run.monitor", R"({"run_id":"existing-run","summary":true})", R"("status":"success")"},
        {"dockpipe.run.monitor.log", R"({"run_id":"existing-run"})", R"("data":"b2s=")"},
        {"dockpipe.run.monitor.cancel", R"({"run_id":"existing-run"})", R"("cancel_requested":true)"},
        {"dockpipe.run.artifacts.list", R"({"id":"existing-run"})", R"("result":[{"path":"result.txt","size":51}])"},
        {"dockpipe.run.artifacts.read", R"({"id":"existing-run","path":"result.txt","offset":32,"limit":16})", R"("next_offset":48)"},
    };
    for (const auto& capability : capabilities) {
        const std::string input = "{\"jsonrpc\":\"2.0\",\"id\":16,\"method\":\"tools/call\",\"params\":{\"name\":\"" +
            std::string(capability.name) + "\",\"arguments\":" + capability.arguments + "}}";
        require(request("POST", "/mcp", caller, "", "fixture", input, protocolHeaders) == 200,
                "native monitor or artifact capability did not complete");
        const auto wire = transport->output.decodeUtf8();
        require(wire.find("\"structuredContent\":{\"result\":") != std::string::npos &&
                wire.find(capability.result) != std::string::npos, capability.name);
    }

    require(request("POST", "/mcp", caller, "", "fixture",
                    R"({"jsonrpc":"2.0","id":17,"method":"tools/call","params":{"name":"dockpipe.cli.commands","arguments":{}}})",
                    protocolHeaders) == 200 &&
            transport->output.decodeUtf8().find("\"sections\":[") != std::string::npos, "CLI guide response changed");
    require(request("POST", "/mcp", caller, "", "fixture",
                    R"({"jsonrpc":"2.0","id":18,"method":"tools/call","params":{"name":"dockpipe.cli.prepare","arguments":{"arguments":["--help","two words"]}}})",
                    protocolHeaders) == 200 &&
            transport->output.decodeUtf8().find("\"revision_id\":\"command-revision\"") != std::string::npos, "CLI revision changed");
    const std::string cliStart =
        R"({"jsonrpc":"2.0","id":19,"method":"tools/call","params":{"name":"dockpipe.cli.run","arguments":{"revision_id":"command-revision","target":"local","approval_id":"approval","idempotency_key":"cli-key"}}})";
    require(request("POST", "/mcp", caller, "", "fixture", cliStart, protocolHeaders) == 200 &&
            transport->output.decodeUtf8().find("\"id\":\"cli-run\"") != std::string::npos && cliStarts == 1,
            "the CLI tool did not admit the prepared command exactly once");

    cliEnabled = false;
    require(request("POST", "/mcp", caller, "", "fixture", cliStart, protocolHeaders) == 200 && cliStarts == 1,
            "a disabled CLI tool dispatched a run mutation");

    require(request("POST", "/mcp", caller, "", "fixture",
                    R"({"jsonrpc":"2.0","id":20,"method":"tools/call","params":{"name":"dockpipe.environment.list","arguments":{"z": [1, {"label":"brace } and quote \" "}], "a": true}}})",
                    protocolHeaders) == 200 &&
            transport->output.decodeUtf8().find(R"("structuredContent":{"result":[{"name":"local"}]})") != std::string::npos,
            "generic capability output lost its MCP array wrapper");

    for (const auto* tool : {"dockpipe.browser.action", "dockpipe.disabled"}) {
        const std::string input = "{\"jsonrpc\":\"2.0\",\"id\":21,\"method\":\"tools/call\",\"params\":{\"name\":\"" +
            std::string(tool) + "\",\"arguments\":{}}}";
        const int beforeFallback = calls;
        const int expectedCalls = std::string_view(tool) == "dockpipe.disabled" ? 1 : 2;
        require(request("POST", "/mcp", caller, "", "fixture", input, protocolHeaders) == 200 && calls == beforeFallback + expectedCalls,
                "capability did not route to its current grant and handler");
        const auto output = transport->output.decodeUtf8();
        if (std::string_view(tool) == "dockpipe.disabled")
            require(output.find(R"("code":-32602)") != std::string::npos, "a disabled capability did not return an MCP error");
        else
            require(output.find("invalid browser action") != std::string::npos,
                    "browser input validation did not reach DockPipe REST");
    }

    const int beforeAmbiguousCapability = calls;
    require(request("POST", "/mcp", caller, "", "fixture",
                    R"({"jsonrpc":"2.0","id":22,"method":"tools/call","params":{"name":"dockpipe.environment.save","arguments":{}}})",
                    protocolHeaders) == 200 && calls == beforeAmbiguousCapability + 2 &&
            transport->output.decodeUtf8().find("\"isError\":true") != std::string::npos,
            "generic capability was replayed after dispatch");

    for (const auto* command : {
             R"({"kind":"viewport"})",
             R"({"kind":"viewport-resize","width":640,"height":480})",
             R"({"kind":"viewport","Kind":"capture"})",
         }) {
        const std::string arguments = "{\"id\":\"browser-fixture\",\"command\":" + std::string(command) + "}";
        const std::string input =
            R"({"jsonrpc":"2.0","id":23,"method":"tools/call","params":{"name":"dockpipe.browser.action","arguments":)" +
            arguments + "}}";
        const int beforeViewport = calls;
        require(request("POST", "/mcp", caller, "", "fixture", input, protocolHeaders) == 200 &&
                calls == beforeViewport + 2, "browser action was dispatched more than once");
        const auto output = transport->output.decodeUtf8();
        if (arguments.find("capture") == std::string::npos)
            require(output.find(R"("structuredContent":{"result":)") != std::string::npos &&
                    output.find(R"("viewport":{"height":480,"width":640})") != std::string::npos,
                    "bounded browser viewport did not use the REST capability: " + output);
        else
            require(output.find("invalid browser action") != std::string::npos &&
                    output.find(R"("isError":true)") != std::string::npos,
                    "browser argument validation did not remain with DockPipe REST");
    }

    const int beforeRestTools = calls;
    require(request("POST", "/mcp", caller, "", "fixture",
                    R"({"jsonrpc":"2.0","id":24,"method":"tools/call","params":{"name":"dockpipe.workflow.document.edit","arguments" : { "source" : "name: \"edited}\"", "edits" : [] }}})",
                    protocolHeaders) == 200 && calls == beforeRestTools + 1 &&
            transport->output.decodeUtf8().find(R"("structuredContent":{"document":{},"source":"name: edited"})") != std::string::npos,
            "document editing did not return the REST result");
    require(request("POST", "/mcp", caller, "", "fixture",
                    R"({"jsonrpc":"2.0","id":25,"method":"tools/call","params":{"name":"dockpipe.environment.apply","arguments":{"revision_id":"environment-review","target":"local","approval_id":"approval","idempotency_key":"apply"}}})",
                    protocolHeaders) == 200 && calls == beforeRestTools + 2 &&
            transport->output.decodeUtf8().find(R"("structuredContent":{"id":"environment-run","revision_id":"environment-review","started_at":"2026-01-01T00:00:00Z","status":"running"})") != std::string::npos,
            "environment apply did not return the monitored REST run");
    require(request("POST", "/mcp", caller, "", "fixture",
                    R"({"jsonrpc":"2.0","id":26,"method":"tools/call","params":{"name":"dockpipe.browser.action","arguments":{"id":"browser-fixture","command":{"kind":"capture"}}}})",
                    protocolHeaders) == 200 && calls == beforeRestTools + 4 &&
            transport->output.decodeUtf8().find(R"("type":"image","mimeType":"image/png","data":"iVBORw0KGgo=")") != std::string::npos &&
            transport->output.decodeUtf8().find(R"("structuredContent":{"result":{"ready":true}})") != std::string::npos,
            "browser capture did not separate the REST image and metadata in the MCP result");

    const int beforeWrongPeer = calls;
    const int closesBeforeWrongPeer = transport->closes;
    transport->fingerprint = std::string(64, 'b');
    require(request("POST", "/mcp", caller) == 403 && calls == beforeWrongPeer && transport->closes == closesBeforeWrongPeer + 1,
            "denied requests did not stop before dispatch or release the connection");
}

void strictRestBoundary() {
    const std::string caller = "fixture-caller-token-000000000000";
    std::string registry = "[";
    for (int index = 10; index < 50; ++index) {
        if (index > 10)
            registry += ',';
        registry += R"({"name":"fixture.)" + std::to_string(index) + R"("})";
    }
    registry += ']';
    bool registryUnavailable = false;
    bool probeUnavailable = false;
    bool environmentUnavailable = false;
    bool nullRuns = false;

    Application app("fixture", BearerCredentials(caller),
        [&](const Route& route, BearerRole, const std::optional<WorkflowMutation>&, const HttpRequest&) {
            if (route.operation == Operation::ListRuns) {
                const auto body = nullRuns ? R"({"runs":null})" : R"({"runs":[]})";
                return Result<HttpResponse>::Success(HttpResponse{200, "application/json", ByteBuffer::FromUtf8(body)});
            }
            if (route.operation == Operation::ListCapabilities) {
                const int status = registryUnavailable ? 502 : 200;
                return Result<HttpResponse>::Success(HttpResponse{status, "application/json", ByteBuffer::FromUtf8(registry)});
            }
            if (route.operation == Operation::ListCommands) {
                if (probeUnavailable)
                    return Result<HttpResponse>::Failure("command probe unavailable");
                return Result<HttpResponse>::Success(HttpResponse{200, "application/json", {}});
            }
            if (route.operation == Operation::StartEnvironmentApply) {
                const int status = environmentUnavailable ? 503 : 404;
                return Result<HttpResponse>::Success(HttpResponse{status, "application/json", {}});
            }

            require(route.operation == Operation::ReadCapability, "unrecognized MCP request dispatched an unexpected operation");
            return Result<HttpResponse>::Success(HttpResponse{404, "application/json", {}});
        });

    const auto sendMcp = [&](std::string_view method, std::string_view body, std::string_view version,
                             std::string_view mcpMethod = {}, std::string_view name = {}) {
        HttpRequest request;
        request.method = method;
        request.path = "/mcp";
        request.headers.add("host", "fixture");
        request.headers.add("authorization", "Bearer " + caller);
        request.headers.add("accept", "text/event-stream, application/json");
        request.headers.add("content-type", "application/json; charset=utf-8");
        if (!version.empty())
            request.headers.add("mcp-protocol-version", std::string(version));
        if (!mcpMethod.empty())
            request.headers.add("mcp-method", std::string(mcpMethod));
        if (!name.empty())
            request.headers.add("mcp-name", std::string(name));
        request.body = ByteBuffer::FromUtf8(std::string(body));
        const auto response = app.Handle(std::move(request));
        require(response.is_success(), "MCP adapter did not produce an HTTP response");
        return response.value();
    };
    const auto older = sendMcp("POST",
        R"({"jsonrpc":"2.0","id":"older","method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":"fixture","version":"1"}}})", "");
    require(older.status == 200 && older.body.decodeUtf8().find(R"("protocolVersion":"2025-06-18")") != std::string::npos,
            "MCP adapter did not negotiate the requested supported protocol");
    require(sendMcp("GET", "", "2025-06-18").status == 405, "the stateless MCP listener advertised server events");
    require(sendMcp("POST", "{}", "1900-01-01").status == 400, "an unsupported protocol version was accepted");
    const auto withoutArguments = sendMcp("POST",
        R"({"jsonrpc":"2.0","id":33,"method":"tools/call","params":{"name":"dockpipe.run.list","_meta":{"progressToken":1}}})", "2025-06-18");
    require(withoutArguments.status == 200 && withoutArguments.body.decodeUtf8().find(R"("structuredContent":{"runs":[]})") != std::string::npos,
            "an argument-free tool call with MCP metadata was not forwarded to REST");
    nullRuns = true;
    const auto nullInventory = sendMcp("POST",
        R"({"jsonrpc":"2.0","id":33,"method":"tools/call","params":{"name":"dockpipe.run.list"}})", "2025-06-18");
    require(nullInventory.body.decodeUtf8().find(R"("structuredContent":{"runs":null})") != std::string::npos,
            "a nullable empty run inventory did not match the published output schema");
    nullRuns = false;

    const auto unknown = sendMcp("POST",
        R"({"jsonrpc":"2.0","id":34,"method":"tools/call","params":{"name":"dockpipe.missing","arguments":{}}})", "2025-06-18");
    require(unknown.status == 200 && unknown.body.decodeUtf8().find(R"("code":-32602)") != std::string::npos,
            "a missing REST tool did not produce a JSON-RPC error");
    const auto modern = "2026-07-28";
    const std::string requestMetadata =
        R"("_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientCapabilities":{}})";
    const std::string discovery =
        R"({"jsonrpc":"2.0","id":35,"method":"server/discover","params":{)" + requestMetadata + "}}";
    const auto discoveryResponse = sendMcp("POST", discovery, modern, "server/discover");
    require(discoveryResponse.status == 200 &&
            discoveryResponse.body.decodeUtf8().find(R"("supportedVersions":["2026-07-28")") != std::string::npos &&
            discoveryResponse.body.decodeUtf8().find(R"("resultType":"complete")") != std::string::npos,
            "modern discovery omitted the supported versions or result type");

    const std::string listRuns =
        R"({"jsonrpc":"2.0","id":36,"method":"tools/call","params":{"name":"dockpipe.run.list",)" + requestMetadata + "}}";
    const auto modernRunList = sendMcp("POST", listRuns, modern, "tools/call", "=?base64?ZG9ja3BpcGUucnVuLmxpc3Q=?=");
    require(modernRunList.status == 200 && modernRunList.body.decodeUtf8().find(R"("structuredContent":{"runs":[]})") != std::string::npos,
            "a matching encoded tool header did not reach the REST service");

    const auto mismatch = sendMcp("POST", listRuns, modern, "tools/call", "dockpipe.run.cancel");
    require(mismatch.status == 400 && mismatch.body.decodeUtf8().find(R"("code":-32020)") != std::string::npos,
            "a mismatched modern tool header was accepted");
    const auto missing = sendMcp("POST",
        R"({"jsonrpc":"2.0","id":37,"method":"ping","params":{}})", modern, "ping");
    require(missing.status == 400 && missing.body.decodeUtf8().find(R"("code":-32602)") != std::string::npos,
            "a request without modern metadata was accepted");
    const auto invalidId = sendMcp("POST",
        R"({"jsonrpc":"2.0","id":true,"method":"ping","params":{)" + requestMetadata + "}}", modern, "ping");
    require(invalidId.status == 400 && invalidId.body.decodeUtf8().find(R"("code":-32600)") != std::string::npos &&
            invalidId.body.decodeUtf8().find(R"("id":null)") != std::string::npos,
            "MCP did not report the invalid request ID");
    require(discoveryResponse.body.decodeUtf8().find("2024-11-05") == std::string::npos,
            "the Streamable HTTP endpoint advertised a version requiring the SSE transport");

    const auto listPage = [&](std::string_view cursor) {
        const auto params = cursor.empty() ? "{}" : R"({"cursor":")" + std::string(cursor) + R"("})";
        return sendMcp("POST", R"({"jsonrpc":"2.0","id":"page","method":"tools/list","params":)" + params + "}", "2025-11-25");
    };
    const auto firstPage = listPage({});
    pipelang::json::Reader reader;
    const auto document = reader.begin({65536, 32768, 32, 65536, 8192, 1 << 21});
    reader.append(document, firstPage.body.values());
    const auto result = reader.find(reader.complete(document), "result").value();
    const auto cursor = dockpipe::mcp_http::mcpText(reader, result, "nextCursor").value();

    environmentUnavailable = true;
    require(listPage({}).body.decodeUtf8().find(R"("tools":[)") != std::string::npos,
            "an unavailable environment probe hid unrelated tools");

    probeUnavailable = true;
    const auto partialPage = listPage({});
    const auto partialDocument = reader.begin({65536, 32768, 32, 65536, 8192, 1 << 21});
    reader.append(partialDocument, partialPage.body.values());
    const auto partialResult = reader.find(reader.complete(partialDocument), "result").value();
    const auto partialCursor = dockpipe::mcp_http::mcpText(reader, partialResult, "nextCursor").value();
    require(partialCursor != cursor && listPage(partialCursor).body.decodeUtf8().find(R"("tools":[)") != std::string::npos,
            "optional probe failures prevented paging through the remaining tools");

    environmentUnavailable = false;
    const auto failedProbe = listPage(cursor).body.decodeUtf8();
    require(failedProbe.find(R"("code":-32603)") != std::string::npos && failedProbe.find(R"("id":"page")") != std::string::npos,
            "a failed capability probe advanced the tool inventory");
    probeUnavailable = false;
    require(listPage(cursor).body.decodeUtf8().find(R"("tools":[)") != std::string::npos,
            "discovery could not resume after a transient probe failure");

    registryUnavailable = true;
    const auto failedRegistry = listPage({}).body.decodeUtf8();
    require(failedRegistry.find(R"("code":-32603)") != std::string::npos && failedRegistry.find(R"("id":"page")") != std::string::npos,
            "a registry failure lost the request identity or reported a client error");
    registryUnavailable = false;
    registry.erase(1, registry.find(','));
    require(listPage(cursor).body.decodeUtf8().find(R"("code":-32602)") != std::string::npos,
            "discovery continued with a stale inventory cursor");
    registry = "{";
    require(listPage({}).body.decodeUtf8().find(R"("code":-32603)") != std::string::npos,
            "malformed runtime registry data was reported as a client parse error");

    const auto unsupported = sendMcp("POST", discovery, "2027-01-01", "server/discover");
    require(unsupported.status == 400 && unsupported.body.decodeUtf8().find(R"("code":-32022)") != std::string::npos,
            "an unsupported protocol did not return the negotiation error");

}

} // namespace

int main() {
    try {
        serveRoute();
        strictRestBoundary();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
