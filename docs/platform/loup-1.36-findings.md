# Loup 1.36 platform findings for the SQLite port

Measured on 2026-12-14 with the official Loup Lite 1.36.1 toolchain (x86_64 Linux), in the interpreter
(`loup run`) and in a native build (`loup build`, self-hosted loup-llvm + loup-llbe). Both gave identical output.
The probes live in `probes/`; rerun them on each new Loup release:

```sh
cd probes/ints   && loup run main.loup | diff - expected.txt
cd probes/floats && loup run main.loup | diff - expected.txt
```

## Integers (roadmap task wi_F73WFVR8C53T, resolved)

| SQLite needs | Loup 1.36.1 | Verdict |
|---|---|---|
| 64-bit add/sub/mul with overflow detection (`sqlite3AddInt64`, `sqlite3SubInt64`, `sqlite3MulInt64`) | `int64.checkedAdd/Sub/Mul` return `None` on overflow | **Available**: port these directly |
| Modular arithmetic for checksums, hashes, PRNG (WAL checksums, ChaCha20, FNV) | `wrapping uint32` / `wrapping uint64` types; `T.wrappingAdd` | **Available** |
| Plain arithmetic that must never overflow silently | every integer op is checked; overflow raises `NumericOverflowError` (a panic in freestanding) | **Available**: stricter than C; overflow is a port bug, not UB |
| C integer division and remainder | `/` truncates toward zero and `%` matches C (`-7/2 = -3`, `-7%2 = -1`); `//` floors | **Matches C** |
| Shifts, masks, narrowing to bytes (varints, big-endian page fields) | `<< >> & \| ^`, `x as uint8` (checked) | **Available** |
| Reinterpret signed as unsigned (`(u64)i64`) | `x as wrapping uint64` | **Available** |

Porting rule: every C expression that relies on unsigned wraparound must use a `wrapping` type or a
`wrapping*` call. Everything else stays checked, so any overflow trap points at a translation error.

## Floats (roadmap task wi_X9N5JH9QB33J, resolved)

| SQLite needs | Loup 1.36.1 | Verdict |
|---|---|---|
| Correctly rounded text-to-double (`sqlite3AtoF`) | `system.text.parseFloat` is correctly rounded, including `2.2250738585072011e-308`, subnormals (`1e-320`), and round-half-even at 2^53+1; overflow gives `inf` | **Available**: it can check the port's own `sqlite3AtoF` |
| IEEE-754 bit access (`sqlite3FpDecode`, record serial type 7, `REAL` storage) | `reinterpret[float, uint64]` / `reinterpret[uint64, float]` under `@unsafe` | **Available** |
| `%!.15g`, `%.17g` and `%e` rendering for `REAL` to text, `printf()` and `quote()` | `str(f)` gives shortest round-trip digits but always in positional form (`1e300` prints 301 digits, `1.0` prints `1`) | **Not available**: port SQLite's `sqlite3FpDecode` and the printf `%g`/`%e` paths (E01 task "Port number-to-text conversion") |
| Math library (`sin`, `exp`, `log`, `pow`, ...) | `core.math`; the 2026-12-11 Loup decision makes it correctly rounded on every lane | **Available** |

## Capability inventory (Loup 1.36.0 skill reference and repo survey)

| Area | State in 1.36 | Port impact |
|---|---|---|
| Positioned file I/O, fsync, truncate, byte-range locks | Hosted `io.fs` has whole-file and append operations; a `FileHandle` (read and append, async `readAt`, size) exists only with `--runtime libos`; `sys.contract` is an interface only. No fsync, truncate, range locks or pwrite anywhere | The unix VFS makes the system calls itself, with inline assembly (decision 0013); ask L1 accepted by loup: loup will port `FileHandle` to the libc runtime |
| Threads, mutexes, atomics | `Thread`, `Mutex` and `Atomic` are built-in names (no import) on both native routes: `Mutex` holds an `int` but works as a plain lock, threads return `int` and capture only Sendable values, `Atomic` is 64-bit seq-cst. Missing: recursive mutex (re-entry is a fault), condition variable, 32-bit atomics | E04 has a mutex of its own on `futex` (decision 0016). Only `--runtime libos` counts the references to a list atomically, so only there may threads share SQLite (ask B14) |
| File-backed and shared mmap | None | The unix VFS maps the wal-index with a system call of its own, and database files are not mapped (decision 0013). Ask to loup (wi_19JQ6DEAVWJS) |
| Environment variables | `system.env.get` has no implementation in native builds (loup#1119) | `sysGetenv` reads `/proc/self/environ` |
| Pointers | None in hosted modes; `reinterpret` and raw loads/stores exist only in the libOS seam | Pages, cells and records live in byte buffers (E0P task wi_1CD0AEGTQ59D) |
| Freestanding mode | No exceptions, no growable collections, no heap without `@allocator` | The SQLite core is **not** written freestanding; see `docs/decisions/0001-hosted-core-helios-seam.md` |
| `portable` mode | No heap state | Cannot hold the core; fine for pure helpers |
| C FFI | `extern native "sqlite3"` in native builds | Works on the libc runtime with a C shim for out-parameters and `char *` (`probes/ffi`); not interpreted, not on libos. Decision 0003 |
| Package dependencies | Path dependencies, resolved by `loup build`/`loup check` but not `loup run` | Tests run through `loup test` inside the package |
