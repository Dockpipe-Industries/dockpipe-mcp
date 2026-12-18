// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#include "BearerCredentials.hpp"

#include <openssl/crypto.h>
#include <openssl/sha.h>

#include <algorithm>
#include <stdexcept>
#include <string>

namespace dockpipe::mcp_http {
namespace {

constexpr std::string_view bearerPrefix = "Bearer ";

bool validToken(std::string_view token) {
    return token.size() >= 32 && token.size() <= 128 &&
           std::all_of(token.begin(), token.end(), [](unsigned char character) {
               return character > ' ' && character <= '~';
           });
}

} // namespace

BearerCredentials::BearerCredentials(std::string_view caller) {
    if (!validToken(caller))
        throw std::invalid_argument("DockPipe requires a bounded caller credential");

    caller_ = Hash(std::string(bearerPrefix) + std::string(caller));

}

BearerRole BearerCredentials::Authenticate(std::string_view authorization) const {
    if (!authorization.starts_with(bearerPrefix) || !validToken(authorization.substr(bearerPrefix.size())))
        return BearerRole::Invalid;

    const auto received = Hash(authorization);
    const bool caller = CRYPTO_memcmp(received.data(), caller_.data(), received.size()) == 0;
    if (caller)
        return BearerRole::Caller;
    return BearerRole::Invalid;
}

BearerCredentials::Digest BearerCredentials::Hash(std::string_view value) {
    Digest digest;
    static_assert(SHA256_DIGEST_LENGTH == digest.size());
    if (SHA256(reinterpret_cast<const unsigned char*>(value.data()), value.size(), digest.data()) == nullptr)
        throw std::runtime_error("DockPipe could not compute the bearer digest");
    return digest;
}

} // namespace dockpipe::mcp_http
