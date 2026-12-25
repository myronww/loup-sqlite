# 0020: Sessions and changesets

**Status:** accepted, 2026-12-25. Found while porting sqlite3session.c (E28).

## Context

sqlite3session.c records what is changed in a database, through the pre-update hook, and makes a changeset or a patchset
of it, a blob whose format is documented. It also applies, inverts, combines and rebases them. An application gives it
callbacks: which tables to record, what to do with a conflict, and where the parts of a stream come from or go to.

## Decision

1. **One directory, `ext/session/`,** cut where the imports allow it: `buffer` (varints, records and buffers),
   `sessionint` (structures, tables and hashes), `session` (recording, differences and generating), `changeset`
   (the iterator and inverting), `apply` and `changegroup` (groups, concatenation and the rebaser). The functions are
   C's without `sqlite3`: `sessionCreate`, `changesetApplyV2`, `changegroupAdd`, `rebaserRebase`.
2. **A result is a tuple** of an error code and what C returns through pointers. A changeset is a `ByteBuf`.
3. **The callbacks are closures.** `xInput` gets an empty buffer and the number of bytes that are wanted;
   `xOutput` gets a buffer and the number of bytes in it. A filter that is not given is said with a flag, as elsewhere.
4. **The sessions of a connection hang on it** (`db.pPreUpdateArg`), as in C, where the hook's argument is the first of
   them. `sessionDelete` takes a session out, and an application must call it before it closes the connection.
5. **The memory is not counted,** as in decision 0018: nothing here returns SQLITE_NOMEM of its own.
   `sessionMemoryUsed` computes the sizes of C's allocations, and gives C's numbers.
   The values of an iterator are released where C frees them, as the text of a value is counted.
6. **A stream keeps the change that is being read.** `changegroupAddStrm`, `changegroupAddChange` on a streamed
   iterator, and `changesetConcatStrm`, which uses the first, go back to the start of the change once it is read. C
   3.46.0 may have moved the buffer by then, and reads other bytes: the result is a wrong changeset or SQLITE_NOMEM.
   It has a flag against this (`bNoDiscard`), which only applying sets. The port never discards the current change,
   and needs no flag.

## Consequences

- Changesets, patchsets and rebase information are C's, byte for byte, the order of the changes included, which comes
  from the hash tables: `oracle/kat/session*.cases` compare them.
- What looks like a mistake in C 3.46.0 is kept where a program can see it. A changegroup with a schema gives columns
  that were added later the value NULL, not their default, as the statement for the defaults is never stepped. When an
  indirect DELETE is rebased against another change of the row, the change is lost. `rebaserRebase` does not report
  that its changeset is damaged. Inverting an UPDATE of a table with no columns gives SQLITE_NOMEM.
  `changesetApplyV2Strm` does not know SQLITE_CHANGESETAPPLY_FKNOACTION.
- Bytes behind the end of a changeset read as zeros, and a record or a table's header that ends there is
  SQLITE_CORRUPT. C reads on into the memory after it, and loops without end if the name of a table has no end.
- Every connection can have sessions, as in a C library built with SQLITE_ENABLE_SESSION. Left out is the code for
  SQLITE_TEST and SQLITE_DEBUG.
- `.session` of the shell keeps the filter with its session. C's goes on asking the filter in the place of the array
  where the session was when it was opened, after `.session close` has moved it.
