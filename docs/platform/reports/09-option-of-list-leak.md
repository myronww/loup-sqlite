# Native leak: `Some(f())` returned from a function, and an `Option` variable assigned from a call, never release the list

Two short forms with an `Option[list[int]]`. The first leaks only with loup-llvm, the second with both compilers.

1. `return Some(mk(i));`, where `mk` returns a list:

[`option_of_call.loup`](https://github.com/myronww/loup-sqlite/blob/6263da2e312ff55654236c7af020f0d06ba91c12/docs/platform/reports/repro/option_of_call.loup):

```loup
@mode(host.native)

func mk(i: int): list[int] { return [i, i + 1]; }
func len(o: Option[list[int]]): int { match (o) { Some(x) => { return x.len(); } None => { return 0; } } }
func wrap(i: int): Option[list[int]] { return Some(mk(i)); }
safe func one(i: int): int {
    let l = wrap(i);
    return len(l);
}

safe func main(): void {
    var t = 0;
    for (i in 0..100) { t = t + one(i); }
    println(t.to_string());
}
```

2. `var o: Option[list[int]] = None;`, then `o = mo(i);`:

[`option_var.loup`](https://github.com/myronww/loup-sqlite/blob/6263da2e312ff55654236c7af020f0d06ba91c12/docs/platform/reports/repro/option_var.loup):

```loup
@mode(host.native)

func mo(i: int): Option[list[int]] { let l = [i, i + 1]; return Some(l); }
func len(o: Option[list[int]]): int { match (o) { Some(x) => { return x.len(); } None => { return 0; } } }
safe func one(i: int): int {
    var o: Option[list[int]] = None;
    if (i >= 0) { o = mo(i); }
    return len(o);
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
| `option_of_call` | coll=100 | coll=100 | total=0 (does not count lists or strings) | nothing left |
| `option_of_call.workaround` | nothing left | nothing left | not run | nothing left |
| `option_var` | coll=100 | coll=100 | total=0 (does not count lists or strings) | coll=100 |
| `option_var.workaround` | nothing left | nothing left | not run | coll=100 |

Probably related: #2194 (`Some(<fresh value>)` as an argument) and #4173 (a forwarded `Option` of a list, which no
longer leaks at 1afbd51b3).

**Workaround.** `let l = mk(i); return Some(l);` for the first. For the second, with loup-llvm only, go through
locals: `let none: Option[list[int]] = None; var o = none; .. let n = mo(i); o = n;`. With Stage0 that still leaks.

**Measured on** x86_64 Linux (Ubuntu 24.04), clang 18.1.3, all `1.36.1 (freestanding-capable)`:

- main at 224ef506f (2026-12-27): `loup build` with both runtimes, and Stage0
  (`loup-bootstrap build --target native --backend llvm`). `loup-llvm` was built from that commit with `-O1`, no LTO;
- main at 1afbd51b3 (2026-12-26): `loup run`;
- main at 47f6f72d7 (2026-12-22): `loup build` with the libc runtime.

Found by the port of SQLite to Loup ([loup-sqlite](https://github.com/myronww/loup-sqlite)).
