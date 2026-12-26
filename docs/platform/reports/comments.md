# Comments for issues that Loup already has

Four problems are on Loup's list already. These comments would add what is new; each stands on its own.

## #2065: an import cycle is not reported (`loup run`)

> The self-hosted build has the same hole, and there the program builds. With `a → b → c → d → a`, where `b` imports a
> module outside the cycle before it imports `c`, `loup check` prints nothing, `loup build` succeeds and the program
> runs; `loup run` stops with "unknown function 'mainA'". Without that extra import all three report
> `E_CIRCULAR_IMPORT`. Measured with loup 1.36.1 built from main at 1afbd51b3 and at 47f6f72d7, on x86_64 Linux.
>
> In a larger program (the SQLite port) the build did go wrong, at 47f6f72d7: functions of the same name in two
> modules of the cycle were merged and calls went to the wrong one, or a call to `name__M<n>` had no lowering.

The program is in `repro/import_cycle/`; `LOUPPATH=$PWD loup check main.loup` in that directory shows it.

## #2194: `Some(<fresh value>)` as an argument leaks (Stage0)

> loup-llvm has this too, also when the list has a local: `let l = mk(i); return len(Some(l));` leaves coll=100 after
> 100 calls on the libc runtime at 1afbd51b3. `let o = Some(l); return len(o);` leaves nothing with loup-llvm, but
> coll=100 with Stage0.

Programs: `repro/some_as_argument.loup` and `.workaround.loup`.

## #1433: an `Option` result that is never bound leaks

> One more use to add to the list: the result as an argument. `return len(mo(i));`, with `mo` returning
> `Option[list[int]]`, leaves coll=100 after 100 calls on both compilers (main at 1afbd51b3, libc runtime). `let o =
> mo(i); return len(o);` leaves nothing.

Programs: `repro/option_call_as_argument.loup` and `.workaround.loup`.

## #1465: an unbound returned tuple keeps its elements

> A list element is kept as well as a class element: `match (two(i).1) { .. }`, with `two` returning `(list[int],
> Option[list[int]])`, leaves coll=100 after 100 calls on both compilers (main at 1afbd51b3, libc runtime). `let t =
> two(i); match (t.1) { .. }` leaves nothing.

Programs: `repro/tuple_part_match.loup` and `.workaround.loup`.
