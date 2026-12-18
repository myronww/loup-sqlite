#!/usr/bin/env python3
"""Writes oracle/kat/vbtree.cases, the cases of the opcodes that run on b-trees: "kat btree" (katBtreeCmd in
oracle/kat/kat.c) over programs of the interpreter, whose instructions are its "v" commands (kvCommand).

A case opens b-trees with the commands of btree-cases.py, makes them the connection's databases ("dbbt i b"),
then assembles a program with "v" commands, steps it and looks at its registers and cursors, and at the b-trees
it changed. After a change: python3 oracle/kat/vbtree-cases.py && oracle/kat/gen.sh

A program is written as a list of instructions, "name:" lines among them marking the address of the instruction
that follows, which an operand "@name" stands for. A case looks at long values with "regsum", which prints their
length and a hash. sqlite3VdbeCreate puts an OP_Init at address 0, so the first
instruction is at address 1.

Numbers used below (and those of btree-cases.py)
  OpenRead/OpenWrite P5: 0x01 BULKCSR, 0x02 SEEKEQ, 0x08 FORDELETE, 0x10 P2ISREG
  Insert P5:             0x01 NCHANGE, 0x08 APPEND, 0x10 USESEEKRESULT, 0x20 LASTROWID, 0x02 SAVEPOSITION
  CreateBtree P3:        1 INTKEY (a table), 2 BLOBKEY (an index)
"""
import pathlib
OUT = pathlib.Path(__file__).resolve().parent / "vbtree.cases"
cases = []   # (comment, lines)

def case(comment, *parts):
    lines = []
    for p in parts:
        if isinstance(p, str):
            p = p.strip().split("\n")
        lines += [l.strip() for l in p if l.strip()]
    assert all(len(l) < 1000 for l in lines)
    cases.append((comment, lines))

def opened(k=0, name="/a.db", size=512, autovac=0):
    s = f"open {k} {name} 0 262\npagesize {k} {size} 0 0"
    if autovac:
        s += f"\nautovac {k} {autovac}"
    return s

def prog(ops, nmem, ncsr=None, dbs=None, sets=()):
    """The "v" commands that assemble ops, with "name:" lines resolved, and make the program ready. The program
    uses the b-trees of the databases dbs (sqlite3VdbeUsesBtree; by default the main database's when the program
    has a Transaction), and its rows have the one width its ResultRow
    instructions give (sqlite3VdbeSetNumCols): SQLITE_DEBUG checks both."""
    addr = {}
    a = 1
    for o in ops:
        if o.endswith(":"):
            addr[o[:-1]] = a
        elif o.split()[0].startswith("op"):
            a += 1
    if dbs is None:
        dbs = (0,) if any(o.split()[1:2] == ["Transaction"] for o in ops) else ()
    widths = {int(o.split()[3]) for o in ops if o.startswith("op ResultRow ")}
    assert len(widths) <= 1, ops
    out = ["v new"] + [f"v usesbtree {d}" for d in dbs] + [f"v numcols {w}" for w in widths]
    for o in ops:
        if o.endswith(":"):
            continue
        t = [str(addr[x[1:]]) if x.startswith("@") else x for x in o.split(" ")]
        out.append("v " + " ".join(t))
    out.append(f"v set nMem {nmem}")
    if ncsr is not None:
        out.append(f"v set nTab {ncsr}")
    out += [f"v set {x}" for x in sets]
    out.append("v ready")
    return out

def v(*cmds):
    return ["v " + c for c in cmds]

# ---------------------------------------------------------------------------------------------------------
# Helpers: programs that fill a table and an index

def fillprog(n=20, root=2, idxroot=0, step=1, text="row", big=0, cur=0, icur=1, run=True):
    """A program that writes n rows to the table at root (rowid i*step for i = n..1, columns: i, i*3, a text),
    and when idxroot is set, the key (i*3, rowid) of each to the index there. big > 0 doubles the text that many
    times (an overflow row past 9). The table and index exist; the halt commits. run=False leaves the program
    ready, not stepped."""
    ops = ["op Transaction 0 1 0", f"op4int OpenWrite {cur} {root} 0 3"]
    if idxroot:
        ops += [f"op4key OpenWrite {icur} {idxroot} 0 1 1 0:BINARY 0:BINARY"]
    ops += [f"op Integer {n} 1 0", f"op4 String8 0 4 0 0 {text}"]
    for _ in range(big):
        ops += ["op Copy 4 10 0", "op Concat 10 4 4"]
    ops += ["loop:", f"op Integer {step} 2 0", "op Multiply 1 2 5", "op Integer 3 2 0", "op Multiply 1 2 3",
            "op SCopy 1 2 0", "op MakeRecord 2 3 6", f"op Insert {cur} 6 5"]
    if idxroot:
        ops += ["op SCopy 3 7 0", "op SCopy 5 8 0", "op MakeRecord 7 2 9", f"op4int IdxInsert {icur} 9 7 2"]
    ops += ["op AddImm 1 -1 0", "op IfPos 1 @loop 0", "op Halt 0 0 0"]
    return prog(ops, 10, 2) + (v("step", "end") if run else [])

def made(tables=1, indexes=0, size=512, autovac=0, k=0):
    """A database with tables (roots 2, 3, ...) then indexes, made by b-tree commands and committed; it is the
    connection's main database."""
    s = [opened(k, size=size, autovac=autovac), f"begin {k} 1"]
    s += [f"create {k} 1"] * tables + [f"create {k} 2"] * indexes
    s += [f"commit {k}", f"dbbt 0 {k}"]
    return s

def scan(cur=0, root=2, ncol=3, cols=(0, 1, 2), rowid=True, prev=False, extra=()):
    """A program that reads the table at root from one end to the other, a row for each."""
    nres = len(cols) + (1 if rowid else 0)
    ops = ["op Transaction 0 0 0", f"op4int OpenRead {cur} {root} 0 {ncol}",
           f"op {'Last' if prev else 'Rewind'} {cur} @end 0", "loop:"]
    for i, c in enumerate(cols):
        ops.append(f"op Column {cur} {c} {10 + i}")
    if rowid:
        ops.append(f"op Rowid {cur} {10 + len(cols)} 0")
    ops += list(extra)
    ops += [f"op ResultRow 10 {nres} 0", f"op {'Prev' if prev else 'Next'} {cur} @loop 0", "end:", "op Halt 0 0 0"]
    return prog(ops, 20, 1)

def rows(n, regs=(10, 4), cmd="regs"):
    """n steps, each followed by the registers of the row (regsum: long values by their length and a hash)."""
    out = []
    for _ in range(n):
        out += ["step", f"{cmd} {regs[0]} {regs[1]}"]
    return v(*out)

# ---------------------------------------------------------------------------------------------------------
# A table made, written and read by programs

case("a program makes a table, inserts a row and reads it back; the halt commits",
     opened(), "dbbt 0 0",
     prog(["op Transaction 0 1 0", "op CreateBtree 0 1 1", "op4int OpenWrite 0 1 0 2", "chp5 16",
           "op Integer 10 2 0", "op4 String8 0 3 0 0 hello", "op Integer 7 4 0", "op MakeRecord 3 2 5",
           "op Insert 0 5 2", "op Rewind 0 @end 0",
           "loop:", "op Column 0 0 6", "op Column 0 1 7", "op Rowid 0 8 0", "op ResultRow 6 3 0",
           "op Next 0 @loop 0",
           "end:", "op Halt 0 0 0"], 8, 1),
     v("step", "regs 6 3", "csr 0", "vst", "dbst", "step", "vst", "dbst", "end"),
     "info 0", "begin 0 0", "check 0 10 2", "rollback 0 0 0")

