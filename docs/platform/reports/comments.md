# Comments for issues that Loup already has

Six problems were on Loup's list already. These comments, posted 2026-12-27, add what is new; each stands on its own.

## #2065: an import cycle is not reported (`loup run`)

> Still there with `loup build` on main 224ef506f (2026-12-27), and there the program can even link and run. With
> `a → b → c → d → a`, where `b` imports a module outside the cycle before it imports `c`, the build prints nothing about
> the cycle and the program prints the right answer. `loup check` is silent too, and `loup run` stops with "unknown
> function 'mainA'" (both at 1afbd51b3). Without that extra import all three report `E_CIRCULAR_IMPORT`.
>
> The mixed-up function names of the comment above also hit a larger program, the port of SQLite, at 47f6f72d7.

The program is in `repro/import_cycle/`; `LOUPPATH=$PWD loup check main.loup` in that directory shows it.

## #4082: two threads that use the same list crash

> For libOS, where no fix had been tried: a compare-and-swap loop for the count, in place of the load, subtract and store,
> in `__loup_runtime_value_release_rc` and `__loup_runtime_clo_entry_release_1` of `libos_core.loup` cures the
> `list[string]` program. At main 224ef506f (2026-12-27), 13 of 20 runs crashed or hung before and none of 20
> after; at 47f6f72d7, 14 of 20 crashed before and none after (x86_64 Linux, `loup build --runtime libos`). The loop subtracts one while the count is above 1 and leaves the last reference to the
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

## #4310: `+` on a list without a written type crashes

> Two more forms, both a SIGSEGV on loup-llvm (libc and libOS runtimes) and on Stage0, at main 224ef506f and before. In
> both the type is known from a function's signature, so there is no untyped holder:
>
> ```loup
> @mode(host.native)
>
> func mo(i: int): Option[list[int]] { let l = [i, i + 1]; return Some(l); }
> func pair(i: int): (int, list[int]) { return (i, [i, i + 1]); }
> func main(): void {
>     let o = mo(1);
>     let z = o.unwrap();
>     let y = z + [7];              # crash
>     println(y.len().to_string());
>     let (rc, w) = pair(1);
>     let v = w + [7];              # crash, also when it is the only one
>     println(v.len().to_string());
> }
> ```
>
> Expected `3` and `3`. With `let z: list[int] = o.unwrap();`, and `let r = pair(1); let w: list[int] = r.1;`, both are
> right. (The first form also answers a row of #4058, which has an `Option[list[int]]` as right: that holds only when
> the local is declared with the type.)

Programs: `repro/list_sum_unwrap.loup` and `repro/list_sum_tuple.loup`, each with a `.workaround.loup`.

## #2194: `Some(<fresh value>)` as an argument leaks (Stage0)

> loup-llvm has this too, also when the list has a local: `let l = mk(i); return len(Some(l));` leaves coll=100 after
> 100 calls on the libc runtime at 224ef506f. `let o = Some(l); return len(o);` leaves nothing with loup-llvm, but
> coll=100 with Stage0.

Programs: `repro/some_as_argument.loup` and `.workaround.loup`.

## #1433: an `Option` result that is never bound leaks

> One more use to add to the list: the result as an argument. `return len(mo(i));`, with `mo` returning
> `Option[list[int]]`, leaves coll=100 after 100 calls on both compilers (main at 224ef506f, libc runtime). `let o =
> mo(i); return len(o);` leaves nothing.

Programs: `repro/option_call_as_argument.loup` and `.workaround.loup`.

## #1465: an unbound returned tuple keeps its elements

> A list element is kept as well as a class element: `match (two(i).1) { .. }`, with `two` returning `(list[int],
> Option[list[int]])`, leaves coll=100 after 100 calls on both compilers (main at 224ef506f, libc runtime). `let t =
> two(i); match (t.1) { .. }` leaves nothing.

Programs: `repro/tuple_part_match.loup` and `.workaround.loup`.
