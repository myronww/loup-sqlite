-- Numeric rendering and math functions (E01, E19)
SELECT 0.1, 1.0, 1e300, 1e-300, 123456789012345680.0, 3.141592653589793, -0.0, 1e15, 1e16, 1.5e-7;
SELECT CAST(0.1 AS TEXT), CAST(1.0 AS TEXT), CAST(1e300 AS TEXT), CAST(123456789.123 AS TEXT), CAST(1e15 AS TEXT), CAST(1e16 AS TEXT);
SELECT CAST(100.0 AS TEXT), CAST(2.5e-5 AS TEXT), CAST(-1234.5 AS TEXT), CAST(9007199254740993.0 AS TEXT), CAST(0.30000000000000004 AS TEXT);
SELECT round(2.5), round(-2.5), round(1.005, 2), round(123.456, -1), round(1e20), ceil(1.2), floor(-1.2), trunc(-1.7);
SELECT sqrt(2), pow(2, 10), power(2, 0.5), exp(1), ln(10), log(100), log(2, 8), log2(8), log10(1000);
SELECT sin(1), cos(1), tan(1), asin(0.5), acos(0.5), atan(1), atan2(1, 2), pi(), degrees(pi()), radians(180);
SELECT sinh(1), cosh(1), tanh(1), asinh(1), acosh(2), atanh(0.5), mod(7, 3), mod(-7.5, 2), sign(-3), sign(0.0), sign('x');
SELECT sqrt(-1), ln(0), log(-1), acos(2), max(1, 2.0, '3'), min(1, 'a', x'00'), max(NULL, 1);
SELECT '12' + 3, '1.5e2' * 2, 'abc' + 1, ' 7 ' + 0, '0x10' + 0, '-' + 1, x'3132' + 0;
