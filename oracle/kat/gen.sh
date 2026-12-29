#!/usr/bin/env bash
# Build the known-answer generator against the pinned amalgamation and regenerate
# packages/sqlite/tests/data/*.kat. Needs oracle/fetch.sh to have run. About 3 minutes to compile, and another
# minute for the AST oracle.
set -euo pipefail
DIR="$(cd "$(dirname "$0")" && pwd)"
ORACLE="$DIR/.."
"$ORACLE/fetch.sh"
mapfile -t OPTS < <(grep -E '^-D' "$ORACLE/compile-options.txt")
mkdir -p "$ORACLE/build"
BIN="$ORACLE/build/kat"
# The extensions "recover" and "expert" are only in shell.c.
if [[ ! -f "$ORACLE/build/recover_expert.c" || "$ORACLE/vendor/shell.c" -nt "$ORACLE/build/recover_expert.c" ]]; then
    for f in expert/sqlite3expert.h expert/sqlite3expert.c recover/sqlite3recover.h recover/dbdata.c recover/sqlite3recover.c; do
        sed -n "\\#Begin ../ext/$f #,\\#End ../ext/$f #p" "$ORACLE/vendor/shell.c"
    done > "$ORACLE/build/recover_expert.c"
fi
if [[ ! -x "$BIN" || "$DIR/kat.c" -nt "$BIN" || "$DIR/parse_corpus.h" -nt "$BIN" || "$DIR/testvtab.h" -nt "$BIN" || "$DIR/testfts3.h" -nt "$BIN" || "$DIR/testfts5.h" -nt "$BIN" || "$DIR/testrtree.h" -nt "$BIN" || "$DIR/testsession.h" -nt "$BIN" || "$DIR/testrbu.h" -nt "$BIN" || "$DIR/testrecover.h" -nt "$BIN" || "$DIR/api.h" -nt "$BIN" || "$ORACLE/vendor/sqlite3.c" -nt "$BIN" ]]; then
    "${CC:-gcc}" -O1 -w -I"$ORACLE/vendor" -I"$ORACLE/build" "${OPTS[@]}" -o "$BIN" "$DIR/kat.c" -lm -lpthread
fi
OUT="$ORACLE/../packages/sqlite/tests/data"
mkdir -p "$OUT"
for k in varint atof atoi fpdecode int64totext arith logest utf random hash keyword bitvec rowset complete printf malloc mem record token parser func vdbe vfs attach; do
    "$BIN" "$k" > "$OUT/$k.kat"
    echo "wrote tests/data/$k.kat ($(wc -l < "$OUT/$k.kat") lines)"
done
# The page cache takes its configuration before sqlite3_initialize(): one process per variant.
: > "$OUT/pcache.kat"
for v in 0 1 2 3 4 5 6 7 8 9 10 11 12; do
    "$BIN" pcache "$v" >> "$OUT/pcache.kat"
done
echo "wrote tests/data/pcache.kat ($(wc -l < "$OUT/pcache.kat") lines)"
# The pager's cases are a file of commands, written by pager-cases.py.
"$BIN" pager "$DIR/pager.cases" > "$OUT/pager.kat"
echo "wrote tests/data/pager.kat ($(wc -l < "$OUT/pager.kat") lines)"
# The b-tree's cases are a file of commands, written by btree-cases.py.
"$BIN" btree "$DIR/btree.cases" > "$OUT/btree.kat"
echo "wrote tests/data/btree.kat ($(wc -l < "$OUT/btree.kat") lines)"
# The opcodes that run on b-trees: programs of the interpreter on the same harness, written by vbtree-cases.py.
"$BIN" btree "$DIR/vbtree.cases" > "$OUT/vbtree.kat"
echo "wrote tests/data/vbtree.kat ($(wc -l < "$OUT/vbtree.kat") lines)"
# SQL text run from end to end, from scripts.
for f in sql funcs window frames pragma pragmafile pragmaschema pragmacheck pragmaopt json jsontext jsonedit jsonb jsonbad jsonenv jsonlimit vtab vtabtxn vtabopt vtabschema vtabedge vtabpragma vtabrandom dbstat dbpage dbstatbad dbstatrandom fts3 fts3expr fts3cmd fts3big fts3tok fts3bad fts3fault fts3random fts5 fts5tok fts5api fts5bad fts5fault fts5random rtree rtreecb rtreebad rtreefault rtreerandom geopoly session sessionset sessionrandom rbu rbuvacuum rbuedge rbufault rburandom recover recoverbad recoverfault recoverrandom expert expertrandom bytecode jsoneach vacuum vacuuminto vacuumobj vacuumbad vacuumfault vacuumlock vacuumjrnl vacuumrandom backup backupsize wal walsize walckpt walrecover walspill wallock walro walshm walproto walbig walrace walfault walheap walrandom apistmt apifunc apihook apiblob apiclose apimore apirandom apifault; do
    "$BIN" sql "$DIR/$f.cases" > "$OUT/$f.kat"
    echo "wrote tests/data/$f.kat ($(wc -l < "$OUT/$f.kat") lines)"
