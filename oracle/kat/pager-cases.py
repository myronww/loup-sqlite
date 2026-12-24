#!/usr/bin/env python3
"""Writes oracle/kat/pager.cases, the cases of "kat pager" (katPagerCmd in oracle/kat/kat.c).

A case is a script of commands, one per line; the commands are listed in katPagerCmd. Many cases repeat a
prelude (a database of a few pages, a pager opened on it) or a loop over pages, so they are written here.
After a change: python3 oracle/kat/pager-cases.py && oracle/kat/gen.sh

Numbers used below
  open flags (vfsFlags): 262 = READWRITE|CREATE|MAIN_DB, 257 = READONLY|MAIN_DB, 542 = a temporary database
                         (READWRITE|CREATE|DELETEONCLOSE|EXCLUSIVE|TEMP_DB), 1054 = the same, TRANSIENT_DB
  pager flags:           1 = PAGER_OMIT_JOURNAL, 2 = PAGER_MEMORY
  get flags:             1 = NOCONTENT, 2 = READONLY
  journal modes:         0 DELETE, 1 PERSIST, 2 OFF, 3 TRUNCATE, 4 MEMORY, 5 WAL
  savepoint ops (sp):    1 RELEASE, 2 ROLLBACK
  result codes:          5 BUSY, 7 NOMEM, 8 READONLY, 10 IOERR, 11 CORRUPT, 13 FULL, 14 CANTOPEN,
                         266 IOERR_READ, 778 IOERR_WRITE, 1034 IOERR_FSYNC, 3850 IOERR_LOCK
"""
import pathlib
OUT = pathlib.Path(__file__).resolve().parent / "pager.cases"
cases = []   # (comment, lines)

def case(comment, text):
    lines = [l.strip() for l in text.strip().split("\n")]
    cases.append((comment, [l for l in lines if l]))

def db(name="/a.db", pages=4, size=512):
    """A database file of `pages` pages whose bytes count up from the page number."""
    return "\n".join(f"put {name} {i * size} {size} {i + 1}" for i in range(pages))

def opened(k=0, name="/a.db", size=512, flags=0, vfs=262, extra=136):
    """A pager open on a file, with its first page in slot 16*k/4 (0, 4, 8 or 12)."""
    return f"""open {k} {name} {extra} {flags} {vfs}
pagesize {k} {size} 0
busy {k} 0
shared {k}
get {k} {4 * k} 1 0"""

def change(k, slot, pgno, seed, off=0, n=16):
    """Fetches a page into a slot, makes it writable and changes it."""
    return f"""get {k} {slot} {pgno} 0
write {slot}
fill {slot} {off} {n} {seed}"""

def touch(k, pgno, seed, slot=3):
    return change(k, slot, pgno, seed) + f"\nunref {slot}"

def many(k, first, last, seed):
    """Changes the pages first to last."""
    return "\n".join(touch(k, n, seed + n) for n in range(first, last + 1))

# ---------------------------------------------------------------------------------------------------------
# Opening and closing

case("a new database file: its names, sizes and what it reports", """
open 0 /a.db 136 0 262
names 0
info 0 7 0
sectorsize 0
header 0 16
close 0
files
""")
case("no name: a temporary file, not opened until it is needed", """
open 0 - 136 0 542
names 0
info 0 7 0
close 0
""")
case("an in-memory database without a name", """
open 0 - 136 2 542
names 0
info 0 7 0
close 0
""")
case("an in-memory database with a name", """
open 0 mem1 136 2 262
names 0
close 0
""")
case("the empty name is a temporary file", """
open 0 '' 136 0 542
names 0
close 0
""")
case("a relative name with URI parameters; nolock", """
open 0 rel.db?nolock=1&cache=shared 136 0 262
names 0
shared 0
get 0 0 1 0
begin 0 0 0
write 0
commit 0
unref1 0
close 0
files
""")
case("immutable=1: read-only, no locks and no hot journal check", f"""
{db()}
put /a.db-journal 0 512 7
open 0 /a.db?immutable=1 136 0 262
pagesize 0 512 0
shared 0
get 0 0 1 0
begin 0 0 0
unref1 0
close 0
""")
case("a name too long for its journal's name", f"""
open 0 /{'x' * 58} 136 0 262
open 0 /{'x' * 55} 136 0 262
names 0
close 0
open 0 {'y' * 70} 136 0 262
""")
case("a file that cannot be opened; a read-only file", f"""
open 0 /none.db 136 0 258
{db()}
chmod /a.db 1
{opened()}
info 0 7 0
begin 0 0 0
unref1 0
close 0
""")
case("opening fails: I/O error, and no memory at each allocation", """
fail open 1 10 0
open 0 /a.db 136 0 262
heaplimit 100
open 0 /a.db 136 0 262
heaplimit 300
open 0 /a.db 136 0 262
heaplimit 1000
open 0 /a.db 136 0 262
heaplimit 5000
open 0 /a.db 136 0 262
heaplimit 100
open 0 mem1 136 2 262
heaplimit 0
open 0 /a.db 136 0 262
close 0
""")
case("the page size of an existing file is read from its sector size and default; device characteristics", f"""
{db(pages=1, size=8192)}
sector 8192
open 0 /a.db 136 0 262
sectorsize 0
close 0
sector 65536
open 0 /a.db 136 0 262
close 0
sector 100
open 0 /a.db 136 0 262
sectorsize 0
close 0
sector 131072
open 0 /a.db 136 0 262
sectorsize 0
close 0
sector 16
open 0 /a.db 136 0 262
sectorsize 0
close 0
sector 1024
devchar 4096
open 0 /a.db 136 0 262
sectorsize 0
close 0
devchar 8
open 0 /a.db 136 0 262
close 0
devchar 8192
open 0 /a.db 136 0 262
shared 0
close 0
""")

# ---------------------------------------------------------------------------------------------------------
# Settings

case("page sizes", f"""
open 0 /a.db 136 0 262
pagesize 0 512 0
pagesize 0 1024 20
pagesize 0 65536 0
pagesize 0 0 8
pagesize 0 4096 -1
shared 0
get 0 0 1 0
pagesize 0 512 0
unref1 0
pagesize 0 512 0
heaplimit 100
pagesize 0 2048 0
heaplimit 0
pagesize 0 2048 0
shared 0
maxpage 0 0
maxpage 0 100
close 0
""")
case("the page size cannot change while the file has pages, the page count is known or pages are held", f"""
{db()}
open 0 /a.db 136 0 262
pagesize 0 512 0
shared 0
pagecount 0
get 0 0 1 0
pagesize 0 1024 0
maxpage 0 2
maxpage 0 10
unref1 0
pagesize 0 1024 0
shared 0
pagecount 0
close 0
""")
case("cache size, spill size, synchronous flags, locking mode, journal size limit", f"""
open 0 /a.db 136 0 262
cachesize 0 10
spill 0 0
spill 0 5
spill 0 -100
mmap 0
shrink 0
flags 0 1
flags 0 2
flags 0 3
flags 0 4
flags 0 11
flags 0 19
flags 0 35
flags 0 3
lockmode 0 -1
lockmode 0 1
lockmode 0 -1
lockmode 0 0
jlimit 0 -1
jlimit 0 1000
jlimit 0 -2
jlimit 0 0
close 0
open 0 - 136 0 542
flags 0 3
flags 0 4
lockmode 0 0
close 0
""")
case("journal modes of a file", f"""
{db()}
{opened()}
okjmode 0
jmode 0 1
jmode 0 3
jmode 0 2
jmode 0 4
jmode 0 0
begin 0 0 0
{touch(0, 2, 50)}
okjmode 0
commit 0
okjmode 0
jmode 0 4
unref1 0
close 0
""")
case("journal modes of an in-memory database: only memory and off", """
open 0 - 136 2 542
jmode 0 0
jmode 0 1
jmode 0 2
jmode 0 4
close 0
""")
case("leaving persist or truncate mode deletes the journal, when it can be locked", f"""
{db()}
{opened()}
jmode 0 1
begin 0 0 0
{touch(0, 2, 50)}
commit 0
files
jmode 0 0
files
jmode 0 3
begin 0 0 0
{touch(0, 2, 51)}
commit 0
files
unref1 0
jmode 0 4
files
jmode 0 1
shared 0
get 0 0 1 0
begin 0 0 0
{touch(0, 2, 52)}
commit 0
unref1 0
open 1 /a.db 136 0 262
pagesize 1 512 0
shared 1
get 1 4 1 0
begin 1 0 0
jmode 0 2
files
""")

