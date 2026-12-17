#!/usr/bin/env python3
"""Writes the interpreter cases of oracle/kat/kat.c (its vdbe subcommand) between their two markers.

The cases step programs of the opcodes that need no b-tree. Many are tables (every comparison operator over
every pair of values, every shift distance), so they are written here and kept in kat.c as the C strings it
runs. After a change: python3 oracle/kat/vdbe-cases.py && oracle/kat/gen.sh
"""
import pathlib
KAT = pathlib.Path(__file__).resolve().parent / "kat.c"
BEGIN = ("    /* ---- the interpreter: sqlite3Step over programs of opcodes that need no b-tree ----\n"
         "    ** (written by oracle/kat/vdbe-cases.py: change the cases there) */\n")
END = "    /* ---- end of the interpreter cases ---- */\n"
cases = []   # (comment, lines)

# sqlite3VdbeCreate puts an OP_Init at address 0 of every program, so the instruction written as number N below
# is at address N+1: the jump operands are written as instruction numbers and moved here. 0 is "no address".
JUMP_P2 = set("Goto Gosub InitCoroutine Yield MustBeInt Once If IfNot IsNull NotNull Eq Ne Lt Le Gt Ge ElseEq IfPos "
              "IfNotZero DecrJumpZero FkIfZero Trace Program IsType IfNullRow SequenceTest RowSetRead RowSetTest "
              "Filter".split())
def shift(line):
    t = line.split(" ")
    if not t[0].startswith("op") or len(t) < 5: return line
    def up(i):
        if t[i].startswith("@"): t[i] = str(int(t[i][1:]) + 1)      # @N: instruction N, even when N is 0
        elif t[i] != "0": t[i] = str(int(t[i]) + 1)
    if t[1] in JUMP_P2: up(3)
    if t[1] == "InitCoroutine": up(4)
    if t[1] == "Jump": up(2); up(3); up(4)
    return " ".join(t)

def case(comment, lines):
    lines = [shift(l) for l in lines]
    text = "\n".join(lines)
    assert len(text) < 7900, (comment, len(text))
    for l in lines:
        assert len(l) < 990 and len(l.split()) <= 64, l
    cases.append((comment, lines))

def prog(ops, nmem, pre=(), setup=(), run=("step",), nvar=None):
    out = ["new"] + list(pre) + list(ops) + [f"set nMem {nmem}"]
    if nvar: out.append(f"set nVar {nvar}")
    out.append("ready")
    return out + list(setup) + list(run) + ["end"]

PI = "400921fb54442d18"
# -- constants and NULLs
case("constants: Integer, Int64, Real, Null over a range and with MEM_Cleared, SoftNull; then the halt",
     prog(["op Integer 7 1 0", "op4i64 Int64 0 2 0 -9223372036854775808", f"op4real Real 0 3 0 {PI}",
           "op Null 0 4 6", "op Null 1 7 0", "op Integer 5 8 0", "op SoftNull 8 0 0", "op BeginSubrtn 0 9 0",
           "op Null 1 10 12", "op Null 0 13 9", "op ResultRow 1 0 0", "op Integer 9 1 0", "op Halt 0 0 0"], 13,
          setup=["reg 4 s was\\20text", "reg 5 i 3", "reg 8 s soft", "reg 2 s overwritten", "vst", "dbst"],
          run=["step", "regs 1 13", "vst", "dbst", "counter 4", "counter 6", "step", "regs 1 13", "vst", "dbst",
               "counter 4", "step", "regs 1 3", "counter 4", "sreset", "vst", "dbst"]))
# -- strings and blobs
case("String8 becomes String; its P3 and P5 make a blob; Blob with and without P4; Variable",
     prog(["op4 String8 0 1 0 0 hello", "op4 String8 0 2 3 0 as blob", "chp5 5", "op4 String8 0 4 3 0 not blob",
           "chp5 6", "op4 String8 0 5 0 static ^", "op4 Blob 3 6 0 3 xyz", "op Blob 4 7 0", "op Blob 0 8 0",
           "op Variable 1 9 0", "op Variable 2 10 0", "op Variable 3 11 0", "op Variable 4 12 0",
           "op4 String 3 13 0 0 abcdef", "op ResultRow 1 0 0", "op Halt 0 0 0"], 13, nvar=4,
          setup=["reg 3 i 5", "bind 1 s bound text", "bind 2 i 9", "bind 4 z 5", "reg 9 s old", "dump"],
          run=["step", "regs 1 13", "dump", "sreset", "step", "regs 1 13", "sreset", "regs 1 2"]))
case("a String8, a Variable and a Concat past the length limit",
     prog(["op4 String8 0 1 0 0 hello", "op ResultRow 1 0 0", "op Halt 0 0 0"], 2,
          setup=["limitlen 4"], run=["step", "vst", "dbst", "dump", "sreset", "limitlen 5", "step", "regs 1 1", "dump"]))
case("a Variable past the length limit",
     prog(["op Variable 1 1 0", "op ResultRow 1 0 0", "op Halt 0 0 0"], 2, nvar=1,
          setup=["bind 1 s hello", "limitlen 4"], run=["step", "vst", "dbst", "sreset", "limitlen 5", "step", "regs 1 1"]))
case("a Concat past the length limit, with saved SQL: the code is returned",
     prog(["op Concat 1 2 3", "op ResultRow 1 0 0", "op Halt 0 0 0"], 3, pre=["setsql 129 8 select 1"],
          setup=["reg 1 s abc", "reg 2 s de", "limitlen 4"],
          run=["step", "vst", "dbst", "sreset", "dbst", "reg 1 s abc", "reg 2 s d", "step", "regs 1 3"]))
# -- UTF-16
for enc in (2, 3):
    case(f"String8 in a UTF-16 database (encoding {enc}): the instruction takes the converted text",
         prog(["op4 String8 0 1 0 0 h\\c3\\a9llo", "op4 String8 0 2 0 static w", "op Concat 2 1 3", "op Concat 4 3 3",
               "op4 String8 0 5 0 0 ^", "op4 Blob 2 6 0 2 xy", "op ResultRow 1 0 0", "op Halt 0 0 0"], 6,
              pre=[f"enc {enc}"], setup=["reg 4 i 12", "dump"],
              run=["step", "regs 1 6", "dump", "sreset", "reg 4 i 12", "step", "regs 1 6", "sreset"]))
case("a String8 too long for the limit once it is UTF-16",
     prog(["op4 String8 0 1 0 0 abc", "op ResultRow 1 0 0", "op Halt 0 0 0"], 2, pre=["enc 2"],
          setup=["limitlen 5"], run=["step", "vst", "dump", "sreset"]))
case("a String8 too long for the limit before it is converted to UTF-16",
     prog(["op4 String8 0 1 0 0 abc", "op ResultRow 1 0 0", "op Halt 0 0 0"], 2, pre=["enc 2"],
          setup=["limitlen 2"], run=["step", "vst", "dump", "sreset"]))
case("a String8 whose conversion to UTF-16 cannot be allocated",
     prog(["op4 String8 0 1 0 0 abcdefgh", "op ResultRow 1 0 0", "op Halt 0 0 0"], 2, pre=["enc 2"],
          setup=["heaplimit 1"], run=["step", "heaplimit 0", "vst", "dbst", "counter 4", "dump", "sreset", "dbst", "step",
                                     "regs 1 1", "dump", "counter 4"]))
# -- copies
case("Move, Copy, SCopy and IntCopy: what is copied, what is shared and what is left behind",
     prog(["op SCopy 1 3 0", "op Move 3 4 1", "op Copy 1 5 0", "op Copy 1 6 2", "op Move 6 10 3", "op SCopy 2 13 0",
           "op IntCopy 2 14 0", "op Copy 15 16 1", "chp5 2", "op Copy 15 18 0", "op SCopy 20 21 0", "op Copy 21 22 0",
           "op ResultRow 1 0 0", "op Halt 0 0 0"], 22,
          setup=["reg 1 s some text", "reg 2 i 42", "reg 7 x \\00\\01", "reg 8 n", "reg 14 s was text",
                 "reg 15 s sub", "regsub 15 74", "reg 17 r 3ff8000000000000", "reg 20 z 4"],
          run=["step", "regs 1 22"]))
# -- concat
case("Concat: text, numbers made text, NULL, blobs, zero blobs, and in place",
     prog(["op Concat 1 2 10", "op Concat 3 1 11", "op Concat 1 4 12", "op Concat 5 1 13", "op Concat 1 6 14",
           "op Concat 6 6 15", "op Concat 7 1 16", "op Concat 1 8 8", "op Concat 9 9 17", "op Concat 3 4 18",
           "op Concat 1 19 19", "op ResultRow 1 0 0", "op Halt 0 0 0"], 19,
          setup=["reg 1 s abc", "reg 2 s de", "reg 3 i -7", "reg 4 r 4004000000000000", "reg 5 n", "reg 6 x \\00\\ff",
                 "reg 7 z 3", "reg 8 s in place", "reg 9 s ^", "reg 19 i 5"],
          run=["step", "regs 1 19"]))
# -- arithmetic
big, small = "9223372036854775807", "-9223372036854775808"
arith_setup = ["reg 1 i 7", "reg 2 i 3", f"reg 3 i {big}", f"reg 4 i {small}", "reg 5 i -1", "reg 6 i 0", "reg 7 s 12",
               "reg 8 s 3.5", "reg 9 n", "reg 10 r 4004000000000000", "reg 11 s abc", "reg 12 r 7ff0000000000000",
               "reg 13 r 0000000000000000", "reg 14 s 9223372036854775808", "reg 15 b 42", "reg 16 z 3",
               "reg 17 s 1e3", "reg 18 s \\2012\\20", "reg 19 i -7"]
ar = [("Add",1,2),("Subtract",1,2),("Multiply",1,2),("Divide",2,1),("Remainder",2,1),("Add",3,1),("Subtract",1,4),
      ("Multiply",3,3),("Divide",5,4),("Remainder",5,4),("Divide",6,1),("Remainder",6,1),("Add",7,8),("Add",7,1),
      ("Add",9,1),("Add",1,9),("Add",10,1),("Divide",10,1),("Remainder",10,1),("Add",11,1),("Subtract",12,12),
      ("Divide",13,1),("Remainder",13,10),("Remainder",5,10),("Multiply",10,10),("Add",6,14),("Add",6,15),
      ("Add",6,16),("Add",6,17),("Add",6,18),("Subtract",3,4),("Multiply",4,5),("Remainder",2,19),("Divide",2,19),
      ("Subtract",10,7),("Multiply",8,8),("Divide",8,7),("Remainder",8,1),("Add",5,4),("Add",3,5),("Subtract",5,3),
      ("Subtract",4,6),("Multiply",2,4),("Multiply",6,3),("Remainder",6,10),("Divide",12,1),("Multiply",12,6),
      ("Add",9,9),("Remainder",1,11),("Divide",1,11),("Divide",5,1),("Divide",2,4),("Remainder",5,1),
      ("Remainder",2,4),("Divide",5,5),("Remainder",4,4)]
ops = [f"op {o} {a} {b} {20+i}" for i, (o, a, b) in enumerate(ar)]
case("arithmetic: integers, overflow into reals, division by zero, text and blobs as numbers, NULL and NaN",
     prog(ops + ["op Add 1 1 1", "op ResultRow 1 0 0", "op Halt 0 0 0"], 20 + len(ar), setup=arith_setup,
          run=["step", f"regs 1 {19 + len(ar) + 1}"]))
# -- bits
bit_setup = ["reg 1 i 12", "reg 2 i 10", "reg 3 i -8", "reg 4 n", "reg 5 i 0", "reg 6 i 1", "reg 7 i 63", "reg 8 i 64",
             "reg 9 i 65", "reg 10 i -1", "reg 11 i -63", "reg 12 i -64", "reg 13 i -65", f"reg 14 i {small}",
             f"reg 15 i {big}", "reg 16 s 6", "reg 17 r 4004000000000000", "reg 18 i 4", "reg 19 i -4"]
bt = [("BitAnd",1,2),("BitOr",1,2),("BitAnd",3,1),("BitOr",3,1),("BitAnd",4,1),("BitOr",1,4),("ShiftLeft",4,1),
      ("ShiftRight",1,4),("BitAnd",16,17),("BitOr",16,17)]
for amt in (5,6,7,8,9,10,11,12,13,14,15,18,19):
    for val in (1, 3, 15, 14):
        bt.append(("ShiftLeft", amt, val)); bt.append(("ShiftRight", amt, val))
ops = [f"op {o} {a} {b} {20+i}" for i, (o, a, b) in enumerate(bt)]
case("BitAnd, BitOr, ShiftLeft and ShiftRight: every shift distance and sign",
     prog(ops + ["op ResultRow 1 0 0", "op Halt 0 0 0"], 20 + len(bt), setup=bit_setup,
          run=["step", f"regs 20 {len(bt)}"]))
# -- AddImm, MustBeInt, RealAffinity, Cast, CollSeq, no-ops
case("AddImm, RealAffinity, CollSeq, MustBeInt that passes or jumps, and the opcodes that do nothing",
     prog(["op AddImm 1 5 0", "op AddImm 2 -3 0", "op AddImm 3 1 0", "op AddImm 4 0 0", "op AddImm 5 2 0",
           "op RealAffinity 6 0 0", "op RealAffinity 7 0 0", "op RealAffinity 8 0 0", "op CollSeq 9 0 0",
           "op CollSeq 0 0 0", "op MustBeInt 10 13 0", "op MustBeInt 11 13 0", "op Integer 1 20 0",
           "op MustBeInt 12 15 0", "op Integer 1 21 0", "op MustBeInt 13 17 0", "op Integer 1 22 0",
           "op MustBeInt 14 19 0", "op Integer 1 23 0", "op Noop 0 0 0", "op Explain 0 0 0", "op Abortable 0 0 0",
           "op ReleaseReg 1 3 0", "op MustBeInt 15 25 0", "op Integer 1 24 0", "op ResultRow 1 0 0", "op Halt 0 0 0"], 24,
          setup=["reg 1 i 7", "reg 2 s 10", "reg 3 i 9223372036854775807", "reg 4 r 400c000000000000", "reg 5 n",
                 "reg 6 i 4", "reg 7 s 4", "reg 8 r 3ff8000000000000", "reg 9 s x", "reg 10 i 3", "reg 11 s 12",
                 "reg 12 s 1.5", "reg 13 r 4008000000000000", "reg 14 n", "reg 15 s 7\\20"],
          run=["step", "regs 1 24"]))
