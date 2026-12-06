// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#include <dockpipe/rest/Client.hpp>

#include <iostream>
#include <stdexcept>
#include <string_view>

int main() {
    using dockpipe::rest::v1::Client;
    using dockpipe::rest::v1::TransferFailure;

    const Client client(1, "fixture-token");
    const auto rejected = [&](std::string_view method, std::string_view path) {
        return client.Call(method, path, {}).failure == TransferFailure::InvalidRequest;
    };
    if (!rejected("GET", "/mcp") || !rejected("TRACE", "/api/v1/runs") ||
        !rejected("GET", "/api/v1/runs\r\n")) {
        std::cerr << "The REST SDK accepted an invalid request\n";
        return 1;
    }

    const bool stopped = true;
    const auto cancelled = client.Call("GET", "/api/v1/runs", {}, {}, {
        [](const void* context) noexcept { return *static_cast<const bool*>(context); },
        &stopped,
    });
    if (cancelled.failure != TransferFailure::Cancelled) {
        std::cerr << "The REST SDK admitted a cancelled request\n";
        return 1;
    }

    try {
        const Client invalid(1, "token\r\nAuthorization: injected");
    } catch (const std::invalid_argument&) {
        return 0;
    }

    std::cerr << "The REST SDK accepted an invalid bearer credential\n";
    return 1;
}
