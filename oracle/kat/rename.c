/* Known answers for the SQL functions with which ALTER TABLE edits the CREATE statements of the schema (alter.c's
** sqlite_rename_column(), sqlite_rename_table(), sqlite_rename_quotefix(), sqlite_rename_test() and
** sqlite_drop_column(); E13 s2), for packages/sqlite/tests/rename_test.lpscr. gen.sh writes tests/data/rename.kat with
** it.
**
** It includes the plain amalgamation. For each case it makes a database with the case's schema, opens it again, and
** calls the functions through SELECT statements (SQLITE_TESTCTRL_INTERNAL_FUNCTIONS): on the statement of each object
** of the schema, and on the case's other statements, for each table and column of the case. The output is
**
**   case N
**   row iDb type name tbl_name rootpage sql       a row of sqlite_schema (hex; "-" empty, "!" NULL)
**   db iDb name open meta1 .. meta5 pages
**   flags N                                       the bits of mode below, for the calls that follow
**   F arg ..                                      a call: C rename_column, T rename_table, Q rename_quotefix,
**                                                 K rename_test, D drop_column; an argument is a hex text, "!" NULL,
**                                                 "#N" an integer, or "@I" the sql of row I (from 0) and "$I" the text I
**   t N hex                                       a text of the case (its other statements)
**   = result                                      hex, "!" NULL, "#N" an integer, or "E code hex" an error
*/
#include "sqlite3.c"
#include <stdio.h>

#define M_LEGACY    1   /* PRAGMA legacy_alter_table */
#define M_FKEYS     2   /* PRAGMA foreign_keys */
#define M_WRITABLE  4   /* PRAGMA writable_schema */
#define M_NODQS     8   /* SQLITE_DBCONFIG_DQS_DDL and _DML off */
#define M_AUTH     16   /* an authorizer that denies everything */

typedef struct Case Case;
struct Case {
  const char *zSchema;            /* The statements that make the main schema */
  const char *zTemp;              /* and the temp schema, or 0 */
  const char *zTables;            /* The tables to alter: "db.table", separated by spaces */
  const char *azText[80];         /* Other statements to pass to the functions, each "type name|sql" */
  int aMode[8];                   /* The modes to run the calls in, up to a -1 */
};

#include "rename_cases.h"

static void hexBytes(const char *z, int n){
  int i;
  if( n==0 ) printf("-");
  for(i=0; i<n; i++) printf("%02x", (unsigned char)z[i]);
}
static void hexCol(sqlite3_stmt *p, int i){
  if( sqlite3_column_type(p, i)==SQLITE_NULL ){
    printf(" !");
  }else{
    const char *z = (const char*)sqlite3_column_text(p, i);
    printf(" ");
    hexBytes(z, sqlite3_column_bytes(p, i));
  }
}
static void must(sqlite3 *db, const char *zSql){
  char *zErr = 0;
  if( sqlite3_exec(db, zSql, 0, 0, &zErr)!=SQLITE_OK ){
    fprintf(stderr, "rename: %s\n%s\n", zErr, zSql);
    exit(1);
  }
}

static int bDeny = 0;
static int authCb(void *p, int c, const char *z1, const char *z2, const char *z3, const char *z4){
  return bDeny ? SQLITE_DENY : SQLITE_OK;
}

/* The objects: the rows of the schemas, then the texts of the case */
typedef struct Obj Obj;
struct Obj { int iDb; char *zType; char *zName; char *zSql; int bText; int iText; };
static Obj aObj[400];
static int nObj;

typedef struct Arg Arg;
struct Arg { int eType; int i; const char *z; };       /* 0 NULL, 1 integer, 2 text, 3 the sql of the object i */
static Arg aNull(void){ Arg a; memset(&a, 0, sizeof(a)); return a; }
static Arg aInt(int i){ Arg a = aNull(); a.eType = 1; a.i = i; return a; }
static Arg aTxt(const char *z){ Arg a = aNull(); a.eType = z ? 2 : 0; a.z = z; return a; }
static Arg aObjSql(int i){ Arg a = aNull(); a.eType = 3; a.i = i; return a; }