for v in ("s 1.5", "n", "x \\01"):
    case(f"MustBeInt without a jump address fails with a mismatch ({v.split()[0]})",
         prog(["op Integer 3 2 0", "op MustBeInt 1 0 0", "op ResultRow 1 0 0", "op Halt 0 0 0"], 2,
              setup=[f"reg 1 {v}"], run=["step", "vst", "dbst", "regs 1 2", "sreset", "dbst"]))
vals = ["s 12abc", "s 3.0", "i -5", "r 4004000000000000", "x \\31\\32", "n", "z 2", "s 9223372036854775808", "s ^"]
ops, setup = [], []
r = 1
for aff in range(0x41, 0x46):
    for v in vals:
        ops.append(f"op Cast {r} {aff} 0"); setup.append(f"reg {r} {v}"); r += 1
case("Cast to BLOB, TEXT, NUMERIC, INTEGER and REAL",
     prog(ops + ["op ResultRow 1 0 0", "op Halt 0 0 0"], r, setup=setup, run=["step", f"regs 1 {r-1}"]))
case("Cast to TEXT in a UTF-16 database",
     prog(["op Cast 1 66 0", "op Cast 2 66 0", "op Cast 3 65 0", "op ResultRow 1 0 0", "op Halt 0 0 0"], 3,
          pre=["enc 2"], setup=["reg 1 i 12", "reg 2 x \\41\\00\\42", "reg 3 s ab"], run=["step", "regs 1 3"]))

# -- comparisons
CMP_SETUP = ["reg 1 i 5", "reg 2 i 7", "reg 3 i 5", "reg 4 n", "reg 6 s 5", "reg 7 s abc", "reg 8 s ABC",
             "reg 9 r 4014000000000000", "reg 10 r 4016000000000000", "reg 11 b abc", "reg 12 s 5.0", "reg 13 s abd",
             "reg 14 s \\207", "reg 15 i 9007199254740993", "reg 16 r 4340000000000000", "reg 17 s 7x"]
NREG = 17
def cmp_case(comment, items):
    """items: (op, p1, p3, p5, coll). Register NREG+1+2k is set when the jump is not taken, NREG+2+2k when the
    comparison did not leave 'equal' for OP_ElseEq."""
    ops = ["op Null 1 5 0"]
    for k, (o, a, b, p5, coll) in enumerate(items):
        at = 1 + 4 * k
        m = NREG + 1 + 2 * k
        if coll: ops.append(f"op4coll {o} {a} {at+2} {b} {coll}")
        else: ops.append(f"op {o} {a} {at+2} {b}")
        if p5: ops.append(f"chp5 {p5}")
        ops += [f"op Integer 1 {m} 0", f"op ElseEq 0 {at+4} 0", f"op Integer 1 {m+1} 0"]
    n = NREG + 2 * len(items)
    case(comment, prog(ops + ["op ResultRow 1 0 0", "op Halt 0 0 0"], n, setup=CMP_SETUP,
                       run=["step", f"regs 1 {n}"]))
SIX = ("Eq", "Ne", "Lt", "Le", "Gt", "Ge")
cmp_case("comparisons of integers: the six operators over less, equal and greater",
         [(o, a, b, 0, None) for (a, b) in ((1, 2), (2, 1), (1, 3), (1, 1)) for o in SIX])
cmp_case("comparisons with NULL: SQLITE_NULLEQ, a NULL that is MEM_Cleared, SQLITE_JUMPIFNULL",
         [(o, a, b, 0x80, None) for (a, b) in ((4, 1), (1, 4), (4, 4), (5, 4), (4, 5), (5, 5)) for o in ("Eq", "Ne")]
         + [(o, a, b, p5, None) for (a, b) in ((4, 1), (1, 4), (4, 4)) for (o, p5) in
            (("Lt", 0x10), ("Lt", 0), ("Eq", 0), ("Ne", 0x10), ("Ge", 0x53), ("Gt", 0x43))])
cmp_case("comparisons with numeric affinity: text that is a number is compared as one",
         [(o, a, b, 0x43, None) for (a, b) in ((6, 2), (2, 6), (6, 1), (1, 6), (6, 9), (12, 1), (7, 1), (1, 7),
                                               (14, 2), (17, 2), (6, 12)) for o in ("Eq", "Lt")])
cmp_case("comparisons with numeric affinity, greater; integer and real affinity",
         [("Gt", a, b, 0x43, None) for (a, b) in ((6, 2), (2, 6), (6, 1), (1, 6), (6, 9), (12, 1), (7, 1), (1, 7))]
         + [(o, a, b, p5, None) for (a, b) in ((6, 1), (12, 9), (1, 12)) for p5 in (0x44, 0x45) for o in ("Eq", "Lt")])
cmp_case("comparisons with text affinity: numbers are compared as text",
         [(o, a, b, 0x42, None) for (a, b) in ((6, 1), (1, 6), (6, 7), (9, 12), (12, 9), (7, 2), (10, 6), (1, 2),
                                               (11, 1), (1, 11)) for o in ("Eq", "Lt", "Gt")])
cmp_case("comparisons without affinity: the classes of values, reals and integers, blobs",
         [(o, a, b, p5, None) for (a, b) in ((6, 1), (1, 6), (9, 1), (1, 9), (10, 1), (1, 10), (11, 7), (7, 11),
                                             (15, 16), (16, 15)) for p5 in (0x41, 0) for o in ("Eq", "Lt")][:44])
cmp_case("comparisons of text with a collation, and of a register with itself",
         [(o, a, b, p5, coll) for (a, b) in ((7, 8), (8, 7), (7, 13), (7, 7)) for coll in (None, "NOCASE", "BINARY")
          for (o, p5) in (("Eq", 0x42), ("Lt", 0x42), ("Gt", 0x41))]
         + [(o, a, a, 0x43, None) for a in (1, 6, 4) for o in ("Eq", "Ne", "Le")])
for enc in (2, 3):
    case(f"comparison with text affinity in a UTF-16 database (encoding {enc}): the number becomes UTF-16 text",
         prog(["op Eq 1 3 2", "chp5 66", "op Integer 1 3 0", "op Lt 2 5 1", "chp5 66", "op Integer 1 4 0",
               "op ResultRow 1 0 0", "op Halt 0 0 0"], 4, pre=[f"enc {enc}"],
              setup=["reg 1 i 5", "reg 2 s 5"], run=["step", "regs 1 4"]))

# -- what a comparison leaves for OP_Jump: less, equal or greater
def cmp_jump_case(comment, items):
    """items: (op, p1, p3, p5). OP_Jump after each comparison sets register 30+k to 1 (less), 2 (equal) or 3."""
    ops = []
    for k, (o, a, b, p5) in enumerate(items):
        at = 8 * k
        ops.append(f"op {o} {a} {at+1} {b}")
        if p5: ops.append(f"chp5 {p5}")
        # the address for "less" is the farthest: no jump is one to the next instruction for every outcome
        ops += [f"op Jump {at+6} {at+4} {at+2}", f"op Integer 3 {30+k} 0", f"op Goto 0 {at+8} 0",
                f"op Integer 2 {30+k} 0", f"op Goto 0 {at+8} 0", f"op Integer 1 {30+k} 0", "op Noop 0 0 0"]
    case(comment, prog(ops + ["op ResultRow 1 0 0", "op Halt 0 0 0"], 30 + len(items), setup=CMP_SETUP,
                       run=["step", f"regs 30 {len(items)}"]))
cmp_jump_case("a comparison leaves less, equal or greater for OP_Jump: integers, NULLs with SQLITE_NULLEQ, text",
              [("Eq", 1, 2, 0), ("Eq", 2, 1, 0), ("Ne", 1, 3, 0), ("Eq", 4, 1, 0x80), ("Eq", 1, 4, 0x80),
               ("Ne", 4, 4, 0x80), ("Lt", 7, 13, 0), ("Gt", 13, 7, 0), ("Le", 7, 7, 0), ("Lt", 9, 10, 0),
               ("Ge", 10, 9, 0), ("Eq", 9, 1, 0), ("Eq", 6, 1, 0x43), ("Lt", 2, 6, 0x43), ("Eq", 11, 7, 0)])

# -- Compare, Permutation, Jump
def compare_case(comment, key, n, pairs, permute=None):
    """Each pair of rows (registers a.. and b..) is compared, and OP_Jump sets register 30+k to 1, 2 or 3."""
    ops = []
    for k, (a, b) in enumerate(pairs):
        at = sum(1 for o in ops if o.startswith("op"))
        if permute:
            ops.append("op4arr Permutation 0 0 0 " + " ".join(str(x) for x in [len(permute)] + permute))
            at += 1
        ops.append(f"op4key Compare {a} {b} {n} {key}")
        if permute: ops.append("chp5 1")
        ops += [f"op Jump {at+2} {at+4} {at+6}", f"op Integer 1 {30+k} 0", f"op Goto 0 {at+8} 0",
                f"op Integer 2 {30+k} 0", f"op Goto 0 {at+8} 0", f"op Integer 3 {30+k} 0", "op Noop 0 0 0"]
    case(comment, prog(ops + ["op ResultRow 1 0 0", "op Halt 0 0 0"], 30 + len(pairs),
                       setup=["reg 1 i 1", "reg 2 s b", "reg 3 n", "reg 4 i 1", "reg 5 s B", "reg 6 n",
                              "reg 7 i 2", "reg 8 s a", "reg 9 i 0", "reg 10 i 1", "reg 11 s b", "reg 12 i 9",
                              "reg 13 n", "reg 14 s b", "reg 15 n"],
                       run=["step", f"regs 30 {len(pairs)}"]))
PAIRS = [(1, 4), (4, 1), (1, 7), (7, 1), (1, 10), (10, 1), (4, 7), (1, 1), (1, 13), (13, 1), (10, 13)]
compare_case("Compare and Jump: rows compared in order, binary", "3 0 0:~ 0:~ 0:~", 3, PAIRS)
compare_case("Compare with a collation and descending columns", "3 0 1:~ 0:NOCASE 1:~", 3, PAIRS)
compare_case("Compare with NULLs last (KEYINFO_ORDER_BIGNULL), ascending and descending", "3 0 2:~ 0:BINARY 3:~", 3, PAIRS)
compare_case("Compare under a Permutation: the registers are permuted, the key columns are not", "3 0 0:NOCASE 1:~ 0:~",
             3, PAIRS, permute=[1, 2, 0])
compare_case("Compare of fewer columns than the key has", "3 0 0:~ 1:~ 0:~", 2, PAIRS[:6])

# -- logic
tv = ["i 0", "i 1", "n", "i -3", "s 0.0", "s abc", "r 3fb999999999999a", "s 1e0", "x \\31", "r 0000000000000000"]
setup = [f"reg {i+1} {v}" for i, v in enumerate(tv)]
ops, r = [], 20
for a in range(1, 4):
    for b in range(1, 4):
        ops += [f"op And {a} {b} {r}", f"op Or {a} {b} {r+1}"]; r += 2
for a in range(4, 11):
    ops += [f"op And {a} 2 {r}", f"op Or 1 {a} {r+1}"]; r += 2
for a in range(1, 11):
    ops += [f"op Not {a} {r} 0", f"op BitNot {a} {r+1} 0"]; r += 2
for a in (1, 2, 3, 6, 7):
    for (p3, p4) in ((0, 0), (1, 1), (0, 1), (1, 0)):
        ops.append(f"op4int IsTrue {a} {r} {p3} {p4}"); r += 1
case("And, Or, Not, BitNot and IsTrue: three-valued logic over every kind of value",
     prog(ops + ["op Not 1 1 0", "op BitNot 2 2 0", "op ResultRow 1 0 0", "op Halt 0 0 0"], r, setup=setup,
          run=["step", f"regs 1 2", f"regs 20 {r-20}"]))

# -- conditional jumps
ops, r = [], 20
for o, extra in (("If", (0, 1)), ("IfNot", (0, 1)), ("IsNull", (0,)), ("NotNull", (0,))):
    for a in (1, 2, 3, 5, 6, 7):
        for p3 in extra:
            at = len(ops)
            ops += [f"op {o} {a} {at+2} {p3}", f"op Integer 1 {r} 0"]; r += 1
for (a, b) in ((1, 2), (1, 3), (3, 1), (3, 3)):
    ops.append(f"op ZeroOrNull {a} {r} {b}"); r += 1
case("If, IfNot, IsNull, NotNull and ZeroOrNull",
     prog(ops + ["op ResultRow 1 0 0", "op Halt 0 0 0"], r, setup=setup, run=["step", f"regs 20 {r-20}"]))

# -- counters and loops
case("a loop: DecrJumpZero, IfPos, IfNotZero, AddImm and Goto",
     prog(["op Integer 3 1 0", "op Integer 0 2 0", "op AddImm 2 10 0", "op DecrJumpZero 1 5 0", "op Goto 0 2 0",
           "op Integer 5 3 0", "op AddImm 4 1 0", "op IfPos 3 6 2", "op Integer 2 5 0", "op AddImm 6 1 0",
           "op IfNotZero 5 9 0", "op Integer -2 7 0", "op AddImm 8 1 0", "op IfNotZero 7 16 0", "op Integer 1 9 0",
           "op Noop 0 0 0", "op DecrJumpZero 10 19 0", "op DecrJumpZero 11 19 0", "op Integer 1 12 0",
           "op IfPos 13 21 1", "op Integer 1 14 0", "op IfNotZero 15 23 0", "op Integer 1 16 0", "op ResultRow 1 0 0",
           "op Halt 0 0 0"], 16,
          setup=["reg 4 i 0", "reg 6 i 0", "reg 8 i 0", "reg 10 i -9223372036854775808", "reg 11 i 1", "reg 13 i 0",
                 "reg 15 i 0"],
          run=["step", "regs 1 16", "counter 4"]))
