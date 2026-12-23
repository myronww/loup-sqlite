# 0011: The math functions use Loup's correctly rounded library

**Status:** accepted, 2026-12-23. Found while porting func.c's math functions (E19 s1).

## Context

`exp()`, `ln()`, `pow()`, `sin()` and the other functions of `SQLITE_ENABLE_MATH_FUNCTIONS` call the C math library.
C does not say how these round, so C SQLite gives results that depend on the platform: the oracle uses glibc, while
macOS and Windows have libraries of their own.

Loup's `core.math` rounds correctly. Measured against the oracle's glibc, on 20,000 random arguments for each
function:

| Functions | Results that differ | By how much |
|---|---|---|
| `sqrt`, `floor`, `ceil`, `trunc`, `mod` | none | |
| most others | a few in a thousand | the last bit |
| `tanh`, `log10` | about 3% and 10% | at most 2 units in the last place |
| `cosh`, `sinh` | about 25% | at most 2 units in the last place |

Infinities, NaN (SQL NULL), zeros and results that overflow or underflow are the same.

`core.math` has no `asinh`, `acosh` or `atanh`.

## Decision

1. The port calls `core.math` where it has the function. It does not copy glibc's algorithms for the sake of its last
   bit: `core.math`'s result is the closer one, and is the same on every platform.
2. `sqlite.util.libm` ports `asinh`, `acosh`, `atanh` and the `log1p` behind them from fdlibm, as glibc has them.
3. Tests that compare these functions with C round the results to 12 digits: `printf('%.12g', exp(1))`.

## Consequences

- A result of these functions can differ in the last bit from the one that a C SQLite with glibc prints. The same
  holds between two builds of C SQLite.
- An index on such an expression, or a generated column that is stored, holds the value that its writer computed.
  Where the writer was a C SQLite with another library, a lookup by the value the port computes can miss the entry,
  and `PRAGMA integrity_check` can report it, as between two builds of C SQLite.
