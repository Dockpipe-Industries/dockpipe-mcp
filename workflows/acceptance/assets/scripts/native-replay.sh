#!/bin/sh
set -eu

bundle=${DOCKPIPE_MCP_REPLAY_BUNDLE:?Select the compiled MCP replay bundle}
manifest_pin=${DOCKPIPE_MCP_REPLAY_MANIFEST_SHA256:?Pin the replay checksum manifest}
runtime=${DOCKPIPE_MCP_RUNTIME_BIN:?Select the DockPipe REST runtime}
host=${DOCKPIPE_MCP_HOST_BIN:?Select the MCP host}
archive=${DOCKPIPE_MCP_WORKFLOW_ARCHIVE:?Select the packaged MCP workflow}
chromium=${DOCKPIPE_MCP_TEST_CHROMIUM:?Select an installed Chromium executable}
openssl=$(command -v openssl)

require_absolute_path() {
    case "$1" in
        /*) ;;
        *) printf '%s must have an absolute path\n' "$2" >&2; exit 1 ;;
    esac
    case "$1" in
        *'
'*) printf '%s must have a single-line path\n' "$2" >&2; exit 1 ;;
    esac
}
require_absolute_path "$bundle" DOCKPIPE_MCP_REPLAY_BUNDLE
require_absolute_path "$runtime" DOCKPIPE_MCP_RUNTIME_BIN
require_absolute_path "$host" DOCKPIPE_MCP_HOST_BIN
require_absolute_path "$archive" DOCKPIPE_MCP_WORKFLOW_ARCHIVE
require_absolute_path "$chromium" DOCKPIPE_MCP_TEST_CHROMIUM
require_absolute_path "$openssl" OpenSSL

if [ "${#manifest_pin}" -ne 64 ]; then
    printf 'Expected a SHA-256 replay manifest checksum\n' >&2
    exit 1
fi
case "$manifest_pin" in
    *[!0-9a-f]*) printf 'Expected a lowercase SHA-256 replay manifest checksum\n' >&2; exit 1 ;;
esac

(
    cd "$bundle" &&
    printf '%s  manifest.sha256\n' "$manifest_pin" | sha256sum --check --strict --status &&
    awk '
        BEGIN {
            split("native-build fixtures/McpFixture fixtures/McpReplay fixtures/CatalogPeer fixtures/BrowserPeer fixtures/FixtureRegistry fixtures/FixtureCli", paths)
        }
        NF != 2 || length($1) != 64 || $1 ~ /[^0-9a-f]/ || $2 != paths[NR] { exit 1 }
        END { if (NR != 7) exit 1 }
    ' manifest.sha256 &&
    sha256sum --check --strict --status manifest.sha256
) || { printf 'Invalid MCP replay bundle or checksum manifest\n' >&2; exit 1; }

descriptors="$PWD/workflows/acceptance/assets/scripts/legacy-tool-descriptors.sha256.json"
scratch=$(mktemp -d /tmp/dockpipe-mcp-native.XXXXXXXX)
trap 'rm -rf -- "$scratch"' EXIT
trap 'exit 1' HUP INT TERM

run_group() {
    group=$1 deadline=$2
    shift 2
    config="$scratch/$group.conf"
    printf '%s\n' mcp "$group" "$runtime" "$host" "$bundle/fixtures" "$scratch" "$openssl" "$@" > "$config"
    timeout --kill-after=5s "${deadline}s" "$bundle/native-build" config "$config"
    printf 'Compiled MCP acceptance passed for %s\n' "$group"
}

run_group workflows 450
run_group inventory 155 "$archive" "$descriptors"
run_group controls 370
run_group browser 175 "$chromium"