# ---------------------------------------------------------------------------------------------------------
# Reading

case("reading pages: the cache, pages past the end, no content, bad page numbers", f"""
{db()}
open 0 /a.db 136 0 262
pagesize 0 512 0
shared 0
pagecount 0
header 0 100
get 0 0 1 0
data 0 0 16
get 0 1 2 0
get 0 2 2 0
page 1
lookup 0 3 2
lookup 0 4 3
get 0 5 4 0
get 0 6 9 0
data 6 0 4
get 0 7 3 1
get 0 8 0 0
get 0 9 2097153 0
get 0 10 3 0
ref 10
page 10
info 0 7 0
info 0 8 1
info 0 8 0
unref 1
unref 2
unref 3
unref 4
unref 5
unref 6
unref 7
unref 10
lookup 0 10 3
unref 10
unref 10
shrink 0
clearcache 0
unref1 0
clearcache 0
close 0
""")
case("the file changed behind the pager: the cache is reset", f"""
{db()}
{opened()}
get 0 1 2 0
unref 1
unref1 0
put /a.db 24 16 99
put /a.db 512 16 77
shared 0
get 0 0 1 0
get 0 1 2 0
data 1 0 4
unref 1
unref1 0
shared 0
get 0 0 1 0
get 0 1 2 0
unref 1
unref1 0
close 0
""")
case("a file whose size is not a whole number of pages, and an empty file", f"""
put /a.db 0 700 1
{opened()}
pagecount 0
get 0 1 2 0
data 1 180 12
unref 1
unref1 0
close 0
put /b.db 0 100 1
cut /b.db 0
{opened(1, "/b.db")}
pagecount 1
header 1 8
unref1 4
close 1
""")
case("reading fails", f"""
{db()}
open 0 /a.db 136 0 262
pagesize 0 512 0
fail read 1 266 0
header 0 16
fail lock 1 3850 0
shared 0
fail access 1 10 0
shared 0
fail size 1 10 0
shared 0
shared 0
fail read 1 266 0
get 0 0 1 0
shared 0
get 0 0 1 0
fail read 1 266 0
get 0 1 2 0
heaplimit 100
get 0 1 3 0
heaplimit 0
get 0 1 3 0
unref 1
unref1 0
close 0
""")

# ---------------------------------------------------------------------------------------------------------
# Writing

case("a first transaction on a new file", """
open 0 /a.db 136 0 262
pagesize 0 512 0
busy 0 0
shared 0
pagecount 0
get 0 0 1 0
data 0 0 8
begin 0 0 0
write 0
fill 0 0 16 65
get 0 1 2 0
write 1
fill 1 0 8 1
unref 1
commit1 0 - 0
files
commit2 0
files
unref1 0
close 0
files
cat /a.db 0 32
cat /a.db 512 8
""")
case("changing, adding and rolling back pages", f"""
{db()}
{opened()}
begin 0 0 0
begin 0 0 0
{change(0, 1, 2, 50)}
write 1
{change(0, 2, 6, 60)}
pagecount 0
files
cat /a.db-journal 0 32
unref 2
rollback 0
files
pagecount 0
page 1
data 1 0 8
unref 1
begin 0 0 0
{change(0, 1, 3, 70)}
{change(0, 2, 5, 80)}
unref 1
unref 2
commit 0
files
rollback 0
unref1 0
close 0
""")
case("a commit that changes nothing; a rollback that undoes nothing", f"""
{db()}
{opened()}
begin 0 0 0
commit1 0 - 0
commit2 0
begin 0 0 0
get 0 1 2 0
write 1
commit1 0 - 0
commit2 0
unref 1
begin 0 1 0
rollback 0
rollback 0
unref1 0
close 0
files
""")
case("the change counter is written once in a transaction, and in exclusive mode once per change", f"""
{db()}
{opened()}
lockmode 0 1
begin 0 0 0
{touch(0, 2, 10)}
commit 0
cat /a.db 24 4
cat /a.db 92 8
begin 0 0 0
{touch(0, 2, 11)}
commit 0
cat /a.db 24 4
begin 0 0 0
commit 0
cat /a.db 24 4
files
lockmode 0 0
begin 0 0 0
{touch(0, 3, 12)}
commit 0
unref1 0
files
close 0
""")
# With the journal off a rollback cannot undo anything: the pager is in the error state until its pages are
# released.
reset = "unref1 0\nshared 0\nget 0 0 1 0"
for mode, name in ((1, "persist"), (3, "truncate"), (4, "memory"), (2, "off")):
    case(f"journal mode {name}: commit, rollback, and a second transaction", f"""
{db()}
{opened()}
jmode 0 {mode}
begin 0 0 0
{touch(0, 2, 50)}
{touch(0, 3, 51)}
commit1 0 - 0
files
commit2 0
files
begin 0 0 0
{touch(0, 2, 60)}
{touch(0, 6, 61)}
files
rollback 0
files
cat /a.db 512 4
{reset if mode == 2 else ""}
begin 0 0 0
{touch(0, 4, 70)}
commit 0
files
unref1 0
close 0
files
""")
case("a journal size limit truncates a persistent journal", f"""
{db(pages=8)}
{opened()}
jmode 0 1
jlimit 0 1024
begin 0 0 0
{touch(0, 2, 50)}
{touch(0, 3, 51)}
{touch(0, 4, 52)}
{touch(0, 5, 53)}
commit 0
files
jlimit 0 0
begin 0 0 0
{touch(0, 2, 54)}
commit 0
files
jlimit 0 -1
lockmode 0 1
jmode 0 0
begin 0 0 0
{touch(0, 2, 55)}
{touch(0, 3, 56)}
commit 0
files
begin 0 0 0
{touch(0, 2, 57)}
rollback 0
files
unref1 0
close 0
files
""")
case("synchronous off, normal, full and extra, and full fsync", f"""
{db()}
{opened()}
flags 0 1
begin 0 0 0
{touch(0, 2, 50)}
commit 0
begin 0 0 0
{touch(0, 2, 51)}
rollback 0
flags 0 2
begin 0 0 0
{touch(0, 2, 52)}
commit 0
flags 0 4
begin 0 0 0
{touch(0, 2, 53)}
commit 0
flags 0 11
begin 0 0 0
{touch(0, 2, 54)}
commit 0
flags 0 3
begin 0 0 0
{touch(0, 2, 55)}
commit1 0 - 1
commit2 0
unref1 0
close 0
cat /a.db 512 4
""")
for dc, name in ((512, "safe append"), (1024, "sequential"), (2048, "undeletable when open"), (1, "atomic"),
                 (4096, "powersafe overwrite"), (2, "atomic 512")):
    case(f"a device that is {name}", f"""
sector 1024
devchar {dc}
{db()}
{opened()}
begin 0 0 0
{touch(0, 2, 50)}
{touch(0, 3, 51)}
sync 0 -
files
cat /a.db-journal 0 28
commit 0
begin 0 0 0
{touch(0, 2, 60)}
flush 0
{touch(0, 4, 61)}
rollback 0
files
unref1 0
close 0
cat /a.db 512 4
""")
case("sectors larger than pages: the pages of a sector are journalled together", f"""
sector 2048
{db(pages=10)}
{opened()}
begin 0 0 0
{change(0, 1, 6, 50)}
files
{change(0, 2, 7, 51)}
unref 1
unref 2
{touch(0, 12, 52)}
pagecount 0
commit 0
files
begin 0 0 0
{touch(0, 3, 60)}
{touch(0, 9, 61)}
rollback 0
files
begin 0 0 0
lookup 0 1 2
{touch(0, 11, 62)}
commit 0
unref1 0
close 0
files
""")
case("the page of the pending byte is never written, read or journalled", f"""
pending 2048
{db(pages=8)}
{opened()}
pagecount 0
get 0 1 5 0
begin 0 0 0
{touch(0, 4, 50)}
{touch(0, 6, 51)}
{touch(0, 9, 52)}
{touch(0, 10, 53)}
commit 0
files
begin 0 0 0
{touch(0, 4, 54)}
{touch(0, 11, 55)}
truncimg 0 4
commit 0
files
begin 0 0 0
{touch(0, 6, 56)}
rollback 0
unref1 0
close 0
""")
case("a database that shrinks is truncated at commit", f"""
{db(pages=8)}
{opened()}
begin 0 0 0
{touch(0, 2, 50)}
{touch(0, 7, 51)}
truncimg 0 5
pagecount 0
commit 0
files
begin 0 0 0
{touch(0, 2, 49)}
truncimg 0 3
rollback 0
pagecount 0
begin 0 0 0
{touch(0, 2, 52)}
truncimg 0 2
commit1 0 - 0
files
commit2 0
files
unref1 0
close 0
""")
case("a page that is not to be written; a page fetched without content in a transaction", f"""
{db(pages=6)}
{opened()}
begin 0 0 0
{change(0, 1, 2, 50)}
dontwrite 1
page 1
{change(0, 2, 3, 51)}
get 0 3 5 1
write 3
page 3
get 0 5 9 1
write 5
dontwrite 5
unref 1
unref 2
unref 3
unref 5
commit 0
files
cat /a.db 512 4
cat /a.db 2048 4
begin 0 0 0
{change(0, 1, 2, 60)}
savepoint 0 1
dontwrite 1
page 1
unref 1
commit 0
cat /a.db 512 4
unref1 0
close 0
""")
case("moving pages", f"""
{db(pages=8)}
{opened()}
begin 0 0 0
write 0
get 0 1 3 0
move 0 1 6 0
page 1
get 0 2 3 0
data 2 0 4
unref 2
get 0 2 7 0
write 2
move 0 2 4 0
page 2
unref 1
unref 2
commit 0
files
cat /a.db 1536 4
cat /a.db 2560 4
begin 0 0 0
write 0
get 0 1 2 0
get 0 2 5 0
unref 2
move 0 1 5 1
page 1
unref 1
commit 0
cat /a.db 2048 4
begin 0 0 0
{change(0, 1, 2, 90)}
unref 1
savepoint 0 1
get 0 2 8 0
write 2
move 0 2 2 0
page 2
sp 0 2 0
page 2
data 2 0 4
unref 2
rollback 0
unref1 0
close 0
files
""")
case("moving a page that must be synced before its old place is reused", f"""
{db(pages=8)}
{opened()}
begin 0 0 0
{change(0, 1, 3, 50)}
page 1
move 0 1 6 0
page 1
lookup 0 2 3
page 2
unref 2
unref 1
commit1 0 - 0
files
commit2 0
begin 0 0 0
{change(0, 1, 4, 60)}
heaplimit 100
move 0 1 7 0
heaplimit 0
page 1
unref 1
rollback 0
unref1 0
close 0
""")
case("moving pages of a temporary file and of an in-memory database; rekey", f"""
open 0 - 136 0 542
pagesize 0 512 0
shared 0
get 0 0 1 0
begin 0 0 0
write 0
{touch(0, 2, 10)}
{touch(0, 3, 20)}
{touch(0, 4, 30)}
commit 0
begin 0 0 0
write 0
get 0 1 2 0
move 0 1 4 0
page 1
lookup 0 2 2
data 2 0 4
unref 2
rekey 1 7 14
page 1
rekey 1 4 6
page 1
unref 1
rollback 0
unref1 0
close 0
open 0 - 136 2 542
pagesize 0 512 0
shared 0
get 0 0 1 0
begin 0 0 0
write 0
{touch(0, 2, 10)}
{touch(0, 3, 20)}
{touch(0, 4, 30)}
commit 0
begin 0 0 0
write 0
savepoint 0 1
get 0 1 2 0
move 0 1 4 0
page 1
get 0 2 2 0
data 2 0 4
unref 1
unref 2
sp 0 2 0
get 0 1 2 0
data 1 0 4
unref 1
commit 0
unref1 0
close 0
""")
case("flushing dirty pages; syncing and locking before a commit", f"""
{db(pages=6)}
{opened()}
flush 0
sync 0 -
begin 0 0 0
{touch(0, 2, 50)}
{touch(0, 3, 51)}
flush 0
files
{touch(0, 4, 52)}
exlock 0
sync 0 /super
files
commit1 0 /super 0
commit2 0
files
begin 0 0 0
{change(0, 1, 2, 60)}
flush 0
unref 1
rollback 0
files
unref1 0
close 0
""")

