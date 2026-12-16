# 0006: The parser is lemon's tables with a ported driver

**Status:** proposed, 2026-12-14. Written at the start of E11 s2 (grammar and AST); items 7 to 9 revised at
its end, as built.

## Context

SQLite's parser is generated: lemon turns parse.y into parse.c, an LALR(1) automaton stored as tables plus a
fixed driver (lempar.c) and one C block per grammar rule. In 3.46.0 it has 583 states, 409 rules (344 with an
action), 186 terminals and an action table of 2142 entries. Three things in it are hard to get right by hand
and visible to users:

- **What is accepted.** Precedence, associativity and `%fallback` (147 keywords that may serve as identifiers,
  depending on the state) decide which statements parse, and how.
- **Where a syntax error is reported.** `near "X": syntax error` names the token the automaton rejects, and
  `sqlite3_error_offset()` points at it. Applications and tests match these messages.
- **The order of the actions.** Actions build the AST and, for whole commands, generate code at once
  (`cmd ::= select` calls `sqlite3Select`). Their order fixes the order of errors such as "no such table".

The amalgamation already holds lemon's output for the pinned version, as it held keywordhash.h, whose tables
`scripts/gen-keywordhash.py` copies.

## Decision

1. **Tables are generated, not written.** A script, `scripts/gen-parser.py`, copies `yy_action`,
   `yy_lookahead`, `yy_shift_ofst`, `yy_reduce_ofst`, `yy_default`, `yyRuleInfoLhs`, `yyRuleInfoNRhs` and the
   `YY*` constants from the amalgamation's parse.c into `parse/parsetables.lphc`. `yyFallback` is already
   in `parse/tokens.lphc` (E11 s1). The automaton is therefore 3.46.0's, state for state.
2. **The driver is ported by hand** into `sqlite.parse.parser`: `yy_find_shift_action`,
   `yy_find_reduce_action`, `yy_shift`, `yy_reduce`'s dispatch, `sqlite3Parser` with SQLite's settings
   (`YYNOERRORRECOVERY`, `YYFALLBACK`, `YYWILDCARD`, the growable stack of `YYDYNSTACK` starting at
   `YYSTACKDEPTH` 100), `yyStackOverflow` ("parser stack overflow"), `yy_syntax_error` and `yy_accept`. It is
   about 400 lines of C.
3. **Tokens are immutable objects.** C's `Token` (a pointer and a length, copied by value) is a class holding
   the text's buffer, an offset and a length, never changed once made: a struct holding the text's list
   would copy it at each copy, and leaks it as an enum payload natively in Loup 1.36.1 (ask B10).
4. **Semantic values are an enum.** `YYMINORTYPE`, a C union, becomes `enum Minor` with one case per `%type`
   (Token, int, Expr, ExprList, Select, SrcList, IdList, With, Window, Upsert, OnOrUsing, Trigger step,
   and the small structs some rules use). `yy_destructor` frees what ARC does not: the memory charges that
   decision 0005 attaches to an object (an AST node itself is not charged).
5. **Actions are hand-translated** in `sqlite.parse.actions`, one `match` arm per rule number. Each arm quotes
   its rule from parse.y. If one function grows too large for the toolchain, it is split by rule-number range,
   as the porting guide allows for the VDBE switch.
6. **The AST builders the actions call are ported in E11** in their final modules: the constructors of
   expr.c (`sqlite3PExpr`, `sqlite3ExprAlloc`, `sqlite3ExprFunction`, `sqlite3ExprListAppend`, ...), select.c
   (`sqlite3SelectNew`, `sqlite3JoinType`), build.c (`sqlite3SrcListAppend*`, `sqlite3IdListAppend`), with.c,
   window.c and upsert.c. They need no schema.
7. **Code generation entry points come with their epics.** Rules for whole commands call 44 functions
   (`sqlite3Select`, `sqlite3Insert`, `sqlite3BeginTransaction`, `sqlite3CreateIndex`, ...) whose bodies
   belong to E12 to E18. In E11 each exists in its final module (`sqlite.compile.select`, `.insert`, `.build`,
   ...) with a stub body that records the call through `sqlite.util.treeview`: `call <C name>`, then one line
   per argument, as `name=<int>`, `name=T(n=<length>) <text>` for a token, `name="<text>"` for a string, or
   `name:` followed by the TreeView text of a tree (`name=NULL` when there is none). The record is a buffer
   in that module, which a test takes with `treeviewTake()`. The stubs free nothing: ARC does. Each epic
   replaces its bodies, and the record goes once the last body lands. `sqlite3FinishCoding` keeps one thing
   it does: it ends a statement without errors with `SQLITE_DONE`, which stops the token loop after it.
   `sqlite3MultiValues` takes only its `UNION ALL` path until its co-routine comes with E14.
