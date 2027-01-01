# Porting guide: SQLite C to Loup

How to translate SQLite 3.46.0 into the `sqlite` Loup package (roadmap task wi_DBEKWEPPEZSA). Every port agent
follows it, so that a module ported by one agent reads like a module ported by another, and both read like the C
they came from. Language facts come from Loup 1.36.1 as measured in `docs/platform/loup-1.36-findings.md`. Decisions
behind the rules are in `docs/decisions/`.

## 1. Source and traceability

- **The source of truth is the 3.46.0 amalgamation**, pinned by `oracle/fetch.sh` (`oracle/vendor/sqlite3.c` after
  `oracle/build.sh`). Never port from another version or from memory.
- **One Loup module per C source file**, in the same order as the C file, with the same function order, so a
  reviewer can read the two side by side.
- **Each module starts with a header** naming its source: `# Port of btree.c (SQLite 3.46.0 amalgamation)`.
- **Each ported function carries its C name** on the line above it: `# C: sqlite3BtreeInsert`. `grep "# C: "`
  then maps the whole port back to C, and it shows what is still missing.
- **Keep SQLite's comments that explain why.** Drop comments that only describe C mechanics.
- **Keep magic numbers and error strings byte-identical.** Error messages are part of the observable behaviour the
  oracle checks.
- **Port the branch of an `#ifdef` that the build compiles.** `oracle/compile-options.txt` is the build; an
  option it does not name is off. So `sqlite3_result_subtype` has no misuse error (no `SQLITE_STRICT_SUBTYPE`),
  and the API takes no extra checks of its arguments (no `SQLITE_ENABLE_API_ARMOR`). Where the unchecked C is
  undefined, as `sqlite3_result_blob` of a negative length is, the port need not match it, and the oracle does
  not test it.

## 2. Package layout

Modules are `host.native` (`.lphc`), under `packages/sqlite/` (decision 0001). Import by full name:
`from sqlite.btree.btree import (...)`.

| Directory | C sources | Epic |
|---|---|---|
| `util/` | util.c, utf.c, printf.c, hash.c, random.c, bitvec.c, rowset.c, complete.c, and the byte-buffer module `bytes` | E01 |
| `mem/` | malloc.c, status.c, fault.c | E02 |
| `os/` | os.c, os_unix.c, memdb.c, memjournal.c, and the Helios VFS | E03 |
| `mutex/` | mutex.c, mutex_unix.c, mutex_noop.c, threads.c | E04 |
| `pager/` | pcache.c, pcache1.c, pager.c, wal.c | E05, E06, E07 |
| `btree/` | btree.c, btmutex.c | E08 |
| `vdbe/` | vdbemem.c, vdbeaux.c, vdbe.c, vdbeapi.c, vdbesort.c, vdbetrace.c | E09, E10 |
| `parse/` | tokenize.c, the parser (from parse.y), keywordhash | E11 |
| `compile/` | resolve.c, walker.c, expr.c, callback.c, auth.c, build.c, prepare.c, alter.c, attach.c, insert.c, update.c, delete.c, upsert.c, select.c, window.c, where*.c, trigger.c, fkey.c, analyze.c, vacuum.c, pragma.c | E12 to E22 |
| `funcs/` | func.c (as `core`), date.c, json.c (`func` is a Loup keyword, so it can name neither a directory nor a module) | E19, E20 |
| `vtab/` | vtab.c, dbstat.c, dbpage.c, vdbevtab.c | E22, E23 |
| `ext/` | the extensions in shell.c: ext/misc, ext/intck | E30 |
| `shell/` | shell.c; the program is `apps/sqlite3` | E30 |
| `api/` | main.c, table.c, vdbeblob.c, backup.c, the automatic extensions of loadext.c, sqlite3_serialize (memdb.c), the run of OP_Vacuum (vacuum.c), and the idiomatic Loup API | E22, E24 |
| `ext/fts5/` | fts5.c, and its generated tables (`scripts/gen-fts5.py`; decision 0018) | E25 |
| `ext/rtree/` | rtree.c and geopoly.c (decision 0019) | E27 |
| `ext/session/` | sqlite3session.c (decision 0020) | E28 |
| `ext/fts3/` | fts3*.c but fts3_icu.c, and a generated table (`scripts/gen-fts3.py`; decision 0021) | E26 |
| `ext/rbu/` | sqlite3rbu.c (decision 0022) | E29 |
| `ext/recover/`, `ext/expert/` | dbdata.c, sqlite3recover.c, sqlite3expert.c, all in shell.c (decision 0023) | E30 |