lim = [(10, 5), (10, 0), (10, -3), (0, 5), (-1, 5), (9223372036854775807, 1), (9223372036854775807, 0), (1, 1)]
setup, ops = [], []
for k, (l, o) in enumerate(lim):
    setup += [f"reg {1+3*k} i {l}", f"reg {3+3*k} i {o}"]
    ops.append(f"op OffsetLimit {1+3*k} {2+3*k} {3+3*k}")
case("OffsetLimit, and MemMax in the main program",
     prog(ops + ["op MemMax 1 4 0", "op MemMax 4 1 0", "op MemMax 25 26 0", "op ResultRow 1 0 0", "op Halt 0 0 0"], 26,
          setup=setup + ["reg 25 s 7", "reg 26 r 4022000000000000", "reg 2 s old"], run=["step", "regs 1 26"]))

# -- subroutines and co-routines
case("a subroutine entered in line (BeginSubrtn, a Return with P3 that falls through) and then by Gosub",
     prog(["op Integer 0 2 0", "op BeginSubrtn 0 3 0", "op AddImm 2 100 0", "op Return 3 0 1", "op IfPos 4 6 1",
           "op Goto 0 7 0", "op Gosub 3 2 0", "op Return 5 0 0", "op Return 5 0 1", "op ResultRow 1 0 0",
           "op Halt 0 0 0"], 5, setup=["reg 4 i 1", "reg 5 s not an address"], run=["step", "regs 1 5", "vst"]))
case("a subroutine: Gosub jumps to its P2 and Return comes back to the instruction after the Gosub",
     prog(["op Integer 0 2 0", "op Gosub 1 5 0", "op Gosub 1 5 0", "op ResultRow 1 0 0", "op Halt 0 0 0",
           "op AddImm 2 1 0", "op Return 1 0 0"], 2, run=["step", "regs 1 2", "vst", "step", "vst"]))
case("a co-routine: InitCoroutine, Yield back and forth, EndCoroutine",
     prog(["op InitCoroutine 1 7 1", "op Integer 10 2 0", "op Yield 1 0 0", "op Integer 20 2 0", "op Yield 1 0 0",
           "op EndCoroutine 1 0 0", "op Noop 0 0 0", "op Integer 0 3 0", "op Yield 1 12 0", "op AddImm 3 1 0",
           "op ResultRow 1 3 0", "op Goto 0 8 0", "op InitCoroutine 4 0 1", "op ResultRow 1 3 0", "op Yield 1 15 0",
           "op Halt 0 0 0"], 4, pre=["numcols 3"],
          run=["step", "step", "step", "regs 1 4", "step", "step", "vst", "counter 4"]))

# -- Init, Trace, Once
case("Init jumps and counts runs; Once runs once in each run; Trace",
     prog(["op AddImm 1 1 0", "op Once 0 3 0", "op AddImm 2 1 0", "op IfPos 3 @0 1", "op Goto 0 7 0",
           "op Integer 2 3 0", "op Goto 0 @0 0", "op Trace 0 9 0", "op Integer 1 4 0", "op Trace 2147483647 11 0",
           "op Integer 1 5 0", "op Once 1 13 0", "op Integer 1 6 0", "op ResultRow 1 0 0", "op Halt 0 0 0"], 6,
          pre=["chp2 0 6"], setup=["dump"],
          run=["step", "regs 1 6", "dump", "counter 6", "sreset", "step", "regs 1 6", "dump", "counter 6",
               "counter 4"]))
for init in (2147483646, 2147483645):
    case(f"an Init whose counter reached the threshold clears every Once and starts again (P1 {init})",
         prog(["op Once 5 2 0", "op Integer 1 1 0", "op Once 2147483646 4 0", "op Integer 1 2 0",
               "op Once 0 6 0", "op Integer 1 3 0", "op Once 1 8 0", "op Integer 1 4 0", "op ResultRow 1 0 0",
               "op Halt 0 0 0"], 4,
              pre=[f"chp1 0 {init}"], setup=["dump"],
              run=["step", "regs 1 4", "dump", "sreset", "step", "regs 1 4", "dump", "counter 6"]))

# -- Halt
for p5, txt in ((0, "0 a message"), (0, None), (1, "0 t1.a"), (2, "static t1.a, t1.b"), (3, "0 positive"), (4, None),
                (2, None)):
    ops = [f"op Halt 19 2 0" if txt is None else f"op4 Halt 19 2 0 {txt}"]
    if p5: ops.append(f"chp5 {p5}")
    case(f"Halt with an error code, P5 {p5}, " + ("no message" if txt is None else "a message"),
         prog(["op Integer 1 1 0"] + ops + ["op Halt 0 0 0"], 1, run=["step", "vst", "dbst", "sreset", "vst", "dbst"]))
case("Halt with an error in a statement with saved SQL: the code is returned, and sqlite3_finalize returns it",
     ["new", "setsql 129 8 select 1", "op4 Halt 1811 1 0 0 from halt", "set nMem 1", "ready", "step", "vst", "dbst",
      "step", "vst", "end 1"])
case("HaltIfNull: a NULL halts as Halt does, anything else goes on",
     prog(["op4 HaltIfNull 19 2 1 0 t1.a", "chp5 1", "op Integer 1 3 0", "op4 HaltIfNull 1299 3 2 0 t1.b", "chp5 1",
           "op Integer 1 4 0", "op Halt 0 0 0"], 4, setup=["reg 1 i 0", "reg 2 n"],
          run=["step", "vst", "dbst", "regs 1 4", "sreset"]))
case("sqlite3_reset and sqlite3_finalize of a statement that has a row",
     ["new", "numcols 2", "op Integer 4 1 0", "op4 String8 0 2 0 0 row", "op ResultRow 1 2 0", "op Goto 0 2 0",
      "set nMem 2", "ready", "step", "vst", "dbst", "step", "sreset", "vst", "dbst", "step", "end 1"])
case("sqlite3_step of an EXPLAIN lists the program",
     ["new", "set explain 1", "op Integer 4 1 0", "op Halt 0 0 0", "ready", "step", "step", "step", "vst",
      "end"])

# -- AutoCommit
for hooks in (0, 1):
    for ac, p1, p2, extra in ((1, 0, 0, ()), (1, 1, 0, ()), (1, 1, 1, ()), (0, 0, 0, ()), (0, 1, 0, ()), (0, 1, 1, ()),
                              (0, 1, 0, ("dbset nVdbeWrite 1",)), (0, 1, 0, ("dbset nDeferredCons 2",)),
                              (0, 1, 0, ("dbset nDeferredImmCons 1",)), (0, 1, 1, ("dbset nDeferredCons 2",)),
                              (0, 1, 0, ("savepoint 2",))):
        if hooks and (ac == 1 or extra and "Write" in extra[0]): continue
        case(f"AutoCommit {p1} {p2} with autoCommit {ac}" + (", hooks" if hooks else "") + ("".join(", " + e for e in extra)),
             prog([f"op AutoCommit {p1} {p2} 0", "op Integer 1 1 0", "op ResultRow 1 0 0", "op Halt 0 0 0"], 1,
                  setup=([f"hooks 1"] if hooks else []) + [f"dbset autoCommit {ac}"] + list(extra) + ["dbst"],
                  run=["step", "vst", "dbst", "step", "vst", "dbst", "dbset nVdbeWrite 0", "sreset", "vst", "dbst",
                       "hooks 0"]))

# -- foreign key counters
case("FkCounter and FkIfZero: the statement's counter and the connection's",
     prog(["op FkIfZero 0 2 0", "op Integer 1 1 0", "op FkIfZero 1 4 0", "op Integer 1 2 0", "op FkCounter 0 2 0",
           "op FkCounter 1 3 0", "op FkIfZero 0 8 0", "op Integer 1 3 0", "op FkIfZero 1 10 0", "op Integer 1 4 0",
           "op FkCounter 0 -2 0", "op FkCounter 1 -3 0", "op FkIfZero 0 14 0", "op Integer 1 5 0", "op FkIfZero 1 16 0",
           "op Integer 1 6 0", "op ResultRow 1 0 0", "op FkCounter 0 1 0", "op ResultRow 1 0 0", "op FkCheck 0 0 0",
           "op Halt 0 0 0"], 6,
          run=["step", "regs 1 6", "dbst", "step", "dbst", "step", "vst", "dbst", "sreset", "dbst"]))
for p1, n in ((0, 2), (1, 3)):
    case(f"FkIfZero when only the {'connection' if p1 else 'statement'}'s counter is not zero",
         prog([f"op FkCounter {p1} {n} 0", "op FkIfZero 0 3 0", "op Integer 1 1 0", "op FkIfZero 1 5 0",
               "op Integer 1 2 0", "op ResultRow 1 0 0", f"op FkCounter {p1} -{n} 0", "op Halt 0 0 0"], 2,
              setup=["dbset autoCommit 0"], run=["step", "regs 1 2", "dbst", "step", "vst", "dbst"]))
case("FkCounter with deferred foreign keys (SQLITE_DeferFKs), and FkIfZero seeing them",
     prog(["op FkCounter 0 2 0", "op FkCounter 1 3 0", "op FkIfZero 0 4 0", "op Integer 1 1 0", "op FkIfZero 1 6 0",
           "op Integer 1 2 0", "op ResultRow 1 0 0", "op FkCheck 0 0 0", "op FkCounter 0 -5 0", "op FkCheck 0 0 0",
           "op ResultRow 1 0 0", "op Halt 0 0 0"], 2,
          setup=["dbset autoCommit 0", "dbset deferFKs 1"],
          run=["step", "regs 1 2", "dbst", "step", "dbst", "vst", "step", "vst", "dbst"]))
case("FkCheck that passes; ResetCount",
     prog(["op FkCheck 0 0 0", "op ResetCount 0 0 0", "op ResultRow 1 0 0", "op Halt 0 0 0"], 1,
          setup=["start", "vset nChange 7", "dbst"], run=["step", "vst", "dbst", "step", "vst", "dbst"]))

# -- Expire
case("Expire: this statement, or every statement; a step of an expired statement fails with SQLITE_SCHEMA",
     prog(["op Expire 1 1 0", "op ResultRow 1 0 0", "op Expire 1 0 0", "op ResultRow 1 0 0", "op Expire 0 1 0",
           "op ResultRow 1 0 0", "op Expire 0 0 0", "op ResultRow 1 0 0", "op Halt 0 0 0"], 1,
          run=["step", "expired", "step", "expired", "step", "expired", "step", "expired", "step", "vst", "step", "vst",
               "dbst", "expired"]))
for p1, p2 in ((1, 0), (1, 1), (0, 0), (0, 1)):
    case(f"Expire {p1} {p2} with a second statement on the connection",
         ["new", "other", f"op Expire {p1} {p2} 0", "op ResultRow 1 0 0", "op Halt 0 0 0", "set nMem 1", "ready",
          "other st", "step", "expired", "other st", "other end", "end"])
case("a step of an expired statement with saved SQL returns SQLITE_SCHEMA",
     ["new", "setsql 129 8 select 1", "op Expire 0 0 0", "op ResultRow 1 0 0", "op Halt 0 0 0", "set nMem 1", "ready",
      "step", "expired", "step", "vst", "dbst", "step", "vst", "dbst", "end 1"])

# -- type checks and records
TC = ["reg 1 i 5", "reg 2 r 3ff8000000000000", "reg 3 s text", "reg 4 x \\00\\01", "reg 5 s any", "reg 6 i 9", "reg 7 i 6"]
case("TypeCheck of a row of a STRICT table that fits, with conversions",
     prog(["op4tab TypeCheck 1 7 0 t3", "op4tab TypeCheck 11 7 1 t3", "op4tab TypeCheck 21 7 0 t3",
           "op ResultRow 1 0 0", "op Halt 0 0 0"], 28,
          setup=TC + ["reg 11 s 5", "reg 12 i 7", "reg 13 i 12", "reg 14 x \\41", "reg 15 r 4004000000000000",
                      "reg 16 s 44", "reg 17 s not checked", "reg 21 r 4014000000000000", "reg 22 i 281474976710656",
                      "reg 23 r 3ff8000000000000", "reg 24 z 3", "reg 25 n", "reg 26 r 4022000000000000", "reg 27 n",
                      "reg 28 s after"],
          run=["step", "regs 1 28"]))
for k, v in ((1, "s five"), (1, "r 3ff8000000000000"), (2, "s x"), (2, "x \\31"), (3, "x \\41"), (4, "s text"),
             (4, "i 1"), (6, "r 3ff8000000000000"), (7, "s gen"), (1, "x \\35")):
    case(f"TypeCheck: column {k} cannot hold the value ({v.split()[0]})",
         prog(["op4tab TypeCheck 1 7 0 t3", "op ResultRow 1 0 0", "op Halt 0 0 0"], 7,
              setup=TC + [f"reg {k} {v}"], run=["step", "vst", "dbst", "sreset", "dbst"]))
case("TypeCheck that fails, with saved SQL: the constraint code is returned",
     prog(["op4tab TypeCheck 1 7 1 t3", "op ResultRow 1 0 0", "op Halt 0 0 0"], 7, pre=["setsql 129 8 select 1"],
          setup=TC + ["reg 7 s skipped", "reg 6 s x"], run=["step", "vst", "dbst"]))
case("TypeCheck that fails when its message cannot be allocated: out of memory, not the constraint",
     prog(["op4tab TypeCheck 1 7 0 t3", "op ResultRow 1 0 0", "op Halt 0 0 0"], 7,
          setup=TC + ["reg 1 s five", "heaplimit 1"], run=["step", "heaplimit 0", "vst", "dbst", "counter 4", "sreset",
                                                          "dbst"]))
LONG = "a message longer than any other: the connection must allocate to take it " + "long-" * 80
case("sqlite3_reset of a failed statement whose message the connection cannot copy",
     prog(["op Integer 1 1 0", f"op4 Halt 19 2 0 0 {LONG}", "op Halt 0 0 0"], 1,
          run=["step", "vst", "heaplimit 1", "sreset", "heaplimit 0", "st", "vst", "dbst"]))
