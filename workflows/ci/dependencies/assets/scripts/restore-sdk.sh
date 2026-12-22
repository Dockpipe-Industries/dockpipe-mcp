#!/bin/sh
# Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
set -eu

proof=$1
case "$proof" in
    /*) ;;
    *) echo 'Select an absolute SDK proof directory' >&2; exit 1 ;;
esac
lock=$(CDPATH='' cd -- "$(dirname -- "$0")/../../../../.." && pwd)/tooling/native-source.lock
revision=$(sed -n 's/^PIPELANG=//p' "$lock")
release_hash=$(sed -n 's/^PIPELANG_SDK_RELEASE_SHA256=//p' "$lock")
printf '%s\n' "$revision" | grep -Ex '[0-9a-f]{40}' >/dev/null
printf '%s\n' "$release_hash" | grep -Ex '[0-9a-f]{64}' >/dev/null

case "$(uname -s):$(uname -m)" in
    Linux:x86_64) platform=linux-x64 ;;
    Linux:aarch64) platform=linux-arm64 ;;
    *) echo 'The pinned dev SDK supports Linux x64 and ARM64' >&2; exit 1 ;;
esac
stage_asset() {
    filename=$1
    case "${PIPELANG_SDK_RELEASE_DIR:-}" in
        "")
            release_url="https://github.com/Dockpipe-Industries/pipelang/releases/download/sdk-dev-$revision"
            curl --fail --silent --show-error --location --max-time 120 --retry 2 \
                "$release_url/$filename" --output "$scratch/$filename"
            ;;
        /*) cp "$PIPELANG_SDK_RELEASE_DIR/$filename" "$scratch/$filename" ;;
        *) echo 'Select an absolute SDK release directory' >&2; exit 1 ;;
    esac
}

verify_checksum() {
    printf '%s\n' "$1" | grep -Ex '[0-9a-f]{64}' >/dev/null
    printf '%s  %s\n' "$1" "$2" | sha256sum --check --status
}
verify_release() {
    manifest="$1/sdk-release.json"
    verify_checksum "$release_hash" "$manifest"
    jq -e --arg revision "$revision" \
        '.schema == "pipelang.dev-sdk.v1" and .source_commit == $revision' "$manifest" >/dev/null
}
verify_install() {
    verify_release "$1"
    sdk="$1/sdk"
    digest=$(jq -er --arg platform "$platform" '.sdk[$platform].manifest_sha256' "$manifest")
    sdk_manifest="$sdk/share/pipelang-model/sdk-manifest.json"
    verify_checksum "$digest" "$sdk_manifest"

    # Authenticate the verifier itself before executing a shared installation.
    verifier=bin/pipelang-sdk-tool
    verifier_hash=$(jq -er --arg path "$verifier" '
        [.files[] | select(.path == $path)]
        | select(length == 1)
        | .[0].sha256
    ' "$sdk_manifest")
    verify_checksum "$verifier_hash" "$sdk/$verifier"
    "$sdk/$verifier" verify --prefix "$sdk" --manifest "$sdk_manifest" --sha256 "$digest"
}

if [ -e "$proof" ]; then
    verify_install "$proof"
    exit
fi
scratch=$(mktemp -d "$(dirname -- "$proof")/.pipelang-sdk.XXXXXXXX")
trap 'rm -rf "$scratch"' EXIT HUP INT TERM
stage_asset sdk-release.json
verify_release "$scratch"
asset="pipelang-sdk-$platform.tar.gz"
test "$(jq -er --arg platform "$platform" '.sdk[$platform].asset' "$manifest")" = "$asset"
digest=$(jq -er --arg platform "$platform" '.sdk[$platform].sha256' "$manifest")
stage_asset "$asset"
verify_checksum "$digest" "$scratch/$asset"
tar -xzf "$scratch/$asset" -C "$scratch"
rm "$scratch/$asset"
verify_install "$scratch"
mv -T "$scratch" "$proof"
