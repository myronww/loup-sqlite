-- oracle: file
-- An on-disk database in rollback-journal mode; the golden pins the file bytes (E06, E08)
PRAGMA page_size = 1024;
PRAGMA journal_mode = DELETE;
CREATE TABLE t(id INTEGER PRIMARY KEY, v TEXT);
CREATE INDEX t_v ON t(v);
WITH RECURSIVE c(n) AS (SELECT 1 UNION ALL SELECT n + 1 FROM c WHERE n < 2000)
  INSERT INTO t SELECT n, printf('row-%05d-%s', n, hex(zeroblob(n % 50))) FROM c;
DELETE FROM t WHERE id % 3 = 0;
UPDATE t SET v = v || '!' WHERE id % 7 = 0;
INSERT INTO t VALUES (5000, hex(zeroblob(3000)));
PRAGMA page_count;
PRAGMA freelist_count;
PRAGMA integrity_check;
SELECT count(*), sum(length(v)) FROM t;
