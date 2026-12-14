-- Window functions (E17)
CREATE TABLE w(g TEXT, v INT);
INSERT INTO w VALUES ('a', 1), ('a', 3), ('a', 3), ('b', 2), ('b', 5), ('b', 7), ('c', 4);
SELECT g, v, row_number() OVER (ORDER BY v, g), rank() OVER (ORDER BY v), dense_rank() OVER (ORDER BY v) FROM w ORDER BY v, g;
SELECT g, v, sum(v) OVER (PARTITION BY g ORDER BY v), count(*) OVER (PARTITION BY g) FROM w ORDER BY g, v;
SELECT v, lag(v) OVER (ORDER BY v), lead(v, 2, -1) OVER (ORDER BY v), first_value(v) OVER (ORDER BY v), last_value(v) OVER (ORDER BY v ROWS BETWEEN UNBOUNDED PRECEDING AND UNBOUNDED FOLLOWING) FROM w ORDER BY v;
SELECT v, ntile(3) OVER (ORDER BY v), percent_rank() OVER (ORDER BY v), cume_dist() OVER (ORDER BY v), nth_value(v, 3) OVER (ORDER BY v) FROM w ORDER BY v;
SELECT v, sum(v) OVER (ORDER BY v ROWS BETWEEN 1 PRECEDING AND 1 FOLLOWING), avg(v) OVER (ORDER BY v RANGE BETWEEN 1 PRECEDING AND CURRENT ROW) FROM w ORDER BY v;
SELECT v, count(*) OVER (ORDER BY v GROUPS BETWEEN 1 PRECEDING AND CURRENT ROW EXCLUDE TIES) FROM w ORDER BY v;
SELECT g, v, sum(v) FILTER (WHERE v > 2) OVER win FROM w WINDOW win AS (PARTITION BY g) ORDER BY g, v;
