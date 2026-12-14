-- Core string functions (E19)
SELECT length('héllo'), octet_length('héllo'), length(x'0001'), upper('héllo abc'), lower('ABC Ü');
SELECT substr('abcdef', 2, 3), substr('abcdef', -3), substr('abcdef', 0, 2), substr('abcdef', 3, -2), substring('héllo', 2, 2);
SELECT instr('hello world', 'o'), instr('abc', ''), instr(x'010203', x'03'), replace('aaa', 'a', 'bb'), replace('abc', '', 'x');
SELECT trim('  x  '), ltrim('xxyxy', 'x'), rtrim('abc  '), trim('--a--', '-'), '[' || trim(x'20') || ']';
SELECT hex('abc'), hex(12), hex(x'00ff'), unhex('414243'), unhex('41 42', ' '), unhex('zz');
SELECT quote('it''s'), quote(1.5), quote(NULL), quote(x'abcd'), quote(10);
SELECT char(72, 105, 9731), unicode('☃'), unicode(''), concat('a', NULL, 1, 2.5), concat_ws('-', 'a', NULL, 'b');
SELECT 'abc' LIKE 'A%', 'abc' LIKE 'a_c', 'a%c' LIKE 'a\%c' ESCAPE '\', 'abc' GLOB 'a*', 'abc' GLOB 'A*', 'x' GLOB '[a-z]';
SELECT soundex('Robert'), soundex('Tymczak'), format('%d %5.2f %s %q %Q %x', 42, 3.14159, 'str', 'it''s', NULL, 255);
SELECT printf('%-5s|%05d|%.3e|%g|%c', 'ab', 42, 12345.678, 0.0001, 'xyz'), printf('%,d', 1234567), printf('%10.4s|', 'abcdefgh');
SELECT 'a' || 1 || 2.5 || NULL, 'x' || x'41', typeof('a' || 1);
