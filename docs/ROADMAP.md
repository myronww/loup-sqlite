# loup-sqlite roadmap v1: port SQLite 3.46.0 to Loup

**Goal:** a pure-Loup SQLite, file-format compatible with C SQLite 3.46.0, usable from host Loup programs (through `loup.db`) and from Helios userspace (freestanding Loup).

**Source analyzed:** the SQLite 3.46.0 amalgamation (`sqlite3.c`, 257,673 lines, 623 public API functions, 187 VDBE opcodes, 78 pragmas). Each epic below maps to one subsystem of that source; the tasks name the C files they port.

## Key findings that shape the plan

- **Loup gaps block the VFS.** Hosted `io.fs` has no positioned writes, fsync, truncate or file locks; `sys.contract` declares them but is interface-only. `Thread`, `Mutex` and `Atomic` exist as built-ins, but there is no recursive mutex, condition variable or 32-bit atomic. Epic E0P raises these with the loup project as asks.
- **Helios userspace is freestanding Loup.** The core must stay mode-agnostic, with platform code behind the VFS, mutex and allocator interfaces. Helios already has pread/pwrite, fsync, ftruncate and RangeLock, but its shim doesn't expose range locks, and its allocator never frees.
- **No pointer types in hosted Loup.** Pages, cells and records use byte buffers; the representation gets chosen and benchmarked before the b-tree and record work starts.
- **`loup.db` is specified but unbuilt.** The port ships the `loup.db.sqlite` driver (E24).
- **Testing is anchored on C SQLite.** A differential oracle (E00) compares results and database file bytes against the reference library from day one.

## Epics