Types that refer to each other in a cycle go in one module, because Loup rejects cyclic imports: the AST
(`Expr`, `Select`, `SrcList`, ...) is in `sqlite.compile.objects`, as sqliteInt.h holds it in C, and the
functions over it are in modules named after their C files. A builder that would import a module importing
its own (expr.c's `sqlite3ExprListToValues` calls select.c's `sqlite3SelectNew`) keeps a local copy of the
small function it needs, with a comment naming the original.

Where the C compiler calls in a cycle through functions too large to copy, the call goes through a hook of
`sqlite.compile.hooks`: resolve.c prepares the subqueries it meets with select.c's `sqlite3SelectPrep`, which
builds on resolve.c; build.c's `sqlite3ReadSchema` calls prepare.c's `sqlite3Init`, and makes a view's columns
with select.c's result-set functions. A hook is a module-level `fn` variable with a wrapper (`hookSelectPrep`);
its default panics. `sqlite.compile.prepare.installCompiler()` fills them all in and must run before a statement
is compiled, as `sqlite3_initialize` must run before a connection is used: a test that compiles statements
calls it next to `registerBuiltinFunctions()`.

The statement being compiled is a cycle in C as well: `Parse.pVdbe` and `Vdbe.pParse`. The port keeps only the
first: `Vdbe` (`sqlite.vdbe.vdbeint`) is below `Parse` (`sqlite.parse.context`) and has no reference back, which
would also be a cycle of ownership. So the label table that C keeps in the Parse (`aLabel`, `nLabel`) is in the
`Vdbe`, and a vdbeaux.c function that reaches the Parse through `v->pParse` takes it as its first parameter:
`addParseSchemaOp(pParse, v, ...)`, `endCoroutine(pParse, v, regYield)`. The P4 operand, a union in C, is one
typed field for each kind on `VdbeOp`, and `sqlite3VdbeChangeP4`, `sqlite3VdbeAddOp4` and `sqlite3VdbeAppendP4`
are one function for each kind (`changeP4KeyInfo`, `addOp4Func`, `appendP4Mem`); the function without a suffix
takes text. The opcode numbers, names and properties (`sqlite.vdbe.opcodes`) are generated from the
amalgamation's opcodes.h and opcodes.c by `scripts/gen-opcodes.py`, as the token codes are.

The connection and its statements are a cycle too (`sqlite3.pVdbe`, `Vdbe.db`), and `Sqlite3` (`sqlite.db`) is
below `Vdbe`. The connection lists a small part of each statement, its `StmtLink`, which the `Vdbe` holds as
`link`: what the connection sets on all its statements is there (`Vdbe.expired` is `link.expired`), so
`sqlite3ExpirePreparedStatements` is in `sqlite.db` and needs no `Vdbe`.

Code that calls the b-tree, the pager or the VFS before they are ported (E03 to E08) is written for a
connection whose databases have no b-tree (`Db.hasBt` is false), and stops the program with a message naming
the epic where a database has one: `vdbeCommit`, `vdbeCloseStatement` and main.c's `sqlite3RollbackAll` do. The
epic that brings the b-tree replaces each of these stops with the calls C makes.

Tests live in `packages/sqlite/tests/<module>_test.lpscr`. Each test function is `func test_<what>(): void`, and
assertions use `debug.assert` (`expectEq(actual, expected, context)`).

## 3. Types