static void call(sqlite3 *db, char cFunc, const char *zFunc, int nArg, const Arg *a){
  char zSql[200];
  sqlite3_stmt *pStmt = 0;
  int i, rc, n;
  n = snprintf(zSql, sizeof(zSql), "SELECT %s(", zFunc);
  for(i=0; i<nArg; i++) n += snprintf(&zSql[n], sizeof(zSql)-n, i ? ",?" : "?");
  snprintf(&zSql[n], sizeof(zSql)-n, ")");
  if( sqlite3_prepare_v2(db, zSql, -1, &pStmt, 0)!=SQLITE_OK ){
    fprintf(stderr, "rename: %s\n", sqlite3_errmsg(db));
    exit(1);
  }
  printf("%c", cFunc);
  for(i=0; i<nArg; i++){
    const char *z = a[i].z;
    if( a[i].eType==3 ){
      const Obj *o = &aObj[a[i].i];
      z = o->zSql;
      if( o->bText ) printf(" $%d", o->iText); else printf(" @%d", a[i].i);
    }else if( a[i].eType==2 ){
      printf(" ");
      hexBytes(z, (int)strlen(z));
    }else if( a[i].eType==1 ){
      printf(" #%d", a[i].i);
    }else{
      printf(" !");
    }
    if( a[i].eType>=2 ) sqlite3_bind_text(pStmt, i+1, z, -1, SQLITE_STATIC);
    if( a[i].eType==1 ) sqlite3_bind_int(pStmt, i+1, a[i].i);
  }
  bDeny = 1;
  rc = sqlite3_step(pStmt);
  bDeny = 0;
  if( rc==SQLITE_ROW ){
    if( sqlite3_column_type(pStmt, 0)==SQLITE_INTEGER ){
      printf("\n= #%d\n", sqlite3_column_int(pStmt, 0));
    }else{
      printf("\n=");
      hexCol(pStmt, 0);
      printf("\n");
    }
    sqlite3_finalize(pStmt);
  }else{
    rc = sqlite3_finalize(pStmt);
    printf("\n= E %d ", rc);
    hexBytes(sqlite3_errmsg(db), (int)strlen(sqlite3_errmsg(db)));
    printf("\n");
  }
}

static void readRows(sqlite3 *db, int iDb){
  sqlite3_stmt *pStmt;
  int i;
  sqlite3_prepare_v2(db, iDb ? "SELECT * FROM temp.sqlite_schema ORDER BY rowid"
                             : "SELECT * FROM main.sqlite_schema ORDER BY rowid", -1, &pStmt, 0);
  while( sqlite3_step(pStmt)==SQLITE_ROW ){
    Obj *o = &aObj[nObj++];
    memset(o, 0, sizeof(*o));
    o->iDb = iDb;
    o->zType = strdup((const char*)sqlite3_column_text(pStmt, 0));
    o->zName = strdup((const char*)sqlite3_column_text(pStmt, 1));
    if( sqlite3_column_text(pStmt, 4) ) o->zSql = strdup((const char*)sqlite3_column_text(pStmt, 4));
    printf("row %d", iDb);
    for(i=0; i<5; i++) hexCol(pStmt, i);
    printf("\n");
  }
  sqlite3_finalize(pStmt);
}