case("sqlite3_finalize of a failed statement whose message the connection cannot copy",
     ["new", "op Integer 1 1 0", f"op4 Halt 19 2 0 0 {LONG} again", "op Halt 0 0 0", "set nMem 1", "ready", "step",
      "vst", "heaplimit 1", "end 1"])
case("sqlite3_reset after an allocation failed outside of a step: out of memory, and the connection recovers",
     prog(["op Integer 1 1 0", "op ResultRow 1 0 0", "op Halt 0 0 0"], 1,
          run=["step", "oom", "st", "sreset", "st", "dbst", "step", "sreset"]))
case("sqlite3_finalize after an allocation failed outside of a step",
     ["new", "op Integer 1 1 0", "op ResultRow 1 0 0", "op Halt 0 0 0", "set nMem 1", "ready", "step", "oom", "st",
      "end 1"])
case("a step that starts after an allocation failed: a mismatch is reported as out of memory",
     prog(["op MustBeInt 1 0 0", "op ResultRow 1 0 0", "op Halt 0 0 0"], 1, setup=["reg 1 s x", "oom"],
          run=["step", "st", "vst", "dbst", "sreset", "dbst"]))
case("Affinity over a range of registers",
     prog(["op4 Affinity 1 5 0 0 ABCDE", "op4 Affinity 6 5 0 0 EEEEE", "op4 Affinity 11 4 0 0 DCBB",
           "op4 Affinity 15 1 0 0 E", "op ResultRow 1 0 0", "op Halt 0 0 0"], 16,
          setup=["reg 1 s 12", "reg 2 i 12", "reg 3 s 12", "reg 4 s 12.0", "reg 5 s 12", "reg 6 i 7",
                 "reg 7 i 281474976710656", "reg 8 s 9", "reg 9 s 1.5", "reg 10 n", "reg 11 r 4008000000000000",
                 "reg 12 s 0x10", "reg 13 r 3ff8000000000000", "reg 14 x \\31", "reg 15 i -140737488355329",
                 "reg 16 s 3"],
          run=["step", "regs 1 16"]))
case("MakeRecord: with affinities, without, and of every kind of value",
     prog(["op4 MakeRecord 1 6 10 0 BDEACA", "op MakeRecord 1 6 11", "op MakeRecord 7 1 12", "op MakeRecord 12 1 13",
           "op4 MakeRecord 8 2 14 0 EE", "op MakeRecord 8 2 14", "op ResultRow 1 0 0", "op Halt 0 0 0"], 14,
          # (a record keeps the encoding its register had: the registers are given one first)
          setup=["reg 1 i 300", "reg 2 s 17", "reg 3 i 2", "reg 4 n", "reg 5 s 1.5", "reg 6 z 5", "reg 7 s ^",
                 "reg 8 i 1", "reg 9 i 0", "reg 10 s x", "reg 11 s x", "reg 12 s x", "reg 13 s x", "reg 14 s x"],
          run=["step", "regs 1 14"]))
case("MakeRecord in a UTF-16 database, and of a record past the length limit",
     prog(["op4 MakeRecord 1 2 3 0 BB", "op ResultRow 1 0 0", "op MakeRecord 1 2 4", "op ResultRow 1 0 0",
           "op Halt 0 0 0"], 4, pre=["enc 3"],
          setup=["reg 1 i 12", "reg 2 s ab", "reg 3 s x"], run=["step", "regs 1 3", "limitlen 6", "step", "vst", "dbst"]))

# -- interrupts and the progress handler
LOOP = ["op Integer 4 1 0", "op AddImm 2 1 0", "op ResultRow 1 0 0", "op DecrJumpZero 1 6 0", "op Goto 0 1 0",
        "op Noop 0 0 0", "op Halt 0 0 0"]
case("an interrupt stops the statement at its next step, and at the bottom of a loop",
     prog(LOOP, 2, setup=["reg 2 i 0", "interrupt 1"],
          run=["step", "regs 1 2", "interrupt 1", "step", "vst", "dbst", "interrupt 1", "step", "vst", "dbst",
               "counter 4", "sreset", "dbst"]))
case("an interrupt raised while the statement runs is seen at the next jump back",
     prog(["op Integer 9 1 0", "op AddImm 2 1 0", "op DecrJumpZero 1 5 0", "op Goto 0 1 0", "op Halt 0 0 0",
           "op ResultRow 1 0 0", "op Halt 0 0 0"], 2, setup=["reg 2 i 0", "progress 1 2 1"],
          run=["step", "vst", "dbst", "counter 4", "sreset", "dbst"]))
case("the progress handler is called every N instructions, at a jump back or when the step returns",
     prog(LOOP, 2, setup=["reg 2 i 0", "progress 3 0"],
          run=["step", "counter 4", "step", "counter 4", "step", "step", "counter 4", "step", "vst", "counter 4",
               "progress 0 0", "sreset", "step", "counter 4"]))
case("the progress handler interrupts: at a jump back",
     prog(["op Integer 9 1 0", "op AddImm 2 1 0", "op DecrJumpZero 1 4 0", "op Goto 0 1 0", "op ResultRow 1 0 0",
           "op Halt 0 0 0"], 2, setup=["reg 2 i 0", "progress 4 3"],
          run=["step", "vst", "dbst", "counter 4", "sreset", "dbst"]))
case("the progress handler interrupts as a step returns a row, and as it returns done",
     prog(["op Integer 9 1 0", "op AddImm 2 1 0", "op ResultRow 1 0 0", "op Integer 9 1 0", "op Halt 0 0 0"], 2,
          setup=["reg 2 i 0", "progress 2 1"],
          run=["step", "vst", "dbst", "counter 4", "sreset", "progress 5 1", "step", "step", "vst", "dbst", "counter 4",
               "sreset", "dbst"]))
case("the progress handler with saved SQL, a period of 1, and steps counted from the statement's counter",
     prog(LOOP, 2, pre=["setsql 129 8 select 1"], setup=["reg 2 i 0"],
          run=["step", "counter 4", "progress 5 0", "step", "counter 4", "step", "counter 4", "progress 1 4", "step",
               "vst", "dbst", "counter 4"]))

# -- a failed allocation
case("a failed allocation seen by ResultRow: the statement fails with SQLITE_NOMEM",
     prog(["op Integer 1 1 0", "op ResultRow 1 0 0", "op Halt 0 0 0"], 1, setup=["oom"],
          run=["step", "vst", "dbst", "sreset", "vst", "dbst", "step", "regs 1 1"]))
case("a failed allocation with saved SQL: sqlite3_step returns SQLITE_NOMEM",
     prog(["op Integer 1 1 0", "op ResultRow 1 0 0", "op Halt 0 0 0"], 1, pre=["setsql 129 8 select 1"],
          run=["step", "oom", "step", "vst", "dbst", "sreset", "dbst"]))
case("a failed allocation while a statement halts with an error",
     prog(["op Integer 1 1 0", "op ResultRow 1 0 0", "op4 Halt 19 2 0 0 a message"], 1,
          run=["step", "oom", "step", "vst", "dbst", "sreset", "dbst"]))
case("a statement whose last result code is SQLITE_NOMEM fails at once",
     prog(["op Integer 1 1 0", "op ResultRow 1 0 0", "op Integer 2 1 0", "op ResultRow 1 0 0", "op Halt 0 0 0"], 1,
          run=["step", "vset rc 7", "step", "vst", "dbst", "sreset", "dbst"]))

case("Once in a loop of a sub-program runs once in each call of it",
     ["new", "sub", "op Integer 3 1 0", "op Integer 0 2 0", "op Once 0 @4 0", "op AddImm 2 100 0", "op AddImm 2 1 0",
      "op DecrJumpZero 1 @7 0", "op Goto 0 @2 0", "op MemMax 2 2 0", "op Halt 0 0 0", "set nMem 2", "endsub",
      "op4prog Program 1 0 3 0", "op Copy 2 4 0", "op Integer 0 2 0", "op4prog Program 1 0 5 0", "op ResultRow 1 0 0",
      "op Halt 0 0 0", "set nMem 5", "ready", "reg 2 i 0", "step", "regs 1 5", "frames", "sreset", "reg 2 i 0", "step",
      "regs 1 5", "end"])

# -- allocations that fail inside an opcode (the heap limit refuses them)
OOM = [("a zero-filled Blob", ["op Blob 100 2 0"], []),
       ("Move of a shared text", ["op SCopy 1 2 0", "op Move 2 3 1"], ["reg 1 s some text to copy"]),
       ("Copy of a text", ["op Copy 1 2 0"], ["reg 1 s some text to copy"]),
       ("Concat that makes its first operand text", ["op Concat 1 2 3"], ["reg 1 i 12", "reg 2 s ab"]),
       ("Concat that makes its second operand text", ["op Concat 2 1 3"], ["reg 1 i 12", "reg 2 s ab"]),
       ("Concat that expands its first operand", ["op Concat 1 2 3"], ["reg 1 z 40", "reg 2 s ab"]),
       ("Concat that expands its second operand", ["op Concat 2 1 3"], ["reg 1 z 40", "reg 2 s ab"]),
       ("Concat of two texts", ["op Concat 1 2 3"], ["reg 1 s abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz",
                                                      "reg 2 s ab"]),
       ("Cast of a zero blob", ["op Cast 1 66 0"], ["reg 1 z 40"]),
       ("Cast of an integer to text", ["op Cast 1 66 0"], ["reg 1 i 12"]),
       ("MakeRecord", ["op MakeRecord 1 1 2"], ["reg 1 s abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz",
                                                 "reg 2 s x"])]
for what, ops, setup in OOM:
    case(f"a failed allocation in {what}",
         prog(ops + ["op ResultRow 1 0 0", "op Halt 0 0 0"], 3, setup=setup + ["heaplimit 1"],
              run=["step", "heaplimit 0", "vst", "dbst", "counter 4", "sreset", "dbst"] + setup +
                  ["step", "regs 1 3", "counter 4"]))

case("a failed allocation in Cast as it changes the encoding of a blob made text",
     prog(["op Cast 1 66 0", "op ResultRow 1 0 0", "op Halt 0 0 0"], 1, pre=["enc 2"],
          setup=["reg 1 b abcdefghijklmnopqrstuvwxyz", "heaplimit 1"],
          run=["step", "heaplimit 0", "vst", "dbst", "counter 4", "sreset", "dbst", "reg 1 b abcdefghijklmnopqrstuvwxyz",
               "step", "regs 1 1", "counter 4"]))

case("a failed allocation as arithmetic expands a zero blob: the blob counts as the integer 0",
     prog(["op Add 1 2 3", "op IfNot 3 4 0", "op Noop 0 0 0", "op Noop 0 0 0", "op ResultRow 1 0 0", "op Halt 0 0 0"], 3,
          setup=["reg 1 i 77", "reg 1 z 40", "reg 2 i 0", "heaplimit 1"],
          run=["step", "heaplimit 0", "vst", "dbst", "counter 4"]))

# -- what the registers and the statement keep
case("a bound text with a destructor: the register shares it and does not own it",
     prog(["op Variable 1 1 0", "op ResultRow 1 0 0", "op Halt 0 0 0"], 1, nvar=1, setup=["bind 1 d some text"],
          run=["step", "regs 1 1", "bindst", "sreset", "bindst", "bind 1 i 5", "bindst", "step", "regs 1 1"]))
case("each result row moves the statement's cache counter on",
     prog(["op Integer 1 1 0", "op ResultRow 1 0 0", "op ResultRow 1 0 0", "op Halt 0 0 0"], 1,
          run=["cachectr", "step", "cachectr", "step", "cachectr", "step", "cachectr", "sreset", "cachectr"]))
case("a comparison with text affinity of a register that is both a number and its text",
     prog(["op Lt 1 2 2", "chp5 66", "op Integer 1 10 0", "op Lt 2 4 1", "chp5 66", "op Integer 1 11 0",
           "op ResultRow 1 0 0", "op Halt 0 0 0"], 11,
          setup=["reg 1 i 5", "regtext 1", "reg 2 s 10", "reg 10 i 0", "reg 11 i 0"],
          run=["step", "regs 1 2", "regs 10 2"]))
case("Null over registers of which one holds a frame: the frame waits for the reset",
     ["new", "sub", "op Integer 1 1 0", "op Halt 0 0 0", "set nMem 1", "endsub", "op4prog Program 1 0 2 0",
      "op Null 0 1 3", "op ResultRow 1 0 0", "op Halt 0 0 0", "set nMem 3", "ready", "step", "frames", "regs 1 3",
      "step", "frames", "end"])
case("the return of a sub-program restores the connection's change count and last rowid, and the cursor count",
     ["new", "sub", "op Integer 1 1 0", "op Halt 0 0 0", "set nMem 1", "endsub", "op4prog Program 1 0 2 0",
      "op ResultRow 1 0 0", "op Halt 0 0 0", "set nMem 2", "set nTab 2", "ready", "reg 2 s a text the frame replaces",
      "setchanges 5", "lastrowid 42", "dbst", "frames", "step", "dbst", "vst", "frames", "lastrowid", "lastrowid 0",
      "end"])

# -- sub-programs
SUB = ["sub", "op Param 0 1 0", "op Param 1 2 0", "op Add 1 2 3", "op MemMax 2 3 0", "op Once 0 6 0", "op AddImm 4 1 0",
       "op FkCounter 0 1 0", "op Halt 0 0 0", "set nMem 4", "endsub"]
case("Program runs a sub-program in a frame: Param, MemMax in the main program, Once, and the return of Halt",
     ["new"] + SUB + ["op Integer 0 2 0", "op Integer 5 3 0", "op Integer 7 4 0", "op4prog Program 3 9 5 0",
                      "op AddImm 3 1 0", "op IfPos 6 3 1", "op ResultRow 1 0 0", "op Halt 0 0 0", "op Noop 0 0 0",
                      "op Integer 99 7 0", "op Halt 0 0 0", "set nMem 7", "ready", "reg 6 i 2", "frames", "step",
                      "regs 1 7", "frames", "vst", "dbst", "counter 4", "step", "vst", "dbst", "frames", "sreset",
                      "frames", "step", "regs 1 7", "end"])
