/* The cases of rename.c. No other object may read a view whose SELECT has a window function: the port resolves window
** functions only while it renames, until E17. */
static const Case aCase[] = {
  /* 0: tables, constraints, indexes and views */
  {
    "CREATE TABLE t1(a INTEGER PRIMARY KEY, b TEXT DEFAULT (1+2) CHECK(b<>'x' AND length(b)>1), \"c\" INT UNIQUE,\n"
    "   d AS (b||c) STORED, [e e] REAL COLLATE nocase /* the e */, UNIQUE(b, c), CHECK(t1.a>0 OR \"c\" IS NULL));"
    "CREATE TABLE t2(x INT REFERENCES t1(b) ON DELETE CASCADE, y INT REFERENCES t1, z,\n"
    "   FOREIGN KEY(x, y) REFERENCES t1(b, c), FOREIGN KEY(z) REFERENCES T2(x), CONSTRAINT u UNIQUE(x COLLATE nocase, y DESC));"
    "CREATE TABLE t3(k TEXT, v, w, PRIMARY KEY(k, v), UNIQUE(w), CHECK(k NOT NULL AND v IS NOT NULL)) WITHOUT ROWID;"
    "CREATE TABLE t4(a, b, i INTEGER, PRIMARY KEY(i), FOREIGN KEY (a, b) REFERENCES t3(k,v) DEFERRABLE);"
    "CREATE TABLE t5(i INTEGER PRIMARY KEY AUTOINCREMENT, a CHECK(a IN (1,2,b)), b AS (a*2), c DEFAULT -1, d DEFAULT b);"
    "CREATE TABLE t6(only);"
    "CREATE TABLE t7(p INTEGER, q, PRIMARY KEY(p COLLATE binary)) WITHOUT ROWID;"
    "CREATE TABLE \"t 8\"(\"p q\" INT, 'r', `s`, [u]);"
    "CREATE TABLE t9(a INT PRIMARY KEY, b UNIQUE, c, UNIQUE(b), UNIQUE(c,a), UNIQUE(c)) WITHOUT ROWID;"
    "CREATE INDEX i1 ON t1(b, \"c\" DESC, [e e] COLLATE nocase);"
    "CREATE UNIQUE INDEX i2 ON t1(a+b, lower(c)) WHERE b IS NOT NULL AND t1.c>5;"
    "CREATE INDEX \"i 3\" ON \"t 8\"(\"p q\", r) WHERE \"t 8\".s<>'';"
    "CREATE INDEX i4 ON t3(w) WHERE w NOT IN (1,2,3);"
    "CREATE VIEW v1 AS SELECT a, b AS bb, t1.c, \"d\" FROM t1 WHERE a>1 AND main.t1.b<>'q' ORDER BY b, bb, 3;"
    "CREATE VIEW v2(m, n) AS SELECT x, t1.b FROM t2 JOIN t1 ON t2.x=t1.a AND c=5 WHERE EXISTS(SELECT 1 FROM t1 AS tt WHERE tt.b=t2.y);"
    "CREATE VIEW v3 AS SELECT * FROM t1 NATURAL JOIN t4;"
    "CREATE VIEW v4 AS SELECT t1.*, t5.c FROM t1 JOIN t5 USING(a, b);"
    "CREATE VIEW v5 AS WITH c1(a, z) AS (SELECT a, c FROM t1 UNION SELECT x, y FROM t2 ORDER BY 1),\n"
    "   c2 AS (SELECT b FROM t1) SELECT c1.a, c2.b, c1.z FROM c1, c2, t1 WHERE t1.a=c1.a;"
    "CREATE VIEW v6 AS WITH RECURSIVE r(n) AS (SELECT a FROM t1 UNION ALL SELECT n+1 FROM r, t1 WHERE n<t1.c) SELECT n FROM r;"
    "CREATE VIEW v7 AS SELECT a, count(*), sum(b) FILTER (WHERE c>1), group_concat(DISTINCT c) FROM t1 GROUP BY a, b HAVING max(c)>b ORDER BY sum(c), a+b LIMIT 5 OFFSET (SELECT max(a) FROM t1);"
    "CREATE VIEW v8 AS SELECT a AS aa, b FROM t1 UNION ALL SELECT x, y FROM t2 EXCEPT SELECT i, a FROM t4 ORDER BY aa, b;"
    "CREATE VIEW v9 AS SELECT row_number() OVER (PARTITION BY a ORDER BY b), sum(c) OVER w, lag(c, 1) OVER (w ROWS BETWEEN 2 PRECEDING AND CURRENT ROW)\n"
    "   FROM t1 WINDOW w AS (PARTITION BY c, d), w2 AS (ORDER BY a DESC);"
    "CREATE VIEW v10 AS SELECT (a, b) IN (SELECT x, y FROM t2 WHERE t2.x=t1.c), (SELECT b FROM t1 AS i WHERE i.a=t1.a), CASE a WHEN 1 THEN b ELSE c END,\n"
    "   CAST(a AS TEXT), a BETWEEN b AND c, b LIKE 'x' ESCAPE c, a IS NULL, NOT b FROM t1 WHERE (a,b)<(c,d) AND a IN (1,b) AND rowid>1 AND _rowid_ IS t1.oid;"
    "CREATE VIEW v11 AS SELECT a.b, z.a FROM (SELECT a, b FROM t1) AS a, (t1 AS z LEFT JOIN t4 ON z.a=t4.i) WHERE a.a=z.a;"
    "CREATE VIEW v12 AS SELECT a.a, \"t1\".\"b\", \"c\", \"nosuch\", \"it's\"'x' FROM t1, (t4) a;"
    "CREATE VIEW v13 AS SELECT aa FROM v8 JOIN v1 ON aa=v1.bb;"
    "CREATE VIEW v14 AS SELECT b, a AS b2, b||a FROM t1 WHERE b2>1 GROUP BY b2 ORDER BY b2, t1.a;"
    "CREATE VIEW v15(\"a\", b) AS VALUES(1,2),(3,(SELECT max(a) FROM t1));"
    "CREATE VIEW v17 AS SELECT z.b, t4.b FROM (t1 AS z LEFT JOIN t4 ON z.a=t4.i), (SELECT * FROM t1) AS q WHERE q.a=z.a;"
    "CREATE VIEW v16 AS SELECT max(a) FROM t1 AS \"t1\" INDEXED BY i1 WHERE \"t1\".b=1;",
    0,
    "main.t1 main.t2 main.t3 main.t5 main.t7 main.t9 main.v1",
    {
      "table t1|CREATE TABLE t1(a, b CHECK(a>b), PRIMARY KEY(a), CONSTRAINT q CHECK(a), FOREIGN KEY(a) REFERENCES t1(b))",
      "table t1|create table main.\"t1\"('a' INTEGER, b, c, d, PRIMARY KEY(a ASC AUTOINCREMENT), UNIQUE(a,b), UNIQUE(b,a))",
      "table t1|CREATE TABLE IF NOT EXISTS t1 (a INT CHECK (a) NOT NULL ON CONFLICT ABORT , b , c)",
      "table t1|CREATE TABLE t1(a AS (b+c), b, c AS (b) VIRTUAL, PRIMARY KEY(b))",
      "table n1|CREATE TABLE n1(q CHECK(nosuch), r CHECK(\"nosuch\"), s DEFAULT \"text\")",
      "table n2|CREATE TABLE n2(q, q)",
      "table n3|CREATE TABLE n3(q CHECK((SELECT 1)))",
      "table n4|CREATE TABLE n4(q CHECK(q='it''s' OR \"o\"\"k\"))",
      "view x31|CREATE VIEW x31 AS SELECT a IS \"zz\"/**/'s', \"zz\"'s', \"zz\"\"y\" FROM t1",
      "table n5|CREATE TABLE n5 AS SELECT 1",
      "table n6|CREATE TABLE n6(a",
      "table n7|DROP TABLE t1",
      "table n8|",
      "table n9|CREATE TABLE n9(a, b, FOREIGN KEY(a, nosuch) REFERENCES t1(b, c))",
      "table n10|CREATE TABLE n10(a, b, FOREIGN KEY(a, b) REFERENCES t1(b))",
      "table n11|CREATE TABLE n11(a PRIMARY KEY, b PRIMARY KEY)",
      "table n12|CREATE TABLE n12(a INT) WITHOUT ROWID",
      "table n13|CREATE TABLE n13(a, b, PRIMARY KEY(a+1))",
      "table n14|CREATE TABLE n14(a, b, UNIQUE(a, nosuch))",
      "table n15|CREATE TABLE n15(a, g AS (a||\"text\"), h AS (\"a\"))",
      "view x32|CREATE VIEW x32 AS SELECT b\"al\", c \"b\", \"b\"\"c\" FROM t2, (t1)",
      "view x33|CREATE VIEW x33 AS SELECT k IS NULL, k IS NOT NULL, w FROM t3 WHERE k IS NOT NULL AND v IS NULL",
      "view x34|CREATE VIEW x34 AS SELECT [b]\"al\", `c`\"am\", \"b\" \"an\" FROM t1",
      "index x1|CREATE INDEX x1 ON t1(\"b\", \"nosuch\", 'c')",
      "index x2|CREATE INDEX x2 ON nosuch(b)",
      "index x3|CREATE INDEX x3 ON t1(nosuch)",
      "index x4|CREATE INDEX main.x4 ON t1((a), \"b\"||\"text\") WHERE \"c\"=\"text\"",
      "index x5|CREATE INDEX x5 ON v1(a)",
      "index x6|CREATE INDEX x6 ON t1(a) WHERE a IN (SELECT x FROM t2)",
      "view x1|CREATE VIEW x1 AS SELECT nosuch FROM t1",
      "view x2|CREATE VIEW x2 AS SELECT a FROM nosuch",
      "view x3|CREATE VIEW x3 AS SELECT a FROM t1, t5",
      "view x4|CREATE VIEW x4(a) AS SELECT a, b FROM t1",
      "view x5|CREATE VIEW x5 AS SELECT nosuch(a), abs(a, b) FROM t1",
      "view x6|CREATE VIEW x6 AS SELECT ?1 FROM t1",
      "view x7|CREATE VIEW x7 AS SELECT sum(sum(a)), sum(a) OVER (nosuch), max(a) OVER () FROM t1",
      "view x8|CREATE VIEW x8 AS SELECT abs(a) FILTER (WHERE b), count() OVER (ORDER BY max(b)) FROM t1 WHERE sum(a)>1",
      "view x9|CREATE VIEW x9 AS SELECT a.b.c, main.t1.a, temp.t1.a FROM t1",
      "view x10|CREATE VIEW x10 AS SELECT a FROM t1 ORDER BY 5, nosuch",
      "view x11|CREATE VIEW x11 AS SELECT a FROM t1 UNION SELECT x FROM t2 ORDER BY b",
      "view x12|CREATE VIEW x12 AS SELECT a, b FROM t1 UNION SELECT x FROM t2",
      "view x13|CREATE VIEW x13 AS SELECT a FROM t1 UNION SELECT x FROM t2 ORDER BY a COLLATE nocase, 1, main.t1.a",
      "view x14|CREATE VIEW x14 AS SELECT likely(a), unlikely(b), likelihood(a, 0.5), likelihood(a, b), random(), sqlite_version() FROM t1",
      "view x15|CREATE VIEW x15 AS SELECT * FROM t1 WHERE a=b AND a=\"c\" AND 0 AND b ISNULL AND c IS NOT NULL AND NULL IS a",
      "view x16|CREATE VIEW x16 AS SELECT x.* FROM (SELECT t1.*, t2.* FROM t1, t2 ON t1.a=t2.x) AS x JOIN t1 USING (a)",
      "view x17|CREATE VIEW x17 AS SELECT a AS t1, t1.a, t1 FROM t1 WHERE t1 > 0",
      "view x18|CREATE VIEW x18 AS SELECT (SELECT count(*) FROM t1 WHERE t1.a=o.b AND b=o.c) FROM t1 AS o, main.t1, \"main\".'t1' AS p",
      "view x19|CREATE VIEW x19 AS SELECT json_extract(a, b) -> 'x', a ->> b FROM t1",
      "view x20|CREATE VIEW x20 AS WITH t1 AS (SELECT 1 AS a) SELECT a FROM t1",
      "view x21|CREATE VIEW x21 AS WITH q AS MATERIALIZED (SELECT a FROM t1), q2 AS (SELECT a FROM q) SELECT a, (WITH q3(a) AS (SELECT b FROM t1) SELECT a FROM q3) FROM q2",
      "view x22|CREATE VIEW x22 AS SELECT first_value(a) FILTER (WHERE b>1) OVER (ORDER BY c RANGE BETWEEN b PRECEDING AND 2+3 FOLLOWING EXCLUDE TIES) FROM t1",
      "view x23|CREATE VIEW x23 AS SELECT group_concat(b, c ORDER BY a), count(DISTINCT a) FROM t1 GROUP BY 1, a",
      "view x24|CREATE VIEW x24 AS SELECT x FROM t1 LEFT JOIN t2 ON a=x AND t1.b IN (SELECT b FROM t1 WHERE a=y) RIGHT JOIN t3 ON k=b",
      "view x26|CREATE VIEW x26 AS SELECT a FROM t1 LIMIT nosuch",
      "view x27|CREATE VIEW x27 AS SELECT \"a\",\"zz\"'q', \"zz\" 'q', \"zz\"\"y\",\"it's\" FROM t1",
      "trigger x28|CREATE TRIGGER x28 AFTER INSERT ON nosuch BEGIN SELECT 1; END",
      "junk x29|CREATE 1",
      "junk x30|create table",
      0
    },
    { 0, -1 }
  },
  /* 1: triggers */
  {
    "CREATE TABLE t1(a INTEGER PRIMARY KEY, b, c UNIQUE, UNIQUE(b, c));"
    "CREATE TABLE t2(x, y, a);"
    "CREATE TABLE log(m, n);"
    "CREATE VIEW v1 AS SELECT a, b FROM t1;"
    "CREATE TRIGGER r1 AFTER UPDATE OF b, \"c\" ON t1 WHEN new.b<>old.b AND old.c IS NULL BEGIN\n"
    "  INSERT INTO log(m, n) VALUES(new.b, old.\"c\");\n"
    "  UPDATE t1 SET c = b+1, (a, b) = (SELECT a, new.b FROM t1 WHERE b=5) WHERE a=new.a AND rowid>0;\n"
    "  DELETE FROM t1 WHERE b=old.a AND t1.c IN (SELECT x FROM t2 WHERE y=t1.b);\n"
    "  SELECT a, new.a, t1.b FROM t1 WHERE c=raise(IGNORE);\nEND;"
    "CREATE TRIGGER r2 BEFORE INSERT ON t1 BEGIN\n"
    "  INSERT INTO t1(a, b, c) SELECT x, y, new.a FROM t2 WHERE t2.a=new.c ON CONFLICT(b, c) WHERE a>1 DO UPDATE SET b=excluded.b||t1.b, (a,c)=(1,excluded.\"a\") WHERE excluded.c>c;\n"
    "  INSERT INTO t1(c, b) VALUES(1, 2), (3, new.b);\n"
    "  INSERT OR REPLACE INTO t2 VALUES((SELECT max(b) FROM t1), new.b, 1);\n"
    "  INSERT INTO t2(a, x) SELECT a, b FROM t1 WHERE 1 ON CONFLICT DO NOTHING;\nEND;"
    "CREATE TRIGGER r3 INSTEAD OF DELETE ON v1 FOR EACH ROW WHEN old.a>1 BEGIN\n"
    "  UPDATE t2 SET x=t1.b, y=q.c, a=t2.a FROM t1, (SELECT c FROM t1 WHERE a=old.b) AS q WHERE t1.a=t2.x;\n"
    "  UPDATE \"t1\" SET \"b\"=v.b FROM v1 AS v, t2 JOIN t1 AS o ON o.a=t2.a WHERE v.a=\"t1\".a;\n"
    "  DELETE FROM t2 WHERE EXISTS(WITH w AS (SELECT a FROM t1) SELECT a FROM w WHERE w.a=t2.x);\nEND;"
    "CREATE TRIGGER \"r 4\" DELETE ON t2 BEGIN INSERT INTO t1 VALUES(1,2,3) ON CONFLICT(a) DO UPDATE SET c=\"dq\"; END;",
    "CREATE TEMP TABLE t3(a REFERENCES t1(a), b);"
    "CREATE TEMP VIEW tv AS SELECT t1.a, t3.b FROM t1, t3;"
    "CREATE TEMP TRIGGER tr1 AFTER INSERT ON main.t1 BEGIN INSERT INTO t3 VALUES(new.a, new.b); UPDATE t1 SET b=(SELECT b FROM t3); END;"
    "CREATE TEMP TRIGGER tr2 AFTER UPDATE OF a ON t3 BEGIN UPDATE t2 SET x=old.a FROM t1 WHERE t1.a=new.a; END;",
    "main.t1 main.t2 temp.t3",
    {
      "trigger z1|CREATE TRIGGER z1 AFTER INSERT ON nosuch BEGIN SELECT 1; END",
      "trigger z2|CREATE TRIGGER z2 AFTER INSERT ON t1 BEGIN INSERT INTO nosuch VALUES(1); END",
      "trigger z3|CREATE TRIGGER z3 AFTER INSERT ON t1 WHEN nosuch BEGIN SELECT 1; END",
      "trigger z4|CREATE TRIGGER z4 AFTER INSERT ON t1 BEGIN SELECT nosuch FROM t1; END",
      "trigger z5|CREATE TRIGGER z5 AFTER INSERT ON t1 BEGIN UPDATE t2 SET x=nosuch; END",
      "trigger z6|CREATE TRIGGER z6 AFTER INSERT ON t1 BEGIN UPDATE t2 SET x=1 WHERE nosuch; END",
      "trigger z7|CREATE TRIGGER z7 AFTER INSERT ON t1 BEGIN UPDATE t2 SET x=1 FROM nosuch; END",
      "trigger z8|CREATE TRIGGER z8 AFTER INSERT ON t1 BEGIN UPDATE t2 SET x=1 FROM (SELECT nosuch FROM t1); END",
      "trigger z9|CREATE TRIGGER z9 AFTER INSERT ON t1 BEGIN INSERT INTO t2 VALUES(1,2,3) ON CONFLICT(nosuch) DO UPDATE SET x=1; END",
      "trigger z10|CREATE TRIGGER z10 AFTER INSERT ON t1 BEGIN INSERT INTO t2 VALUES(1,2,3) ON CONFLICT(x) DO UPDATE SET x=nosuch; END",
      "trigger z11|CREATE TRIGGER z11 AFTER INSERT ON t1 BEGIN INSERT INTO t2 VALUES(1,2,3) ON CONFLICT(x) DO UPDATE SET x=1 WHERE nosuch; END",
      "trigger z12|CREATE TRIGGER z12 AFTER INSERT ON t1 BEGIN INSERT INTO t2 VALUES(1,2,3) ON CONFLICT(x) WHERE nosuch DO UPDATE SET x=1; END",
      "trigger z13|CREATE TRIGGER z13 AFTER INSERT ON t1 BEGIN DELETE FROM t2 WHERE old.a; END",
      "trigger z14|CREATE TRIGGER z14 AFTER DELETE ON t1 BEGIN DELETE FROM main.t2; END",
      "trigger z15|CREATE TRIGGER z15 AFTER UPDATE OF nosuch, B, a ON t1 BEGIN SELECT \"new\".\"a\", main.t1.a, new.rowid FROM t1; END",
      "trigger z16|CREATE TRIGGER z16 INSTEAD OF INSERT ON t1 BEGIN SELECT 1; END",
      "trigger z17|CREATE TRIGGER z17 AFTER INSERT ON v1 BEGIN SELECT 1; END",
      "trigger z18|CREATE TRIGGER r1 AFTER INSERT ON t2 BEGIN INSERT INTO t1(A, B) VALUES(1, 2); UPDATE T1 SET \"C\"=c||\"dq\"'s'; SELECT 'x', \"dq\" FROM T1; END",
      "trigger z19|CREATE TRIGGER main.z19 AFTER INSERT ON t1 WHEN \"dq\" BEGIN UPDATE t1 SET a=\"dq\" WHERE \"dq\"; DELETE FROM t1 WHERE \"dq\"='x'; END",
      "trigger z20|CREATE TRIGGER z20 AFTER INSERT ON sqlite_schema BEGIN SELECT 1; END",
      "trigger z21|CREATE TRIGGER z21 AFTER INSERT ON t1 BEGIN SELECT ?1; END",
      "trigger z22|CREATE TRIGGER z22 AFTER INSERT ON t1 BEGIN INSERT INTO t1(b) SELECT b FROM t1 UNION SELECT x FROM t2 ORDER BY 1; REPLACE INTO v1 SELECT * FROM v1; END",
      "trigger z23|CREATE TRIGGER z23 AFTER INSERT ON t1 BEGIN SELECT sum(a) OVER (PARTITION BY new.b ORDER BY b) FROM t1 GROUP BY c; END",
      "trigger z24|CREATE TRIGGER z24 AFTER INSERT ON t1 BEGIN SELECT nosuch(1); SELECT raise(ABORT, 'm'); END",
      "trigger z25|CREATE TRIGGER z25 AFTER INSERT ON t1 BEGIN INSERT INTO t1 VALUES(1,2,3) ON CONFLICT(a) DO UPDATE SET b=t1.b ON CONFLICT(c) DO UPDATE SET a=c, c=excluded.b WHERE c=1 RETURNING a; END",
      "trigger z26|CREATE TRIGGER z26 AFTER INSERT ON t1 BEGIN INSERT INTO t1 VALUES(1,2,3) ON CONFLICT(a) DO UPDATE SET b=t1.b ON CONFLICT(c) DO UPDATE SET a=c, c=excluded.b WHERE c=1; END",
      "trigger z28|CREATE TRIGGER z28 AFTER INSERT ON t1 BEGIN DELETE FROM t2 WHERE EXISTS(WITH t1 AS (SELECT 1 AS b) SELECT b FROM t1);\n"
        "  DELETE FROM t2 WHERE EXISTS(WITH q(b) AS (SELECT b FROM t1) SELECT b FROM q); END",
      "trigger z29|CREATE TRIGGER z29 AFTER INSERT ON t1 BEGIN SELECT (WITH q AS (SELECT a, b FROM t1 AS \"t1\") SELECT max(b) FROM q); END",
      "trigger z30|CREATE TRIGGER z30 AFTER INSERT ON t1 BEGIN UPDATE t1 SET b=5, c=7 FROM t2 JOIN (SELECT a AS b, b AS c FROM t1) ON b=x AND c=1;\n"
        "  SELECT b\"al\" FROM t2, (t1); END",
      "view z27|CREATE VIEW z27 AS SELECT a FROM t3",
      0
    },
    { 0, M_AUTH|M_FKEYS, -1 }
  },
  /* 2: the modes */
  {
    "CREATE TABLE t1(a INTEGER PRIMARY KEY, b REFERENCES t1(a), CHECK(t1.a>0));"
    "CREATE TABLE t2(x REFERENCES t1(b), y DEFAULT \"text\");"
    "CREATE INDEX i1 ON t1(b) WHERE t1.b>0;"
    "CREATE VIEW v1 AS SELECT t1.a, \"text\" FROM t1;"
    "CREATE TRIGGER r1 AFTER INSERT ON t1 BEGIN UPDATE t1 SET b=1 WHERE t1.a=new.a; END;",
    0,
    "main.t1",
    {
      "table b1|CREATE TABLE b1(a CHECK(nosuch))",
      "table b2|CREATE TABLE b2(a, b REFERENCES t1(a), b2 CHECK(\"text\"))",
      "table b3|CREATE TABLE b3(",
      "table b4|CREAT",
      "index b5|CREATE INDEX b5 ON t1(\"text\")",
      "view b6|CREATE VIEW b6 AS SELECT nosuch FROM t1",
      "view b7|CREATE VIEW b7 AS SELECT * FROM nosuch",
      "trigger b8|CREATE TRIGGER b8 AFTER INSERT ON t1 BEGIN SELECT nosuch FROM t1; END",
      "trigger b9|CREATE TRIGGER b9 AFTER INSERT ON t1 BEGIN SELECT \"text\"; END",
      0
    },
    { 0, M_LEGACY, M_FKEYS, M_LEGACY|M_FKEYS, M_WRITABLE, M_NODQS, M_AUTH, -1 }
  },
};