8. **The AST types are one module.** Expr, ExprList, Select, SrcList, IdList, With, Window, Upsert, Trigger
   steps and their flags are in `sqlite.compile.objects`, as sqliteInt.h holds them in C. They refer to each
   other in cycles, and Loup rejects cyclic imports. The builders are in modules named after their C files
   (`sqlite.compile.expr`, `.select`, `.build`, `.window`, `.upsert`, `.trigger`, ...).
9. **The oracles.** For the driver and tables: the known-answer generator runs `sqlite3Parser` with the actions
   removed, on the amalgamation's own `yy_find_shift_action`, `yy_find_reduce_action` and tables, through
   the real token loop, and logs every shift, reduce, goto, accept and syntax error
   (`tests/data/parser.kat`). The port reports the same steps through a trace callback (C's
   `sqlite3ParserTrace`), and runs with its actions off for that test (`setActionsOff`).
   For the actions: `oracle/kat/ast.c` runs the real `sqlite3RunParser`, with its actions, on a copy of the
   amalgamation that `oracle/kat/patch-ast.py` changes in four places, each checked to apply exactly once:
   - in `yy_reduce`, the calls to the 44 code generators go to hooks (`oracle/kat/ast-hooks.h`) that print
     the stubs' record, byte for byte, and free what the real function would have taken;
   - `exprNodeIsConstantFunction` finds no function, as the port finds none until the registry (E19);
   - `sqlite3TreeView` reads the fields past a reduced node's size as 0, where C would print whatever memory
     follows the node (the port's reduced copies have those fields, at 0);
   - printf's `%p` prints the order in which an object was first printed since the last call, not its
     address, so that the record does not depend on memory layout (an ASan build prints the same file).
   No schema is needed: nothing that reads one runs. `tests/data/ast.kat` holds, per statement, the SQL, the
   record and the outcome (result code, error count, tail, error offset, message). The inputs are the
   parser's corpus (`oracle/kat/parse_corpus.h`, shared with `kat.c`), statements for each builder and its
   errors, and statements at the limits of a FROM clause, an expression's depth, a SET list and a compound
   SELECT.
   `tests/ast_test.lpscr` parses every other statement from inside a larger buffer, which checks that the
   offsets the actions keep count from the statement.
   The same oracle checks what E12 adds before code generation exists. `ast schema` builds real schemas
   (the hooks pass through to the code generators while a schema is created or read) and prints what a new
   connection reads back (`tests/data/schema.kat`, `tests/schema_test.lpscr`). `ast resolve` parses SELECTs
   against such a schema with the hook of `sqlite3Select` doing what `sqlite3Select` starts with, the
   authorizer's check and `sqlite3SelectPrep`, before it records the SELECT: the record is the expanded and
   resolved tree, with the tables of its FROM clauses and their columns, and the calls of a recording
   authorizer (`tests/data/resolve.kat`, `tests/resolve_test.lpscr`). The port's stub of `sqlite3Select` does
   the same when `setSelectPrepMode` is on.

## Alternatives not taken

- **A hand-written recursive-descent parser.** It would have to reproduce precedence, fallback and
  error positions by construction. There is no way to show it accepts the same language, and each divergence
  surfaces as a user-visible change.
- **Running lemon with a Loup template.** It would let parse.y changes regenerate the port, but needs
  lemon's C emitter rewritten for Loup's syntax and types. The version is pinned, so copying the tables gives
  the same automaton now. This can be revisited when the port moves to a newer SQLite.

## Consequences

- Accepted statements, error messages and error offsets match C by construction of the tables, and the trace
  oracle checks the driver shift by shift.
- Actions are the bulk of the work (344 blocks). The TreeView oracle checks what they build.
- Until E12 to E18 land, preparing a statement parses it and records its commands, but runs nothing.
- A stub's record and its C hook must change together. An epic that replaces a stub removes its hook from
  `patch-ast.py`'s list; the statements that called it then compare whatever that epic's tests compare.
- `parsetables.lphc` is large generated code. It is never edited by hand: rerun the script.