case("persist mode: a super-journal's name ends a journal that was longer; no change in exclusive mode", f"""
{db(pages=8)}
{opened()}
jmode 0 1
begin 0 0 0
{touch(0, 2, 50)}
{touch(0, 3, 51)}
{touch(0, 4, 52)}
{touch(0, 5, 53)}
commit 0
files
begin 0 0 0
{touch(0, 2, 54)}
commit1 0 /super 0
files
commit2 0
files
lockmode 0 1
begin 0 0 0
{touch(0, 2, 55)}
commit 0
files
begin 0 0 0
commit 0
files
begin 0 0 0
rollback 0
unref1 0
close 0
files
""")
case("a temporary file in persist and truncate mode", f"""
open 0 - 136 0 542
pagesize 0 512 0
cachesize 0 3
jmode 0 1
shared 0
get 0 0 1 0
begin 0 0 0
write 0
{many(0, 2, 6, 0)}
commit 0
files
begin 0 0 0
{many(0, 2, 4, 50)}
rollback 0
files
jmode 0 3
begin 0 0 0
{many(0, 2, 6, 80)}
commit 0
files
unref1 0
close 0
files
""")
for mode, name in ((1, "persist"), (3, "truncate"), (0, "delete")):
    case(f"a device whose files cannot be deleted while open keeps its journal open in {name} mode", f"""
devchar 2048
{db()}
{opened()}
jmode 0 {mode}
begin 0 0 0
{touch(0, 2, 50)}
commit 0
unref1 0
files
shared 0
get 0 0 1 0
begin 0 0 0
{touch(0, 3, 51)}
rollback 0
unref1 0
close 0
files
""")
case("the database file was moved or deleted: nothing more is written", f"""
{db()}
{opened()}
moved /a.db 2
begin 0 0 0
{touch(0, 2, 50)}
commit 0
moved /a.db 1
begin 0 0 0
get 0 1 2 0
write 1
write 1
unref 1
rollback 0
unref1 0
close 0
files
{opened()}
begin 0 0 0
{touch(0, 2, 51)}
moved /a.db 1
close 0
files
""")
case("a symbolic link, followed or refused", """
open 0 /sym.db 136 0 262
names 0
close 0
open 0 /sym.db 136 0 16777478
open 0 sym2.db 136 0 16777478
files
""")
case("sync with synchronous off; flags that only an open file takes", f"""
{db()}
{opened()}
flags 0 1
sync 0 -
begin 0 0 0
{touch(0, 2, 50)}
sync 0 -
exlock 0
commit 0
unref1 0
close 0
""")
case("large sectors: a page whose sector was journalled, written and cleaned is journalled alone", f"""
sector 2048
{db(pages=12)}
{opened()}
begin 0 0 0
{touch(0, 6, 50)}
flush 0
files
{touch(0, 7, 51)}
commit1 0 - 0
commit2 0
files
begin 0 0 0
{change(0, 1, 9, 60)}
{touch(0, 10, 61)}
flush 0
{touch(0, 11, 62)}
unref 1
rollback 0
files
unref1 0
close 0
""")

