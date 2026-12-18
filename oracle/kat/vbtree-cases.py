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

with OUT.open("w") as f:
    f.write("# Cases for \"kat btree\" (oracle/kat/kat.c, katBtreeCmd) over programs of the interpreter (its \"v\"\n"
            "# commands): one command per line, a blank line between cases. Written by oracle/kat/vbtree-cases.py:\n"
            "# change the cases there.\n")
    for i, (comment, lines) in enumerate(cases):
        f.write(f"\n# case {i}: {comment}\n" + "\n".join(lines) + "\n")
print(f"wrote {OUT.name}: {len(cases)} cases, {sum(len(l) for _, l in cases)} commands")
