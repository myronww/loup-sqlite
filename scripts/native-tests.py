#!/usr/bin/env python3
"""Run the unit tests of the packages as native builds.

`loup test` runs the tests in the interpreter only, while the port ships as native code, and the two lanes are
separate compilers. For each package, this script copies tests/*_test.lpscr into a scratch package as host.dual modules
with public test functions, generates a native main that calls every test_* function, builds it with `loup build`, and
runs it from the package's directory (tests read tests/data/ relative to it).

The tests of tests/native/ run here only: they need what the interpreter lacks, the system calls of the unix VFS.

The tests of loup.db are async functions, which need Loup's own runtime (`--runtime libos`); those of sqlite are built
for libc. The tests of tests/threads/ are a build of their own, for libos, whose lists threads can share (decision
0016).
The builds run at the same time. They are incremental (`separate = true`): objects are kept below .temp/native-tests.

Test files must therefore also be valid host.dual: declarations only at module scope.

    python3 scripts/native-tests.py                 # exit 0 when every test passes natively
    python3 scripts/native-tests.py loup/db         # one build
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
# The builds: the package, the directories below its tests/, whether they are for libos, and whether the tests are async
BUILDS = {
    "sqlite": ("sqlite", [".", "native"], False, False),
    "sqlite/threads": ("sqlite", ["threads"], True, False),
    "loup/db": ("loup/db", [".", "native"], True, True),
}


def run_build(build_name: str) -> tuple[int, str]:
    """The exit code and what the tests printed."""
    package, directories, is_libos, is_async = BUILDS[build_name]
    pkg = ROOT / "packages" / package
    name = build_name.replace("/", "_") + "_native_tests"
    work = ROOT / ".temp" / "native-tests" / name
    mods = work / name
    # The rest of the directory stays: .loup-cache has the objects of the last build, and only what changed is compiled.
    if mods.exists():
        shutil.rmtree(mods)
    mods.mkdir(parents=True)
    declaration = r"^(async )?func (test_\w+)\(\): (?:Task\[void\]|void)"
    tests = []  # (module, function)
    for src in [f for d in directories for f in sorted((pkg / "tests" / d).glob("*_test.lpscr"))]:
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
        f'    println(i"{build_name} native: {{$ {len(tests)} - failed $}} passed, {{$ failed $}} failed");',
        "    return if (failed == 0) { 0 } else { 1 };",
        "}",
    ]
    (work / "main.loup").write_text("\n".join(lines) + "\n")
    (work / "native_tests.lppkg").write_text(
        'name = "native-tests"\nversion = "0.1.0"\n\n[build]\nentry = "main.loup"\n'
        'delivery = "native"\nprofile = "release"\nseparate = true\n'
    )

    env = dict(os.environ)
    env["LOUPPATH"] = os.pathsep.join(filter(None, [str(ROOT / "packages"), str(work), env.get("LOUPPATH")]))
    command = [LOUP, "build", "--runtime", "libos" if is_libos else "libc"]
    build = subprocess.run(command, cwd=work, env=env, capture_output=True, text=True)
    if build.returncode != 0:
        return 1, build.stdout + build.stderr + f"native-tests: the build of {build_name}'s tests failed\n"
    run = subprocess.run([str(work / "native-tests")], cwd=pkg, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                         text=True, errors="replace")
    return run.returncode, run.stdout


def main() -> int:
    builds = sys.argv[1:] or list(BUILDS)
    code = 0
    with concurrent.futures.ThreadPoolExecutor() as pool:
        for rc, output in pool.map(run_build, builds):
            sys.stdout.write(output)
            code = code or rc
    return 1 if code else 0


if __name__ == "__main__":
    sys.exit(main())
