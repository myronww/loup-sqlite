#!/usr/bin/env python3
"""Run the sqlite package's unit tests as a native build.

`loup test` runs the tests in the interpreter only, while the port ships as native code, and the two lanes are
separate compilers. This script copies each packages/sqlite/tests/*_test.lpscr into a scratch package as a
host.dual module with public test functions, generates a native main that calls every test_* function, builds it
with `loup build`, and runs it from packages/sqlite (tests read tests/data/ relative to it).

The tests of packages/sqlite/tests/native/ run here only: they need what the interpreter lacks, the system calls of
the unix VFS.

Test files must therefore also be valid host.dual: declarations only at module scope.

    python3 scripts/native-tests.py         # exit 0 when every test passes natively
"""
import os
import pathlib
import re
import shutil
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
PKG = ROOT / "packages" / "sqlite"
WORK = ROOT / ".temp" / "native-tests"
MODS = WORK / "sqlite_native_tests"
LOUP = os.environ.get("LOUP", "loup")


def main() -> int:
    if WORK.exists():
        shutil.rmtree(WORK)
    MODS.mkdir(parents=True)
    tests = []  # (module, function)
    for src in sorted((PKG / "tests").glob("*_test.lpscr")) + sorted((PKG / "tests" / "native").glob("*_test.lpscr")):
        text = src.read_text()
        text = re.sub(r"^@mode\(host\.scripted\)", "@mode(host.dual)", text, count=1, flags=re.M)
        text = re.sub(r"^func (test_\w+)\(\): void", r"pub func \1(): void", text, flags=re.M)
        module = src.stem
        (MODS / f"{module}.loup").write_text(text)
        for fn in re.findall(r"^pub func (test_\w+)\(\): void", text, flags=re.M):
            tests.append((module, fn))

    lines = ["@mode(host.native)", ""]
    for module in sorted({m for m, _ in tests}):
        fns = ", ".join(f for m, f in tests if m == module)
        lines.append(f"from sqlite_native_tests.{module} import ({fns});")
    lines += ["", "func main(): int {", "    var failed = 0;"]
    for module, fn in tests:
        lines += [
            "    try {",
            f"        {fn}();",
            f'        println("PASS  {module}.{fn}");',
            "    } catch (Exception as e) {",
            f'        println(i"FAIL  {module}.{fn}: {{$ e.message $}}");',
            "        failed += 1;",
            "    }",
        ]
    lines += [
        f'    println(i"native: {{$ {len(tests)} - failed $}} passed, {{$ failed $}} failed");',
        "    return if (failed == 0) { 0 } else { 1 };",
        "}",
    ]
    (WORK / "main.loup").write_text("\n".join(lines) + "\n")
    (WORK / "native_tests.lppkg").write_text(
        'name = "native-tests"\nversion = "0.1.0"\n\n[build]\nentry = "main.loup"\n'
        'delivery = "native"\nprofile = "release"\n'
    )

    env = dict(os.environ)
    env["LOUPPATH"] = os.pathsep.join(filter(None, [str(ROOT / "packages"), str(WORK), env.get("LOUPPATH")]))
    build = subprocess.run([LOUP, "build"], cwd=WORK, env=env, capture_output=True, text=True)
    if build.returncode != 0:
        sys.stdout.write(build.stdout + build.stderr)
        print("native-tests: build failed")
        return 1
    return subprocess.run([str(WORK / "native-tests")], cwd=PKG).returncode


if __name__ == "__main__":
    sys.exit(main())