case("rows written by a loop, read forwards and backwards",
     made(), fillprog(12), scan(), rows(13), v("vst", "end"),
     scan(prev=True), rows(13), v("end"))

case("a table read with OP_Column on columns past the end of its records: NULL, or the default of P4",
     made(), fillprog(3),
     prog(["op Transaction 0 0 0", "op4int OpenRead 0 2 0 5", "op Rewind 0 @end 0", "loop:",
           "op Column 0 3 10", "op4mem Column 0 4 11 i 99", "op Column 0 2 12", "op Column 0 0 13",
           "op ResultRow 10 4 0", "op Next 0 @loop 0", "end:", "op Halt 0 0 0"], 13, 1),
     rows(4, (10, 4)), v("end"))

case("rows that overflow onto other pages, read whole and in part; a value past 4000 bytes is cached",
     made(), fillprog(4, big=11),
     prog(["op Transaction 0 0 0", "op4int OpenRead 0 2 0 3", "op Rewind 0 @end 0", "loop:",
           "op Column 0 2 10", "op Column 0 2 11", "op Column 0 1 12", "op Column 0 0 13",
           "op Column 0 2 14", "chp5 128", "op Column 0 2 15", "chp5 192",
           "op ResultRow 12 2 0", "op Next 0 @loop 0", "end:", "op Halt 0 0 0"], 15, 1),
     v(*(["step", "regsum 10 2", "regtype 14 2"] * 4 + ["step", "csr 0", "end"])))

case("text of every length up to two pages, written and read back (typeof and length of overflow values)",
     made(size=1024),
     prog(["op Transaction 0 1 0", "op4int OpenWrite 0 2 0 2", "op Integer 0 1 0",
           "op4 String8 0 4 0 0 abcdefghijklmnopq", "loop:", "op Copy 4 10 0", "op Concat 10 4 4", "op AddImm 1 1 0",
           "op4 Blob 3 6 0 3 xyz", "op Concat 6 4 7", "op MakeRecord 4 1 8", "op Insert 0 8 1",
           "op Integer 8 9 0", "op Lt 9 @loop 1", "op Halt 0 0 0"], 10, 1),
     v("step", "end"),
     prog(["op Transaction 0 0 0", "op4int OpenRead 0 2 0 2", "op Rewind 0 @end 0", "loop:",
           "op Column 0 0 10", "chp5 128", "op Column 0 0 11", "chp5 192", "op Column 0 0 12",
           "op Rowid 0 13 0", "op ResultRow 13 1 0", "op Next 0 @loop 0", "end:",
           "op Halt 0 0 0"], 13, 1),
     v(*(["step", "regtype 10 2", "regsum 12 1"] * 9 + ["step", "end"])))

case("NewRowid after the last row, on an empty table, and with a register of the largest rowid seen",
     made(),
     prog(["op Transaction 0 1 0", "op4int OpenWrite 0 2 0 1", "op NewRowid 0 1 0", "op Null 0 2 0",
           "op MakeRecord 2 1 3", "op Insert 0 3 1", "op NewRowid 0 4 0", "op Integer 50 5 0",
           "op NewRowid 0 6 5", "op Insert 0 3 6", "op NewRowid 0 7 5", "op Integer 52 8 0", "op NewRowid 0 9 8",
           "op ResultRow 1 9 0", "op Halt 0 0 0"], 9, 1),
     v("step", "regs 1 9", "step", "end"))

case("NewRowid when the largest rowid is taken: a random rowid; with a register at the largest, SQLITE_FULL",
     made(),
     prog(["op Transaction 0 1 0", "op4int OpenWrite 0 2 0 1", "op4i64 Int64 0 1 0 9223372036854775807",
           "op Null 0 2 0", "op MakeRecord 2 1 3", "op Insert 0 3 1", "op NewRowid 0 4 0", "op Insert 0 3 4",
           "op NewRowid 0 5 0", "op4i64 Int64 0 6 0 9223372036854775807", "op NewRowid 0 7 6",
           "op ResultRow 4 3 0", "op Halt 0 0 0"], 7, 1),
     v("step", "regs 4 3", "step", "vst", "end"))

case("Insert with NCHANGE and LASTROWID counts the change and sets the last rowid; Delete with NCHANGE (in P2)",
     made(), fillprog(5),
     prog(["op Transaction 0 1 0", "op4int OpenWrite 0 2 0 3", "op Integer 99 1 0", "op Null 0 2 0",
           "op MakeRecord 2 1 3", "op Insert 0 3 1", "chp5 33", "op Integer 3 4 0", "op SeekRowid 0 @no 4",
           "op Delete 0 1 0", "no:", "op Integer 4 4 0", "op NotExists 0 @no2 4", "op Delete 0 1 0",
           "no2:", "op Halt 0 0 0"], 4, 1),
     v("countchanges", "step", "lastrowid", "vst", "dbst", "end"),
     scan(), rows(6), v("end"))

case("Insert over an existing row replaces it; Insert with APPEND and USESEEKRESULT after a seek",
     made(), fillprog(5),
     prog(["op Transaction 0 1 0", "op4int OpenWrite 0 2 0 3", "op Integer 3 1 0", "op4 String8 0 2 0 0 new",
           "op MakeRecord 2 1 3", "op Insert 0 3 1", "op Integer 7 1 0", "op Insert 0 3 1", "chp5 8",
           "op Integer 6 1 0", "op NotExists 0 @ins 1", "op Halt 0 0 0", "ins:", "op Insert 0 3 1",
           "chp5 16", "op Halt 0 0 0"], 3, 1),
     v("step", "vst", "end"),
     scan(), rows(8), v("end"))

case("RowData and RowCell copy a row; an Insert of a preformatted cell, from another table (the destination "
     "positioned by NewRowid first, as the transfer optimization does)",
     made(2), fillprog(4, big=6),
     prog(["op Transaction 0 1 0", "op4int OpenRead 0 2 0 3", "op4int OpenWrite 1 3 0 3", "op Rewind 0 @end 0",
           "loop:", "op RowData 0 1 0", "op Rowid 0 2 0", "op NewRowid 1 4 0",
           "op RowCell 1 0 2",
           "op Insert 1 1 2", "chp5 128", "op ResultRow 2 1 0", "op Next 0 @loop 0", "end:", "op Halt 0 0 0"],
          4, 2),
     rows(5, (1, 2), "regsum"), v("end"),
     scan(root=3), rows(5), v("end"))

case("RowData with P3 1 (a copy that stays after the cursor moves) and of a cursor at no row",
     made(), fillprog(2),
     prog(["op Transaction 0 0 0", "op4int OpenRead 0 2 0 3", "op Rewind 0 @end 0", "op RowData 0 1 1",
           "op Next 0 @n 0", "n:", "op RowData 0 2 0", "op ResultRow 1 2 0", "end:", "op Halt 0 0 0"], 2, 1),
     v("step", "regs 1 2", "end"))

case("NullRow on a table cursor: Column gives NULL and Rowid NULL until the next seek",
     made(), fillprog(3),
     prog(["op Transaction 0 0 0", "op4int OpenRead 0 2 0 3", "op Rewind 0 @end 0", "op NullRow 0 0 0",
           "op Column 0 0 1", "op Rowid 0 2 0", "op ResultRow 1 2 0", "op Integer 2 3 0", "op SeekRowid 0 @end 3",
           "op Column 0 0 1", "op Rowid 0 2 0", "op ResultRow 1 2 0", "end:", "op Halt 0 0 0"], 3, 1),
     v("step", "regs 1 2", "csr 0", "step", "regs 1 2", "end"))

