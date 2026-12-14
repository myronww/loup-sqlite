#!/usr/bin/env python3
"""Generate the parser's tables from the pinned amalgamation (decision 0006).

Writes packages/sqlite/parse/parsetables.lphc: lemon's LALR(1) tables for parse.y of SQLite 3.46.0 (yy_action,
yy_lookahead, yy_shift_ofst, yy_reduce_ofst, yy_default, yyRuleInfoLhs, yyRuleInfoNRhs), its YY* constants,
and the symbol and rule names lemon emits for tracing. The fallback table is in parse/tokens.lphc
(scripts/gen-keywordhash.py). Run after oracle/fetch.sh: python3 scripts/gen-parser.py
"""
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC = (ROOT / "oracle/vendor/sqlite3.c").read_text(errors="replace")
OUT = ROOT / "packages/sqlite/parse/parsetables.lphc"

a = SRC.index("Begin file parse.c")
PARSE = SRC[a:SRC.index("End of parse.c", a)]


def c_body(name: str) -> str:
    m = re.search(r"\b" + name + r"\[\d*\]\s*=\s*\{(.*?)\};", PARSE, re.S)
    return m.group(1)


def c_array(name: str) -> list:
    body = re.sub(r"/\*.*?\*/", "", c_body(name), flags=re.S)
    return [x.strip() for x in body.split(",") if x.strip()]


def c_strings(name: str) -> list:
    return re.findall(r'"((?:[^"\\]|\\.)*)"', re.sub(r"/\*.*?\*/", "", c_body(name), flags=re.S))


def define(name: str) -> str:
    m = re.search(r"^#define " + name + r"\s+\(?(-?\d+)\)?\s*$", PARSE, re.M)
    return m.group(1)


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


CONSTS = [
    ("YYNOCODE", "One more than the largest symbol code"),
    ("YYWILDCARD", "The symbol that matches any token where no other action applies (ANY)"),
    ("YYSTACKDEPTH", "The parser stack's first size; it grows from there (YYDYNSTACK)"),
    ("YYNSTATE", "The number of states"),
    ("YYNRULE", "The number of rules"),
    ("YYNRULE_WITH_ACTION", "Rules numbered below this have an action"),
    ("YYNTOKEN", "The number of terminal symbols"),
    ("YY_MAX_SHIFT", "Actions up to here shift into that state"),
    ("YY_MIN_SHIFTREDUCE", "Actions from here to YY_MAX_SHIFTREDUCE shift, then reduce by rule (action - this)"),
    ("YY_MAX_SHIFTREDUCE", ""),
    ("YY_ERROR_ACTION", "A syntax error"),
    ("YY_ACCEPT_ACTION", "The input is accepted"),
    ("YY_NO_ACTION", "No action (a hole in the table)"),
    ("YY_MIN_REDUCE", "Actions from here to YY_MAX_REDUCE reduce by rule (action - this)"),
    ("YY_MAX_REDUCE", ""),
    ("YY_MIN_DSTRCTR", "Symbols from here to YY_MAX_DSTRCTR have a destructor"),
    ("YY_MAX_DSTRCTR", ""),
    ("YY_ACTTAB_COUNT", "The number of entries in yy_action"),
    ("YY_SHIFT_COUNT", "The largest state with an entry in yy_shift_ofst"),
    ("YY_REDUCE_COUNT", "The largest state with an entry in yy_reduce_ofst"),
]

TABLES = [
    ("yy_action", "YY_ACTION", "The action for a state and lookahead, at the state's offset plus the lookahead"),
    ("yy_lookahead", "YY_LOOKAHEAD", "The lookahead each yy_action entry belongs to (it is valid only if equal)"),
    ("yy_shift_ofst", "YY_SHIFT_OFST", "For each state, where its terminal actions start in yy_action"),
    ("yy_reduce_ofst", "YY_REDUCE_OFST", "For each state, where its nonterminal (goto) actions start in yy_action"),
    ("yy_default", "YY_DEFAULT", "For each state, the action when the lookahead has none"),
    ("yyRuleInfoLhs", "YY_RULE_INFO_LHS", "For each rule, the symbol on its left-hand side"),
    ("yyRuleInfoNRhs", "YY_RULE_INFO_NRHS", "For each rule, minus the number of symbols on its right-hand side"),
]

lines = [
    "@mode(host.native)",
    "",
    "# sqlite.parse.parsetables: lemon's LALR(1) tables for parse.y of SQLite 3.46.0 (parse.c), the parser's",
    "# automaton state for state (decision 0006). Generated from the amalgamation by scripts/gen-parser.py; do not",
    "# edit by hand.",
    "",
]
for name, doc in CONSTS:
    if doc:
        lines.append(f"# {doc}")
    lines.append(f"pub const {name}: int = {define(name)};")
lines.append("")
for cname, lname, doc in TABLES:
    vals = c_array(cname)
    lines += [f"# {doc}", f"# C: {cname}", f"pub const {lname}: list[int] = [", wrap(vals), "];", ""]

tokens = c_strings("yyTokenName")
rules = c_strings("yyRuleName")
assert len(tokens) == int(define("YYNOCODE")), len(tokens)
assert len(rules) == int(define("YYNRULE")), len(rules)


def lstr(s: str) -> str:
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


lines += ["# The name of each symbol (for traces and messages).", "# C: yyTokenName",
          "pub const YY_TOKEN_NAME: list[string] = [", wrap([lstr(t) for t in tokens]), "];", ""]
lines += ["# The text of each rule (for traces and messages).", "# C: yyRuleName",
          "pub const YY_RULE_NAME: list[string] = ["]
lines += [f"    {lstr(r)}," for r in rules[:-1]] + [f"    {lstr(rules[-1])}", "];"]

OUT.write_text("\n".join(lines) + "\n")
print(f"wrote parse/parsetables.lphc ({len(c_array('yy_action'))} actions, {len(rules)} rules, "
      f"{len(tokens)} symbols)")
