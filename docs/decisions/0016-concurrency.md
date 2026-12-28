# 0016: Threads

**Status:** accepted, 2026-12-24. Found while porting mutex.c, mutex_unix.c, mutex_noop.c and threads.c (E04).

## Context

The oracle is built with `SQLITE_THREADSAFE=1`: every connection has a recursive mutex, and what the connections share
is behind static ones. C can leave the rest to `malloc`. In Loup a variable that holds an object counts references to
it, so a global that one thread replaces while another reads it is not merely old but freed.

Loup has threads, atomics and a lock, `Mutex`, but no recursive mutex, no way to wait for a word of memory, and no guard
that can be kept in a field. Its two native runtimes differ in one thing that matters here: `--runtime libos` counts the
references to a list with atomic instructions, while the default runtime, for the C library, does not (ask B14). There
two threads that merely read the same list free it too early.

## Decision

1. **Threads need `loup build --runtime libos`.** `osInit()` installs the mutexes and the threads only if the runtime
   counts lists atomically (`sqlite.mutex.futex.listsCanBeShared`). Otherwise, and in the interpreter, the port is what
   C is with `SQLITE_THREADSAFE=0`: `threadsafe()` is 0, the mutexes do nothing, and the sorter's tasks run one after
   the other, with C's results.
2. **A mutex is an `int`,** the address of a cache line of mapped memory, 0 for none. Entering it is one atomic
   instruction, and a thread that has to wait sleeps in `futex`. It holds no Loup object, so passing it around counts
   nothing. mutex_noop.c's mutex is 8, as in C, and entering that one costs a comparison.
3. **`sqlite3_mutex_methods` is a class of closures,** `MutexMethods`, for `sqlite3_config(SQLITE_CONFIG_MUTEX)`
   (`mutexConfig`).
4. **C's mutexes are where C has them:** the connection's in every function of the API that takes it, MAIN, MEM, PRNG,
   PMEM and VFS1 (also `TEMPDIR`) as in the amalgamation, `unixBigLock`, and the two of the unix VFS's inodes. In Loup
   it reads `mutexEnter(db.mutex); defer mutexLeave(db.mutex);`. btmutex.c has nothing to do without shared caches.
5. **What only Loup needs to guard.** Module variables that held the object of the moment (the parse, the statistics
   being gathered, the object that `reveal()` handed over) are fields of the connection now, or gone: `as` gives an
   object its class back. Tables of the port that C does not have, such as the names of the functions' implementations,
   are frozen once `initialize()` is done, or are behind MAIN.
6. **System calls use memory of the thread.** The buffer for their structures and `errno` are found by the thread's
   number in a table (`sqlite.os.unixsys`).
7. **The sorter's threads are Loup threads** (`sqlite.mutex.threads`), as many as `PRAGMA threads` says, 0 unless it is
   set. `sqlite3FaultSim(200)` makes them run in turn, which the tests that compare every allocation with C do.
8. **`osInit()` may be called by several threads at once.** It has a `Mutex` of Loup's, as SQLite's do not exist yet.
9. **`Database` may be shared.** Each call waits for the one before. A transaction, `lastInsertRowid` and the error of
   the last call belong to the connection, so programs do better with a connection for each thread.

Left out: notify.c (`SQLITE_ENABLE_UNLOCK_NOTIFY` is off in the oracle's build, and it is for shared caches), the
mutexes of Windows, and `unixShmBarrier`'s mutex, which C takes "for redundancy" after the memory barrier.

## Consequences

- Loup made `--runtime libos` the default of `loup build` on x86-64 Linux on 2026-12-24. With such a Loup a plain
  `loup build` has threads; `--runtime libc` is the build without. The text above says "default" for the C library's.
- When the C library's runtime counts lists atomically, `listsCanBeShared` can say so, and nothing else changes.
- With one thread in the default build the mutexes cost less than 0.1% of the instructions. With `--runtime libos`,
  four threads that each fill and query a database in memory do in 6.5 seconds what takes one thread 16 to 17, on four
  cores. `CREATE INDEX` on 400,000 rows takes about 6.6 seconds with `PRAGMA threads = 3` and about 10 without.
- **`--runtime libos` counts atomically only for lists of numbers** (found 2026-12-26). Two threads that use the same
  `list[string]` crash there in some runs (14 of 20): `__loup_runtime_value_release_rc` and
  `__loup_runtime_clo_entry_release_1` load the count, subtract and store it. That is so for each list or dict whose
  elements are counted: strings, objects, lists. With a compare-and-swap in both, 20 of 20 runs are right.
- **The port does not do that** (checked 2026-12-27). A copy of the runtime reported each such subtraction on a list
  or dict that more than one thread had retained or released. In the tests of `tests/threads/`, which since then run
  the SQL corpus and the extensions in four threads too, there was none, though threads shared about 400,000 lists.
  Every variable of a module that holds such a list and changes after `initialize()` is behind a mutex, outside the
  shell, which has one thread. Constant tables are safe: Loup does not count lists that are literals of a module. A
  table that is built at run time and read without a mutex must be read by element (`gTable[i]`), as those of the
  functions are: `let t = gTable;` and `for (x in gTable)` would subtract at the end.
- Programs must keep to it as well: two threads may not use one `list[string]`, `Row` or `list[Value]` at the same time.
- The tests are in `packages/sqlite/tests/threads/`, a build of its own in `scripts/native-tests.py`.
- `ceil(-0.4)` is `0.0` in Loup's own runtime and `-0.0` in C: `sqlite.funcs.math` puts the sign back (ask B15).
