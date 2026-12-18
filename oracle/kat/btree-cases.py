#!/usr/bin/env python3
"""Writes oracle/kat/btree.cases, the cases of "kat btree" (katBtreeCmd in oracle/kat/kat.c).

A case is a script of commands, one per line; the commands are listed in katBtreeCmd. Many cases repeat a
prelude (a b-tree opened on a file, a table made and filled), so they are written here.
After a change: python3 oracle/kat/btree-cases.py && oracle/kat/gen.sh

Numbers used below
  open flags (vfsFlags): 262 = READWRITE|CREATE|MAIN_DB, 257 = READONLY|MAIN_DB, 542 = a temporary database
                         (READWRITE|CREATE|DELETEONCLOSE|EXCLUSIVE|TEMP_DB)
  b-tree flags:          1 = OMIT_JOURNAL, 2 = MEMORY, 4 = SINGLE, 8 = UNORDERED
  create flags:          1 = INTKEY (a table), 2 = BLOBKEY (an index)
  cursor flags:          0 = read, 4 = WRCSR (write), 12 = WRCSR|FORDELETE
  insert flags:          2 = SAVEPOSITION, 4 = AUXDELETE, 8 = APPEND
  delete flags:          2 = SAVEPOSITION, 4 = AUXDELETE
  savepoint ops (sp):    1 RELEASE, 2 ROLLBACK
  meta:                  0 free pages, 1 schema version, 2 file format, 3 cache size, 4 largest root page,
                         5 text encoding, 6 user version, 7 incremental vacuum, 15 data version
  result codes:          5 BUSY, 7 NOMEM, 8 READONLY, 10 IOERR, 11 CORRUPT, 13 FULL, 14 CANTOPEN, 16 EMPTY,
                         26 NOTADB, 101 DONE, 516 ABORT_ROLLBACK
"""
import pathlib
import random
OUT = pathlib.Path(__file__).resolve().parent / "btree.cases"
cases = []   # (comment, lines)

def case(comment, text):
    lines = [l.strip() for l in text.strip().split("\n")]
    cases.append((comment, [l for l in lines if l]))

def sweep(comment, head, text):
    lines = [l.strip() for l in text.strip().split("\n")]
    cases.append((comment, [head] + [l for l in lines if l]))

def opened(k=0, name="/a.db", size=512, flags=0, vfs=262, autovac=0, reserve=0):
    """A b-tree open on a file, with its page size set."""
    s = f"open {k} {name} {flags} {vfs}\npagesize {k} {size} {reserve} 0"
    if autovac:
        s += f"\nautovac {k} {autovac}"
    return s

def table(k=0, c=0, name="/a.db", size=512, autovac=0, flags=0, vfs=262, reserve=0):
    """A new database with one table, a write cursor on it, in a write transaction. The root is page 2, or 3
    in an auto-vacuum database. Another statement of the connection is reading (dbreads 2), so that a commit
    with cursors open leaves a read transaction, as it does in the VDBE."""
    root = 3 if autovac else 2
    return f"""{opened(k, name, size, flags, vfs, autovac, reserve)}
dbreads 2
begin {k} 1
create {k} 1
cursor {c} {k} {root} 4 0"""

def index(k=0, c=0, name="/a.db", size=512, autovac=0, nkey=2):
    root = 3 if autovac else 2
    return f"""{opened(k, name, size, 0, 262, autovac)}
dbreads 2
begin {k} 1
create {k} 2
cursor {c} {k} {root} 4 {nkey}"""

def walk(c, cmd, n, flags=0):
    return "\n".join(f"{cmd} {c} {flags}\nkey {c}" for _ in range(n))

# ---------------------------------------------------------------------------------------------------------
# Opening, closing and settings

case("a new database file: what it reports, and the page sizes it accepts", """
open 0 /a.db 0 262
info 0
pagesize 0 1024 0 0
info 0
pagesize 0 300 0 0
pagesize 0 1000 0 0
pagesize 0 256 0 0
pagesize 0 131072 0 0
pagesize 0 65536 0 0
info 0
pagesize 0 512 30 0
info 0
pagesize 0 512 0 0
info 0
pagesize 0 2048 255 0
info 0
pagesize 0 512 40 0
info 0
pagesize 0 4096 0 1
info 0
pagesize 0 8192 0 0
info 0
close 0
files
""")
case("the page size is fixed once the first page is written", """
open 0 /a.db 0 262
pagesize 0 2048 0 0
begin 0 1
info 0
pagesize 0 512 0 0
pagesize 0 2048 8 0
commit 0
info 0
pagesize 0 4096 0 0
files
close 0
files
""")
for flags, name, vfs, what in ((1, "-", 542, "without a journal"), (2, "/a.db", 262, "in memory"),
                               (4, "-", 542, "with one table only"),
                               (0, "-", 542, "with no name"), (0, "''", 542, "with the empty name"),
                               (0, ":memory:", 262, "named :memory:"), (12, "-", 542, "an ephemeral table"),
                               (0, "-", 262, "with no name, opened as a main database"),
                               (0, "/a.db", 262 | 128, "with the memory flag of the VFS")):
    case(f"a b-tree {what}: a table is filled, committed and read", f"""
open 0 {name} {flags} {vfs}
info 0
pagesize 0 1024 0 0
dbreads 2
begin 0 1
create 0 1
cursor 0 0 2 4 0
fill 0 1 120 1 30 50 1 0
scan 0 0
commit 0
info 0
files
begin 0 0
cursor 1 0 2 0 0
scan 1 0
count 1
closecur 1
closecur 0
dbreads 0
commit 0
close 0
files
""")
case("the settings of a b-tree", """
open 0 /a.db 0 262
cachesize 0 10
cachesize 0 -100
spill 0 5
spill 0 0
mmap 0 0
flags 0 1
flags 0 3
flags 0 36
flags 0 20
secure 0 -1
secure 0 1
secure 0 -1
secure 0 2
secure 0 -1
secure 0 0
autovac 0 1
info 0
autovac 0 2
info 0
autovac 0 0
info 0
pagesize 0 512 0 0
begin 0 1
autovac 0 1
autovac 0 0
maxpage 0 0
maxpage 0 1
maxpage 0 5
create 0 1
create 0 1
create 0 1
create 0 1
create 0 1
rollback 0 516 0
close 0
""")
case("the largest page count is kept above the size of the file; a table that does not fit", f"""
{table()}
fill 0 1 200 1 100 0 1 0
commit 0
maxpage 0 10
maxpage 0 0
maxpage 0 60
begin 0 1
fill 0 1000 200 1 100 0 1 0
rollback 0 516 0
begin 0 0
cursor 1 0 2 0 0
count 1
""")
case("a database made by one b-tree is read by another with other defaults", f"""
{table(size=1024, reserve=20)}
fill 0 1 200 1 40 60 3 0
setmeta 0 1 77
setmeta 0 6 123456
commit 0
close 0
files
open 1 /a.db 0 262
info 1
pagesize 1 512 0 0
info 1
begin 1 0
info 1
pagesize 1 512 0 0
meta 1 0
meta 1 1
meta 1 2
meta 1 3
meta 1 4
meta 1 5
meta 1 6
meta 1 7
meta 1 8
meta 1 15
lastpage 1
cursor 0 1 2 0 0
scan 0 0
count 0
closecur 0
commit 1
open 2 /a.db 0 257
begin 2 0
info 2
begin 2 1
cursor 0 2 2 0 0
rscan 0 0
closecur 0
commit 2
""")

