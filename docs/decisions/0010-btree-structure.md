# 0010: The b-tree's types and conventions

**Status:** accepted, 2026-12-17 (E08 s1). Extended as btree.c's port proceeds.

## Context

btree.c works on pointers into page images: a cell is a `u8 *` somewhere in a page, in the temporary space of
the `BtShared`, or in a scratch buffer of the balancer. Its per-page object (`MemPage`) lives in the extra bytes
the pager keeps with each page and is found again with a cast. A page has two methods, chosen by its type, held
as function pointers. A `Btree` points at its connection and the connection's `Db` points at its `Btree`.

Loup has no pointers, no cast from an interface back to a class, and rejects import cycles between modules.
The build defines `SQLITE_OMIT_SHARED_CACHE`.

## Decision

1. **Two modules:** `sqlite.btree.btreeint` is btreeInt.h with the constants of btree.h (the classes `MemPage`,
   `Btree`, `BtShared`, `BtCursor`, `CellInfo`, `BtreePayload`); `sqlite.btree.btree` is btree.c, its functions
   in C's order. A public `sqlite3BtreeFoo` is `btreeFoo`; a static function keeps its C name, and where that
   would collide with a public one it ends in `Static`.
2. **A pointer into a page or a cell buffer is a `ByteBuf` and an offset.** A function that takes `u8 *pCell`
   takes `(pCell: ByteBuf, iCell: int)`. Inside one page the buffer is `pPage.aData` and only the offset is
   kept: `MemPage.aCellIdx` and `MemPage.aDataOfst` are offsets, and `aDataEnd` is `pBt.pageSize`.
   `CellInfo.pPayload` is `pPayload` and `iPayload`; the overflow cells of a page are `apOvfl[i]` and
   `apOvflOff[i]`.
3. **`BtShared.pTmpSpace`** is the whole allocation: C's pointer is 4 bytes into it, so a cell built there
   starts at `TMPSPACE_CELL` (4).
4. **A page's methods are numbers:** `MemPage.xCellSize` is one of `CELLSIZE_*` and `MemPage.xParseCell` one
   of `PARSECELL_*`; `cellSizeOf` and `parseCellOf` in `sqlite.btree.btree` call the routine a number names.
5. **Finding the `MemPage` of a pager page:** `MemPage` implements the pager's `PageExtra` (decision 0009) and
   is stored in `PgHdr.pExtra`. `PageExtra.reveal()` makes the object hand itself to the code that knows its
   class: `MemPage.reveal` stores the page in `BtShared.pRevealed`, where `btreePageFromDbPage` picks it up.
   A `MemPage` therefore keeps its `pBt` and its `pDbPage` as in C, and btree.c's functions keep their
   parameters.
6. **`MemPage.isInit` is the field `bIsInit`**, because `isInit()` is the method of `PageExtra`.
7. **Shared-cache mode is left out** with its `#ifndef SQLITE_OMIT_SHARED_CACHE` code: the table locks
   (`BtLock`), the list of sharable `BtShared` objects, `BtShared.nRef`, `pWriter`, `pLock`, and btmutex.c,
   whose functions are no-ops in this build. `sqlite3BtreeEnter` and `sqlite3BtreeLeave` are not called.
8. **Memory** is charged as C allocates it (decision 0005): the `BtShared`, its temporary space, a cursor's saved
   key and its overflow cache, and the scratch buffers of the balancer and of the integrity check.
9. **A `Db` holds its `Btree` as the interface `DbBtree`** (in `sqlite.db`, which `sqlite.btree.btreeint`
   imports), by the same double dispatch as item 5: `btreeOfDb(pDb)` asks the object to `reveal()` itself and
   returns the `Btree`.
10. **Corrupt pages.** Every page buffer has `PAGE_SLACK` (16) zero bytes past its end (pcache1), so a cell that
    starts in the last bytes of a corrupt page reads zeros where C reads the pager's extra space, and parsing
    ends as C's does. Nothing writes there: every copy names its size. Where C reads past other memory on a
    corrupt database (`apOld[]` in `balance_nonroot` when the cell counts do not add up), the port returns
    `SQLITE_CORRUPT` instead.
11. **The integrity check** (`btreeIntegrityCheck`) returns its message in an `ErrMsgOut` (C's `char **pzOut`,
    `None` for none) and its error count in an `IntOut`.

## Consequences

- `PageExtra` gains `reveal()`; nothing else in the pager changes.
- `Db` gains `pBt: Option[DbBtree]` (item 9); the VDBE's cursor opcodes reach the b-tree through `btreeOfDb`.
- Memory-mapped I/O is not ported (decision 0009), so `btreeSetMmapLimit` only records the limit.