done
# The same on files of the operating system, in /tmp/loup-sqlite-kat.
for f in unix unixwal unixlink unixlock unixfault rbuunix; do
    "$BIN" unix "$DIR/$f.cases" > "$OUT/$f.kat"
    echo "wrote tests/data/$f.kat ($(wc -l < "$OUT/$f.kat") lines)"
done
# The AST oracle (decision 0006): its own amalgamation, patched so that the grammar's actions call the hooks of
# ast-hooks.h in place of the code generators, built with SQLITE_DEBUG for sqlite3TreeView.
AST_SRC="$ORACLE/build/sqlite3-ast.c"
AST_BIN="$ORACLE/build/ast"
if [[ ! -f "$AST_SRC" || "$DIR/patch-ast.py" -nt "$AST_SRC" || "$ORACLE/vendor/sqlite3.c" -nt "$AST_SRC" ]]; then
    python3 "$DIR/patch-ast.py" "$ORACLE/vendor/sqlite3.c" "$AST_SRC" ast-hooks.h
fi
if [[ ! -x "$AST_BIN" || "$AST_SRC" -nt "$AST_BIN" || "$DIR/ast.c" -nt "$AST_BIN" || "$DIR/ast-hooks.h" -nt "$AST_BIN" ||
      "$DIR/parse_corpus.h" -nt "$AST_BIN" ]]; then
    "${CC:-gcc}" -O1 -w -DSQLITE_DEBUG -I"$DIR" -I"$ORACLE/build" "${OPTS[@]}" -o "$AST_BIN" "$DIR/ast.c" -lm -lpthread
fi
"$AST_BIN" > "$OUT/ast.kat"
echo "wrote tests/data/ast.kat ($(wc -l < "$OUT/ast.kat") lines)"
"$AST_BIN" schema "$ORACLE/build/schema-case.db" > "$OUT/schema.kat"
echo "wrote tests/data/schema.kat ($(wc -l < "$OUT/schema.kat") lines)"
"$AST_BIN" resolve "$ORACLE/build/resolve-case.db" > "$OUT/resolve.kat"
echo "wrote tests/data/resolve.kat ($(wc -l < "$OUT/resolve.kat") lines)"
# The codegen oracle is the same program built without SQLITE_DEBUG, whose code generators emit the debug-only
# OP_ReleaseReg and comments, as release builds (and the port) do not.
CG_BIN="$ORACLE/build/ast-cg"
if [[ ! -x "$CG_BIN" || "$AST_SRC" -nt "$CG_BIN" || "$DIR/ast.c" -nt "$CG_BIN" || "$DIR/ast-hooks.h" -nt "$CG_BIN" ||
      "$0" -nt "$CG_BIN" ]]; then
    "${CC:-gcc}" -O1 -w -I"$DIR" -I"$ORACLE/build" "${OPTS[@]}" -o "$CG_BIN" "$DIR/ast.c" -lm -lpthread
fi
"$CG_BIN" codegen "$ORACLE/build/codegen-case.db" > "$OUT/codegen.kat"
echo "wrote tests/data/codegen.kat ($(wc -l < "$OUT/codegen.kat") lines)"
# The functions with which ALTER TABLE edits the schema, called through SQL on the plain amalgamation.
RN_BIN="$ORACLE/build/rename"
if [[ ! -x "$RN_BIN" || "$ORACLE/vendor/sqlite3.c" -nt "$RN_BIN" || "$DIR/rename.c" -nt "$RN_BIN" ||
      "$DIR/rename_cases.h" -nt "$RN_BIN" ]]; then
    "${CC:-gcc}" -O1 -w -I"$DIR" -I"$ORACLE/vendor" "${OPTS[@]}" -o "$RN_BIN" "$DIR/rename.c" -lm -lpthread
fi
"$RN_BIN" "$ORACLE/build/rename-case.db" > "$OUT/rename.kat"
echo "wrote tests/data/rename.kat ($(wc -l < "$OUT/rename.kat") lines)"
