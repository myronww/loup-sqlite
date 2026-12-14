/* The minimum C the stopgap driver needs: hosted native Loup cannot read
   memory behind a C pointer, so out-parameters and returned char* go through
   these helpers. Every value crosses as a 64-bit word. */
#include <stdint.h>
#include "sqlite3.h"

int64_t shim_open(const char *path) {
    sqlite3 *db = 0;
    if (sqlite3_open(path, &db) != SQLITE_OK) { sqlite3_close(db); return 0; }
    return (int64_t)(intptr_t)db;
}

int64_t shim_prepare(int64_t db, const char *sql) {
    sqlite3_stmt *st = 0;
    if (sqlite3_prepare_v2((sqlite3 *)(intptr_t)db, sql, -1, &st, 0) != SQLITE_OK) return 0;
    return (int64_t)(intptr_t)st;
}

int64_t shim_byte(int64_t p, int64_t i) { return ((const unsigned char *)(intptr_t)p)[i]; }