| Key | Epic | Dates | Priority | Segments | Tasks |
|---|---|---|---|---|---|
| E00 | Port foundations: package, conventions, test oracle | 2026-12-14 → 2026-12-24 | p1 | s1 Package scaffold and build; s2 Differential test oracle | 6 |
| E0P | Platform prerequisites in Loup and Helios | 2026-12-14 → 2027-01-22 | p1 | s1 Loup language and stdlib gaps; s2 Portability decisions; s3 Helios gaps | 9 |
| E01 | Core utilities: numbers, text, hashing, randomness | 2026-12-14 → 2027-01-08 | p1 | s1 Numeric and text primitives (util.c, utf.c); s2 Formatting, hashing and small containers | 10 |
| E02 | Memory management and status counters | 2026-12-28 → 2027-01-15 | p2 | s1 Allocator subsystem (malloc.c, mem1/mem2); s2 Status and fault injection (status.c, fault.c) | 5 |
| E03 | OS interface and VFS layer | 2027-01-04 → 2027-02-05 | p1 | s1 VFS abstraction (os.c); s2 POSIX VFS (os_unix.c); s3 In-memory and Helios backends | 11 |
| E04 | Concurrency: mutexes, threading modes, worker threads | 2027-01-18 → 2027-02-05 | p2 | s1 Mutex subsystem (mutex.c, mutex_unix.c, mutex_noop.c); s2 Threads and waiting (threads.c, notify.c, busy handling) | 5 |
| E05 | Page cache | 2027-01-11 → 2027-01-29 | p1 | s1 Page cache (pcache.c, pcache1.c) | 4 |
| E06 | Pager, rollback journal and transactions | 2027-01-18 → 2027-02-26 | p1 | s1 Pager core (pager.c); s2 Savepoints and transaction control | 8 |
| E07 | Write-ahead log (WAL) | 2027-02-15 → 2027-03-19 | p1 | s1 WAL file and index (wal.c); s2 Checkpoint and recovery | 7 |
| E08 | B-tree storage engine | 2027-01-25 → 2027-03-12 | p1 | s1 File and page format (btree.c, btreeInt.h); s2 Cursors and navigation; s3 Modification and space management | 11 |
| E09 | Values, records and type affinity | 2027-01-11 → 2027-02-12 | p1 | s1 Value system (vdbemem.c); s2 Record format (vdbeaux.c) | 6 |
| E10 | VDBE bytecode virtual machine | 2027-02-01 → 2027-03-26 | p1 | s1 Program assembly (vdbeaux.c); s2 Opcode interpreter (vdbe.c, 187 opcodes); s3 Sorter and blob I/O | 11 |
| E11 | SQL tokenizer and parser | 2027-01-11 → 2027-02-19 | p1 | s1 Tokenizer (tokenize.c); s2 Grammar and AST (parse.y) | 6 |
| E12 | Name resolution and expression code generation | 2027-02-08 → 2027-03-19 | p1 | s1 Resolution (resolve.c, walker.c, callback.c); s2 Expression codegen (expr.c) | 7 |
| E13 | Schema and DDL | 2027-02-22 → 2027-04-02 | p1 | s1 Schema loading (prepare.c, build.c); s2 Schema changes and databases (alter.c, attach.c) | 7 |
| E14 | Data modification: INSERT, UPDATE, DELETE, UPSERT | 2027-03-08 → 2027-04-09 | p1 | s1 INSERT (insert.c, upsert.c); s2 UPDATE, DELETE and RETURNING (update.c, delete.c, trigger.c) | 8 |
| E15 | SELECT engine | 2027-03-08 → 2027-04-23 | p1 | s1 Core SELECT (select.c); s2 Compound queries, subqueries and CTEs | 8 |
| E16 | Query planner and optimizer | 2027-03-22 → 2027-05-07 | p1 | s1 WHERE analysis (whereexpr.c); s2 Plan search (where.c); s3 Code generation and statistics (wherecode.c, analyze.c) | 9 |
| E17 | Window functions | 2027-04-19 → 2027-05-14 | p2 | s1 Window functions (window.c) | 3 |
| E18 | Triggers and foreign keys | 2027-04-05 → 2027-05-07 | p2 | s1 Triggers (trigger.c); s2 Foreign keys (fkey.c) | 5 |
| E19 | Built-in SQL functions | 2027-02-22 → 2027-04-02 | p1 | s1 Core functions (func.c); s2 Date and time (date.c) | 7 |
| E20 | JSON and JSONB | 2027-04-05 → 2027-05-07 | p2 | s1 JSON (json.c) | 4 |
| E21 | PRAGMA statements | 2027-04-12 → 2027-05-14 | p2 | s1 Pragmas (pragma.c, 78 pragmas) | 4 |
| E22 | Maintenance: VACUUM, backup and introspection | 2027-04-26 → 2027-05-28 | p2 | s1 Maintenance operations (vacuum.c, backup.c); s2 Introspection virtual tables (dbstat.c, dbpage.c, vdbevtab.c) | 5 |
| E23 | Virtual table framework | 2027-04-19 → 2027-05-21 | p2 | s1 Virtual tables (vtab.c) | 5 |
| E24 | Public API and idiomatic Loup bindings | 2027-03-01 → 2027-05-28 | p1 | s1 Connection and statement API (main.c, vdbeapi.c, legacy.c, table.c); s2 Extension points; s3 Idiomatic Loup layer | 11 |
| E25 | Full-text search: FTS5 | 2027-05-17 → 2027-06-25 | p2 | s1 FTS5 core (fts5.c); s2 FTS5 features | 6 |
| E26 | Full-text search: FTS3/FTS4 (legacy) | 2027-06-28 → 2027-07-23 | p4 | s1 FTS3/FTS4 (fts3*.c) | 3 |
| E27 | R*Tree spatial index and Geopoly | 2027-05-24 → 2027-06-18 | p3 | s1 R*Tree (rtree.c); s2 Geopoly (geopoly.c) | 3 |
| E28 | Session and changeset extension | 2027-06-07 → 2027-07-02 | p3 | s1 Sessions (sqlite3session.c) | 3 |
| E29 | Resumable bulk update (RBU) | 2027-07-05 → 2027-07-23 | p4 | s1 RBU (sqlite3rbu.c) | 2 |
| E30 | sqlite3 command-line shell in Loup | 2027-04-19 → 2027-05-28 | p2 | s1 Shell core; s2 Dot-commands | 4 |
| E31 | Conformance, compatibility and performance testing | 2026-12-21 → 2027-07-30 | p1 | s1 Correctness; s2 Performance | 7 |
| E32 | Helios integration | 2027-05-10 → 2027-06-11 | p2 | s1 Helios support | 4 |
| E33 | Dataframes: SQL over Loup dataframes, shared with Loup-DuckDB | 2027-05-24 → 2027-06-25 | p2 | s1 Shared dataframe bridge: value mapping, scan contract, builders; s2 SQLite dataframe virtual table and table-valued function; s3 Results to and from dataframes in the Loup API | 0 |

