#!/usr/bin/env python3
"""Writes unixlock.cases: scripts for `kat unix` in which another process has locks on the files (@lk), and which look
at the locks that SQLite takes (@lkq). From fixed seeds: python3 unixlock-cases.py > unixlock.cases
"""
import random
import sys

PENDING = 0x40000000
FOLDER = "/tmp/loup-sqlite-kat"
out = [
    "# Files of the operating system (kat unix): locks that another process has, and those that SQLite takes.",
    "# Written by unixlock-cases.py",
    "@logs 1",
    "@mkd " + FOLDER,
    "@cd " + FOLDER,
]


def look(wal):
    out.append(f"@lkq a.db {PENDING} 4")
    if wal:
        out.append("@lkq a.db-shm 120 9")


def clean():
    out.extend(["@lkx", "@sys x 0 0 0"] + ["@rm a.db" + s for s in ("", "-journal", "-wal", "-shm")])


def create(wal, vfs="unix", keep=False):
    clean()
    out.append(f"@openv 0 70 file:a.db?vfs={vfs}")
    out.append(f"PRAGMA journal_mode={'WAL' if wal else 'DELETE'};")
    out.append("CREATE TABLE t(a,b);")
    out.append("INSERT INTO t VALUES(1,2);")
    if keep:
        out.append("@fc 10 1 main")
    out.append("@close 0")


def work(wal, vfs="unix", query=""):
    """What two connections do, with a look at the locks after each step."""
    for line in (f"@openv 0 70 file:a.db?vfs={vfs}{query}", "SELECT count(*) FROM t;", "@fc 4 0 main", "BEGIN;",
                 "SELECT count(*) FROM t;", "INSERT INTO t VALUES(3,4);", "@fc 4 0 main",
                 f"@openv 1 70 file:a.db?vfs={vfs}{query}", "SELECT count(*) FROM t;", "BEGIN;", "SELECT * FROM t;",
                 "@use 0", "COMMIT;", "@fc 4 0 main", "@use 1", "COMMIT;", "@use 0", "COMMIT;",
                 "PRAGMA wal_checkpoint(FULL);" if wal else "BEGIN EXCLUSIVE;", "@use 1", "SELECT count(*) FROM t;",
                 "@use 0", "PRAGMA wal_checkpoint(TRUNCATE);" if wal else "COMMIT;", "@close 1"):
        out.append(line)
        look(wal)
    out.append("@close 0")


# The locks with nobody else there
for wal in (False, True):
    for vfs in ("unix", "unix-excl"):
        create(wal, vfs)
        work(wal, vfs)

# Another process holds one lock from the start
for wal in (False, True):
    places = [("a.db", PENDING + i, n) for i, n in ((0, 1), (1, 1), (2, 510), (5, 1))]
    if wal:
        places += [("a.db-shm", 120 + i, 1) for i in range(9)]
    for name, offset, n in places:
        for kind in "rw":
            create(wal, keep=True)
            if name == "a.db-shm":
                # SQLite makes the file; it must be there to be locked
                out.append("@st a.db-shm")
            out.append(f"@lk {name} {kind} {offset} {n}")
            work(wal)

# Shared memory that may only be read: with and without a process that has it open, and with one that is setting it up
for kind in ("", "r", "w"):
    for query in ("&readonly_shm=1", "&readonly_shm=0"):
        create(True, keep=True)
        if kind:
            out.append(f"@lk a.db-shm {kind} 128 1")
        work(True, query=query)
    create(True)
    out.append("@openv 0 70 file:a.db?readonly_shm=1")
    out.append("SELECT count(*) FROM t;")
    out.append("@close 0")

