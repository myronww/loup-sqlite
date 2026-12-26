# libOS runtime: `ceil(-0.4)`, `trunc(-0.4)` and `floor(-0.0)` return 0.0 instead of -0.0

On the libOS runtime, the default for native builds, three `core.math` functions lose the sign of a zero result. The
libc runtime, Stage0 native and the interpreter keep it, as C and IEEE 754 do.

`repro/negative_zero.loup`:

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
| `loup build` at 1afbd51b3 (libOS) | `inf inf inf` |
| `loup build --runtime libos` at 47f6f72d7 | `inf inf inf` |
| `loup build --runtime libc` at 1afbd51b3 | `-inf -inf -inf` |
| Stage0 native at 1afbd51b3 | `-inf -inf -inf` |
| `loup run` at 1afbd51b3 | `-inf -inf -inf` |

**Workaround.** Put the sign back when the result is 0 and the argument was negative or -0.0.

**Measured on** x86_64 Linux (Ubuntu 24.04), clang 18.1.3, all `1.36.1 (freestanding-capable)`:

- main at 1afbd51b3 (2026-12-26): `loup build` with both runtimes, `loup run`, and Stage0
  (`loup-bootstrap build --target native --backend llvm`). `loup-llvm` was built from that commit with `-O1`, no LTO;
- main at 47f6f72d7, the commit that the port is built with: `loup build` with the libc runtime.

Found by the port of SQLite to Loup (loup-sqlite); B15 in its own list (not the B15 of loup#3350, which counts
differently).
