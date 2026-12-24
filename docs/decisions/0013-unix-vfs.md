# 0013: The unix VFS makes system calls itself

**Status:** accepted, 2026-12-24. Found while porting os_unix.c (E03 s2).

## Context

os_unix.c calls the C library for positioned reads and writes, `fsync`, `ftruncate`, byte-range locks (`fcntl`) and
shared memory (`mmap`). Loup's standard library has none of them (docs/platform/loup-1.36-findings.md). Its file handle,
promised for the C runtime (ask L1), would bring positioned I/O, but neither locks nor shared memory, without which two
processes cannot share a database. A shim in C would work on one of Loup's two native runtimes only, and is a file of C
in a port to Loup (decision 0003).

Loup has inline assembly on both native runtimes.

Processes that have a database in WAL mode open share the wal-index, whose fields C reads and writes in place, with
memory barriers between them. A `ByteBuf` (decision 0002) is a list of the process: it cannot be that memory.

## Decision

1. **`sqlite.os.unixsys` makes the system calls**, with the `syscall` instruction. Its functions do what the C library's
   do for os_unix.c: they return -1 and set `errno()`. **`sqlite.util.rawmem` loads and stores memory at an address.**
   These two modules, and nothing else, hold the assembly. They are for Linux on x86-64; another kernel or processor
   needs its own version of both.
2. **`sqlite.os.unix` is os_unix.c**: one file class with a locking style (C: a table of methods for each), the lists of
   inodes and of shared memory nodes, and four VFSes: `unix`, `unix-none`, `unix-dotfile` and `unix-excl`.
3. **A page of the wal-index is a `ShmPage`:** an address in mapped memory or, for a VFS inside the process and for a log
   in exclusive mode, a `ByteBuf`. `xShmMap` gives one, and wal.c's port reads and writes it with `shmGet4`, `shmPut4`
   and the like, so what other processes store is seen as in C. `memoryBarrier()` is the `mfence` instruction.
4. **`osInit()` registers the VFSes, and the program calls it**, before `initialize()`. C's `sqlite3_initialize` calls it
   itself. The port also runs in Loup's interpreter, which has no system calls, and on Helios, which has another VFS, so
   the core does not import this one. `osInit()` also gives the random number generator its seed from the VFS; without it
   the seed is zeros. memdb gets the VFS below it, for randomness and the clock, if `osInit()` came first.
5. **Database files are not mapped** (decision 0009): `xFetch` gives nothing. `SQLITE_FCNTL_MMAP_SIZE` and `PRAGMA
   mmap_size` keep and report the limit as C does.
6. **Tests make a system call fail with `setSysFault`** in place of `xSetSystemCall` (decision 0008).

Left out: messages to `sqlite3_log` (E24), the mutexes (E04), and what the build leaves out: locking styles of other
systems, `SQLITE_ENABLE_SETLK_TIMEOUT`, batch atomic writes of F2FS, loadable extensions.

## Consequences

- The port and C SQLite can use a database at the same time, in both journal modes. `oracle/procs.py` checks it with
  random scripts for two processes.
- The unix VFS runs in native builds only. Its tests are in `packages/sqlite/tests/native/`, which
  `scripts/native-tests.py` runs and `loup test` does not.
- When Loup gets a file handle with locks and shared memory, only `unixsys` and `rawmem` change.
- As in C, a program must not open a database file by other means while SQLite has it open: closing any descriptor of a
  file drops the locks that the process has on it.
