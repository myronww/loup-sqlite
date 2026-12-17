#!/usr/bin/env python3
"""Generate the VDBE opcode table from the pinned amalgamation.

Writes:
  packages/sqlite/vdbe/opcodes.lphc   opcodes.h (the OP_* numbers, the OPFLG_* properties) and opcodes.c (the names)
  packages/sqlite/vdbe/vdbe.lphc      its dispatch() only: the switch of sqlite3VdbeExec

Both C files are generated in SQLite too (by tool/mkopcodeh.tcl and tool/mkopcodec.tcl); this copies their output,
so the port uses exactly the opcode numbers of 3.46.0, which EXPLAIN shows and the jump-resolution code relies on.

The interpreter has a function for each case of C's switch, with a line "# C: case OP_A, OP_B" above it. Loup's
match takes literal numbers only, so dispatch() is written here, from those lines and the opcode numbers: an
opcode no function names goes to opNotPorted.

Run after oracle/fetch.sh: python3 scripts/gen-opcodes.py
With --check nothing is written: the exit status is 1 if a file is not what would be written.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC = (ROOT / "oracle/vendor/sqlite3.c").read_text(errors="replace")
OUT = ROOT / "packages/sqlite/vdbe/opcodes.lphc"


def section(begin: str, end: str) -> str:
    a = SRC.index(begin)
    return SRC[a:SRC.index(end, a)]


def wrap(values: list, indent: str = "    ", width: int = 112) -> str:
    lines, cur = [], indent
    for v in values:
        piece = v + ", "
        if len(cur) + len(piece) > width:
            lines.append(cur.rstrip())
            cur = indent
        cur += piece
    lines.append(cur.rstrip().rstrip(","))
    return "\n".join(lines)


H = section("Begin file opcodes.h", "End of opcodes.h")
C = section("Begin file opcodes.c", "End of opcodes.c")

ops = []      # (name, number, comment)
for m in re.finditer(r"^#define OP_(\w+)\s+(\d+)(?:\s*/\*(.*?)\*/)?\s*$", H, re.M):
    ops.append((m.group(1), int(m.group(2)), (m.group(3) or "").strip()))
assert [n for _, n, _ in ops] == list(range(len(ops))), "opcode numbers are not 0..N-1"

flags = [(m.group(1), m.group(2), m.group(3).strip())
         for m in re.finditer(r"^#define OPFLG_(\w+)\s+(0x[0-9a-fA-F]+)\s*/\*(.*?)\*/", H, re.M)]
init = re.search(r"#define OPFLG_INITIALIZER \{(.*?)\}", H, re.S).group(1)
props = re.findall(r"0x[0-9a-fA-F]{2}", re.sub(r"/\*.*?\*/", "", init, flags=re.S))
assert len(props) == len(ops), (len(props), len(ops))
mx_jump = int(re.search(r"#define SQLITE_MX_JUMP_OPCODE\s+(\d+)", H).group(1))

names = re.findall(r'/\*\s*(\d+)\s*\*/\s*"(\w+)"', C)
assert [n for _, n in names] == [n for n, _, _ in ops], "opcodes.c names differ from opcodes.h"

out = []
w = out.append
w("@mode(host.native)")
w("")
w("# Port of opcodes.h and opcodes.c (SQLite 3.46.0 amalgamation; generated there by tool/mkopcodeh.tcl and")
w("# tool/mkopcodec.tcl): the numbers, names and properties of the VDBE's opcodes.")
w("#")
w("# Generated from the amalgamation by scripts/gen-opcodes.py; do not edit by hand. The numbers are C's: EXPLAIN")
w("# does not show them, but the jump opcodes are the low ones (up to SQLITE_MX_JUMP_OPCODE), which")
w("# resolveP2Values relies on, and some equal their parser tokens (OP_Eq is TK_EQ), which the code generator")
w("# relies on.")
w("# Left out: the opcode synopses (C: OpHelp, compiled in with SQLITE_ENABLE_EXPLAIN_COMMENTS, which the port's")
w("# profile leaves off).")
w("")
w("# ---- opcodes.h ----")
w("")
width = max(len(n) for n, _, _ in ops)
for name, num, comment in ops:
    line = f"pub const OP_{name}: int = {num};"
    if comment:
        line = f"{line:<{width + 26}}# {comment}"
    w(line)
w("")
w("# The number of opcodes.")
w(f"pub const OP_COUNT: int = {len(ops)};")
w("")
w('# Properties such as "out2" or "jump" that are specified in comments following the "case" for each opcode in')
w("# vdbe.c are encoded into bitvectors as follows:")
for name, val, comment in flags:
    w(f"pub const OPFLG_{name}: int = {val};".ljust(40) + f"# {comment}")
w("")
w("# C: sqlite3OpcodeProperty (vdbeaux.c), initialized with OPFLG_INITIALIZER")
w("const OPCODE_PROPERTY: list[int] = [")
w(wrap(props))
w("];")
w("")
w("# The OPFLG_* properties of an opcode.")
w("# C: sqlite3OpcodeProperty[op]")
w("pub func opcodeProperty(op: int): int {")
w("    return OPCODE_PROPERTY[op];")
w("}")
w("")
w("# The resolveP2Values() routine is able to run faster if it knows the value of the largest JUMP opcode. The")
w("# smaller the maximum JUMP opcode the better, so the mkopcodeh.tcl script that generated the C file strives to")
w("# group all JUMP opcodes together near the beginning of the list.")
w(f"pub const SQLITE_MX_JUMP_OPCODE: int = {mx_jump};   # Maximum JUMP opcode")
w("")
w("# ---- opcodes.c ----")
w("")
w("const OPCODE_NAME: list[string] = [")
w(wrap(['"' + n + '"' for n, _, _ in ops]))
w("];")
w("")
w("# The name of an opcode, as EXPLAIN shows it.")
w("# C: sqlite3OpcodeName")
w("pub func opcodeName(i: int): string {")
w("    return OPCODE_NAME[i];")
w("}")
w("")
w("# The opcode of a name, or -1: for tests and tools (C has no such function).")
w("pub func opcodeByName(zName: string): int {")
w("    var i = 0;")
w("    while (i < OP_COUNT) {")
w("        if (OPCODE_NAME[i] == zName) { return i; }")
w("        i += 1;")
w("    }")
w("    return -1;")
w("}")
CHECK = "--check" in sys.argv[1:]
stale = []


def emit(path: pathlib.Path, text: str, what: str) -> None:
    if path.exists() and path.read_text() == text:
        return
    if CHECK:
        stale.append(str(path.relative_to(ROOT)))
    else:
        path.write_text(text)
        print(f"wrote {path.relative_to(ROOT)} ({what})")


emit(OUT, "\n".join(out) + "\n", f"{len(ops)} opcodes")

# ---- the dispatch of the interpreter ----

VDBE = ROOT / "packages/sqlite/vdbe/vdbe.lphc"
BEGIN = "# ---- dispatch: written by scripts/gen-opcodes.py from the \"# C: case\" lines above; do not edit by hand ----\n"
END = "# ---- end of dispatch ----\n"
if VDBE.exists():
    src = VDBE.read_text()
    number = {n: num for n, num, _ in ops}
    handler = {}
    for m in re.finditer(r"^# C: case (OP_\w+(?:, OP_\w+)*)[^\n]*\n(?:#[^\n]*\n)*safe func (\w+)\(", src, re.M):
        for name in m.group(1).split(", "):
            name = name[3:]
            if name not in number:
                sys.exit(f"gen-opcodes: {m.group(2)} names OP_{name}, which is not an opcode")
            if name in handler:
                sys.exit(f"gen-opcodes: OP_{name} is named by {handler[name]} and {m.group(2)}")
            handler[name] = m.group(2)
    body = ["# C: switch( pOp->opcode ) in sqlite3VdbeExec", "safe func dispatch(x: Exec, pOp: VdbeOp): int {",
            "    match (pOp.opcode) {"]
    for name, num, _ in ops:
        if name in handler:
            arm = f"        {num} => {{ return {handler[name]}(x, pOp); }}"
            body.append(f"{arm:<56}# OP_{name}")
    body += ["        _ => { return opNotPorted(x, pOp); }", "    }", "}", ""]
    a = src.index(BEGIN) + len(BEGIN)
    b = src.index(END, a)
    emit(VDBE, src[:a] + "\n".join(body) + src[b:], f"dispatch of {len(handler)} opcodes")

if stale:
    sys.exit("gen-opcodes: not up to date (run scripts/gen-opcodes.py): " + ", ".join(stale))