# A hot journal, which only a connection that nobody else keeps from it rolls back
for lock in ("", "r 1", "w 1", "r 2", "w 0", "u 1"):
    create(False)
    out += ["@openv 0 70 file:a.db", "PRAGMA cache_size=2;", "BEGIN;", "INSERT INTO t VALUES(5,zeroblob(90000));",
            "@cpf a.db b.db", "@cpf a.db-journal b.db-journal", "ROLLBACK;", "@close 0"]
    if lock:
        out.append(f"@lk b.db {lock[0]} {PENDING + int(lock[2])} 1")
    for fault in ("x 0 0 0", "fcntl 2 1 5", "fcntl 3 1 5", "fcntl 4 1 5", "x 0 0 0"):
        out += ["@openv 1 70 file:b.db", "@sys " + fault, "SELECT count(*) FROM t;", "@fc 4 0 main", "@sys x 0 0 0",
                f"@lkq b.db {PENDING} 4", "@st b.db", "@st b.db-journal", "@close 1", "@fds"]
    out += ["@lkx", "@rm b.db", "@rm b.db-journal"]

# Descriptors that cannot be closed yet, because a connection of the process has a lock on the file, are used again
for wal in (False, True):
    create(wal)
    out += ["@fds", "@openv 0 70 file:a.db", "BEGIN;", "SELECT count(*) FROM t;", "@fds"]
    for flags in (70, 70, 65, 65, 66):
        out += [f"@openv {i} {flags} file:a.db" for i in (1, 2)] + ["SELECT count(*) FROM t;", "@fds"]
        out += ["@close 1", "@fds", f"@openv 1 {flags} file:a.db", "INSERT INTO t VALUES(1,1);", "@fds", "@close 2",
                "@fds", "@close 1", "@fds"]
        look(wal)
    out += ["@use 0", "COMMIT;", "@fds", "@close 0", "@fds"]

# The locks come and go
for seed in range(60):
    r = random.Random(seed)
    wal = r.random() < 0.6
    create(wal, keep=True)
    is_open = [False, False]
    for _ in range(25):
        x = r.random()
        i = r.randrange(2)
        if x < 0.3:
            name, offset = ("a.db-shm", 120 + r.randrange(9)) if wal and r.random() < 0.7 else (
                "a.db", PENDING + r.randrange(4))
            out.append(f"@lk {name} {r.choice('rwuuu')} {offset} {r.choice([1, 1, 2])}")
        elif x < 0.36:
            out.append(f"@sys fcntl {r.randrange(1, 5)} {r.choice([1, 9])} {r.choice([5, 37, 13, 11])}")
        elif not is_open[i]:
            out.append(f"@openv {i} 70 file:a.db" + r.choice(["", "", "?readonly_shm=1"]))
            is_open[i] = True
            out.append("@fc 10 1 main")
        elif x < 0.45:
            out.append(f"@use {i}")
        elif x < 0.5 and is_open[1 - i]:
            out.append(f"@close {i}")
            out.append(f"@use {1 - i}")
            is_open[i] = False
        else:
            out.append(r.choice(["SELECT count(*) FROM t;"] * 3 + ["INSERT INTO t VALUES(1,zeroblob(2000));"] * 4
                                + ["BEGIN;", "BEGIN IMMEDIATE;", "BEGIN EXCLUSIVE;", "COMMIT;", "COMMIT;", "ROLLBACK;",
                                   "PRAGMA wal_checkpoint(PASSIVE);", "PRAGMA wal_checkpoint(TRUNCATE);",
                                   "PRAGMA journal_mode=DELETE;", "PRAGMA journal_mode=WAL;", "@fc 40 0 main", "@fds",
                                   "PRAGMA locking_mode=EXCLUSIVE;", "PRAGMA locking_mode=NORMAL;"]))
            out.append("@errno")
            out.append("@fc 4 0 main")
        look(wal)
    out.append("@sys x 0 0 0")
    for i in range(2):
        if is_open[i]:
            out.append(f"@close {i}")
clean()
out.extend(["@cd /", "@rmd " + FOLDER, "@mem"])
sys.stdout.write("\n".join(out) + "\n")