# ---------------------------------------------------------------------------------------------------------
# Seeks

for opname in ("SeekGE", "SeekGT", "SeekLE", "SeekLT"):
    keys = ["i 0", "i 1", "i 7", "i 8", "i 20", "i 41", "i 99", "r 401c000000000000", "r c024000000000000",
            "s 8", "s 8.5", "s abc", "n", "r 43e0000000000000", "r c3e0000000000000"]
    lines = []
    for k in keys:
        lines += [f"reg 1 {k}", "step", "regs 2 2", "sreset"]
    case(f"{opname} on a table of even rowids, with integer, real, text and NULL keys",
         made(), fillprog(20, step=2),
         prog(["op Transaction 0 0 0", "op4int OpenRead 0 2 0 3", f"op {opname} 0 @nf 1", "op Rowid 0 2 0",
               "op Integer 1 3 0", "op ResultRow 2 2 0", "op Halt 0 0 0", "nf:", "op Integer 0 2 0",
               "op Integer 0 3 0", "op ResultRow 2 2 0", "op Halt 0 0 0"], 3, 1),
         v(*lines), v("end"))

for opname in ("SeekGE", "SeekGT", "SeekLE", "SeekLT"):
    keys = [("i 0", 1), ("i 3", 1), ("i 30", 1), ("i 31", 1), ("i 61", 1), ("i 30", 2), ("n", 1), ("s x", 1)]
    lines = []
    for k, nf in keys:
        lines += [f"reg 1 {k}", "reg 2 i 10", "step", "regs 3 3", "sreset"]
    case(f"{opname} on an index, a prefix of its key; then IdxGE, IdxGT, IdxLE and IdxLT from the row found",
         made(1, 1), fillprog(20, idxroot=3),
         prog(["op Transaction 0 0 0", "op4key OpenRead 1 3 0 1 1 0:BINARY 0:BINARY",
               f"op4int {opname} 1 @nf 1 1", "op IdxRowid 1 3 0", "op Column 1 0 4", "op Integer 0 5 0",
               "op4int IdxGE 1 @ge 1 1", "op AddImm 5 1 0", "ge:", "op4int IdxGT 1 @gt 1 1", "op AddImm 5 10 0",
               "gt:", "op4int IdxLE 1 @le 1 1", "op AddImm 5 100 0", "le:", "op4int IdxLT 1 @lt 1 1",
               "op AddImm 5 1000 0", "lt:", "op ResultRow 3 3 0", "op Halt 0 0 0", "nf:", "op Null 0 3 5",
               "op ResultRow 3 3 0", "op Halt 0 0 0"], 5, 2),
         v(*lines), v("end"))

case("SeekRowid and NotExists: found, not found, and a key that is not an integer",
     made(), fillprog(5),
     prog(["op Transaction 0 0 0", "op4int OpenRead 0 2 0 3", "op SeekRowid 0 @nf 1", "op Column 0 2 2",
           "op ResultRow 2 1 0", "op Halt 0 0 0", "nf:", "op Integer -1 2 0", "op ResultRow 2 1 0",
           "op Halt 0 0 0"], 2, 1),
     v("reg 1 i 3", "step", "regs 2 1", "sreset", "reg 1 i 9", "step", "regs 2 1", "sreset",
       "reg 1 s 2", "step", "regs 2 1", "sreset", "reg 1 r 4008000000000000", "step", "regs 2 1", "sreset",
       "reg 1 r 4008000000000001", "step", "regs 2 1", "sreset", "reg 1 s 2x", "step", "regs 2 1", "end"))

for opname in ("Found", "NotFound", "NoConflict", "IfNoHope"):
    keys = [("i 30", "i 10"), ("i 30", "i 11"), ("i 31", "i 10"), ("n", "i 1"), ("i 0", "n"), ("i 9999", "i 0")]
    lines = []
    for a, b in keys:
        lines += [f"reg 1 {a}", f"reg 2 {b}", "step", "regs 4 1", "sreset"]
    op2 = "NotFound" if opname == "NoConflict" else opname   # NoConflict never has a record in P3
    case(f"{opname} on an index: with a whole key, a prefix, and keys with NULLs; then {op2} with a record in P3",
         made(1, 1), fillprog(20, idxroot=3),
         prog(["op Transaction 0 0 0", "op4key OpenRead 1 3 0 1 1 0:BINARY 0:BINARY", "op SeekHit 1 0 1",
               f"op4int {opname} 1 @j 1 2", "op Integer 1 4 0", "op ResultRow 4 1 0", "op Halt 0 0 0", "j:",
               "op Integer 2 4 0", "op MakeRecord 1 2 3", f"op4int {op2} 1 @j2 3 0", "op ResultRow 4 1 0",
               "op Halt 0 0 0", "j2:", "op AddImm 4 10 0", "op ResultRow 4 1 0", "op Halt 0 0 0"], 4, 2),
         v(*lines), v("end"))

case("SeekScan before a SeekGE: steps along the index instead of seeking; SeekHit bounds; IfNotOpen",
     made(1, 1), fillprog(30, idxroot=3),
     prog(["op Transaction 0 0 0", "op IfNotOpen 1 @open 0", "open:",
           "op4key OpenRead 1 3 0 1 1 0:BINARY 0:BINARY", "op IfNotOpen 1 @never 0", "op SeekHit 1 0 1",
           "op Integer 0 5 0", "op4int SeekGE 1 @nf 1 1", "loop:", "op IdxRowid 1 3 0", "op ResultRow 3 1 0",
           "op AddImm 1 3 0", "op Integer 0 2 0", "op SeekScan 4 @nf 0", "chp5 1", "op4int SeekGE 1 @nf 1 1",
           "op4int IdxGT 1 @nf 1 1", "op Goto 0 @loop 0", "nf:", "op Halt 0 0 0", "never:", "op Halt 0 0 0"],
          5, 2),
     v("reg 1 i 3", "step", "regs 3 1", "step", "regs 3 1", "step", "regs 3 1", "step", "regs 3 1", "csr 1",
       "end"))

case("SeekEnd and Last, Rewind on an empty table, Prev past the first row, IfSizeBetween and Count",
     made(2), fillprog(40),
     prog(["op Transaction 0 0 0", "op Null 0 1 8", "op4int OpenRead 0 2 0 3", "op4int OpenRead 1 3 0 3",
           "op Rewind 1 @e1 0",
           "op Integer 1 1 0", "e1:", "op Last 1 @e2 0", "op Integer 2 1 0", "e2:", "op Count 0 2 0",
           "op Count 1 3 0", "op Rewind 0 @c 0", "c:", "op Count 0 4 1", "op Integer 0 5 0", "op4int IfSizeBetween 0 @s1 0 10",
           "op AddImm 5 1 0", "s1:", "op4int IfSizeBetween 0 @s2 50 60", "op AddImm 5 10 0", "s2:",
           "op4int IfSizeBetween 1 @s3 -1 -1", "op AddImm 5 100 0", "s3:", "op Last 0 @e3 0", "op Rowid 0 6 0",
           "e3:", "op Prev 0 @p 0", "p:", "op Rowid 0 7 0", "op Integer 1 9 0", "op SeekLE 0 @e4 9",
           "op Prev 0 @e4 0", "op Integer 9 8 0", "e4:", "op ResultRow 1 8 0", "op Halt 0 0 0"], 9, 2),
     v("step", "regs 1 8", "end"))

