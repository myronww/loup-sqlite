# Native leak (both compilers): the `Option[class]` result of an interface method is never released

The object in an `Option` that comes back from a dispatched call stays alive after the caller has used it. The same
method called on the class itself leaves nothing.

[`iface_option_result.loup`](https://github.com/myronww/loup-sqlite/blob/6263da2e312ff55654236c7af020f0d06ba91c12/docs/platform/reports/repro/iface_option_result.loup):

```loup
@mode(host.native)

class C {
    pub var n: int;
    pub new(n: int) { this.n = n; }
}
interface S { func get(i: int): Option[C]; }
class A implements S {
    pub new() {}
    pub func get(i: int): Option[C] { let c = C(i); return Some(c); }
}
class B implements S {
    pub new() {}
    pub func get(i: int): Option[C] { let c = C(i); return Some(c); }
}
func pick(i: int): S { if (i % 2 == 0) { return A(); } return B(); }
safe func one(i: int): int {
    let s = pick(i);
    let r = s.get(i);
    match (r) { Some(x) => { return x.n; } None => { return 0; } }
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
| `iface_option_result` | total=100 | total=100 | total=100 | total=100 |
| `iface_option_result.workaround` | nothing left | nothing left | not run | nothing left |

The workaround program calls the method on the class (`let s = A();`).

This is not the name rule of #1477: `get` appears only in the interface and its two classes, both of which return a
fresh object, and with the method renamed to `fetchIt` 100 objects are left as well (libc runtime, 1afbd51b3). At
47f6f72d7 a `list[int]` result and a `(list[int], int)` result leaked too; at 1afbd51b3 they do not.

**Workaround.** Return a class instance instead of an `Option` of one, or fill an object that the caller passes. In
the port every page that the page cache handed out leaked.

**Measured on** x86_64 Linux (Ubuntu 24.04), clang 18.1.3, all `1.36.1 (freestanding-capable)`:

- main at 224ef506f (2026-12-27): `loup build` with both runtimes, and Stage0
  (`loup-bootstrap build --target native --backend llvm`). `loup-llvm` was built from that commit with `-O1`, no LTO;
- main at 1afbd51b3 (2026-12-26): `loup run`;
- main at 47f6f72d7 (2026-12-22): `loup build` with the libc runtime.

Found by the port of SQLite to Loup ([loup-sqlite](https://github.com/myronww/loup-sqlite)).
