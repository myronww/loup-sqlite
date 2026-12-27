# loup-llvm: `lock()` on a module-level `Mutex[int]` does not build ("receiver type ?")

A `Mutex` in a module-level variable cannot be locked directly, although its type is written out. `loup run` accepts
it.

[`global_mutex.loup`](https://github.com/myronww/loup-sqlite/blob/6263da2e312ff55654236c7af020f0d06ba91c12/docs/platform/reports/repro/global_mutex.loup):

```loup
@mode(host.native)

var gLock: Mutex[int] = Mutex.new(0);

func main(): void {
    gLock.lock();
    println("ok");
}
```

| Lane | Result |
|---|---|
| Expected, and `loup run` | `ok` |
| `loup build`, libc and libOS runtimes, at 224ef506f; libc at 47f6f72d7 | does not build |
| Stage0 native at 224ef506f | does not build, nor does the workaround: it has no lowering for `lock` |

```
error: [E-CODEGEN-UNHANDLED-METHOD] loup-llvm has no lowering for 1 method(s): `lock  (in main; receiver type ?)`
```

**Workaround**, right on the libc runtime at both commits ([`global_mutex.workaround.loup`](https://github.com/myronww/loup-sqlite/blob/6263da2e312ff55654236c7af020f0d06ba91c12/docs/platform/reports/repro/global_mutex.workaround.loup)): a local with a
declared type.

```loup
let lock: Mutex[int] = gLock;
lock.lock();
println("ok");
```

**Measured on** x86_64 Linux (Ubuntu 24.04), clang 18.1.3, all `1.36.1 (freestanding-capable)`:

- main at 224ef506f (2026-12-27): `loup build` with both runtimes, and Stage0
  (`loup-bootstrap build --target native --backend llvm`). `loup-llvm` was built from that commit with `-O1`, no LTO;
- main at 1afbd51b3 (2026-12-26): `loup run`;
- main at 47f6f72d7 (2026-12-22): `loup build` with the libc runtime.

Found by the port of SQLite to Loup ([loup-sqlite](https://github.com/myronww/loup-sqlite)).