case("SeekEnd then Insert with APPEND: rows added at the end of a table",
     made(), fillprog(5),
     prog(["op Transaction 0 1 0", "op4int OpenWrite 0 2 0 3", "op SeekEnd 0 0 0", "op Integer 3 1 0", "loop:",
           "op NewRowid 0 2 0", "op MakeRecord 1 1 3", "op Insert 0 3 2", "chp5 8", "op AddImm 1 -1 0",
           "op IfPos 1 @loop 0", "op Halt 0 0 0"], 3, 1),
     v("step", "end"),
     scan(), rows(9), v("end"))

case("Sort and SorterSort on a table cursor rewind it; Next with a P5 counter",
     made(), fillprog(5),
     prog(["op Transaction 0 0 0", "op4int OpenRead 0 2 0 3", "op Sort 0 @end 0", "loop:", "op Rowid 0 1 0",
           "op ResultRow 1 1 0", "op Next 0 @loop 0", "chp5 1", "end:", "op Halt 0 0 0"], 1, 1),
     rows(6, (1, 1)), v("vst", "end"))

# ---------------------------------------------------------------------------------------------------------
# Deferred seeks and index writes

case("DeferredSeek: the table cursor moves only when a column is read, or through its alternative map",
     made(1, 1), fillprog(10, idxroot=3),
     prog(["op Transaction 0 0 0", "op4int OpenRead 0 2 0 3", "op4key OpenRead 1 3 0 1 1 0:BINARY 0:BINARY",
           "op Integer 9 1 0", "op4int SeekGE 1 @end 1 1", "loop:", "op4arr DeferredSeek 1 0 0 3 0 1 0",
           "op Column 0 1 3", "op Column 0 2 4", "op Column 0 0 5", "op FinishSeek 0 0 0", "op Rowid 0 6 0",
           "op ResultRow 3 4 0", "op Next 1 @loop 0", "end:", "op Halt 0 0 0"], 6, 2),
     v("step", "regs 3 4", "csr 0", "step", "regs 3 4", "end"))

case("IdxInsert (counting the change) and IdxDelete: a key added, a key deleted, and a key to delete that is not there",
     made(1, 1), fillprog(5, idxroot=3),
     prog(["op Transaction 0 1 0", "op4key OpenWrite 1 3 0 1 1 0:BINARY 0:BINARY", "op Integer 7 1 0",
           "op Integer 100 2 0", "op MakeRecord 1 2 3", "op4int IdxInsert 1 3 1 2", "chp5 1", "op Integer 9 1 0",
           "op Integer 3 2 0", "op IdxDelete 1 1 2", "op Integer 8 1 0", "op IdxDelete 1 1 2", "op Halt 0 0 0"],
          3, 2),
     v("step", "vst", "end"),
     prog(["op Transaction 0 0 0", "op4key OpenRead 1 3 0 1 1 0:BINARY 0:BINARY", "op Rewind 1 @end 0", "loop:",
           "op Column 1 0 1", "op IdxRowid 1 2 0", "op ResultRow 1 2 0", "op Next 1 @loop 0", "end:",
           "op Halt 0 0 0"], 2, 2),
     rows(6, (1, 2)), v("end"))

case("IdxDelete of a missing key with P5 set: a corrupt index (SQLITE_CORRUPT_INDEX)",
     made(1, 1), fillprog(3, idxroot=3),
     prog(["op Transaction 0 1 0", "op4key OpenWrite 1 3 0 1 1 0:BINARY 0:BINARY", "op Integer 8 1 0",
           "op Integer 3 2 0", "op IdxDelete 1 1 2", "chp5 1", "op Halt 0 0 0"], 2, 2),
     v("step", "vst", "dbst", "end"))

# ---------------------------------------------------------------------------------------------------------
# Transactions, cookies and savepoints

case("Transaction: a read, then a write; the schema cookie and generation checked by P5, and a schema that changed",
     made(),
     prog(["op Transaction 0 0 0", "op ReadCookie 0 1 1", "op ReadCookie 0 2 2", "op ResultRow 1 2 0",
           "op Transaction 0 1 0", "op SetCookie 0 1 7", "op ReadCookie 0 3 1", "op ReadCookie 0 4 2",
           "op ResultRow 3 2 0", "op Halt 0 0 0"], 4),
     v("step", "regs 1 2", "step", "regs 3 2", "step", "vst", "end"),
     prog(["op4int Transaction 0 0 7 0", "chp5 1", "op Integer 1 1 0", "op ResultRow 1 1 0", "op Halt 0 0 0"], 1),
     v("step", "vst", "end"),
     prog(["op4int Transaction 0 0 7 1", "chp5 1", "op Integer 1 1 0", "op ResultRow 1 1 0", "op Halt 0 0 0"], 1),
     v("step", "vst", "end"),
     prog(["op4int Transaction 0 0 8 0", "chp5 1", "op Integer 1 1 0", "op ResultRow 1 1 0", "op Halt 0 0 0"], 1),
     v("step", "vst", "dbst", "expired", "end"))

case("Transaction refused: a write on a read-only connection (QueryOnly), and a database with no b-tree",
     made(),
     "dbflags 1048576",
     prog(["op Transaction 0 1 0", "op Halt 0 0 0"], 1), v("step", "vst", "end"),
     "dbflags 0",
     prog(["op Transaction 1 1 0", "op Integer 3 1 0", "op ResultRow 1 1 0", "op Halt 0 0 0"], 1, dbs=(1,)),
     v("step", "regs 1 1", "step", "end"))

case("SetCookie of the schema version and of the file format; the schema change it marks",
     made(),
     prog(["op Transaction 0 1 0", "op SetCookie 0 1 5", "op SetCookie 0 2 4", "op ReadCookie 0 1 2",
           "op ReadCookie 0 2 1", "op ResultRow 1 2 0", "op Halt 0 0 0"], 2),
     v("step", "regs 1 2", "dbst", "step", "end"), "begin 0 0", "meta 0 1", "meta 0 2", "rollback 0 0 0")

case("a statement journal: a write of a statement that may abort, within a transaction; the abort rolls back "
     "the statement only",
     made(), fillprog(5),
     prog(["op AutoCommit 0 0 0", "op Halt 0 0 0"], 1), v("step", "end"),
     prog(["op Transaction 0 1 0", "op4int OpenWrite 0 2 0 3", "op Integer 100 1 0", "op Null 0 2 0",
           "op MakeRecord 2 1 3", "op Insert 0 3 1", "op Integer 3 1 0", "op Insert 0 3 1", "op Halt 19 2 0",
           ], 3, 1, sets=("isMultiWrite 1", "mayAbort 1")),
     v("step", "vst", "dbst", "end"),
     prog(["op Transaction 0 1 0", "op4int OpenWrite 0 2 0 3", "op Integer 101 1 0", "op Null 0 2 0",
           "op MakeRecord 2 1 3", "op Insert 0 3 1", "op Halt 0 0 0"], 3, 1, sets=("isMultiWrite 1", "mayAbort 1")),
     v("step", "vst", "dbst", "end"),
     prog(["op AutoCommit 1 0 0", "op Halt 0 0 0"], 1), v("step", "dbst", "end"),
     scan(), rows(7), v("end"))

