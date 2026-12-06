// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#include "LoopbackDispatch.hpp"

#include <array>
#include <utility>

namespace dockpipe::mcp_http {

using pipelang::model::ByteBuffer;
using Response = pipelang::model::Result<HttpResponse>;
using rest::v1::TransferFailure;

LoopbackDispatch::LoopbackDispatch(std::uint16_t servicePort, std::string callerToken)
    : LoopbackDispatch(servicePort, std::move(callerToken), {}) {}

LoopbackDispatch::LoopbackDispatch(
    std::uint16_t servicePort, std::string callerToken, rest::v1::CancellationProbe cancellation)
    : caller_(servicePort, std::move(callerToken)), cancellation_(cancellation) {
}

Response LoopbackDispatch::operator()(const Route&, BearerRole role,
                                      const std::optional<WorkflowMutation>&,
                                      const HttpRequest& request) const {
    if (role != BearerRole::Caller)
        return Response::Failure("a verified DockPipe bearer role is required");

    rest::v1::Headers headers;
    constexpr std::array fields{"accept", "content-type"};
    for (const auto* field : fields) {
        const auto value = request.headers.tryGet(field);
        if (value.has_value())
            headers.emplace_back(field, value.value());
    }

    const auto& body = request.body.values();
    auto transfer = caller_.Call(request.method, request.path, body, headers, cancellation_);
    if (transfer.failure == TransferFailure::Cancelled)
        return Response::Cancelled("DockPipe REST transfer cancelled");
    if (transfer.failure != TransferFailure::None) {
        const char* error = transfer.failure == TransferFailure::ResponseTooLarge
            ? "{\"error\":\"DockPipe response exceeds PipeServe preview bounds\"}\n"
            : "{\"error\":\"the loopback DockPipe service is unavailable\"}\n";
        return Response::Success(HttpResponse{502, "application/json", ByteBuffer::FromUtf8(error)});
    }

    auto& received = transfer.response;
    HttpResponse response{
        received.status, std::move(received.contentType), ByteBuffer(std::move(received.body)),
    };
    for (const auto& [name, value] : received.headers)
        response.headers.add(name, value);
    return Response::Success(std::move(response));
}

} // namespace dockpipe::mcp_http
