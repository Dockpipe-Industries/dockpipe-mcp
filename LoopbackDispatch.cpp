// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#include "LoopbackDispatch.hpp"

#include <array>
#include <utility>

namespace dockpipe::mcp_http {

using pipelang::model::ByteBuffer;
using Response = pipelang::model::Result<pipeserve::HttpResponse>;
using rest::v1::TransferFailure;

LoopbackDispatch::LoopbackDispatch(std::uint16_t servicePort, std::string callerToken, std::string operatorToken)
    : caller_(servicePort, std::move(callerToken)), operator_(servicePort, std::move(operatorToken)) {
}

Response LoopbackDispatch::operator()(const Route& route, BearerRole role,
                                      const std::optional<WorkflowMutation>&,
                                      const pipeserve::HttpRequest& request) const {
    if (role != BearerRole::Caller && role != BearerRole::Operator)
        return Response::Failure("a verified DockPipe bearer role is required");

    rest::v1::Headers headers;
    constexpr std::array fields{"accept", "content-type", "mcp-protocol-version", "mcp-session-id", "last-event-id"};
    for (const auto* field : fields) {
        const auto value = request.headers.tryGet(field);
        if (value.has_value())
            headers.emplace_back(field, value.value());
    }

    const auto& client = role == BearerRole::Operator ? operator_ : caller_;
    const auto& body = request.body.values();
    auto transfer = route.operation == Operation::Mcp
        ? client.ForwardMcpCompatibility(request.method, body, headers)
        : client.Call(request.method, request.path, body, headers);
    if (transfer.failure != TransferFailure::None) {
        const char* error = transfer.failure == TransferFailure::ResponseTooLarge
            ? "{\"error\":\"DockPipe response exceeds PipeServe preview bounds\"}\n"
            : "{\"error\":\"the loopback DockPipe service is unavailable\"}\n";
        return Response::Success(pipeserve::HttpResponse{502, "application/json", ByteBuffer::FromUtf8(error)});
    }

    auto& received = transfer.response;
    pipeserve::HttpResponse response{
        received.status, std::move(received.contentType), ByteBuffer(std::move(received.body)),
    };
    for (const auto& [name, value] : received.headers)
        response.headers.add(name, value);
    return Response::Success(std::move(response));
}

} // namespace dockpipe::mcp_http
