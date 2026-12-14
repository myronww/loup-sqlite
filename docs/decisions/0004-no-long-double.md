# 0004: Floating point follows SQLite's 64-bit-only path

**Status:** accepted, 2026-12-13. Found while porting text-to-number conversion (wi_JHEWZNPX84GK).

## Context

C SQLite converts text to `double` (`sqlite3AtoF`) and `double` to text (`sqlite3FpDecode`) in one of two ways,
chosen at `sqlite3_initialize()` by `hasHighPrecisionDouble()`:

- with `long double` where it is wider than `double` (80-bit on x86-64 Linux, 128-bit on aarch64 Linux);
- otherwise with double-double arithmetic in plain `double` (`dekkerMul2`), the path used on MSVC and Apple arm64.

The two can differ in the last bit. Measured on our oracle: `SELECT 1e-300` is `0x01a56e1fc2f8f359` (correctly
rounded) with long double, and `0x01a56e1fc2f8f358` without. So C SQLite 3.46.0 itself gives different answers
on different platforms.

Loup has 64-bit floats only.

## Decision

The port implements the 64-bit-only path, and the oracle is pinned to it: `sqlite-oracle` and `oracle/kat` call
`sqlite3_test_control(SQLITE_TESTCTRL_USELONGDOUBLE, 0)` after `sqlite3_initialize()`. The port then matches
C SQLite bit for bit, on every platform, as C SQLite behaves on a platform without a wide `long double`.

When asking the reference shell a floating-point question, run `.testctrl uselongdouble 0` first.

## Consequences

- Some decimal literals convert one bit away from the correctly rounded value, exactly as in C SQLite on
  Windows and macOS arm64. `numbers_math.expected` was re-recorded for `1e-300`.
- Databases written by the port are still valid everywhere: the file holds the binary double, whatever path
  produced it.
