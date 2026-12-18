// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#include "Application.hpp"
#include "HostEnvironment.hpp"
#include "LoopbackDispatch.hpp"

#include <pipelang/native/dependency_v1.h>

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace dockpipe::mcp_http {
namespace {

using Bytes = std::span<const std::uint8_t>;
using pipelang::model::ByteBuffer;

constexpr std::size_t maximumRequestBytes = 20 * 1024;
constexpr std::size_t maximumResponseBytes = 72 * 1024;
constexpr std::size_t maximumHeaderCount = 64;

class RequestPacket {
public:
    explicit RequestPacket(Bytes bytes) : remaining_(bytes) {}

    std::uint32_t readLength() {
        if (remaining_.size() < 4)
            throw std::invalid_argument("truncated MCP packet length");

        std::uint32_t result = 0;
        for (const auto byte : remaining_.first(4))
            result = (result << 8) | byte;
        remaining_ = remaining_.subspan(4);
        return result;
    }

    Bytes readBytes() {
        const auto size = readLength();
        if (size > remaining_.size())
            throw std::invalid_argument("truncated MCP packet field");

        const auto bytes = remaining_.first(size);
        remaining_ = remaining_.subspan(size);
        return bytes;
    }

    std::string readText() {
        const auto bytes = readBytes();
        return {bytes.begin(), bytes.end()};
    }

    HttpRequest readRequest() {
        HttpRequest request;
        request.method = readText();
        request.path = readText();
        request.peerFingerprint = readText();

        const auto count = readLength();
        if (count > maximumHeaderCount)
            throw std::invalid_argument("too many MCP request headers");

        for (std::uint32_t index = 0; index < count; ++index) {
            auto name = readText();
            auto value = readText();
            request.headers.add(std::move(name), std::move(value));
        }

        const auto body = readBytes();
        if (!remaining_.empty())
            throw std::invalid_argument("trailing bytes in the MCP request packet");
        request.body = ByteBuffer({body.begin(), body.end()});
        return request;
    }

private:
    Bytes remaining_;
};

class ResponsePacket {
public:
    explicit ResponsePacket(std::span<std::uint8_t> output) : output_(output) {}

    void writeLength(std::size_t length) {
        if (output_.size() < 4 || length > maximumResponseBytes)
            throw std::length_error("MCP response packet exceeds its bound");

        output_[0] = static_cast<std::uint8_t>(length >> 24);
        output_[1] = static_cast<std::uint8_t>(length >> 16);
        output_[2] = static_cast<std::uint8_t>(length >> 8);
        output_[3] = static_cast<std::uint8_t>(length);
        advance(4);
    }

    void writeBytes(Bytes bytes) {
        writeLength(bytes.size());
        if (bytes.size() > output_.size())
            throw std::length_error("MCP response packet exceeds its bound");

        std::ranges::copy(bytes, output_.begin());
        advance(bytes.size());
    }

    void writeText(std::string_view text) {
        writeBytes({reinterpret_cast<const std::uint8_t*>(text.data()), text.size()});
    }

    void writeResponse(const HttpResponse& response) {
        writeText(response.contentType);
        writeLength(static_cast<std::size_t>(response.headers.count()));
        for (const auto& header : response.headers.values()) {
            writeText(header.key);
            writeText(header.value);
        }
        writeBytes(response.body.values());
    }

    std::size_t size() const { return size_; }

private:
    void advance(std::size_t count) {
        output_ = output_.subspan(count);
        size_ += count;
    }

    std::span<std::uint8_t> output_;
    std::size_t size_ = 0;
};

bool cancelled(const void* context) noexcept {
    const auto& request = *static_cast<const pipelang_dependency_request_v1*>(context);
    return request.cancelled && request.cancelled(request.cancellation_context);
}

int configuredPort(const char* name, bool allowEphemeral) {
    const auto* value = std::getenv(name);
    if (!value)
        throw std::invalid_argument("missing MCP port");

    const std::string_view text(value);
    std::uint16_t port = 0;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), port);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() || (!allowEphemeral && port == 0))
        throw std::invalid_argument("invalid MCP port");
    return port;
}

} // namespace
} // namespace dockpipe::mcp_http

