#!/usr/bin/env python3
"""Generate the parser token codes and the keyword hash from the pinned amalgamation.

Writes:
  packages/sqlite/parse/tokens.lphc       the TK_* codes of parse.h, and parse.c's fallback table
  packages/sqlite/parse/keywordhash.lphc  keywordhash.h: its tables and keywordCode

Both C files are generated in SQLite too (by lemon and tool/mkkeywordhash.c); this copies their output, so the
port uses exactly the hash and codes of 3.46.0. Run after oracle/fetch.sh: python3 scripts/gen-keywordhash.py
"""
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC = (ROOT / "oracle/vendor/sqlite3.c").read_text(errors="replace")
OUT = ROOT / "packages/sqlite/parse"


def section(begin: str, end: str) -> str:
    a = SRC.index(begin)
    return SRC[a:SRC.index(end, a)]


def c_array(text: str, name: str) -> list:
    m = re.search(r"\b" + name + r"\[\d*\]\s*=\s*\{(.*?)\};", text, re.S)
    body = re.sub(r"/\*.*?\*/", "", m.group(1), flags=re.S)
    return [x.strip() for x in body.split(",") if x.strip()]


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


# parse.h: the token codes
parse_h = section("Begin file parse.h", "End of parse.h")
tokens = re.findall(r"^#define (TK_\w+)\s+(\d+)\s*$", parse_h, re.M)
lines = [
    "@mode(host.native)",
    "",
    "# sqlite.parse.tokens: the parser's token codes (parse.h of SQLite 3.46.0, generated there by lemon).",
    "# Generated from the amalgamation by scripts/gen-keywordhash.py; do not edit by hand.",
    "",
]
lines += [f"pub const {n}: int = {v};" for n, v in tokens]
# parse.c: lemon's %fallback table, for sqlite3ParserFallback
fallback = c_array(section("Begin file parse.c", "End of parse.c"), "yyFallback")
lines += [
    "",
    "# For each token code, the token the parser takes it as when it cannot use it (0: none): keywords that may",
    "# serve as identifiers fall back to TK_ID.",
    "# C: yyFallback (parse.c)",
    "const YY_FALLBACK: list[int] = [",
    wrap(fallback),
    "];",
    "",
    "# C: sqlite3ParserFallback",
    "pub func parserFallback(iToken: int): int {",
    "    return YY_FALLBACK[iToken];",
    "}",
]
(OUT).mkdir(parents=True, exist_ok=True)
(OUT / "tokens.lphc").write_text("\n".join(lines) + "\n")

# keywordhash.h
kw = section("Begin file keywordhash.h", "End of keywordhash.h")
text = "".join(ch.strip("'") for ch in c_array(kw, "zKWText"))
ak_hash = c_array(kw, "aKWHash")
ak_next = c_array(kw, "aKWNext")
ak_len = c_array(kw, "aKWLen")
ak_off = c_array(kw, "aKWOffset")
ak_code = c_array(kw, "aKWCode")
n_keyword = int(re.search(r"#define SQLITE_N_KEYWORD (\d+)", kw).group(1))
hash_mod = int(re.search(r"\^ n\*1\) % (\d+);", kw).group(1))
assert len(ak_hash) == hash_mod and len(ak_next) == len(ak_len) == len(ak_off) == len(ak_code) == n_keyword + 1
# The codes as numbers: a const list of imported consts does not evaluate in Loup 1.36.1.
tk = dict(tokens)
ak_code_num = [tk[c] if c.startswith("TK_") else c for c in ak_code]

