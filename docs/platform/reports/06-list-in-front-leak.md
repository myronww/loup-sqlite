# loup-llvm leak: `[c] + old` with a list of class objects never releases the objects

A list made by putting one object in front of another list keeps every element alive.

`repro/list_prepend.loup`:

```loup
@mode(host.native)

class C {
    pub var n: int;
    pub new(n: int) { this.n = n; }
}

safe func one(i: int): int {
    let c = C(i);
    let old = [C(i + 1)];
    let l = [c] + old;
    return l.len();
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
| `list_prepend` | total=200 | total=200 | total=200 | nothing left |
| `list_prepend.workaround` | nothing left | nothing left | not run | nothing left |

Stage0 is clean here. #4274 is about a sum passed straight to a function; here the sum has a local of its own.

**Workaround.** `var l = [c]; for (x in old) { l.push(x); }`

**Measured on** x86_64 Linux (Ubuntu 24.04), clang 18.1.3, all `1.36.1 (freestanding-capable)`:

- main at 1afbd51b3 (2026-12-26): `loup build` with both runtimes, `loup run`, and Stage0
  (`loup-bootstrap build --target native --backend llvm`). `loup-llvm` was built from that commit with `-O1`, no LTO;
- main at 47f6f72d7, the commit that the port is built with: `loup build` with the libc runtime.

Found by the port of SQLite to Loup (loup-sqlite); B19 in its own list.
