# 0003: No interim driver over the C library

**Status:** proposed, 2026-12-13. Roadmap task wi_VDZ9AMW749SP (E0P/s2).

## Question

Should loup-sqlite ship a stopgap `loup.db.sqlite` driver that calls the system's C SQLite library through
`extern native`, so host Loup programs get a database before the pure port lands (E24, around May 2027)?

## What was measured

`probes/ffi` (Loup 1.36.1, `host.native`, libc runtime) opens an in-memory database, prepares a statement,
binds an integer and a float, steps it, reads integer, float, UTF-8 text and type results, then finalizes and
closes. Every value matches C. The probe runs in `scripts/test.sh` against the oracle's own `sqlite3.o`.

It works today, with these limits:

- **It needs C of its own.** Hosted Loup has no way to read memory behind a C pointer: `native.ffi` (`ptrAdd`,
  `PinnedRef`, `OwnedHandle`) is specified but not built, and the raw-memory intrinsics are freestanding-only.
  So an out-parameter (`sqlite3 **`, `sqlite3_stmt **`) and a returned `char *` or blob need a C shim
  (`probes/ffi/shim.c`, about 20 lines). Text and blobs cross one byte per call.
- **It runs only in a native build on the libc runtime.** `loup run` does not execute `extern native`, and the
  libos runtime refuses any C library (`E_RUNTIME_UNAVAILABLE`). Helios programs use neither, so the driver
  gives Helios nothing.
- **It links a library the host must have.** `-lsqlite3` needs the development link (`libsqlite3.so`), which
  this machine does not have; the probe links a static archive instead.

## Decision (proposed)

Do not ship an interim driver. The port exists to give Helios and pure-Loup programs a database, and an FFI
driver reaches neither. A second driver would also fix an API before E24's idiomatic layer is designed, and
programs written against it would have to move.

Keep `probes/ffi` as the record of how to do it. Revisit if a host Loup program needs SQLite before E24 ships,
or once `native.ffi` can read native memory, which removes the shim.

## Consequences

- Host programs wait for E24 for a Loup SQLite.
- E24's API tests run against the port itself; the oracle stays the reference for results.
