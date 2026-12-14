/*
** sqlite-oracle: run a SQL script against reference C SQLite 3.46.0 and print every
** observable result in the canonical text form the Loup port's runner also prints.
**
**   sqlite-oracle [--db PATH] SCRIPT.sql
**
** Canonical form, one line per event (see oracle/README.md):
**   stmt <n>                         a statement starts (n counts from 1)
**   columns "<name>"|"<name>"...     its result column names, escaped like text (omitted when none)
**   row <value>|<value>...           one result row
**   ok changes=<n> last_insert_rowid=<n>
**   error <extended code> <message>  the statement failed (prepare or step); the script goes on
** Values: n (NULL), i:<int64>, r:<16 hex digits of the IEEE-754 bits>, t:"<escaped text>", b:x'<hex>'.
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "sqlite3.h"

static void put_text(const unsigned char *z, int n){
  int i;
  putchar('"');
  for(i=0; i<n; i++){
    unsigned char c = z[i];
    switch( c ){
      case '"':  fputs("\\\"", stdout); break;
      case '\\': fputs("\\\\", stdout); break;
      case '\n': fputs("\\n", stdout); break;
      case '\r': fputs("\\r", stdout); break;
      case '\t': fputs("\\t", stdout); break;
      default:
        if( c<0x20 || c==0x7f ) printf("\\u%04x", c);
        else putchar(c);
    }
  }
  putchar('"');
}

static void put_value(sqlite3_stmt *st, int i){
  switch( sqlite3_column_type(st, i) ){
    case SQLITE_NULL:    fputs("n", stdout); break;
    case SQLITE_INTEGER: printf("i:%lld", (long long)sqlite3_column_int64(st, i)); break;
    case SQLITE_FLOAT: {
      double r = sqlite3_column_double(st, i);
      uint64_t bits;
      memcpy(&bits, &r, sizeof(bits));
      printf("r:%016llx", (unsigned long long)bits);
      break;
    }
    case SQLITE_TEXT:
      fputs("t:", stdout);
      put_text(sqlite3_column_text(st, i), sqlite3_column_bytes(st, i));
      break;
    default: {
      const unsigned char *p = sqlite3_column_blob(st, i);
      int n = sqlite3_column_bytes(st, i), k;
      fputs("b:x'", stdout);
      for(k=0; k<n; k++) printf("%02x", p[k]);
      putchar('\'');
    }
  }
}

static char *read_file(const char *path){
  FILE *f = fopen(path, "rb");
  long n;
  char *buf;
  if( !f ){ perror(path); exit(2); }
  fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
  buf = malloc(n+1);
  if( !buf || fread(buf, 1, n, f)!=(size_t)n ){ fprintf(stderr, "%s: read failed\n", path); exit(2); }
  buf[n] = 0;
  fclose(f);
  return buf;
}

/* After a prepare error the tail is unreliable: skip to the end of the first complete statement. */
static const char *skip_statement(const char *z){
  const char *p;
  for(p=z; *p; p++){
    if( *p==';' ){
      size_t n = (size_t)(p - z) + 1;
      char *s = malloc(n+1);
      int done;
      memcpy(s, z, n); s[n] = 0;
      done = sqlite3_complete(s);
      free(s);
      if( done ) return p+1;
    }
  }
  return p;
}

int main(int argc, char **argv){
  const char *dbpath = ":memory:", *script = 0;
  sqlite3 *db;
  char *sql;
  const char *z;
  int i, n = 0;
  for(i=1; i<argc; i++){
    if( strcmp(argv[i], "--db")==0 && i+1<argc ) dbpath = argv[++i];
    else script = argv[i];
  }
  if( !script ){ fprintf(stderr, "usage: sqlite-oracle [--db PATH] SCRIPT.sql\n"); return 2; }
  sql = read_file(script);
  /* Deterministic random() and randomblob(): seed the PRNG with a fixed value. */
  sqlite3_test_control(SQLITE_TESTCTRL_PRNG_SEED, 1, (sqlite3*)0);
  /* Text-to-float and float-to-text without 80-bit long double: the port has only 64-bit doubles, and
  ** SQLite's double-double path is what it ports. sqlite3_initialize() resets the flag, so run it first. */
  sqlite3_initialize();
  if( sqlite3_test_control(SQLITE_TESTCTRL_USELONGDOUBLE, 0)!=0 ){
    fprintf(stderr, "could not turn off long double\n");
    return 2;
  }
  if( sqlite3_open(dbpath, &db)!=SQLITE_OK ){
    fprintf(stderr, "open %s: %s\n", dbpath, sqlite3_errmsg(db));
    return 2;
  }
  sqlite3_extended_result_codes(db, 1);
  z = sql;
  while( *z ){
    sqlite3_stmt *st = 0;
    const char *tail = 0;
    int rc = sqlite3_prepare_v2(db, z, -1, &st, &tail);
    if( rc!=SQLITE_OK ){
      printf("stmt %d\n", ++n);
      printf("error %d %s\n", sqlite3_extended_errcode(db), sqlite3_errmsg(db));
      z = skip_statement(z);
      continue;
    }
    if( !st ){ z = tail; continue; }   /* whitespace or comments only */
    printf("stmt %d\n", ++n);
    {
      int nc = sqlite3_column_count(st), k;
      if( nc>0 ){
        fputs("columns ", stdout);
        for(k=0; k<nc; k++){
          const char *nm = sqlite3_column_name(st, k);
          if( k ) putchar('|');
          put_text((const unsigned char*)nm, (int)strlen(nm));
        }
        putchar('\n');
      }
      while( (rc = sqlite3_step(st))==SQLITE_ROW ){
        fputs("row ", stdout);
        for(k=0; k<nc; k++){ if( k ) putchar('|'); put_value(st, k); }
        putchar('\n');
      }
    }
    if( rc==SQLITE_DONE ){
      printf("ok changes=%lld last_insert_rowid=%lld\n",
             (long long)sqlite3_changes64(db), (long long)sqlite3_last_insert_rowid(db));
    }else{
      printf("error %d %s\n", sqlite3_extended_errcode(db), sqlite3_errmsg(db));
    }
    sqlite3_finalize(st);
    z = tail;
  }
  sqlite3_close(db);
  free(sql);
  return 0;
}
