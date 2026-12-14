# Asks to other projects

Requests the port needs from the loup and helios projects. Each is filed as a LinkAI ask (`linkai_bot.py ask
<project> ...`) by the loup-sqlite lead once that project approves the liaison request. Status is kept here.

| # | To | Roadmap task | Status |
|---|---|---|---|
| L1 | loup | wi_CDDH7DEVQCQW | drafted; liaison request ar_GT6AB77N1WBJ pending |
| L2 | loup | wi_YJT7GZFPMSHS | drafted; liaison request ar_GT6AB77N1WBJ pending |
| L3 | loup | wi_19JQ6DEAVWJS | drafted; liaison request ar_GT6AB77N1WBJ pending |
| H1 | helios | wi_DYJ4MCGNPEAD | drafted; liaison request ar_FNZ98VQANTFQ pending |

## L1: Random-access file I/O, durability, locking and fast byte buffers

loup-sqlite is porting SQLite to pure hosted Loup (`host.native`). Its VFS needs, from the hosted stdlib on every
native lane (libos and libc):

- a file handle opened read-write, with create, exclusive-create and read-only modes;
- `pread`/`pwrite`-style reads and writes at an offset, and file size;
- `fsync` and `fdatasync`, `ftruncate`, and fsync of a directory after creating a file;
- POSIX byte-range advisory locks (`fcntl F_SETLK`/`F_GETLK`: shared and exclusive, test without blocking);
- delete, access and full-path functions on paths.

`sys.contract` declares part of this, but only as an interface. For byte buffers: a `memmove`-class bulk copy
within and between `list[uint8]`, and big-endian 16/32/64-bit load/store on `list[uint8]`. Measured on 1.36.1
native: about 11.7 ns per byte moved and about 80 ns per 32-bit get+put pair (loup-sqlite `bench/bytes`).

## L2: Threads, mutexes and atomics for a library

SQLite's mutex subsystem and its sorter worker threads need: a general mutex (not `Mutex[int]` only), a recursive
mutex, condition variables or futex-style wait/wake, `Thread` create/join usable from a library, and 32/64-bit
atomics with load/store/CAS. `sync.mutex`, `sync.thread` and `sync.atomic` are absent in 1.36.

## L3: File-backed and shared memory mapping (optional)

To support `PRAGMA mmap_size` and a WAL index shared across processes (`-shm`): `mmap` of a file region (read-only
and shared read-write), `munmap`, and access to the mapped bytes as a byte buffer. Without it the port runs WAL in
`locking_mode=EXCLUSIVE` only.

## H1: Running hosted Loup programs and a SQLite VFS on Helios

loup-sqlite proposes (decision 0001) that Helios runs hosted Loup programs through a Helios libOS seam, the per-OS
layer the Loup runtime already uses for Linux and bare QEMU. It needs:

- agreement on who builds the Helios seam (`__loup_seam_os = "helios"`; loup-llvm accepts only `"none"` and
  `"linux"` today), over `sys_vm_map` with a freeing allocator (rt's `rtFree` is a no-op);
- for the SQLite VFS: path-based open, pread/pwrite, fsync, ftruncate, file size, and delete in userspace;
- **RangeLock (syscall 85)** exposed to userspace with shared and exclusive modes, to implement SQLite's
  SHARED/RESERVED/PENDING/EXCLUSIVE locks;
- **cross-process shared memory** for the WAL index (else WAL runs in exclusive mode only);
- futex wait/wake and thread create/join for the mutex layer, and monotonic and wall clocks.
