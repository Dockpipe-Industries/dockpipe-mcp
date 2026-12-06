// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace dockpipe::rest::v1 {

using Headers = std::vector<std::pair<std::string, std::string>>;

struct Response {
    long status = 0;
    std::string contentType;
    std::vector<std::uint8_t> body;
    Headers headers;
};

enum class TransferFailure {
    None,
    InvalidRequest,
    Unavailable,
    ResponseTooLarge,
    Cancelled,
};

struct Transfer {
    Response response;
    TransferFailure failure = TransferFailure::None;
};

struct CancellationProbe {
    bool (*isRequested)(const void*) noexcept = nullptr;
    const void* context = nullptr;
};

class Client {
public:
    // Construct the first client during single-threaded process startup.
    Client(std::uint16_t loopbackPort, std::string bearerToken);

    Transfer Call(std::string_view method, std::string_view resource, std::span<const std::uint8_t> body,
                  const Headers& headers = {}) const;
    Transfer Call(std::string_view method, std::string_view resource, std::span<const std::uint8_t> body,
                  const Headers& headers, CancellationProbe cancellation) const;

private:
    Transfer Send(std::string_view method, std::string_view target, std::span<const std::uint8_t> body,
                  const Headers& headers, CancellationProbe cancellation) const;

    std::string baseUrl_;
    std::string authorization_;
};

} // namespace dockpipe::rest::v1
