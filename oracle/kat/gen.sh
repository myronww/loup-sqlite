#!/usr/bin/env bash
# Build the known-answer generator against the pinned amalgamation and regenerate
# packages/sqlite/tests/data/*.kat. Needs oracle/fetch.sh to have run. About 3 minutes to compile.
set -euo pipefail
DIR="$(cd "$(dirname "$0")" && pwd)"
ORACLE="$DIR/.."
"$ORACLE/fetch.sh"
mapfile -t OPTS < <(grep -E '^-D' "$ORACLE/compile-options.txt")
mkdir -p "$ORACLE/build"
BIN="$ORACLE/build/kat"
if [[ ! -x "$BIN" || "$DIR/kat.c" -nt "$BIN" || "$ORACLE/vendor/sqlite3.c" -nt "$BIN" ]]; then
    "${CC:-gcc}" -O1 -w -I"$ORACLE/vendor" "${OPTS[@]}" -o "$BIN" "$DIR/kat.c" -lm -lpthread
fi
OUT="$ORACLE/../packages/sqlite/tests/data"
mkdir -p "$OUT"
for k in varint atof atoi fpdecode int64totext arith logest utf random hash keyword bitvec rowset complete printf malloc mem record token parser; do
    "$BIN" "$k" > "$OUT/$k.kat"
    echo "wrote tests/data/$k.kat ($(wc -l < "$OUT/$k.kat") lines)"
done
# The page cache takes its configuration before sqlite3_initialize(): one process per variant.
: > "$OUT/pcache.kat"
for v in 0 1 2 3 4 5 6 7 8 9 10 11 12; do
    "$BIN" pcache "$v" >> "$OUT/pcache.kat"
done
echo "wrote tests/data/pcache.kat ($(wc -l < "$OUT/pcache.kat") lines)"
