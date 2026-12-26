# 0023: The extensions "recover" and "expert"

**Status:** accepted, 2026-12-26. Found while porting `.recover` and `.expert` (E30).

## Context

The shell's `.recover` and `.expert` are two extensions, dbdata.c with sqlite3recover.c and sqlite3expert.c, which the
SQLite project keeps outside of sqlite3.c. Our C sources have them in shell.c only. Both use nothing but the public API.
Recovery reads a database whose bytes can be anything, and C's code relies on memory that it may read a little too far.

## Decision

1. **Two directories,** `ext/recover/` and `ext/expert/`. An application uses `sqlite.ext.recover.recover`
   (`recoverInit`, `recoverInitSql`, `recoverStep`, `recoverRun`, `recoverFinish` and the options, a function each) and
   `sqlite.ext.expert.expert` (`expertNew`, `expertSql`, `expertAnalyze`, `expertReport...`, `expertDestroy`). The
   shell's part is in `shell/recover` and `shell/expert`.
2. **The wrapper around the input file is an object of that file.** C has one set of methods for the process, one handle
   that it works for and a mutex, and takes the wrapper out during each call. Here `RecoverIo` holds the handle and the
   real methods, so two recoveries at a time do not wait for each other.
3. **Buffers are as long as what C may read.** A page and a record have 100 bytes of zero after them, as in C, and the
   page that the search for the page size looks at has its work buffer right behind it, where C reads on.
4. **A record grows with what is found.** A damaged cell can say that it has two gigabytes, which C allocates at once.
   The port keeps the count and fails with SQLITE_NOMEM where C must, but takes no memory for what is not there.
5. **sqlite_dbdata keeps C's reuse of its statement,** which is prepared for the schema of the cursor before. The query
   for the number of fields says 'getpage' where it means 'getpage()', and works in C only because of that.
6. **Lists in place of links.** The candidates of "expert" are in lists, which are read from the end, since C prepends.
   The table of strings has no buckets: only its order shows.
7. **Handles have to be ended,** with `recoverFinish` and `expertDestroy`: they refer to databases that refer to them.
8. **Their memory is not counted** (decision 0005), but for that of the databases and statements they open.

## Consequences

- The recovered SQL, the recovered file and the number of steps are C's, and so are the names, the order and the
  statistics of the proposed indexes.
- The text that `recoverInitSql` gives its callback can be NULL, as in C: an index of a UNIQUE constraint has no SQL.
  The shell prints `(null);` for one, which `.read` does not take. C's shell does so, too.
- "expert" leaves the functions rem() and sample() in the user's database. In C they then refer to memory that is free;
  here they go on working.
- `expert -sample` between 1 and 99 takes rows at random, so its report can differ from one run to the next.
- C loses the temporary database of the settings if it cannot be opened. The port closes it.