static void oneCase(int n, const Case *p, const char *zFile){
  sqlite3 *db;
  int i, j, k, iMode;
  char zBuf[4000];
  remove(zFile);
  sqlite3_open(zFile, &db);
  must(db, p->zSchema);
  sqlite3_close(db);
  sqlite3_open(zFile, &db);
  printf("case %d\n", n);
  nObj = 0;
  readRows(db, 0);
  if( p->zTemp ){
    must(db, p->zTemp);
    readRows(db, 1);
  }
  for(i=0; i<2; i++){
    Btree *pBt = db->aDb[i].pBt;
    printf("db %d %s %d", i, db->aDb[i].zDbSName, pBt!=0);
    if( pBt ){
      u32 m;
      sqlite3_mutex_enter(db->mutex);
      sqlite3BtreeEnter(pBt);
      sqlite3BtreeBeginTrans(pBt, 0, 0);
      for(j=1; j<=5; j++){
        sqlite3BtreeGetMeta(pBt, j, &m);
        printf(" %u", m);
      }
      printf(" %u", sqlite3BtreeLastPage(pBt));
      sqlite3BtreeCommit(pBt);
      sqlite3BtreeLeave(pBt);
      sqlite3_mutex_leave(db->mutex);
    }
    printf("\n");
  }
  for(i=0; p->azText[i]; i++){
    Obj *o = &aObj[nObj++];
    const char *z = p->azText[i];
    const char *zSp = strchr(z, ' ');
    const char *zBar = strchr(z, '|');
    memset(o, 0, sizeof(*o));
    o->zType = strndup(z, zSp-z);
    o->zName = strndup(zSp+1, zBar-zSp-1);
    o->zSql = strdup(zBar+1);
    o->bText = 1;
    o->iText = i;
    printf("t %d ", i);
    hexBytes(o->zSql, (int)strlen(o->zSql));
    printf("\n");
  }
  sqlite3_test_control(SQLITE_TESTCTRL_INTERNAL_FUNCTIONS, db);
  for(iMode=0; p->aMode[iMode]>=0; iMode++){
    int m = p->aMode[iMode];
    int bQuote = 0;
    printf("flags %d\n", m);
    must(db, (m & M_LEGACY) ? "PRAGMA legacy_alter_table=ON" : "PRAGMA legacy_alter_table=OFF");
    must(db, (m & M_FKEYS) ? "PRAGMA foreign_keys=ON" : "PRAGMA foreign_keys=OFF");
    must(db, (m & M_WRITABLE) ? "PRAGMA writable_schema=ON" : "PRAGMA writable_schema=OFF");
    sqlite3_db_config(db, SQLITE_DBCONFIG_DQS_DDL, (m & M_NODQS)==0, (void*)0);
    sqlite3_db_config(db, SQLITE_DBCONFIG_DQS_DML, (m & M_NODQS)==0, (void*)0);
    sqlite3_set_authorizer(db, (m & M_AUTH) ? authCb : 0, 0);
    /* The statements of the tables' columns, then those that rename a table */
    strcpy(zBuf, p->zTables);
    for(char *zTok = strtok(zBuf, " "); zTok; zTok = strtok(0, " ")){
      char *zDot = strchr(zTok, '.');
      const char *zTab = zDot+1;
      Table *pTab;
      int iDb, nCol;
      *zDot = 0;
      iDb = strcmp(zTok, "temp")==0;
      sqlite3_table_column_metadata(db, zTok, zTab, 0, 0, 0, 0, 0, 0);
      pTab = sqlite3FindTable(db, zTab, zTok);
      if( pTab==0 ){ fprintf(stderr, "rename: case %d: no table %s.%s\n", n, zTok, zTab); exit(1); }
      nCol = pTab->nCol;
      for(i=0; i<nObj; i++){
        const Obj *o = &aObj[i];
        for(k=0; k<nCol+(i==0); k++){
          Arg a[9];
          a[0] = aObjSql(i); a[1] = aTxt(o->zType); a[2] = aTxt(o->zName); a[3] = aTxt(zTok); a[4] = aTxt(zTab);
          a[5] = aInt(k); a[6] = aTxt(bQuote ? "New \"x" : "newx"); a[7] = aInt(bQuote); a[8] = aInt(o->iDb);
          call(db, 'C', "sqlite_rename_column", 9, a);
          bQuote = !bQuote;
        }
        {
          Arg a[7];
          a[0] = aTxt(zTok); a[1] = aTxt(o->zType); a[2] = aTxt(o->zName); a[3] = aObjSql(i); a[4] = aTxt(zTab);
          a[5] = aTxt((i & 1) ? "t\"new" : "tnew"); a[6] = aInt(o->iDb);
          call(db, 'T', "sqlite_rename_table", 7, a);
        }
      }
    }
    for(i=0; i<nObj; i++){
      const Obj *o = &aObj[i];
      int bTab = strcmp(o->zType, "table")==0;
      Arg a[9];
      a[0] = aTxt("main"); a[1] = aObjSql(i);
      call(db, 'Q', "sqlite_rename_quotefix", 2, a);
      for(k=0; k<3; k++){
        a[0] = aTxt(k==2 ? "temp" : "main"); a[1] = aObjSql(i); a[2] = aTxt(o->zType); a[3] = aTxt(o->zName);
        a[4] = aInt(o->iDb); a[5] = aTxt(k==0 ? "after rename" : k==1 ? "" : 0); a[6] = aInt(k==1);
        call(db, 'K', "sqlite_rename_test", 7, a);
      }
      for(k=0; k<(bTab ? 12 : 1); k++){
        a[0] = aInt(o->iDb); a[1] = aObjSql(i); a[2] = aInt(k);
        call(db, 'D', "sqlite_drop_column", 3, a);
      }
    }
    /* NULL arguments, and tables and columns that are not there. (Without a database name, rename_column and
    ** rename_table would parse with a database number of -1.) */
    for(k=0; k<9; k++){
      Arg a[9];
      a[0] = aObjSql(0); a[1] = aTxt("table"); a[2] = aTxt("t1"); a[3] = aTxt("main"); a[4] = aTxt("t1");
      a[5] = aInt(0); a[6] = aTxt("z"); a[7] = aInt(1); a[8] = aInt(0);
      a[k] = k==5 ? aInt(-1) : aNull();
      if( k!=3 ) call(db, 'C', "sqlite_rename_column", 9, a);
      if( k<7 ){
        a[0] = aTxt("main"); a[1] = aTxt("table"); a[2] = aTxt("t1"); a[3] = aObjSql(0); a[4] = aTxt("t1");
        a[5] = aTxt("z"); a[6] = aInt(0);
        a[k] = aNull();
        if( k!=0 ) call(db, 'T', "sqlite_rename_table", 7, a);
        a[0] = aTxt("main"); a[1] = aObjSql(0); a[2] = aTxt("table"); a[3] = aTxt("t1"); a[4] = aInt(0);
        a[5] = aTxt("x"); a[6] = aInt(0);
        a[k] = aNull();
        call(db, 'K', "sqlite_rename_test", 7, a);
      }
      if( k<2 ){
        a[0] = aTxt("main"); a[1] = aObjSql(0);
        a[k] = aNull();
        call(db, 'Q', "sqlite_rename_quotefix", 2, a);
      }
    }
    {
      Arg a[9];
      a[0] = aObjSql(0); a[1] = aTxt("table"); a[2] = aTxt("t1"); a[3] = aTxt("main"); a[4] = aTxt("nosuch");
      a[5] = aInt(0); a[6] = aTxt("z"); a[7] = aInt(1); a[8] = aInt(0);
      call(db, 'C', "sqlite_rename_column", 9, a);
      a[0] = aTxt("main"); a[1] = aTxt("table"); a[2] = aTxt("t1"); a[3] = aObjSql(0); a[4] = aTxt("nosuch");
      a[5] = aTxt("z"); a[6] = aInt(0);
      call(db, 'T', "sqlite_rename_table", 7, a);
    }
  }
  sqlite3_close(db);
  remove(zFile);
}

int main(int argc, char **argv){
  int i;
  const char *zFile = argc>1 ? argv[1] : "rename-case.db";
  printf("# Calls of the functions with which ALTER TABLE edits the schema (oracle/kat/rename.c): per case the rows"
         " and meta of the schema and other statements, then per call the function and its arguments, and its result\n");
  for(i=0; i<(int)(sizeof(aCase)/sizeof(aCase[0])); i++) oneCase(i, &aCase[i], zFile);
  return 0;
}