case("a journal size limit above the size of a persistent journal", f"""
{db(pages=8)}
{opened()}
jmode 0 1
jlimit 0 4096
begin 0 0 0
{touch(0, 2, 50)}
commit 0
files
unref1 0
close 0
""")
case("exclusive and persist: a savepoint opened while the journal is open and empty; the journal closed for mode off",
     f"""
{db(pages=6)}
{opened()}
lockmode 0 1
jmode 0 1
begin 0 0 0
{touch(0, 2, 50)}
commit 0
okjmode 0
begin 0 0 0
savepoint 0 1
{touch(0, 2, 60)}
{touch(0, 3, 61)}
okjmode 0
sp 0 2 0
get 0 1 2 0
data 1 0 4
unref 1
sp 0 2 5
sp 0 1 5
sp 0 1 0
commit 0
okjmode 0
jmode 0 2
files
begin 0 0 0
{touch(0, 2, 70)}
commit 0
jmode 0 1
begin 0 0 0
{touch(0, 2, 71)}
commit 0
jmode 0 4
files
begin 0 0 0
{touch(0, 2, 72)}
rollback 0
unref1 0
close 0
files
""")
case("moving a page inside a savepoint: a changed page is saved first, an unchanged page is not", f"""
{db(pages=8)}
{opened()}
begin 0 0 0
{change(0, 1, 5, 50)}
savepoint 0 1
move 0 1 7 0
page 1
get 0 2 6 0
move 0 2 8 0
page 2
sp 0 2 0
page 1
page 2
unref 2
unref 1
get 0 1 5 0
data 1 0 4
unref 1
rollback 0
unref1 0
close 0
files
""")
case("large sectors: a page that must be synced marks its whole sector, and only then", f"""
sector 2048
{db(pages=10)}
{opened()}
begin 0 0 0
{touch(0, 2, 40)}
flush 0
{change(0, 1, 9, 50)}
page 1
{change(0, 2, 11, 51)}
page 1
page 2
flush 0
page 1
page 2
{change(0, 3, 12, 52)}
page 1
page 2
page 3
unref 3
unref 2
unref 1
commit 0
files
unref1 0
close 0
""")
case("large sectors: a sector that grew after its first pages were synced", f"""
sector 2048
{db(pages=8)}
{opened()}
begin 0 0 0
write 0
truncimg 0 6
{change(0, 1, 5, 50)}
page 1
unref 1
flush 0
get 0 1 5 0
page 1
{change(0, 2, 7, 51)}
page 1
page 2
unref 2
unref 1
commit 0
files
unref1 0
close 0
""")
case("a file control fails: before a sync, on the first write, in the second phase of a commit", f"""
{db()}
{opened()}
fail fcntl 1 10 0
sync 0 -
begin 0 0 0
get 0 1 2 0
fail fcntl 1 10 0
write 1
write 1
fill 1 0 16 50
unref 1
commit1 0 - 0
fail fcntl 1 10 0
commit2 0
fail x 0 0 0
files
unref1 0
close 0
files
""")
case("closing with a connection asks whether the file was moved, unless checkpoints on close are off", f"""
{db()}
{opened()}
unref1 0
close 0 1
{opened()}
unref1 0
close 0 2
{opened()}
moved /a.db 1
unref1 0
close 0 1
""")

case("releasing an inner savepoint truncates the sub-journal only if no outer savepoint needs its pages", f"""
{db(pages=6)}
{opened()}
begin 0 0 0
{touch(0, 3, 9)}
savepoint 0 1
{touch(0, 2, 10)}
savepoint 0 2
{touch(0, 2, 11)}
sp 0 1 1
savepoint 0 2
{touch(0, 3, 12)}
sp 0 1 1
sp 0 2 0
get 0 1 2 0
data 1 0 4
unref 1
get 0 1 3 0
data 1 0 4
unref 1
rollback 0
unref1 0
close 0
files
""")

case("rolling back an outer savepoint: a page in the journal and in the sub-journal is restored from the journal", f"""
{db(pages=6)}
{opened()}
begin 0 0 0
savepoint 0 1
{touch(0, 2, 10)}
savepoint 0 2
{touch(0, 2, 11)}
{touch(0, 3, 12)}
sp 0 2 0
get 0 1 2 0
data 1 0 4
unref 1
get 0 1 3 0
data 1 0 4
unref 1
commit 0
cat /a.db 512 4
unref1 0
close 0
files
""")

case("the limit on the page count rises to the size a rollback restores and to the size of a file that grew", f"""
{db(pages=6)}
{opened()}
begin 0 0 0
write 0
truncimg 0 4
maxpage 0 4
rollback 0
maxpage 0 0
maxpage 0 6
unref1 0
put /a.db 3072 512 7
put /a.db 3584 512 8
shared 0
maxpage 0 0
pagecount 0
close 0
""")

case("persist mode: a journal header left by the last transaction where the next one would go is cleared", f"""
{db(pages=8)}
{opened()}
jmode 0 1
begin 0 0 0
{touch(0, 2, 50)}
{touch(0, 3, 51)}
flush 0
{touch(0, 4, 52)}
commit 0
files
begin 0 0 0
{touch(0, 2, 60)}
{touch(0, 3, 61)}
flush 0
{touch(0, 4, 62)}
commit 0
files
unref1 0
close 0
""")
case("an extra size for each page that is not a multiple of 8, in memory and on a file", f"""
open 0 mem2 130 2 262
pagesize 0 512 0
shared 0
get 0 0 1 0
begin 0 0 0
write 0
{many(0, 2, 4, 20)}
savepoint 0 2
{many(0, 2, 5, 40)}
rollback 0
unref1 0
close 0
open 0 /a.db 130 0 262
pagesize 0 512 0
shared 0
get 0 0 1 0
unref1 0
close 0
""")

case("a page fetched without its content inside a savepoint belongs to the savepoint", f"""
{db(pages=6)}
{opened()}
begin 0 0 0
write 0
savepoint 0 1
get 0 1 3 1
write 1
fill 1 0 16 70
page 1
unref 1
get 0 1 4 0
write 1
fill 1 0 16 71
unref 1
sp 0 2 0
get 0 1 3 0
data 1 0 4
unref 1
commit 0
files
unref1 0
close 0
""")
case("large sectors and a small cache: the pages of a sector are not spilled while it is being journalled", f"""
sector 4096
{db(pages=20)}
{opened()}
cachesize 0 2
begin 0 0 0
{touch(0, 10, 50)}
files
{touch(0, 18, 51)}
files
commit 0
files
unref1 0
close 0
""")

case("leaving persist mode inside a transaction deletes the journal that was kept", f"""
{db()}
{opened()}
jmode 0 1
begin 0 0 0
{touch(0, 2, 50)}
commit 0
files
begin 0 0 0
jmode 0 0
files
{touch(0, 2, 51)}
commit 0
files
unref1 0
close 0
""")

case("rolling back a savepoint restores a page that was moved away and is no longer in the cache", f"""
{db(pages=8)}
{opened()}
begin 0 0 0
{change(0, 1, 5, 50)}
savepoint 0 1
move 0 1 7 1
page 1
lookup 0 2 5
sp 0 2 0
lookup 0 2 5
page 2
data 2 0 4
unref 2
page 1
unref 1
commit 0
cat /a.db 2048 4
cat /a.db 3072 4
unref1 0
close 0
files
""")
case("the first page cannot be read: the cache is not trusted at the next lock", f"""
{db()}
{opened()}
unref1 0
shared 0
clearcache 0
fail read 1 266 0
get 0 0 1 0
fail x 0 0 0
shared 0
get 0 0 1 0
data 0 0 4
unref1 0
close 0
""")

case("the change counter of the file cannot be read when the file is locked again", f"""
{db()}
{opened()}
unref1 0
fail read 1 266 0
shared 0
fail x 0 0 0
shared 0
get 0 0 1 0
unref1 0
close 0
""")

# ---------------------------------------------------------------------------------------------------------
# Temporary files, in-memory databases and the cache spilling

