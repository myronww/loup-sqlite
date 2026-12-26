/*
** The commands of the end-to-end tests for the extensions "recover" and "expert", with the interfaces of
** sqlite3recover.h and sqlite3expert.h. packages/sqlite/tests/testrecover.lphc is the same in Loup: the lines must be
** the same. shell.c has the sources, from which gen.sh takes them.
**
**   @rec DB OUT OPTION...  recovers database DB of the current connection into the file OUT, or as SQL if OUT is "sql".
**                          Prints each text of SQL, the number of steps, the error, sqlite3_recover_finish
**      laf=NAME, state=NAME, free=0|1, rowids=0|1, slow=0|1    sqlite3_recover_config
**      steps=K             gives up after K steps
**      stop=K              the K-th call of the callback fails
**   @exp SAMPLE SQL        analyses the SQL for the current connection, and prints all reports
*/
#include "recover_expert.c"
static int rcStop;
static int rcSql(void *p, const char *z){
  printf("sql ");
  ksText((const unsigned char*)(z ? z : "(null)"), (int)strlen(z ? z : "(null)"));
  printf("\n");
  return --rcStop==0 ? 7 : 0;
}
static void rcText(const char *zWhat, const char *z){
  printf("%s ", zWhat);
  if( z==0 ) z = "-";
  ksText((const unsigned char*)z, (int)strlen(z));
  printf("\n");
}
static int rcCommand(sqlite3 *db, const char *zLine0){
  static char zBuf[1<<14];
  char *a[16], *z = zBuf;
  int n = 0, i, k = 0, rc = SQLITE_OK, nStep = 1<<30;
  snprintf(zBuf, sizeof(zBuf), "%s", zLine0);
  if( strncmp(zBuf, "@rec ", 5)==0 ){
    sqlite3_recover *p;
    while( z && n<16 ){ a[n++] = z; z = strchr(z, ' '); if( z ) *z++ = 0; }
    rcStop = 0;
    p = strcmp(a[2], "sql") ? sqlite3_recover_init(db, a[1], a[2]) : sqlite3_recover_init_sql(db, a[1], rcSql, 0);
    for(i=3; i<n; i++){
      char *zVal = strchr(a[i], '=')+1;
      int v = atoi(zVal);
      zVal[-1] = 0;
      if( strcmp(a[i], "laf")==0 ) sqlite3_recover_config(p, SQLITE_RECOVER_LOST_AND_FOUND, zVal);
      if( strcmp(a[i], "state")==0 ) sqlite3_recover_config(p, 789, zVal);
      if( strcmp(a[i], "free")==0 ) sqlite3_recover_config(p, SQLITE_RECOVER_FREELIST_CORRUPT, &v);
      if( strcmp(a[i], "rowids")==0 ) sqlite3_recover_config(p, SQLITE_RECOVER_ROWIDS, &v);
      if( strcmp(a[i], "slow")==0 ) sqlite3_recover_config(p, SQLITE_RECOVER_SLOWINDEXES, &v);
      if( strcmp(a[i], "steps")==0 ) nStep = v;
      if( strcmp(a[i], "stop")==0 ) rcStop = v;
    }
    while( k<nStep && rc==SQLITE_OK ){ rc = sqlite3_recover_step(p); k++; }
    i = 0;
    printf("steps %d rc %d again %d config %d error %d ", k, rc, k<nStep ? sqlite3_recover_step(p) : 0,
           sqlite3_recover_config(p, SQLITE_RECOVER_ROWIDS, &i), sqlite3_recover_errcode(p));
    rcText("text", sqlite3_recover_errmsg(p));
    printf("finish %d ", sqlite3_recover_finish(p));
    printf("autocommit %d\n", sqlite3_get_autocommit(db));
    return 1;
  }
  if( strncmp(zBuf, "@exp ", 5)==0 ){
    char *zErr = 0, *zSql;
    sqlite3expert *p = sqlite3_expert_new(db, &zErr);
    rcText("new", zErr);
    sqlite3_free(zErr);
    if( p==0 ) return 1;
    i = (int)strtol(&zBuf[5], &zSql, 10);
    sqlite3_expert_config(p, EXPERT_CONFIG_SAMPLE, i);
    zErr = 0;
    rc = sqlite3_expert_sql(p, zSql, &zErr);
    printf("rc %d count %d ", rc, sqlite3_expert_count(p));
    rcText("text", zErr);
    sqlite3_free(zErr);
    zErr = 0;
    rc = sqlite3_expert_analyze(p, &zErr);
    printf("analyze %d ", rc);
    rcText("text", zErr);
    sqlite3_free(zErr);
    rcText("candidates", sqlite3_expert_report(p, 0, EXPERT_REPORT_CANDIDATES));
    for(i=0; i<=sqlite3_expert_count(p); i++){
      rcText("report", sqlite3_expert_report(p, i, EXPERT_REPORT_SQL));
      rcText("indexes", sqlite3_expert_report(p, i, EXPERT_REPORT_INDEXES));
      rcText("plan", sqlite3_expert_report(p, i, EXPERT_REPORT_PLAN));
    }
    if( rc==0 ){ zErr = 0; printf("after %d\n", sqlite3_expert_sql(p, "SELECT 1", &zErr)); }
    sqlite3_expert_destroy(p);
    return 1;
  }
  return 0;
}