case("a row returned from inside a sub-program; the statement is reset while the frame is live",
     ["new", "sub", "op Param 0 1 0", "op AddImm 1 1 0", "op ResultRow 1 0 0", "op ResetCount 0 0 0", "op Halt 0 0 0",
      "set nMem 2", "set nTab 2", "endsub", "op Integer 40 1 0", "op4prog Program 1 0 2 0", "op ResultRow 1 0 0",
      "op Halt 0 0 0", "set nMem 3", "ready", "start", "vset nChange 3", "step", "frames", "regs 1 2", "vst", "dbst",
      "step", "frames", "regs 1 3", "vst", "dbst", "sreset", "frames", "step", "frames", "vset nChange 5", "sreset",
      "frames", "vst", "dbst", "step", "frames", "step", "frames", "end"])
case("Halt with OE_Ignore in a sub-program jumps to the P2 of its Program; an error halts the statement",
     ["new", "sub", "op Param 0 1 0", "op IfNot 1 3 0", "op Halt 0 4 0", "op4 Halt 19 2 0 0 raised", "chp5 3",
      "set nMem 1", "endsub", "op Integer 1 1 0", "op4prog Program 1 4 2 0", "op Integer 1 3 0", "op Goto 0 5 0",
      "op Integer 2 3 0", "op ResultRow 1 0 0", "op Integer 0 1 0", "op4prog Program 1 0 2 0", "op Halt 0 0 0",
      "set nMem 3", "ready", "step", "regs 1 3", "frames", "step", "vst", "dbst", "frames", "sreset", "frames", "end"])
NEST = ["new", "sub", "op Param 0 1 0", "op AddImm 1 1 0", "op MemMax 1 1 0", "op ResultRow 1 0 0", "op Halt 0 0 0",
        "set nMem 1", "endsub", "sub", "op Param 0 1 0", "op AddImm 1 10 0", "op4prog Program 1 0 2 0", "chp5 1",
        "op Once 0 5 0", "op AddImm 3 1 0", "op Halt 0 0 0", "set nMem 3", "endsub", "subtoken 0 3",
        "subtoken 1 4"]
case("a sub-program that runs another: two frames, a row from the inner one, and a reset there",
     NEST + ["op Integer 5 1 0", "op4prog Program 1 0 2 1", "op4prog Program 1 0 3 1", "op ResultRow 1 0 0",
             "op Halt 0 0 0", "set nMem 3", "ready", "step", "frames", "regs 1 1", "step", "frames", "step", "frames",
             "regs 1 3", "sreset", "frames", "step", "frames", "sreset", "frames", "step", "step", "frames", "end"])
case("a Program whose token is already running is skipped when P5 is set",
     NEST + ["subtoken 0 7", "subtoken 1 7", "op Integer 5 1 0", "op4prog Program 1 0 2 1", "chp5 1",
             "op ResultRow 1 0 0", "op Halt 0 0 0", "set nMem 2", "ready", "step", "frames", "regs 1 2", "step", "end"])
for depth in (1, 0, 2):
    case(f"too many levels of trigger recursion (limit {depth})",
         NEST + ["op Integer 5 1 0", "op4prog Program 1 0 2 1", "op ResultRow 1 0 0", "op Halt 0 0 0", "set nMem 2",
                 "ready", f"triggerdepth {depth}", "step", "frames", "vst", "dbst", "sreset", "frames", "dbst", "end"])
case("a failed allocation of a frame",
     ["new"] + SUB + ["op Integer 5 3 0", "op Integer 7 4 0", "op4prog Program 3 0 5 0", "op ResultRow 1 0 0",
                      "op Halt 0 0 0", "set nMem 6", "ready", "heaplimit 100", "step", "heaplimit 0", "vst", "dbst", "frames",
                      "sreset", "dbst", "step", "frames", "regs 3 3", "end"])

# -- where the interpreter checks for an interrupt: Goto, Gosub and the entry of a sub-program
case("the progress handler interrupts at a Gosub",
     prog(["op Integer 0 2 0", "op Gosub 1 4 0", "op ResultRow 1 0 0", "op Halt 0 0 0", "op AddImm 2 1 0",
           "op Return 1 0 0"], 2, setup=["progress 1 1"], run=["step", "vst", "dbst", "counter 4", "sreset", "progress 0 0",
                                                              "step", "regs 1 2", "counter 4"]))
case("the progress handler interrupts as a sub-program is entered; its frame is undone",
     ["new", "sub", "op Integer 1 1 0", "op Halt 0 0 0", "set nMem 1", "endsub", "op Integer 3 1 0",
      "op4prog Program 1 0 2 0", "op ResultRow 1 0 0", "op Halt 0 0 0", "set nMem 2", "ready", "progress 1 1", "step",
      "vst", "dbst", "counter 4", "frames", "sreset", "progress 0 0", "step", "regs 1 2", "frames", "counter 4", "end"])
case("a progress handler that interrupts at a jump back is not called again as the step returns",
     prog(["op Integer 9 1 0", "op AddImm 2 1 0", "op DecrJumpZero 1 4 0", "op Goto 0 1 0", "op ResultRow 1 0 0",
           "op Halt 0 0 0"], 2, setup=["reg 2 i 0", "progress 1 1"], run=["step", "vst", "counter 4"]))
case("a register that holds a frame is overwritten: the frame waits for the reset, and a new one is made",
     ["new", "sub", "op Integer 1 1 0", "op Halt 0 0 0", "set nMem 1", "endsub", "op4prog Program 1 0 2 0",
      "op Integer 7 2 0", "op IfPos 3 @0 1", "op ResultRow 1 0 0", "op Halt 0 0 0", "set nMem 3", "ready",
      "reg 3 i 1", "step", "frames", "regs 1 3", "step", "frames", "sreset", "frames", "reg 3 i 0", "step", "frames",
      "end"])

# -- the progress check of the assembler: a label table that grows past another hundred labels
case("resolving a label of a large program checks for an interrupt",
     ["new", "labels 250", "interrupt 1", "resolve -1", "pst", "st", "interrupt 0", "progress 2 0", "labels 100",
      "resolve -300", "pst", "st", "end"])
case("resolving a label of a large program calls the progress handler, which can interrupt the compilation",
     ["new", "progress 2 2", "labels 250", "resolve -1", "pst", "labels 100", "resolve -300", "pst", "labels 100",
      "resolve -400", "pst", "labels 100", "resolve -500", "pst", "labels 5", "resolve -551", "pst", "labels 100",
      "resolve -600", "pst", "st", "end"])
case("the label table is checked as it passes each hundred labels, not below a hundred",
     ["new", "progress 1 0", "labels 50", "resolve -1", "pst", "labels 30", "resolve -70", "pst", "labels 15",
      "resolve -91", "pst", "labels 20", "resolve -110", "pst", "labels 90", "resolve -200", "pst", "st", "end"])

# -- pseudo-table cursors and OP_Column
# (C does not set the enc of a record, and that of a register never written is whatever its memory held: the
# register a MakeRecord writes is set first where it is printed)
def raw(*bs):
    """A blob given byte by byte."""
    return "x " + "".join("\\%02x" % b for b in bs)
class Ops:
    """A program under construction: op() gives the number of the instruction it adds."""
    def __init__(self): self.lines = []; self.n = 0
    def op(self, text): self.lines.append(text); self.n += 1; return self.n - 1
    def aux(self, text): self.lines.append(text)

T60 = "t" * 60
ALLTYPES = ["reg 1 n", "reg 2 i 0", "reg 3 i 1", "reg 4 i -128", "reg 5 i 32767", "reg 6 i -8388608",
            "reg 7 i 2147483647", "reg 8 i -140737488355328", "reg 9 i 9223372036854775807", f"reg 10 r {PI}",
            "reg 11 s text", "reg 12 b blob", f"reg 13 s {T60}", "reg 14 t ~", "reg 15 x ~", "reg 16 z 5",
            "reg 17 i 300"]
case("OpenPseudo and Column: a column of every serial type, read in order, then again after the row was returned",
     prog(["op MakeRecord 1 17 18", "op OpenPseudo 0 18 17"] + [f"op Column 0 {k} {19+k}" for k in range(17)] +
          ["op ResultRow 19 17 0", "op Column 0 16 36", "op Column 0 3 37", "op Column 0 12 38", "op Column 0 0 39",
           "op ResultRow 36 4 0", "op Halt 0 0 0"], 39, pre=["set nTab 1"], setup=ALLTYPES + ["reg 18 x ~"],
          run=["regs 1 17", "step", "regs 18 18", "csr 0", "step", "regs 36 4", "csr 0", "step", "vst"]))
case("a record that ends with a zero blob is short by its zeros in the register: corrupt past its other columns",
     prog(["op MakeRecord 1 2 3", "op OpenPseudo 0 3 2", "op Column 0 0 4", "op ResultRow 4 1 0", "op Column 0 1 5",
           "op ResultRow 5 1 0", "op Halt 0 0 0"], 5, pre=["set nTab 1"], setup=["reg 1 i 500", "reg 2 z 5", "reg 3 x ~"],
          run=["step", "regs 3 2", "csr 0", "step", "vst", "dbst"]))
case("Column in a UTF-16 database: text keeps the bytes of the record",
     prog(["op MakeRecord 1 2 3", "op OpenPseudo 0 3 2", "op Column 0 1 4", "op Column 0 0 5", "op ResultRow 4 2 0",
           "op Halt 0 0 0"], 5, pre=["enc 2", "set nTab 1"], setup=["reg 1 s ab", "reg 2 b cd", "reg 3 x ~"],
          run=["step", "regs 3 3", "csr 0"]))
case("Column parses the header as far as it needs: a later column, an earlier one from what is parsed, the rest",
     prog(["op MakeRecord 1 5 6", "op OpenPseudo 0 6 5", "op Column 0 1 7", "op4int IsType 0 @5 1 0", "chp5 4",
           "op Integer 1 12 0", "op4int IsType 0 @7 3 2", "chp5 2", "op Integer 1 13 0", "op Column 0 3 8",
           "op4int IsType 0 @10 3 2", "chp5 2", "op Integer 1 14 0", "op Column 0 0 9", "op Column 0 4 10",
           "op Column 0 2 11", "op ResultRow 7 8 0", "op Halt 0 0 0"], 14, pre=["set nTab 1"],
          setup=["reg 1 i 300", "reg 2 s two", "reg 3 n", "reg 4 b four", f"reg 5 r {PI}"],
          run=["step", "regs 7 8", "csr 0"]))
case("Column of a record with fewer columns than the cursor: NULL, or the P4 value, once the header is parsed",
     prog(["op MakeRecord 1 3 4", "op OpenPseudo 0 4 6", "op RowSetAdd 9 1 0", "op Column 0 5 5",
           "op4mem Column 0 4 6 s dflt", "op Column 0 1 7", "op4mem Column 0 3 8 i 42", "op Column 0 2 9",
           "op4mem Column 0 5 10 r 4004000000000000", "op ResultRow 5 6 0", "op Halt 0 0 0"], 10, pre=["set nTab 1"],
          setup=["reg 1 i 1", "reg 2 s two", "reg 3 i 3", "reg 5 s was5", "reg 6 s was6", "reg 8 s was8"],
          run=["step", "regs 5 6", "csr 0"]))
case("a record of more than 126 columns: its header size takes two bytes",
     prog(["op Null 0 1 129", "op Integer 77 130 0", "op MakeRecord 1 130 131", "op OpenPseudo 0 131 130",
           "op Column 0 129 132", "op Column 0 0 133", "op Column 0 128 134", "op ResultRow 132 3 0",
           "op Halt 0 0 0"], 134, pre=["set nTab 1"], run=["step", "regs 132 3", "csr 0"]))
# -- NullRow, IfNullRow, Close
case("NullRow makes a cursor of NULLs, or empties an open one; IfNullRow; Close",
     prog(["op NullRow 1 0 0", "op4mem Column 1 0 2 s dflt", "op IfNullRow 1 @4 3", "op Integer 99 4 0",
           "op IfNullRow 2 @6 5", "op Integer 1 6 0", "op OpenPseudo 0 7 2", "op Column 0 0 8",
           "op ResultRow 2 7 0", "op Column 0 1 9", "op Copy 11 7 0", "op Column 0 1 12", "op NullRow 0 0 0",
           "op Column 0 1 13", "op Close 1 0 0", "op Close 2 0 0", "op IfNullRow 1 @18 3", "op Integer 5 10 0",
           "op NullRow 1 0 0", "op NullRow 2 0 0", "op ResultRow 9 5 0", "op Close 0 0 0", "op Close 1 0 0",
           "op ResultRow 9 1 0", "op Halt 0 0 0"], 13, pre=["set nTab 3"],
          setup=["reg 2 s was2", "reg 3 s was3", "reg 5 s was5", "reg 7 " + raw(3, 1, 9, 44),
                 "reg 11 " + raw(3, 8, 1, 55)],
          run=["step", "regs 2 7", "csr 0", "csr 1", "csr 2", "step", "regs 9 5", "csr 0", "csr 1", "csr 2", "step",
               "csr 0", "csr 1", "csr 2", "step", "vst"]))
case("Sequence and SequenceTest count on their cursor; opening the cursor again starts from zero",
     prog(["op OpenPseudo 0 1 1", "op Sequence 0 2 0", "op Sequence 0 3 0", "op Sequence 0 4 0",
           "op SequenceTest 0 @6 0", "op Integer 1 5 0", "op OpenPseudo 1 1 1", "op SequenceTest 1 @9 0",
           "op Integer 1 6 0", "op SequenceTest 1 @11 0", "op Integer 1 7 0", "op Sequence 1 8 0",
           "op ResultRow 2 7 0", "op OpenPseudo 0 1 1", "op Sequence 0 9 0", "op ResultRow 9 1 0",
           "op Halt 0 0 0"], 9, pre=["set nTab 2"], setup=["reg 1 " + raw(2, 9), "reg 2 s was2"],
          run=["step", "regs 2 7", "csr 0", "csr 1", "step", "regs 9 1", "csr 0"]))
