#!/bin/sh
set -eu

: "${DOCKPIPE_BIN:?Select the pinned DockPipe executable}"
: "${RUNNER_TEMP:?Select the replay build directory}"
: "${GITHUB_ENV:?Select the CI environment output file}"

root=$PWD
pipelang="$root/.ci-replay-pipelang"
pipeserve="$root/.ci-replay-pipeserve"
fixtures="$root/workflows/acceptance"
work=$(mktemp -d "$RUNNER_TEMP/mcp-replay.XXXXXXXX")
bundle="$work/bundle"
mkdir "$bundle"

digest() {
    sha256sum "$1" | cut -d ' ' -f 1
}

pin() {
    sed -n "s/^$1=//p" "$root/tooling/native-source.lock"
}

test "$(git -C "$pipelang" rev-parse HEAD)" = "$(pin REPLAY_PIPELANG)"
test "$(git -C "$pipeserve" rev-parse HEAD)" = "$(pin REPLAY_PIPESERVE)"

export PIPELANG_NATIVE_TOOLCHAIN_PROOF="$work/pipelang"
(
    unset DOCKPIPE_REPO_ROOT DOCKPIPE_WORKDIR DOCKPIPE_SOURCE_ROOT
    cd "$pipelang"
    "$DOCKPIPE_BIN" --workdir "$pipelang" --workflow-file "$pipelang/workflows/build/config.yml"
)

sdk="$PIPELANG_NATIVE_TOOLCHAIN_PROOF/sdk"
sdk_manifest="$sdk/share/pipelang-model/sdk-manifest.json"
sdk_pin=$(digest "$sdk_manifest")
link="$work/link"
llc=$(command -v llc)
native_application="$sdk/share/pipelang-model/native-application"
bash "$pipelang/workflows/native.debug/assets/scripts/stage-runtime-sdk.sh" \
    "$native_application/pipelang-objectc" "$native_application/libpipelang_native_app_runtime.a" \
    "$link" "$PIPELANG_NATIVE_TOOLCHAIN_PROOF/build/native-app-runtime-compiler" "$sdk/bin/pipelang-sdk-tool"
link_pin=$(cat "$link/link-sdk.sha256")

export PIPELANG_TLS_OPENSSL_ARCHIVE="$work/openssl-3.5.10.tar.gz"
curl --fail --show-error --silent --location --retry 3 \
    https://github.com/openssl/openssl/releases/download/openssl-3.5.10/openssl-3.5.10.tar.gz \
    --output "$PIPELANG_TLS_OPENSSL_ARCHIVE"
export PIPELANG_TLS_NATIVE_RUNNER="$sdk/bin/pipelang-contained"
export PIPELANG_TLS_RUNNER_SHA256="$(digest "$PIPELANG_TLS_NATIVE_RUNNER")"
export PIPELANG_TLS_PROVIDER_PROOF="$work/openssl"
(
    cd "$pipelang"
    bash workflows/tls.stream/assets/scripts/static-provider.sh
)
export PIPELANG_TLS_OPENSSL_ROOT="$PIPELANG_TLS_PROVIDER_PROOF/install"
export PIPELANG_TLS_OPENSSL_SSL_SHA256="$(digest "$PIPELANG_TLS_OPENSSL_ROOT/lib/libssl.a")"
export PIPELANG_TLS_OPENSSL_CRYPTO_SHA256="$(digest "$PIPELANG_TLS_OPENSSL_ROOT/lib/libcrypto.a")"
export PIPELANG_TLS_SDK_PREFIX="$sdk"
export PIPELANG_TLS_SDK_SHA256="$sdk_pin"
export PIPELANG_TLS_LLC="$llc"
export PIPELANG_TLS_STREAM_PROOF="$work/tls"
(
    cd "$pipelang"
    bash workflows/tls.stream/assets/scripts/handoff.sh
)
provider="$PIPELANG_TLS_STREAM_PROOF/provider"
cp "$PIPELANG_TLS_STREAM_PROOF/openssl-native.json" "$provider/native.json"
provider_pin=$(digest "$provider/native.json")

jq -n --arg pin "$sdk_pin" '{
    protocol: "pipelang.source-library-references.v1",
    libraries: (["PipeLang.Native", "PipeLang.Processes", "PipeLang.Json"] |
        map({sdk_library: ., sdk_manifest_sha256: $pin}))
}' > "$work/driver-libraries.json"
driver="$bundle/native-build"
cp -R "$pipeserve/tooling/native-build" "$work/driver"
cp "$fixtures/replay-build/src/"*.pipe "$work/driver/src/"
timeout --kill-after=5s 150s "$sdk/bin/pipelang" build --project-root "$work/driver" \
    --project-entry McpReplayEntry.pipe --source-libraries "$work/driver-libraries.json" \
    --sdk-prefix "$sdk" --sdk-manifest "$sdk_manifest" --sdk-manifest-sha256 "$sdk_pin" \
    --link-sdk "$link" --link-sdk-sha256 "$link_pin" --llc "$llc" --linker /usr/bin/ld \
    --target linux-x64 --profile release --entry PipeServe.Build.McpReplayEntry.Run --output "$driver"

