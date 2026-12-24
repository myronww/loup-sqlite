# 0008: The VFS is two interfaces, with files held by an `Sqlite3File`

**Status:** accepted, 2026-12-17 (E03 s1). The project owner chose to reach the b-tree through SQLite's in-memory
VFS (memdb.c) while real file I/O waits for loup's file handle (ask L1).

## Context

C SQLite reaches the platform through two tables of function pointers. `sqlite3_vfs` names a file system (open,
delete, access, full path, randomness, sleep, clocks), and `sqlite3_io_methods` is what an open file can do
(read, write, truncate, sync, size, locks, file controls, shared memory, memory mapping). A file is an
`sqlite3_file` whose first field points to its methods; each VFS extends the struct with its own fields
(`unixFile`, `MemFile`), and the caller allocates `szOsFile` bytes for it before `xOpen` fills them in. A file
whose `pMethods` is NULL is not open. Some methods may be NULL (`xDelete`, `xCurrentTimeInt64`, `xSectorSize`,
`xShmMap`, ...), and the core tests for that. Results come back through pointers (`int *pResOut`,
`sqlite3_int64 *pSize`, `void **pp`).

Decision 0001 put the platform behind three interfaces, of which the VFS is one, and the porting guide maps a
table of function pointers to an `interface` with one class per C implementation, as the page cache does
(`PcacheModule`, `PcacheInstance`).

## Decision

1. **`OsFile`** (in `sqlite.os.os`) is `sqlite3_io_methods`: an interface whose methods are C's without the `x`
   and without the file argument, implemented by the VFS's file class (`MemFile`), which holds the fields C
   adds to `sqlite3_file`. `version()` is the methods' `iVersion`; `hasShm()` says whether `xShmMap` is set;
   `isMemJournal()` says whether they are memjournal.c's, which C tells by comparing the methods pointer
   (`sqlite3JournalIsInMemory`), since an interface value cannot be tested for its class.
   A method C may leave NULL has the result C uses for NULL (`sectorSize()` returns
   `SQLITE_DEFAULT_SECTOR_SIZE`), or stops the program if the core never calls it for that VFS.
2. **`Sqlite3File`** is `sqlite3_file`: the object the caller owns, whose `pMethods` is `Option[OsFile]`. An
   open sets it, a close clears it, and `None` is a file that is not open, as in C. The caller charges
   `szOsFile` for it (decision 0005), as `sqlite3OsOpenMalloc` and the pager allocate it.
3. **`Sqlite3Vfs`** is `sqlite3_vfs`: a class with C's data fields (`iVersion`, `szOsFile`, `mxPathname`,
   `pNext`, `zName`, `pAppData`), the methods as a `VfsMethods` interface, and a `has` flag for each method C
   allows to be NULL. The registered VFSes are a list linked by `pNext`, as in C.
4. **Out-parameters are small classes:** `IntOut` (`int *`, `sqlite3_int64 *`), `FloatOut` (`double *`),
   `TextOut` (a `char *` buffer filled in, or a `char **` set), `BufOut` (`void **` into a byte buffer: the
   `ByteBuf` and the offset) and `ShmOut` (a page of shared memory, decision 0013). Tuples are not used for them, so a class value never passes through tuple
   destructuring (loup bug B6).
5. **File controls** take an `FcntlArg`, which holds what the `void *` points to for each operation: an integer
   (`sqlite3_int64 *`, `int *`), text in or out, or a list of texts (`SQLITE_FCNTL_PRAGMA`). An operation the
   port does not have yet stops the program, naming it.
6. **Filenames** are `list[uint8]` in C's layout: a name, its terminator, and for a database the URI parameters
   and the journal and WAL names after it, so `sqlite3_uri_parameter` and the VFS read them as C does.
7. **No dynamic loading:** `xDlOpen`, `xDlError`, `xDlSym` and `xDlClose` are not ported (loadable C
   extensions are out of scope, docs/ROADMAP.md), nor are `xSetSystemCall`, `xGetSystemCall` and
   `xNextSystemCall`, which only os_unix.c's tests use.

## Consequences

- memdb.c, os_unix.c and the Helios VFS each become one class implementing `OsFile` and one `Sqlite3Vfs`;
  memjournal.c's `MemJournal` implements `OsFile` only. A journal spills to disk by opening the real file into
  the `Sqlite3File` that holds it (C opens it over the same memory), so a `MemJournal` keeps a link to that
  holder until it closes or spills. The pager and the WAL call only the `sqlite3Os*` wrappers of `sqlite.os.os`.
- The pager and the b-tree were ported and tested against the memdb VFS before a file-backed VFS existed. The
  default VFS (`unix`) came with E03 s2, on system calls of its own (decision 0013).
- The mutexes C takes in memdb.c and os.c come with the mutex epic (E04); until then the port is single-threaded,
  and the calls are marked where they go.
