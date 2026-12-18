// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#include "Application.hpp"
#include "McpLifecycle.hpp"
#include "McpWorkflowCalls.hpp"

#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace dockpipe::mcp_http {
namespace {

using pipelang::model::ByteBuffer;

pipeserve::HttpResponse textResponse(int status, const char* body) {
    return pipeserve::HttpResponse{status, "text/plain; charset=utf-8", ByteBuffer::FromUtf8(body)};
}

pipeserve::HttpResponse unauthorized() {
    pipeserve::HttpResponse response{
        401, "application/json", ByteBuffer::FromUtf8("{\"error\":\"authorization required\"}\n"),
    };
    response.headers.add("WWW-Authenticate", "Bearer");
    return response;
}

} // namespace

Application::Application(std::string authority, BearerCredentials credentials, Dispatch dispatch)
    : authority_(std::move(authority)), origin_("https://" + authority_),
      credentials_(std::move(credentials)), dispatch_(std::move(dispatch)) {
    if (authority_.empty())
        throw std::invalid_argument("DockPipe HTTPS authority is required");
    if (!dispatch_)
        throw std::invalid_argument("DockPipe HTTP dispatch is required");
}

pipelang::model::Result<pipeserve::HttpResponse> Application::Handle(pipeserve::HttpRequest request) {
    using Response = pipelang::model::Result<pipeserve::HttpResponse>;
    const auto host = request.headers.tryGet("host");
    if (!host.has_value() || host.value() != authority_)
        return Response::Success(textResponse(403, "invalid Host\n"));
    const auto origin = request.headers.tryGet("origin");
    if (origin.has_value() && origin.value() != origin_)
        return Response::Success(textResponse(403, "invalid Origin\n"));

    if (request.path != "/mcp" && !request.path.starts_with("/mcp?"))
        return Response::Success(textResponse(404, "404 page not found\n"));

    const auto authorization = request.headers.tryGet("authorization");
    const auto role = authorization.has_value()
        ? credentials_.Authenticate(authorization.value())
        : BearerRole::Invalid;
    if (role != BearerRole::Caller)
        return Response::Success(unauthorized());

    request.headers.remove("authorization");
    auto lifecycle = handleMcpLifecycle(request, role, dispatch_);
    if (lifecycle)
        return Response::Success(std::move(*lifecycle));

    auto lookup = tryMcpWorkflowCall(request, role, dispatch_);
    if (lookup.has_value())
        return Response::Success(std::move(*lookup));

    return Response::Success(rejectUnhandledMcpRequest(request));
}

} // namespace dockpipe::mcp_http
