#!/usr/bin/env python3
"""Look for memory that the native build loses with each statement.

Classes are counted references, so a circle of objects that nothing breaks is never freed, and neither is what the
compiler forgets to release (docs/platform/asks.md, B19). sqlite3_memory_used() sees neither: it counts what the port
gives back, not what the runtime frees. So the shell runs each statement a few hundred times and then many more times,
in a process of its own, and the memory of the two processes is compared.

    python3 scripts/leak-check.py [--shell PATH] [--limit BYTES] [NAME ...]

--shell is the program that `loup build` makes in apps/sqlite3 (default: apps/sqlite3/sqlite3). Exit code 1 if a statement
loses more than the limit each time it runs. Linux only (/proc).
"""
import argparse
import concurrent.futures
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
SETUP = """
CREATE TABLE p(a INTEGER PRIMARY KEY, b, c TEXT);
CREATE INDEX pb ON p(b);
WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM n WHERE i<20) INSERT INTO p SELECT i, i%5, 'c'||i FROM n;
CREATE TABLE big(a INTEGER PRIMARY KEY, z);
WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM n WHERE i<60) INSERT INTO big SELECT i, zeroblob(3000) FROM n;
CREATE TABLE lg(a);
CREATE TRIGGER tr AFTER UPDATE OF c ON p BEGIN INSERT INTO lg VALUES(new.a); DELETE FROM lg; END;
CREATE VIRTUAL TABLE f USING fts5(x, y);
INSERT INTO f VALUES('one two three', 'four'), ('two', 'one');
CREATE VIRTUAL TABLE f3 USING fts4(x, y, prefix="1");
INSERT INTO f3 VALUES('one two three', 'four'), ('two', 'one');
CREATE VIRTUAL TABLE fx USING fts4aux(f3);
CREATE VIRTUAL TABLE r USING rtree(id, x0, x1, y0, y1, +a);
WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM n WHERE i<130) INSERT INTO r SELECT i, i%11, i%11+1, i%13, i%13+1, i FROM n;
CREATE VIRTUAL TABLE g USING geopoly(a);
WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM n WHERE i<70) INSERT INTO g(_shape) SELECT geopoly_regular(i%11, i%13, 2, 5) FROM n;
"""
CASES = {
    "select": "SELECT a, b AS x FROM p WHERE a=3;",
    "insert": "INSERT INTO lg VALUES(1); DELETE FROM lg;",
    "update": "UPDATE p SET b=b+0 WHERE a=4;",
    "trigger": "UPDATE p SET c=c WHERE a=4;",
    "in-select": "SELECT count(*) FROM p WHERE b IN (SELECT a FROM p);",
    "or": "SELECT count(*) FROM p WHERE b=1 OR c=2 AND a>3;",
    "join": "SELECT p.a, count(*) FROM p JOIN (SELECT b AS x FROM p) ON x=p.a GROUP BY p.a ORDER BY 2, 1 LIMIT 3;",
    "groups": "SELECT count(*), max(c) FROM p GROUP BY a;",
    "window": "SELECT a, sum(b) OVER (ORDER BY a) FROM p LIMIT 2;",
    "cte": "WITH q AS (SELECT a FROM p) SELECT max(a) FROM q WHERE a>1 AND a BETWEEN 2 AND 9;",
    "cte-recursive": "WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM n WHERE i<6) SELECT max(i) FROM n;",
    "functions": "SELECT upper(c)||'x', length(c), printf('%d', a), json_array(a) FROM p WHERE a<3;",
    "transaction": "BEGIN; INSERT INTO lg VALUES(1); SAVEPOINT s; ROLLBACK TO s; ROLLBACK;",
    "schema": "CREATE TABLE q(a, b); DROP TABLE q;",
    "pragma": "PRAGMA table_info(p);",
    "error": "SELECT nosuch FROM p;",
    "evict": "PRAGMA cache_size=5; SELECT count(z) FROM big WHERE a>50;",
    "match": "SELECT rowid FROM f('one OR tw*');",
    "fts-update": "UPDATE f SET y='one' WHERE rowid=2;",
    "rtree": "SELECT count(*), max(a) FROM r WHERE x0>3 AND y1<9; UPDATE r SET x0=x0-1 WHERE id=5;",
    "rtree-split": "BEGIN; INSERT INTO r SELECT id+500, x0+9, x1+9, y0, y1, a FROM r WHERE id<60; ROLLBACK;",
    "rtree-remove": "BEGIN; DELETE FROM r WHERE id%4; ROLLBACK; SELECT rtreecheck('r');",
    "geopoly": "SELECT count(*) FROM g WHERE geopoly_overlap(_shape, '[[0,0],[5,0],[5,5],[0,0]]'); SELECT geopoly_json('x');",
    "session": """.session open main s
.session s attach *
UPDATE p SET b=b+1 WHERE a=3; INSERT INTO lg VALUES(1); DELETE FROM p WHERE a=5; INSERT INTO p VALUES(5, 0, 'c5');
.session s changeset /dev/null
.session s patchset /dev/null
.session s close""",
    "session-filter": """.session open main s
.session s filter x* l?
UPDATE p SET b=b+1 WHERE a=3;
.session s isempty
.session s close""",
    "recover": ".recover",
    "recover-options": ".recover --ignore-freelist --no-rowids --lost-and-found x\n.recover -x\n.recover --recovery-db /nodir/x",
    "expert": """.expert -verbose
SELECT * FROM p WHERE c='c1' AND b>2 ORDER BY a DESC; UPDATE p SET c=1 WHERE c=2;
.expert
SELECT nosuch FROM p;
.expert -sample 200
.expert
.expert""",
    "expert-sample": ".expert -sample 100\nSELECT * FROM p WHERE c='c1' OR b=2;\n.expert -sample 50\nSELECT * FROM p WHERE c=1;",
    "analyze": "ANALYZE p;",
    "index": "CREATE UNIQUE INDEX pc ON p(c, b); DROP INDEX pc;",
    "table-key": "CREATE TABLE q(a, b UNIQUE, PRIMARY KEY(a, b)) WITHOUT ROWID; DROP TABLE q;",
    "table-as": "CREATE TABLE q AS SELECT * FROM p; DROP TABLE q;",
    "view": "CREATE VIEW v AS SELECT a, b FROM p; SELECT max(a) FROM v; DROP VIEW v;",
    "create-trigger": "CREATE TRIGGER t2 BEFORE DELETE ON p WHEN old.a>99 BEGIN SELECT 1; END; DROP TRIGGER t2;",
    "alter": """CREATE TABLE q(a, b); ALTER TABLE q ADD COLUMN c DEFAULT 1; ALTER TABLE q RENAME COLUMN b TO d;
ALTER TABLE q DROP COLUMN d; ALTER TABLE q RENAME TO q2; DROP TABLE q2;""",
    "open": ".connection 1\n.open :memory:\n.connection 0",
    "attach": "ATTACH ':memory:' AS x; CREATE TABLE x.q(a); DETACH x;",
    "vacuum": "VACUUM;",
    "dbstat": "SELECT count(*) FROM dbstat;",
    "integrity": "PRAGMA integrity_check;",
    "explain": "EXPLAIN SELECT a FROM p WHERE b=1; EXPLAIN QUERY PLAN SELECT a FROM p WHERE b=1;",
    "functions-rows": "SELECT sum(length(lower(c)||hex(c)||replace(c,'c','d')||char(a+300))) FROM p;",
    "regexp": "SELECT count(c REGEXP 'c[1-3]$'), regexp('^a','abc') FROM p;",
    "not-ascii": "SELECT 'gr\u00fc\u00dfe', upper('\u00e9t\u00e9');",
    "upsert": "INSERT INTO p VALUES(3, 3, 'c3') ON CONFLICT(a) DO UPDATE SET b=excluded.b RETURNING a, b;",
    "errors": "SELECT * FROM nosuch; SELECT 1 +; INSERT INTO p VALUES(1, 2, 3); SELECT nosuch(1);",
    "fts-create": "CREATE VIRTUAL TABLE f2 USING fts5(x, prefix=2); INSERT INTO f2 VALUES('one two'); DROP TABLE f2;",
    "fts-functions": "SELECT bm25(f), highlight(f, 0, '<', '>'), snippet(f, 0, '<', '>', '.', 2) FROM f('one OR two');",
    "fts3-match": "SELECT docid FROM f3 WHERE f3 MATCH '\"one tw*\" OR (three NEAR/2 one NOT x)' ORDER BY docid DESC;",
    "fts3-update": "UPDATE f3 SET y='one' WHERE docid=2;",
    "fts3-create": "CREATE VIRTUAL TABLE f2 USING fts4(x, tokenize=porter); INSERT INTO f2 VALUES('one two'); DROP TABLE f2;",
    "fts3-functions": "SELECT snippet(f3), offsets(f3), matchinfo(f3, 'pcnalsxyb') FROM f3 WHERE f3 MATCH 'one two';",
    "fts3-commands": """INSERT INTO f3(f3) VALUES('merge=4,2'); INSERT INTO f3(f3) VALUES('integrity-check');
INSERT INTO f3(f3) VALUES('optimize'); INSERT INTO f3(f3) VALUES('rebuild'); SELECT count(*) FROM fx;""",
    "fts3-errors": """SELECT * FROM f3 WHERE f3 MATCH '(a OR'; CREATE VIRTUAL TABLE f2 USING fts4(x, order=up);
INSERT INTO f3(f3) VALUES('nosuch'); SELECT matchinfo(f3, 'q') FROM f3 WHERE f3 MATCH 'one';""",
    "rtree-create": "CREATE VIRTUAL TABLE r2 USING rtree(id, x0, x1); INSERT INTO r2 VALUES(1, 2, 3); DROP TABLE r2;",
    "shell-schema": ".schema\n.tables\n.indexes",
    "shell-dump": ".dump p",
    "shell-sha3sum": ".sha3sum",
    "shell-dbinfo": ".dbinfo\n.vfslist\n.show",
    "shell-box": ".mode box\nSELECT * FROM p LIMIT 3;\n.mode list",
}
# Each of these takes longer, and lost thousands of bytes each time.
COUNT = {"alter": 500, "open": 500, "vacuum": 500, "fts-create": 1500, "fts3-create": 1500,
         "fts3-commands": 1000, "shell-schema": 500, "shell-sha3sum": 500, "shell-dbinfo": 500, "analyze": 1000, "integrity": 1000,
         "table-key": 1000, "rtree-create": 1000, "recover": 150, "recover-options": 150, "expert": 150, "expert-sample": 150}


def memory(shell: str, sql: str, n: int) -> int:
    """The resident memory in KB of a shell that ran sql n times."""
    text = SETUP + (sql + "\n") * n + ".shell grep VmRSS /proc/$PPID/status >&2\n"
    r = subprocess.run([shell, ""], input=text.encode(), stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, check=False)
    return int(r.stderr.decode().split("VmRSS:")[1].split()[0])


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--shell", default=str(ROOT / "apps/sqlite3/sqlite3"))
    ap.add_argument("--limit", type=int, default=1000)
    ap.add_argument("--count", type=int, default=2000)
    ap.add_argument("names", nargs="*", help="only these")
    args = ap.parse_args()

    def lost(name: str) -> float:
        n = min(args.count, COUNT.get(name, args.count))
        first = max(n // 5, 100)
        return (memory(args.shell, CASES[name], first + n) - memory(args.shell, CASES[name], first)) * 1024 / n

    names = args.names or list(CASES)
    bad = 0
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        for name, n in zip(names, pool.map(lost, names)):
            print(f"{'ok  ' if n <= args.limit else 'LEAK'} {name:15} {n:8.0f} bytes each time")
            bad += n > args.limit
    print(f"leak-check: {len(names) - bad} of {len(names)} within {args.limit} bytes")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