case("a temporary file: pages spill to it when the cache is full", f"""
open 0 - 136 0 542
pagesize 0 512 0
cachesize 0 5
shared 0
get 0 0 1 0
begin 0 0 0
write 0
{many(0, 2, 14, 0)}
files
info 0 9 0
info 0 10 0
commit 0
files
begin 0 0 0
{many(0, 2, 9, 100)}
rollback 0
get 0 1 3 0
data 1 0 4
unref 1
begin 0 0 0
{many(0, 2, 5, 200)}
commit 0
unref1 0
shrink 0
close 0
files
""")
case("a transient file, without a journal", f"""
open 0 - 136 1 1054
pagesize 0 512 0
cachesize 0 3
shared 0
get 0 0 1 0
begin 0 0 0
write 0
{many(0, 2, 10, 0)}
files
commit 0
begin 0 0 0
{many(0, 2, 6, 50)}
rollback 0
unref1 0
close 0
files
""")
case("a file whose cache spills in the middle of a transaction, and spilling turned off", f"""
{db(pages=3)}
{opened()}
cachesize 0 4
begin 0 0 0
{many(0, 2, 12, 0)}
files
info 0 10 0
rollback 0
files
flags 0 3
begin 0 0 0
{many(0, 2, 12, 30)}
files
commit 0
files
spill 0 3
flags 0 35
begin 0 0 0
{many(0, 2, 12, 60)}
files
commit 0
unref1 0
close 0
""")
case("the cache spills inside a savepoint: the sub-journal takes the pages first", f"""
{db(pages=12)}
{opened()}
cachesize 0 4
flags 0 35
begin 0 0 0
{many(0, 2, 4, 0)}
savepoint 0 1
{many(0, 2, 12, 30)}
files
sp 0 2 0
get 0 1 3 0
data 1 0 4
unref 1
{many(0, 5, 12, 60)}
sp 0 1 0
commit 0
files
unref1 0
close 0
""")
case("an in-memory database: transactions and rollback", f"""
open 0 - 136 2 542
pagesize 0 512 0
shared 0
pagecount 0
get 0 0 1 0
begin 0 0 0
write 0
fill 0 0 8 1
{change(0, 1, 2, 10)}
{change(0, 2, 3, 20)}
commit 0
info 0 7 0
begin 0 0 0
write 1
fill 1 0 8 99
{change(0, 3, 5, 30)}
unref 3
truncimg 0 2
rollback 0
data 1 0 8
page 2
unref 1
unref 2
pagecount 0
get 0 1 2 0
data 1 0 8
unref 1
flush 0
unref1 0
close 0
""")
case("pagers on the memdb VFS", f"""
open 0 /shared 136 0 262 memdb
names 0
info 0 7 0
pagesize 0 512 0
busy 0 1
shared 0
get 0 0 1 0
begin 0 0 0
write 0
fill 0 0 8 1
{touch(0, 2, 10)}
{touch(0, 3, 20)}
commit 0
open 1 /shared 136 0 262 memdb
pagesize 1 512 0
busy 1 0
shared 1
get 1 4 1 0
data 4 0 8
get 1 5 3 0
data 5 0 8
unref 5
begin 0 0 0
{touch(0, 2, 30)}
commit1 0 - 0
unref1 4
commit1 0 - 0
commit2 0
begin 0 0 0
{touch(0, 3, 40)}
savepoint 0 1
{touch(0, 3, 41)}
sp 0 2 0
rollback 0
unref1 0
close 0
shared 1
get 1 4 1 0
get 1 5 2 0
data 5 0 8
unref 5
unref1 4
close 1
open 0 - 136 0 542 memdb
names 0
close 0
open 0 x 136 0 262 memdb
names 0
shared 0
close 0
""")

# ---------------------------------------------------------------------------------------------------------
# Savepoints

for inmem in (0, 1):
    case("savepoints: rollback and release, nested" + (", with the sub-journal in memory" if inmem else ""), f"""
{db(pages=6)}
{opened()}
begin 0 0 {inmem}
savepoint 0 0
{touch(0, 2, 10)}
savepoint 0 1
{touch(0, 2, 11)}
{touch(0, 3, 12)}
savepoint 0 1
savepoint 0 2
{touch(0, 2, 13)}
{touch(0, 4, 14)}
{touch(0, 8, 15)}
files
savepoint 0 3
{touch(0, 3, 16)}
{touch(0, 9, 17)}
pagecount 0
sp 0 2 2
pagecount 0
get 0 1 3 0
data 1 0 4
unref 1
get 0 1 8 0
data 1 0 4
unref 1
sp 0 2 1
pagecount 0
get 0 1 2 0
data 1 0 4
unref 1
sp 0 1 1
{touch(0, 5, 18)}
sp 0 2 0
get 0 1 2 0
data 1 0 4
unref 1
get 0 1 5 0
data 1 0 4
unref 1
sp 0 1 0
files
commit 0
files
cat /a.db 512 4
unref1 0
close 0
""")
case("savepoints: releasing the outermost empties the sub-journal; a rollback closes them", f"""
{db(pages=6)}
{opened()}
stmtspill 600
begin 0 0 0
savepoint 0 2
{touch(0, 2, 10)}
{touch(0, 3, 11)}
files
sp 0 1 1
{touch(0, 4, 12)}
sp 0 1 0
files
savepoint 0 1
{touch(0, 2, 13)}
{touch(0, 5, 14)}
files
sp 0 2 0
sp 0 2 0
sp 0 1 0
savepoint 0 3
{touch(0, 6, 15)}
rollback 0
files
begin 0 0 0
savepoint 0 1
{touch(0, 2, 16)}
commit 0
unref1 0
close 0
files
""")
case("savepoints with the journal off, in memory, and in an in-memory database", f"""
{db(pages=6)}
{opened()}
jmode 0 2
begin 0 0 0
savepoint 0 1
{touch(0, 2, 10)}
sp 0 2 0
sp 0 1 0
commit 0
jmode 0 4
begin 0 0 0
{touch(0, 2, 20)}
savepoint 0 1
{touch(0, 2, 21)}
{touch(0, 3, 22)}
{touch(0, 7, 23)}
sp 0 2 0
get 0 1 2 0
data 1 0 4
unref 1
sp 0 1 0
commit 0
unref1 0
close 0
cat /a.db 512 4
open 0 - 136 2 542
pagesize 0 512 0
shared 0
get 0 0 1 0
begin 0 0 0
write 0
{touch(0, 2, 30)}
savepoint 0 2
{touch(0, 2, 31)}
{touch(0, 3, 32)}
sp 0 2 1
{touch(0, 2, 33)}
sp 0 2 0
get 0 1 2 0
data 1 0 4
unref 1
sp 0 1 0
commit 0
unref1 0
close 0
""")
case("savepoints: no memory", f"""
{db(pages=6)}
{opened()}
begin 0 0 0
{touch(0, 2, 10)}
heaplimit 40
savepoint 0 1
heaplimit 100
savepoint 0 1
heaplimit 0
savepoint 0 1
{touch(0, 2, 11)}
heaplimit 40
savepoint 0 2
heaplimit 0
sp 0 2 0
rollback 0
unref1 0
close 0
""")

# ---------------------------------------------------------------------------------------------------------
# Hot journals

def hot(extra="", super_="-"):
    """/b.db and /b.db-journal: a database caught between the two phases of a commit."""
    return f"""{db(pages=6)}
{opened()}
begin 0 0 0
{touch(0, 2, 50)}
{touch(0, 4, 51)}
{touch(0, 8, 52)}
{extra}
commit1 0 {super_} 0
cp /a.db /b.db
cp /a.db-journal /b.db-journal
commit2 0
unref1 0
close 0
rm /a.db
files"""

