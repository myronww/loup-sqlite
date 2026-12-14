#!/usr/bin/env python3
"""Differential oracle driver for loup-sqlite.

  oracle/run.py record                 run the reference oracle over corpus/*.sql, write corpus/*.expected
  oracle/run.py check                  rerun the reference oracle and compare with the goldens
  oracle/run.py check --impl CMD...    run another implementation (the Loup runner) and compare

An implementation is called as `CMD... [--db PATH] SCRIPT.sql` and must print the canonical form described in
oracle/README.md. A script whose first line is `-- oracle: file` runs on a fresh database file; its golden ends
with the file's size and SHA-256 after the connection closes, so the port must write byte-identical files.
"""
import argparse
import difflib
import hashlib
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
CORPUS = os.path.join(HERE, "corpus")
ORACLE = [os.path.join(HERE, "build", "sqlite-oracle")]


def scripts(names):
    found = sorted(f[:-4] for f in os.listdir(CORPUS) if f.endswith(".sql"))
    return [n for n in found if not names or n in names]


def run(cmd, name):
    path = os.path.join(CORPUS, name + ".sql")
    with open(path, encoding="utf-8") as f:
        on_file = f.readline().strip() == "-- oracle: file"
    with tempfile.TemporaryDirectory() as tmp:
        argv = list(cmd)
        db = os.path.join(tmp, "test.db")
        if on_file:
            argv += ["--db", db]
        proc = subprocess.run(argv + [path], capture_output=True, timeout=300)
        out = proc.stdout.decode("utf-8", "surrogateescape")
        if proc.returncode != 0:
            out += "exit {} {}\n".format(proc.returncode, proc.stderr.decode("utf-8", "replace").strip())
        if on_file:
            data = open(db, "rb").read() if os.path.exists(db) else b""
            extra = sorted(f for f in os.listdir(tmp) if f != "test.db")
            out += "file size={} sha256={}\n".format(len(data), hashlib.sha256(data).hexdigest())
            if extra:
                out += "leftover {}\n".format(" ".join(extra))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("action", choices=["record", "check"])
    ap.add_argument("names", nargs="*", help="corpus script names (default: all)")
    ap.add_argument("--impl", nargs=argparse.REMAINDER, help="implementation command (default: the oracle)")
    args = ap.parse_args()
    cmd = args.impl or ORACLE
    if not os.path.exists(cmd[0]):
        sys.exit("missing {} (run oracle/build.sh)".format(cmd[0]))
    passed = failed = 0
    for name in scripts(args.names):
        out = run(cmd, name)
        golden = os.path.join(CORPUS, name + ".expected")
        if args.action == "record":
            with open(golden, "w", encoding="utf-8", errors="surrogateescape") as f:
                f.write(out)
            print("recorded", name)
            continue
        want = open(golden, encoding="utf-8", errors="surrogateescape").read()
        if out == want:
            passed += 1
        else:
            failed += 1
            print("FAIL", name)
            sys.stdout.writelines(list(difflib.unified_diff(
                want.splitlines(True), out.splitlines(True), "expected", "got", n=2))[:40])
    if args.action == "check":
        print("[oracle] {} passed, {} failed".format(passed, failed))
        sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