# -- the memory of a cursor
case("a cursor's memory is kept when it is closed, and used again; a larger cursor frees it before it allocates",
     prog(["op OpenPseudo 0 1 2", "op ResultRow 1 1 0", "op Close 0 0 0", "op OpenPseudo 0 1 2", "op OpenPseudo 0 1 1",
           "op ResultRow 1 1 0", "op OpenPseudo 0 1 6", "op ResultRow 1 1 0", "op OpenPseudo 0 1 40",
           "op ResultRow 1 1 0", "op Halt 0 0 0"], 1, pre=["set nTab 1"], setup=["reg 1 " + raw(2, 9)],
          run=["step", "csr 0", "heaplimit 1", "step", "csr 0", "heaplimit 40", "step", "csr 0", "heaplimit 100",
               "step", "heaplimit 0", "vst", "dbst", "counter 4"]))
case("a cursor that is as large as it can be within the limit, then one byte more",
     prog(["op OpenPseudo 0 1 2", "op ResultRow 1 1 0", "op OpenPseudo 0 1 6", "op ResultRow 1 1 0",
           "op Halt 0 0 0"], 1, pre=["set nTab 1"], setup=["reg 1 " + raw(2, 9)],
          run=["step", "heaplimit 32", "step", "heaplimit 0", "vst", "dbst", "sreset", "reg 1 " + raw(2, 9), "step",
               "heaplimit 33", "step", "csr 0", "heaplimit 0", "vst"]))
case("OpenPseudo that cannot allocate its cursor",
     prog(["op OpenPseudo 0 1 2", "op ResultRow 1 1 0", "op Halt 0 0 0"], 1, pre=["set nTab 1"],
          setup=["reg 1 " + raw(2, 9), "heaplimit 1"], run=["step", "heaplimit 0", "vst", "dbst", "counter 4"]))
case("NullRow that cannot allocate its cursor",
     prog(["op Integer 1 1 0", "op NullRow 1 0 0", "op ResultRow 1 1 0", "op Halt 0 0 0"], 1, pre=["set nTab 2"],
          setup=["heaplimit 1"], run=["step", "heaplimit 0", "vst", "dbst", "counter 4"]))
T40 = "abcdefghijklmnopqrstuvwxyz0123456789ABCD"
case("Column copies text into the register's own buffer if it is large enough, and else allocates one",
     prog(["op MakeRecord 5 2 1", "op OpenPseudo 0 1 2", "op ResultRow 6 1 0", "op Column 0 0 2", "op Column 0 1 3",
           "op ResultRow 2 2 0", "op Column 0 0 4", "op ResultRow 4 1 0", "op Halt 0 0 0"], 6, pre=["set nTab 1"],
          setup=[f"reg 5 s {T40}", "reg 6 i 7", f"reg 2 s {T40}-and-ten-more", "reg 1 x ~"],
          run=["step", "heaplimit 1", "step", "regs 2 2", "step", "heaplimit 0", "vst", "dbst", "counter 4"]))
case("Column of text longer than the limit: copied into a buffer that is large enough, too big for a new one",
     prog(["op MakeRecord 5 2 1", "op OpenPseudo 0 1 2", "op ResultRow 6 1 0", "op Column 0 0 2", "op Column 0 1 3",
           "op ResultRow 2 2 0", "op Column 0 0 4", "op ResultRow 4 1 0", "op Halt 0 0 0"], 6, pre=["set nTab 1"],
          setup=[f"reg 5 s {T40}", "reg 6 i 7", f"reg 2 s {T40}-and-ten-more", "reg 1 x ~"],
          run=["step", "limitlen 39", "step", "regs 2 2", "step", "vst", "dbst", "counter 4", "sreset",
               "limitlen 44", f"reg 5 s {T40}", "reg 6 i 7", "step", "regs 1 1", "csr 0", "step", "regs 1 3", "csr 0",
               "step", "regs 1 4", "csr 0"]))
# -- corrupt records
def corrupt(comment, rec, col=2, more=()):
    case(comment, prog(["op OpenPseudo 0 1 3", f"op Column 0 {col} 2", "op ResultRow 2 1 0", "op Halt 0 0 0"], 2,
                       pre=["set nTab 1"], setup=["reg 1 " + rec, "reg 2 s was2"],
                       run=["step", "vst", "dbst", "counter 4"] + list(more)))
corrupt("a record whose header is longer than the record is corrupt", raw(5, 1))
corrupt("a record whose columns end past the record is corrupt", raw(2, 1))
corrupt("a record with bytes left after its last column is corrupt", raw(2, 0, 255))
corrupt("a record whose last type ends past its header is corrupt", raw(2, 129, 0))
corrupt("a record with a column past the record after a good one is corrupt at that column", raw(3, 9, 2, 1), col=1)
case("the good columns of a record are read before the corrupt one is reached",
     prog(["op OpenPseudo 0 1 3", "op Column 0 0 2", "op ResultRow 2 1 0", "op Column 0 0 3", "op Column 0 2 4",
           "op ResultRow 2 1 0", "op Halt 0 0 0"], 4, pre=["set nTab 1"], setup=["reg 1 " + raw(4, 9, 8, 2, 1)],
          run=["step", "regs 2 1", "csr 0", "step", "vst", "dbst"]))
case("a record whose header size is zero has no column: NULL or the P4 value, the second time too",
     prog(["op OpenPseudo 0 1 3", "op Column 0 1 2", "op4mem Column 0 0 3 i 5", "op Column 0 2 4",
           "op ResultRow 2 3 0", "op Halt 0 0 0"], 4, pre=["set nTab 1"],
          setup=["reg 1 " + raw(0, 9, 9), "reg 2 s was2", "reg 4 s was4"], run=["step", "regs 2 3", "csr 0"]))
for rec, what in ((raw(5, 1), "header longer than the record"), (raw(2, 1), "column past the record")):
    case(f"a corrupt record ({what}) in a program whose Init has a P3: the program goes on from there",
         prog(["op OpenPseudo 0 1 3", "op Column 0 0 2", "op Halt 0 0 0", "op Integer 77 3 0", "op ResultRow 2 2 0",
               "op Halt 0 0 0"], 3, pre=["set nTab 1", "chp3 0 4"], setup=["reg 1 " + rec, "reg 2 s was2"],
              run=["step", "regs 2 2", "csr 0", "vst", "step", "vst", "dbst"]))
case("a corrupt record inside a transaction makes the connection read-only for corruption",
     prog(["op OpenPseudo 0 1 3", "op Column 0 0 2", "op ResultRow 2 1 0", "op Halt 0 0 0"], 2, pre=["set nTab 1"],
          setup=["reg 1 " + raw(2, 1), "dbset autoCommit 0"],
          run=["step", "vst", "dbst", "sreset", "dbst", "dbset corruptRO 0", "dbset autoCommit 1"]))
case("a cursor of two columns takes 136 bytes: one byte short of that, it cannot be opened",
     prog(["op OpenPseudo 0 1 2", "op ResultRow 1 1 0", "op Halt 0 0 0"], 1, pre=["set nTab 1"],
          setup=["reg 1 " + raw(2, 9), "heaplimit 136"],
          run=["step", "heaplimit 0", "vst", "sreset", "reg 1 " + raw(2, 9), "heaplimit 137", "step", "heaplimit 0",
               "vst", "csr 0"]))
# -- cursors of sub-programs
case("a sub-program has its own cursors: they are closed when it returns, and its caller's are as they were",
     ["new", "set nTab 1", "sub", "op IfNullRow 0 @7 2", "op Integer 7 1 0", "op MakeRecord 1 1 2",
      "op OpenPseudo 0 2 1", "op Column 0 0 1", "op MemMax 5 1 0", "op Halt 0 0 0", "op Integer 100 1 0",
      "op MemMax 5 1 0", "op Halt 0 0 0", "set nMem 2", "set nTab 1", "endsub", "op Integer 3 1 0",
      "op MakeRecord 1 1 2", "op OpenPseudo 0 2 1", "op Integer 0 5 0", "op4prog Program 6 0 7 0",
      "op Column 0 0 3", "op ResultRow 3 3 0", "op IfPos 4 @4 1", "op Halt 0 0 0", "set nMem 8", "ready",
      "reg 4 i 1", "step", "regs 3 3", "frames", "csr 0", "step", "regs 3 3", "frames", "step", "vst", "end"])
case("a sub-program with two cursors that calls another: an error closes the cursors of every frame",
     ["new", "set nTab 2", "sub", "op NullRow 0 0 0", "op NullRow 1 0 0", "op OpenPseudo 2 1 4",
      "op4 Halt 1 2 0 0 stop", "set nMem 1", "set nTab 3", "endsub", "sub", "op OpenPseudo 1 1 3",
      "op NullRow 0 0 0", "op4prog Program 1 0 2 0", "op Halt 0 0 0", "set nMem 2", "set nTab 2", "endsub",
      "op NullRow 1 0 0", "op OpenPseudo 0 1 2", "op ResultRow 1 1 0", "op4prog Program 1 0 2 1",
      "op ResultRow 1 1 0", "op Halt 0 0 0", "set nMem 2", "ready", "reg 1 " + raw(2, 9), "step", "frames",
      "csr 0", "csr 1", "step", "vst", "dbst", "frames", "sreset", "frames", "end"])
# -- IsType
ISVALS = ["reg 1 i 5", f"reg 2 r {PI}", "reg 3 s text", "reg 4 b blob", "reg 5 n", "reg 6 z 3", "reg 7 t ~"]
o = Ops()
for k in range(1, 8):
    for m in (1, 2, 4, 8, 16, 0, 31, 6):
        o.op(f"op4int IsType -1 @{o.n + 2} {k} 0"); o.aux(f"chp5 {m}")
        o.op(f"op AddImm {7 + k} {m if m else 32} 0")
case("IsType of a register: every type against every mask (a register counts the masks that do not match)",
     prog(o.lines + ["op ResultRow 8 7 0", "op Halt 0 0 0"], 14,
          setup=ISVALS + [f"reg {7 + k} i 0" for k in range(1, 8)], run=["step", "regs 8 7"]))
# serial types 0, 1, 8, 9, 7, 15 (text), 14 (blob), 10 and 11; then 2 to 6, 12 and 13
ISREC = raw(10, 0, 1, 8, 9, 7, 15, 14, 10, 11, 5, 64, 9, 33, 251, 84, 68, 45, 24, 97, 98)
ISREC2 = raw(8, 2, 3, 4, 5, 6, 12, 13) + "\\00" * 23
o = Ops()
o.op("op OpenPseudo 0 1 9"); o.op("op Column 0 8 2"); o.op("op OpenPseudo 1 20 7"); o.op("op Column 1 6 21")
for k in range(9):
    for m in (1, 2, 4, 8, 16):
        o.op(f"op4int IsType 0 @{o.n + 2} {k} 3"); o.aux(f"chp5 {m}")
        o.op(f"op AddImm {3 + k} {m} 0")
for k in range(7):
    o.op(f"op4int IsType 1 @{o.n + 2} {k} 3"); o.aux("chp5 1")
    o.op(f"op AddImm {22 + k} 1 0")
    o.op(f"op4int IsType 1 @{o.n + 2} {k} 3"); o.aux("chp5 12")
    o.op(f"op AddImm {22 + k} 12 0")
case("IsType of a column whose type is parsed: every serial type against every mask",
     prog(o.lines + ["op Column 0 8 12", "op Column 0 7 13", "op ResultRow 2 12 0", "op ResultRow 21 8 0",
                     "op Halt 0 0 0"], 28, pre=["set nTab 2"],
          setup=["reg 1 " + ISREC, "reg 20 " + ISREC2] + [f"reg {3 + k} i 0" for k in range(9)] +
                [f"reg {22 + k} i 0" for k in range(7)],
          run=["step", "regs 2 12", "csr 0", "csr 1", "step", "regs 21 8"]))
o = Ops()
o.op("op OpenPseudo 0 1 9"); o.op("op Column 0 1 2")
for t in range(1, 6):
    for m in (1, 2, 4, 8, 16):
        o.op(f"op4int IsType 0 @{o.n + 2} 5 {t}"); o.aux(f"chp5 {m}")
        o.op(f"op AddImm {2 + t} {m} 0")
o.op("op4int IsType 0 @%d 2 5" % (o.n + 2)); o.aux("chp5 16"); o.op("op AddImm 8 1 0")
o.op("op4int IsType 0 @%d 1 5" % (o.n + 2)); o.aux("chp5 16"); o.op("op AddImm 8 2 0")
case("IsType of a column that is not parsed yet takes the type from P4",
     prog(o.lines + ["op ResultRow 2 7 0", "op Halt 0 0 0"], 8, pre=["set nTab 1"],
          setup=["reg 1 " + ISREC] + [f"reg {2 + t} i 0" for t in range(1, 7)], run=["step", "regs 2 7", "csr 0"]))
# -- RowSet
case("RowSetAdd and RowSetRead: the values come out once each, smallest first, and the register is then NULL",
     prog([f"op RowSetAdd 1 {10 + k} 0" for k in range(6)] +
          ["op RowSetRead 1 @9 2", "op ResultRow 2 1 0", "op Goto 0 @6 0", "op RowSetRead 1 @11 2",
           "op Integer 1 3 0", "op ResultRow 1 3 0", "op RowSetAdd 1 10 0", "op Integer 8 1 0",
           "op RowSetAdd 4 11 0", "op ResultRow 1 4 0", "op Halt 0 0 0"], 15,
          setup=["reg 10 i 5", "reg 11 i 3", "reg 12 i 9", "reg 13 i 3", "reg 14 i -1", "reg 15 i 7", "reg 1 s was1",
                 "reg 2 s was2", "reg 3 s was3"],
          run=["step", "regs 1 2"] + ["step", "regs 2 1"] * 4 + ["step", "regs 1 3", "step", "regs 1 4", "step", "vst"]))
o = Ops()
for k, (v, iset) in enumerate([(5, 0), (8, 0), (5, 1), (6, 1), (6, 1), (6, 2), (8, 2), (7, 2), (9, -1), (9, -1), (5, -1),
                               (7, -1), (7, 3), (9, 3), (9, 4)]):
    o.op(f"op Integer {v} 3 0")
    o.op(f"op4int RowSetTest 1 @{o.n + 2} 3 {iset}")
    o.op(f"op AddImm 4 {1 << k} 0")