# The first page: byte 16 the page size, 18 and 19 the format versions, 20 the reserved bytes, 21 to 23 the
# payload fractions, 28 the size in pages, 24 and 92 the change counters.
HEADER = (("the magic text", "put /a.db 3 1 0"), ("the write version 3", "put /a.db 18 1 3"),
          ("the read version 3", "put /a.db 19 1 3"), ("the versions 2: a WAL database", "put /a.db 18 2 2\nput /a.db 19 1 2"),
          ("the write version 2 only", "put /a.db 18 1 2"),
          ("the payload fractions", "put /a.db 21 1 65"), ("the leaf fraction", "put /a.db 23 1 33"),
          ("a page size of 3", "put /a.db 16 1 0\nput /a.db 17 1 3"), ("a page size of 513", "put /a.db 16 1 2\nput /a.db 17 1 1"),
          ("a page size of 256", "put /a.db 16 1 1\nput /a.db 17 1 0"),
          ("a page size of 1024 for a file of 512", "put /a.db 16 1 4\nput /a.db 17 1 0"),
          ("a page size of 65536", "put /a.db 16 1 0\nput /a.db 17 1 1"),
          ("40 reserved bytes: fewer than 480 usable", "put /a.db 20 1 40"),
          ("32 reserved bytes", "put /a.db 20 1 32"),
          ("a size of 0 pages", "put4 /a.db 28 0"), ("a size of 100 pages", "put4 /a.db 28 100"),
          ("a size of 3 pages", "put4 /a.db 28 3"),
          ("a change counter that does not match", "put4 /a.db 24 99"),
          ("a change counter that does not match and a size of 100 pages", "put4 /a.db 24 99\nput4 /a.db 28 100"),
          ("a file cut to 2 pages", "cut /a.db 1024"), ("a file cut to 100 bytes", "cut /a.db 100"),
          ("a file cut to half a page more", "cut /a.db 2304"), ("an empty file", "cut /a.db 0"),
          ("a largest root page without auto-vacuum", "put4 /a.db 52 3"),
          ("the incremental-vacuum flag without auto-vacuum", "put4 /a.db 64 1"),
          ("a first page that is not a table leaf", "put /a.db 100 1 10"))
for what, change in HEADER:
    case(f"a database with {what} is opened", f"""
quiet 1
{table()}
fill 0 1 30 1 100 0 1 0
commit 0
close 0
quiet 0
files
{change}
open 0 /a.db 0 262
begin 0 0
info 0
meta 0 0
meta 0 1
cursor 0 0 2 0 0
scan 0 0
closecur 0
commit 0
begin 0 1
cursor 0 0 2 4 0
insert 0 500 20 1 0 0 0
closecur 0
commit 0
files
""")
case("a file that cannot be written: the b-tree is read-only", f"""
quiet 1
{table()}
fill 0 1 30 1 100 0 1 0
commit 0
close 0
quiet 0
chmod /a.db 1
open 0 /a.db 0 262
info 0
begin 0 0
info 0
begin 0 1
cursor 0 0 2 0 0
scan 0 0
closecur 0
commit 0
""")
case("two connections: a reader keeps a writer from committing until it is done", f"""
quiet 1
{table()}
fill 0 1 30 1 100 0 1 0
commit 0
closecur 0
quiet 0
open 1 /a.db 0 262
begin 1 0
meta 1 15
cursor 1 1 2 0 0
scan 1 0
begin 0 1
cursor 0 0 2 4 0
insert 0 100 50 9 0 0 0
closecur 0
commit 0
busy 3
commit 0
begin 1 1
busy 2
begin 1 1
begin 1 2
closecur 1
commit 1
commit 0
begin 1 0
meta 1 15
cursor 1 1 2 0 0
scan 1 0
closecur 1
begin 0 1
begin 1 1
busy 1
begin 1 2
rollback 0 516 0
begin 1 1
begin 0 0
begin 0 1
busy 4
begin 0 2
commit 1
begin 0 2
commit 0
""")

# ---------------------------------------------------------------------------------------------------------
# Transactions

