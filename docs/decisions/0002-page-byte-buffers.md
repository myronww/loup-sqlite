# 0002: Pages and records are `list[uint8]` behind one byte-buffer module

- Status: accepted (2026-12-14)
- Roadmap task: wi_1CD0AEGTQ59D ("Choose the byte-buffer and page representation")

## Context

Hosted Loup has no pointers. SQLite's pager, b-tree, record format, WAL and journal all work on raw byte arrays:
they read and write big-endian integers at offsets, decode varints, and move cell content around inside a page.

Loup collections are **values**: `var b = a;` copies a list, and so does passing it by value. A page passed around
by value would be copied on every call.

## Measurement

`bench/bytes` (Loup 1.36.1, native release build, x86_64): a 4096-byte page held in a class, 2,000,000 big-endian
32-bit put+get pairs, then 40,000 in-page moves of 2000 bytes.

| Representation | get4 + put4, ×2M | move 2000 B, ×40k (80 MB) | Memory per 4 KiB page |
|---|---|---|---|
| `list[uint8]` | 159 ms (~80 ns per pair) | 933 ms (~11.7 ns per byte) | 4 KiB |
| `list[int]` | 158 ms | 775 ms | 32 KiB |

C does the same work in a few nanoseconds per pair, and moves bytes at well under 0.1 ns each (`memmove`). Byte
access is the port's main performance risk.

## Decision

1. **Representation:** `list[uint8]`. It is as fast as `list[int]` and an eighth of the memory.
2. **Reference semantics:** every page, cell buffer and record buffer is a `ByteBuf`, a class around the list, so it
   is shared and never copied implicitly. Code that needs a copy asks for one.
3. **One module owns byte access:** all reads and writes go through `sqlite.util.bytes`. That covers big-endian
   get/put of 1, 2, 3, 4, 6 and 8 bytes, varints, bulk copy and move, fill, and compare. No other module indexes the
   list directly. When Loup gains a faster byte type or bulk-copy primitive, only this module changes.
4. **Ask loup for speed:** a `memmove`-class bulk copy within and between byte lists, and big-endian load/store
   intrinsics. This is filed with the loup project together with the E0P file-I/O ask.
5. **Track it:** `bench/bytes` is rerun on each Loup release. The E31 performance segment sets budgets against C
   SQLite once the b-tree works.
