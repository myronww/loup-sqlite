# The differential oracle

Reference C SQLite 3.46.0, built with the port's compile-option profile, runs every corpus script. Its output,
committed as `corpus/*.expected`, is what the Loup port must reproduce byte for byte.

```sh
oracle/build.sh               # fetch the pinned amalgamation (sha256-checked), build build/sqlite-oracle and build/sqlite3
oracle/run.py check           # rerun the reference over the corpus: the goldens must reproduce
oracle/run.py record          # rewrite the goldens (only after adding or changing a corpus script)
oracle/run.py check --impl <cmd...>   # check another implementation, e.g. the Loup runner
```

## Files

| File | What |
|---|---|
| `compile-options.txt` | The compile-option profile of the port (roadmap task wi_DAT5AM6SDHKX); the oracle is built with exactly these options, and the port's `PRAGMA compile_options` must list the same |
| `fetch.sh`, `build.sh` | Fetch `sqlite-amalgamation-3460000.zip` from sqlite.org (pinned SHA-256) and build; `sqlite3.c` compiles once into `build/sqlite3.o` |
| `sqlite_oracle.c` | The reference runner |
| `run.py` | Records and checks goldens |
| `runner/` | The port's runner of scripts in the form of `kat/sql.cases`, `kat/funcs.cases`, `kat/window.cases`, `kat/frames.cases`, the five `kat/pragma*.cases`, the eight `kat/json*.cases`, the seven `kat/vtab*.cases`, whose virtual tables are those of `kat/testvtab.h`, the eight `kat/vacuum*.cases`, the two `kat/backup*.cases` and the fourteen `kat/wal*.cases` (see `katSql` in `kat/kat.c`), a native Loup program: `LOUPPATH=../../packages loup build --no-cache` in it, then compare `./sqlrun SCRIPT.cases` with `build/kat sql SCRIPT.cases` |
| `corpus/*.sql`, `corpus/*.expected` | Seed scripts by feature area, and their goldens |

## The canonical form

An implementation is called as `<cmd> [--db PATH] SCRIPT.sql`. It runs the script's statements in order, keeps
going after an error, and prints one line per event:

```text
stmt <n>                               a statement starts (numbered from 1)
columns "<name>"|"<name>"...           its result column names, escaped like text (absent when there are none)
row <value>|<value>...                 one result row
ok changes=<n> last_insert_rowid=<n>   it finished; sqlite3_changes64() and sqlite3_last_insert_rowid()
error <extended code> <message>        it failed at prepare or step
```

Values: `n` for NULL, `i:<int64>`, `r:<16 hex digits of the IEEE-754 bits>`, `t:"<text>"`, `b:x'<hex>'`. Text escapes
`\"`, `\\`, `\n`, `\r`, `\t`, and other control bytes as `\u00XX`; other bytes pass through unchanged. REAL values print
as bits so that no float formatter sits between the two implementations. Text renderings of REALs (`CAST(x AS
TEXT)`, `printf`) are still checked, because they arrive as TEXT.

A statement that fails at prepare is skipped up to the end of its text (the first `;` at which
`sqlite3_complete()` is true), then the script goes on.

`random()` and `randomblob()` are deterministic: the oracle seeds the PRNG with
`SQLITE_TESTCTRL_PRNG_SEED`, seed 1. The port must seed the same way to match. Corpus scripts avoid
`'now'`.

A script whose first line is `-- oracle: file` runs on a fresh database file in a temporary directory. After the
connection closes, `run.py` appends `file size=<n> sha256=<hash>`, and lists any files left behind (a `-wal` or
`-journal`). The port must write the same bytes.

## Corpus

| Script | Area (roadmap epic) |
|---|---|
| `types_affinity` | storage classes, affinity, casts, integer and real arithmetic (E09, E01) |
| `numbers_math` | REAL-to-text rendering, rounding, math functions (E01, E19) |
| `strings` | string functions, LIKE/GLOB, printf/format (E19) |
| `aggregates` | aggregates, GROUP BY, HAVING, DISTINCT (E15, E19) |
| `joins` | inner, outer, natural and correlated joins (E15) |
| `cte_compound` | CTEs, recursive CTEs, compound SELECT, VALUES, LIMIT (E15) |
| `window` | window functions and frames (E17) |
| `json` | JSON, JSONB, json_each, json_tree (E20) |
| `datetime` | date and time functions with fixed inputs (E19) |
| `constraints` | constraints, conflict resolution, UPSERT, RETURNING, STRICT, WITHOUT ROWID, generated columns (E13, E14) |
| `triggers_fk` | triggers, INSTEAD OF, RAISE, foreign key actions (E18) |
| `transactions` | BEGIN/COMMIT/ROLLBACK, savepoints (E06) |
| `schema_alter` | sqlite_schema, introspection pragmas, ALTER TABLE (E13, E21) |
| `planner` | EXPLAIN QUERY PLAN, ANALYZE (E16) |
| `errors` | error codes and messages (E11, E24) |
| `file_rollback` | on-disk file, rollback journal, 1 KiB pages; file bytes pinned (E06, E08) |
| `file_wal` | on-disk file, WAL, auto-vacuum, WITHOUT ROWID; file bytes pinned (E07, E08) |

## Known answers for internal functions (`kat/`)

`kat/kat.c` includes the amalgamation, so it can call SQLite's internal functions directly. `kat/gen.sh` builds it
(`build/kat`, about 1.5 minutes) and writes one known-answer file per subcommand to `packages/sqlite/tests/data/`.
Those files are committed; tests and CI do not need the generator.

`kat unix SCRIPT` runs a script on files of the operating system. `procs.py` runs random scripts in two processes that
share a database, each of them C or the port, and compares the answers and the files with those of two C processes:

```sh
(cd oracle/runner && loup build)
oracle/procs.py oracle/runner/sqlrun
```
