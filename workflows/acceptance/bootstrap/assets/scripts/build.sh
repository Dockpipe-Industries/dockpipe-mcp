#!/bin/sh
set -eu

: "${DOCKPIPE_BIN:?Select the pinned DockPipe workflow runner}"
: "${DOCKPIPE_MCP_BUILD_DIR:?Select the qualified standalone host build}"
: "${RUNNER_TEMP:?Select the CI work directory}"
: "${GITHUB_ENV:?Select the CI environment output file}"

checkout="$PWD/.ci-dockpipe"
runtime="$RUNNER_TEMP/dockpipe-mcp-rest-runtime"
runtime_pin=$(sed -n 's/^DOCKPIPE_RUNTIME=//p' tooling/native-source.lock)
test "$(git -C "$checkout" rev-parse HEAD)" = "$runtime_pin"

(
    unset DOCKPIPE_REPO_ROOT DOCKPIPE_WORKDIR DOCKPIPE_SOURCE_ROOT
    cd "$checkout"
    "$DOCKPIPE_BIN" --workdir "$checkout" --workflow-file "$checkout/workflows/build/cli/config.yml" -- --output "$runtime"
)
test -x "$runtime"
{
    printf 'DOCKPIPE_MCP_RUNTIME_BIN=%s\n' "$runtime"
    printf 'DOCKPIPE_MCP_HOST_BIN=%s/dockpipe-mcp\n' "$DOCKPIPE_MCP_BUILD_DIR"
    printf 'DOCKPIPE_MCP_CONTRACT_DIR=%s/workflows/ci/core/assets/scripts\n' "$checkout"
    printf 'DOCKPIPE_MCP_REQUIRE_REST_ONLY_RUNTIME=1\n'
} >> "$GITHUB_ENV"
