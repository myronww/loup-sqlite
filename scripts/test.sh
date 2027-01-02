#!/usr/bin/env bash
# Run every loup-sqlite gate: type-check the packages, run their tests (interpreted and native), rerun the platform
# probes, check the oracle's goldens against reference SQLite (when oracle/build.sh has run), compare the shell with C's
# answers, and run C SQLite and the port on one database (when oracle/kat/gen.sh has run).
#
#   scripts/test.sh            # everything
#   scripts/test.sh --unit     # package check + tests only
#
# Needs `loup` (1.36.3 or later) on PATH, or LOUP=/path/to/loup.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
LOUP="${LOUP:-loup}"
export LOUPPATH="$ROOT/packages${LOUPPATH:+:$LOUPPATH}"
command -v "$LOUP" >/dev/null || { echo "test.sh: loup not found (install: docs/platform/loup-1.36-findings.md)"; exit 2; }

PACKAGES="sqlite loup/db"
fail=0
step() { printf '\n== %s\n' "$1"; }

for pkg in $PACKAGES; do
    step "loup check (packages/$pkg)"
    # Each module on its own: `loup check` of the package checks only its entry module, and with several files it can
    # print nothing for errors it finds. Four at a time.
    bad="$(cd "$ROOT/packages/$pkg" && find . -name '*.lphc' | sort | xargs -P 4 -I{} sh -c \
            '"$1" check --no-color --format short "$2" >/dev/null 2>&1 || echo "$2"' _ "$LOUP" {} | sort)"
    if [[ -z "$bad" ]]; then echo "ok"
    else
        # A module that fails fails every module importing it: the errors are those of the first.
        echo "failing modules:" $bad
        (cd "$ROOT/packages/$pkg" && "$LOUP" check --no-color --format short "$(head -1 <<<"$bad")" 2>&1 | head -30) || true
        fail=1
    fi
done

step "lint (packages)"
# Destructuring assignment to existing variables is a silent no-op in Loup 1.36.1 (ask ak_KK43KH59X70D).
if grep -rnE '^\s*\([A-Za-z_][A-Za-z0-9_]*\s*,[^)]*\)\s*=[^=]' "$ROOT/packages" --include='*.lphc' --include='*.lpscr' --include='*.loup'; then
    echo "destructuring assignment found: write let (a, b) = ...; x = a; y = b; instead"; fail=1
else echo "ok"; fi

step "import circles (packages)"
# The native compiler does not report them, and mixes up functions of one name (ask B17).
if python3 "$ROOT/scripts/check-cycles.py"; then echo "ok"; else fail=1; fi

step "method names (packages)"
# A name that methods of other parameters share keeps the native build from releasing lists (ask B22).
if python3 "$ROOT/scripts/check-method-names.py"; then echo "ok"; else fail=1; fi

step "generated code (packages/sqlite)"
# The opcode table and the interpreter's dispatch are what scripts/gen-opcodes.py writes from the amalgamation.
if [[ -f "$ROOT/oracle/vendor/sqlite3.c" ]]; then
    if python3 "$ROOT/scripts/gen-opcodes.py" --check; then echo "ok"; else fail=1; fi
else
    echo "skipped: no amalgamation (run oracle/fetch.sh)"
fi

for pkg in $PACKAGES; do
    step "loup test (packages/$pkg)"
    # Not tests/native and tests/threads, whose tests need system calls. Four files at a time, each with a `loup test`
    # of its own: one for all would first list the parts of every file that has some, one file after another, and each
    # listing loads the port (45 s). Those files go first, as they take longest.
    # (grep fails when no file has parts, which is no failure here.)
    (cd "$ROOT/packages/$pkg" \
        && { grep -l '^func cases_' tests/*_test.lpscr || true; grep -L '^func cases_' tests/*_test.lpscr || true; } \
        | xargs -P 4 -n 1 "$LOUP" test --timeout 600) || fail=1
done

step "native tests (packages)"
# The same tests, built natively: the port ships as native code, and the interpreter is a separate lane.
LOUP="$LOUP" python3 "$ROOT/scripts/native-tests.py" | grep -v "^PASS " || fail=1

if [[ "${1:-}" != "--unit" ]]; then
    for probe in "$ROOT"/probes/*/; do
        step "probe $(basename "$probe")"
        # A probe with its own run.sh is built natively (extern native does not run interpreted);
        # run.sh exits 77 to skip when what it links is missing.
        if [[ -x "$probe/run.sh" ]]; then
            set +e; out="$(LOUP="$LOUP" "$probe/run.sh")"; rc=$?; set -e
            if [[ $rc -eq 77 ]]; then echo "skipped"
            elif [[ $rc -eq 0 ]] && diff -u "$probe/expected.txt" - <<<"$out"; then echo "ok"
            else fail=1; fi
        elif (cd "$probe" && "$LOUP" run main.loup | diff -u expected.txt -); then echo "ok"; else fail=1; fi
    done
fi

if [[ "${1:-}" != "--unit" ]]; then
    step "oracle goldens"
    if [[ -x "$ROOT/oracle/build/sqlite-oracle" ]]; then
        python3 "$ROOT/oracle/run.py" check || fail=1
    else
        echo "skipped: oracle not built (run oracle/build.sh)"
    fi
fi

if [[ "${1:-}" != "--unit" ]]; then
    step "the shell (apps/sqlite3)"
    LOUP="$LOUP" python3 "$ROOT/scripts/shell-tests.py" || fail=1
    step "memory that a statement keeps (scripts/leak-check.py)"
    python3 "$ROOT/scripts/leak-check.py" || fail=1
fi

if [[ "${1:-}" != "--unit" ]]; then
    step "C SQLite and the port on one database (oracle/procs.py)"
    if [[ -x "$ROOT/oracle/build/kat" ]]; then
        (cd "$ROOT/oracle/runner" && "$LOUP" build >/dev/null) && python3 "$ROOT/oracle/procs.py" "$ROOT/oracle/runner/sqlrun" || fail=1
    else
        echo "skipped: no known-answer program (run oracle/kat/gen.sh)"
    fi
fi

if [[ $fail -ne 0 ]]; then echo; echo "test.sh: FAILED"; exit 1; fi
echo; echo "test.sh: all gates passed"