case("transactions: reading, writing, both phases of a commit, and what begins twice", f"""
{opened()}
begin 0 0
info 0
begin 0 0
begin 0 1
info 0
begin 0 1
begin 0 2
create 0 1
commit1 0 -
info 0
commit2 0 0
info 0
begin 0 1
create 0 1
commit1 0 /super
commit2 0 1
begin 0 2
create 0 2
commit 0
commit 0
commit2 0 0
rollback 0 516 0
files
""")
case("a rollback gives back the pages and the size of the database", f"""
{table()}
fill 0 1 100 1 60 0 1 0
commit 0
dump 0
begin 0 1
fill 0 200 300 1 60 0 5 0
create 0 1
create 0 2
dump 0
rollback 0 516 0
info 0
begin 0 0
dump 0
count 0
cursor 1 0 2 0 0
count 1
""")
case("a rollback on a new database leaves it empty", f"""
{table()}
fill 0 1 100 1 60 0 1 0
rollback 0 516 0
info 0
files
begin 0 0
lastpage 0
meta 0 0
commit 0
begin 0 1
create 0 1
commit 0
files
""")
case("statement and connection savepoints: release and rollback", f"""
{table()}
fill 0 1 50 1 60 0 1 0
commit 0
begin 0 1
stmt 0 1
fill 0 100 50 1 60 0 2 0
sp 0 1 0
stmt 0 1
fill 0 200 50 1 60 0 3 0
create 0 1
dump 0
sp 0 2 0
dump 0
count 0
sp 0 1 0
dbsp 2
stmt 0 3
fill 0 300 50 1 60 0 4 0
sp 0 2 2
count 0
sp 0 2 1
sp 0 1 1
sp 0 2 0
sp 0 1 0
dbsp 0
fill 0 400 20 1 60 0 5 0
sp 0 2 -1
count 0
commit 0
begin 0 0
dump 0
""")
case("a savepoint rollback on a new database: the first page is made again", f"""
{opened()}
dbsp 1
begin 0 1
create 0 1
cursor 0 0 2 4 0
fill 0 1 50 1 60 0 1 0
closecur 0
sp 0 2 0
lastpage 0
dump 0
create 0 1
sp 0 2 -1
lastpage 0
dump 0
commit 0
files
""")
for trip, wo in ((0, 0), (516, 0), (516, 1), (0, 1)):
    AFTER = "" if trip == 0 else "hasmoved 0\nnext 0 0\nfirst 0\nrestore 0\neof 0\nclosecur 0"
    case(f"a rollback with cursors open, trip code {trip}, write cursors only {wo}", f"""
{table()}
fill 0 1 100 1 60 0 1 0
commit 0
begin 0 1
cursor 1 0 2 0 0
cursor 2 0 2 0 0
seek 0 50 0
seek 1 60 0
first 2
insert 0 500 10 1 0 0 0
{"closecur 0" if trip == 0 else ""}
rollback 0 {trip} {wo}
info 0
hasmoved 1
hasmoved 2
restore 1
restore 2
next 1 0
key 1
first 2
key 2
seek 1 10 0
eof 1
{AFTER}
begin 0 1
cursor 0 0 2 4 0
count 0
next 1 0
count 2
""")
case("tripping every cursor, and the write cursors only", f"""
{table()}
fill 0 1 100 1 60 0 1 0
cursor 1 0 2 0 0
seek 0 50 0
seek 1 60 0
tripall 0 4 1
next 0 0
next 1 0
key 1
tripall 0 4 0
next 1 0
first 1
hasmoved 1
restore 1
clearcur 1
first 1
key 1
""")
case("the values of the first page: every one read and written", f"""
{table()}
meta 0 0
meta 0 1
meta 0 2
meta 0 3
meta 0 4
meta 0 5
meta 0 6
meta 0 7
meta 0 8
meta 0 9
meta 0 10
meta 0 11
meta 0 12
meta 0 13
meta 0 14
meta 0 15
setmeta 0 1 11
setmeta 0 2 4
setmeta 0 3 2000
setmeta 0 4 0
setmeta 0 5 1
setmeta 0 6 4294967295
setmeta 0 7 0
setmeta 0 8 77
setmeta 0 9 88
setmeta 0 10 99
setmeta 0 11 111
setmeta 0 12 122
setmeta 0 13 133
setmeta 0 14 144
setmeta 0 15 155
meta 0 1
meta 0 2
meta 0 3
meta 0 4
meta 0 5
meta 0 6
meta 0 7
meta 0 8
meta 0 14
meta 0 15
commit 0
begin 0 0
meta 0 1
meta 0 6
meta 0 15
begin 0 1
meta 0 15
setmeta 0 1 12
commit 0
begin 0 0
meta 0 15
files
""")
case("the incremental-vacuum flag is a value of the first page in an auto-vacuum database", f"""
{table(autovac=1)}
meta 0 4
meta 0 7
setmeta 0 7 1
info 0
meta 0 7
commit 0
info 0
begin 0 1
setmeta 0 7 0
info 0
commit 0
""")
case("the format version of the file is changed", f"""
{table()}
fill 0 1 10 1 60 0 1 0
commit 0
setversion 0 1
info 0
setversion 0 2
info 0
commit 0
cat /a.db 16 8
closecur 0
close 0
open 0 /a.db 0 262
begin 0 0
setversion 0 1
begin 0 0
info 0
""")
case("a new first page for a database that has one", f"""
{table()}
fill 0 1 10 1 60 0 1 0
newdb 0
dump 0
commit 0
files
""")

# ---------------------------------------------------------------------------------------------------------
# Tables

