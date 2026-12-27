# Native leak (both compilers): a list, string or dict passed to an interface method is never released if another class has a method of the same name with other parameters

A class that has nothing to do with the interface changes who owns the arguments of an interface call. `Other.update`
below takes one `int`; because it exists and is called, the caller of `T.update` never releases the list it passes.

[`iface_arg_list.loup`](https://github.com/myronww/loup-sqlite/blob/6263da2e312ff55654236c7af020f0d06ba91c12/docs/platform/reports/repro/iface_arg_list.loup):

```loup
@mode(host.native)

class C {
    pub var n: int;
    pub new(n: int) { this.n = n; }
}
interface T { func update(n: int, l: list[int]): int; }
class A implements T {
    pub new() {}
    pub func update(n: int, l: list[int]): int { return l.len(); }
}
class B implements T {
    pub new() {}
    pub func update(n: int, l: list[int]): int { return l.len(); }
}
class Other {
    pub new() {}
    pub func update(n: int): int { return 1; }
}
func pick(i: int): T { if (i % 2 == 0) { return A(); } return B(); }
safe func one(i: int): int {
    let t = pick(i);
    let l = [i, 2];
    let n = t.update(1, l);
    return n + Other().update(1);
}

safe func main(): void {
    var t = 0;
    for (i in 0..100) { t = t + one(i); }
    println(t.to_string());
}
```

Rename `Other.update` to `Other.other` ([`iface_arg_list.workaround.loup`](https://github.com/myronww/loup-sqlite/blob/6263da2e312ff55654236c7af020f0d06ba91c12/docs/platform/reports/repro/iface_arg_list.workaround.loup)) and nothing is left.

The programs are in [`repro/`](https://github.com/myronww/loup-sqlite/tree/6263da2e312ff55654236c7af020f0d06ba91c12/docs/platform/reports/repro). Each makes 100 calls and prints the right answer on every lane. What is left at exit, from `LOUP_ARC_LIVE=1`
(`total` = class objects, `coll` = lists and dicts, `val` and `str` = strings):

| Program | libc runtime, 47f6f72d7 | libc runtime, 224ef506f | libOS runtime, 224ef506f (`total` only) | Stage0, 224ef506f |
|---|---|---|---|---|
| `iface_arg_list` | coll=100 | coll=100 | total=0 (does not count lists or strings) | coll=100 |
| `iface_arg_list.workaround` | nothing left | nothing left | not run | nothing left |
| `iface_arg_objects` | total=100 coll=100 | total=100 coll=100 | total=100 | total=100 coll=100 |
| `iface_arg_objects.workaround` | nothing left | nothing left | not run | nothing left |
| `iface_arg_string` | val=100 str=100 | val=100 str=100 | total=0 (does not count lists or strings) | val=100 str=100 |
| `iface_arg_string.workaround` | nothing left | nothing left | not run | nothing left |
| `iface_arg_dict` | coll=100 | coll=100 | total=0 (does not count lists or strings) | coll=100 |
| `iface_arg_dict.workaround` | nothing left | nothing left | not run | nothing left |

What the clash needs, from variants on the libc runtime at 47f6f72d7:

- the other method must be called somewhere: declared only, it changes nothing;
- it clashes with another number of parameters, or with the same number and another type in that place
  (`update(n: int, m: int)`);
- the call must be a real dispatch: with a single implementing class nothing is left.

**Likely cause (not checked in the source).** Whether a dispatched call lends its arguments seems to be decided by the
bare method name over the whole program. #1477 describes that rule for the *results* of interface calls, and its
proposed fix, deciding per dispatch site from the interface's implementers, would fit here too.

**Workaround.** Give the methods different names. In the port, `VtabMethods.update(argv)` leaked every row because
`Backup.update` takes no list.

**Measured on** x86_64 Linux (Ubuntu 24.04), clang 18.1.3, all `1.36.1 (freestanding-capable)`:

- main at 224ef506f (2026-12-27): `loup build` with both runtimes, and Stage0
  (`loup-bootstrap build --target native --backend llvm`). `loup-llvm` was built from that commit with `-O1`, no LTO;
- main at 1afbd51b3 (2026-12-26): `loup run`;
- main at 47f6f72d7 (2026-12-22): `loup build` with the libc runtime.

Found by the port of SQLite to Loup ([loup-sqlite](https://github.com/myronww/loup-sqlite)).
