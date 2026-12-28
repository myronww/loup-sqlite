# 0017: The command-line shell

**Status:** accepted, 2026-12-24. Found while porting shell.c (E30).

## Context

shell.c is a program, not a library: 31,000 lines, of which half are extensions pasted in, one function of 3,600 lines
runs all the dot-commands, and what it needs of the system it takes from the C library: `FILE*`, `popen`, `system`,
`signal`, `localtime`, `exit`. Loup's native lane for the C library has no files or processes the port could use, and
the port's system calls are its own already (decision 0013).

## Decision

1. **The program is `apps/sqlite3`,** a few lines; everything else is in the package, as `sqlite.shell`, so that other
   programs can use the parts. `loup build` in `apps/sqlite3` makes `sqlite3`.
2. **The extensions in shell.c are modules of their own** in `ext/`, at the paths they have in SQLite's source tree
   (`ext/misc/shathree.lphc`, `ext/intck/intck.lphc`). Any program can register them; the engine does not import them.
3. **do_meta_command is a table and one function for each command.** The table keeps the order and the least number of
   letters of C's comparisons, because an abbreviation is the first command that it fits. The functions are in
   `settings`, `dbcommands`, `importer`, `info` and `help`. Where C jumps to `meta_command_exit` a function returns.
4. **`CFile` is the `FILE*`** (`shell/stdio`): a descriptor, a buffer, a pipe's process. Standard output is flushed
   before a child process starts and at the end, and for a terminal at each line; standard error is not
   buffered. The order of the two in one file is therefore C's.
5. **Processes are system calls** (`os/unixproc`): `fork` and `execve` of `/bin/sh -c`, `pipe2`, `wait4`.
6. **The handler of SIGINT only counts.** A handler may run between any two instructions, where a Loup function may not
   allocate, so it is assembly. It runs in a page that the shell copies it to, with the count in
    the page after it: Loup's own linker takes no writable data from assembly. A progress handler looks at the count
    and stops the statement, and a second signal ends the program.
7. **Local time is read from the TZif files** (`os/localtime`), with the rule for later years at the end of them. The
   unix VFS installs it, so `datetime(..., 'localtime')` works in every program that calls `osInit()`, not only here.
8. **Numbers of the C heap differ.** `.stats` shows what decision 0005 counts.

## Consequences

- `scripts/shell-tests.py` runs the cases of `apps/sqlite3/tests` and compares standard output, standard error and exit
  code with what the C shell printed. `--bless` writes those answers with `oracle/build/sqlite3`.
- `.archive` needs zlib, which the oracle's build does not have either: it is an unknown command, as in a C shell
  without it. `.session` came with E28, `.expert` and `.recover` with decision 0023. `-memtrace` and `-pcachetrace` are accepted and do nothing.
- There is no line editing, as in a C shell built without readline.