**Totals:** 35 epics, 68 segments, 214 tasks.

## Order of work

1. **Foundations, Dec–Jan:** E00 scaffold and oracle, E0P platform asks, E01 utilities, E02 memory.
2. **Storage engine, Jan–Mar:** E03 VFS → E05 page cache → E06 pager → E08 b-tree, with E09 records and E07 WAL. E04 concurrency follows the Loup thread primitives.
3. **Compiler and VM, Jan–May:** E11 parser → E12 resolve/expr → E10 VDBE → E13 DDL, E14 DML, E15 SELECT → E16 planner, with E19 functions, E17 windows, E18 triggers/FK.
   E12 s1 also takes on the schema loading of E13 s1 (prepare.c's sqlite3Init and the table, index and foreign-key builders of build.c, while the schema is read) and attach.c's fixer: creating an index resolves its columns, and name resolution needs schema tables to test against. The code generation of DDL stays in E13. E12 s1 also took the parts of select.c that prepare a SELECT for resolution (sqlite3SelectPrep with the expander, the joins' ON and USING clauses, common table expressions and the column types of subqueries, from E15 s1), and auth.c.
   E12 s2 also takes sqlite3FinishCoding and the small helpers the expression coders call (sqlite3GetVdbe, sqlite3CodeVerifySchema, sqlite3HaltConstraint, sqlite3ColumnDefault, sqlite3ValueFromExpr). Coding subqueries and aggregates (sqlite3CodeSubselect, AggInfo) stays in E15, and index expressions in E16.
   E16 s1 runs before E15: sqlite3Select codes every FROM loop through sqlite3WhereBegin, so E15 cannot match C without the planner. Its analysis of WHERE terms (whereexpr.c, with where.c's cursor bitmasks) is verified on its own against C's term dump (the codegen oracle's mode 64); the parts that need virtual tables (xFindFunction, table-valued function arguments, LIMIT terms) wait for E23, and LIKE on a re-prepared bound pattern for E24.
   E16 s2 ports where.c's planning, the part of sqlite3WhereBegin before the tables open (whereBeginPlan): the candidate loops of each table (rowid, index, automatic index and OR loops), the path solver with ORDER BY, GROUP BY and DISTINCT, the one-table shortcut, omitting unused LEFT JOINs, and the one-pass decision. It is verified against C's plans (the codegen oracle's mode 128: the solver's final paths with their costs, the chosen levels, every loop kept, and the WHERE clause after planning; 34 of 36 mutants killed; the other two cannot change a plan) on a schema of rowid, unique, partial, expression, multi-column and WITHOUT ROWID indexes. Virtual tables wait for E23. Estimates from sqlite_stat1 and sqlite_stat4 wait for s3, which ports analyze.c; until then skip-scans, Bloom filters and the stat4 range estimates cannot arise.
   E16 s3 is in two parts. Part A ports the code generation: the rest of sqlite3WhereBegin (opening tables and indexes, automatic indexes, Bloom filters, indexed and partial-index expressions), wherecode.c's code of each loop (rowid, index, IN, range, LIKE, OR, RIGHT JOIN and LEFT JOIN loops, and the EXPLAIN QUERY PLAN lines), and sqlite3WhereEnd. It lives in compile/wherecode.lphc, above the planner, with insert.c's and delete.c's index-key helpers in compile/indexkey.lphc so that neither needs E14's modules. It is verified against C's programs (the codegen oracle's mode 256: WhereBegin, the result row, WhereEnd) for 76 queries, 32 of 34 mutants killed; the other two need a Bloom filter that only sqlite_stat1 can choose (part B). Index collations now record whether they are C's sqlite3StrBINARY constant, which sqlite3KeyInfoOfIndex tests by address. Subqueries and views as FROM terms wait for E15, virtual tables for E23. Part B ports analyze.c's loading of sqlite_stat1 and sqlite_stat4 (sqlite3AnalysisLoad, with SQLITE_ENABLE_STAT4), the estimates where.c builds on the samples (whereKeyStats, the range, skip-scan range, equality and IN estimates) and vdbemem.c's STAT4 probes (compile/stat4.lphc). C reads the statistics tables with SELECTs, which wait for E15: the port asks a reader for their rows, and the codegen oracle's case 2 (ANALYZE of rows deleted afterwards, and edited sqlite_stat1 rows) gives the rows C's SELECTs returned. It is verified against C's loaded statistics (every table and index, every sample) and C's plans and programs for 81 queries, 48 of 49 mutants killed; the other caps an IN estimate that a later cap always overrides. The two Bloom filter mutants of part A are killed too. Program dumps now give the statement's expmask. Part C ports the code of the ANALYZE statement (sqlite3Analyze, analyzeDatabase, analyzeTable, openStatTable, analyzeOneTable, loadAnalysis) and build.c's sqlite3BeginWriteOperation. It codes only what needs no nested statement: the statistics tables must exist, and only whole databases are analyzed. Creating a missing table waits for E13's CREATE TABLE, and analyzing one table, which deletes that table's rows, waits for E14's DELETE; both panic until then. It is verified against C's programs (the codegen oracle's case 3: mode 512 codes ANALYZE, 1024 sets an analysis limit, 2048 turns STAT4 off) for 8 statements, 40 of 44 mutants killed; the other four need ATTACH (E13), shared-cache locks, or a table named sqlite_ in another case, which SQLite refuses. The bodies of stat_init(), stat_push() and stat_get() are ported too, registered by installCompiler; C's pointer to the StatAccum becomes a handle in the BLOB, freed by the BLOB's destructor. They are verified against every call C made of them while ANALYZE ran on tables with rows (oracle statfn, tests/statfn_test.lpscr: 8,013 calls with STAT4, with an analysis limit and with STAT4 off), 41 of 44 mutants killed; the other three change nothing ANALYZE can see. OP_LoadAnalysis is left until a test can run ANALYZE end to end, which needs rows (E14) and the SELECTs that load the statistics (E15).
   E15 s1 is in two parts. Part A ports sqlite3Select for a SELECT that is not an aggregate (compile/select.lphc's selectCode): the result row and every destination of selectInnerLoop, DISTINCT (codeDistinct, with the planner's unordered, ordered and unique cases), the ORDER BY sorter (pushOntoSorter, generateSortTail, partly ordered sorts and the ORDER BY LIMIT optimization), LIMIT and OFFSET, the result columns' names and declared types with their database, table and column (SQLITE_ENABLE_COLUMN_METADATA), OUTER JOIN strength reduction and constant propagation. It is verified against C's programs and column names (the codegen oracle's case 4: mode 4096 codes the SELECT with sqlite3Select itself, 8192 and 16384 set full_column_names and short_column_names) for 102 SELECTs, the 21 without FROM run to their rows; 75 of 87 mutants killed. Of the other twelve, five change nothing a top-level SELECT can show (the OFFSET register is never 1, the row count is read only by subqueries and aggregates, the parser names every expression), two need subqueries or VALUES (E15 s2) and one an authorizer; the other four change nothing a program shows (an OP_Explain that never follows the DISTINCT table's open here, and expression flags no later step reads). Part B ports aggregates: expr.c's analysis (findOrCreateAggInfoColumn, analyzeAggregate, with expressions of indexes in use read from the index) and code of TK_AGG_COLUMN and TK_AGG_FUNCTION, the AggInfo object, and sqlite3Select's aggregate queries: GROUP BY through a sorter or an index in GROUP BY order, with its output and reset subroutines; without GROUP BY, the count(*) of a table or its smallest index (OP_Count) and the min/max optimization; HAVING terms moved into the WHERE clause; DISTINCT, ORDER BY (with subtypes) and FILTER aggregates; and the DISTINCT that C rewrites as a GROUP BY. C's sqlite3Select is one function; its aggregate part is three here (selectCodeAggregate, selectCodeGroupBy, selectCodeAggNoGroupBy). It is verified against C's programs for 91 aggregate statements of case 4, which now has sqlite_stat1 rows for one table, so that a DISTINCT rewritten as a GROUP BY skips ahead (OP_SeekGT); none runs, as the bodies of aggregate functions come with E19. 125 of 130 mutants killed; the other five change nothing a top-level SELECT can show without subqueries (E15 s2) or a run (E19): a TK_IF_NULL_ROW only flattening makes, a copy of an analyzed expression that is never coded, a DISTINCT aggregate without arguments that the parser cannot make, the row estimate that only enclosing queries read, and the non-key columns of the GROUP BY sorter's KeyInfo. Joins (sqlite3ProcessJoin's NATURAL and USING terms, the coalesce() of a USING column found in two tables left of a RIGHT or FULL JOIN, and selectExpander's USING columns) are verified by 27 more statements of case 4, 701 in all: 9 of 12 mutants killed; the other three change nothing until virtual tables give hidden columns (isSynthUsing) or subqueries give nested FROM clauses (the two calls of srcItemColumnUsed, which marks only a nested FROM's result columns). The parser's call still records the SELECT (decision 0006) unless the coder is turned on, so the other known-answer tests are unchanged.
   E10 runs ahead of the storage engine, which waits for E03's file handles: its program assembler, statement
   lifecycle and the opcodes that touch no cursor are ported and verified against C first. What calls the
   b-tree, the pager or the sorter's files (the commit and rollback of sqlite3VdbeHalt on a real b-tree, the
   cursor opcodes, vdbesort.c) is left with a stop naming its epic, and is finished with E06 and E08.
