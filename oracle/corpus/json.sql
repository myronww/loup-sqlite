-- JSON and JSONB (E20)
SELECT json('{"a":1, "b":[1,2,{"c":null}]}'), json_valid('{"a":1}'), json_valid('{a:1}'), json_valid('{a:1}', 2);
SELECT json_extract('{"a":{"b":[10,20]}}', '$.a.b[1]'), '{"a":2}' -> '$.a', '{"a":"x"}' ->> '$.a', '[1,2,3]' ->> 2;
SELECT json_array(1, 'two', NULL, 3.5), json_object('k', 1, 'n', NULL), json_quote('a"b'), json_type('[1]'), json_type('{"x":1.5}', '$.x');
SELECT json_insert('{"a":1}', '$.b', 2), json_replace('{"a":1}', '$.a', 'z'), json_set('{"a":1}', '$.c[#]', 7), json_remove('[1,2,3]', '$[1]');
SELECT json_patch('{"a":1,"b":2}', '{"b":null,"c":3}'), json_array_length('[1,2,3]'), json_array_length('{"x":[1]}', '$.x');
SELECT hex(jsonb('{"a":1}')), json(jsonb('[1,"x",true]')), json_error_position('{"a":}'), json_pretty('{"a":[1,2]}');
SELECT key, value, type, path FROM json_each('{"x":1,"y":[2,3]}');
SELECT fullkey, atom FROM json_tree('{"x":{"y":5}}') WHERE atom IS NOT NULL;
SELECT json_group_array(x), json_group_object(x, x * 2) FROM (SELECT 1 AS x UNION ALL SELECT 2);
SELECT json('{"a":1e400}'), json_extract('{"a":-0.0}', '$.a'), json('[1.0, 1e10, 123456789012345678901]');
SELECT json('{bad');