printf '%s\n' rustls-inputs "$pipelang" "$(pin REPLAY_PIPELANG)" "$(command -v rustup)" \
    https://github.com/rustls/rustls-ffi/releases/download/v0.15.7/rustls-ffi-x86_64-linux-gnu.zip \
    "$work/provider-inputs" > "$work/crypto-provider.conf"
timeout --kill-after=5s 900s "$driver" config "$work/crypto-provider.conf"
(
    cd "$work/provider-inputs"
    sha256sum --check --strict checksums.sha256
)
crypto_provider="$work/provider-inputs/crypto"
crypto_archive_pin=$(digest "$crypto_provider/lib/libpipelang_crypto.a")
crypto_lock_pin=$(digest "$crypto_provider/Cargo.lock")
receipt="$work/crypto-receipt.json"
jq -n --arg artifact "$crypto_archive_pin" --arg lock "$crypto_lock_pin" \
    '{target: "x86_64-unknown-linux-gnu", artifact_sha256: $artifact, lock_sha256: $lock}' > "$receipt"
crypto="$work/crypto"
cmake -S "$pipelang/modules/crypto-stream" -B "$work/crypto-build" \
    -DCMAKE_PREFIX_PATH="$sdk" -DCMAKE_INSTALL_PREFIX="$crypto" \
    -DCMAKE_BUILD_TYPE=Release -DPIPELANG_CRYPTO_WITH_NATIVE_BINDING=ON \
    -DPIPELANG_CORE_MANIFEST_SHA256="$sdk_pin" -DPIPELANG_CRYPTO_PROVIDER_PREFIX="$crypto_provider" \
    -DPIPELANG_CRYPTO_PROVIDER_LIBRARY_SHA256="$crypto_archive_pin" \
    -DPIPELANG_CRYPTO_PROVIDER_HEADER_SHA256="$(digest "$crypto_provider/include/pipelang_crypto_stream.h")" \
    -DPIPELANG_CRYPTO_PROVIDER_LOCK_SHA256="$crypto_lock_pin" \
    -DPIPELANG_CRYPTO_PROVIDER_RECEIPT="$receipt" -DPIPELANG_CRYPTO_PROVIDER_RECEIPT_SHA256="$(digest "$receipt")"
cmake --build "$work/crypto-build" --parallel 2
cmake --install "$work/crypto-build"
crypto_manifest="$crypto/share/pipelang-crypto-stream/sdk-manifest.json"
"$sdk/bin/pipelang-sdk-tool" verify --prefix "$crypto" --manifest "$crypto_manifest" \
    --sha256 "$(digest "$crypto_manifest")"
crypto_library="$crypto/share/pipelang-crypto-stream/standalone"
crypto_dependencies="$crypto/lib/pipelang-crypto-native.json"

# The shared PipeServe driver consumes the native-client source and package.
# Stage only the MCP-owned test projects beside those pinned inputs.
project="$work/project"
mkdir -p "$project/src" "$project/native-client" "$project/tests"
cp -R "$pipeserve/src/Client" "$project/src/Client"
cp -R "$pipeserve/native-client/src" "$project/native-client/src"
for fixture in native-http-client native-mcp-fixture native-mcp-replay; do
    cp -R "$fixtures/$fixture" "$project/tests/$fixture"
done
cp "$fixtures/replay-build/assets/compiler-budget.json" "$project/tests/mcp-compiler-budget.json"
cp "$pipeserve/LICENSE" "$project/LICENSE"

write_config() {
    operation=$1 repository=$2 output=$3
    shift 3
    printf '%s\n' "$operation" "$repository" "$sdk" "$sdk_pin" "$link" "$link_pin" "$llc" /usr/bin/ld \
        /usr/bin/openssl OpenSSL "$provider" "$provider_pin" "$output" "$@"
}

write_config install "$pipeserve" "$work/client" > "$work/client.conf"
timeout --kill-after=5s 420s "$driver" config "$work/client.conf"
write_config mcp-build "$project" "$bundle/fixtures" "$work/client" "$crypto_library" \
    "$(digest "$crypto_library/library.json")" "$crypto_dependencies" "$(digest "$crypto_dependencies")" \
    > "$work/replay.conf"
timeout --kill-after=5s 240s "$driver" config "$work/replay.conf"
(
    cd "$bundle"
    sha256sum native-build fixtures/McpFixture fixtures/McpReplay fixtures/CatalogPeer \
        fixtures/BrowserPeer fixtures/FixtureRegistry fixtures/FixtureCli > manifest.sha256
)
{
    printf 'DOCKPIPE_MCP_REPLAY_BUNDLE=%s\n' "$bundle"
    printf 'DOCKPIPE_MCP_REPLAY_MANIFEST_SHA256=%s\n' "$(digest "$bundle/manifest.sha256")"
} >> "$GITHUB_ENV"
