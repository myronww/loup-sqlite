#!/usr/bin/env bash
# Fetch the reference SQLite 3.46.0 amalgamation into oracle/vendor/ and verify it.
set -euo pipefail
DIR="$(cd "$(dirname "$0")" && pwd)"
ZIP=sqlite-amalgamation-3460000.zip
URL="https://www.sqlite.org/2024/$ZIP"
SHA256=712a7d09d2a22652fb06a49af516e051979a3984adb067da86760e60ed51a7f5
[ -f "$DIR/vendor/sqlite3.c" ] && exit 0
mkdir -p "$DIR/vendor"
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
curl -fsSL -o "$tmp/$ZIP" "$URL"
echo "$SHA256  $tmp/$ZIP" | sha256sum -c --quiet -
unzip -q -o "$tmp/$ZIP" -d "$tmp"
cp "$tmp"/sqlite-amalgamation-3460000/{sqlite3.c,sqlite3.h,sqlite3ext.h,shell.c} "$DIR/vendor/"
echo "fetched SQLite 3.46.0 into $DIR/vendor"
