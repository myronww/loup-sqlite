#!/usr/bin/env python3
"""Find methods whose name keeps the native build from releasing lists (ask B22).

Loup 1.36.1 decides whether a call through an interface, or of an overridden method, lends its lists, strings and dicts
by the bare name of the method: every method of that name, in every class of the program, must have the same number of
parameters and such a type in the same place. Otherwise the caller never releases what it passes. This lists the methods
that an interface declares or a class overrides, that take a list, and that share their name with a method that differs.

Usage: scripts/check-method-names.py        exit code 1 if there are any
"""

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
PACKAGES = ROOT / "packages"
BLOCK = re.compile(r"^(?:pub |abstract |final )*(class|interface) (\w+)")
METHOD = re.compile(r"^ +((?:pub |override |safe |modifier |static |abstract )*)func (\w+)(?:\[[^\]]*\])?\(")
# The interface of the drivers of loup.db, which shares these with the client and with the engine.
KNOWN = {"connect", "execute", "open", "query"}
COUNTED = re.compile(r"^(list\[|dict\[|string\b)")


def parameters(text: str) -> list[str]:
    """The types of the parameters in text, which begins behind the opening parenthesis."""
    types, depth, start = [], 0, 0
    for i, c in enumerate(text):
        if c in "([" or c == "{":
            depth += 1
        elif c in ")]" or c == "}" or (c == "," and depth == 0):
            if c != "," and depth > 0:
                depth -= 1
                continue
            part = text[start:i].strip()
            if part:
                types.append(re.sub(r"\s+", " ", part.split(":", 1)[-1]).strip())
            start = i + 1
            if c != ",":
                break
    return types


def main() -> int:
    methods: dict[str, list[tuple[str, list[str], bool]]] = {}
    for path in sorted(PACKAGES.rglob("*.lphc")):
        text = path.read_text()
        kind, offset = "", 0
        for line in text.splitlines(keepends=True):
            if m := BLOCK.match(line):
                kind = m[1]
            elif line[:1] == "}" or re.match(r"(pub |safe )*func ", line):
                kind = ""
            elif kind and (m := METHOD.match(line)):
                types = parameters(text[offset + m.end():])
                virtual = kind == "interface" or "override" in m[1]
                n = text.count("\n", 0, offset) + 1
                methods.setdefault(m[2], []).append((f"{path.relative_to(ROOT)}:{n}", types, virtual))
            offset += len(line)
    bad = 0
    for name, all_ in sorted(methods.items()):
        lists = {i for _, t, virtual in all_ if virtual for i, x in enumerate(t) if COUNTED.match(x)}
        if not lists or name in KNOWN:
            continue
        arities = {len(t) for _, t, _ in all_}
        if len(arities) == 1 and all(COUNTED.match(t[i]) for _, t, _ in all_ for i in lists):
            continue
        bad += 1
        print(f"{name}:")
        for where, types, _ in all_:
            print(f"    {where} ({', '.join(types)})")
    print(f"check-method-names: {bad} names that keep lists from being released")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
