-- Error codes and messages (E11, E24)
SELECT * FROM missing;
SELECT nosuchcol FROM sqlite_schema;
SELECT 1 +;
CREATE TABLE t(x); CREATE TABLE t(y);
INSERT INTO t VALUES (1, 2);
SELECT abs('a', 'b');
SELECT nosuchfunc(1);
SELECT * FROM t WHERE x = ?1 AND x = ?2;
DROP TABLE nothere;
SELECT 'unterminated;
SELECT x'0g';
SELECT 99999999999999999999;
SELECT -9223372036854775808, -(-9223372036854775808);
SELECT randomblob(-1) IS NOT NULL, zeroblob(3), length(zeroblob(1000000));