PIPELANG_DEFINE_DEPENDENCY_V1(dockpipe_mcp_dispatch) {
    using namespace dockpipe::mcp_http;
    if (!request || !reply || request->request_size != sizeof(*request) || request->reply_size != sizeof(*reply))
        return;

    *reply = {PIPELANG_DEPENDENCY_FAILURE_V1, 1, 0};
    if (request->scalar < 1 || request->scalar > 65535 || request->size > maximumRequestBytes ||
        request->output_capacity > maximumResponseBytes || !request->bytes || !request->output)
        return;
    if (cancelled(request)) {
        *reply = {PIPELANG_DEPENDENCY_CANCELLED_V1, 0, 0};
        return;
    }

    try {
        RequestPacket input({request->bytes, request->size});
        const auto listenerPort = input.readLength();
        if (listenerPort == 0 || listenerPort > 65535)
            return;

        auto http = input.readRequest();
        const auto* token = std::getenv("DOCKPIPE_MCP_TOKEN");
        if (!token)
            return;

        const auto runtimePort = static_cast<std::uint16_t>(request->scalar);
        Application application("127.0.0.1:" + std::to_string(listenerPort), BearerCredentials(token),
            LoopbackDispatch(runtimePort, token, {cancelled, request}));
        const auto result = application.Handle(std::move(http));
        // A completed mutation may already have a run ID. Preserve its
        // acknowledgement even if cancellation races with response encoding.
        if (result.is_cancelled()) {
            *reply = {PIPELANG_DEPENDENCY_CANCELLED_V1, 0, 0};
            return;
        }
        if (!result.is_success())
            return;

        const auto& response = result.value();
        ResponsePacket output({request->output, request->output_capacity});
        output.writeResponse(response);
        *reply = {PIPELANG_DEPENDENCY_SUCCESS_V1, response.status, output.size()};
    } catch (...) {
        // The SDK exposes only the declared status and a fully written success packet.
    }
}

PIPELANG_DEFINE_DEPENDENCY_V1(dockpipe_mcp_configuration) {
    using namespace dockpipe::mcp_http;
    if (!request || !reply || request->request_size != sizeof(*request) || request->reply_size != sizeof(*reply))
        return;

    *reply = {PIPELANG_DEPENDENCY_FAILURE_V1, 1, 0};
    if (request->size != 0 || request->output_capacity > 20 * 1024 || !request->output)
        return;

    try {
        const auto* token = std::getenv("DOCKPIPE_MCP_TOKEN");
        if (!token)
            return;
        const BearerCredentials verified(token);
        const auto runtimePort = configuredPort(hostEnvironment[4], false);

        // Initialize libcurl before opening the listener or serving requests.
        const LoopbackDispatch startupClient(static_cast<std::uint16_t>(runtimePort), token);

        ResponsePacket output({request->output, request->output_capacity});
        for (const auto* name : std::span(hostEnvironment).first<4>()) {
            const auto* value = std::getenv(name);
            if (!value || std::string_view(value).size() > 4096)
                return;
            output.writeText(value);
        }
        output.writeLength(configuredPort(hostEnvironment[5], true));
        *reply = {PIPELANG_DEPENDENCY_SUCCESS_V1, runtimePort, output.size()};
    } catch (...) {
        // Startup failure is reported without exposing any inherited settings.
    }
}

PIPELANG_DEFINE_DEPENDENCY_V1(dockpipe_mcp_ready) {
    if (!request || !reply || request->request_size != sizeof(*request) || request->reply_size != sizeof(*reply))
        return;

    *reply = {PIPELANG_DEPENDENCY_FAILURE_V1, 1, 0};
    if (request->size != 0 || request->scalar < 1 || request->scalar > 65535)
        return;

    const auto port = static_cast<unsigned>(request->scalar);
    if (std::printf("https://127.0.0.1:%u\n", port) < 0 || std::fflush(stdout) != 0)
        return;
    *reply = {PIPELANG_DEPENDENCY_SUCCESS_V1, 0, 0};
}
