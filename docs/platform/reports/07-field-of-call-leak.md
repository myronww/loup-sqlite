# Native leak (both compilers): `h.c = at(i).c` never releases the object that `at` returned

A field read straight off the result of a call, and stored in another object, keeps both the returned object and what
the field holds.

[`field_of_call.loup`](https://github.com/myronww/loup-sqlite/blob/6263da2e312ff55654236c7af020f0d06ba91c12/docs/platform/reports/repro/field_of_call.loup):

```loup
@mode(host.native)

class C {
    pub var n: int;
    pub new(n: int) { this.n = n; }
}
class H {
    pub var c: Option[C];
    pub new(c: Option[C]) { this.c = c; }
}
func at(i: int): H { let c = C(i); return H(Some(c)); }
safe func one(i: int): int {
    let h = H(None);
    h.c = at(i).c;
    return 1;
}

safe func main(): void {
    var t = 0;
    for (i in 0..100) { t = t + one(i); }
    println(t.to_string());
}
```

The programs are in [`repro/`](https://github.com/myronww/loup-sqlite/tree/6263da2e312ff55654236c7af020f0d06ba91c12/docs/platform/reports/repro). Each makes 100 calls and prints the right answer on every lane. What is left at exit, from `LOUP_ARC_LIVE=1`
(`total` = class objects, `coll` = lists and dicts, `val` and `str` = strings):

| Program | libc runtime, 47f6f72d7 | libc runtime, 224ef506f | libOS runtime, 224ef506f (`total` only) | Stage0, 224ef506f |
|---|---|---|---|---|
| `field_of_call` | total=200 | total=200 | total=200 | total=200 |
| `field_of_call.workaround` | nothing left | nothing left | not run | nothing left |

**Workaround.** `let a = at(i); h.c = a.c;`

**Measured on** x86_64 Linux (Ubuntu 24.04), clang 18.1.3, all `1.36.1 (freestanding-capable)`:

- main at 224ef506f (2026-12-27): `loup build` with both runtimes, and Stage0
  (`loup-bootstrap build --target native --backend llvm`). `loup-llvm` was built from that commit with `-O1`, no LTO;
- main at 1afbd51b3 (2026-12-26): `loup run`;
- main at 47f6f72d7 (2026-12-22): `loup build` with the libc runtime.

Found by the port of SQLite to Loup ([loup-sqlite](https://github.com/myronww/loup-sqlite)).
