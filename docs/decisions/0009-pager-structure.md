# 0009: The pager's types, and what it leaves to later epics

**Status:** accepted, 2026-12-17 (E06 s1).

## Context

pager.c sits between the page cache below it and the b-tree, the WAL and the backup above or beside it, and its
structures point at all of them: a page header (`PgHdr`) points at its pager and carries the b-tree's per-page
object (`MemPage`, in the `nExtra` bytes after the header); the pager points at its WAL and at its backups. C
resolves this with forward declarations and casts from `void *`.

Loup rejects import cycles between modules, and a value held as an interface cannot be turned back into its
class. `sqlite.pager.pcache` (the page cache, already ported) is below the pager, and the b-tree is above it.

The oracle's build also compiles memory-mapped I/O (`SQLITE_MAX_MMAP_SIZE` > 0), where a page is a pointer into
the mapping instead of a buffer of its own.

## Decision

1. **`PgHdr.pPager` is the interface `PagerOps`** (in `sqlite.pager.pcache`), which `Pager` implements. It has
   the pager functions that C calls with only a page and that need the pager: `sqlite3PagerWrite`,
   `sqlite3PagerDontWrite` and `sqlite3PagerUnrefPageOne`. The port keeps C's signatures for them
   (`pagerWrite(pPg)`); inside pager.c's port, the static functions that take only a page in C
   (`pager_write`, `subjournalPage`, `readDbPage`, ...) take the pager as their first parameter.
2. **`PgHdr.pExtra` is the interface `PageExtra`**, `None` for a page that has just entered the cache (C zeroes
   the first 8 bytes of the extra space). It declares what code outside the b-tree does with those bytes (byte 0
   is `MemPage.isInit`). The b-tree makes its `MemPage` implement it and stores it there; how the b-tree gets its
   own class back from a page is decided with the b-tree (E08). `sqlite3PagerOpen` keeps `nExtra`, which only
   sizes the cache's memory accounting.
3. **Callbacks are closures:** the busy handler is `fn(): int` (C's function and its argument), the page
   reinitializer `fn(PgHdr): void`, the cache's stress callback `fn(PgHdr): int` capturing the pager. `xGet`
   (the routine that fetches a page) is a number naming the routine.
4. **The backup** is the interface `PagerBackup` (`update`, `restart`), which backup.c's port
   (`sqlite.api.backup`) implements; `sqlite3PagerBackupPtr` becomes a getter and a setter. Its `reveal` gives
   that module its own class back, as decision 0010 does for the b-tree.
5. **The WAL:** the pager's WAL code is ported now, against `sqlite.pager.wal`. Until wal.c is ported (E07)
   that module only declares the functions and stops the program if one runs. No WAL is opened before then
   without an explicit `journal_mode=WAL`, which `sqlite3PagerOpenWal` only allows on a VFS with shared memory
   or in exclusive locking mode.
6. **Memory-mapped pages are not ported.** A page is a `ByteBuf` (decision 0002) and cannot alias a mapping, and
   loup has no `mmap`. `getPageMMap`, `pagerAcquireMapPage`, `pagerReleaseMapPage` and `pagerFreeMapHdrs` are
   left out; `bUseFetch` is never set, so the pager behaves as C does with `mmap_size` 0 (its default). The pager
   still records the limit and sends `SQLITE_FCNTL_MMAP_SIZE` to the VFS.
7. **Memory accounting** (decision 0005): the pager charges what `sqlite3PagerOpen` allocates in one block
   (the `Pager`, the `PCache`, the three file objects and the names), its temporary page, its savepoint array
   and its bitvecs, with the sizes of the C structures.
8. **Tests:** the memdb VFS keeps its journals in memory, never has a hot journal and never locks out another
   connection, so it cannot exercise the journal file, recovery or lock contention. The oracle and the port's
   tests therefore each get the same small VFS of named in-memory files (`kvfs`), which records every call. The
   pager is compared on its results and on the exact sequence of file operations it makes, bytes included.
   The cases are commands in `oracle/kat/pager.cases`, written by `oracle/kat/pager-cases.py`; each must also
   run clean in a build of the oracle with `SQLITE_DEBUG` (the pager's assertions reject sequences of calls the
   b-tree never makes) and under AddressSanitizer. Some cases are sweeps: a scenario run once for every call it
   makes to the VFS, with that call failing, and once for each of a series of heap limits. A command that may
   not follow a failure (writing a page that could not be fetched, committing outside a transaction) is skipped
   by a rule that the oracle and the test share. The pages a pager hands to a backup are compared by
   `backup.cases` (E22); this oracle only shows when a backup is restarted. The VFS can also make one file control fail,
   answer that a file was moved, treat a name as a symbolic link and let a file vanish when it is looked for,
   each on command.

9. **Names:** pager.c's static functions keep their C names; a public `sqlite3PagerFoo` is `pagerFoo`. Four
   statics would then collide with a public function and end in `Static`: `pagerPagecountStatic`,
   `pagerExclusiveLockStatic`, `pagerOpenWalStatic` and `pagerOpenSavepointStatic`.
10. **What the pager needs from above it** comes without importing it. `sqlite3_uri_parameter`,
    `sqlite3_uri_boolean` and pragma.c's `getSafetyLevel` are in `sqlite.util.uri`, which main.c's and
    pragma.c's ports will use; the filename they take is the database's (the pager keeps its three names as
    separate lists, so there is no walking back from a journal's name to the database's). The statement that
    `sqlite3PagerCheckpoint` runs to start a read transaction on every attached database is a hook,
    `installStartTransactions`, which the layer that has `sqlite3_exec` installs. The WAL's part of a
    savepoint (`aWalData`) is `WalSavepointData`, declared by `sqlite.pager.wal`.
11. **Cycles of references.** The pager owns its cache and the cache's stress callback captures the pager, so
    `PCache.close` drops the callback; a savepoint that is destroyed drops its bitvec. Both are marked "Not in
    C" where they happen.

## Consequences

- The b-tree's port calls the pager with C's signatures.
- E07 replaces `sqlite.pager.wal`'s body; nothing in the pager changes then.
- `PRAGMA mmap_size` will be accepted and have no effect. Whether to align the oracle's build with that
  (`-DSQLITE_MAX_MMAP_SIZE=0`) or to port mapping later is a scope question for the project owner.
- The bitvec port (`sqlite.util.bitvec`) now charges its nodes, because the pager depends on its allocations
  failing as C's do.
- Until E07 the code that only runs with a WAL open is ported but not run: `pagerUndoCallback`,
  `pagerRollbackWal`, `pagerWalFrames`, `pagerBeginReadTransaction`, `pagerWalCallback`,
  `pagerExclusiveLockStatic`, `pagerOpenWalStatic`, `pagerCloseWal` and the WAL branches of the other
  functions. E07's tests must cover them.
- Two paths cannot be put in a case because C's own assertions reject them in a debug build: moving a page
  onto one that is still referenced (`SQLITE_CORRUPT`), and closing an in-memory database inside a
  transaction.
