-- Storage classes, column affinity and type conversion (E09)
CREATE TABLE t(i INTEGER, r REAL, n NUMERIC, x TEXT, b BLOB, none);
INSERT INTO t VALUES ('42', '42', '42', 42, 42, 42);
INSERT INTO t VALUES ('4.0', '4', '4.0', 4.0, 4.0, 4.0);
INSERT INTO t VALUES ('1e3', '1e3', '1e3', 1e3, x'31', '1e3');
INSERT INTO t VALUES (' 12 ', 'abc', '0x10', NULL, 'text', x'00');
INSERT INTO t VALUES (9223372036854775807, 9223372036854775807, '9223372036854775808', -0.0, 1, 2.5);
SELECT typeof(i), i, typeof(r), r, typeof(n), n, typeof(x), x, typeof(b), b, typeof(none), none FROM t;
SELECT CAST('12abc' AS INTEGER), CAST('  -3.7e2xyz' AS REAL), CAST(3.99 AS INTEGER), CAST(-3.99 AS INTEGER);
SELECT CAST(x'414243' AS TEXT), CAST('abc' AS BLOB), CAST(123 AS TEXT) || '', CAST(1e20 AS INTEGER), CAST(-1e20 AS INTEGER);
SELECT 1 = 1.0, '1' = 1, 'a' < 'b', x'00' > 'zzz', NULL = NULL, NULL IS NULL, 2 IS NOT 3;
SELECT 10 / 4, 10.0 / 4, 10 % 4, -10 % 3, 10 % -3, 5.5 % 2, 1 << 62, 1 << 63, 1 << 64, -1 >> 1, ~5;
SELECT 9223372036854775807 + 1, -9223372036854775808 - 1, 9223372036854775807 * 2, 0.1 + 0.2, 1e308 * 10, -(1e308 * 10);
SELECT typeof(9223372036854775807 + 1), 1/0, 1%0, 1.0/0, abs(-5), abs(-5.5), abs(NULL);
