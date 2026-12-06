// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#include "HostEnvironment.hpp"

#include <array>
#include <cerrno>
#include <charconv>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

#include <fcntl.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {

volatile std::sig_atomic_t cancellationWriter = -1;

void requestShutdown(int) {
    const int savedError = errno;
    const char marker = 1;
    if (cancellationWriter >= 0) {
        ssize_t written;
        do {
            written = write(static_cast<int>(cancellationWriter), &marker, sizeof(marker));
        } while (written < 0 && errno == EINTR);
    }
    errno = savedError;
}

std::uint16_t parsePort(std::string_view input, std::string_view owner) {
    std::uint16_t port = 0;
    const auto parsed = std::from_chars(input.data(), input.data() + input.size(), port);
    if (port == 0 || parsed.ec != std::errc{} || parsed.ptr != input.data() + input.size())
        throw std::invalid_argument(std::string(owner) + " requires a TCP port between 1 and 65535");
    return port;
}

void publishSettings(int count, char** arguments) {
    const std::string_view fingerprint = arguments[4];
    if (fingerprint.size() != 64 || fingerprint.find_first_not_of("0123456789abcdef") != std::string_view::npos)
        throw std::invalid_argument("the allowed peer requires a lowercase SHA-256 certificate fingerprint");

    const auto runtimePort = std::to_string(parsePort(arguments[5], "the DockPipe backend"));
    std::string listenerPort = "0";
    if (count > 6) {
        if (count != 8 || std::string_view(arguments[6]) != "--port")
            throw std::invalid_argument("expected a single --port PORT option");
        listenerPort = std::to_string(parsePort(arguments[7], "the MCP listener"));
    }

    const std::array values{static_cast<const char*>(arguments[1]), static_cast<const char*>(arguments[2]),
        static_cast<const char*>(arguments[3]), static_cast<const char*>(arguments[4]),
        runtimePort.c_str(), listenerPort.c_str()};
    for (std::size_t index = 0; index < values.size(); ++index) {
        if (std::string_view(values[index]).size() > 4096)
            throw std::invalid_argument("the MCP host argument exceeds its size limit");
        if (setenv(dockpipe::mcp_http::hostEnvironment[index], values[index], 1) != 0)
            throw std::system_error(errno, std::generic_category(), "could not configure the MCP host");
    }
}

[[noreturn]] void launchWorker(const std::filesystem::path& executable, const std::string& cancellationArgument,
                              pid_t parent, int reader, int writer) {
    close(writer);
    if (prctl(PR_SET_PDEATHSIG, SIGKILL) != 0 || getppid() != parent || fcntl(reader, F_SETFD, 0) != 0)
        _exit(1);

    execl(executable.c_str(), executable.c_str(), cancellationArgument.c_str(), nullptr);
    constexpr std::string_view message = "could not start the installed PipeLang MCP host\n";
    [[maybe_unused]] const auto written = write(STDERR_FILENO, message.data(), message.size());
    _exit(1);
}

int supervise(const std::filesystem::path& executable) {
    std::array<int, 2> cancellationPipe{-1, -1};
    if (pipe2(cancellationPipe.data(), O_CLOEXEC | O_NONBLOCK) != 0)
        throw std::system_error(errno, std::generic_category(), "could not create the MCP cancellation pipe");

    auto [reader, writer] = cancellationPipe;
    if (reader < 3) {
        const int duplicate = fcntl(reader, F_DUPFD_CLOEXEC, 3);
        if (duplicate < 0)
            throw std::system_error(errno, std::generic_category(), "could not reserve the MCP cancellation descriptor");
        close(reader);
        reader = duplicate;
    }
    const auto cancellationArgument = "--cancel-body-on-readable-fd=" + std::to_string(reader);
    cancellationWriter = static_cast<std::sig_atomic_t>(writer);

    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGINT);
    sigaddset(&signals, SIGTERM);
    if (sigprocmask(SIG_BLOCK, &signals, nullptr) != 0)
        throw std::system_error(errno, std::generic_category(), "could not block MCP shutdown signals");

    struct sigaction action{};
    action.sa_handler = requestShutdown;
    action.sa_mask = signals;
    if (sigaction(SIGINT, &action, nullptr) != 0 || sigaction(SIGTERM, &action, nullptr) != 0)
        throw std::system_error(errno, std::generic_category(), "could not install MCP shutdown handlers");

    const auto parent = getpid();
    const auto child = fork();
    if (child == 0)
        launchWorker(executable, cancellationArgument, parent, reader, writer);
    if (child < 0)
        throw std::system_error(errno, std::generic_category(), "could not fork the MCP host");

    if (sigprocmask(SIG_UNBLOCK, &signals, nullptr) != 0)
        throw std::system_error(errno, std::generic_category(), "could not unblock MCP shutdown signals");

    int status = 0;
    pid_t terminated;
    do {
        terminated = waitpid(child, &status, 0);
    } while (terminated < 0 && errno == EINTR);
    if (terminated < 0)
        throw std::system_error(errno, std::generic_category(), "could not reap the MCP host");

    cancellationWriter = -1;
    close(writer);
    close(reader);
    if (WIFEXITED(status))
        return WEXITSTATUS(status);
    return WIFSIGNALED(status) ? 128 + WTERMSIG(status) : 1;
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
        publishSettings(argc, argv);
        auto executable = std::filesystem::read_symlink("/proc/self/exe").parent_path() / "dockpipe-mcp-native";
        return supervise(executable);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
