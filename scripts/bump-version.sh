#!/bin/sh
# Bumps or syncs AlgoLang semantic version across VERSION, editor/vscode-algo/package.json,
# docs/index.html, and README.md.
# Usage: ./scripts/bump-version.sh [patch|minor|major|sync]
set -eu

MODE=${1:-patch}
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
VERSION_FILE="$ROOT/VERSION"

if [ ! -f "$VERSION_FILE" ]; then
    printf '1.1.0\n' > "$VERSION_FILE"
fi

CUR=$(tr -d ' \t\r\n' < "$VERSION_FILE")
OLD_IFS=$IFS
IFS=.
# shellcheck disable=SC2086
set -- $CUR
IFS=$OLD_IFS

MAJOR=${1:-1}
MINOR=${2:-1}
PATCH=${3:-0}

case "$MODE" in
    patch)
        PATCH=$((PATCH + 1))
        ;;
    minor)
        MINOR=$((MINOR + 1))
        PATCH=0
        ;;
    major)
        MAJOR=$((MAJOR + 1))
        MINOR=0
        PATCH=0
        ;;
    sync)
        ;;
    *)
        echo "Usage: $0 [patch|minor|major|sync]" >&2
        exit 1
        ;;
esac

NEW="${MAJOR}.${MINOR}.${PATCH}"
printf '%s\n' "$NEW" > "$VERSION_FILE"

replace_in_file() {
    target="$1"
    pattern="$2"
    replacement="$3"
    [ -f "$target" ] || return 0
    tmp="${target}.tmp.$$"
    sed -E "s|${pattern}|${replacement}|g" "$target" > "$tmp"
    mv "$tmp" "$target"
}

replace_in_file "$ROOT/editor/vscode-algo/package.json" \
    '"version"[[:space:]]*:[[:space:]]*"[0-9]+\.[0-9]+\.[0-9]+"' \
    "\"version\": \"${NEW}\""

replace_in_file "$ROOT/docs/index.html" \
    'title="AlgoLang v[0-9]+\.[0-9]+\.[0-9]+"' \
    "title=\"AlgoLang v${NEW}\""

replace_in_file "$ROOT/docs/index.html" \
    '^([[:space:]]*)v[0-9]+\.[0-9]+\.[0-9]+([[:space:]]*)$' \
    "\1v${NEW}\2"

replace_in_file "$ROOT/docs/index.html" \
    'algolang-[0-9]+\.[0-9]+\.[0-9]+\.vsix' \
    "algolang-${NEW}.vsix"

replace_in_file "$ROOT/README.md" \
    'algolang-[0-9]+\.[0-9]+\.[0-9]+\.vsix' \
    "algolang-${NEW}.vsix"

replace_in_file "$ROOT/ide/package.json" \
    '"version"[[:space:]]*:[[:space:]]*"[0-9]+\.[0-9]+\.[0-9]+"' \
    "\"version\": \"${NEW}\""

replace_in_file "$ROOT/ide/src-tauri/tauri.conf.json" \
    '"version"[[:space:]]*:[[:space:]]*"[0-9]+\.[0-9]+\.[0-9]+"' \
    "\"version\": \"${NEW}\""

replace_in_file "$ROOT/ide/src-tauri/Cargo.toml" \
    '^version[[:space:]]*=[[:space:]]*"[0-9]+\.[0-9]+\.[0-9]+"' \
    "version = \"${NEW}\""

echo "$NEW"