case("AutoCommit and Savepoint: BEGIN, a savepoint, a write, ROLLBACK TO, RELEASE, then COMMIT",
     made(), fillprog(3),
     prog(["op AutoCommit 0 0 0", "op Halt 0 0 0"], 1), v("step", "dbst", "end"),
     prog(["op4 Savepoint 0 0 0 0 sp1", "op Halt 0 0 0"], 1), v("step", "dbst", "end"),
     prog(["op Transaction 0 1 0", "op4int OpenWrite 0 2 0 3", "op Integer 50 1 0", "op Null 0 2 0",
           "op MakeRecord 2 1 3", "op Insert 0 3 1", "op Halt 0 0 0"], 3, 1), v("step", "dbst", "end"),
     prog(["op4 Savepoint 2 0 0 0 sp1", "op Halt 0 0 0"], 1), v("step", "dbst", "end"),
     prog(["op4 Savepoint 1 0 0 0 SP1", "op Halt 0 0 0"], 1), v("step", "dbst", "end"),
     prog(["op4 Savepoint 1 0 0 0 nosuch", "op Halt 0 0 0"], 1), v("step", "vst", "dbst", "end"),
     prog(["op AutoCommit 1 0 0", "op Halt 0 0 0"], 1), v("step", "dbst", "end"),
     scan(), rows(4), v("end"))

case("Savepoint outside a transaction: the transaction it begins ends with its RELEASE; ROLLBACK while writing",
     made(), fillprog(3),
     prog(["op4 Savepoint 0 0 0 0 a", "op Halt 0 0 0"], 1), v("step", "dbst", "end"),
     prog(["op4 Savepoint 0 0 0 0 b", "op Halt 0 0 0"], 1), v("step", "dbst", "end"),
     prog(["op Transaction 0 1 0", "op4int OpenWrite 0 2 0 3", "op Integer 1 1 0", "op NotExists 0 @x 1",
           "op Delete 0 0 0", "x:", "op Halt 0 0 0"], 1, 1), v("step", "end"),
     prog(["op4 Savepoint 2 0 0 0 a", "op Halt 0 0 0"], 1), v("step", "dbst", "end"),
     scan(), rows(4), v("end"),
     prog(["op4 Savepoint 1 0 0 0 a", "op Halt 0 0 0"], 1), v("step", "dbst", "end"),
     "info 0")

case("AutoCommit errors: COMMIT with no transaction, BEGIN within one, and COMMIT while another writes",
     made(),
     prog(["op AutoCommit 1 0 0", "op Halt 0 0 0"], 1), v("step", "vst", "end"),
     prog(["op AutoCommit 0 0 0", "op Halt 0 0 0"], 1), v("step", "end"),
     prog(["op AutoCommit 0 0 0", "op Halt 0 0 0"], 1), v("step", "vst", "end"),
     prog(["op AutoCommit 1 1 0", "op Halt 0 0 0"], 1), v("step", "vst", "dbst", "end"))

# ---------------------------------------------------------------------------------------------------------
# Making, clearing and dropping tables

case("CreateBtree of a table and an index, Clear with a change count, then Destroy of both",
     made(), fillprog(30),
     prog(["op Transaction 0 1 0", "op CreateBtree 0 1 1", "op CreateBtree 0 2 2", "op Integer 0 3 0",
           "op Clear 2 0 3", "op Clear 2 0 -1", "op Destroy 2 4 0", "op Destroy 3 5 0", "op ResultRow 1 5 0",
           "op Halt 0 0 0"], 5),
     v("step", "regs 1 5", "vst", "step", "dbst", "end"), "info 0")

# The schema's root pages follow too (sqlite3RootPageMoved), but no schema is loaded here: that is checked when
# OP_ParseSchema is ported.
case("Destroy in an auto-vacuum database moves the last root page into the hole",
     made(3, autovac=1),
     prog(["op Transaction 0 1 0", "op Destroy 3 1 0", "op Destroy 5 2 0", "op ResultRow 1 2 0",
           "op Halt 0 0 0"], 2),
     v("step", "regs 1 2", "step", "end"), "begin 0 0", "meta 0 4", "check 0 10 2", "rollback 0 0 0")

case("OpenEphemeral and OpenAutoindex: a table and an index of their own, written, read and reset",
     made(),
     prog(["op OpenEphemeral 0 2 0", "op4key OpenEphemeral 1 2 0 1 1 0:BINARY 0:BINARY", "op Integer 5 1 0",
           "loop:", "op MakeRecord 1 1 2", "op Insert 0 2 1", "op SCopy 1 3 0", "op Integer 0 4 0",
           "op MakeRecord 3 2 5", "op4int IdxInsert 1 5 3 2", "op AddImm 1 -1 0", "op IfPos 1 @loop 0", "op Count 0 6 0",
           "op Count 1 7 0", "op ResultRow 6 2 0", "op ResetSorter 0 0 0", "op ResetSorter 1 0 0",
           "op Count 0 6 0", "op Count 1 7 0", "op ResultRow 6 2 0", "op OpenEphemeral 0 2 0",
           "op Count 0 6 0", "op4key OpenAutoindex 2 2 0 1 1 0:BINARY 0:BINARY", "op Count 2 7 0",
           "op ResultRow 6 2 0", "op Halt 0 0 0"], 7, 3),
     v("step", "regs 6 2", "csr 0", "step", "regs 6 2", "step", "regs 6 2", "end"))

case("OpenDup: a second cursor on an ephemeral table sees its rows",
     made(),
     prog(["op OpenEphemeral 0 1 0", "op OpenDup 1 0 0", "op Integer 3 1 0", "loop:", "op MakeRecord 1 1 2",
           "op Insert 0 2 1", "op AddImm 1 -1 0", "op IfPos 1 @loop 0", "op Rewind 1 @end 0", "r:", "op Rowid 1 3 0",
           "op ResultRow 3 1 0", "op Next 1 @r 0", "end:", "op Halt 0 0 0"], 3, 2),
     rows(4, (3, 1)), v("end"))

case("OpenWrite with the root in a register (P2ISREG) and with SEEKEQ; reopening the same index (ReopenIdx)",
     made(1, 1), fillprog(4, idxroot=3),
     prog(["op Transaction 0 1 0", "op Integer 3 1 0", "op4key OpenWrite 1 1 0 1 1 0:BINARY 0:BINARY", "chp5 18",
           "op4key ReopenIdx 1 3 0 1 1 0:BINARY 0:BINARY", "op4key ReopenIdx 1 3 0 1 1 0:BINARY 0:BINARY",
           "op Rewind 1 @end 0", "op Column 1 0 2", "op ResultRow 2 1 0", "end:", "op Halt 0 0 0"], 2, 2),
     v("step", "regs 2 1", "csr 1", "end"))

case("a root page past the end of the file, in a register: the first Rewind reports the database corrupt",
     made(),
     prog(["op Transaction 0 1 0", "op Integer 99 1 0", "op4int OpenWrite 0 1 0 1", "chp5 16",
           "op Rewind 0 @end 0", "end:", "op Halt 0 0 0"], 1, 1),
     v("step", "vst", "end"))

# ---------------------------------------------------------------------------------------------------------
# Maintenance

case("IntegrityCk of a sound database: its tables, the counts of their rows, and an error budget",
     made(1, 1), fillprog(25, idxroot=3),
     prog(["op Transaction 0 0 0", "op Integer 10 1 0", "op4arr IntegrityCk 1 3 3 3 1 2 3", "op ResultRow 1 5 0",
           "op Halt 0 0 0"], 5),
     v("step", "regs 1 5", "end"))

