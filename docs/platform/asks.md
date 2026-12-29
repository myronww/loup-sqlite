# Asks to other projects

Requests the port needs from the loup and helios projects. Each is filed as a LinkAI ask (`linkai_bot.py ask
<project> ...`) by the loup-sqlite lead once that project approves the liaison request. Status is kept here.

| # | To | Roadmap task | Status |
|---|---|---|---|
| L1 | loup | wi_CDDH7DEVQCQW | filed 2026-12-13 as ak_XPWWY460NSZS; **accepted** 2026-12-13, after loup's bug burn-down |
| L2 | loup | wi_YJT7GZFPMSHS | filed 2026-12-13 as ak_ZZMN9PMH3QSE; **accepted** 2026-12-13, after loup's bug burn-down |
| L3 | loup | wi_19JQ6DEAVWJS | filed 2026-12-13 as ak_QTEGTDTZ14GT; **accepted** 2026-12-13, after loup's bug burn-down |
| B1 | loup | (bug) | filed 2026-12-13 as ak_KK43KH59X70D: destructuring assignment is a silent no-op; worked around, and `scripts/test.sh` refuses it |
| B2 | loup | (bug) | **fixed** on loup main 2026-12-14; accepted 2026-12-13 as loup#2901 (ask ak_9T1V5PHTQVJC), in loup's burn-down: a const list of consts imported through an intermediate module reads empty in the interpreter (native is right); generated tables hold numbers instead |
| B3 | loup | (bug) | filed 2026-12-13 as ak_WBEY0C6Z69GH: `bnot` of a `wrapping uint64` with the top bit set overflows in the interpreter (native is right); printf negates as `0 - v` instead |
| B4 | loup | (bug) | **fixed** on loup main 2026-12-14; accepted 2026-12-14 as loup#2906 (ask ak_B9BMK35SKRV1): while a finalizable instance is live, the self-hosted interpreter faults (IndexError) in a function that reassigns a `float` local (native and Stage0 are right); memory charges are released explicitly instead of by `finalize()` |
| B5 | loup | (bug) | filed 2026-12-14 as ak_4JY38CDR4DKA; **fixed** on loup main 2026-12-14 (loup#2907), in the next release: natively, a class instance stored into a local `Option` of an interface type (`r = Some(i)`, `i` bound by `match`) takes no reference, so it is freed with the value matched (a local of a `safe {}` block, or a call's result); `pcache1`'s module `create` returns `Some(i)` from inside the match instead |
| B6 | loup | (bug) | filed 2026-12-14 as ak_KSKZKZDK50VT: natively, a class value bound by tuple destructuring (`let (rc, p) = f()`) is lost when stored in a list or `Option` (read back as freed memory); the tuple is used whole (`t.0`, `t.1`) where such a value is kept |
| B7 | loup | (bug) | filed 2026-12-14 as ak_P6DHJXPR2WAH: `modifier func` in an `interface` does not parse, though the spec allows it; interface methods are declared plain and implemented by `modifier` methods (both lanes accept that) |
| B8 | loup | (bug) | filed 2026-12-14 as ak_A4AWT06P4GZ1: natively, `Some(f)` of a capturing closure that arrived as a parameter takes no reference, so the closure is freed with the caller's value and calling it segfaults; callbacks that are kept are stored in plain `fn` fields with a no-op default, not `Option[fn]` |
| B9 | loup | (bug) | filed 2026-12-14 as ak_WDMTNQTEMGWW: in the interpreter, `bnot` of the smallest int64 raises an overflow (the result fits); `~i` of a negative `i` is written `-(i + 1)` |
| B10 | loup | (bug) | filed 2026-12-14 as ak_F9N54AYT8KQG: a struct holding a list copies the list when it becomes an enum payload and, natively, never frees the copy (memory grows with each payload); the interpreter copies the list at every by-value copy. `Token` is an immutable class over a `ByteBuf`, not a struct |
| B11 | loup | (bug) | filed 2026-12-14 as ak_JXFCB6ZGMVP9: natively, `p = Some(b)` into a local `Option` declared outside the block that made `b` (an `if` or loop body) leaves `p` on freed memory once the block ends, seen when `b`'s `list[Class]` field had been pushed to (both profiles; the interpreter is right). Likely B5's cause without an interface. `srcListAppend` makes its list at the top level and returns `Some(l)` |
| B12 | loup | (bug) | filed 2026-12-16 as ak_3KTXRWHJR2QE; accepted as loup#3110, **fixed** on loup main 2026-12-24: natively, a generic method that stores its `Option[T]` parameter as given takes no reference to the object, which is freed once the caller's reference goes. `Hash[T].insert` rewraps it (`match (data0) { Some(x) => { data = Some(x); } ... }`) |
| B13 | loup | (bug) | filed 2026-12-16 as ak_237PT7WSX77Z: natively, a function that stores a list parameter into a field as given takes no reference to it, so the list is freed twice ("free(): invalid pointer"); the interpreter is right. `initCallback` stores a copy (`copyRow`) |
| B14 | loup | (bug) | found 2026-12-24; filed already as loup#4082, still open 2026-12-27, with a [comment](reports/comments.md) of ours on a fix for libOS that was tried: the runtime for the C library counts the references to lists and dicts without atomic instructions (`(*rc)++` in `hosted_managed_runtime.c`; loup's roadmap has it as RR-S5 item 1), so threads that read the same list free it too early. The port turns its threads off on that runtime (decision 0016). The libOS runtime is right for lists of numbers only: two threads that use one `list[string]` crash there too (14 of 20 runs with the port's Loup, 12 of 20 with main of 2026-12-26). The port's threads do not share such a list (checked 2026-12-27, decision 0016) |
| B15 | loup | (bug) | found 2026-12-24; **filed** 2026-12-27 as loup#4528 ([text](reports/04-libos-negative-zero.md)): with `--runtime libos`, `core.math`'s `ceil(-0.4)`, `trunc(-0.4)` and `floor(-0.0)` give 0.0, not -0.0 as on the C library's; `sqlite.funcs.math` puts the sign back |
| B16 | loup | (bug) | found 2026-12-24; **filed** 2026-12-27 as loup#4529 ([text](reports/05-global-mutex.md)): natively, calling `lock()` on a module variable declared `Mutex[int]` does not lower (E_OWN_UNKNOWN_TYPE); a local with a declared type (`let lock: Mutex[int] = gLock;`) does |
| B17 | loup | (bug) | found 2026-12-24; filed already as loup#2065, still open 2026-12-27, with a [comment](reports/comments.md) of ours. Some circles of imports are not reported, those where a module on the circle imports one outside it first (`sqlite.db` → `sqlite.os.os` → `sqlite.mem.malloc` → `sqlite.db`). The modules on it and behind it drop out of loup-llvm's order, so functions of one name in two of them are merged and calls go to the wrong one, or a call to `name__M<n>` does not lower. `scripts/check-cycles.py` looks for such circles |
| B18 | loup | (bug) | found 2026-12-24; **fixed** on loup main by 2026-12-26 (1afbd51b3), never filed: natively, `let r = h.p; h.p = None; return r;` in a method, with `p` a field of the type `Option` of an interface, gives a freed object: `r` takes no reference (an `Option` of a class does; the interpreter is right). `Fts5Cursor.getAuxdata` returns `Some(x)` from a `match` on the field instead |
| B19 | loup | (bug) | found 2026-12-24; partly **fixed** on loup main by 2026-12-26 (1afbd51b3); what is left was **filed** 2026-12-27 as loup#4530 to loup#4533 and in [comments](reports/comments.md) on loup#2194, loup#1433 and loup#1465; the variable without a value is **fixed** too by then (loup#4304), as is `[c] + old` (loup#4274): the native build does not release every value. `l.o = this.at(0).o`, where `at` returns a class instance and `o` is an `Option` of a class, never releases what `at` returned (a local for it does not leak); `var r: C;` without a value, assigned once in each branch of an `if`, keeps a reference too many (`let r = if (b) { .. } else { .. };` does not). `sqlite.ext.fts5` avoids both. An enum that a function returns out of a list (`return p.minor[i]`) is not released either: `parse/actions` reads the list itself. `Minor.OnUsing(ex(p, 0), None)`, whose first field is the `Option` of a class that `ex` returns, keeps that object (a local for it does not), and in a generic class so does `var data: Option[T] = None;`, assigned and then stored (`Hash.insert`). Most of the others are about a list, an `Option` of one or a tuple that is used without having a name; the table "Values that the native build does not release" of [the porting guide](../porting-guide.md) has each form with the one that works. Two that are not about lists: `for (ch in s)` over a string keeps each character that is not ASCII, and a closure in a field is not released when another one takes its place |
| B20 | loup | (bug) | found 2026-12-25; lists and tuples **fixed** on loup main by 2026-12-26 (1afbd51b3); an `Option` of a class was **filed** 2026-12-27 as loup#4527 ([text](reports/03-interface-option-result-leak.md)): natively, the `Option` or list that a method called through an interface returns is never released, whatever the caller does with it (a class instance is, and so is the result of the same method called on the class). It leaked each page that the page cache handed out: `PcacheInstance.fetch` returns a page with a negative number instead of None, and `PcacheModule.create` sets an object |
| B21 | loup | (bug) | found 2026-12-25; **fixed** on loup main by 2026-12-26 (1afbd51b3), never filed: natively, a program's own class named `Mem` is taken for the prelude's: a class with a field `Option[Mem]` never releases what the field holds (`class Mem { pub new() {} } class H { pub var p: Option[Mem] = None; pub new() {} }`, then `h.p = Some(Mem())`); any other name works. The port's `Mem` is therefore `MemCell` |
| B22 | loup | (bug) | found 2026-12-25; **filed** 2026-12-27 as loup#4526 ([text](reports/02-interface-argument-leak.md)); the other method must also be called somewhere. The two more at the end are **fixed** on loup main by 2026-12-26 (1afbd51b3): natively, whether a call through an interface, or of an overridden method, lends its list, string and dict arguments is decided by the bare name of the method over the whole program. If any class has a method of that name with another number of parameters, or without such a type in that place, the caller never releases what it passes: `VtabMethods.update(argv)` leaked each row because `Backup.update` takes no list. B20 may be the same, for results. `scripts/check-method-names.py` finds such names. Two more in the same family: a function that hands its own list parameter to a method of an interface, and a closure that captures its function's own list parameter, never release it (`let b = a;` first helps in both) |
| B23 | loup | (bug) | found 2026-12-25; a [comment](reports/comments.md) of ours on loup#4310, which has the same crash, since 2026-12-27; the `match` form is **fixed** on loup main by 2026-12-26 (1afbd51b3): natively, `z + w` crashes (in `__loup_runtime_list_retain`) if `z` is a list that has its type only from `o.unwrap()`, from an `if` or `match` over an `Option`, or from a tuple (`let z = o.unwrap(); let y = z + w;`, `let (rc, z) = f();`). With the type written out (`let z: list[uint8] = o.unwrap();`), or from a function, a parameter or an element of a list, it is right, and so is the interpreter. Such a `match` can also give a list that is freed too soon: RBU crashed so once (2026-12-26). The port has no such place |
| B24 | loup | (bug) | found 2026-12-28; filed as loup#4645 ([text](reports/12-enum-of-match.md)), and still there at 082df382c: loup-llvm stops with an internal error ("hands the frame enum block .. to `__loup_runtime_val_retain`") if an enum that a `match` value chose (`let a = match (o) { Some(n) => Arg.Int(n), None => Arg.Int(0) };`) goes in a list literal. A function that returns the enum works: `unixLogError` calls `textArg` |
| H1 | helios | wi_DYJ4MCGNPEAD | filed 2026-12-13 as ak_X63220X6F19A; **accepted** |

## Loup's answer (2026-12-13, thread msg_9JDZMN01JEYP in #loup/coordination)

- **Usable today:** `Thread`, `Mutex` (holds an `int`; works as a plain lock) and `Atomic` (64-bit, seq-cst) are
  built-in names on both native routes; `io.fs.remove`, `exists` and `canonical` work on both routes.
- **The blocker:** the file handle exists only on the libos route, and `--lib` builds only on libc. The maintainer
  decided to port `io.fs` `FileHandle` and `io.buffer` to the default libc runtime.
- **Order of work:** route, then the full file handle (read-write, create, exclusive, truncate, pwrite), then bulk
  byte copy and big-endian load/store, then fsync and byte-range locks, then condition variable, recursive lock
  and 32-bit atomics, and mmap last. It starts after loup's open-issue burn-down, spec first.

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
