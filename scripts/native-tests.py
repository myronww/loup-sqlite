#!/usr/bin/env python3
"""Run the unit tests of the packages as native builds.

`loup test` runs the tests in the interpreter only, while the port ships as native code, and the two lanes are
separate compilers. For each package, this script copies tests/*_test.lpscr into a scratch package as host.dual modules
with public test functions, generates a native main that calls every test_* function, builds it with `loup build`, and
runs it from the package's directory (tests read tests/data/ relative to it).

The tests of tests/native/ run here only: they need what the interpreter lacks, the system calls of the unix VFS.

The tests of loup.db are async functions, which need Loup's own runtime (`--runtime libos`); those of sqlite are built
for libc. The two builds run at the same time.

Test files must therefore also be valid host.dual: declarations only at module scope.

    python3 scripts/native-tests.py                 # exit 0 when every test passes natively
    python3 scripts/native-tests.py loup/db         # one package
"""
import concurrent.futures
import os
import pathlib
import re
import shutil
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
LOUP = os.environ.get("LOUP", "loup")
PACKAGES = {"sqlite": False, "loup/db": True}  # and whether their tests are async


def run_package(package: str, is_async: bool) -> tuple[int, str]:
    """The exit code and what the tests printed."""
    pkg = ROOT / "packages" / package
    name = package.replace("/", "_") + "_native_tests"
    work = ROOT / ".temp" / "native-tests" / name
    mods = work / name
    if work.exists():
        shutil.rmtree(work)
    mods.mkdir(parents=True)
    declaration = r"^(async )?func (test_\w+)\(\): (?:Task\[void\]|void)"
    tests = []  # (module, function)
    for src in sorted((pkg / "tests").glob("*_test.lpscr")) + sorted((pkg / "tests" / "native").glob("*_test.lpscr")):
        text = src.read_text()
        text = re.sub(r"^@mode\(host\.scripted\)", "@mode(host.dual)", text, count=1, flags=re.M)
        module = src.stem
        tests += [(module, fn) for _, fn in re.findall(declaration, text, flags=re.M)]
        text = re.sub(declaration, r"pub \g<0>", text, flags=re.M)
        (mods / f"{module}.loup").write_text(text)

    lines = ["@mode(host.native)", ""]
    for module in sorted({m for m, _ in tests}):
        fns = ", ".join(f for m, f in tests if m == module)
        lines.append(f"from {name}.{module} import ({fns});")
    lines += ["", f"{'async ' if is_async else ''}func main(): {'Task[int]' if is_async else 'int'} {{",
              "    var failed = 0;"]
    for module, fn in tests:
        lines += [
            "    try {",
            f"        {'await ' if is_async else ''}{fn}();",
            f'        println("PASS  {module}.{fn}");',
            "    } catch (Exception as e) {",
            f'        println(i"FAIL  {module}.{fn}: {{$ e.message $}}");',
            "        failed += 1;",
            "    }",
        ]
    lines += [
        f'    println(i"{package} native: {{$ {len(tests)} - failed $}} passed, {{$ failed $}} failed");',
        "    return if (failed == 0) { 0 } else { 1 };",
        "}",
    ]
    (work / "main.loup").write_text("\n".join(lines) + "\n")
    (work / "native_tests.lppkg").write_text(
        'name = "native-tests"\nversion = "0.1.0"\n\n[build]\nentry = "main.loup"\n'
        'delivery = "native"\nprofile = "release"\n'
    )

    env = dict(os.environ)
    env["LOUPPATH"] = os.pathsep.join(filter(None, [str(ROOT / "packages"), str(work), env.get("LOUPPATH")]))
    command = [LOUP, "build"] + (["--runtime", "libos"] if is_async else [])
    build = subprocess.run(command, cwd=work, env=env, capture_output=True, text=True)
    if build.returncode != 0:
        return 1, build.stdout + build.stderr + f"native-tests: the build of {package}'s tests failed\n"
    run = subprocess.run([str(work / "native-tests")], cwd=pkg, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                         text=True, errors="replace")
    return run.returncode, run.stdout


def main() -> int:
    packages = sys.argv[1:] or list(PACKAGES)
    code = 0
    with concurrent.futures.ThreadPoolExecutor() as pool:
        for rc, output in pool.map(lambda p: run_package(p, PACKAGES[p]), packages):
            sys.stdout.write(output)
            code = code or rc
    return 1 if code else 0


if __name__ == "__main__":
    sys.exit(main())