case("IntegrityCk of only some of the tables: the pages of the others are never used",
     made(1, 1), fillprog(25, idxroot=3),
     prog(["op Transaction 0 0 0", "op Integer 10 1 0", "op4arr IntegrityCk 1 2 3 2 2 3", "op ResultRow 1 4 0",
           "op Halt 0 0 0"], 4),
     v("step", "regs 1 4", "end"))

case("IntegrityCk of a damaged database: the report and the errors left",
     made(2), fillprog(25),
     "begin 0 1", "cursor 0 0 3 4 0", "fill 0 1 30 1 20 5 3 0", "closecur 0", "commit 0",
     "open 1 /a.db 0 262", "begin 1 0", "rollback 1 0 0", "close 1",
     "write /a.db 2048 64 7",
     prog(["op Transaction 0 0 0", "op Integer 3 1 0", "op4arr IntegrityCk 1 2 3 2 2 3", "op ResultRow 1 4 0",
           "op Halt 0 0 0"], 4),
     v("step", "regs 1 4", "end"))

case("IncrVacuum, Pagecount and MaxPgcnt in an incremental auto-vacuum database",
     made(3, autovac=2), fillprog(40, big=3),
     prog(["op Transaction 0 1 0", "op Clear 2 0 0", "op Pagecount 0 1 0", "loop:", "op IncrVacuum 0 @done 0",
           "op Goto 0 @loop 0", "done:", "op Pagecount 0 2 0", "op MaxPgcnt 0 3 0", "op MaxPgcnt 0 4 3",
           "op MaxPgcnt 0 5 1000", "op ResultRow 1 5 0", "op Halt 0 0 0"], 5),
     v("step", "regs 1 5", "step", "end"))

case("CursorLock and CursorUnlock around a read; Close",
     made(), fillprog(3),
     prog(["op Transaction 0 0 0", "op4int OpenRead 0 2 0 3", "op Rewind 0 @end 0", "op CursorLock 0 0 0",
           "op Rowid 0 1 0", "op CursorUnlock 0 0 0", "op Close 0 0 0", "op ResultRow 1 1 0", "end:",
           "op Halt 0 0 0"], 1, 1),
     v("step", "regs 1 1", "csr 0", "end"))

# ---------------------------------------------------------------------------------------------------------
# Failures: the programs above with the VFS failing, and under heap limits (a sweep repeats a case, its
# commands before "---" run quietly)

# The failure is armed once the program is ready ("---"), and taken away when it has ended, so that what is read
# afterwards shows what the failed program left.
DISARM = ["heaplimit 0", "fail * 0 0 0"]
WRITE = [*made(1, 1), *fillprog(30, idxroot=3, big=4, run=False), "---", *v("step", "vst", "end"), *DISARM,
         *scan(), *rows(3), *v("end")]
case("a write program with each call of the VFS failing in turn", "sweep 10 0", WRITE)
case("a write program with each call of the VFS failing in turn, for good", "sweep 10 1", WRITE)
case("a write program under heap limits", "sweepmem 1024 32768", WRITE)
READ = [*made(1, 1), *fillprog(30, idxroot=3, big=4),
        *prog(["op Transaction 0 0 0", "op4int OpenRead 0 2 0 3", "op4key OpenRead 1 3 0 1 1 0:BINARY 0:BINARY",
               "op Integer 30 1 0", "op4int SeekGE 1 @end 1 1", "loop:", "op4arr DeferredSeek 1 0 0 3 0 1 0",
               "op Column 0 2 3", "op Column 0 1 4", "op ResultRow 4 1 0",
               "op Next 1 @loop 0", "end:", "op Halt 0 0 0"], 5, 2),
        "---", *rows(4, (3, 2), "regsum"), *v("vst", "end"), *DISARM]
case("a read program with each call of the VFS failing in turn", "sweep 10 0", READ)
case("a read program under heap limits", "sweepmem 512 16384", READ)
# The output registers are set first: an instruction that fails leaves its output register as it was.
DDL = [*made(3, autovac=1),
       *prog(["op Transaction 0 1 0", "op Integer 0 1 0", "op Integer 0 2 0", "op Integer 0 3 0",
              "op CreateBtree 0 1 2", "op Destroy 3 2 0", "op Destroy 2 3 0", "op ResultRow 1 3 0",
              "op Halt 0 0 0"], 3),
       "---", *v("step", "regs 1 3", "step", "vst", "end"), *DISARM, "begin 0 0", "check 0 10 2", "rollback 0 0 0"]
case("making and dropping tables with each call of the VFS failing in turn", "sweep 10 0", DDL)
case("making and dropping tables under heap limits", "sweepmem 256 8192", DDL)

# ---------------------------------------------------------------------------------------------------------
# The sorter (vdbesort.c): OP_SorterOpen, SorterInsert, SorterSort, SorterData, SorterNext, SorterCompare and
# ResetSorter. A sorter needs the main database (its page size, and the VFS of its temporary files): the cases
# make one. Its records are sorted in memory until they pass the PMA size (250 pages of the main database, or its
# cache size if more: 128000 bytes on 512-byte pages), then written to temporary files ("PMAs") and merged when
# read back, a tree of merges past 16 of them. With worker threads ("threads n") the sub-tasks write and merge
# their own PMAs; the oracle runs each thread when it is made (sqlite3FaultSim(200) fails), as the port does.
#
# A sort program: SorterOpen of cursor 0 with keys of N key fields and X more ("flags:coll", flags 1 for DESC),
# records inserted by the ops of ins, then read back through the pseudo-table cursor 1 on register 30. out
# "rows" gives a row for each record (its first three columns); "hash" gives one row at the end: a hash of the
# first two columns of every record in order, and the count.

def keyspec(n=1, x=2, flags=None, colls=None):
    flags = flags or [0] * (n + x)
    colls = colls or ["BINARY"] * (n + x)
    return f"{n} {x} " + " ".join(f"{f}:{c}" for f, c in zip(flags, colls))

def sortprog(ins, keys=None, p3=0, out="rows", ncol=3, pre=(), after=(), nmem=40, width=3):
    keys = keys or keyspec()
    ops = [f"op4key SorterOpen 0 {ncol} {p3} {keys}", *pre, *ins, f"op OpenPseudo 1 30 {ncol}",
           "op Integer 0 31 0", "op Integer 0 32 0", "op SorterSort 0 @end 0", "rd:", "op SorterData 0 30 1"]
    if out == "rows":
        ops += ["op Column 1 0 33", "op Column 1 1 34", "op Column 1 2 35", *after, f"op ResultRow 33 {width} 0"]
        after = ()
    else:
        ops += ["op Column 1 0 33", "op Column 1 1 34", "op Integer 31 36 0", "op Multiply 36 31 31",
                "op Add 33 31 31", "op Multiply 36 31 31", "op Add 34 31 31", "op Integer 1000000007 36 0",
                "op Remainder 36 31 31", "op AddImm 32 1 0"]
    ops += [*after, "op SorterNext 0 @rd 0", "end:"]
    if out != "rows":
        ops += ["op ResultRow 31 2 0"]
    ops += ["op Halt 0 0 0"]
    return prog(ops, nmem, 2)

