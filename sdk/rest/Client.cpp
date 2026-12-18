// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#include <dockpipe/rest/Client.hpp>

#include <curl/curl.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <memory>
#include <stdexcept>

namespace dockpipe::rest::v1 {
namespace {

class CurlRuntime {
public:
    CurlRuntime() {
        const auto* version = curl_version_info(CURLVERSION_NOW);
        if (!version || (version->features & CURL_VERSION_THREADSAFE) == 0)
            throw std::runtime_error("the DockPipe REST client requires thread-safe libcurl");
        if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK)
            throw std::runtime_error("could not initialize the DockPipe REST client");
    }

    ~CurlRuntime() {
        curl_global_cleanup();
    }

    CurlRuntime(const CurlRuntime&) = delete;
    CurlRuntime& operator=(const CurlRuntime&) = delete;
};

constexpr std::size_t responseLimit = 64 * 1024;
constexpr std::size_t discoveryResponseLimit = 256 * 1024;
constexpr std::size_t responseHeaderLimit = 8 * 1024;

struct Reply {
    Response response;
    std::size_t headerBytes = 0;
    bool oversized = false;
    std::size_t bodyLimit = responseLimit;
};

Transfer unavailable(bool oversized = false) {
    return {{}, oversized ? TransferFailure::ResponseTooLarge : TransferFailure::Unavailable};
}

bool headerIs(std::string_view line, std::string_view key) {
    if (line.size() <= key.size() || line[key.size()] != ':')
        return false;
    for (std::size_t index = 0; index < key.size(); ++index) {
        if (std::tolower(static_cast<unsigned char>(line[index])) != key[index])
            return false;
    }
    return true;
}

std::string fieldValue(std::string_view line, std::size_t offset) {
    line.remove_prefix(offset + 1);
    const auto first = line.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos)
        return {};
    const auto last = line.find_last_not_of(" \t\r\n");
    return std::string(line.substr(first, last - first + 1));
}

std::size_t receiveHeader(char* data, std::size_t size, std::size_t count, void* state) noexcept {
    auto& reply = *static_cast<Reply*>(state);
    if (size != 1 || count > responseHeaderLimit - reply.headerBytes) {
        reply.oversized = true;
        return 0;
    }
    reply.headerBytes += count;
    try {
        const std::string_view line(data, count);
        if (line.starts_with("HTTP/")) {
            reply.response.headers.clear();
        } else {
            constexpr std::array names{"www-authenticate", "allow"};
            for (std::string_view name : names) {
                if (headerIs(line, name))
                    reply.response.headers.emplace_back(name, fieldValue(line, name.size()));
            }
        }
        return count;
    } catch (...) {
        return 0;
    }
}

std::size_t receiveBody(char* data, std::size_t size, std::size_t count, void* state) noexcept {
    auto& reply = *static_cast<Reply*>(state);
    if (size != 1 || count > reply.bodyLimit - reply.response.body.size()) {
        reply.oversized = true;
        return 0;
    }
    try {
        const auto* first = reinterpret_cast<const std::uint8_t*>(data);
        reply.response.body.insert(reply.response.body.end(), first, first + count);
        return count;
    } catch (...) {
        return 0;
    }
}

using CurlHeaders = std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)>;

bool appendHeader(CurlHeaders& headers, const std::string& field) {
    auto* list = curl_slist_append(headers.get(), field.c_str());
    if (!list)
        return false;
    headers.release();
    headers.reset(list);
    return true;
}

int checkCancellation(void* context, curl_off_t, curl_off_t, curl_off_t, curl_off_t) noexcept {
    const auto& cancellation = *static_cast<CancellationProbe*>(context);
    return cancellation.isRequested(cancellation.context) ? 1 : 0;
}

} // namespace

Client::Client(std::uint16_t loopbackPort, std::string bearerToken)
    : baseUrl_("http://127.0.0.1:" + std::to_string(loopbackPort)),
      authorization_("Authorization: Bearer " + bearerToken) {
    if (loopbackPort == 0 || bearerToken.empty() || bearerToken.find_first_of("\r\n") != std::string::npos)
        throw std::invalid_argument("a local DockPipe port and bearer token are required");
    static const CurlRuntime runtime;
}

Transfer Client::Call(std::string_view method, std::string_view resource, std::span<const std::uint8_t> body,
                      const Headers& headers) const {
    return Call(method, resource, body, headers, {});
}

Transfer Client::Call(std::string_view method, std::string_view resource, std::span<const std::uint8_t> body,
                      const Headers& headers, CancellationProbe cancellation) const {
    if (!resource.starts_with("/api/v1/"))
        return {{}, TransferFailure::InvalidRequest};
    return Send(method, resource, body, headers, cancellation);
}

