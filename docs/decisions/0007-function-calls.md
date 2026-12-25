# 0007: SQL functions are called through a registry of implementations

**Status:** accepted, 2026-12-16 (chosen by the project owner at E10 s2, for the function and aggregate
opcodes).

## Context

C SQLite calls an SQL function through the pointers of its `FuncDef`: `xSFunc` (a scalar function, or an
aggregate's step), `xFinalize`, `xValue` and `xInverse`. Each takes a `sqlite3_context`, and the step functions
also take the arguments as `sqlite3_value`s. The VDBE calls them (OP_Function, OP_AggStep, OP_AggFinal,
OP_AggValue), and so does `vdbemem.c`: releasing a register that holds an aggregate's context
(`MEM_Agg`) runs the aggregate's `xFinalize`.

The port cannot keep those pointers in `FuncDef`. `FuncDef` is in `sqlite.compile.objects`, under the
connection (`sqlite.db` holds the function table `aFunc`), and under the value layer (`sqlite.vdbe.vdbemem`),
which is under `sqlite.vdbe.vdbeint`, where `Sqlite3Context` is: a callback type naming the context or a
`MemCell` would be a cycle of imports. Until now a definition has named its implementation (`xSFunc` is the C
function's name, `""` for NULL), which is all the compiler reads.

## Decision

1. **`FuncDef` keeps the names.** `xSFunc`, `xFinalize`, `xValue` and `xInverse` stay strings, and `""` stays
   NULL, so the compiler's tests of them (`sqlite3FindFunction`'s match rating, window-function checks) are
   unchanged.
2. **The implementations are in a registry**, in `sqlite.vdbe.vdbeapi` (the port of vdbeapi.c, above
   `sqlite.vdbe.vdbeint`): a name maps to a step function `fn(Sqlite3Context, int, list[MemCell]): void` (for
   `xSFunc` and `xInverse`) or a final function `fn(Sqlite3Context): void` (for `xFinalize` and `xValue`).
   The interpreter calls a definition's function through the registry, by its name. A name with no
   implementation stops the program, naming the function: it is not ported yet.
3. **The value layer reaches the registry through one hook.** `sqlite.vdbe.vdbemem` holds the hook that
   finalizes an aggregate's context (C: `sqlite3VdbeMemFinalize`), as `sqlite.compile.hooks` holds the
   compiler's calls against the import order. `sqlite.vdbe.vdbeapi`'s `installFunctionCalls()` installs it,
   and `sqlite.compile.prepare`'s `installCompiler()` calls that, as `sqlite3_initialize` would.
4. **Who registers.** The built-in functions register their implementations with their definitions (E19
   func.c and date.c, E20 json.c, E17 window.c). An application's function (`sqlite3_create_function`, E24)
   registers its closures under a name of its own, which its `FuncDef` carries; that name cannot be a C
   function's name.
5. **What the context gives a function** is vdbeapi.c's API on `Sqlite3Context` and `MemCell`:
   `sqlite3_value_*`, `sqlite3_result_*`, `sqlite3_aggregate_context` (the zeroed bytes of the aggregate's
   register, charged as C allocates them), `sqlite3_user_data`, `sqlite3_context_db_handle`, and
   `sqlite3_get_auxdata`/`sqlite3_set_auxdata`.

## Alternatives not taken

- **Move `FuncDef` and the function table above the value layer**, so that `FuncDef` holds closures. The
  connection, the schema objects and the compiler's modules all name `FuncDef`; moving it restructures the
  bottom of the import graph for one field.
- **Closures over an interface declared in `sqlite.compile.objects`.** The interface could not name `Mem`
  either, so every argument would be wrapped, and the API would differ from C's for no gain.

## Consequences

- A call looks its implementation up by name. The registry is a hash table, as `aFunc` is; the lookup can be
  cached in the definition later if a profile asks for it.
- The registry is global, as the built-in function table is (`sqlite3BuiltinFunctions`).
- The aux data of `sqlite3_set_auxdata` is an `AuxPtr`: the JSON functions' cache of parses (`JsonCache`, E20), an
  object of the application (decision 0014), or an integer handle. `sqlite.funcs.jsonobj` holds the JSON objects that
  the value layer names, below it.
