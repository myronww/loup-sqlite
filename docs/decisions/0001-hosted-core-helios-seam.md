# 0001: Write the port in hosted Loup; reach Helios through a libOS seam

- Status: proposed (2026-12-14). It becomes accepted when the helios and loup asks are answered.
- Roadmap task: wi_XVJ180BHR43R ("Decide how one codebase targets host.native and freestanding")

## Context

The port has to serve two kinds of program:

1. **Loup programs on Linux and macOS**, written in the hosted modes (`host.dual`, `host.native`), with ARC,
   exceptions, `list`/`dict`/`string`, and `loup.db`.
2. **Helios userspace**, which today is written in `freestanding` Loup: raw `uint64` addresses with
   `peekAbs`/`pokeAbs`, a bump allocator whose `rtFree` is a no-op, and no classes, collections or exceptions.

Three ways to cover both were considered:

| Option | What it means | Verdict |
|---|---|---|
| A. Freestanding-style core | Write all ~150k lines of the port the way Helios rt is written: integers, structs, `buffer[T, N]`, `Result`, raw addresses | Rejected. It is C without C's tools: no pointers, no growable collections, no exceptions and no strings, for the largest part of the work. Host programs would have to use the same raw-address API. |
| B. `portable` core | Write the core once in `portable` mode, compiled in each importer's mode | Rejected. `portable` allows no heap state, and SQLite is heap state. |
| C. Hosted core, Helios through a libOS seam | Write the port in hosted Loup. Helios runs hosted Loup programs through a Helios **libOS seam**, the per-OS layer the Loup runtime already uses for Linux and for bare QEMU | **Chosen** |

## Why option C works

Loup's self-hosted native runtime is split into a portable core (`libos_core.loup`: heap, strings, lists,
dicts, ARC, float rendering) and a per-OS **seam** (`source/runtime/libos/RUNTIME-SEAM.md` in the loup repo). The
seam supplies about 13 primitives: memory (`brk`), read/write/open/close, exit, raw loads and stores, atomics, plus
the file, process and clock services. Porting the runtime "means re-authoring only the seam": the emulated QEMU seam,
which runs with no OS at all, is about 340 lines. A seam declares its OS with `pub const __loup_seam_os`, which today
accepts `"none"` and `"linux"`.

A Helios seam over Helios syscalls (`sys_vm_map` for memory; open/read/write/pread/pwrite/fsync/ftruncate; futexes;
clocks; RangeLock) would let **any** hosted Loup program run in Helios userspace, the SQLite port included. That
benefits Helios beyond SQLite too.

## Consequences

- The port is idiomatic hosted Loup (`host.native` modules, `.lphc`, so `unique class` and `Volatile` stay
  available), with platform code only behind three interfaces: **VFS**, **mutex** and **allocator/memory**. No hosted
  stdlib call is made outside those interfaces, so the VFS for Helios can call the Helios seam's services directly.
- **Asks follow from this decision:**
  - to **helios** (wi_DYJ4MCGNPEAD): a Helios libOS seam (or agreement that loup builds one), and the Helios VFS
    primitives: path-based open, pread/pwrite/fsync/ftruncate, RangeLock exposed to userspace, cross-process shared
    memory for the WAL index, and a freeing allocator under the seam's `brk`;
  - to **loup** (wi_CDDH7DEVQCQW and wi_YJT7GZFPMSHS): `__loup_seam_os = "helios"` accepted by loup-llvm, and the hosted
    stdlib file and thread primitives the VFS and mutex layers call.
- **Fallback.** If neither project takes on the seam, the Helios VFS still sits behind the same VFS interface. Only
  the backing implementation changes; the port's core is unaffected.
