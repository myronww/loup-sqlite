# libOS runtime: `ceil(-0.4)`, `trunc(-0.4)` and `floor(-0.0)` return 0.0 instead of -0.0

On the libOS runtime, the default for native builds, three `core.math` functions lose the sign of a zero result. The
libc runtime, Stage0 native and the interpreter keep it, as C and IEEE 754 do.

[`negative_zero.loup`](https://github.com/myronww/loup-sqlite/blob/6263da2e312ff55654236c7af020f0d06ba91c12/docs/platform/reports/repro/negative_zero.loup):

```loup
@mode(host.native)

from core.math import (ceil, floor, trunc);

func main(): void {
    println(str(1.0 / ceil(-0.4)) + " " + str(1.0 / trunc(-0.4)) + " " + str(1.0 / floor(-0.0)));
    # expected: -inf -inf -inf
}
```

| Lane | Output |
|---|---|
| Expected | `-inf -inf -inf` |
| `loup build` at 224ef506f (libOS) | `inf inf inf` |
| `loup build --runtime libos` at 47f6f72d7 | `inf inf inf` |
| `loup build --runtime libc` at 224ef506f | `-inf -inf -inf` |
| Stage0 native at 224ef506f | `-inf -inf -inf` |
| `loup run` at 1afbd51b3 | `-inf -inf -inf` |

**Workaround.** Put the sign back when the result is 0 and the argument was negative or -0.0.

**Measured on** x86_64 Linux (Ubuntu 24.04), clang 18.1.3, all `1.36.1 (freestanding-capable)`:

- main at 224ef506f (2026-12-27): `loup build` with both runtimes, and Stage0
  (`loup-bootstrap build --target native --backend llvm`). `loup-llvm` was built from that commit with `-O1`, no LTO;
- main at 1afbd51b3 (2026-12-26): `loup run`;
- main at 47f6f72d7 (2026-12-22): `loup build` with the libc runtime.

Found by the port of SQLite to Loup ([loup-sqlite](https://github.com/myronww/loup-sqlite)).
