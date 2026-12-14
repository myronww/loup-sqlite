#!/usr/bin/env bash
# Builds and runs the FFI probe. `extern native` calls do not run interpreted,
# so this probe is built natively, against the oracle's sqlite3.o and the shim.
set -euo pipefail
cd "$(dirname "$0")"
ROOT=../..
OBJ=$ROOT/oracle/build/sqlite3.o
if [[ ! -f $OBJ ]]; then echo "skip: oracle not built (run oracle/build.sh)" >&2; exit 77; fi
mkdir -p build
cc -O2 -c -I"$ROOT/oracle/vendor" shim.c -o build/shim.o
rm -f build/libshim.a build/libsqlite3.a
ar rcs build/libshim.a build/shim.o
ar rcs build/libsqlite3.a "$OBJ"
"${LOUP:-loup}" build >/dev/null
./ffi
