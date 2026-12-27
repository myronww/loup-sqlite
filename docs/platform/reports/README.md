# Reports for the Loup team (drafts)

Drafts for the bugs B14–B23 of [asks.md](../asks.md), written 2026-12-26. **Nothing here has been filed.** Every
program was run on that day with the Loup that the port uses (47f6f72d7) and with main of that day (1afbd51b3). Issue
numbers are those of code-craft-ai-company/loup.

## To file as new issues

No open or closed issue was found for these on 2026-12-26. The first two matter most: one crashes, and the other lets
a class leak that has nothing to do with the code that leaks.

| Draft | Ask | Title |
|---|---|---|
| [01](01-list-sum-crash.md) | B23 | Native (both compilers): `z + w` crashes when the list `z` has its type only from `unwrap()` or from a tuple |
| [02](02-interface-argument-leak.md) | B22 | Native leak (both compilers): a list, string or dict passed to an interface method is never released if another class has a method of the same name with other parameters |
| [03](03-interface-option-result-leak.md) | B20 | Native leak (both compilers): the `Option[class]` result of an interface method is never released |
| [04](04-libos-negative-zero.md) | B15 | libOS runtime: `ceil(-0.4)`, `trunc(-0.4)` and `floor(-0.0)` return 0.0 instead of -0.0 |
| [05](05-global-mutex.md) | B16 | loup-llvm: `lock()` on a module-level `Mutex[int]` does not build ("receiver type ?") |
| [06](06-list-in-front-leak.md) | B19 | loup-llvm leak: `[c] + old` with a list of class objects never releases the objects |
| [07](07-field-of-call-leak.md) | B19 | Native leak (both compilers): `h.c = at(i).c` never releases the object that `at` returned |
| [08](08-var-without-value-leak.md) | B19 | Native leak (both compilers): `var r: C;` assigned in each branch of an `if` is never released |
| [09](09-option-of-list-leak.md) | B19 | Native leak: `Some(f())` returned from a function, and an `Option` variable assigned from a call, never release the list |
| [10](10-enum-payload-option-leak.md) | B19 | Native leak (both compilers): a call that returns `Option[class]`, written as an enum payload, never releases the object |
| [11](11-if-value-string-leak.md) | B19 | Native leak (both compilers): a string field assigned from an `if` used as a value is never released |

## To add to issues that exist

[comments.md](comments.md) has short comments for #2065 (B17), #4082 (B14), #2194, #1433 and #1465 (all B19).

## Nothing new to file

| Ask | Why |
|---|---|
| B14, two threads and one list | Filed already as #4082, with the cause; the comment adds a fix for libOS that was tried. Its `list[int]` program still aborts at 1afbd51b3 on the libc runtime (6 of 6 runs) and is right on libOS; with `list[string]` it crashes on libOS too (12 of 20 runs), as #4082 says |
| B18, an `Option` of an interface moved out of a field | Fixed: right at 1afbd51b3 on both runtimes |
| B19, a function that returns the sum of two list parameters | Filed already as #4274, which has this case; still there at 1afbd51b3 |
| B19: a forwarded `Option` of a list; a slice used at once, or of a parameter; a returned `Option` local; an enum returned out of a list; a list of enums written in a call; an `Option[T]` local in a generic class; `for (ch in s)` with characters that are not ASCII | Fixed at 1afbd51b3 for loup-llvm (libc runtime). Stage0 was tried for the first only, and is clean |
| B20, a list or a tuple as the result of an interface method | Fixed at 1afbd51b3 for loup-llvm (libc runtime) |
| B21, a class of our own named `Mem` | Fixed at 1afbd51b3 for loup-llvm (libc runtime) |
| B22, a list parameter passed on to an interface method, or captured by a closure | Fixed at 1afbd51b3 for loup-llvm (libc runtime) |
| B23, a list whose type comes from a `match` as a value | Fixed at 1afbd51b3 for loup-llvm |

Two things in the [porting guide](../../porting-guide.md) did not show up in a small program, so there is no report
for them: a new object as an argument in a loop or a tail call (`f(z, C())`), and a call that returns a list as the
argument of another (`f(g())`).

## How to run a program

The files are in `repro/`. `X.loup` shows the problem and `X.workaround.loup` avoids it. Copy one as `main.loup` into
an empty directory with this `probe.lppkg`:

```toml
name = "probe"
version = "0.1.0"

[build]
entry = "main.loup"
delivery = "native"
profile = "release"
```

```bash
loup build --runtime libc --no-cache -o prog && LOUP_ARC_LIVE=1 ./prog
```

Leaks of lists, dicts and strings show only with `--runtime libc`: the libOS runtime's report counts class objects
(`total`) and value blocks (`vobj`), so its zero says nothing about the others.
