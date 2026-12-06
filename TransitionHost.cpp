// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#include "LegacyPipeServeApplication.hpp"
#include "LoopbackDispatch.hpp"
#include "TlsTransport.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <thread>

namespace {

volatile std::sig_atomic_t stopping = 0;

void stop(int) {
    stopping = 1;
}

std::uint16_t parsePort(std::string_view input, std::string_view owner) {
    std::uint16_t port = 0;
    const auto parsed = std::from_chars(input.data(), input.data() + input.size(), port);
    if (port == 0 || parsed.ec != std::errc{} || parsed.ptr != input.data() + input.size())
        throw std::invalid_argument(std::string(owner) + " requires a TCP port between 1 and 65535");
    return port;
}

std::string credential(const char* name) {
    const auto* value = std::getenv(name);
    if (!value)
        throw std::invalid_argument(std::string("missing ") + name);
    return value;
}

} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--version") {
        std::cout << "dockpipe-mcp " << DOCKPIPE_MCP_VERSION << '\n';
        return 0;
    }

    if (argc < 6) {
        std::cerr << "usage: dockpipe-mcp SERVER_CERT SERVER_KEY CLIENT_CA CLIENT_FINGERPRINT DOCKPIPE_PORT [--port PORT]\n";
        return 2;
    }

    try {
        std::uint16_t listenerPort = 0;
        for (int index = 6; index < argc; ++index) {
            const std::string_view option = argv[index];
            if (option != "--port" || listenerPort != 0 || index + 1 == argc)
                throw std::invalid_argument("expected a single --port PORT option");
            listenerPort = parsePort(argv[++index], "the MCP listener");
        }
        const std::string fingerprint = argv[4];
        if (fingerprint.size() != 64 || !std::all_of(fingerprint.begin(), fingerprint.end(), [](char character) {
                return (character >= '0' && character <= '9') || (character >= 'a' && character <= 'f');
            }))
            throw std::invalid_argument("the allowed peer requires a lowercase SHA-256 certificate fingerprint");

        const auto caller = credential("DOCKPIPE_MCP_TOKEN");
        auto credentials = dockpipe::mcp_http::BearerCredentials(caller);
        const auto port = parsePort(argv[5], "the DockPipe backend");

        auto dispatch = dockpipe::mcp_http::LoopbackDispatch(port, caller);
        pipeserve::TlsConfiguration configuration;
        configuration.port = listenerPort;
        configuration.certificateFile = argv[1];
        configuration.privateKeyFile = argv[2];
        configuration.clientAuthorityFile = argv[3];
        const auto transport = std::make_shared<pipeserve::TlsTransport>(configuration);
        const auto authority = configuration.address + ":" + std::to_string(transport->port());

        auto handler = dockpipe::mcp_http::Application(authority, std::move(credentials), std::move(dispatch));
        const auto application = std::make_shared<dockpipe::mcp_http::LegacyPipeServeApplication>(std::move(handler));
        auto allowed = pipelang::model::List<std::string>::Empty();
        allowed.add(fingerprint);
        pipeserve::Server server(transport, application, allowed);
        std::signal(SIGINT, stop);
        std::signal(SIGTERM, stop);
        std::cout << "https://" << authority << std::endl;

        while (!stopping) {
            pipelang::model::CancellationSource cancellation;
            auto task = server.ProcessNext(cancellation.token());
            while (!task.completed()) {
                if (stopping)
                    cancellation.cancel();
                server.poll();
                if (!task.completed())
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
