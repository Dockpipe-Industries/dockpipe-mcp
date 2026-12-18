#!/bin/sh
set -eu

: "${DOCKPIPE_BIN:?Select the pinned DockPipe executable}"
: "${RUNNER_TEMP:?Select the CI work directory}"
: "${GITHUB_ENV:?Select the CI environment output file}"
root=$PWD

run_dependency_workflow() (
    dependency_root=$1
    unset DOCKPIPE_REPO_ROOT DOCKPIPE_WORKDIR DOCKPIPE_SOURCE_ROOT
    cd "$dependency_root"
    "$DOCKPIPE_BIN" --workdir "$dependency_root" --workflow-file "$dependency_root/workflows/build/config.yml"
)

read_pin() {
    sed -n "s/^$1=//p" tooling/native-source.lock
}
test "$(git -C .ci-pipelang rev-parse HEAD)" = "$(read_pin PIPELANG)"
test "$(git -C .ci-pipeserve rev-parse HEAD)" = "$(read_pin PIPESERVE)"

proof=${PIPELANG_SHARED_SDK_PROOF:-$RUNNER_TEMP/pipelang-native}
case "${PIPELANG_DEV_SDK_MODE:-prebuilt}" in
    prebuilt)
        sh "$root/workflows/ci/dependencies/assets/scripts/restore-sdk.sh" "$proof"
        ;;
    source)
        test -z "${PIPELANG_SHARED_SDK_PROOF:-}"
        export PIPELANG_NATIVE_TOOLCHAIN_PROOF="$proof"
        run_dependency_workflow "$root/.ci-pipelang"
        ;;
    *) echo 'Choose source or prebuilt for the PipeLang SDK' >&2; exit 1 ;;
esac

sdk="$proof/sdk"
export PIPE_SERVE_SDK_PREFIX="$sdk"
export PIPE_SERVE_SDK_HASH_FILE="$RUNNER_TEMP/pipelang-sdk.sha256"
(
    cd "$sdk"
    sha256sum share/pipelang-model/sdk-manifest.json bin/pipelang-modelc bin/pipelang-contained
) > "$PIPE_SERVE_SDK_HASH_FILE"
PIPE_SERVE_SDK_MANIFEST_SHA256=$(awk 'NR == 1 { print $1 }' "$PIPE_SERVE_SDK_HASH_FILE")
export PIPE_SERVE_SDK_MANIFEST_SHA256

triplet=$(c++ -print-multiarch)
export PIPE_SERVE_TLS_BACKEND=OpenSSL
export PIPE_SERVE_OPENSSL_INCLUDE=/usr/include
export PIPE_SERVE_OPENSSL_ARCH_INCLUDE="/usr/include/$triplet"
export PIPE_SERVE_OPENSSL_SSL_LIBRARY="/usr/lib/$triplet/libssl.so"
export PIPE_SERVE_OPENSSL_CRYPTO_LIBRARY="/usr/lib/$triplet/libcrypto.so"
export PIPE_SERVE_PROOF="$RUNNER_TEMP/pipeserve-native"
run_dependency_workflow "$root/.ci-pipeserve"

pipeserve_prefix="$PIPE_SERVE_PROOF/install"
pipe_serve_config=$(find "$pipeserve_prefix" -name PipeServeConfig.cmake -print)
test -f "$pipe_serve_config"
{
    printf 'PIPELANG_SDK_PREFIX=%s\n' "$sdk"
    printf 'PIPELANG_SDK_MANIFEST_SHA256=%s\n' "$PIPE_SERVE_SDK_MANIFEST_SHA256"
    printf 'PIPESERVE_PREFIX=%s\n' "$pipeserve_prefix"
    printf 'DOCKPIPE_MCP_BUILD_DIR=%s\n' "$RUNNER_TEMP/dockpipe-mcp-build"
} >> "$GITHUB_ENV"
