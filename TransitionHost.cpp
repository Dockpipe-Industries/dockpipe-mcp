// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#include "LoopbackDispatch.hpp"
#include "Model.hpp"
#include "TlsTransport.hpp"

#include <pipelang/json/ReaderAdapter.hpp>

#include <chrono>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <thread>

namespace {

namespace models = dockpipe_mcp_routes::source::Dockpipe::Mcp::Http;
namespace json = dockpipe_mcp_routes::source::PipeLang::Json;
using JsonReader = pipelang::json::ReaderAdapter<json::JsonReader, json::JsonReadLimits, json::JsonNode, json::JsonKind>;

volatile std::sig_atomic_t stopping = 0;

void stop(int) {
    stopping = 1;
}

std::string credential(const char* name) {
    const auto* value = std::getenv(name);
    if (!value)
        throw std::invalid_argument(std::string("missing ") + name);
    return value;
}

int run(const models::HostOptions& options) {
    if (options.showVersion) {
        std::cout << "dockpipe-mcp " << DOCKPIPE_MCP_VERSION << '\n';
        return 0;
    }

    const auto caller = credential("DOCKPIPE_MCP_TOKEN");
    auto credentials = dockpipe::mcp_http::BearerCredentials(caller);
    auto dispatch = dockpipe::mcp_http::LoopbackDispatch(static_cast<std::uint16_t>(options.backendPort), caller);
    pipeserve::TlsConfiguration configuration;
    configuration.port = static_cast<std::uint16_t>(options.listenerPort);
    configuration.certificateFile = options.certificateFile;
    configuration.privateKeyFile = options.privateKeyFile;
    configuration.clientAuthorityFile = options.clientAuthorityFile;
    const auto transport = std::make_shared<pipeserve::TlsTransport>(configuration);
    const auto authority = configuration.address + ":" + std::to_string(transport->port());

    const auto application = std::make_shared<dockpipe::mcp_http::Application>(
        authority, std::move(credentials), std::move(dispatch));
    auto allowed = pipelang::model::List<std::string>::Empty();
    allowed.add(options.fingerprint);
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
}

pipelang::model::Result<models::HostOptions> readOptions(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--workflow-arguments") {
        const char* encoded = std::getenv("DOCKPIPE_ARGS_JSON");
        models::WorkflowArguments decoder(std::make_shared<JsonReader>());
        return decoder.DecodeOptions(pipelang::model::ByteBuffer::FromUtf8(encoded ? encoded : "[]"), {});
    }

    auto arguments = pipelang::model::List<std::string>::Empty();
    for (int index = 1; index < argc; ++index)
        arguments.add(argv[index]);
    return models::HostOptionsDecoder().Decode(arguments);
}

} // namespace

int main(int argc, char** argv) {
    try {
        const auto options = readOptions(argc, argv);
        if (options.is_success())
            return run(options.value());
        if (options.error() == "mcp.host.usage") {
            std::cerr << "usage: dockpipe-mcp SERVER_CERT SERVER_KEY CLIENT_CA CLIENT_FINGERPRINT DOCKPIPE_PORT [--port PORT]\n";
            return 2;
        }
        std::cerr << options.error() << '\n';
        return 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
