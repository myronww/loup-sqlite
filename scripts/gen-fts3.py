#!/usr/bin/env python3
"""Generate the Unicode table of FTS3 from the pinned amalgamation (decision 0021).

Writes packages/sqlite/ext/fts3/tables.lphc: the codepoints that are no letters or numbers, which mkunicode.tcl put into
fts3_unicode2.c (SQLite 3.46.0). The other tables of that file are those of FTS5, which scripts/gen-fts5.py writes; this
checks that they are. Run after oracle/fetch.sh: python3 scripts/gen-fts3.py
"""
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC = (ROOT / "oracle/vendor/sqlite3.c").read_text(errors="replace")
OUT = ROOT / "packages/sqlite/ext/fts3/tables.lphc"

a = SRC.index("Begin file fts3_unicode2.c")
FTS3 = SRC[a:SRC.index("End of fts3_unicode2.c", a)]
FTS5 = SRC[SRC.index("static int fts5_remove_diacritic"):]


def body(src: str, name: str) -> str:
    return re.sub(r"\s", "", re.search(r"\b" + name + r"\[\d*\]\s*=\s*\{(.*?)\n\s*\};", src, re.S).group(1))


for name in ("aDia", "aChar", "aiOff"):
    assert body(FTS3, name) == body(FTS5, name), name
FOLD = r"TableEntry \{[^}]*\} aEntry\[\] = \{(.*?)\n\s*\};"
assert re.search(FOLD, FTS3, re.S).group(1).split() == re.search(FOLD, FTS5, re.S).group(1).split()

entries = [int(x, 16) for x in body(FTS3, "aEntry").rstrip(",").split(",")]
lines = [
    "@mode(host.native)",
    "",
    "# sqlite.ext.fts3.tables: the table of fts3_unicode2.c (SQLite 3.46.0) that FTS5 does not have. Generated from the",
    "# amalgamation by scripts/gen-fts3.py; do not edit by hand.",
    "",
    "# Ranges of codepoints that are neither letters nor numbers: the first one << 10, plus the size of the range",
    "# C: aEntry of sqlite3FtsUnicodeIsalnum",
    "pub const UNICODE_NOT_ALNUM: list[int] = [",
]
cur = "   "
for e in entries:
    piece = f" {e},"
    if len(cur) + len(piece) > 116:
        lines.append(cur)
        cur = "   "
    cur += piece
lines += [cur.rstrip(","), "];"]
OUT.write_text("\n".join(lines) + "\n")
print(f"wrote ext/fts3/tables.lphc ({len(entries)} ranges)")