case("a table filled in rising order: seeks, steps, the ends", f"""
{table()}
first 0
last 0
eof 0
next 0 0
prev 0 0
count 0
rowest 0
seek 0 5 0
fill 0 10 600 10 20 30 1 0
count 0
rowest 0
scan 0 0
rscan 0 0
first 0
key 0
size 0
prev 0 0
eof 0
last 0
key 0
next 0 0
eof 0
seek 0 10 0
key 0
seek 0 5 0
key 0
seek 0 6005 0
key 0
seek 0 3000 0
key 0
seek 0 3005 0
key 0
seek 0 3005 1
key 0
seek 0 2995 1
key 0
seek 0 6000 1
seek 0 6000 0
seek 0 -5 1
key 0
rowest 0
{walk(0, "next", 45)}
{walk(0, "prev", 47)}
seek 0 3000 0
next 0 1
key 0
prev 0 1
key 0
seek 0 3010 0
seek 0 3020 0
seek 0 3011 0
seek 0 3400 0
seek 0 3000 0
seek 0 2999 0
dump 0
commit 0
files
""")
case("a table filled in falling order", f"""
{table()}
fill 0 6000 600 -10 20 30 1 0
scan 0 0
rscan 0 0
count 0
dump 0
commit 0
files
""")
case("a table filled in mixed order, with keys of every length", f"""
{table()}
fill 0 0 400 7919 20 30 1 0
fill 0 -1 100 -104729 20 30 2 0
fill 0 1099511627776 100 1099511627776 5 20 3 0
fill 0 4611686018427387904 50 46116860184273879 5 20 3 0
insert 0 9223372036854775807 10 1 0 0 0
insert 0 -9223372036854775808 10 1 0 0 0
insert 0 0 10 1 0 0 0
insert 0 127 10 1 0 0 0
insert 0 128 10 1 0 0 0
insert 0 16383 10 1 0 0 0
insert 0 16384 10 1 0 0 0
scan 0 0
rscan 0 0
count 0
first 0
key 0
last 0
key 0
seek 0 -9223372036854775808 0
seek 0 9223372036854775807 0
seek 0 9223372036854775806 0
key 0
dump 0
commit 0
""")
for size in (512, 1024, 4096):
    u = size
    edges = [u - 35 - 2, u - 35 - 1, u - 35, u - 35 + 1, u - 35 + 2, u - 35 + u - 4, u - 35 + u - 3,
             (u - 12) * 32 // 255 - 23 + u - 4, (u - 12) * 32 // 255 - 23 + u - 4 + 1, 2 * u, 2 * u + u - 4]
    rows = "\n".join(f"insert 0 {i + 1} {n} {i + 1} 0 0 0" for i, n in enumerate(edges))
    reads = "\n".join(f"seek 0 {i + 1} 0\nsize 0\nfetch 0\noffset 0\nmaxrec 0\ndata 0 0 {n}\ndata 0 {n // 2} {n - n // 2}\n"
                      f"data 0 {n - 1} 1\ndatac 0 {n // 3} {n // 3}" for i, n in enumerate(edges))
    case(f"rows around the sizes at which a payload spills to overflow pages, page size {size}", f"""
{table(size=size)}
{rows}
{reads}
scan 0 0
dump 0
commit 0
files
""")
case("large rows: several overflow pages, read in pieces; rows with zeros appended", f"""
{table()}
insert 0 1 5000 1 0 0 0
insert 0 2 20000 2 0 0 0
insert 0 3 100 3 3000 0 0
insert 0 4 0 4 3000 0 0
insert 0 5 600 5 10 0 0
insert 0 6 0 6 0 0 0
insert 0 7 470 7 20 0 0
seek 0 2 0
size 0
data 0 0 20000
data 0 400 100
data 0 477 4
data 0 480 508
data 0 985 5
data 0 10000 9000
data 0 19999 1
data 0 400 100
data 0 0 10
datac 0 19000 1000
seek 0 3 0
size 0
data 0 0 3100
data 0 90 20
seek 0 4 0
size 0
data 0 0 3000
seek 0 6 0
size 0
fetch 0
seek 0 7 0
size 0
fetch 0
data 0 460 30
scan 0 0
dump 0
commit 0
begin 0 0
cursor 1 0 2 0 0
seek 1 2 0
data 1 19000 1000
data 1 100 19000
data 1 5000 10
data 1 4000 10
scan 1 0
""")
case("rows are written again: the same size in place, another size, with and without overflow", f"""
{table()}
fill 0 1 40 1 60 0 1 0
insert 0 100 3000 1 0 0 0
insert 0 101 477 1 0 0 0
insert 0 102 100 1 0 0 0
dump 0
insert 0 10 60 77 0 0 0
seek 0 11 0
insert 0 11 60 78 0 2 0
key 0
insert 0 12 61 79 0 0 0
insert 0 13 20 79 0 0 0
insert 0 14 900 80 0 0 0
insert 0 100 3000 2 0 0 0
seek 0 100 0
insert 0 100 3000 3 0 2 0
key 0
next 0 0
key 0
insert 0 100 2999 4 0 0 0
insert 0 100 3001 5 0 0 0
insert 0 100 30 6 0 0 0
insert 0 101 477 2 0 0 0
insert 0 101 478 2 0 0 0
insert 0 101 477 3 0 0 0
insert 0 102 0 0 100 0 0
insert 0 102 50 3 50 0 0
insert 0 102 100 0 0 0 0
insert 0 102 60 4 40 0 0
insert 0 102 60 4 3000 0 0
insert 0 102 60 5 3000 0 0
insert 0 102 3060 6 0 0 0
insert 0 102 0 0 3060 0 0
seek 0 20 0
insert 0 20 60 99 0 0 0
seek 0 20 0
insert 0 21 60 99 0 0 0
scan 0 0
dump 0
commit 0
""")
case("rows inserted where a seek left the cursor, and appended", f"""
{table()}
fill 0 10 100 10 40 0 1 0
seek 0 505 0
insert 0 505 40 2 0 0 -1
seek 0 515 1
insert 0 515 40 2 0 0 1
key 0
last 0
insert 0 2000 40 3 0 8 0
insert 0 2010 40 3 0 8 0
seek 0 2010 0
insert 0 2010 40 5 0 10 0
key 0
insert 0 2015 40 3 0 8 0
seek 0 2000 0
insert 0 2000 41 6 0 2 0
hasmoved 0
next 0 0
key 0
seek 0 2015 0
insert 0 2015 900 6 0 2 0
prev 0 0
key 0
seek 0 10 0
insert 0 5 40 4 0 0 0
insert 0 2050 40 4 0 0 0
insert 0 2060 40 4 0 0 0
insert 0 2055 40 4 0 0 0
scan 0 0
dump 0
""")
case("rows deleted one after another from the start, the end and the middle, until the table is empty", f"""
{table()}
fill 0 1 300 1 40 30 1 0
delrange 0 1 100 1 0
count 0
dump 0
delrange 0 300 100 -1 0
count 0
dump 0
delrange 0 150 20 1 0
delrange 0 149 20 -1 0
count 0
scan 0 0
delrange 0 101 100 1 0
count 0
first 0
dump 0
fill 0 1 50 1 40 30 1 0
scan 0 0
dump 0
commit 0
files
""")
case("a delete keeps the cursor's place: the flags of a delete, and steps after it", f"""
{table()}
fill 0 1 200 1 40 30 1 0
seek 0 100 0
delete 0 0
eof 0
next 0 0
seek 0 110 0
delete 0 2
hasmoved 0
next 0 0
key 0
prev 0 0
key 0
seek 0 120 0
delete 0 2
prev 0 0
key 0
seek 0 130 0
delete 0 6
next 0 0
key 0
seek 0 140 0
delete 0 4
first 0
key 0
last 0
delete 0 2
next 0 0
eof 0
prev 0 0
key 0
first 0
delete 0 2
prev 0 0
eof 0
next 0 0
key 0
seek 0 50 0
delete 0 2
hasmoved 0
restore 0
key 0
seek 0 60 0
delete 0 2
seek 0 70 0
delete 0 2
restore 0
scan 0 0
dump 0
seek 0 80 0
delete 0 2
delete 0 2
rollback 0 516 0
""")
case("a delete through a cursor that is on no row", f"""
{table()}
fill 0 1 20 1 40 30 1 0
last 0
next 0 0
delete 0 0
rollback 0 516 0
""")
case("two cursors on a table: a write through one saves the place of the other", f"""
{table()}
fill 0 1 200 1 40 30 1 0
cursor 1 0 2 0 0
cursor 2 0 2 4 0
seek 1 100 0
seek 2 100 0
seek 0 50 0
delete 0 0
hasmoved 1
restore 1
key 1
next 1 0
key 1
seek 1 100 0
seek 0 100 0
delete 0 0
hasmoved 1
hasmoved 2
restore 1
eof 1
next 1 0
key 1
next 2 0
key 2
seek 1 150 0
seek 0 150 0
delete 0 2
next 1 0
key 1
prev 1 0
key 1
seek 1 160 0
seek 0 160 0
delete 0 0
prev 1 0
key 1
seek 1 170 0
insert 0 170 40 9 0 0 0
hasmoved 1
key 1
seek 1 171 0
insert 0 171 400 9 0 0 0
hasmoved 1
restore 1
key 1
last 1
seek 0 200 0
delete 0 0
next 1 0
eof 1
prev 1 0
key 1
last 2
insert 0 502 40 9 0 0 0
next 2 0
key 2
clearcur 1
eof 1
hasmoved 1
closecur 2
closecur 1
scan 0 0
""")
case("a cursor that is pinned keeps a write through another from saving it", f"""
{table()}
fill 0 1 200 1 40 30 1 0
cursor 1 0 2 0 0
seek 1 180 0
pin 1
seek 0 10 0
unpin 1
pin 1
insert 0 500 40 9 0 0 0
unpin 1
rollback 0 516 0
""")
case("a table is emptied with and without a count; a table is dropped and its pages used again", f"""
{table()}
create 0 1
cursor 1 0 3 4 0
fill 0 1 300 1 40 30 1 0
insert 0 1000 5000 1 0 0 0
fill 1 1 100 1 40 30 1 0
meta 0 0
clear 0 2 1
meta 0 0
count 0
first 0
fill 0 1 100 1 40 30 1 0
clear 0 2 0
meta 0 0
cleartab 1
meta 0 0
count 1
closecur 1
drop 0 3
meta 0 0
lastpage 0
create 0 2
create 0 1
meta 0 0
dump 0
closecur 0
drop 0 2
dbreads 0
commit 0
files
begin 0 1
drop 0 9999
rollback 0 516 0
""")
case("a table three levels deep: counted, walked both ways, and emptied from the middle", f"""
{table()}
fill 0 1 1500 1 90 30 1 0
count 0
rowest 0
scan 0 0
rscan 0 0
seek 0 750 0
dump 0
delrange 0 400 700 1 0
count 0
dump 0
scan 0 0
delrange 0 1 399 1 0
dump 0
delrange 0 1500 400 -1 0
count 0
dump 0
commit 0
files
""")
case("a table with rows of many sizes, rows deleted and added in turn", f"""
{table()}
fill 0 1 400 3 10 400 1 0
delrange 0 1 200 6 0
fill 0 2 300 4 100 700 500 0
delrange 0 2 150 8 0
fill 0 5000 60 -80 1 1500 900 0
scan 0 0
rscan 0 0
count 0
dump 0
commit 0
files
""")
# (at 65536, rows of up to 410 bytes: leaves of more than 255 cells, without megabytes of data to copy)
for size, reserve in ((65536, 0), (512, 32), (1024, 100), (8192, 7)):
    case(f"a table with a page size of {size} and {reserve} reserved bytes", f"""
{table(size=size, reserve=reserve)}
info 0
fill 0 1 {300 if size < 60000 else 2500} 1 10 {size // 3 if size < 60000 else 400} 1 0
insert 0 5000 {size * 3} 1 0 0 0
delrange 0 1 100 3 0
scan 0 0
rscan 0 0
dump 0
commit 0
files
""")
case("hints, pins and what a cursor reports", f"""
{table()}
fill 0 1 100 1 40 30 1 0
hints 0 1
hints 0 2
hints 0 0
first 0
pin 0
unpin 0
hasmoved 0
maxrec 0
offset 0
rowest 0
cursor 1 0 1 0 0
first 1
count 1
rowest 1
cursor 2 0 0 0 0
cursor 3 0 99 0 0
first 3
cursor 4 0 3 0 0
first 4
""")

# ---------------------------------------------------------------------------------------------------------
# Indexes

case("an index filled in rising order: seeks for whole keys and prefixes", f"""
{index()}
iseek 0 5 0 0 0 0
ifill 0 10 400 10 10 30 1 0 0
scan 0 0
rscan 0 0
count 0
iseek 0 2000 0 0 0 0
iseek 0 2000 0 0 0 1
iseek 0 2000 0 0 1 1
iseek 0 2000 0 0 -1 1
iseek 0 2005 0 0 0 0
iseek 0 2005 0 0 1 0
iseek 0 2005 0 0 -1 0
iseek 0 5 0 0 0 0
iseek 0 9999 0 0 0 0
iseek 0 10 10 1 0 0
iseek 0 10 10 2 0 0
iseek 0 10 9 1 0 0
iseek 0 10 11 1 0 0
iseek 0 4000 10 1 0 0
iseek 0 4000 40 1 0 0
iseek 0 4010 0 0 0 0
iseek 0 4000 0 0 0 1
iseek 0 3990 0 0 0 1
iseek 0 3980 0 0 0 1
iseek 0 3995 0 0 0 0
prev 0 0
size 0
fetch 0
next 0 0
size 0
first 0
size 0
data 0 0 10
last 0
size 0
dump 0
commit 0
files
""")
case("an index filled in falling and in mixed order, through unpacked keys too", f"""
{index()}
ifill 0 4000 300 -10 10 30 1 0 0
ifill 0 5 300 7919 0 60 7 0 1
ifill 0 -3 100 -7 0 5 9 0 1
scan 0 0
rscan 0 0
count 0
iseek 0 -3 0 9 0 0
iseek 0 -700 0 0 0 1
dump 0
commit 0
""")
case("an index with one key field: the second field does not order", f"""
{index(nkey=1)}
ifill 0 10 200 10 10 30 1 0 0
iseek 0 1000 0 0 0 0
iseek 0 1000 50 3 0 0
iinsert 0 1000 50 3 0 0 0
iinsert 0 1000 5 4 0 0 1
count 0
iseek 0 1005 0 0 0 0
scan 0 0
""")
case("index keys with overflow pages, on leaves and inside the tree", f"""
{index()}
ifill 0 1 60 1 300 2500 1 0 0
count 0
scan 0 0
rscan 0 0
iseek 0 30 0 0 0 1
size 0
fetch 0
dump 0
idelrange 0 1 60 2 300 2500 1 0
count 0
scan 0 0
dump 0
ifill 0 100 40 1 0 1500 3 0 1
idelrange 0 100 40 3 0 1500 3 0
scan 0 0
dump 0
commit 0
files
""")
case("index keys are written again and deleted, from leaves and from inside the tree", f"""
{index()}
ifill 0 1 500 1 20 40 1 0 0
iinsert 0 250 20 250 0 0 0
iinsert 0 250 20 250 0 0 1
count 0
dump 0
idel 0 250 20 250 0
idel 0 250 20 250 0
idel 0 9999 0 0 0
idelrange 0 1 500 3 20 40 1 0
count 0
scan 0 0
dump 0
idelrange 0 2 499 3 20 40 2 0
count 0
dump 0
idelrange 0 3 498 3 20 40 3 2
count 0
first 0
dump 0
commit 0
files
""")
case("an index four levels deep, emptied in key order with the cursor kept in place", f"""
{index()}
ifill 0 1 700 1 150 60 1 0 0
count 0
rowest 0
iseek 0 350 0 0 0 1
dump 0
idelrange 0 1 700 1 150 60 1 2
count 0
dump 0
commit 0
files
""")
case("tables and indexes made with every flag", f"""
{opened()}
begin 0 1
create 0 2
create 0 1
create 0 3
create 0 0
dump 0
commit 0
files
""")
case("cursors of the wrong kind for their tree", f"""
{opened()}
dbreads 2
begin 0 1
create 0 2
create 0 1
cursor 0 0 2 4 2
cursor 1 0 3 4 0
ifill 0 1 20 1 10 0 1 0 0
fill 1 1 20 1 10 0 1 0
cursor 2 0 2 0 0
first 2
last 2
seek 2 5 0
count 2
next 2 0
cursor 3 0 3 0 2
first 3
last 3
iseek 3 5 0 0 0 0
count 3
prev 3 0
""")
case("a row written through a table cursor on an index", f"""
{opened()}
dbreads 2
begin 0 1
create 0 2
cursor 0 0 2 4 0
insert 0 1 10 1 0 0 0
rollback 0 516 0
""")
case("a key written through an index cursor on a table", f"""
{opened()}
dbreads 2
begin 0 1
create 0 1
cursor 0 0 2 4 2
iinsert 0 1 10 1 0 0 0
rollback 0 516 0
""")

# ---------------------------------------------------------------------------------------------------------
# Auto-vacuum

case("an auto-vacuum database: tables made, a table dropped from the middle, the file made smaller", f"""
{opened(autovac=1)}
begin 0 1
create 0 1
create 0 2
create 0 1
create 0 1
meta 0 4
cursor 0 0 3 4 0
cursor 1 0 4 4 2
cursor 2 0 5 4 0
cursor 3 0 6 4 0
fill 0 1 100 1 60 300 1 0
ifill 1 1 100 1 60 300 2 0 0
fill 2 1 100 1 60 300 3 0
fill 3 1 100 1 60 900 4 0
dump 0
closecur 0
closecur 1
closecur 2
closecur 3
commit 0
files
begin 0 1
drop 0 4
meta 0 4
meta 0 0
dump 0
commit 0
files
begin 0 1
drop 0 3
meta 0 4
drop 0 4
meta 0 4
drop 0 3
meta 0 4
commit 0
files
begin 0 1
create 0 1
commit 0
files
""")
case("an auto-vacuum database: rows deleted, the free pages given back at each commit", f"""
{table(autovac=1)}
fill 0 1 300 1 60 300 1 0
insert 0 1000 9000 1 0 0 0
commit 0
files
begin 0 1
delrange 0 1 150 2 0
meta 0 0
commit 0
files
begin 0 1
seek 0 1000 0
delete 0 0
commit 0
files
begin 0 1
delrange 0 2 150 2 0
commit 0
files
begin 0 0
dump 0
""")
case("an incremental-vacuum database: pages given back a step at a time", f"""
{table(autovac=2)}
info 0
meta 0 7
fill 0 1 300 1 60 300 1 0
commit 0
begin 0 1
delrange 0 1 280 1 0
meta 0 0
commit 0
files
begin 0 1
incrvac 0
meta 0 0
lastpage 0
incrvac 0
incrvac 0
incrvac 0
incrvac 0
meta 0 0
commit 0
files
begin 0 1
quiet 1
incrvac 0
incrvac 0
incrvac 0
incrvac 0
incrvac 0
incrvac 0
incrvac 0
incrvac 0
incrvac 0
incrvac 0
incrvac 0
incrvac 0
incrvac 0
incrvac 0
incrvac 0
incrvac 0
incrvac 0
incrvac 0
incrvac 0
incrvac 0
quiet 0
meta 0 0
rollback 0 516 0
closecur 0
begin 0 1
cursor 0 0 3 4 0
incrvac 0
insert 0 5000 3000 1 0 0 0
incrvac 0
commit 0
files
begin 0 1
{chr(10).join(["incrvac 0"] * 8)}
meta 0 0
commit 0
files
""")
case("an auto-vacuum database larger than one map page covers, with large rows, emptied and dropped", f"""
{table(autovac=1)}
create 0 2
cursor 1 0 4 4 2
fill 0 1 60 1 300 2500 1 0
ifill 1 1 60 1 300 1500 2 0 1
lastpage 0
commit 0
files
begin 0 1
delrange 0 1 30 2 0
idelrange 1 1 30 2 300 1500 2 0
commit 0
files
begin 0 1
clear 0 3 1
commit 0
files
begin 0 1
closecur 0
closecur 1
drop 0 3
drop 0 3
commit 0
files
""")
case("an auto-vacuum database: a savepoint is rolled back across moved pages", f"""
{table(autovac=1)}
create 0 1
cursor 1 0 4 4 0
fill 0 1 100 1 60 300 1 0
fill 1 1 100 1 60 300 2 0
commit 0
begin 0 1
dbsp 1
stmt 0 2
delrange 0 1 100 1 0
closecur 0
drop 0 3
dump 0
sp 0 2 1
dump 0
cursor 0 0 3 4 0
count 0
count 1
commit 0
files
""")
for av in (0, 1, 2):
    case(f"a database that grows past the page of the pending byte, auto-vacuum {av}", f"""
pending 32768
{table(autovac=av)}
create 0 1
fill 0 1 80 1 300 500 1 0
lastpage 0
create 0 1
create 0 1
lastpage 0
dump 0
commit 0
files
begin 0 1
delrange 0 1 80 1 0
commit 0
files
begin 0 1
create 0 2
drop 0 {4 if av else 3}
commit 0
files
""")
case("auto-vacuum is set, or not, by the first page of a database that exists", f"""
quiet 1
{table(autovac=1)}
fill 0 1 30 1 100 0 1 0
commit 0
close 0
quiet 0
open 0 /a.db 0 262
autovac 0 0
info 0
begin 0 0
info 0
autovac 0 0
autovac 0 2
autovac 0 1
commit 0
close 0
put4 /a.db 64 1
open 0 /a.db 0 262
begin 0 0
info 0
""")

# ---------------------------------------------------------------------------------------------------------
# The free pages

for secure in (0, 1, 2):
    case(f"free pages: a large table is emptied and its pages used again a few at a time, secure delete {secure}", f"""
{table()}
secure 0 {secure}
create 0 1
cursor 1 0 3 4 0
fill 0 1 600 1 300 300 1 0
lastpage 0
meta 0 0
clear 0 2 1
meta 0 0
dump 0
commit 0
files
begin 0 1
fill 1 1 30 1 300 300 2 0
meta 0 0
fill 1 100 200 1 300 300 3 0
meta 0 0
dump 0
commit 0
begin 0 1
cleartab 1
meta 0 0
fill 0 1 700 1 300 300 4 0
meta 0 0
lastpage 0
dump 0
commit 0
files
""")
case("free pages: rows with overflow pages deleted and written again", f"""
{table()}
fill 0 1 40 1 2000 3000 1 0
meta 0 0
delrange 0 1 20 2 0
meta 0 0
dump 0
fill 0 100 20 1 1000 5000 2 0
meta 0 0
fill 0 1 40 1 2000 100 3 0
meta 0 0
dump 0
commit 0
files
""")

# ---------------------------------------------------------------------------------------------------------
# Cursors that write inside a row

case("a row is written in place through a cursor made for it", f"""
{table()}
fill 0 1 20 1 100 0 1 0
insert 0 50 3000 1 0 0 0
cursor 1 0 2 4 0
seek 1 50 0
incrblob 1
info 0
putdata 1 0 10 9
putdata 1 470 20 9
putdata 1 1000 1500 8
putdata 1 2999 1 7
data 1 0 3000
cursor 2 0 2 0 0
seek 2 50 0
incrblob 2
data 2 0 3000
seek 0 10 0
delete 0 0
putdata 1 0 10 6
seek 0 50 0
delete 0 0
putdata 1 0 10 6
hasmoved 2
hasmoved 1
seek 1 5 0
putdata 1 0 100 3
insert 0 5 100 4 0 0 0
putdata 1 0 100 3
seek 1 6 0
clear 0 2 0
putdata 1 0 100 3
closecur 1
closecur 2
scan 0 0
""")

# ---------------------------------------------------------------------------------------------------------
# Rows moved between b-trees

for size in (512, 1024):
    case(f"rows are moved from a b-tree to one with pages of {size}", f"""
{table()}
fill 0 1 30 1 10 900 1 0
insert 0 100 5000 2 0 0 0
insert 0 101 0 0 0 0 0
insert 0 102 100 3 2000 0 0
{table(k=1, c=1, name="/b.db", size=size)}
first 1
first 0
transfer 1 0 1 0
next 0 0
transfer 1 0 2 8
seek 0 100 0
transfer 1 0 100 8
seek 0 101 0
transfer 1 0 101 8
seek 0 102 0
transfer 1 0 102 0
seek 0 30 0
transfer 1 0 5 0
transfer 1 0 5 0
seek 0 100 0
transfer 1 0 6 0
transfer 1 0 100 0
scan 1 0
dump 1
commit 1
files
""")
case("index keys are moved from one b-tree to another", f"""
{index()}
ifill 0 1 30 1 10 900 1 0 0
iinsert 0 100 5000 2 0 0 0
{index(k=1, c=1, name="/b.db")}
first 1
first 0
transfer 1 0 0 0
next 0 0
transfer 1 0 0 8
iseek 0 15 0 0 0 1
transfer 1 0 0 8
last 0
transfer 1 0 0 8
scan 1 0
dump 1
commit 1
""")

# ---------------------------------------------------------------------------------------------------------
# Calls that fail

WRITE = f"""
{table()}
create 0 2
cursor 1 0 3 4 2
fill 0 1 40 1 60 300 1 0
ifill 1 1 40 1 60 300 2 0 0
insert 0 100 3000 3 0 0 0
commit 0
---
begin 0 1
fill 0 200 20 1 60 300 4 0
delrange 0 1 30 2 0
idelrange 1 1 20 2 60 300 2 0
seek 0 100 0
delete 0 0
insert 0 101 2000 5 0 0 0
commit 0
rollback 0 516 0
begin 0 0
scan 0 0
scan 1 0
dump 0
commit 0
files
"""
READ = f"""
quiet 1
{table()}
create 0 2
cursor 1 0 3 4 2
fill 0 1 60 1 60 300 1 0
ifill 1 1 60 1 60 300 2 0 0
insert 0 100 3000 3 0 0 0
commit 0
close 0
quiet 0
---
open 0 /a.db 0 262
cachesize 0 5
begin 0 0
meta 0 1
cursor 0 0 2 0 0
cursor 1 0 3 0 2
scan 0 0
rscan 1 0
seek 0 100 0
data 0 0 3000
count 0
iseek 1 30 0 0 0 1
next 1 0
commit 0
"""
VACUUM = f"""
{table(autovac=1)}
create 0 2
cursor 1 0 4 4 2
fill 0 1 40 1 60 300 1 0
ifill 1 1 40 1 60 300 2 0 0
insert 0 100 3000 3 0 0 0
commit 0
---
begin 0 1
delrange 0 1 40 1 0
closecur 0
drop 0 3
create 0 1
incrvac 0
commit 0
rollback 0 516 0
begin 0 0
dump 0
commit 0
files
"""
SAVEPOINT = f"""
{table()}
fill 0 1 40 1 60 300 1 0
commit 0
cachesize 0 5
---
begin 0 1
stmt 0 1
fill 0 100 40 1 60 300 2 0
sp 0 2 0
sp 0 1 0
stmt 0 1
delrange 0 1 20 1 0
sp 0 1 0
clear 0 2 1
commit 0
rollback 0 516 0
begin 0 0
scan 0 0
commit 0
files
"""
# The integrity check: a database with a table (with overflow rows), an index and free pages is closed, changed
# on disk, opened and checked. The changes are targeted (the freelist, the pointer map, child pointers, the
# largest root page) or bytes overwritten at offsets drawn from a fixed seed.
CHECKED = """quiet 1
open 0 /a.db 0 262
pagesize 0 512 0 0{av}
dbreads 2
begin 0 1
create 0 1
create 0 2
cursor 0 0 {t} 4 0
cursor 1 0 {i} 4 2
fill 0 1 80 1 40 30 1 0
fill 0 200 4 1 1400 0 2 0
ifill 1 1 60 1 10 20 1 0 0
delrange 0 20 50 1 0
closecur 0
closecur 1
commit 0
close 0
quiet 0
files
{change}
open 0 /a.db 0 262
begin 0 0
{pre}
check 0 {mx} 3 {first} {t} {i}
{post}
commit 0"""

def checked(what, change, av=0, mx=100, first=1, pre="", post=""):
    t, i = (3, 4) if av else (2, 3)
    body = CHECKED.format(av=f"\nautovac 0 {av}" if av else "", t=t, i=i, change=change, mx=mx, first=first,
                          pre=pre, post=post)
    case(f"the integrity check of a database with {what}", body)

checked("no fault", "")
checked("no fault, auto-vacuum", "", av=1)
checked("no fault, incremental vacuum", "", av=2)
checked("no fault, some trees only", "", first=0)
checked("a wrong free page count", "put4 /a.db 36 99")
checked("a free page count of 0", "put4 /a.db 36 0")
checked("a first free page past the end", "put4 /a.db 32 99")
checked("the table's root as the first free page", "put4 /a.db 32 2")
checked("a free trunk page that names too many leaves", "put4 /a.db 36 99")
checked("a right child that is the index's root", "put4 /a.db 520 3")
checked("a right child past the end", "put4 /a.db 520 999")
checked("a right child of 0", "put4 /a.db 520 0")
checked("a right child that is page 1", "put4 /a.db 520 1")
checked("a size larger than the file", "put4 /a.db 28 40")
checked("a size smaller than the file", "put4 /a.db 28 5")
checked("a largest root page of 0 with auto-vacuum", "put4 /a.db 52 0", av=1)
checked("a largest root page of 1 with auto-vacuum", "put4 /a.db 52 1", av=1)
checked("a largest root page past the end with auto-vacuum", "put4 /a.db 52 999", av=1)
checked("incremental vacuum and a largest root page of 0", "put4 /a.db 52 0\nput4 /a.db 64 1", av=1)
checked("a pointer map that says page 3 is free", "put /a.db 512 1 2", av=1)
checked("a pointer map with a wrong parent", "put4 /a.db 513 77", av=1)
checked("a pointer map overwritten", "put /a.db 512 40 3", av=1)
checked("a pointer map page past the end", "put4 /a.db 28 300", av=1)
checked("a page that is not a b-tree page", "put /a.db 1536 1 3")
checked("a page that says it is a leaf of an index", "put /a.db 512 1 10")
checked("faults, stopping after the first", "put4 /a.db 36 99\nput4 /a.db 520 999\nput /a.db 2048 8 1", mx=1)
checked("faults, stopping after the third", "put4 /a.db 36 99\nput4 /a.db 520 999\nput /a.db 2048 8 1\nput /a.db 3072 8 1", mx=3)
checked("faults, some trees only", "put4 /a.db 520 999\nput /a.db 2048 8 1", first=0)
checked("a cell of page 4 that starts 4 bytes before the end of the page", "put /a.db 1544 1 1\nput /a.db 1545 1 252")
checked("a cell of page 5 that starts 4 bytes before the end of the page", "put /a.db 2056 1 1\nput /a.db 2057 1 252")
checked("a cell of page 6 that starts 4 bytes before the end of the page", "put /a.db 2568 1 1\nput /a.db 2569 1 252")
checked("a progress handler that lets it run", "", pre="progress 3 0", post="progress 0 0")
checked("a progress handler that interrupts it at its second call", "", pre="progress 3 2", post="progress 0 0")
checked("a progress handler that interrupts it at once", "", pre="progress 1 1", post="progress 0 0")
checked("a progress handler that interrupts it late", "put4 /a.db 36 99", pre="progress 1 9", post="progress 0 0")
checked("an interrupted connection", "", pre="interrupt 1", post="interrupt 0")
checked("no fault, incremental vacuum with free pages", "", av=2)
checked("a pointer map that says every page is free, incremental vacuum", "put /a.db 512 1 2\nput /a.db 517 1 2\nput /a.db 522 1 2\nput /a.db 527 1 2\nput /a.db 532 1 2\nput /a.db 537 1 2\nput /a.db 542 1 2\nput /a.db 547 1 2\nput /a.db 552 1 2\nput /a.db 557 1 2\nput /a.db 562 1 2\nput /a.db 567 1 2\nput /a.db 572 1 2\nput /a.db 577 1 2", av=2)
checked("a pointer map overwritten, incremental vacuum", "put /a.db 512 120 1", av=2)
checked("a pointer map of zeros, incremental vacuum", "put /a.db 512 120 0", av=2)
checked("a right child that is the pointer map page", "put4 /a.db 1032 2", av=1)
checked("a right child that is the pointer map page, incremental vacuum", "put4 /a.db 1032 2", av=2)
rnd = random.Random(20261217)
for k in range(48):
    av = rnd.choice([0, 0, 1])
    pg = rnd.randrange(2, 28)
    off = (pg - 1) * 512 + rnd.choice([0, 1, 3, 5, 7, 8, 9, 10, 12, 13, rnd.randrange(0, 512), rnd.randrange(0, 512)])
    n = rnd.choice([1, 1, 2, 4])
    checked(f"bytes overwritten ({k + 1})", f"put /a.db {off} {n} {rnd.randrange(0, 256)}", av=av)
for k in range(24):
    av = rnd.choice([0, 2])
    pg = rnd.randrange(2, 28)
    off = (pg - 1) * 512 + rnd.randrange(0, 512)
    checked(f"bytes overwritten, more of them ({k + 1})", f"put /a.db {off} {rnd.choice([2, 8, 24])} {rnd.randrange(0, 256)}", av=av)
CHECK = """
quiet 1
open 0 /a.db 0 262
pagesize 0 512 0 0
autovac 0 2
dbreads 2
begin 0 1
create 0 1
create 0 2
cursor 0 0 3 4 0
cursor 1 0 4 4 2
fill 0 1 80 1 40 30 1 0
fill 0 200 4 1 1400 0 2 0
ifill 1 1 60 1 10 20 1 0 0
delrange 0 20 50 1 0
closecur 0
closecur 1
commit 0
close 0
put4 /a.db 1032 999
quiet 0
---
open 0 /a.db 0 262
cachesize 0 5
begin 0 0
check 0 100 3 1 3 4
check 0 100 3 0 3 4
commit 0
"""

sweep("each call of a transaction on a table and an index fails", "sweep 10 0", WRITE)
sweep("each call of a transaction on a table and an index fails, and every call after it", "sweep 10 1", WRITE)
sweep("each call of a transaction that finds the disk full fails", "sweep 13 0", WRITE)
sweep("each call of a read of a table and an index fails", "sweep 10 0", READ)
sweep("each call of a transaction in an auto-vacuum database fails", "sweep 10 0", VACUUM)
sweep("each call of a transaction with savepoints and a small cache fails", "sweep 10 0", SAVEPOINT)
sweep("a transaction on a table and an index under heap limits", "sweepmem 512 24576", WRITE)
sweep("a read of a table and an index under heap limits", "sweepmem 512 16384", READ)
sweep("each call of an integrity check fails", "sweep 10 0", CHECK)
CHECKMEM = CHECK.replace("""---
open 0 /a.db 0 262
cachesize 0 5
begin 0 0
""", """open 0 /a.db 0 262
cachesize 0 5
begin 0 0
---
""")
sweep("an integrity check under heap limits", "sweepmem 64 4096", CHECKMEM)
sweep("a transaction in an auto-vacuum database under heap limits", "sweepmem 512 24576", VACUUM)

with OUT.open("w") as f:
    f.write("# Cases for \"kat btree\" (oracle/kat/kat.c, katBtreeCmd): one command per line, a blank line between\n"
            "# cases. Written by oracle/kat/btree-cases.py: change the cases there.\n")
    for i, (comment, lines) in enumerate(cases):
        f.write(f"\n# case {i}: {comment}\n" + "\n".join(lines) + "\n")
print(f"wrote {OUT.name}: {len(cases)} cases, {sum(len(l) for _, l in cases)} commands")
