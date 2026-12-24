#!/usr/bin/env python3
"""Two processes on one database, each of them C SQLite or the port, in turn: do they get C's answers?

The scripts are random, from a seed: two processes with up to two connections each on one file, through the VFSes of
os_unix.c, with a rollback journal or a write-ahead log. Every script runs with C in both processes, with the port in
both, and with one of each. After each statement the results and the sizes of the files must be the same, and at the end
the bytes of the files.

    oracle/procs.py RUNNER [FROM TO [STATEMENTS]]

RUNNER is the program that `loup build` makes in oracle/runner (sqlrun); C is oracle/build/kat (oracle/kat/gen.sh).
"""
import hashlib
import os
import pathlib
import random
import shutil
import subprocess
import sys
import tempfile

KAT = pathlib.Path(__file__).resolve().parent / "build" / "kat"
FILES = ("", "-journal", "-wal", "-shm")


class Process:
    def __init__(self, args):
        self.p = subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, errors="replace")
        self.p.stdout.readline()

    def run(self, line):
        """What the process prints for a line; SQL is run when a command follows it."""
        blocks = 1
        if not line.startswith("@"):
            line += "\n@use 9"
            blocks = 2
        self.p.stdin.write(line + "\n")
        self.p.stdin.flush()
        out = []
        while blocks:
            got = self.p.stdout.readline()
            if not got:
                return out + [f"ended with {self.p.wait()}"]
            if got == ".\n":
                blocks -= 1
            elif not got.startswith("> "):
                out.append(got.rstrip("\n"))
        return out

    def end(self):
        self.p.stdin.close()
        self.p.wait()


def script(seed, count, db):
    """A list of (process, line)."""
    r = random.Random(seed)
    vfs = r.choice(["unix"] * 6 + ["unix-dotfile", "unix-excl"])
    query = "" if vfs == "unix" else "?vfs=" + vfs
    if vfs == "unix" and r.random() < 0.25:
        query = r.choice(["?readonly_shm=1", "?psow=0"])

    def opening(i):
        return f"@openv {i} 70 file:{db}{query}"

    mode = "wal" if r.random() < 0.65 else "delete"
    out = [
        (0, opening(0)),
        (0, f"PRAGMA page_size={r.choice([512, 1024, 4096])}; PRAGMA journal_mode={mode}; "
            "CREATE TABLE t(a INTEGER PRIMARY KEY,b,c); CREATE INDEX i ON t(b);"),
        (1, opening(0)),
    ]
    is_open = {(0, 0), (1, 0)}
    current = [0, 0]
    read = "SELECT count(*),max(a),total(b) FROM t;"
    for _ in range(count):
        p = r.randrange(2)
        x = r.random()
        if x < 0.08:
            i = r.randrange(2)
            if (p, i) not in is_open:
                out.append((p, opening(i)))
                is_open.add((p, i))
                current[p] = i
            elif (p, 1 - i) in is_open:
                out += [(p, f"@close {i}"), (p, f"@use {1 - i}")]
                is_open.remove((p, i))
                current[p] = 1 - i
            continue
        if x < 0.14 and (p, 1 - current[p]) in is_open:
            current[p] = 1 - current[p]
            out.append((p, f"@use {current[p]}"))
            continue
        out.append((p, r.choice(
            ["BEGIN;", "BEGIN IMMEDIATE;", "BEGIN EXCLUSIVE;", "COMMIT;", "COMMIT;", "ROLLBACK;"] + [read] * 4
            + [f"INSERT INTO t(b,c) VALUES({r.randrange(999)},zeroblob({r.choice([3, 100, 3000])}));"] * 5
            + [f"WITH RECURSIVE x(k) AS (SELECT 1 UNION ALL SELECT k+1 FROM x WHERE k<{r.choice([5, 60, 500])}) "
               "INSERT INTO t(b,c) SELECT k,zeroblob(200) FROM x;"] * 2
            + [f"UPDATE t SET b=b+1 WHERE a%{r.choice([2, 7])}=0;"] * 2
            + [f"DELETE FROM t WHERE a%{r.choice([2, 3, 9])}=0;"] * 2
            + [f"PRAGMA wal_checkpoint({r.choice(['passive', 'full', 'restart', 'truncate'])});",
               f"PRAGMA journal_mode={r.choice(['wal', 'delete', 'truncate', 'persist'])};",
               "VACUUM;", "PRAGMA quick_check;",
               f"PRAGMA locking_mode={r.choice(['normal', 'normal', 'exclusive'])};",
               f"PRAGMA cache_size={r.choice([3, 100])};", f"PRAGMA user_version={r.randrange(99)};",
               "@fc 40 0 main", "@fc 1 0 main"])))
    for p, i in sorted(is_open):
        out += [(p, f"@use {i}"), (p, f"@close {i}")]
    return out


def play(lines, programs, folder):
    shutil.rmtree(folder, ignore_errors=True)
    os.mkdir(folder)
    processes = [Process(a) for a in programs]
    out = []
    for p, line in lines:
        got = processes[p].run(line)
        sizes = [os.path.getsize(folder + "/p.db" + s) if os.path.exists(folder + "/p.db" + s) else -1 for s in FILES]
        out.append((got, sizes))
    for p in processes:
        p.end()
    digests = []
    for name in sorted(os.listdir(folder)):
        path = pathlib.Path(folder) / name
        digests.append((name, hashlib.md5(path.read_bytes()).hexdigest() if path.is_file() else "folder"))
    out.append((digests, []))
    return out


def main() -> int:
    if len(sys.argv) not in (2, 4, 5):
        print(__doc__)
        return 2
    c = [str(KAT), "unix", "-"]
    port = [sys.argv[1], "-u", "-"]
    first, last = (int(sys.argv[2]), int(sys.argv[3])) if len(sys.argv) > 2 else (0, 40)
    count = int(sys.argv[4]) if len(sys.argv) > 4 else 60
    bad = busy = steps = 0
    with tempfile.TemporaryDirectory(prefix="loup-sqlite-procs-") as root:
        folder = root + "/db"
        for seed in range(first, last):
            lines = script(seed, count, folder + "/p.db")
            want = play(lines, (c, c), folder)
            steps += len(lines)
            busy += sum(any(" 5 " in x for x in got) for got, _ in want[:-1])
            for name, programs in (("port, port", (port, port)), ("C, port", (c, port)), ("port, C", (port, c))):
                got = play(lines, programs, folder)
                if got != want:
                    bad += 1
                    k = next(i for i in range(len(want)) if got[i] != want[i])
                    print(f"script {seed} ({name}), step {k}: {lines[k] if k < len(lines) else 'the files'}")
                    print(f"  want {want[k]}\n  got  {got[k]}")
                    break
    good = last - first - bad
    print(f"procs: {good} of {last - first} scripts the same ({steps} statements, {busy} found it locked)")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
