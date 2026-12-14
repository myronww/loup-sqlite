#!/usr/bin/env bash
# Build the reference oracle (build/sqlite-oracle) and the reference shell (build/sqlite3) from the pinned
# amalgamation with the port's compile-option profile. sqlite3.c is compiled once (build/sqlite3.o, ~3 min)
# and rebuilt only when it or compile-options.txt changes.
set -euo pipefail
DIR="$(cd "$(dirname "$0")" && pwd)"
"$DIR/fetch.sh"
mkdir -p "$DIR/build"
mapfile -t OPTS < <(grep -E '^-D' "$DIR/compile-options.txt")
CC="${CC:-gcc}"
OBJ="$DIR/build/sqlite3.o"
if [[ ! -f "$OBJ" || "$DIR/vendor/sqlite3.c" -nt "$OBJ" || "$DIR/compile-options.txt" -nt "$OBJ" ]]; then
    "$CC" -O2 -w -I"$DIR/vendor" "${OPTS[@]}" -c -o "$OBJ" "$DIR/vendor/sqlite3.c"
fi
"$CC" -O2 -I"$DIR/vendor" -o "$DIR/build/sqlite-oracle" "$DIR/sqlite_oracle.c" "$OBJ" -lm -lpthread
"$CC" -O2 -w -I"$DIR/vendor" "${OPTS[@]}" -o "$DIR/build/sqlite3" "$DIR/vendor/shell.c" "$OBJ" -lm -lpthread
echo "built $DIR/build/sqlite-oracle and $DIR/build/sqlite3"
