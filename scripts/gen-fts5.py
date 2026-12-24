#!/usr/bin/env python3
"""Generate the tables of FTS5 from the pinned amalgamation (decision 0018).

Writes packages/sqlite/ext/fts5/tables.lphc: the LALR(1) tables that lemon made of fts5parse.y (fts5parse.c), and the
Unicode tables that mkunicode.tcl made (fts5_unicode2.c), both of SQLite 3.46.0. Run after oracle/fetch.sh:
python3 scripts/gen-fts5.py
"""
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC = (ROOT / "oracle/vendor/sqlite3.c").read_text(errors="replace")
OUT = ROOT / "packages/sqlite/ext/fts5/tables.lphc"

a = SRC.index("Begin file fts5.c")
FTS5 = SRC[a:SRC.index("End of fts5.c", a)]


def strip(s: str) -> str:
    return re.sub(r"/\*.*?\*/", "", s, flags=re.S)


def body(name: str) -> str:
    return strip(re.search(r"\b" + name + r"\[\d*\]\s*=\s*\{(.*?)\n\s*\};", FTS5, re.S).group(1))


def ints(name: str) -> list:
    return [x.strip() for x in body(name).split(",") if x.strip()]


def wrap(values: list, indent: str = "    ", width: int = 116) -> str:
    lines, cur = [], indent
    for v in values:
        piece = v + ", "
        if len(cur) + len(piece) > width:
            lines.append(cur.rstrip())
            cur = indent
        cur += piece
    lines.append(cur.rstrip().rstrip(","))
    return "\n".join(lines)


def char(s: str) -> str:
    """The value of one entry of aChar[]: a character, and HIBIT for one that only bComplex removes."""
    m = re.fullmatch(r"'(\\0|.)'(\|HIBIT)?", s.replace(" ", ""))
    return str((0 if m.group(1) == "\\0" else ord(m.group(1))) | (0x80 if m.group(2) else 0))


def define(name: str) -> str:
    return re.search(r"^#define " + name + r"\s+\(?(-?\d+)\)?\s*$", FTS5, re.M).group(1)


entries = re.findall(r"\{\s*(\d+),\s*(\d+),\s*(\d+)\s*\}", body("aEntry"))
chars = [char(x) for x in ints("aChar")]

TABLES = [
    ("fts5yy_action", "YY_ACTION", ints("fts5yy_action"), "The action for a state and lookahead"),
    ("fts5yy_lookahead", "YY_LOOKAHEAD", ints("fts5yy_lookahead"), "The lookahead of each entry of YY_ACTION"),
    ("fts5yy_shift_ofst", "YY_SHIFT_OFST", ints("fts5yy_shift_ofst"), "Where a state's terminal actions start"),
    ("fts5yy_reduce_ofst", "YY_REDUCE_OFST", ints("fts5yy_reduce_ofst"), "Where a state's nonterminal actions start"),
    ("fts5yy_default", "YY_DEFAULT", ints("fts5yy_default"), "A state's action when the lookahead has none"),
    ("fts5yyRuleInfoLhs", "YY_RULE_INFO_LHS", ints("fts5yyRuleInfoLhs"), "The symbol that each rule makes"),
    ("fts5yyRuleInfoNRhs", "YY_RULE_INFO_NRHS", ints("fts5yyRuleInfoNRhs"), "Minus the number of symbols it takes"),
    ("aDia", "UNICODE_DIA", ints("aDia"),
     "Ranges of letters with a diacritic: the first one << 3, plus the number of others"),
    ("aChar", "UNICODE_CHAR", chars, "The letter without it, and 0x80 if only remove_diacritics=2 removes it"),
    ("aEntry[].iCode", "FOLD_CODE", [e[0] for e in entries], "Ranges to fold to lower case: the first codepoint"),
    ("aEntry[].flags", "FOLD_FLAGS", [e[1] for e in entries],
     "The index in FOLD_OFF << 1, plus 1 if only every second codepoint of the range is folded"),
    ("aEntry[].nRange", "FOLD_RANGE", [e[2] for e in entries], "The number of codepoints of the range"),
    ("aiOff", "FOLD_OFF", ints("aiOff"), "What folding adds to a codepoint, modulo 0x10000"),
    ("aFts5UnicodeBlock", "UNICODE_BLOCK", ints("aFts5UnicodeBlock"),
     "The index in UNICODE_MAP of the first entry of each block of 0x10000 codepoints"),
    ("aFts5UnicodeMap", "UNICODE_MAP", ints("aFts5UnicodeMap"), "Ranges of one category: the first codepoint"),
    ("aFts5UnicodeData", "UNICODE_DATA", ints("aFts5UnicodeData"),
     "The number of codepoints of the range << 5, plus the category"),
]

lines = [
    "@mode(host.native)",
    "",
    "# sqlite.ext.fts5.tables: the tables of FTS5 (SQLite 3.46.0): lemon's LALR(1) tables for fts5parse.y (fts5parse.c)",
    "# and the Unicode tables of fts5_unicode2.c. Generated from the amalgamation by scripts/gen-fts5.py; do not edit by",
    "# hand.",
    "",
]
for name, doc in [
        ("YYSTACKDEPTH", "The size of the parser's stack, which does not grow"),
        ("YY_MAX_SHIFT", "Actions up to here shift into that state"),
        ("YY_MIN_SHIFTREDUCE", "Actions from here to YY_MAX_SHIFTREDUCE shift, then reduce by rule (action - this)"),
        ("YY_MAX_SHIFTREDUCE", ""),
        ("YY_ERROR_ACTION", "A syntax error"),
        ("YY_ACCEPT_ACTION", "The input is accepted"),
        ("YY_NO_ACTION", "No action (a hole in the table)"),
        ("YY_MIN_REDUCE", "Actions from here on reduce by rule (action - this)")]:
    if doc:
        lines.append(f"# {doc}")
    lines.append(f"pub const {name}: int = {define('fts5' + name)};")
lines.append("")
for cname, lname, vals, doc in TABLES:
    lines += [f"# {doc}", f"# C: {cname}", f"pub const {lname}: list[int] = [", wrap(vals), "];", ""]

assert len(ints("aFts5UnicodeMap")) == len(ints("aFts5UnicodeData"))
assert len(ints("aDia")) == len(chars)
OUT.write_text("\n".join(lines).rstrip() + "\n")
print("wrote ext/fts5/tables.lphc (" + ", ".join(f"{n} {len(v)}" for _, n, v, _ in TABLES) + ")")
