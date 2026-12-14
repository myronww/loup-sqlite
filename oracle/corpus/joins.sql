-- Joins (E15)
CREATE TABLE a(id INTEGER PRIMARY KEY, x TEXT);
CREATE TABLE b(id INTEGER PRIMARY KEY, aid INT, y TEXT);
INSERT INTO a VALUES (1, 'a1'), (2, 'a2'), (3, 'a3');
INSERT INTO b VALUES (10, 1, 'b10'), (11, 1, 'b11'), (12, 4, 'b12');
SELECT a.x, b.y FROM a JOIN b ON b.aid = a.id ORDER BY 1, 2;
SELECT a.x, b.y FROM a LEFT JOIN b ON b.aid = a.id ORDER BY 1, 2;
SELECT a.x, b.y FROM a RIGHT JOIN b ON b.aid = a.id ORDER BY 1, 2;
SELECT a.x, b.y FROM a FULL OUTER JOIN b ON b.aid = a.id ORDER BY 1, 2;
SELECT count(*) FROM a CROSS JOIN b;
SELECT * FROM a NATURAL JOIN b ORDER BY 1;
SELECT * FROM a JOIN b USING (id);
SELECT a.x, (SELECT count(*) FROM b WHERE b.aid = a.id) AS n FROM a ORDER BY a.id;
SELECT x FROM a WHERE id IN (SELECT aid FROM b) ORDER BY x;
SELECT x FROM a WHERE NOT EXISTS (SELECT 1 FROM b WHERE b.aid = a.id) ORDER BY x;
SELECT a1.x, a2.x FROM a a1, a a2 WHERE a1.id < a2.id ORDER BY 1, 2;