case("RowSetTest: a value is found if an earlier set put it in; the last set (-1) adds nothing",
     prog(o.lines + ["op ResultRow 1 4 0", "op Halt 0 0 0"], 4, setup=["reg 4 i 0", "reg 1 s was1"],
          run=["step", "regs 1 4"]))
case("a RowSet of more entries than one chunk holds, added out of order: read back in order",
     prog(["op RowSetAdd 1 3 0", "op AddImm 3 -7 0", "op DecrJumpZero 2 @4 0", "op Goto 0 @0 0",
           "op RowSetRead 1 @8 4", "op AddImm 5 1 0", "op Add 4 6 6", "op Goto 0 @4 0", "op ResultRow 4 3 0",
           "op Halt 0 0 0"], 6, setup=["reg 2 i 100", "reg 3 i 1000", "reg 5 i 0", "reg 6 i 0"],
          run=["step", "regs 1 6", "counter 4"]))
case("RowSetTest over three sets of more entries than one chunk holds",
     prog(["op4int RowSetTest 1 @1 3 0", "op AddImm 3 3 0", "op DecrJumpZero 2 @4 0", "op Goto 0 @0 0",
           "op Integer 0 3 0", "op Integer 150 2 0", "op4int RowSetTest 1 @8 3 1", "op Goto 0 @9 0", "op AddImm 4 1 0",
           "op AddImm 3 2 0", "op DecrJumpZero 2 @12 0", "op Goto 0 @6 0", "op Integer 0 3 0", "op Integer 310 2 0",
           "op4int RowSetTest 1 @16 3 -1", "op Goto 0 @17 0", "op AddImm 5 1 0", "op AddImm 3 1 0",
           "op DecrJumpZero 2 @20 0", "op Goto 0 @14 0", "op ResultRow 4 2 0", "op Halt 0 0 0"], 5,
          setup=["reg 2 i 100", "reg 3 i 0", "reg 4 i 0", "reg 5 i 0"], run=["step", "regs 1 5", "counter 4"]))
case("a register that holds a RowSet is released when it is written, and when a Column is read into it",
     prog(["op RowSetAdd 1 3 0", "op RowSetAdd 2 3 0", "op RowSetAdd 4 3 0", "op ResultRow 1 4 0", "op Integer 6 1 0",
           "op OpenPseudo 0 5 1", "op Column 0 0 2", "op Null 0 4 0", "op ResultRow 1 4 0", "op Halt 0 0 0"], 5,
          pre=["set nTab 1"], setup=["reg 3 i 12", "reg 5 " + raw(2, 9)],
          run=["step", "regs 1 4", "heaplimit 1", "step", "regs 1 4", "heaplimit 0"]))
case("a register that holds a RowSet is moved with it",
     prog(["op RowSetAdd 1 3 0", "op RowSetAdd 1 4 0", "op Move 1 6 1", "op RowSetRead 6 @6 7", "op ResultRow 7 1 0",
           "op Goto 0 @3 0", "op RowSetRead 1 @8 7", "op Integer 1 5 0", "op ResultRow 5 3 0", "op Halt 0 0 0"], 7,
          setup=["reg 3 i 12", "reg 4 i 4", "reg 5 i 0"],
          run=["step", "regs 1 1", "regs 6 2", "step", "regs 6 2", "step", "regs 5 3", "regs 1 1"]))
case("RowSetRead checks for an interrupt, with a value and without: the progress handler is called, and can stop it",
     prog(["op RowSetAdd 1 3 0", "op RowSetAdd 1 4 0", "op RowSetRead 1 @6 2", "op Integer 1 5 0",
           "op RowSetRead 1 @6 2", "op RowSetRead 1 @6 2", "op ResultRow 2 1 0", "op Halt 0 0 0"], 5,
          setup=["reg 3 i 5", "reg 4 i 9", "progress 1 0"],
          run=["step", "regs 1 2", "counter 4", "sreset", "reg 3 i 5", "reg 4 i 9", "progress 1 2", "step", "vst", "dbst",
               "counter 4"]))
case("RowSetRead of an empty set checks for an interrupt as it jumps: the handler stops it at its seventh step",
     prog(["op RowSetAdd 1 3 0", "op RowSetAdd 1 4 0", "op RowSetRead 1 @6 2", "op Integer 1 5 0",
           "op RowSetRead 1 @6 2", "op RowSetRead 1 @6 2", "op ResultRow 2 1 0", "op Halt 0 0 0"], 5,
          setup=["reg 3 i 5", "reg 4 i 9", "progress 7 1"], run=["step", "vst", "dbst", "counter 4"]))
case("a register with a buffer of its own gives it back before it holds a RowSet",
     prog(["op RowSetAdd 1 2 0", "op ResultRow 2 1 0", "op Halt 0 0 0"], 2,
          setup=["reg 1 s " + "r" * 900, "reg 2 i 5", "heaplimit 200"],
          run=["step", "heaplimit 0", "vst", "regs 1 2", "counter 4"]))
for op, what in (("op RowSetAdd 1 2 0", "RowSetAdd"), ("op4int RowSetTest 1 @2 2 0", "RowSetTest")):
    case(f"{what} that cannot allocate its RowSet",
         prog([op, "op ResultRow 2 1 0", "op Halt 0 0 0"], 2, setup=["reg 2 i 5", "heaplimit 1"],
              run=["step", "heaplimit 0", "vst", "dbst", "counter 4"]))
    case(f"{what} that cannot allocate the chunk of its entries: the value is dropped, the next check stops",
         prog([op, "op Integer 9 3 0", "op ResultRow 2 1 0", "op Halt 0 0 0"], 3, setup=["reg 2 i 5", "heaplimit 100"],
              run=["step", "heaplimit 0", "vst", "dbst", "counter 4"]))
case("RowSetTest that cannot allocate the tree of an earlier set does not find its values",
     prog(["op4int RowSetTest 1 @1 3 0", "op AddImm 3 1 0", "op DecrJumpZero 2 @4 0", "op Goto 0 @0 0",
           "op ResultRow 3 1 0", "op Integer 5 3 0", "op4int RowSetTest 1 @9 3 1", "op ResultRow 3 1 0",
           "op Halt 0 0 0", "op ResultRow 3 1 0", "op Halt 0 0 0"], 3, setup=["reg 2 i 42", "reg 3 i 0"],
          run=["step", "regs 2 2", "heaplimit 100", "step", "heaplimit 0", "vst", "dbst", "sreset", "reg 2 i 41",
               "reg 3 i 0", "step", "heaplimit 100", "step", "heaplimit 0", "vst", "regs 3 1"]))
# -- Bloom filters
FKEYS = [(3, 1), (4, 1), (5, 1), (6, 1), (7, 1), (8, 1), (9, 3), (12, 2), (14, 0), (13, 1), (15, 1), (16, 1), (17, 1)]
o = Ops()
o.op("op Blob 5 1 0"); o.op("op Blob 5 2 0"); o.op("op Blob 1 18 0")
for r, n in FKEYS[:8]:
    o.op(f"op4int FilterAdd 1 0 {r} {n}")
o.op("op4int FilterAdd 18 0 3 1"); o.op("op4int FilterAdd 18 0 6 1")
o.op("op ResultRow 1 2 0")
for k, (r, n) in enumerate(FKEYS):
    o.op(f"op4int Filter 1 @{o.n + 2} {r} {n}")
    o.op(f"op AddImm 19 {1 << k} 0")
o.op(f"op4int Filter 2 @{o.n + 2} 3 1"); o.op("op AddImm 20 1 0")
o.op(f"op4int Filter 18 @{o.n + 2} 6 1"); o.op("op AddImm 20 2 0")
o.op(f"op4int Filter 18 @{o.n + 2} 4 1"); o.op("op AddImm 20 4 0")
case("FilterAdd and Filter: the hash of integers, reals, text, blobs, NULL and several registers; the counters",
     prog(o.lines + ["op ResultRow 19 2 0", "op Halt 0 0 0"], 20,
          setup=["reg 3 i 5", "reg 4 i -1", "reg 5 r 4034c00000000000", "reg 6 s text", "reg 7 b blob", "reg 8 n",
                 "reg 9 i 9223372036854775807", "reg 10 i 9223372036854775807", "reg 11 i 9", "reg 12 i 30",
                 "reg 13 i 46", "reg 14 i 99", "reg 15 i 45", "reg 16 i 6", "reg 17 r c000000000000000", "reg 19 i 0",
                 "reg 20 i 0"],
          run=["step", "regs 1 2", "regs 18 1", "counter 7", "counter 8", "step", "regs 19 2", "counter 7",
               "counter 8", "counter 4", "sreset", "counter 7", "counter 8"]))

# -- SQL functions (kt_fn, kt_fns and kt_sum: see kat.c) and the subtype opcodes
def fn_calls(calls, nmem0=20):
    """Each call (mode, ops that set register 2, function): kt_fn(mode, r[2]) into its own register from 20."""
    ops = []
    for k, (mode, setx, name) in enumerate(calls):
        ops += [f"op Integer {mode} 1 0"] + setx + [f"funccall 0 1 {nmem0 + k} 2 {name} 0"]
    return ops, nmem0 + len(calls) - 1
OK_CALLS = [(0, ["op4 String8 0 2 0 0 abc"], "kt_fn"), (1, [f"op4real Real 0 2 0 4004000000000000"], "kt_fn"),
            (2, ["op Integer 7 2 0"], "kt_fn"), (3, ["op Integer 42 2 0"], "kt_fn"),
            (4, ["op4 String8 0 2 0 0 hey"], "kt_fn"), (5, ["op Integer 1 2 0"], "kt_fn"),
            (10, ["op Integer 4 2 0"], "kt_fn"), (12, ["op Integer 9 3 0", "op Integer 1 2 0", "op SetSubtype 3 2 0"], "kt_fn"),
            (14, [], "kt_fn"), (14, [], "kt_fns"), (15, ["op Integer 12345 2 0"], "kt_fn"),
            (16, [f"op4real Real 0 2 0 4004000000000000"], "kt_fn"), (17, ["op4i64 Int64 0 2 0 5000000000"], "kt_fn"),
            (18, [], "kt_fn"), (19, [], "kt_fn"), (22, [], "kt_fn"), (25, [], "kt_fn"), (99, [], "kt_fn"),
            (11, ["op Integer 300 2 0"], "kt_fns"), (26, [], "kt_fn"), (27, [], "kt_fn"), (0, ["op Null 0 2 0"], "kt_fn"), (3, ["op Null 0 2 0"], "kt_fn"),
            (4, ["op Null 0 2 0"], "kt_fn"), (4, ["op Integer 0 2 0", "op Blob 0 2 0"], "kt_fn"), (15, ["op Null 0 2 0"], "kt_fn")]
ops, last = fn_calls(OK_CALLS)
n = last - 19
sub = 20 + [c[0] for c in OK_CALLS].index(11)       # kt_fns(11, 300): the register with a subtype
case("Function: kt_fn's result calls, each into its own register, with the subtype opcodes",
     prog(ops + [f"op ResultRow 20 {n} 0", f"op GetSubtype {sub} {last + 1} 0", f"op GetSubtype 20 {last + 2} 0",
                 "op Null 0 5 0", f"op SetSubtype 5 {sub} 0", f"op GetSubtype {sub} {last + 3} 0",
                 "op Integer 263 5 0", f"op SetSubtype 5 {sub} 0", f"op GetSubtype {sub} {last + 4} 0",
                 f"op ClrSubtype {sub} 0 0", f"op GetSubtype {sub} {last + 5} 0",
                 f"op ResultRow {last + 1} 5 0", "op Halt 0 0 0"], last + 5,
          run=["step", f"regs 1 3", f"regs 20 {n}", "step", f"regs {last + 1} 5", "step", "vst", "dbst", "dump"]))
U16 = [(26, [], "kt_fn"), (27, [], "kt_fn"), (0, ["op4 String8 0 2 0 0 abc"], "kt_fn"), (3, ["op Integer 42 2 0"], "kt_fn"), (19, [], "kt_fn"), (22, [], "kt_fn"),
       (25, [], "kt_fn"), (15, ["op4 String8 0 2 0 0 abc"], "kt_fn"), (4, ["op4 String8 0 2 0 0 hey"], "kt_fn")]
ops, last = fn_calls(U16)
case("Function in a UTF-16 database: results are in the database's encoding",
     prog(ops + [f"op ResultRow 20 {last - 19} 0", "op Halt 0 0 0"], last, pre=["enc 2"],
          run=["step", f"regs 20 {last - 19}"]))
for mode, setx, what in ((6, [], "sqlite3_result_error"), (7, [], "sqlite3_result_error_code with no result"),
                         (8, [], "sqlite3_result_error_toobig"), (9, [], "sqlite3_result_error_nomem"),
                         (20, [], "sqlite3_result_error of seven bytes of a message"),
                         (23, [], "sqlite3_result_error, then sqlite3_result_error_code"),
                         (29, [], "a result, then sqlite3_result_error_nomem"),
                         (11, ["op Integer 5 2 0"], "nothing: sqlite3_result_subtype by a function not declared to")):
    case(f"Function fails: {what}",
         prog([f"op Integer {mode} 1 0"] + setx + ["funccall 0 1 3 2 kt_fn 0", "op ResultRow 3 1 0", "op Halt 0 0 0"], 3,
              setup=["reg 3 s was3"], run=["step", "regs 3 1", "vst", "dbst"]))
case("Function results past the length limit: text, a copied value and a zero blob are too big",
     prog(["op Integer 25 1 0", "funccall 0 1 3 2 kt_fn 0", "op ResultRow 3 1 0", "op Halt 0 0 0"], 3,
          setup=["limitlen 9"], run=["step", "regs 3 1", "vst", "dbst", "sreset", "limitlen 10", "step", "regs 3 1"]))
