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

package_dir="$DOCKPIPE_MCP_BUILD_DIR/package"
set -- "$package_dir"/dockpipe-mcp-*.tar.gz
test "$#" -eq 1
test -f "$1"
archive=$1
(
    cd "$package_dir"
    sha256sum -- "${archive##*/}" | cmp - "${archive##*/}.sha256"
)
installed=$(mktemp -d "$RUNNER_TEMP/dockpipe-mcp-package.XXXXXX")
tar -xzf "$archive" -C "$installed"
set -- "$installed"/*/bin/dockpipe-mcp
test "$#" -eq 1
test -x "$1"
host=$1
{
    printf 'DOCKPIPE_MCP_RUNTIME_BIN=%s\n' "$runtime"
    printf 'DOCKPIPE_MCP_HOST_BIN=%s\n' "$host"
    printf 'DOCKPIPE_MCP_CONTRACT_DIR=%s/workflows/ci/core/assets/scripts\n' "$checkout"
    printf 'DOCKPIPE_MCP_REQUIRE_REST_ONLY_RUNTIME=1\n'
} >> "$GITHUB_ENV"