out = f'''@mode(host.native)

# Port of keywordhash.h (SQLite 3.46.0 amalgamation; generated there by tool/mkkeywordhash.c): decides whether an
# identifier is an SQL keyword, and which token it is.
#
# Generated from the amalgamation by scripts/gen-keywordhash.py; do not edit by hand. The tables are C's, so the
# hash, its collision chains and the keyword order (sqlite3_keyword_name) are exactly 3.46.0's.
# Left out: the EBCDIC variant.

from sqlite.parse.tokens import (TK_ID);
from sqlite.util.bytes import (ByteBuf, getByte);
from sqlite.util.ctype import (toLower);

# The keyword text, overlapping: {len(text)} bytes holding all {n_keyword} keywords. ASCII, so string indexes are
# byte indexes. KW_BYTES is the same text as byte values, for matching.
# C: zKWText
const KW_TEXT: string = "{text}";
const KW_BYTES: list[int] = [
{wrap([str(ord(c)) for c in text])}
];

# aKWHash[i] is the hash value for the i-th keyword
# C: aKWHash
const KW_HASH: list[int] = [
{wrap(ak_hash)}
];

# aKWNext[] forms the hash collision chain. If aKWHash[i]==0 then the i-th keyword has no more hash collisions.
# Otherwise, the next keyword with the same hash is aKWHash[i]-1.
# C: aKWNext
const KW_NEXT: list[int] = [
{wrap(ak_next)}
];

# aKWLen[i] is the length (in bytes) of the i-th keyword
# C: aKWLen
const KW_LEN: list[int] = [
{wrap(ak_len)}
];

# aKWOffset[i] is the index into zKWText[] of the start of the text for the i-th keyword.
# C: aKWOffset
const KW_OFFSET: list[int] = [
{wrap(ak_off)}
];

# aKWCode[i] is the parser symbol code for the i-th keyword (the TK_ values of sqlite.parse.tokens)
# C: aKWCode
const KW_CODE: list[int] = [
{wrap(ak_code_num)}
];

# C: SQLITE_N_KEYWORD
pub const N_KEYWORD: int = {n_keyword};

# The byte of the keyword text at index i.
func kwByte(i: int): int {{
    return KW_BYTES[i];
}}

# If z[off, off+n) (n >= 2) is a keyword, its token code; else 0.
# C: keywordCode (returns n and writes *pType; here the code, or 0 when *pType would be left alone)
func keywordCode(z: ByteBuf, off: int, n: int): int {{
    let c0 = toLower(getByte(z, off));
    let c1 = toLower(getByte(z, off + n - 1));
    var i = KW_HASH[((c0 * 4) ^ (c1 * 3) ^ (n * 1)) % {hash_mod}];
    while (i > 0) {{
        let next = KW_NEXT[i];
        if (KW_LEN[i] == n) {{
            let k = KW_OFFSET[i];
            # (z[j] & ~0x20) == zKW[j]: an ASCII upper-case match
            if ((getByte(z, off) & 0xDF) == kwByte(k) && (getByte(z, off + 1) & 0xDF) == kwByte(k + 1)) {{
                var j = 2;
                while (j < n && (getByte(z, off + j) & 0xDF) == kwByte(k + j)) {{ j += 1; }}
                if (j >= n) {{ return KW_CODE[i]; }}
            }}
        }}
        i = next;
    }}
    return 0;
}}

# The token code of z[off, off+n): its keyword code, or TK_ID.
# C: sqlite3KeywordCode
pub func keywordCodeOf(z: ByteBuf, off: int, n: int): int {{
    if (n >= 2) {{
        let code = keywordCode(z, off, n);
        if (code != 0) {{ return code; }}
    }}
    return TK_ID;
}}

# The i-th keyword (0 <= i < N_KEYWORD), as its offset and length in the keyword text; None when out of range.
# C: sqlite3_keyword_name
pub func keywordName(i: int): Option[string] {{
    if (i < 0 || i >= N_KEYWORD) {{ return None; }}
    let k = i + 1;
    return Some(KW_TEXT[KW_OFFSET[k] : KW_OFFSET[k] + KW_LEN[k]]);
}}

# C: sqlite3_keyword_count
pub func keywordCount(): int {{
    return N_KEYWORD;
}}

# True if z[off, off+n) is a keyword.
# C: sqlite3_keyword_check
pub func keywordCheck(z: ByteBuf, off: int, n: int): bool {{
    return keywordCodeOf(z, off, n) != TK_ID;
}}
'''
(OUT / "keywordhash.lphc").write_text(out)
print(f"wrote parse/tokens.lphc ({len(tokens)} codes) and parse/keywordhash.lphc ({n_keyword} keywords)")
