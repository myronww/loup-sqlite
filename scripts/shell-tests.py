#!/usr/bin/env python3
"""Build apps/sqlite3 and compare what it prints with what C's sqlite3 printed.

apps/sqlite3/tests/*.cases hold the cases: a line `=== name [arguments]`, then the standard input. Each case runs in an
empty directory of its own. X.expected holds what the C shell printed for X.cases, standard output and standard error
together, with the exit code.

What cannot be the same is written as `*` on both sides: the compiler in .version, the names of temporary files, and the
numbers of .stats (decision 0005).

    python3 scripts/shell-tests.py                  # build the shell and run every case
    python3 scripts/shell-tests.py modes files      # two of the files
    python3 scripts/shell-tests.py --shell PATH     # a shell that is built already
    python3 scripts/shell-tests.py --bless          # write X.expected with oracle/build/sqlite3
"""
import argparse
import concurrent.futures
import difflib
import os
import pathlib
import re
import shlex
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
APP = ROOT / "apps" / "sqlite3"
ORACLE = ROOT / "oracle" / "build" / "sqlite3"
STATS = (r"((?:^|(?<=[\d\x1e]))(?:Memory Used|Number of Outstanding Allocations|Number of Pcache Overflow Bytes"
         r"|Largest Allocation|Largest Pcache Allocation|Lookaside [\w ]+|Successful lookaside attempts|Pager Heap Usage|Schema Heap Usage"
         r"|Memory used by prepared stmt|Statement Heap/Lookaside Usage"
         r"|Bytes received by read\(\)|Bytes sent to write\(\)|Read\(\) system calls"
         r"|Write\(\) system calls|Bytes [\w ]+storage|Cancelled write bytes):).*$")


def read_cases(path: pathlib.Path) -> list[tuple[str, list[str], str]]:
    """The cases of a file: name, arguments, standard input."""
    cases = []
    for block in re.split(r"^=== ", path.read_bytes().decode(), flags=re.M)[1:]:
        head, _, stdin = block.partition("\n")
        name, *arguments = shlex.split(head)
        cases.append((name, arguments, stdin))
    return cases


def make_opener(directory: str) -> None:
    """An `xdg-open` that finds no program, so that `.excel` prints the same whether the system has one or not."""
    path = pathlib.Path(directory, "xdg-open")
    path.write_text("#!/bin/sh\necho 'xdg-open: no program for this file'\nexit 3\n")
    path.chmod(0o755)


def run_case(shell: pathlib.Path, arguments: list[str], stdin: str, tools: str) -> str:
    with tempfile.TemporaryDirectory(prefix="loup-shell-") as directory:
        os.symlink(shell, os.path.join(directory, "sq"))
        env = {"PATH": f"{tools}:/usr/bin:/bin", "HOME": directory, "TZ": "America/New_York", "TMPDIR": directory}
        try:
            run = subprocess.run(["./sq", *arguments], input=stdin.encode(), cwd=directory, env=env,
                                 stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60)
            output, code = run.stdout, run.returncode
        except subprocess.TimeoutExpired as error:
            output, code = error.stdout or b"", "timeout"
        text = output.decode("utf8", "backslashreplace").replace(directory, "*")
    text = re.sub(r"^\S+ \(64-bit\)$", "*", text, flags=re.M)
    text = re.sub(r"etilqs_[0-9a-f]+|(?<=/temp)[0-9a-f]+(?=\.)", "*", text)
    text = re.sub(STATS, r"\1 *", text, flags=re.M)
    return f"{text}[exit {code}]\n"


def run_file(pool: concurrent.futures.Executor, shell: pathlib.Path, path: pathlib.Path, tools: str) -> dict[str, str]:
    cases = read_cases(path)
    outputs = pool.map(lambda case: run_case(shell, case[1], case[2], tools), cases)
    return {case[0]: output for case, output in zip(cases, outputs)}


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("files", nargs="*")
    parser.add_argument("--shell", type=pathlib.Path)
    parser.add_argument("--bless", action="store_true")
    options = parser.parse_args()
    paths = [p for p in sorted((APP / "tests").glob("*.cases")) if not options.files or p.stem in options.files]
    shell = ORACLE if options.bless else options.shell
    if shell is None:
        env = dict(os.environ)
        env["LOUPPATH"] = os.pathsep.join(filter(None, [str(ROOT / "packages"), env.get("LOUPPATH")]))
        build = subprocess.run([os.environ.get("LOUP", "loup"), "build"], cwd=APP, env=env, capture_output=True,
                               text=True)
        if build.returncode != 0:
            print(build.stdout + build.stderr)
            return 1
        shell = APP / "sqlite3"
    failed = total = 0
    with concurrent.futures.ThreadPoolExecutor(4) as pool, tempfile.TemporaryDirectory(prefix="loup-tools-") as tools:
        make_opener(tools)
        for path in paths:
            outputs = run_file(pool, shell.resolve(), path, tools)
            expected_path = path.with_suffix(".expected")
            if options.bless:
                expected_path.write_bytes("".join(f"=== {n}\n{text}" for n, text in outputs.items()).encode())
                continue
            blocks = re.split(r"^=== ([\w-]+)\n", expected_path.read_bytes().decode(), flags=re.M)
            expected = dict(zip(blocks[1::2], blocks[2::2]))
            for name, text in outputs.items():
                total += 1
                if text == expected.get(name):
                    continue
                failed += 1
                print(f"FAIL  {path.stem}.{name}")
                diff = difflib.unified_diff(expected.get(name, "").splitlines(), text.splitlines(), "C", "Loup",
                                            lineterm="", n=1)
                print("\n".join("    " + line[:200] for line in list(diff)[2:22]))
    if options.bless: print(f"wrote {len(paths)} files")
    else: print(f"shell: {total - failed} passed, {failed} failed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
