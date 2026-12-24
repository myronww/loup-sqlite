# 0005: Memory is accounted, not allocated

**Status:** proposed, 2026-12-14. Written at the start of E02 (memory management and status counters).

## Context

C SQLite allocates everything through its own layer (malloc.c over mem1.c, plus a per-connection lookaside
allocator for small objects). That layer does four things:

1. **Allocates and frees.** In Loup, ARC does this: objects and lists are freed when the last reference goes.
2. **Accounts.** Every allocation adds its size (rounded up to 8 on our oracle build) to the
   `SQLITE_STATUS_MEMORY_USED` counter, and its count to `SQLITE_STATUS_MALLOC_COUNT`. `sqlite3_memory_used()`,
   `sqlite3_memory_highwater()` and `sqlite3_status64()` report them.
3. **Enforces limits.** Past the soft heap limit, the heap is "nearly full": the page cache then recycles pages
   instead of allocating more. Past the hard heap limit, allocations fail and the statement gets
   `SQLITE_NOMEM`. Allocations over `SQLITE_MAX_ALLOCATION_SIZE` always fail.
4. **Makes failure testable.** Every allocation can fail, and SQLite's tests make the Nth one fail to walk
   every `SQLITE_NOMEM` path. `sqlite3BeginBenignMalloc()` marks failures the caller tolerates.

Lookaside only makes small allocations faster. It changes no result, only the `SQLITE_DBSTATUS_LOOKASIDE_*`
counters.

## Decision

The port keeps 2 to 4 and drops 1.

- **`sqlite.mem.malloc`** charges and releases sizes, not memory: `memCharge(n)` runs `sqlite3Malloc`'s
  accounting, limit and fault logic and returns the size charged (0 when the allocation "fails");
  `memRelease(size)` undoes it; `memRecharge(old, n)` is `sqlite3Realloc`. Sizes round up to 8, as on the
  oracle build, so a sequence of charges gives C's numbers exactly (checked against C in
  `tests/data/malloc.kat`).
- **Charges are released explicitly,** where C frees: the holder keeps the size charged and calls
  `memRelease` where C calls `sqlite3_free` (`sqlite3_str_reset`, `sqlite3_str_finish`, `zExtra` once its field
  is output). This keeps C's discipline: C leaks what it does not free, and the port's counters drift the same
  way, so a test that checks `sqlite3_memory_used()` returns to its start catches a missed release. Not by
  `finalize()` when ARC drops the holder: a live finalizable instance switches on the self-hosted
  interpreter's release tracer, which faults on `float` locals (asks.md B4). Text a function hands back
  (`sqlite3_str_finish`, `sqlite3_mprintf`) leaves uncharged; whatever keeps it (a value) charges it in turn.
- **What is charged:** the allocations that are large or whose size SQL controls, the ones limits are for:
  page-cache buffers, text and blob values, `sqlite3_str` growth, record and sorter buffers, and per-statement
  register and cursor arrays. Small fixed-size objects (an `Expr`, a `Table`) are not charged one by one.
  What an application gives a connection is (E24): its functions, collations and client data, and the error message.
  The parser is not: C keeps it on the stack.
  `sqlite3_memory_used()` therefore reports SQLite's working memory, not the process's total, and differs from
  C SQLite's figure for the same database. A charge sits next to the allocation it stands for, named by its
  C counterpart (`C: sqlite3DbMallocRawNN`).
- **Limits** (`sqlite3_soft_heap_limit64`, `sqlite3_hard_heap_limit64`, `sqlite3HeapNearlyFull`) apply to the
  charged bytes, with C's logic. `sqlite3_release_memory()` returns 0, as C does without
  `SQLITE_ENABLE_MEMORY_MANAGEMENT`.
- **Fault injection** (`sqlite.mem.fault`) fails the Nth charge, once or repeatedly, as `test_malloc.c`'s
  fault simulator does, and counts benign failures. It exists for our tests; it is not in the public API.
- **Lookaside is not ported.** Connections behave as if lookaside were configured with no slots:
  `SQLITE_DBCONFIG_LOOKASIDE` is accepted and ignored, and the `SQLITE_DBSTATUS_LOOKASIDE_*` counters read 0.
- **`SQLITE_CONFIG_MEMSTATUS`** turns accounting off as in C: then nothing is counted and the heap limits are
  not enforced.
- **Per-connection** parts of malloc.c (`sqlite3DbMallocRaw`, `db->mallocFailed`, `sqlite3OomFault`,
  `sqlite3ApiExit`) arrive with the connection object; they call `memCharge` and set the connection's state.

## Consequences

- Hard heap limits and `SQLITE_NOMEM` behave as in C, so the NOMEM paths can be tested, and SQL cannot grow a
  value or a cache past the limit.
- `sqlite3_memory_used()` numbers are lower than C SQLite's and are not comparable across the two.
- Lookaside statistics are always 0. A program that tunes lookaside by them sees no effect, as on a C build
  with lookaside disabled.
- E04 (concurrency, decision 0016) put the accounting state behind the malloc mutex (`SQLITE_MUTEX_STATIC_MEM`) and the
  page-cache counters behind pcache1's.
