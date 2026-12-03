#!/bin/sh
set -eu

: "${GITHUB_OUTPUT:?Select the CI output file}"
event=${MCP_CI_EVENT:-manual}
base_branch=${MCP_CI_BASE_BRANCH:-}
head_branch=${MCP_CI_HEAD_BRANCH:-}
head_repo=${MCP_CI_HEAD_REPO:-}
repo=${GITHUB_REPOSITORY:-}
full=true

native_checksum() {
    tree=$(git ls-tree -r --full-tree "$1") || return 1
    test -n "$tree" || return 1
    printf '%s\n' "$tree" | LC_ALL=C awk -F '\t' '$2 !~ /^(docs\/|README\.md$)/' | sha256sum | cut -d' ' -f1
}

if [ "$event" = pull_request ]; then
    case "$base_branch" in
        staging)
            test -n "$repo" && test "$head_repo" = "$repo" && test "$head_branch" = dev
            ;;
        master)
            test -n "$repo" && test "$head_repo" = "$repo" && test "$head_branch" = staging
            ;;
        *)
            if base=$(git merge-base "${MCP_CI_BASE_COMMIT:-}" HEAD) &&
               base_sum=$(native_checksum "$base") &&
               head_sum=$(native_checksum HEAD) &&
               [ "$base_sum" = "$head_sum" ]; then
                full=false
            fi
            ;;
    esac
fi

printf 'full=%s\n' "$full" >> "$GITHUB_OUTPUT"