def insloop(n, mod=13, mul=7919, off=0, scale=1, text="t", big=0, cast=False, label="ins"):
    """Records (key, i, text) for i = n..1: key ((i*mul) % mod + off) * scale, as text if cast. big > 0 doubles
    the text that many times."""
    ops = [f"op Integer {n} 1 0", f"op4 String8 0 4 0 0 {text}"]
    for _ in range(big):
        ops += ["op Copy 4 10 0", "op Concat 10 4 4"]
    ops += [f"{label}:", f"op Integer {mul} 2 0", "op Multiply 1 2 5", f"op Integer {mod} 2 0",
            "op Remainder 2 5 6", f"op Integer {off} 2 0", "op Add 2 6 6", f"op4i64 Int64 0 2 0 {scale}",
            "op Multiply 2 6 6"]
    if cast:
        ops += ["op Cast 6 66 0"]
    ops += ["op SCopy 1 7 0", "op SCopy 4 8 0", "op MakeRecord 6 3 9", "op SorterInsert 0 9 0",
            "op AddImm 1 -1 0", f"op IfPos 1 @{label} 0"]
    return ops

def insvals(vals):
    """A record (value, k, "v") for each value: "i <int>", "s <text>" or "n" (NULL), k counting from 1."""
    ops = []
    for k, val in enumerate(vals, 1):
        t = val.split(" ", 1)
        if t[0] == "i":
            ops.append(f"op4i64 Int64 0 6 0 {t[1]}")
        elif t[0] == "s":
            ops.append(f"op4 String8 0 6 0 0 {t[1]}")
        else:
            ops.append("op Null 0 6 0")
        ops += [f"op Integer {k} 7 0", "op4 String8 0 8 0 0 v", "op MakeRecord 6 3 9", "op SorterInsert 0 9 0"]
    return ops

def sortrows(n):
    return v(*(["step", "regs 33 3"] * n + ["step", "vst", "end"]))

HASHED = v("step", "regs 31 2", "vst", "end")

case("a sorter of integer keys in memory: in order, ties in the order of insertion",
     made(), sortprog(insloop(40)), sortrows(40))
case("a sorter of integer keys sorted DESC, negative keys among them",
     made(), sortprog(insloop(30, off=-6), keys=keyspec(flags=[1, 0, 0])), sortrows(30))
case("integer keys of every size (serial types 1 to 6), both signs",
     made(), sortprog(insloop(24, mod=11, off=-5, scale=12345678901)), sortrows(24))
case("integer keys of every size (serial types 1 to 6), DESC",
     made(), sortprog(insloop(24, mod=11, off=-5, scale=1234567, ), keys=keyspec(flags=[1, 0, 0])), sortrows(24))
case("text keys of BINARY collation (the text comparator): \"10\" before \"9\", ties in insertion order",
     made(), sortprog(insloop(30, mod=17, cast=True)), sortrows(30))
case("text keys sorted DESC",
     made(), sortprog(insloop(20, mod=7, cast=True), keys=keyspec(flags=[1, 0, 0])), sortrows(20))
case("text keys of NOCASE collation (the record comparator)",
     made(), sortprog(insvals(["s banana", "s Apple", "s cherry", "s apple", "s Banana", "s APPLE", "s b"]),
                      keys=keyspec(colls=["NOCASE", "BINARY", "BINARY"])), sortrows(7))
case("keys of mixed types: NULL, integers, reals and text (the record comparator)",
     made(), sortprog(insvals(["s x", "i 5", "n", "i -3", "s a", "i 9223372036854775807", "n", "s 5", "i 0",
                               "i -9223372036854775808"])), sortrows(10))
case("integer keys then a text key: the type mask is dropped",
     made(), sortprog(insloop(6, mod=5) + insvals(["s m", "i 2"])), sortrows(8))
case("two key fields: ties on the first are ordered by the second (the comparator's tail)",
     made(), sortprog(insloop(24, mod=3), keys=keyspec(2, 1)), sortrows(24))
case("two key fields, text, the second DESC",
     made(), sortprog(insloop(18, mod=4, cast=True), keys=keyspec(2, 1, flags=[0, 1, 0])), sortrows(18))
case("thirteen columns: the type mask is not used",
     made(), sortprog(insloop(12, mod=5), keys=keyspec(1, 12)), sortrows(12))
case("an empty sorter: SorterSort jumps",
     made(), sortprog([]), v("step", "regs 31 2", "vst", "end"))
case("one record",
     made(), sortprog(insvals(["i 42"])), sortrows(1))
case("a sorter with the temporary store in memory: each record is allocated on its own",
     made(), v("tempstore 2"), sortprog(insloop(25, mod=9)), sortrows(25))
case("a stable sort of the first field (P3: CREATE INDEX)",
     made(), sortprog(insloop(20, mod=4), keys=keyspec(2, 1), p3=1), sortrows(20))
case("SorterCompare against the record in register 20 on its first P4 fields (1 when equal); a NULL in the "
     "sorter's key is less",
     made(),
     sortprog(insvals(["i 1", "i 2", "i 2", "n", "i 3"]), keys=keyspec(2, 1),
              pre=["op Integer 2 21 0", "op Integer 0 22 0", "op MakeRecord 21 2 20"],
              after=["op Integer 0 36 0", "op4int SorterCompare 0 @ne 20 1", "op Integer 1 36 0", "ne:"], width=4),
     v(*(["step", "regs 33 4"] * 5 + ["step", "vst", "end"])))
case("ResetSorter empties a sorter, which is then filled and read again",
     made(),
     prog(["op4key SorterOpen 0 3 0 " + keyspec(), *insloop(10, mod=4), "op ResetSorter 0 0 0",
           *insloop(5, mod=3, label="ins2"), "op OpenPseudo 1 30 3", "op SorterSort 0 @end 0", "rd:",
           "op SorterData 0 30 1", "op Column 1 0 33", "op Column 1 1 34", "op Column 1 2 35",
           "op ResultRow 33 3 0", "op SorterNext 0 @rd 0", "end:", "op ResetSorter 0 0 0", "op Halt 0 0 0"], 40, 2),
     sortrows(5))
case("a sorter read in part, then closed, and one left open when the program halts",
     made(),
     prog(["op4key SorterOpen 0 3 0 " + keyspec(), "op4key SorterOpen 2 3 0 " + keyspec(), *insloop(12, mod=5),
           "op Integer 3 1 0", "loop2:", "op SorterInsert 2 9 0", "op AddImm 1 -1 0", "op IfPos 1 @loop2 0",
           "op OpenPseudo 1 30 3", "op SorterSort 0 @end 0", "op SorterData 0 30 1", "op Column 1 0 33",
           "op ResultRow 33 1 0", "op SorterNext 0 @x 0", "x:", "op Close 0 0 0", "op SorterSort 2 @end 0",
           "op SorterData 2 30 1", "op Column 1 1 33", "op ResultRow 33 1 0", "end:", "op Halt 0 0 0"], 40, 3),
     v("step", "regs 33 1", "csr 0", "step", "regs 33 1", "csr 0", "step", "vst", "end"))

# Sorts that spill to temporary files
case("records of 4000 bytes: five PMAs merged as they are read",
     made(), sortprog(insloop(150, mod=1009, big=12), out="hash"), HASHED)
case("small records: three PMAs, records and their sizes across the buffers of the readers",
     made(), sortprog(insloop(6000, mod=100003, text="abcdefghij"), out="hash"), HASHED)
case("small records, ties across PMAs: the oldest PMA's first",
     made(), sortprog(insloop(6000, mod=7, text="abcdefghij"), out="hash"), HASHED)
case("text keys spilled: the text comparator over PMAs",
     made(), sortprog(insloop(5000, mod=100003, cast=True, text="abcdefghij"), out="hash"), HASHED)
