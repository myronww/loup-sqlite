# Native (both compilers): `z + w` crashes when the list `z` has its type only from `unwrap()` or from a tuple

A list taken out of an `Option` by `unwrap()`, or out of a tuple by destructuring, crashes the program (SIGSEGV) as
soon as it is the left side of `+`. With the type written on the `let`, the same program is right.

`repro/list_sum_unwrap.loup`:

```loup
@mode(host.native)

func mo(i: int): Option[list[int]] { let l = [i, i + 1]; return Some(l); }
safe func one(i: int): int {
    let o = mo(i);
    let z = o.unwrap();
    let y = z + [7];
    return y.len();
}

safe func main(): void {
    var t = 0;
    for (i in 0..100) { t = t + one(i); }
    println(t.to_string());
}
```

`repro/list_sum_tuple.loup` is the same with `let (rc, z) = pair(i);`.

| Program | Expected, and `loup run` | libc runtime, 47f6f72d7 | libc runtime, 1afbd51b3 | libOS runtime, 1afbd51b3 | Stage0 native, 1afbd51b3 |
|---|---|---|---|---|---|
| `list_sum_unwrap` | `300` | crashes (exit 139) | crashes (exit 139) | crashes (exit 139) | crashes (exit 139) |
| `list_sum_unwrap.workaround` | `300` | `300` | `300` | not run | `300` |
| `list_sum_tuple` | `5250` | crashes (exit 139) | crashes (exit 139) | crashes (exit 139) | crashes (exit 139) |
| `list_sum_tuple.workaround` | `5250` | `5250` | `5250` | not run | `5250` |

In the port the crash was inside `__loup_runtime_list_retain`. A third form, a list whose type comes only from a
`match` used as a value, crashed at 47f6f72d7 and is right at 1afbd51b3.

**Workaround.** Write the type: `let z: list[int] = o.unwrap();`, or `let r = pair(i); let z: list[int] = r.1;`.

**Measured on** x86_64 Linux (Ubuntu 24.04), clang 18.1.3, all `1.36.1 (freestanding-capable)`:

- main at 1afbd51b3 (2026-12-26): `loup build` with both runtimes, `loup run`, and Stage0
  (`loup-bootstrap build --target native --backend llvm`). `loup-llvm` was built from that commit with `-O1`, no LTO;
- main at 47f6f72d7, the commit that the port is built with: `loup build` with the libc runtime.

Found by the port of SQLite to Loup (loup-sqlite); B23 in its own list.