for mode, setx in ((0, ["op4 String8 0 2 0 0 0123456789"]), (10, ["op Integer 10 2 0"]), (3, ["op Integer 1234567890 2 0"])):
    case(f"Function result past the length limit (mode {mode})",
         prog([f"op Integer {mode} 1 0"] + setx + ["op Integer 99 4 0", "limitlen 9", "funccall 0 1 3 2 kt_fn 0",
                                                   "op ResultRow 3 1 0", "op Halt 0 0 0"], 4,
              run=["step", "regs 3 1", "vst", "dbst"]))
case("PureFunc is called as Function is",
     prog(["op Integer 99 1 0", "op Integer 7 2 0", "funccall 0 1 3 2 kt_fn 1", "op ResultRow 3 1 0", "op Halt 0 0 0"], 3,
          run=["step", "regs 3 1", "dump"]))
case("a result too big once it is converted to the database's UTF-16",
     prog(["op Integer 3 1 0", "op Integer 12345 2 0", "funccall 0 1 3 2 kt_fn 0", "op ResultRow 3 1 0",
           "op Halt 0 0 0"], 3, pre=["enc 2"], setup=["limitlen 9"], run=["step", "regs 3 1", "vst", "dbst"]))
case("a result that cannot be copied: sqlite3_result_blob out of memory",
     prog(["op Integer 4 1 0", "op4 String8 0 2 0 0 hey", "funccall 0 1 3 2 kt_fn 0", "op ResultRow 3 1 0",
           "op Halt 0 0 0"], 3, setup=["heaplimit 1"], run=["step", "heaplimit 0", "regs 3 1", "vst", "dbst"]))
case("aux data of argument 1 belongs to its call; of argument -1, to the statement",
     prog(["op Integer 13 1 0", "op Integer 5 2 0", "funccall 2 1 3 2 kt_fn 0", "op Integer 6 2 0",
           "funccall 2 1 4 2 kt_fn 0", "op Integer 21 1 0", "op Integer 7 2 0", "funccall 0 1 5 2 kt_fn 0",
           "op Integer 8 2 0", "funccall 0 1 6 2 kt_fn 0", "op ResultRow 3 4 0", "op Halt 0 0 0"], 6,
          run=["step", "regs 3 4", "auxlist", "step", "auxlist", "sreset", "auxlist"]))
case("sqlite3_set_auxdata over aux data that is there: its destructor runs; another call's is its own",
     prog(["op Integer 2 6 0", "op Integer 28 1 0", "op Integer 5 2 0", "funccall 2 1 3 2 kt_fn 0",
           "op Integer 6 2 0", "funccall 2 1 4 2 kt_fn 0", "op ResultRow 3 2 0", "op DecrJumpZero 6 @9 0",
           "op Goto 0 @1 0", "op Halt 0 0 0"], 6,
          run=["step", "auxlist", "step", "auxlist", "step", "auxlist", "sreset", "auxlist"]))
# aux data
AUXLOOP = ["op Integer 3 6 0", "op Integer 13 1 0", "op Integer 5 2 0", "funccall {m} 1 3 2 kt_fn 0",
           "op Integer 21 1 0", "op Integer 8 2 0", "funccall 0 1 4 2 kt_fn 0", "op ResultRow 3 2 0",
           "op AddImm 2 1 0", "op DecrJumpZero 6 @11 0", "op Goto 0 @1 0", "op Halt 0 0 0"]
for m in (0, 2, 3):
    case(f"aux data of a Function whose constant-argument mask is {m}: kept for the next call, or deleted at once",
         prog([l.replace("{m}", str(m)) for l in AUXLOOP], 6,
              run=["step", "regs 3 2", "auxlist", "step", "regs 3 2", "auxlist", "step", "regs 3 2", "auxlist", "step",
                   "vst", "auxlist", "sreset", "auxlist"]))
case("aux data that cannot be allocated: its destructor is called at once",
     prog(["op Integer 13 1 0", "op Integer 5 2 0", "funccall 2 1 3 2 kt_fn 0", "op ResultRow 3 1 0",
           "op Halt 0 0 0"], 3, setup=["heaplimit 1"],
          run=["step", "heaplimit 0", "regs 3 1", "vst", "dbst", "auxlist", "counter 4"]))
# aggregates
AGG = ["op Null 0 3 0", "op Integer 5 1 0", "op4func AggStep 0 1 3 kt_sum 1", "chp5 1", "op Integer 7 1 0",
       "op4func AggStep 0 1 3 kt_sum 1", "chp5 1", "op4func AggValue 3 1 4 kt_sum 1", "op ResultRow 3 2 0",
       "op Integer 5 1 0", "op4func AggInverse 1 1 3 kt_sum 1", "chp5 1", "op4func AggValue 3 1 5 kt_sum 1",
       "op4func AggFinal 3 1 0 kt_sum 1", "op ResultRow 3 3 0", "op4func AggFinal 6 1 0 kt_sum 1",
       "op ResultRow 6 1 0", "op Halt 0 0 0"]
case("AggStep, AggValue, AggInverse and AggFinal; AggStep becomes AggStep1 when it first runs; a final of no rows",
     ["new"] + AGG + ["set nMem 6", "ready", "dump", "step", "regs 3 2", "dump", "step", "regs 3 3", "step", "regs 6 1",
                      "step", "vst", "end"])
case("aggregates in a UTF-16 database: a text result is converted",
     prog(["op Null 0 3 0", "op Integer 777 1 0", "op4func AggStep 0 1 3 kt_sum 1", "chp5 1",
           "op4func AggValue 0 1 4 kt_sum 1", "op4func AggFinal 3 1 0 kt_sum 1", "op ResultRow 3 2 0",
           "op Halt 0 0 0"], 4, pre=["enc 2"], run=["step", "regs 3 2"]))
case("an aggregate's register released before its final: the final runs then, and the step starts again",
     prog(["op Null 0 3 0", "op Integer 5 1 0", "op4func AggStep 0 1 3 kt_sum 1", "chp5 1", "op ResultRow 3 1 0",
           "op Integer 7 1 0", "op Null 0 3 0", "op4func AggStep 0 1 3 kt_sum 1", "chp5 1",
           "op4func AggFinal 3 1 0 kt_sum 1", "op ResultRow 3 1 0", "op Integer 7 3 0", "op4func AggStep 0 1 3 kt_sum 1",
           "chp5 1", "op ResultRow 3 1 0", "op Halt 0 0 0"], 3,
          run=["step", "regs 3 1", "step", "regs 3 1", "step", "regs 3 1", "step", "vst", "counter 4"]))
case("aux data set by an aggregate's step: kept with the step's address",
     prog(["op Null 0 3 0", "op Integer 2 6 0", "op4func AggStep 0 4 3 kt_fn 2", "chp5 2", "op ResultRow 3 1 0",
           "op DecrJumpZero 6 @6 0", "op Goto 0 @2 0", "op Halt 0 0 0"], 6,
          setup=["reg 4 i 13", "reg 5 i 9"], run=["step", "regs 3 1", "auxlist", "step", "regs 3 1", "auxlist",
                                                  "step", "vst"]))
case("an aggregate's step fails, and the statement runs again: the context starts without the error",
     prog(["op Null 0 3 0", "op4func AggStep 0 1 3 kt_sum 1", "chp5 1", "op4func AggFinal 3 1 0 kt_sum 1",
           "op ResultRow 3 1 0", "op Halt 0 0 0"], 3,
          setup=["reg 1 s err"], run=["step", "vst", "sreset", "reg 1 i 6", "step", "regs 3 1", "vst"]))
case("an aggregate's step without a result: sqlite3_result_error_code(0) after a skip leaves the CollSeq's register",
     prog(["op Null 0 3 0", "op Integer 0 6 0", "op4 String8 0 1 0 0 skip", "op4coll CollSeq 6 0 0 BINARY",
           "op4func AggStep 0 1 3 kt_sum 1", "chp5 1", "op ResultRow 6 1 0", "op Integer 0 6 0",
           "op4 String8 0 1 0 0 zero", "op4coll CollSeq 6 0 0 BINARY", "op4func AggStep 0 1 3 kt_sum 1", "chp5 1",
           "op Integer 4 1 0", "op4func AggStep 0 1 3 kt_sum 1", "chp5 1", "op4func AggFinal 3 1 0 kt_sum 1",
           "op ResultRow 3 4 0", "op Halt 0 0 0"], 6, run=["step", "regs 6 1", "step", "regs 3 4", "vst"]))
case("a skip, then sqlite3_result_error_code(0) at the same step: the skip is not repeated",
     prog(["op Null 0 3 0", "op4coll CollSeq 6 0 0 BINARY", "op4func AggStep 0 1 3 kt_sum 1", "chp5 1",
           "op ResultRow 6 1 0", "op Goto 0 @1 0"], 6,
          setup=["reg 1 s skip"], run=["step", "regs 6 1", "reg 1 s zero", "step", "regs 6 1", "reg 1 i 5", "step",
                                       "regs 3 1"]))
case("AggValue of a register that holds no aggregate: the value function's context sets it NULL",
     prog(["op Integer 5 3 0", "op Integer 9 4 0", "op4func AggValue 3 1 4 kt_sum 1", "op ResultRow 3 2 0",
           "op Halt 0 0 0"], 4, run=["step", "regs 3 2"]))
case("an aggregate's context in a register that held a long string: the bytes are zeroed",
     prog(["op Null 0 3 0", "op Integer 5 1 0", "op4func AggStep 0 1 3 kt_sum 1", "chp5 1", "op ResultRow 3 1 0",
           "op4func AggFinal 3 1 0 kt_sum 1", "op ResultRow 3 1 0", "op Halt 0 0 0"], 3,
          setup=["reg 3 s 0123456789abcdefghijklmnopqrstuvwxyz"], run=["step", "regs 3 1", "step", "regs 3 1"]))
case("an aggregate whose value and final set no result: NULL",
     prog(["op Null 0 3 0", "op Integer 555 1 0", "op4func AggStep 0 1 3 kt_sum 1", "chp5 1", "op Integer 9 4 0",
           "op4func AggValue 3 1 4 kt_sum 1", "op4func AggFinal 3 1 0 kt_sum 1", "op ResultRow 3 2 0",
           "op Halt 0 0 0"], 4, run=["step", "regs 3 2"]))
for word, what in (("err", "sqlite3_result_error"), ("nomem", "sqlite3_result_error_nomem"),
                   ("code", "sqlite3_result_error_code")):
    case(f"an aggregate's step fails: {what}",
         prog(["op Null 0 3 0", "op Integer 5 1 0", "op4func AggStep 0 1 3 kt_sum 1", "chp5 1",
               f"op4 String8 0 1 0 0 {word}", "op4func AggStep 0 1 3 kt_sum 1", "chp5 1",
               "op4func AggFinal 3 1 0 kt_sum 1", "op ResultRow 3 1 0", "op Halt 0 0 0"], 3,
              run=["step", "regs 3 1", "vst", "dbst", "sreset", "regs 3 1"]))
case("an aggregate's step that skips: the CollSeq before it gets 1 in its register",
     prog(["op Null 0 3 0", "op Integer 0 6 0", "op4 String8 0 1 0 0 skip", "op4coll CollSeq 6 0 0 BINARY",
           "op4func AggStep 0 1 3 kt_sum 1", "chp5 1", "op Integer 4 1 0", "op4coll CollSeq 0 0 0 BINARY",
           "op4func AggStep 0 1 3 kt_sum 1", "chp5 1", "op4func AggFinal 3 1 0 kt_sum 1", "op ResultRow 3 4 0",
           "op Halt 0 0 0"], 6, run=["step", "regs 3 4"]))
for v, op in ((666, "AggFinal 3 1 0"), (666, "AggValue 3 1 4")):
    case(f"an aggregate's final fails ({op.split()[0]})",
         prog(["op Null 0 3 0", f"op Integer {v} 1 0", "op4func AggStep 0 1 3 kt_sum 1", "chp5 1",
               f"op4func {op} kt_sum 1", "op ResultRow 3 2 0", "op Halt 0 0 0"], 4,
              run=["step", "regs 3 2", "vst", "dbst"]))
for lim, what in ((100, "its context"), (120, "the bytes of its aggregate context")):
    case(f"an aggregate's step that cannot allocate {what}",
         prog(["op Null 0 3 0", "op Integer 5 1 0", "op4func AggStep 0 1 3 kt_sum 1", "chp5 1",
               "op4func AggFinal 3 1 0 kt_sum 1", "op ResultRow 3 1 0", "op Halt 0 0 0"], 3,
              setup=[f"heaplimit {lim}"], run=["step", "heaplimit 0", "regs 3 1", "vst", "dbst", "counter 4"]))
for lim in (128, 129):
    case(f"the context of an aggregate step of three arguments is charged 128 bytes: heap room of {lim}",
         prog(["op Null 0 3 0", "op4func AggStep 0 4 3 kt_fn 3", "chp5 3", "op ResultRow 3 1 0", "op Halt 0 0 0"], 6,
              setup=["reg 4 i 99", f"heaplimit {lim}"], run=["step", "heaplimit 0", "vst", "regs 3 1"]))

if __name__ == "__main__":
    def cstr(lines):
        out, cur = [], ""
        for l in lines[:-1]:
            piece = l.replace("\\", "\\\\") + "\\n"
            if len(cur) + len(piece) > 104:
                out.append(cur); cur = ""
            cur += piece
        last = lines[-1].replace("\\", "\\\\")
        if len(cur) + len(last) > 104:
            out.append(cur); cur = ""
        out.append(cur + last)
        return "\n".join('    "' + o + '"' for o in out) + ","
    text = "".join(f"    /* {c} */\n{cstr(l)}\n" for c, l in cases)
    s = KAT.read_text()
    if END in s:
        a = s.index("    /* ---- the interpreter: sqlite3Step over programs"); b = s.index(END) + len(END)
        s = s[:a] + s[b:]
    anchor = "  };\n  int i;\n  if( sqlite3_open(\":memory:\", &kvDb)!=SQLITE_OK )"
    assert s.count(anchor) == 1
    s = s.replace(anchor, BEGIN + text + END + anchor)
    KAT.write_text(s)
    print(len(cases), "cases,", sum(len(l) for _, l in cases), "commands")