case("a stable sort spilled (P3 1, two key fields)",
     made(), sortprog(insloop(5500, mod=5, text="abcdefghij"), keys=keyspec(2, 1), p3=1, out="hash"), HASHED)
case("records of 4000 bytes: more than 16 PMAs, merged by a tree of merges",
     made(), sortprog(insloop(560, mod=100003, big=12), out="hash"), HASHED)
case("a cache size of 400 pages: PMAs of 204800 bytes",
     made(), v("cachesize 400"), sortprog(insloop(160, mod=1009, big=12), out="hash"), HASHED)
case("a cache size of -300 (KiB): PMAs of 307200 bytes",
     made(), v("cachesize -300"), sortprog(insloop(160, mod=1009, big=12), out="hash"), HASHED)
case("1024-byte pages: PMAs of 256000 bytes",
     made(size=1024), sortprog(insloop(160, mod=1009, big=12), out="hash"), HASHED)
case("SorterCompare and ResetSorter on a sorter that spilled",
     made(),
     sortprog(insloop(100, mod=10, big=12), keys=keyspec(1, 2),
              pre=["op Integer 4 21 0", "op MakeRecord 21 1 20", "op Integer 0 38 0"],
              after=["op4int SorterCompare 0 @ne 20 1", "op AddImm 38 1 0", "ne:"], out="hash"),
     v("step", "regs 31 2", "regs 38 1", "vst", "end"))
case("a sorter that spilled, closed before it is read to the end",
     made(),
     prog(["op4key SorterOpen 0 3 0 " + keyspec(), *insloop(100, mod=1009, big=12), "op OpenPseudo 1 30 3",
           "op SorterSort 0 @end 0", "op SorterNext 0 @n 0", "n:", "op SorterData 0 30 1", "op Column 1 0 33",
           "op ResultRow 33 1 0", "op Close 0 0 0", "end:", "op Halt 0 0 0"], 40, 2),
     v("step", "regs 33 1", "step", "vst", "end"))

# Worker threads
case("two worker threads, in memory: the main thread sorts",
     made(), v("threads 2"), sortprog(insloop(30, mod=7)), sortrows(30))
case("two worker threads: PMAs written by the workers in turn, merged by a merger of the three sub-tasks",
     made(), v("threads 2"), sortprog(insloop(150, mod=1009, big=12), out="hash"), HASHED)
case("one worker thread with more than 16 PMAs: a tree of merges under the worker's",
     made(), v("threads 1"), sortprog(insloop(560, mod=100003, big=12), out="hash"), HASHED)
case("four worker threads, small records, ties across PMAs",
     made(), v("threads 4"), sortprog(insloop(9000, mod=7, text="abcdefghij"), out="hash"), HASHED)
case("worker threads with the temporary store in memory: none are used",
     made(), v("threads 2", "tempstore 2"), sortprog(insloop(30, mod=7)), sortrows(30))
case("worker threads and P3: the stable sort is not used",
     made(), v("threads 2"), sortprog(insloop(20, mod=4), keys=keyspec(2, 1), p3=1), sortrows(20))

# Failures of a sort that spills: the program is stepped once its records are in (the ResultRow after the
# inserts), and the VFS fails at one of its calls from there (the last PMA written, then the PMAs read).
def spillfail(threads, *fails):
    pre = [*made()] + (v(f"threads {threads}") if threads else [])
    ops = ["op4key SorterOpen 0 3 0 " + keyspec(), *insloop(100, mod=1009, big=12), "op Integer 0 31 0",
           "op Integer 0 32 0", "op ResultRow 31 2 0", "op OpenPseudo 1 30 3", "op SorterSort 0 @end 0", "rd:",
           "op SorterData 0 30 1", "op Column 1 0 33", "op Column 1 1 34", "op Integer 31 36 0",
           "op Multiply 36 31 31", "op Add 33 31 31", "op Multiply 36 31 31", "op Add 34 31 31",
           "op Integer 1000000007 36 0", "op Remainder 36 31 31", "op AddImm 32 1 0", "op SorterNext 0 @rd 0",
           "end:", "op ResultRow 31 2 0", "op Halt 0 0 0"]
    return [*pre, *prog(ops, 40, 2), *v("step"), *fails, *v("step", "regs 31 2", "vst", "end"), *DISARM]

for op, n in (("write", 1), ("write", 100), ("write", 250), ("read", 1), ("read", 2), ("read", 300),
              ("read", 900), ("open", 1)):
    case(f"a sort that spilled, the {n}th {op} of the VFS from the last PMA on failing",
         spillfail(0, f"fail {op} {n} 10 0"))
for op, n in (("write", 30), ("read", 1), ("read", 400), ("open", 1), ("open", 2)):
    case(f"a sort that spilled with two worker threads, the {n}th {op} of the VFS from the last PMA on failing",
         spillfail(2, f"fail {op} {n} 10 0"))
case("a sort that spilled, under heap limits",
     "sweepmem 4096 40960", [*made(), *prog(["op4key SorterOpen 0 3 0 " + keyspec(),
                                             *insloop(70, mod=1009, big=12), "op OpenPseudo 1 30 3",
                                             "op Integer 0 31 0", "op Integer 0 32 0", "op SorterSort 0 @end 0",
                                             "rd:", "op SorterData 0 30 1", "op Column 1 0 33", "op AddImm 32 1 0",
                                             "op Add 33 31 31", "op SorterNext 0 @rd 0", "end:",
                                             "op ResultRow 31 2 0", "op Halt 0 0 0"], 40, 2),
                            "---", *HASHED, *DISARM])
case("a sort in memory, under heap limits",
     "sweepmem 256 6144", [*made(), *sortprog(insloop(40, mod=7, big=3), out="hash"), "---", *HASHED, *DISARM])
case("a sort with two worker threads that spilled, under heap limits",
     "sweepmem 8192 40960", [*made(), *v("threads 2"), *sortprog(insloop(70, mod=1009, big=12), out="hash"), "---",
                             *HASHED, *DISARM])

# More sorter cases (after the failures, so that the numbers of the cases above stay)
case("a spilled sort of small records read a row at a time: the memory of the readers' key buffers between rows",
     made(), sortprog(insloop(3500, mod=100003, text="abcdefghij")), v(*(["step"] * 60 + ["regs 33 3", "end"])))
case("records of 65 KB, one per PMA: 18 PMAs merged by a tree whose mergers share the second temporary file",
     made(), sortprog(insloop(18, mod=1009, big=16), out="hash"), HASHED)
case("records of 8519 bytes, equal keys: the first PMA is 119297 bytes, so the second starts one byte into a page "
     "and its reader first reads the rest of that page",
     made(), sortprog(insloop(20, mod=1, text="abcdefghij" * 13 + "abc", big=6), out="hash"), HASHED)
case("8 worker threads, the most sqlite3_limit allows (the size of the sorter's allocation)",
     made(), v("threads 8"), sortprog(insloop(10, mod=4)), sortrows(10))

with OUT.open("w") as f:
    f.write("# Cases for \"kat btree\" (oracle/kat/kat.c, katBtreeCmd) over programs of the interpreter (its \"v\"\n"
            "# commands): one command per line, a blank line between cases. Written by oracle/kat/vbtree-cases.py:\n"
            "# change the cases there.\n")
    for i, (comment, lines) in enumerate(cases):
        f.write(f"\n# case {i}: {comment}\n" + "\n".join(lines) + "\n")
print(f"wrote {OUT.name}: {len(cases)} cases, {sum(len(l) for _, l in cases)} commands")
