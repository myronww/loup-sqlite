# Native leak (both compilers): `var r: C;` assigned in each branch of an `if` is never released

A local class variable that is declared without a value and assigned once in each branch keeps one reference too many.

`repro/var_without_value.loup`:

```loup
@mode(host.native)

class C {
    pub var n: int;
    pub new(n: int) { this.n = n; }
}
safe func one(i: int): int {
    var r: C;
    if (i % 2 == 0) { r = C(i); } else { r = C(i + 1); }
    return r.n;
}

safe func main(): void {
    var t = 0;
    for (i in 0..100) { t = t + one(i); }
    println(t.to_string());
}
```

Each program makes 100 calls and prints the right answer on every lane. What is left at exit, from `LOUP_ARC_LIVE=1`
(`total` = class objects, `coll` = lists and dicts, `val` and `str` = strings):

| Program | libc runtime, 47f6f72d7 | libc runtime, 1afbd51b3 | libOS runtime, 1afbd51b3 (`total` only) | Stage0, 1afbd51b3 |
|---|---|---|---|---|
| `var_without_value` | total=100 | total=100 | total=100 | total=100 |
| `var_without_value.workaround` | nothing left | nothing left | not run | nothing left |

**Workaround.** `let r = if (i % 2 == 0) { C(i) } else { C(i + 1) };`

**Measured on** x86_64 Linux (Ubuntu 24.04), clang 18.1.3, all `1.36.1 (freestanding-capable)`:

- main at 1afbd51b3 (2026-12-26): `loup build` with both runtimes, `loup run`, and Stage0
  (`loup-bootstrap build --target native --backend llvm`). `loup-llvm` was built from that commit with `-O1`, no LTO;
- main at 47f6f72d7, the commit that the port is built with: `loup build` with the libc runtime.

Found by the port of SQLite to Loup (loup-sqlite); B19 in its own list.
