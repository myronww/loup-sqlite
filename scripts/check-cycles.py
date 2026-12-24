#!/usr/bin/env python3
"""Check that the modules of packages/ do not import each other in a circle.

Loup refuses a circle of two or three modules, but not always a longer one, and then the native compiler leaves the
modules on it and behind it out of its order: functions of one name in two of them are merged, and calls go to the wrong
one, without a word (ask B17).

    python3 scripts/check-cycles.py                 # exit 0 when there is none
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent / "packages"


def main() -> int:
    imports = {}
    for path in ROOT.rglob("*"):
        if path.suffix in (".lphc", ".loup", ".lpscr"):
            name = ".".join(path.relative_to(ROOT).with_suffix("").parts)
            imports[name] = set(re.findall(r"^from ([\w.]+) import", path.read_text(), re.M))
    # Take away what imports nothing that is left, until nothing changes. What stays is on a circle or imports one.
    left = {name: {m for m in modules if m in imports} for name, modules in imports.items()}
    while True:
        done = {name for name, modules in left.items() if not modules}
        if not done:
            break
        left = {name: modules - done for name, modules in left.items() if name not in done}
    # The same from the other side, which leaves the circles and what is between them.
    while True:
        used = set().union(*left.values()) if left else set()
        if all(name in used for name in left):
            break
        left = {name: modules for name, modules in left.items() if name in used}
    for name, modules in sorted(left.items()):
        print(f"{name} imports {', '.join(sorted(modules))}")
    return 1 if left else 0


if __name__ == "__main__":
    sys.exit(main())
