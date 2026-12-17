// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#include "HostEnvironment.hpp"

#include <array>
#include <cerrno>
#include "HostOptions.hpp"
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

void publishSettings(const dockpipe::mcp_http::models::HostOptions& options) {
    const std::array values{options.certificateFile, options.privateKeyFile, options.clientAuthorityFile,
        options.fingerprint, std::to_string(options.backendPort), std::to_string(options.listenerPort)};
    for (std::size_t index = 0; index < values.size(); ++index) {
        if (std::string_view(values[index]).size() > 4096)
            throw std::invalid_argument("the MCP host argument exceeds its size limit");
        if (setenv(dockpipe::mcp_http::hostEnvironment[index], values[index].c_str(), 1) != 0)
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
    try {
        const auto options = dockpipe::mcp_http::readOptions(argc, argv);
        if (!options.is_success()) {
            std::cerr << options.error() << '\n';
            return options.error() == "mcp.host.usage" ? 2 : 1;
        }
        if (options.value().showVersion) {
            std::cout << "dockpipe-mcp " << DOCKPIPE_MCP_VERSION << '\n';
            return 0;
        }

        publishSettings(options.value());
        auto executable = std::filesystem::read_symlink("/proc/self/exe").parent_path() / "dockpipe-mcp-native";
        return supervise(executable);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
