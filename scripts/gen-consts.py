#!/usr/bin/env python3
"""Generate packages/sqlite/consts.lphc from the integer #defines of oracle/vendor/sqlite3.h.

Takes plain integer defines and the extended-code form (SQLITE_X | (n<<8)); skips everything else.
Run after oracle/fetch.sh: python3 scripts/gen-consts.py
"""
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parent.parent
header = (ROOT / "oracle/vendor/sqlite3.h").read_text()
PLAIN = re.compile(r"-?\d+|0x[0-9a-fA-F]+")
EXTENDED = re.compile(r"\(\s*(SQLITE_[A-Z0-9_]+)\s*\|\s*\((\d+)\s*<<\s*(\d+)\)\s*\)")
SKIP = {"SQLITE_VERSION_NUMBER"}  # sqlite.version has it

known = {}
lines = [
    "@mode(host.native)",
    "",
    "# sqlite.consts: the integer constants of sqlite3.h (SQLite 3.46.0), under their C names.",
    "# Generated from oracle/vendor/sqlite3.h by scripts/gen-consts.py; do not edit by hand.",
    "",
]
for m in re.finditer(r"^#\s*define\s+(SQLITE_[A-Z0-9_]+)\s+(.+?)\s*(?:/\*.*)?$", header, re.M):
    name, src = m.group(1), m.group(2).strip()
    if name in known:
        continue
    if PLAIN.fullmatch(src):
        value, note = int(src, 0), ""
    else:
        ext = EXTENDED.fullmatch(src)
        if not ext or ext.group(1) not in known:
            continue
        value = known[ext.group(1)] | (int(ext.group(2)) << int(ext.group(3)))
        note = f"   # {src}"
    known[name] = value
    if name not in SKIP:
        lines.append(f"pub const {name}: int = {value};{note}")
(ROOT / "packages/sqlite/consts.lphc").write_text("\n".join(lines) + "\n")
print(f"wrote packages/sqlite/consts.lphc ({len(lines) - 5} constants)")