| C | Loup | Notes |
|---|---|---|
| `i64`, `sqlite3_int64` | `int64` (or `int`, which is 64-bit) | Checked: an overflow raises, so a C overflow test (`sqlite3AddInt64`) becomes `int64.checkedAdd(a, b)` |
| `u64` | `uint64` | |
| `int` used as a count, index, size or boolean result | `int` | Loup `int` is 64-bit. Where C relies on 32-bit truncation, write it out explicitly |
| `u32` page numbers, sizes read from disk | `uint32` at the byte boundary, `int` in arithmetic | Convert where the value leaves `sqlite.util.bytes` |
| `u8`, `u16` flags and fields | `uint8`, `uint16`, or `int` for flag words | Flag words that are only tested with `&` may stay `int` |
| Unsigned arithmetic that relies on wraparound (checksums, hashes, PRNG) | `wrapping uint32` / `wrapping uint64` | Never wrap anything else: a trap means a translation error. A class field of `list[wrapping T]` does not build natively in 1.36.1 (loup#587): store `list[T]` and wrap in locals |
| `double` | `float` | Bits through `reinterpret[float, uint64]` under `@unsafe("...")` |
| `char*` SQL text | `list[uint8]` (UTF-8 bytes) | The tokenizer, error offsets and `sqlite3_error_offset` count bytes, as C does. Convert to `string` only at the public API |
| TEXT and BLOB values | `ByteBuf` (bytes plus encoding) | TEXT may hold invalid UTF-8, or UTF-16; it is never a Loup `string` inside the engine |
| Pointer into a buffer (`u8 *aData`, `pCell`) | `(ByteBuf, offset: int)` | Pointer arithmetic becomes offset arithmetic. Store the pair in fields where C stores a pointer |
| Struct with identity, mutated through pointers (`Btree`, `BtCursor`, `Pager`, `PgHdr`, `Vdbe`, `MemCell`, `Expr`, `Select`) | `class` | Shared by reference (ARC). Mutating methods are `modifier`, and callers use `safe { ... }` |
| Small value struct copied by value in C (`IdxCover`, a `LogEst` pair) | `struct` | Copies are cheap and intended, but only for fields of value types: a struct cannot hold a class, and one holding a list copies the list as an enum payload, which leaks natively (ask B10, ak_F9N54AYT8KQG). Such a struct, as `Token` (text, offset, length), becomes a class whose instances are never changed: where C changes a copy, make a new one |
| Linked list or tree pointer (`pNext`, `pLeft`) | `Option[T]` field (`T?`) | `None` replaces `NULL`. Natively, `p = Some(b)` into a local `Option` declared outside the block that made `b` can leave `p` pointing at freed memory after the block (ask B11): make the object at the function's top level and `return Some(b)`, or link it into a field. A generic method that stores its `Option[T]` parameter as given takes no reference to the object (ask B12, ak_3KTXRWHJR2QE), which is freed once the caller's reference goes: rewrap it (`match (data) { Some(x) => { stored = Some(x); } ... }`), as `Hash[T].insert` does. Likewise a function that stores a list parameter into a field as given (ask B13, ak_237PT7WSX77Z): store a copy |
| Table of function pointers (`sqlite3_vfs`, `sqlite3_io_methods`, `sqlite3_pcache_methods2`, `sqlite3_mutex_methods`, `sqlite3_module`) | `interface` | One implementing class per C implementation. Declare interface methods plain and implement them with `modifier` methods: `modifier func` in an interface does not parse in 1.36.1 (ask ak_P6DHJXPR2WAH). Natively, `r = Some(i)` into a local `Option` of the interface takes no reference (ask ak_4JY38CDR4DKA): return `Some(i)` directly, or store into a field. A method that C leaves NULL is a `has…` flag beside the object (decision 0012) |
| Single callback (`xDel`, `xCompare`, `xFunc`) | `fn(...)` type | Keep a stored callback in a plain `fn` field with a no-op default, not `Option[fn]`: natively, `Some(f)` of a closure parameter takes no reference (ask ak_A4AWT06P4GZ1) |
| Several results (`int sqlite3Foo(..., T **ppOut)`) | A tuple | Natively, a class value bound by destructuring (`let (rc, p) = f()`) is lost when stored in a list or `Option` (ask ak_KSKZKZDK50VT): keep the tuple whole (`t.0`, `t.1`) when the class value is kept. Bind it to a fresh `let` in each turn of a loop and take an `Option` out of it with `match`: `r.1.unwrap()` of a tuple held in a reassigned `var` releases the object once too often |
| `#define` constant | `pub const` | Keep the C name: `pub const SQLITE_OK: int = 0;` |
| Function-like macro | `func` | Name it as the macro, camel-cased: `get4byte` becomes `get4byte` in `sqlite.util.bytes` |
| `SQLITE_ENABLE_*` / `SQLITE_OMIT_*` | `pub const` booleans in `sqlite.config`, generated from `oracle/compile-options.txt` | `if (ENABLE_STAT4) { ... }`. Keep the code for options the profile turns off only when a later epic needs it |

## 4. Bytes

All byte access goes through `sqlite.util.bytes` (decision 0002): `get2/get4/put2/put4`, `getBE/putBE`,
`getVarint/putVarint`, `getVarint32/putVarint32`, `copy`, `move`, `fill`, `compare`. No other module indexes a
`ByteBuf`'s list directly. Pages are never copied implicitly. A function that needs a copy calls `clone` and says why.

A parameter with no verb is read-only in Loup, even a class reference. A function that writes into a buffer takes it
as `edits b: ByteBuf`, and the caller says so: `put4(edits: page, off, v)`. Readers take a plain `b: ByteBuf`.
(`edits`, `shares` and a `modifier` method cost the same in a native build; `edits` says what the call does.)

## 5. Control flow

| C | Loup |
|---|---|
| `goto end` / `goto abort` to a cleanup block | Put the body in a labeled `do { ... } while (false)` (or a labeled loop) and `break` out of it to the cleanup that follows. When the cleanup only frees, ARC already does it, so return directly |
| `goto` back to retry (`goto restart`) | A labeled `while (true)` with `continue restart` |
| `switch` with fall-through | `if` / `else if` chains, or `match` on an int with arms that call a shared helper for the fall-through part |
| VDBE's big opcode `switch` in `sqlite3VdbeExec` | One function per `case`, in C's order, named after its opcode (`opAdd` for the cases that share `OP_Add`'s code) and marked `# C: case OP_Add, OP_Subtract, ...`. The locals the cases share are fields of an `Exec`; a case that ends in a `goto` returns the label as a `D_*` code (`D_NEXT` is `break`, `D_JUMP` is `jump_to_p2`, `D_ERROR` is `abort_due_to_error`) and the loop in `vdbeExec` acts on it. Loup's `match` on an int takes literal numbers only, so the dispatch is generated: `scripts/gen-opcodes.py` writes `dispatch()` from the `# C: case` lines, and `scripts/test.sh` fails when it is out of date. An opcode without a function stops the program, naming itself |
| An array that C shares by pointer and that must stay shared (`aMem` of a frame and of the `Vdbe`) | A Loup list is a value: `b.l = a.l` copies it, and a later `push` or element assignment on one is not seen by the other. The class objects in it are shared, so registers (`Mem`) and instructions (`VdbeOp`) are read and written through the list of whoever holds it (`p.aMem[i].flags = ...`), and a copy taken for later (a frame's copy of its caller's cursor list) is taken again each time it is needed |
| `for(i=0; i<n; i++)` | `for (var i = 0; i < n; i = i + 1)` or `for (i in 0..n)` |
| `a ? b : c` | `if (a) { b } else { c }` (an expression) |
| `x++` inside an expression | A separate statement before or after |
| A function returning two values into existing variables | `let (m0, m1) = f(); r0 = m0; r1 = m1;`. **Never** `(r0, r1) = f();`: Loup 1.36.1 accepts it and silently does nothing (ask ak_KK43KH59X70D). `scripts/test.sh` refuses it |
| A constant table of named codes (`[TK_SELECT, TK_ID, ...]`) | Numbers, with the names in a comment or generated. A const list built from consts that an imported module imported reads empty in the 1.36.1 interpreter (ask ak_9T1V5PHTQVJC); the native lane catches it, the interpreter alone does not |
| Two's complement negation of a `uint64` (C's `~v + 1`) | `(0 as wrapping uint64) - x`. `bnot x` of a `wrapping uint64` with the top bit set overflows in the 1.36.1 interpreter (ask ak_WBEY0C6Z69GH) |
| Assignment inside a condition (`while( (rc = step())==SQLITE_ROW )`) | Assign first, then test: `rc = step(); while (rc == SQLITE_ROW) { ...; rc = step(); }` |

### Memory: circles, and values that the native build does not release

The native build counts references and does not look for circles, so what C frees explicitly the port must also let go of:

- **Break a circle where C frees the object.** `parseObjectReset` cuts the back pointers of the syntax tree (`Window`,
  `AggInfo`, compound `SELECT`s, which the parse lists in `aWindow`, `aAggInfo` and `aCompound`; a copy of a `SELECT` for
  the schema has none), `btreeClose` lets go of page 1 and of the busy handler, `vdbeDelete` and
  `frameDelete` empty the `Vdbe` and its frames, and the page cache drops a page's extra object. A new pointer to a parent
  needs such a place.
- **Name a list, an `Option` of one, or a tuple before using it.** The compiler of Loup 1.36.1 forgets to release many of
  them otherwise (ask B19). An `Option` of a class is affected only in the two rows of
  the table that say so.

| Never released | Write |
|---|---|
| `return Some(f())`, `return Some(z[i:j])`, `x = Some(f())` | `let t = f(); return Some(t);` |
| `return f();`, where `f` returns an `Option` of a list, or a tuple and is recursive | `match` on it and return `Some(t)` or `None`; `let r = f(); return (r.0, r.1);`, or a loop |
| `f(g())`, `f(Some(z))`, `f(z[i:j])`, `z[i:j].len()`, `for (c in z[i:j])`, with a list or an `Option` of one | `let t = g(); f(t);` |
| `let z = format("..", [PrintfArg.Int(i)]);`: a list of enums written in a call that returns a list | `let args = [..]; let z = format("..", args);` |
| `var o: Option[list[uint8]] = None;`, assigned later | `let noText: Option[list[uint8]] = None; var o = noText;` |
| `o = f();` into such a variable | `let oNew = f(); o = oNew;` |
| `f(if (b) { z } else { g() })`, `return if (b) { z } else { g() };`, `let t = if (b) { g() } else { h() };` with tuples | An `if` statement, or a function with two `return`s |
| `f(E.Case(g(), None))`: an enum built from a call's `Option` of a class | `let e = g(); f(E.Case(e, None));` |
| In a generic class: `var o: Option[T] = None; .. o = Some(x); this.l.push(o);`, or pushing a parameter of type `Option[T]` | `match (o0) { Some(x) => { this.l.push(Some(x)); } None => {} }` |
| `f(x).0`, `match (f(x).1)`, where the tuple holds an object or a list | `let r = f(x);` first |
| `z[i:j]` of a parameter | `let z = z0;` first |
| A tuple or an `Option` of a list from a function in a variable (`gInit(db)`) | An object that the function fills (`HookResult`) |
| An `Option` or a list from a method of an interface (ask B20) | A class instance, or an object that it fills |
| Anything that holds a class of our own named `Mem` (ask B21) | Another name: `MemCell` |
| `o.m(a)`, where `a` is a list parameter of the function itself and `m` a method of an interface (ask B22) | `let b = a; o.m(b);` |
| `func() { .. a .. }`, a closure that uses a list parameter of the function itself (ask B22) | `let b = a;` first, and `b` in the closure |
| `o.m(z)`, where a method `m` of any other class has other parameters (ask B22) | A name of its own; `scripts/check-method-names.py` finds them |
| `var w: C;` without a value, set in each branch of an `if` (ask B19) | The value first, then `let w = C(v);` |
| `h.find(k)[0]`, `gTable.elemData(i).unwrap()`: a method of a generic class (`Hash`) whose result is used at once | `let h = gTable; let e = h.elemData(i);` |
| `let l = f(x).a;`, `x == f(y)`, where `f` returns an object or an `Option` of one | `let o = f(x);` first |
| `let z = o.unwrap(); g(Some(z));`, with an `Option` that came from a call | `g(o);` |
| `let z = if (b) { l[1] } else { d };`, or a `match` as a value, then `Some(z)` | `var z = d; if (b) { z = l[1]; }` |
| `g([E.Text(z), E.Int(f(x))])`: a list of enums that hold something, written in a call that returns a tuple, a list or an object, or with a call that is not its first element | `let args = [..]; g(args);` |
| `g(a + b)` and `a + b + c` with lists of enums | `let two = a + b; let all = two + c;` |
| `z[i:j]` or `z + w` straight on a parameter or on the name in an arm of a `match` | `partOf(z, i, j)`, `joined(z, w)` of `sqlite.util.bytes` |
| `new(z: list[T]) { this.z = z[0 : z.len()]; }`: a constructor that slices its parameter | `this.z = z;`: lists are values |
| `var d = p; .. d = f();`, where `p` is a parameter of the type `Option` of a list | A function that returns the `Option` |
| `for (ch in s)` over a string: each character that is not ASCII | `s.byteLength()` and `s.byteAt(i)`; `textBytes` does |
| `[x] + l`, a list of objects with one in front | `var l2 = [x]; for (y in l) { l2.push(y); }` |
| `f(z, C())`: a new object as an argument, in a loop or in the tail of a function | `let o = C(); f(z, o);` |
| `o.s = if (b) { s1 } else { s2 };` with strings: one reference too many | `var s = s2; if (b) { s = s1; } o.s = s;` |
| `let z = match (o) { Some(x) => { x } None => { d } };` with a list: `z` dangles, a use after free (ask B23) | A function with `match` and two `return`s (`textOr` in `ext/rbu/rbuint`) |
| `let a = match (o) { Some(n) => Arg.Int(n), None => Arg.Int(0) };`, an enum, then `[a]`: does not build (ask B24) | A function that returns the enum, as `textArg` does |
| `return z;`, where `z` is a local `Option` of a list, or a list that another path returns from a call | `match (f()) { Some(x) => { return Some(x); } None => { return None; } }`, or a plain list, empty for NULL |
| `let z = g(); if (..) { return z; } return z + w;`: the copy that is not returned | One variable that is changed, and one `return` |
| `[textArg(z)]` with a `var z: Option[list[uint8]]` that a loop builds up | A plain list, and `PrintfArg.Text(z)` |
| `Some(textBytes("main"))`, `c.z = Some(f().z)`: an `Option` built from a call | The value in a name first, then `Some(z)` |
| `var x: Option[fn(): int] = None; .. x = Some(o.f);`: what the closure holds | The function itself, and a `bool` |
| A closure in a field, replaced by another one (`pMem.xDel = f`) | An object that holds the closure (`Xdel`) |
| A tuple from a method of an interface (ask B20) | An object (`Fts5Inst`) |
| `func() { l.push(C(z)); }`, a closure that makes an object from its list parameter | Call a function that does it |

Not every use of these forms leaks: it depends on the types and on what stands around it. So measure, and name what
valgrind points to. `scripts/leak-check.py` finds both kinds: it runs each of its statements hundreds or thousands of
times in the native shell (about eight minutes for all, or name the ones to run). Add a statement for a feature it does
not reach, and find the place with `valgrind --leak-check=full`.

## 6. Errors

- **Result codes stay result codes.** Internal functions return the C `int` rc (`SQLITE_OK`, `SQLITE_CORRUPT_BKPT`,
  ...) exactly as in C. That keeps the port mechanical and its error paths reviewable line by line against C.
  Out-parameters become returned tuples or fields: `(rc, value)`.
- **Exceptions are for bugs only.** A broken invariant may `panic("...")` where C has `assert()`. SQL-level and I/O
  errors never throw.
- **Out of memory.** The libOS heap is fatal when it cannot grow, so most `mallocFailed` paths cannot happen.
  Keep the flags where the C behaviour after OOM is observable (`SQLITE_NOMEM` from limits such as
  `SQLITE_MAX_LENGTH`); drop pure allocation-failure branches, with a `# C: OOM path dropped` note.
- **The public API (E24)** has C's functions, with result codes (decision 0014). The idiomatic layer above it
  (`sqlite.client`, decision 0015) maps them to exceptions, and those to `Result`, for callers, in one place: `check` of
  `sqlite.client.core`. An exception never passes through SQLite's code: a callback's is caught where SQLite calls it.

## 7. Platform

The core calls the platform only through three interfaces: **VFS**, **mutex** and **memory/status**. A module
outside `os/` and `mutex/` never imports `io.*`, `system.*` or `sync.*`. That keeps the Helios port to one VFS and
one mutex implementation (decision 0001).

Threads (decision 0016): a function that C guards with `sqlite3_mutex_enter(db->mutex)` starts with
`mutexEnter(db.mutex); defer mutexLeave(db.mutex);`. A module variable that is written after `initialize()` needs a
mutex around its reads as well, even where C would need none, if it holds an object, list or string: keep state in the
connection or the parse. An object behind an interface gets its class back with `as` (`p as MemPage`).

The VFS is two interfaces of `sqlite.os.os` (decision 0008): `VfsMethods`, the methods of an `Sqlite3Vfs`, and
`OsFile`, what an open file can do, held by the caller's `Sqlite3File` (`pMethods` is `None` while it is not open).
Code above the VFS calls only the `os*` wrappers (`osRead`, `osLock`, `osFileControl`, ...), and gets results
that C returns through pointers in `IntOut`, `FloatOut`, `TextOut`, `BufOut` and `ShmOut`. Files of the operating
system are the unix VFS's (`sqlite.os.unix`, decision 0013), which runs in native builds only and which a program
registers with `osInit()`. The pager and the b-tree are tested on the memdb VFS (`sqlite.os.memdb`), and the pager
also on `kv` (`sqlite.tests.kvfs`, decision 0009), a VFS of named in-memory files that has what memdb lacks: journal
files, locks that exclude other pagers, and failures on request. `kv` logs every call, and the oracle has the same VFS
in C, so the pager's tests compare the port's file operations with C's, bytes included.

A function of main.c or pragma.c that a lower layer needs (the pager reads URI parameters) goes in a module that
both can import, since Loup rejects import cycles: `sqlite.util.uri` holds `sqlite3_uri_parameter` and the
boolean and safety-level parsers. Where a lower layer must call up (`sqlite3PagerCheckpoint` runs a statement
through `sqlite3_exec`), it calls a hook that the upper layer installs (`installStartTransactions`).

## 8. Tests

- **Port behaviour, not structure, into tests.** For each module, write known-answer tests whose expected values
  come from C SQLite, not from reading the code. `oracle/build/sqlite3` answers most questions directly:
  `oracle/build/sqlite3 :memory: "select hex(...)"`.
- **Internal functions get known-answer files.** `oracle/kat/kat.c` includes the amalgamation, so it can call
  SQLite's static functions (`sqlite3PutVarint`, `sqlite3AtoF`, ...). Add a subcommand for the module, list it in
  `oracle/kat/gen.sh`, and run `oracle/kat/gen.sh`: it writes `packages/sqlite/tests/data/<name>.kat`, which is
  committed. Tests read it with `readText("tests/data/<name>.kat")`.
- **Check that a new test can fail:** break the code on purpose once and watch the test catch it.
- **A known-answer driver prints only what C has set.** C leaves memory as it was where a Loup object starts at
  zero: the fields of a cursor that `allocateCursor` does not clear, the `enc` of a register that only
  `OP_MakeRecord` wrote, the registers of a statement after an error. Printed, they record whatever the memory
  held, and the answer changes with the cases before it. Print a field once C has written it, set a register
  before the case prints it, and after an error reset the statement and set its registers again before stepping.
- **Once statements run end to end**, every module is covered by the oracle corpus (`oracle/run.py check --impl`).
  Add a corpus script when a feature lands, and record its golden with the reference build.
- **Every test runs twice:** `loup test` runs it in the interpreter, and `scripts/native-tests.py` builds the same
  files natively and runs them. So a test file must also be valid `host.dual`: declarations only at module scope.
  The tests in `tests/native/` and `tests/threads/` run natively only, the latter with `--runtime libos`.
- **The interpreter needs about 35 bytes for a byte that a database stores**, and `loup test` stops a file (exit 134)
  at 4 GB, a quarter of which the port itself takes. So a test must not store much: a long text comes from
  `replace(hex(zeroblob(n)),'00',...)`, not from a recursive query in a subquery, which stores all the shorter texts
  too (87 MB for 5000 of them: `fts3_test` did not finish for that reason). `ast_test` stopped too on Loup 47f6f72d7
  and 33702626a and passes at 082df382c.
- **A slow test file runs in parts**, so that each stays well below the 360 seconds of `scripts/test.sh` and they run
  at the same time. It is a corpus test: `cases_x()` returns `parts(12)`, and `test_x(zPart: string)` calls
  `runPart("tests/data/x.kat", zPart)` (`sqlite.tests.sqlscript`). `loup test` runs each part on its own with its own
  time limit, `scripts/native-tests.py` one after another. The scripts of the file are dealt out at each `@reset_db`,
  which also seeds the PRNG anew, so they must not use what an earlier one left. Loading the port takes 45 s of each
  part, so do not make more of them than needed; a part should take two to three minutes.
- **Loup 1.36.1, the release, checks the port and runs its interpreted tests, but cannot build it natively:** the
  methods of an enum of another module do not compile (E_OWN_UNKNOWN_TYPE), and without them the test programs crash
  at once. Loup main of 2026-12-28 can. To keep the first half working: no `match` of an integer with constants
  (write `if`), no `safe` or `modifier` in an interface, an `Option` parameter gets `Some(x)`, and no list constant made
  of other modules' constants (they read as None in the interpreter). `pragma.lphc` has numbers for that reason.
- **Incremental builds** (`separate = true` under `[build]`, or `loup build --separate`; Loup main since 2026-12-28,
  082df382c) keep one object per module in `.loup-cache/` and compile only what changed. `scripts/native-tests.py`
  uses them; run again without a change it takes 89 s, builds included. The front end still reads the whole program,
  which is most of the time: after an edit of one module the shell builds in 163 s, in place of 251 s for a whole
  build with the Loup before it (33702626a). Do not use them for programs that ship: nothing is inlined across
  modules, and the shell on Loup's own runtime takes 2.6 times as long for the same SQL (4.0 s for 1.5 s; on the C
  library about 1.1 times). An older Loup ignores the key in a hosted build.
- **Every gate runs through `scripts/test.sh`**, which CI also runs.

## 9. Before a module is done

- [ ] Header names the C file; every function has its `# C: name` line; function order follows C.
- [ ] Every wraparound is a `wrapping` type; everything else is checked.
- [ ] No byte access outside `sqlite.util.bytes`; no platform import outside `os/` and `mutex/`.
- [ ] Error codes and messages are byte-identical to C.
- [ ] Known-answer tests exist and pass under `loup test`; `scripts/test.sh` passes.
- [ ] Anything left out is listed in the module header with the reason.
