# loup-llvm: an enum chosen by a `match` value and put in a list literal does not build ("hands the frame enum block ... to `__loup_runtime_val_retain`")

`let a = match (o) { Some(n) => Arg.Int(n), None => Arg.Int(0) };` followed by `[a]` stops the build with an internal
error. Stage0 and `loup run` build and run the program.

`repro/enum_of_match.loup`:

```loup
@mode(host.native)

enum Arg { Int(v: int), Text(v: list[int]) }

func count(args: list[Arg]): int { return args.len(); }

func main(): void {
    let o: Option[int] = Some(1);
    let a = match (o) { Some(n) => Arg.Int(n), None => Arg.Int(0) };
    println(count([a]).to_string());
}
```

```
error: [E-BUILD-NATIVE] loup-llvm could not lower 1 construct(s):
  - internal: `main` hands the frame enum block r.. (Track 1) to `__loup_runtime_val_retain` — a stacked enum is never counted, released or held (roadmap F63)
```

| Lane | Result |
|---|---|
| Expected, and `loup run` at 33702626a | `1` |
| Stage0 native at 33702626a | `1` |
| `loup build`, libc and libOS runtimes, at 33702626a | does not build |
| `loup build --runtime libc` at 1afbd51b3 and 47f6f72d7 (a list payload) | does not build |

Not a regression, then. These variants at 33702626a show what it needs:

| Variant | Result |
|---|---|
| the local's type written out (`let a: Arg = match ..`) | does not build |
| one arm without a payload (`None => Arg.Null`) | does not build |
| `if (o != None) { .. } else { .. }` in place of the `match` | right |
| the `match` in a function of its own that returns the enum | right |
| `a` passed to a function, not put in a list | right |

#2642 (closed) is the same error for `??`, and may have been the same missing copy to the heap.

**Workaround.** A function that returns the enum (`repro/enum_of_match.workaround.loup`).

**Measured on** x86_64 Linux (Ubuntu 24.04), all `1.36.1 (freestanding-capable)`. 33702626a is main of 2026-12-28.
