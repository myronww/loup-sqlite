-- Date and time functions with fixed inputs (E19)
SELECT date('2024-02-28', '+1 day'), date('2024-02-28', '+2 days'), date('2023-02-28', '+1 day'), datetime('2024-01-31', '+1 month');
SELECT julianday('2000-01-01 12:00:00'), unixepoch('2024-05-23 13:25:27'), datetime(1716470727, 'unixepoch'), datetime(2460454.0);
SELECT strftime('%Y-%m-%d %H:%M:%f %j %w %W %s', '2024-05-23 13:25:27.123'), strftime('%U %u %V %G %g %e %k %l %p %R %T', '2024-01-01 08:05:00');
SELECT date('2024-05-23', 'start of month'), date('2024-05-23', 'start of year'), date('2024-05-23', 'weekday 0'), time('13:25:27', '+90 minutes');
SELECT datetime('2024-05-23 13:25:27', 'subsec'), datetime('2024-05-23T13:25:27.5Z'), datetime('2024-05-23 13:25:27+02:00'), date('2024-13-01');
SELECT timediff('2024-05-23', '2023-01-01'), timediff('2023-01-01', '2024-05-23 12:00:00'), datetime(1716470727000, 'auto'), datetime(2460454.5, 'auto');
SELECT date('-0001-01-01'), date('9999-12-31', '+1 day'), julianday('nonsense'), date(NULL);
