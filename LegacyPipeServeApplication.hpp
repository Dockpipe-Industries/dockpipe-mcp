// Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "Application.hpp"
#include "PipeServe.hpp"

#include <utility>

namespace dockpipe::mcp_http {

class LegacyPipeServeApplication final : public pipeserve::IHttpApplication {
public:
    explicit LegacyPipeServeApplication(Application application) : application_(std::move(application)) {}

    pipelang::model::Result<pipeserve::HttpResponse> Handle(pipeserve::HttpRequest request) override {
        using Result = pipelang::model::Result<pipeserve::HttpResponse>;
        auto response = application_.Handle({
            std::move(request.method),
            std::move(request.path),
            std::move(request.body),
            std::move(request.peerFingerprint),
            std::move(request.headers),
        });
        if (response.is_cancelled())
            return Result::Cancelled(response.error());
        if (!response.is_success())
            return Result::Failure(response.error());

        auto& value = response.value();
        return Result::Success({
            value.status,
            std::move(value.contentType),
            std::move(value.body),
            std::move(value.headers),
        });
    }

private:
    Application application_;
};

} // namespace dockpipe::mcp_http
