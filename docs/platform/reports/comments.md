# Comments for issues that Loup already has

Five problems are on Loup's list already. These comments would add what is new; each stands on its own.

## #2065: an import cycle is not reported (`loup run`)

> The self-hosted build has the same hole, and there the program builds. With `a → b → c → d → a`, where `b` imports a
> module outside the cycle before it imports `c`, `loup check` prints nothing, `loup build` succeeds and the program
> runs; `loup run` stops with "unknown function 'mainA'". Without that extra import all three report
> `E_CIRCULAR_IMPORT`. Measured with loup 1.36.1 built from main at 1afbd51b3 and at 47f6f72d7, on x86_64 Linux.
>
> In a larger program (the SQLite port) the build did go wrong, at 47f6f72d7: functions of the same name in two
> modules of the cycle were merged and calls went to the wrong one, or a call to `name__M<n>` had no lowering.

The program is in `repro/import_cycle/`; `LOUPPATH=$PWD loup check main.loup` in that directory shows it.

## #4082: two threads that use the same list crash

> For libOS, where no fix had been tried: a compare-and-swap loop for the count, in place of the load, subtract and store,
> in `__loup_runtime_value_release_rc` and `__loup_runtime_clo_entry_release_1` of `libos_core.loup` cures the
> `list[string]` program. At 47f6f72d7 it crashed in 14 of 20 runs before and in none of 20 after (x86_64 Linux,
> `loup build --runtime libos`). The loop subtracts one while the count is above 1 and leaves the last reference to the
> existing drop:
>
> ```loup
> func dec_shared(h: uint64): bool {      # true: another holder is left
>     var rc = __loup_ld64(h);
>     while (rc > (1 as uint64)) {
>         if (rc == __loup_runtime_val_immortal_word()) { return true; }
>         let seen = __loup_atomic_cas64(h, rc, rc - (1 as uint64));
>         if (seen == rc) { return true; }
>         rc = seen;
>     }
>     return false;
> }
> ```
>
> Other plain subtractions of the same kind, which this program does not reach, are in `__loup_runtime_rd_marked`,
> `__loup_runtime_list_clear_vobj`, `__loup_runtime_dict_clear_vobj`, `__loup_runtime_value_clear_at`,
> `__loup_runtime_value_drop_at` (tuples) and `__loup_runtime_any_drop_value`; `__loup_runtime_any_hold` adds plainly.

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
