# Native leak (both compilers): a call that returns `Option[class]`, written as an enum payload, never releases the object

`E.Two(ex(i), None)` keeps the object that `ex` returned.

[`enum_of_call_option.loup`](https://github.com/myronww/loup-sqlite/blob/6263da2e312ff55654236c7af020f0d06ba91c12/docs/platform/reports/repro/enum_of_call_option.loup):

```loup
@mode(host.native)

class C {
    pub var n: int;
    pub new(n: int) { this.n = n; }
}
enum E { None_, Two(a: Option[C], b: Option[C]) }
func ex(i: int): Option[C] { let c = C(i); return Some(c); }
func num(e: E): int { match (e) { E.Two(a, b) => { return 2; } _ => { return 0; } } }
safe func one(i: int): int {
    return num(E.Two(ex(i), None));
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
| `enum_of_call_option` | total=100 | total=100 | total=100 | total=100 |
| `enum_of_call_option.workaround` | nothing left | nothing left | not run | nothing left |

**Workaround.** `let a = ex(i); let e = E.Two(a, None); return num(e);`

**Measured on** x86_64 Linux (Ubuntu 24.04), clang 18.1.3, all `1.36.1 (freestanding-capable)`:

- main at 224ef506f (2026-12-27): `loup build` with both runtimes, and Stage0
  (`loup-bootstrap build --target native --backend llvm`). `loup-llvm` was built from that commit with `-O1`, no LTO;
- main at 1afbd51b3 (2026-12-26): `loup run`;
- main at 47f6f72d7 (2026-12-22): `loup build` with the libc runtime.

Found by the port of SQLite to Loup ([loup-sqlite](https://github.com/myronww/loup-sqlite)).
