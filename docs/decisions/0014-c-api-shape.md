# 0014: The shape of the C API in Loup

**Status:** accepted, 2026-12-24. Found while porting main.c, vdbeapi.c, vdbeblob.c, table.c and loadext.c (E24 s1, s2).

## Context

E24 has two layers. The lower one is SQLite's C API, function by function, on which the idiomatic layer (E24 s3) and the
extensions (E25 to E28) are built, and which the tests compare with C. Much of that API is pointers: a callback takes a
`void*` of the application's, text is a `char*` with a destructor, and objects are freed by hand. Loup has closures,
byte lists and reference counting.

## Decision

1. **One Loup function for a C function**, named after it without `sqlite3_`, in camel case, with result codes as in C
   and out-parameters as a tuple. Nothing is thrown. `*_v2` and `*_v3` variants that only add parameters are one
   function. `sqlite3_bind_int` is `bindInt64`.
2. **A callback is a closure,** which holds what C passes back to it as `pArg`; a `has...` parameter that is false is
   C's NULL. The functions that set a hook do not return the previous `pArg`. A destructor is a closure without
   arguments.
3. **A pointer that SQLite only keeps is an object** that implements `DataPtr` (`sqlite.db`): client data, pointer
   values, auxiliary data. The module that knows its class gets it back with `as`.
4. **Bytes given to SQLite** come in two forms. `bindText` and `bindBlob` take a list, which is C's `SQLITE_TRANSIENT`.
   The `64`, UTF-16 and result functions take a `ByteBuf`, an offset, a length and an `Xdel`: static, transient or a
   function, with C's meanings.
5. **Bytes that SQLite gives** are a list. It has no terminator, and its length replaces the `*_bytes` call, which
   exists all the same because it converts the value. UTF-16 is a list of bytes, little-endian, the machine's order.
6. **A function of an application is a `FunctionImpl`**, whose setters give it the callbacks it has. They are registered
   under names of their own (decision 0007).
7. **An automatic extension has a name,** by which it is cancelled: closures cannot be compared, as C compares pointers.
8. **NULL handles** are `None` where C defines what a NULL does (`finalize`, `reset`, `sql`, `backupFinish`, ...). A
   connection is never NULL. A finalized statement and a closed connection still give `SQLITE_MISUSE`.
9. **What belongs to the application is not charged** (decision 0005): the result of `getTable`, the buffers of
   `serialize` and `deserialize`, a file name of `createFilename`. While a call runs, it is charged as in C.
10. **The error log is ported** (`sqlite.util.log`), without the messages that name a line of the amalgamation
    ("misuse at line 90416 of [96c92aba00]") and those of a system `malloc` that failed. The messages of the unix VFS
    keep the line numbers of C's `os_unix.c`, which tell the calls apart.
11. **`sqlite3_threadsafe()` is 1 only where threads may use the port** (decision 0016), though
    `sqlite3_compileoption_get` lists the options of the oracle's build. `sqlite3_config` is `config(op)` for the
    threading modes; its other options are functions of the modules that they are about.

Left out, as they have no use here: `sqlite3_free_table`, `sqlite3_free_filename`, `sqlite3_malloc` and its kind,
`sqlite3_database_file_object`, the memory alarm, `sqlite3_thread_cleanup`, `sqlite3_global_recover`;
`sqlite3_unlock_notify` (`SQLITE_ENABLE_UNLOCK_NOTIFY` is off); `sqlite3_load_extension` (`SQLITE_OMIT_LOAD_EXTENSION`); and
the UTF-16 forms of printf.

## Consequences

- `sqlite.tests.apirun` and its twin in C, `oracle/kat/api.h`, run scripts that call the API and print what comes back
  and which callbacks run (`oracle/kat/api*.cases`).
- What the parser and the code generator allocate is not charged, so when memory is short *while a statement is
  compiled*, C can fail where the port does not (decision 0005). Elsewhere the two run out of memory at the same call.
- A program in C cannot call the port. Exporting C functions would be a layer of its own.
