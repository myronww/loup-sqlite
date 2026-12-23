# 0012: Virtual tables are objects with interfaces

**Status:** accepted, 2026-12-23. Found while porting vtab.c (E23).

## Context

A module of virtual tables is a `sqlite3_module`: a structure of function pointers, some of them NULL. The module
derives its table and its cursor from `sqlite3_vtab` and `sqlite3_vtab_cursor` by putting those structures first in
its own, and casts back in each method. The core keeps the tables in structures of the schema (`VTable`), which many
modules of the port name, while the methods take values, contexts and cursors, which are declared above them.
`xBestIndex` gets a `sqlite3_index_info`, after which where.c hides a structure of its own.

Loup has no casts from a base class or an interface to a class, and rejects import cycles between modules. A function
value is never NULL, so nothing in it says that a method is not there.

## Decision

1. **Three interfaces**, in `sqlite.vdbe.vdbeint`, one for each object that C's methods take: `VtabModule` (`create`,
   `connect`, `shadowName`), `VtabMethods` (the methods of a table) and `VtabCursorMethods` (those of a cursor). The
   object that implements one holds what C's module adds to the structure, and what C passes as `pAux`. A method still
   takes the `Sqlite3Vtab` or the `Sqlite3VtabCursor`, for `zErrMsg` and `pVtab`.
2. **`VtabBase`** implements `VtabMethods` with methods that stop the program. A module's table is a class below it, and
   overrides the methods that it has.
3. **A NULL method is a flag:** `Sqlite3Module` has `hasUpdate`, `hasBegin` and so on, false unless the module sets
   them, and `createIsConnect` for `xCreate==xConnect`. The core tests the flag where C tests the pointer.
4. **The data is below, the methods above.** `Sqlite3Vtab`, `Sqlite3Module`, `ModuleDef` (C's `Module`, a name that Loup
   keeps for itself) and `VTable` are in `sqlite.compile.objects`, and hold their methods as a `VtabRef`. `newVtab(m)`
   and `newVtabModule(m)` make one from an object with the methods; `vtabMethods(p)` and `vtabModule(p)` give it back,
   by the double dispatch of decision 0010.
5. **`IndexInfo` has the fields of `HiddenIndexInfo`** that the module's questions read (`sqlite3_vtab_distinct`,
   `sqlite3_vtab_in`). The WHERE clause and the parse are behind `hidden`, a `VtabRef` that only `sqlite.compile.where`
   reveals.
6. **A table has at most one `VTable`.** C has a list of them, one for each connection that shares the schema; the build
   has no shared cache.
7. **`xFindFunction` gives the name of an implementation** (decision 0007) and an integer as its user data.
8. **What a method gives back through a pointer** is a field of a small object: `VtabOut`, `VtabCursorOut`,
   `VtabFuncOut`, `IntOut`. `sqlite3_vtab_in_first`, `sqlite3_vtab_in_next` and `sqlite3_vtab_rhs_value` return a pair.
9. **Memory** (decision 0005): the arguments of a table and what a module allocates of a size that SQL or JSON decides
   are charged; the objects are not.

## Consequences

- `sqlite.vtab.pragmavtab` and `sqlite.funcs.jsoneach` are the models of a module. `sqlite.tests.testvtab` is one with
  every method, and has a twin in C, `oracle/kat/testvtab.h`; the scripts `vtab*.cases` compare the calls that the two
  print.
- A module written in C cannot be loaded: E24 decides what of `sqlite3_create_module` the C interface offers.
- `EXPLAIN` prints a virtual table's address as `vtab:0`.