Transfer Client::Send(std::string_view method, std::string_view target, std::span<const std::uint8_t> bytes,
                      const Headers& requestHeaders, CancellationProbe cancellation) const {
    if ((method != "POST" && method != "GET" && method != "HEAD" && method != "DELETE") ||
        target.find_first_of("\r\n ") != std::string_view::npos ||
        target.find('\0') != std::string_view::npos)
        return {{}, TransferFailure::InvalidRequest};
    if (cancellation.isRequested && cancellation.isRequested(cancellation.context))
        return {{}, TransferFailure::Cancelled};
    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> transfer(curl_easy_init(), curl_easy_cleanup);
    if (!transfer)
        return unavailable();
    CurlHeaders headers(nullptr, curl_slist_free_all);
    if (!appendHeader(headers, authorization_))
        return unavailable();
    for (const auto& [field, value] : requestHeaders) {
        const std::string_view allowed[] = {"accept", "content-type"};
        if (std::find(std::begin(allowed), std::end(allowed), field) == std::end(allowed) ||
            value.find_first_of("\r\n") != std::string::npos)
            return {{}, TransferFailure::InvalidRequest};
        if (!appendHeader(headers, field + ": " + value))
            return unavailable();
    }

    Reply reply;
    if (method == "GET" && target == "/api/v1/capabilities")
        reply.bodyLimit = discoveryResponseLimit;
    // Optional loopback probes share the listener with run control. Give
    // them a separate deadline from potentially long-running operations.
    const bool optionalProbe = method == "HEAD" &&
        (target == "/api/v1/cli/commands" || target == "/api/v1/environment-applies");
    const long timeoutMilliseconds = optionalProbe ? 100L : 7000L;

    const std::string requestTarget(target);
    const std::string requestMethod(method);
    auto* handle = transfer.get();
    if (curl_easy_setopt(handle, CURLOPT_URL, baseUrl_.c_str()) != CURLE_OK ||
        curl_easy_setopt(handle, CURLOPT_REQUEST_TARGET, requestTarget.c_str()) != CURLE_OK ||
        curl_easy_setopt(handle, CURLOPT_CUSTOMREQUEST, requestMethod.c_str()) != CURLE_OK ||
        curl_easy_setopt(handle, CURLOPT_HTTPHEADER, headers.get()) != CURLE_OK ||
        curl_easy_setopt(handle, CURLOPT_PROXY, "") != CURLE_OK ||
        curl_easy_setopt(handle, CURLOPT_FOLLOWLOCATION, 0L) != CURLE_OK ||
        curl_easy_setopt(handle, CURLOPT_CONNECTTIMEOUT_MS, 1500L) != CURLE_OK ||
        curl_easy_setopt(handle, CURLOPT_TIMEOUT_MS, timeoutMilliseconds) != CURLE_OK ||
        curl_easy_setopt(handle, CURLOPT_NOSIGNAL, 1L) != CURLE_OK ||
        curl_easy_setopt(handle, CURLOPT_WRITEFUNCTION, receiveBody) != CURLE_OK ||
        curl_easy_setopt(handle, CURLOPT_WRITEDATA, &reply) != CURLE_OK ||
        curl_easy_setopt(handle, CURLOPT_HEADERFUNCTION, receiveHeader) != CURLE_OK ||
        curl_easy_setopt(handle, CURLOPT_HEADERDATA, &reply) != CURLE_OK)
        return unavailable();
    if (cancellation.isRequested &&
        (curl_easy_setopt(handle, CURLOPT_NOPROGRESS, 0L) != CURLE_OK ||
         curl_easy_setopt(handle, CURLOPT_XFERINFOFUNCTION, checkCancellation) != CURLE_OK ||
         curl_easy_setopt(handle, CURLOPT_XFERINFODATA, &cancellation) != CURLE_OK))
        return unavailable();

    if (method == "HEAD") {
        if (curl_easy_setopt(handle, CURLOPT_NOBODY, 1L) != CURLE_OK)
            return unavailable();
    } else if (method == "POST" || !bytes.empty()) {
        const char* content = bytes.empty() ? "" : reinterpret_cast<const char*>(bytes.data());
        if (curl_easy_setopt(handle, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(bytes.size())) != CURLE_OK ||
            curl_easy_setopt(handle, CURLOPT_POSTFIELDS, content) != CURLE_OK)
            return unavailable();
    }

    long status = 0;
    char* contentType = nullptr;
    const auto transferResult = curl_easy_perform(handle);
    if (transferResult == CURLE_ABORTED_BY_CALLBACK && cancellation.isRequested)
        return {{}, TransferFailure::Cancelled};
    if (transferResult != CURLE_OK ||
        curl_easy_getinfo(handle, CURLINFO_RESPONSE_CODE, &status) != CURLE_OK ||
        curl_easy_getinfo(handle, CURLINFO_CONTENT_TYPE, &contentType) != CURLE_OK ||
        status < 200 || status > 599)
        return unavailable(reply.oversized);

    reply.response.status = status;
    reply.response.contentType = contentType ? contentType : "application/octet-stream";
    return {std::move(reply.response), TransferFailure::None};
}

} // namespace dockpipe::rest::v1
