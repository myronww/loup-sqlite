# 0015: The idiomatic interface, and loup.db

**Status:** accepted, 2026-12-24. Found while writing the idiomatic layer (E24 s3).

## Context

The C-shaped API (decision 0014) has result codes, handles that are freed by hand and byte lists. A Loup program expects
exceptions or `Result`, strings, closures and `with`. The Loup package reference also specifies `loup.db`, a pool that
is the same for every database, whose drivers are packages such as `loup.db.sqlite`. The Loup project has not built it.

## Decision

1. **Two layers over the C-shaped API.** `from sqlite import (Database, ...)` is SQLite for one program: synchronous,
   with functions, hooks, blobs and backup. `loup.db` with the driver `loup.db.sqlite` is a database behind a URL:
   async, with a pool, and nothing that is SQLite's own. The driver uses only the first layer.
2. **Exceptions, and one function that turns them into a `Result`.** `sqlite.client.core.check` is where result codes
   end: every call goes through it. `SqliteError` has the code, the extended code and the offset in the SQL;
   `BusyError`, `ConstraintError` and `InterruptedError` are the ones that programs handle apart. `sqliteResult(f)`
   runs f and gives `Ok` or `Err`; there is no second set of functions.
3. **A callback of the program may throw.** The exception does not pass through SQLite. If the statement fails because
   of it, it is the `cause` of the `SqliteError`; if the callback cannot make it fail (an update hook, a collation),
   the call throws the callback's exception once the statement has gone as far as it would have.
4. **Parameters are `list[Any]`,** so that `[36, "Ada", None]` can be written. A list is refused as a parameter:
   inside an `Any` it does not say what its elements are, and a native build would read a `list[string]` as bytes.
   Bytes are `Value.Blob(z)`. A parameter without a value is an error, not a NULL as in C.
5. **Text is a `string`.** Bytes that are not UTF-8, which SQLite stores without complaint, become U+FFFD. The C-shaped
   API gives the bytes.
6. **Differences from C's defaults:** a call waits up to 5 seconds for a lock (C: not at all), and extended result codes
   are on. The rest, foreign keys being off included, is as SQLite has it.
7. **`Database.open` refuses a file where there is no file system,** in the interpreter: SQLite would silently open a
   new database in memory, as memdb is the only VFS there.
8. **`loup.db` here is a stand-in** in `packages/loup/db`, as small as the reference allows. When Loup ships its own,
   it takes the place of everything but the driver. The driver is a module of that package, not a package: names that
   start with `loup.` are reserved, and `loup.db.sqlite` is not on the list (`E_PACKAGE_RESERVED_NAME`). For the
   importer it is the same.
9. **The driver waits for locks itself.** SQLite's busy handler sleeps, and with it every task of the thread, among them
   the one that may hold the lock. The driver opens connections without a busy timeout and tries again after an
   `await sleep`. A transaction of the pool takes the write lock at its start (`BEGIN IMMEDIATE`), as one that reads
   first and then writes can find that waiting does not help.
10. **Drivers are registered by a call** (`registerSqlite()`): importing a module runs nothing in Loup. `$1` is a name
    in SQLite, numbered by its first use, so the driver orders the values itself.

## Consequences

- `loup.db` is async, and native builds for libc refuse async code: a program that uses it is built with
  `loup build --runtime libos`. `sqlite` works in all builds, from several threads with that runtime
  only (decision 0016), and a query of the driver holds its thread while it runs.
- A pool on `sqlite::memory:` has one connection, as each connection has its own database in memory.
- What the layer lacks (virtual tables, the pre-update hook, client data, limits) a program does with
  `Database.handle()` and `sqlite.api`.
- An open `Database`, `Statement` or `Blob` has to be closed, by `with`, `close()` or, for the latter two, by closing
  the database. There is no finalizer: a callback that uses its database is a reference cycle, which Loup never
  finalizes.
- `str(e.offset)` prints a wrong number in native builds, a bug of the compiler with `Option` fields of exceptions;
  `match` on it is right.
