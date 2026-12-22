// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#include <pipelang/native/dependency_v1.h>

#include <openssl/err.h>
#include <openssl/pem.h>

#include <cstdint>
#include <memory>

namespace {

int rejectPassword(char*, int, int, void*) {
    return 0;
}

bool matchesIdentity(const pipelang_dependency_request_v1& request) {
    constexpr int maximumPemBytes = 262144;
    if (!request.bytes || request.scalar <= 0 || request.scalar > maximumPemBytes)
        return false;

    const auto certificateSize = static_cast<std::uint64_t>(request.scalar);
    if (request.size <= certificateSize || request.size > certificateSize + maximumPemBytes)
        return false;

    using Input = std::unique_ptr<BIO, decltype(&BIO_free)>;
    Input chain(BIO_new_mem_buf(request.bytes, static_cast<int>(certificateSize)), BIO_free);
    Input key(BIO_new_mem_buf(request.bytes + certificateSize, static_cast<int>(request.size - certificateSize)), BIO_free);
    if (!chain || !key)
        return false;

    std::unique_ptr<X509, decltype(&X509_free)> leaf(
        PEM_read_bio_X509(chain.get(), nullptr, rejectPassword, nullptr), X509_free);
    std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> secret(
        PEM_read_bio_PrivateKey(key.get(), nullptr, rejectPassword, nullptr), EVP_PKEY_free);
    return leaf && secret && X509_check_private_key(leaf.get(), secret.get()) == 1;
}

} // namespace

// The scalar splits the exact in-memory listener identity into its chain and key.
PIPELANG_DEFINE_DEPENDENCY_V1(dockpipe_mcp_validate_identity) {
    if (!request || !reply || request->request_size != sizeof(*request) || request->reply_size != sizeof(*reply))
        return;

    *reply = {PIPELANG_DEPENDENCY_FAILURE_V1, 1, 0};
    if (request->cancelled && request->cancelled(request->cancellation_context)) {
        *reply = {PIPELANG_DEPENDENCY_CANCELLED_V1, 0, 0};
        return;
    }

    if (matchesIdentity(*request))
        *reply = {PIPELANG_DEPENDENCY_SUCCESS_V1, 0, 0};
    ERR_clear_error();
}