case("a hot journal is played back", f"""
{hot()}
open 1 /b.db 136 0 262
pagesize 1 512 0
busy 1 0
shared 1
files
pagecount 1
get 1 4 1 0
get 1 5 2 0
data 5 0 4
unref 5
unref1 4
close 1
""")
case("a hot journal of another page size sets the page size", f"""
{hot()}
open 1 /b.db 136 0 262
shared 1
files
pagecount 1
close 1
""")
case("a journal is not hot while its database is being written, has no pages, or starts with a zero", f"""
{db()}
{opened()}
begin 0 0 0
{touch(0, 2, 50)}
open 1 /a.db 136 0 262
pagesize 1 512 0
shared 1
get 1 4 1 0
unref1 4
commit 0
unref1 0
close 0
put /a.db-journal 0 600 0
shared 1
get 1 4 1 0
files
unref1 4
put /b.db-journal 0 600 9
open 2 /b.db 136 0 262
shared 2
files
close 2
close 1
""")
case("a hot journal: the database is read-only, or the journal cannot be opened", f"""
{hot()}
chmod /b.db 1
open 1 /b.db 136 0 262
pagesize 1 512 0
busy 1 0
shared 1
close 1
chmod /b.db 0
open 1 /b.db 136 0 262
pagesize 1 512 0
busy 1 0
fail open 1 14 0
shared 1
files
close 1
""")
case("a hot journal: another pager holds the database", f"""
{hot()}
open 1 /b.db 136 0 262
pagesize 1 512 0
busy 1 0
open 2 /b.db 136 0 262
pagesize 2 512 0
busy 2 0
fail reserved 1 0 0
shared 1
busy 2 2
shared 2
files
get 2 8 1 0
unref1 8
close 1
close 2
""")
case("a hot journal with a super-journal that is gone is not played back", f"""
{hot(super_="/super")}
open 1 /b.db 136 0 262
pagesize 1 512 0
busy 1 0
shared 1
files
close 1
""")
case("a hot journal with its super-journal: played back, and the super-journal deleted", f"""
{hot(super_="/super")}
puts /super /b.db-journal
puts /super /gone.db-journal
open 1 /b.db 136 0 262
pagesize 1 512 0
busy 1 0
shared 1
files
close 1
""")
case("a super-journal that another journal still names is kept", f"""
{hot(super_="/super")}
cp /b.db-journal /c.db-journal
puts /super /b.db-journal
puts /super /c.db-journal
open 1 /b.db 136 0 262
pagesize 1 512 0
busy 1 0
shared 1
files
close 1
""")
case("a super-journal: a journal of another transaction, and no memory", f"""
{hot(super_="/super")}
cp /b.db-journal /c.db-journal
put /d.db-journal 0 600 3
puts /super /d.db-journal
puts /super /b.db-journal
open 1 /b.db 136 0 262
pagesize 1 512 0
busy 1 0
heaplimit 3000
shared 1
heaplimit 0
files
close 1
""")
case("damaged journals: cut short, a bad checksum, a bad page number, a bad header", f"""
{hot()}
cp /b.db /c.db
cp /b.db-journal /c.db-journal
cp /b.db /d.db
cp /b.db-journal /d.db-journal
cp /b.db /e.db
cp /b.db-journal /e.db-journal
cp /b.db /f.db
cp /b.db-journal /f.db-journal
cut /b.db-journal 1300
open 1 /b.db 136 0 262
pagesize 1 512 0
busy 1 0
shared 1
files
close 1
put /c.db-journal 1040 4 0
open 1 /c.db 136 0 262
pagesize 1 512 0
shared 1
files
close 1
put4 /d.db-journal 512 0
open 1 /d.db 136 0 262
pagesize 1 512 0
shared 1
files
close 1
put4 /e.db-journal 20 100
open 1 /e.db 136 0 262
pagesize 1 512 0
shared 1
files
close 1
put4 /f.db-journal 24 1000
open 1 /f.db 136 0 262
pagesize 1 512 0
shared 1
files
close 1
""")
case("a journal of several headers: a rollback after the journal was synced twice", f"""
{db(pages=12)}
{opened()}
cachesize 0 4
flags 0 35
begin 0 0 0
{many(0, 2, 12, 0)}
files
cat /a.db-journal 0 28
cp /a.db /b.db
cp /a.db-journal /b.db-journal
rollback 0
files
unref1 0
close 0
open 1 /b.db 136 0 262
pagesize 1 512 0
busy 1 0
shared 1
files
close 1
""")
case("a hot journal that fails to play back; a journal that fails to delete", f"""
{hot()}
cp /b.db /c.db
cp /b.db-journal /c.db-journal
open 1 /b.db 136 0 262
pagesize 1 512 0
busy 1 0
fail write 1 778 0
shared 1
shared 1
files
close 1
open 1 /c.db 136 0 262
pagesize 1 512 0
fail delete 1 10 0
shared 1
shared 1
files
close 1
""")

# The journal of hot(): a header of 512 bytes (the number of records at 8, the size of the database at 16, the
# sector size at 20, the page size at 24), then records of 520 bytes for pages 2, 4 and 1 at 512, 1032 and 1552
# (the page number, the page, a checksum).
for what, damage in (("a sector size below 32", "put4 /b.db-journal 20 16"),
                     ("a sector size above 65536", "put4 /b.db-journal 20 131072"),
                     ("a page size below 512", "put4 /b.db-journal 24 256"),
                     ("a page size above 65536", "put4 /b.db-journal 24 131072"),
                     ("a page size that is not a power of two", "put4 /b.db-journal 24 1000"),
                     ("a page size of zero", "put4 /b.db-journal 24 0"),
                     ("fewer records than it holds", "put4 /b.db-journal 8 1"),
                     ("more records than it holds", "put4 /b.db-journal 8 9"),
                     ("no count of records", "put4 /b.db-journal 8 0"),
                     ("a database size of 3 pages", "put4 /b.db-journal 16 3"),
                     ("the same page twice", "put4 /b.db-journal 1032 2"),
                     ("a page past the end of the database", "put4 /b.db-journal 1032 7"),
                     ("the page of the pending byte", "put4 /b.db-journal 1032 2097153"),
                     ("a page number of zero", "put4 /b.db-journal 1032 0"),
                     ("a damaged magic number", "put /b.db-journal 1 7 9"),
                     ("a header cut short", "cut /b.db-journal 20"),
                     ("nothing after its header", "cut /b.db-journal 512"),
                     ("a record cut short", "cut /b.db-journal 1800")):
    case(f"a hot journal with {what}", f"""
{hot()}
{damage}
open 1 /b.db 136 0 262
pagesize 1 512 0
busy 1 0
shared 1
files
shared 1
get 1 4 1 0
get 1 5 2 0
data 5 0 4
unref 5
pagecount 1
unref1 4
close 1
""")
# With the super-journal /super the journal is 2586 bytes: after the records, at 2560, the page number of the
# pending byte, the name (6 bytes at 2564), its length (at 2570), its checksum (at 2574) and the magic number.
for what, damage in (("a length of zero", "put4 /b.db-journal 2570 0"),
                     ("a length past the longest name", "put4 /b.db-journal 2570 100"),
                     ("a length past the journal", "put4 /b.db-journal 2570 3000"),
                     ("a wrong checksum", "put4 /b.db-journal 2574 7"),
                     ("a damaged magic number", "put /b.db-journal 2580 1 0"),
                     ("another name of the same length", "put /b.db-journal 2565 1 116")):
    case(f"a hot journal whose super-journal name has {what}", f"""
{hot(super_="/super")}
puts /super /b.db-journal
{damage}
open 1 /b.db 136 0 262
pagesize 1 512 0
busy 1 0
shared 1
files
get 1 4 1 0
get 1 5 2 0
data 5 0 4
unref 5
unref1 4
close 1
files
""")
case("a hot journal that is gone once the file is locked: another connection played it back", f"""
{hot()}
open 1 /b.db 136 0 262
pagesize 1 512 0
busy 1 0
fail access 2 -1 0
shared 1
files
get 1 4 1 0
data 4 0 4
unref1 4
close 1
files
""")
case("a super-journal whose other journal names another super-journal is deleted", f"""
{hot(super_="/super")}
cp /b.db-journal /c.db-journal
put /c.db-journal 2565 1 116
put4 /c.db-journal 2574 607
puts /super /b.db-journal
puts /super /c.db-journal
open 1 /b.db 136 0 262
pagesize 1 512 0
busy 1 0
shared 1
files
unref1 4
close 1
files
""")
case("a hot journal written on a device with larger sectors: its header says where the records start", f"""
sector 1024
{hot()}
sector 512
open 1 /b.db 136 0 262
pagesize 1 512 0
busy 1 0
shared 1
files
get 1 4 1 0
get 1 5 2 0
data 5 0 4
unref 5
unref1 4
close 1
files
""")
case("a hot journal while another connection reads: busy, and played back once the reader is gone", f"""
{db(pages=6)}
{opened()}
begin 0 0 0
{touch(0, 2, 50)}
{touch(0, 4, 51)}
commit1 0 - 0
cp /a.db /b.db
open 2 /b.db 136 0 262
pagesize 2 512 0
busy 2 0
shared 2
get 2 8 1 0
cp /a.db-journal /b.db-journal
commit2 0
unref1 0
close 0
open 1 /b.db 136 0 262
pagesize 1 512 0
busy 1 0
shared 1
files
unref1 8
shared 1
files
get 1 4 1 0
get 1 5 2 0
data 5 0 4
unref 5
unref1 4
close 1
close 2
files
""")
case("no memory to read the super-journal: the journal is played back and the super-journal stays", f"""
{hot(super_="/super")}
puts /super /b.db-journal
open 1 /b.db 136 0 262
pagesize 1 512 0
busy 1 0
heaplimit 120
shared 1
heaplimit 0
files
shared 1
files
close 1
""")
case("a hot journal that is read-only; a hot journal met with the journal off", f"""
{hot()}
cp /b.db /c.db
cp /b.db-journal /c.db-journal
chmod /b.db-journal 1
open 1 /b.db 136 0 262
pagesize 1 512 0
busy 1 0
shared 1
files
close 1
open 1 /c.db 136 0 262
pagesize 1 512 0
busy 1 0
jmode 1 2
shared 1
files
get 1 4 1 0
unref1 4
close 1
files
""")
case("a hot journal in exclusive locking mode, and with the journal kept", f"""
{hot()}
cp /b.db /c.db
cp /b.db-journal /c.db-journal
open 1 /b.db 136 0 262
pagesize 1 512 0
busy 1 0
lockmode 1 1
shared 1
files
get 1 4 1 0
begin 1 0 0
{touch(1, 2, 90, slot=7)}
commit 1
unref1 4
close 1
files
open 1 /c.db 136 0 262
pagesize 1 512 0
busy 1 0
jmode 1 1
shared 1
files
get 1 4 1 0
unref1 4
close 1
files
""")