4. **Surface, Mar–May:** E24 public API and Loup bindings (early, so tests can drive the engine), E20 JSON, E21 pragmas, E22 maintenance, E23 virtual tables, E30 shell.
5. **Extensions, May–Jul:** E25 FTS5, E27 R*Tree/Geopoly, E28 sessions, then E26 FTS3/4 and E29 RBU (lowest priority).
6. **Throughout:** E31 conformance and performance; E32 Helios integration from May.
7. **Dataframes, May–Jun:** E33 lets SQL query Loup dataframes and builds dataframes from query results. It waits for E23 (virtual tables) and a dataframe module in Loup, which Loup does not have yet (ask ak_389TZ8XMJ8BC). Loup's maintainer decided (M-16-23) on one shared Arrow-compatible columnar table, a package under Loup's source/packages/loup/ used by loup-sqlite, loup-duckdb and loup-postgres; its spec is written jointly as one pull request to Loup, loup-sqlite taking the sections on what an SQL engine needs (borrowed scans, changes in place, row identity) and the bridge (split proposed to loup-duckdb in ak_XGY4CVFSYJZ9). Its engine-neutral bridge (s1: value mapping, the scan contract for column, filter and order pushdown, result builders) is meant to be shared with Loup-DuckDB, which has its own scan API; the SQLite virtual table (s2) and the Loup API helpers (s3) are this project's. The design note is dataframe-bridge in the project's notebook (ne_G5KA8JAJXRA9).

## Out of scope for v1

- `os_win.c`: Windows VFS: Loup/Helios targets are POSIX-like; revisit if Loup ships on Windows.
- `os_kv.c`: Key-value VFS for WASM localStorage: no Loup target needs it.
- `icu.c / fts3_icu.c`: ICU collation and tokenizers: needs the ICU library; revisit with an ICU binding.
- `loadext.c`: Loadable C extensions: replaced by registering Loup modules; revisit with Loup dynamic loading.
- `mem3.c / mem5.c`: Alternative fixed-heap allocators: only if Helios needs zero-malloc mode.
- `Shared-cache mode`: Deprecated upstream; omitted unless a user needs it.
- `treeview.c`: Debug-only tree printer; port on demand for debugging.

## Board mechanics

Each task is a child of its epic, and its description names the segment it belongs to. Tasks get linked to their segments once this roadmap is accepted, because draft segments don't take links.

## LinkAI references

- Project `loup-sqlite`, goal `gl_63PGSRJ0DJPE`, roadmap proposal `rm_0FW2Z305B389`
- Notebook entry `roadmap-v1` (this document, with the proposed roadmap drawn above it)
