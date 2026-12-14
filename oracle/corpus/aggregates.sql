-- Aggregates, GROUP BY, HAVING, DISTINCT (E15, E19)
CREATE TABLE s(g TEXT, v);
INSERT INTO s VALUES ('a', 1), ('a', 2), ('a', NULL), ('b', 2.5), ('b', '3'), ('c', NULL), ('b', 2.5);
SELECT count(*), count(v), sum(v), total(v), avg(v), min(v), max(v) FROM s;
SELECT g, count(*), count(v), sum(v), avg(v), group_concat(v), group_concat(v, ';') FROM s GROUP BY g ORDER BY g;
SELECT g, sum(v) AS t FROM s GROUP BY g HAVING t > 2 ORDER BY t DESC;
SELECT count(DISTINCT v), sum(DISTINCT v), group_concat(DISTINCT g) FROM s;
SELECT string_agg(g, '+' ORDER BY v DESC, g) FROM s;
SELECT sum(x) FROM (SELECT 9223372036854775807 AS x UNION ALL SELECT 1);
SELECT total(x), avg(x) FROM (SELECT 9223372036854775807 AS x UNION ALL SELECT 1);
SELECT sum(x) FROM (SELECT 0.1 AS x UNION ALL SELECT 0.2 UNION ALL SELECT 0.3 UNION ALL SELECT -0.6);
SELECT max(v), g FROM s;
SELECT DISTINCT g FROM s ORDER BY g DESC;
SELECT count(*) FROM s WHERE 0;