# ---------------------------------------------------------------------------------------------------------
# Locks

case("two pagers on a file: reserved, pending and exclusive locks, and the busy handler", f"""
{db()}
{opened(0)}
{opened(1)}
busy 0 2
begin 0 0 0
begin 1 0 0
{touch(0, 2, 50)}
commit1 0 - 0
files
open 2 /a.db 136 0 262
pagesize 2 512 0
busy 2 1
shared 2
unref1 4
commit1 0 - 0
shared 1
commit2 0
shared 1
get 1 4 1 0
get 1 5 2 0
data 5 0 4
unref 5
unref1 4
unref1 0
close 0
close 1
close 2
""")
case("an exclusive transaction, and exclusive locking mode", f"""
{db()}
{opened(0)}
{opened(1)}
busy 0 1
begin 0 1 0
unref1 4
begin 0 1 0
shared 1
{touch(0, 2, 50)}
commit 0
unref1 0
lockmode 0 1
shared 0
get 0 0 1 0
begin 0 0 0
{touch(0, 2, 51)}
commit 0
unref1 0
files
shared 1
lockmode 0 0
lockmode 0 -1
shared 0
get 0 0 1 0
unref1 0
shared 1
get 1 4 1 0
unref1 4
close 0
close 1
files
""")
case("locks that fail", f"""
{db()}
{opened()}
fail lock 1 3850 0
begin 0 0 0
begin 0 0 0
{touch(0, 2, 50)}
fail lock 1 3850 0
commit1 0 - 0
rollback 0
fail unlock 1 2058 0
unref1 0
shared 0
get 0 0 1 0
begin 0 0 0
{touch(0, 2, 51)}
fail unlock 1 2058 0
commit 0
unref1 0
shared 0
close 0
files
""")

# ---------------------------------------------------------------------------------------------------------
# Errors in a transaction

def failing(op, n, rc, persist=0, journal_mode=0):
    return f"""{db(pages=6)}
{opened()}
jmode 0 {journal_mode}
begin 0 0 0
{change(0, 1, 2, 50)}
{touch(0, 3, 51)}
{touch(0, 8, 52)}
fail {op} {n} {rc} {persist}
commit 0
get 0 2 4 0
begin 0 0 0
write 1
fail x 0 0 0
rollback 0
page 1
unref 1
unref 2
get 0 2 4 0
unref 2
unref1 0
files
shared 0
get 0 0 1 0
get 0 1 2 0
data 1 0 4
unref 1
unref1 0
close 0
files"""

for op, n, rc in (("write", 1, 778), ("write", 2, 13), ("write", 3, 778), ("sync", 1, 1034), ("sync", 2, 1034),
                  ("sync", 3, 1034), ("read", 1, 266), ("size", 1, 10), ("delete", 1, 10), ("lock", 1, 5),
                  ("trunc", 1, 10)):
    case(f"a commit fails: {op} number {n} gives {rc}", failing(op, n, rc))
case("a commit fails and the error stays: the pager is in the error state until its pages are released",
     failing("write", 2, 778, 1))
case("a commit fails in persist mode", failing("write", 2, 778, 0, 1))
case("a commit fails in truncate mode", failing("trunc", 1, 10, 0, 3))
case("a commit fails with the journal in memory", failing("write", 2, 778, 0, 4))
case("a rollback fails with the journal in memory: the journal is played back when the last page is released", f"""
{db(pages=6)}
{opened()}
jmode 0 4
begin 0 0 0
{change(0, 1, 2, 50)}
{touch(0, 3, 51)}
{touch(0, 4, 52)}
flush 0
files
fail write 2 778 0
rollback 0
files
fail x 0 0 0
get 0 4 5 0
begin 0 0 0
page 1
unref 1
files
unref1 0
files
shared 0
get 0 0 1 0
get 0 2 3 0
data 2 0 4
unref 2
unref1 0
close 0
files
""")
case("the cache cannot spill with the journal in memory: the journal is played back when the pages are released", f"""
{db(pages=10)}
{opened()}
cachesize 0 3
jmode 0 4
begin 0 0 0
{many(0, 2, 5, 20)}
files
fail write 2 778 0
{many(0, 6, 10, 20)}
fail x 0 0 0
files
get 0 2 5 0
unref1 0
files
shared 0
get 0 0 1 0
get 0 2 3 0
data 2 0 4
unref 2
unref1 0
close 0
files
""")
case("the file cannot be unlocked in the error state: the lock is unknown and a hot journal is assumed", f"""
{db(pages=6)}
{opened()}
begin 0 0 0
{touch(0, 2, 50)}
{touch(0, 4, 51)}
flush 0
fail write 1 778 0
rollback 0
fail unlock 1 10 0
unref1 0
fail x 0 0 0
files
shared 0
files
get 0 0 1 0
get 0 1 2 0
data 1 0 4
unref 1
unref1 0
close 0
files
""")
case("writing a page fails: the journal cannot be opened or written", f"""
{db(pages=6)}
{opened()}
begin 0 0 0
fail open 1 14 0
get 0 1 2 0
write 1
write 1
fill 1 0 4 50
fail write 1 778 0
get 0 2 3 0
write 2
write 2
unref 2
commit 0
unref 1
unref1 0
close 0
files
""")
case("writing a page fails: no memory, a full database", f"""
{db(pages=6)}
{opened()}
begin 0 0 0
get 0 1 2 0
heaplimit 100
write 1
heaplimit 0
write 1
maxpage 0 7
get 0 2 7 0
write 2
get 0 3 8 0
unref 2
unref 1
rollback 0
heaplimit 200
begin 0 0 0
heaplimit 0
unref1 0
close 0
""")
case("a rollback fails", f"""
{db(pages=6)}
{opened()}
begin 0 0 0
{change(0, 1, 2, 50)}
{touch(0, 3, 51)}
sync 0 -
flush 0
fail write 1 778 0
rollback 0
get 0 2 3 0
page 1
unref 1
unref1 0
files
shared 0
files
get 0 0 1 0
get 0 1 2 0
data 1 0 4
unref 1
unref1 0
close 0
""")
case("a savepoint rollback fails; the sub-journal cannot be opened", f"""
{db(pages=6)}
{opened()}
stmtspill 100
begin 0 0 0
{touch(0, 2, 50)}
savepoint 0 1
fail open 1 14 0
get 0 1 2 0
write 1
write 1
fill 1 0 4 60
unref 1
{touch(0, 3, 61)}
fail read 1 266 0
sp 0 2 0
get 0 1 2 0
rollback 0
unref1 0
close 0
files
""")
case("the cache spilling fails", f"""
{db(pages=3)}
{opened()}
cachesize 0 4
flags 0 35
begin 0 0 0
fail sync 1 1034 0
{touch(0, 2, 2)}
get 0 3 3 0
get 0 3 4 0
rollback 0
unref1 0
shared 0
get 0 0 1 0
unref1 0
close 0
files
""")
case("closing a pager in a transaction rolls it back; closing with pages held", f"""
{db(pages=6)}
{opened()}
begin 0 0 0
{touch(0, 2, 50)}
flush 0
close 0
files
cat /a.db 512 4
{opened()}
jmode 0 4
begin 0 0 0
{touch(0, 2, 60)}
flush 0
close 0
cat /a.db 512 4
{opened()}
lockmode 0 1
begin 0 0 0
{touch(0, 2, 70)}
commit 0
begin 0 0 0
{touch(0, 2, 71)}
close 0
files
""")

