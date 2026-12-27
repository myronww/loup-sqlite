# Native leak (both compilers): a string field assigned from an `if` used as a value is never released

`d.s = if (a != "") { a } else { b };` with two string parameters leaves one string per object once the field is
written a second time.

[`if_value_string.loup`](https://github.com/myronww/loup-sqlite/blob/6263da2e312ff55654236c7af020f0d06ba91c12/docs/platform/reports/repro/if_value_string.loup):

```loup
@mode(host.native)

class Def {
    pub var s: string = "";
    pub new() {}
}
safe func set(d0: Def, a: string, b: string): void {
    let d = d0;
    d.s = if (a != "") { a } else { b };
}
safe func one(i: int): int {
    let d = Def();
    let z = "app " + str(i);
    set(d, z, "");
    set(d, "", z);
    return d.s.len();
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
| `if_value_string` | val=100 str=100 | val=100 str=100 | total=0 (does not count lists or strings) | val=100 str=100 |
| `if_value_string.workaround` | nothing left | nothing left | not run | nothing left |

Both calls of `set` are needed: with one call nothing is left. #2595 covers `if` values that are returned, captured or
nested under a `let`; a store into a field is not among its cases, but the cause may be the same.

**Workaround.** `var s = b; if (a != "") { s = a; } d.s = s;`

**Measured on** x86_64 Linux (Ubuntu 24.04), clang 18.1.3, all `1.36.1 (freestanding-capable)`:

- main at 224ef506f (2026-12-27): `loup build` with both runtimes, and Stage0
  (`loup-bootstrap build --target native --backend llvm`). `loup-llvm` was built from that commit with `-O1`, no LTO;
- main at 1afbd51b3 (2026-12-26): `loup run`;
- main at 47f6f72d7 (2026-12-22): `loup build` with the libc runtime.

Found by the port of SQLite to Loup ([loup-sqlite](https://github.com/myronww/loup-sqlite)).
