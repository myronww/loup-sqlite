-- oracle: file
-- An on-disk database in WAL mode with auto-vacuum; the golden pins the checkpointed file bytes (E07, E08)
PRAGMA page_size = 4096;
PRAGMA auto_vacuum = FULL;
PRAGMA journal_mode = WAL;
CREATE TABLE kv(k TEXT PRIMARY KEY, v BLOB) WITHOUT ROWID;
WITH RECURSIVE c(n) AS (SELECT 1 UNION ALL SELECT n + 1 FROM c WHERE n < 500)
  INSERT INTO kv SELECT printf('key%04d', n), zeroblob(n * 3) FROM c;
DELETE FROM kv WHERE k > 'key0300';
PRAGMA wal_checkpoint(TRUNCATE);
PRAGMA page_count;
PRAGMA integrity_check;
PRAGMA journal_mode = DELETE;
