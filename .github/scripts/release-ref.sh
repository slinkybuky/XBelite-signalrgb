#!/usr/bin/env bash
set -euo pipefail

mode=$1
tag=$2
ref="refs/tags/$tag"
git check-ref-format "$ref"

# A missing tag is expected on a manual release. Other remote errors are fatal.
tag_commit() {
    local status
    if git ls-remote --exit-code --refs origin "$ref" >/dev/null; then
        git fetch --quiet --no-tags origin "$ref" || return
        git rev-parse --verify 'FETCH_HEAD^{commit}'
    else
        status=$?
        if [[ "$status" != 2 ]]; then return "$status"; fi
    fi
}

current=$(tag_commit)
case "$mode" in
    resolve)
        printf '%s\n' "${current:-$(git rev-parse --verify HEAD)}"
        ;;
    publish)
        expected=$3
        if [[ -n "$current" && "$current" != "$expected" ]]; then
            printf 'Tag %s points to %s, but the installers were built from %s.\n' \
                "$tag" "$current" "$expected" >&2
            exit 1
        fi
        if [[ -z "$current" ]]; then
            git push origin "$expected:$ref"
        fi
        ;;
    *) exit 2 ;;
esac