# ---------------------------------------------------------------------------------------------------------
# The write-ahead log: its own scripts are wal*.cases

case("a VFS without shared memory has no write-ahead log", f"""
{db()}
{opened()}
info 0 7 0
openwal 0 1
ckpt 0 0
unref1 0
close 0
put /a.db-wal 0 100 1
open 0 /a.db 136 0 262
pagesize 0 512 0
shared 0
shared 0
close 0
cut /a.db 0
open 0 /a.db 136 0 262
shared 0
files
close 0
open 0 - 136 0 542
openwal 0 1
close 0
""")

case("a backup is restarted when the cache is reset, and when a commit has nothing to write to a file", f"""
{db()}
{opened()}
backup 0 1
get 0 1 2 0
unref 1
unref1 0
put /a.db 24 16 99
shared 0
get 0 0 1 0
begin 0 0 0
{touch(0, 2, 50)}
commit 0
begin 0 0 0
commit 0
begin 0 0 0
{touch(0, 2, 51)}
rollback 0
unref1 0
clearcache 0
backup 0 0
clearcache 0
close 0
open 0 - 136 2 542
pagesize 0 512 0
shared 0
get 0 0 1 0
backup 0 1
begin 0 0 0
write 0
commit 0
begin 0 0 0
write 0
rollback 0
backup 0 0
unref1 0
close 0
""")

# ---------------------------------------------------------------------------------------------------------
# Sweeps: a scenario run once for every call it makes to the VFS, that call failing; and once for each of a
# series of heap limits. After the line "---" every command must be one that may follow a failure: a command
# whose page or pager is missing, or whose pager is not in the state it needs, is skipped (kpAllowed in kat.c).

# The end of a scenario on pager 0: the fault is disarmed, and the database is read again.
TAIL = """fail x 0 0 0
heaplimit 0
rollback 0
unref1 0
shared 0
get 0 0 1 0
get 0 1 2 0
data 1 0 4
unref 1
get 0 1 4 0
data 1 0 4
unref 1
pagecount 0
unref1 0
close 0
files"""

COMMIT = f"""stmtspill 100
{db(pages=6)}
{opened()}
---
begin 0 0 0
{touch(0, 2, 50)}
{touch(0, 8, 51)}
savepoint 0 1
{touch(0, 3, 52)}
{touch(0, 2, 53)}
sp 0 2 0
sp 0 1 0
{touch(0, 4, 54)}
commit1 0 - 0
commit2 0
{TAIL}"""

ROLLBACK = f"""{db(pages=6)}
{opened()}
jmode 0 1
jlimit 0 600
---
begin 0 0 0
{touch(0, 2, 50)}
{touch(0, 3, 51)}
flush 0
{touch(0, 8, 52)}
rollback 0
begin 0 0 0
{touch(0, 4, 53)}
commit 0
{TAIL}"""

RECOVER = f"""{hot(super_="/super")}
puts /super /b.db-journal
cp /b.db-journal /c.db-journal
---
open 1 /b.db 136 0 262
pagesize 1 512 0
busy 1 0
shared 1
get 1 4 1 0
get 1 5 2 0
data 5 0 4
unref 5
unref1 4
fail x 0 0 0
heaplimit 0
shared 1
get 1 4 1 0
get 1 5 2 0
data 5 0 4
unref 5
unref1 4
close 1
files"""

SPILL = f"""stmtspill 100
open 0 - 136 0 542
pagesize 0 512 0
cachesize 0 3
shared 0
get 0 0 1 0
---
begin 0 0 0
write 0
{many(0, 2, 6, 0)}
savepoint 0 1
{many(0, 2, 7, 50)}
sp 0 2 0
sp 0 1 0
commit 0
begin 0 0 0
{many(0, 2, 3, 100)}
rollback 0
fail x 0 0 0
heaplimit 0
rollback 0
get 0 1 2 0
data 1 0 4
unref 1
unref1 0
close 0
files"""

EXCLUSIVE = f"""sector 1024
{db(pages=6)}
{opened()}
lockmode 0 1
jmode 0 3
---
begin 0 0 0
{touch(0, 4, 50)}
{touch(0, 8, 51)}
commit 0
begin 0 0 0
{touch(0, 3, 52)}
truncimg 0 5
commit 0
begin 0 0 0
{touch(0, 2, 53)}
rollback 0
{TAIL}"""

def sweep(comment, head, text):
    lines = [l.strip() for l in text.strip().split("\n")]
    cases.append((comment, [head] + [l for l in lines if l]))

sweep("each call of a commit with a savepoint fails", "sweep 10 0", COMMIT)
sweep("each call of a commit with a savepoint fails, and every call after it", "sweep 10 1", COMMIT)
sweep("each call of a rollback and a commit in persist mode fails", "sweep 10 0", ROLLBACK)
sweep("each call of the playback of a hot journal fails", "sweep 10 0", RECOVER)
sweep("each call of a temporary file that spills fails", "sweep 10 0", SPILL)
sweep("each call of exclusive mode with a truncated journal and large sectors fails", "sweep 10 0", EXCLUSIVE)
sweep("a commit with a savepoint under heap limits", "sweepmem 256 3840", COMMIT)
sweep("the playback of a hot journal under heap limits", "sweepmem 2048 26624", RECOVER)
sweep("a temporary file that spills under heap limits", "sweepmem 512 6144", SPILL)

with OUT.open("w") as f:
    f.write("# Cases for \"kat pager\" (oracle/kat/kat.c, katPagerCmd): one command per line, a blank line between\n"
            "# cases. Written by oracle/kat/pager-cases.py: change the cases there.\n")
    for i, (comment, lines) in enumerate(cases):
        f.write(f"\n# case {i}: {comment}\n" + "\n".join(lines) + "\n")
print(f"wrote {OUT.name}: {len(cases)} cases, {sum(len(l) for _, l in cases)} commands")
