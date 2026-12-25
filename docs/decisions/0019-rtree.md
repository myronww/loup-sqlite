# 0019: R*Tree and Geopoly

**Status:** accepted, 2026-12-25. Found while porting rtree.c and geopoly.c (E27).

## Context

rtree.c is one file, which includes geopoly.c at its end, so that Geopoly uses the static functions and the structures
of R-Tree. Both read and write nodes, which are blobs in a shadow table, and compare coordinates that are 32 bits: a
float, or an integer in an rtree_i32 table. An application can give R-Tree callbacks that say what a query wants.

## Decision

1. **One directory, `ext/rtree/`,** cut where the imports allow it: `rtreeint` (structures and nodes), `tree`
   (inserts, splits, deletes), `query` (constraints and the cursor), `table` (the module), `check` (rtreecheck),
   `geopoly` (polygons and their functions), `geotable` (the geopoly module) and `rtree` (the SQL functions, and what
   registers it all). `GeopolyTable` is a subclass of `RtreeTable`.
2. **Every connection has both,** as in a C library built with SQLITE_ENABLE_RTREE and SQLITE_ENABLE_GEOPOLY.
3. **A coordinate is kept as its 32 bits,** in place of C's union: a node and a polygon give back what was put in,
   the payload of a NaN included, and `dcoord` makes a number of the bits where one is compared. Comparisons are
   written in the direction that C's MIN and MAX have, as that decides what becomes of a NaN and of -0.0.
4. **The memory is not counted,** as in decision 0018: neither extension returns SQLITE_NOMEM of its own.
5. **The callbacks are closures.** `rtreeGeometryCallback` and `rtreeQueryCallback` (`ext/rtree/rtree`) are
   sqlite3_rtree_geometry_callback and sqlite3_rtree_query_callback. `RtreeQueryInfo` is the structure of both, whose
   context is what the closure holds.
6. **A node cuts its ties when it is released.** Nodes refer to their parents, and lie in the hash table, which
   refers to them. Loup does not collect cycles, so the end of a node clears both, where C frees the memory.

## Consequences

- The bytes of the shadow tables are C's, for every sequence of changes that was tried: a database goes back and forth
  between the two. `oracle/kat/rtree*.cases` and `geopoly.cases` compare them.
- What looks like a mistake in C 3.46.0 is kept where a program can see it. A text that does not begin with `[`, or a
  blob of 28 bytes or more that is no polygon, is put into a geopoly table without an error, with an empty box.
  `rtreecheck` answers "out of memory" for a node that has no bytes. `rtreenode` forgets the header of four bytes in its
  check of the size: C reads up to four bytes behind the blob there, the port zeros.
- A node with more than 255 cells is corrupt here. No table that SQLite writes has one, as it has at most 51 cells
  in a node; a changed table can, with large pages, and there C, which keeps the number of the cell in eight bits,
  can loop without end.
- Left out are SQLITE_RTREE_INT_ONLY, SQLITE_DEBUG and what GEOPOLY_ENABLE_DEBUG prints. `geopoly_debug` is there, and
  does nothing, as in C.
