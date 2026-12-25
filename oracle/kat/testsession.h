/*
** The commands of the end-to-end tests for sessions and changesets, with the interface of sqlite3session.h.
** packages/sqlite/tests/testsession.lphc is the same in Loup: the lines must be the same. There are four sessions,
** changegroups and rebasers each (N), and ten changesets (B, C, OUT). A command prints the result code; one that makes a
** changeset, its size too. Numbers may be negative.
**
**   @ses N create DB       a session for database DB of the current connection    @ses N delete
**   @ses N attach TAB      attaches a table, or all if TAB is *
**   @ses N filter PREFIX   sqlite3session_table_filter: only tables whose name begins with it; prints each question
**   @ses N enable V, indirect V, config OP V   prints what is returned           @ses N empty, mem, size   likewise
**   @ses N diff FROM TAB   sqlite3session_diff
**   @ses N changeset B, patchset B, and as a stream: cstrm B, pstrm B
**   @ses 0 chunk V         sqlite3session_config(SQLITE_SESSION_CONFIG_STRMSIZE)
**   @ses 0 piece V K       an input stream gives at most V bytes at a time (0: what is asked for), and the K-th call of
**                          a stream from here on fails (0: none)
**   @ses 0 reset           deletes everything here
**   @csb B hex, set HEX, put OFF HEX, cut N    prints a changeset, sets it, changes bytes of it, makes it N bytes long
**   @csb B dump FLAGS, dumps FLAGS             prints its changes; the second time as a stream
**   @csb B invert OUT, inverts OUT, concat C OUT, concats C OUT
**   @csa B ANSWERS FLAGS OUT PREFIX S          sqlite3changeset_apply_v2. ANSWERS has a letter for each kind of conflict,
**                          in the order of their numbers: o(mit), r(eplace), a(bort) or another, which is not valid. OUT
**                          gets the rebase information, or is -; PREFIX filters the tables, or is -; S is s for a stream
**   @csg N new, schema DB, add B, adds B, addc B, out OUT, outs OUT, delete    changegroups; addc adds each change alone
**   @csr N new, conf B, rebase B OUT, rebases B OUT, delete                    rebasers
*/
static sqlite3_session *tsSes[4];
static sqlite3_changegroup *tsGrp[4];
static sqlite3_rebaser *tsReb[4];
static unsigned char *tsBuf[10];
static int tsN[10], tsPiece = 0, tsFailAt = 0, tsCall = 0;
static char tsPrefix[4][64], tsApplyPrefix[64], tsAnswers[16];

typedef struct TsIn TsIn;
struct TsIn { unsigned char *a; int n; int i; };
static int tsFails(void){
  tsCall++;
  return tsFailAt && tsCall==tsFailAt;
}
static int tsInput(void *p, void *pData, int *pn){
  TsIn *pIn = (TsIn*)p;
  int n = *pn;
  if( tsFails() ){ *pn = 0; return SQLITE_IOERR; }
  if( tsPiece && n>tsPiece ) n = tsPiece;
  if( n>pIn->n-pIn->i ) n = pIn->n - pIn->i;
  if( n>0 ) memcpy(pData, &pIn->a[pIn->i], n);
  pIn->i += n;
  *pn = n;
  return SQLITE_OK;
}
static TsIn tsIn(int i){ TsIn x; x.a = tsBuf[i]; x.n = tsN[i]; x.i = 0; return x; }
static int tsOutput(void *p, const void *pData, int n){
  TsIn *pOut = (TsIn*)p;
  printf("part %d\n", n);
  if( tsFails() ) return SQLITE_FULL;
  pOut->a = (unsigned char*)realloc(pOut->a, pOut->n+n+1);
  memcpy(&pOut->a[pOut->n], pData, n);
  pOut->n += n;
  return SQLITE_OK;
}
static void tsSet(int i, const void *p, int n){
  unsigned char *a = (unsigned char*)malloc(n+1);
  if( n ) memcpy(a, p, n);
  free(tsBuf[i]);
  tsBuf[i] = a;
  tsN[i] = n;
}
static void tsGot(int rc, int i, void *p, int n){
  tsSet(i, p, n);
  sqlite3_free(p);
  printf("rc %d size %d\n", rc, n);
}
static void tsStreamed(int rc, int i, TsIn *p){
  tsSet(i, p->a, p->n);
  free(p->a);
  printf("rc %d size %d\n", rc, tsN[i]);
}
static int tsBegins(const char *z, const char *zPrefix){ return strncmp(z, zPrefix, strlen(zPrefix))==0; }
static int tsFilter(void *p, const char *zTab){
  printf("filter %s\n", zTab);
  return tsBegins(zTab, (const char*)p);
}
static void tsValues(const char *zName, sqlite3_changeset_iter *pIter, int nCol,
                     int (*xValue)(sqlite3_changeset_iter*, int, sqlite3_value**)){
  int i;
  for(i=0; i<nCol; i++){
    sqlite3_value *p = 0;
    int rc = xValue(pIter, i, &p);
    if( rc ){ if( rc!=SQLITE_MISUSE ) printf(" %s %d", zName, rc); return; }
    if( i==0 ) printf(" %s", zName);
    if( p ) ksValue(p); else printf(" -");
  }
}
static void tsChange(sqlite3_changeset_iter *pIter){
  const char *zTab;
  unsigned char *abPK;
  sqlite3_value *p = 0;
  int nCol, nPk, op, bInd, i;
  sqlite3changeset_op(pIter, &zTab, &nCol, &op, &bInd);
  sqlite3changeset_pk(pIter, &abPK, &nPk);
  printf("change %d ", op);
  ksText((const unsigned char*)zTab, (int)strlen(zTab));
  printf(" %d indirect %d pk ", nCol, bInd);
  for(i=0; i<nPk; i++) printf("%02x", abPK[i]);
  tsValues("old", pIter, nCol, sqlite3changeset_old);
  tsValues("new", pIter, nCol, sqlite3changeset_new);
  tsValues("conflict", pIter, nCol, sqlite3changeset_conflict);
  printf(" range %d %d\n", sqlite3changeset_new(pIter, nCol, &p), sqlite3changeset_old(pIter, -1, &p));
}
static int tsConflict(void *p, int eConflict, sqlite3_changeset_iter *pIter){
  int n = (int)strlen(tsAnswers);
  char c = eConflict<=n ? tsAnswers[eConflict-1] : 'o';
  int nFk = -1;
  int rc = sqlite3changeset_fk_conflicts(pIter, &nFk);
  printf("conflict %d fk %d %d ", eConflict, rc, nFk);
  if( eConflict==SQLITE_CHANGESET_FOREIGN_KEY ) printf("\n"); else tsChange(pIter);
  return c=='o' ? SQLITE_CHANGESET_OMIT : c=='r' ? SQLITE_CHANGESET_REPLACE : c=='a' ? SQLITE_CHANGESET_ABORT : 77;
}
static void tsDump(int rc, sqlite3_changeset_iter *pIter){
  int rc2;
  if( rc==SQLITE_OK ){
    while( (rc = sqlite3changeset_next(pIter))==SQLITE_ROW ) tsChange(pIter);
  }
  rc2 = sqlite3changeset_finalize(pIter);
  printf("end %d %d\n", rc, rc2);
}
static int tsHex(const char *z, unsigned char *a){
  int n = 0;
  for(; z[0] && z[1]; z+=2) a[n++] = (unsigned char)(sqlite3HexToInt(z[0])*16 + sqlite3HexToInt(z[1]));
  return n;
}
static void tsReset(void){
  int i;
  for(i=0; i<4; i++){
    if( tsSes[i] ) sqlite3session_delete(tsSes[i]);
    if( tsGrp[i] ) sqlite3changegroup_delete(tsGrp[i]);
    if( tsReb[i] ) sqlite3rebaser_delete(tsReb[i]);
    tsSes[i] = 0; tsGrp[i] = 0; tsReb[i] = 0;
  }
  for(i=0; i<10; i++) tsSet(i, 0, 0);
  tsPiece = tsFailAt = tsCall = 0;
  i = 1024;
  sqlite3session_config(SQLITE_SESSION_CONFIG_STRMSIZE, &i);
}
#define TSOP(X) (strcmp(a[2], X)==0)
static void tsSession(sqlite3 *db, int i, char **a){
  sqlite3_session *p = tsSes[i];
  int v = atoi(a[3]);
  if( TSOP("chunk") ){ int rc = sqlite3session_config(SQLITE_SESSION_CONFIG_STRMSIZE, &v); printf("rc %d %d\n", rc, v); return; }
  if( TSOP("piece") ){ tsPiece = v; tsFailAt = atoi(a[4]); tsCall = 0; return; }
  if( TSOP("reset") ){ tsReset(); return; }
  if( TSOP("create") ){ printf("rc %d\n", sqlite3session_create(db, a[3], &tsSes[i])); return; }
  if( p==0 ){ printf("no session\n"); return; }
  if( TSOP("delete") ){ sqlite3session_delete(p); tsSes[i] = 0;
  }else if( TSOP("attach") ){ printf("rc %d\n", sqlite3session_attach(p, strcmp(a[3], "*") ? a[3] : 0));
  }else if( TSOP("filter") ){
    snprintf(tsPrefix[i], sizeof(tsPrefix[i]), "%s", a[3]);
    sqlite3session_table_filter(p, tsFilter, tsPrefix[i]);
  }else if( TSOP("enable") ){ printf("%d\n", sqlite3session_enable(p, v));
  }else if( TSOP("indirect") ){ printf("%d\n", sqlite3session_indirect(p, v));
  }else if( TSOP("config") ){
    int w = atoi(a[4]);
    int rc = sqlite3session_object_config(p, v, &w);
    printf("rc %d %d\n", rc, w);
  }else if( TSOP("empty") ){ printf("%d\n", sqlite3session_isempty(p));
  }else if( TSOP("mem") ){ printf("%lld\n", sqlite3session_memory_used(p));
  }else if( TSOP("size") ){ printf("%lld\n", sqlite3session_changeset_size(p));
  }else if( TSOP("diff") ){
    char *zErr = 0;
    int rc = sqlite3session_diff(p, a[3], a[4], &zErr);
    printf("rc %d %s\n", rc, zErr ? zErr : "-");
    sqlite3_free(zErr);
  }else if( TSOP("changeset") || TSOP("patchset") ){
    void *pOut = 0;
    int n = 0;
    int rc = TSOP("changeset") ? sqlite3session_changeset(p, &n, &pOut) : sqlite3session_patchset(p, &n, &pOut);
    tsGot(rc, v, pOut, n);
  }else{
    TsIn x = {0, 0, 0};
    int rc = TSOP("cstrm") ? sqlite3session_changeset_strm(p, tsOutput, &x) : sqlite3session_patchset_strm(p, tsOutput, &x);
    tsStreamed(rc, v, &x);
  }
}
static void tsBuffer(int i, char **a){
  int v = atoi(a[3]), w = atoi(a[4]), k;
  if( TSOP("hex") ){
    printf("%d ", tsN[i]);
    for(k=0; k<tsN[i]; k++) printf("%02x", tsBuf[i][k]);
    printf("\n");
  }else if( TSOP("set") ){
    unsigned char *aNew = (unsigned char*)malloc(strlen(a[3])+1);
    tsSet(i, aNew, tsHex(a[3], aNew));
    free(aNew);
  }else if( TSOP("put") ){
    unsigned char aNew[64];
    int n = tsHex(a[4], aNew);
    for(k=0; k<n && v+k<tsN[i]; k++) tsBuf[i][v+k] = aNew[k];
  }else if( TSOP("cut") ){ if( v<tsN[i] ) tsSet(i, tsBuf[i], v);
  }else if( TSOP("dump") ){
    sqlite3_changeset_iter *pIter = 0;
    int rc = v ? sqlite3changeset_start_v2(&pIter, tsN[i], tsBuf[i], v) : sqlite3changeset_start(&pIter, tsN[i], tsBuf[i]);
    tsDump(rc, pIter);
  }else if( TSOP("dumps") ){
    sqlite3_changeset_iter *pIter = 0;
    TsIn x = tsIn(i);
    int rc = v ? sqlite3changeset_start_v2_strm(&pIter, tsInput, &x, v) : sqlite3changeset_start_strm(&pIter, tsInput, &x);
    tsDump(rc, pIter);
  }else if( TSOP("invert") || TSOP("concat") ){
    void *pOut = 0;
    int n = 0;
    int rc = TSOP("invert") ? sqlite3changeset_invert(tsN[i], tsBuf[i], &n, &pOut)
                            : sqlite3changeset_concat(tsN[i], tsBuf[i], tsN[v], tsBuf[v], &n, &pOut);
    tsGot(rc, TSOP("invert") ? v : w, pOut, n);
  }else{
    TsIn x = tsIn(i), y = tsIn(v), z = {0, 0, 0};
    int bInvert = TSOP("inverts");
    int rc = bInvert ? sqlite3changeset_invert_strm(tsInput, &x, tsOutput, &z)
                     : sqlite3changeset_concat_strm(tsInput, &x, tsInput, &y, tsOutput, &z);
    tsStreamed(rc, bInvert ? v : w, &z);
  }
}
/* @csa B ANSWERS FLAGS OUT PREFIX S */
static void tsApply(sqlite3 *db, int i, char **a){
  int flags = atoi(a[3]), bReb = a[4][0]!='-', bFilter = a[5][0]!='-', n = 0, rc;
  void *pReb = 0;
  snprintf(tsAnswers, sizeof(tsAnswers), "%s", a[2]);
  snprintf(tsApplyPrefix, sizeof(tsApplyPrefix), "%s", a[5]);
  if( a[6][0]=='s' ){
    TsIn x = tsIn(i);
    rc = sqlite3changeset_apply_v2_strm(db, tsInput, &x, bFilter ? tsFilter : 0, tsConflict, tsApplyPrefix,
                                        bReb ? &pReb : 0, bReb ? &n : 0, flags);
  }else{
    rc = sqlite3changeset_apply_v2(db, tsN[i], tsBuf[i], bFilter ? tsFilter : 0, tsConflict, tsApplyPrefix,
                                   bReb ? &pReb : 0, bReb ? &n : 0, flags);
  }
  if( bReb ) tsGot(rc, atoi(a[4]), pReb, n); else printf("rc %d\n", rc);
}
static void tsGroup(sqlite3 *db, int i, char **a){
  sqlite3_changegroup *p = tsGrp[i];
  int v = atoi(a[3]);
  TsIn x = {0, 0, 0};
  if( TSOP("new") ){ printf("rc %d\n", sqlite3changegroup_new(&tsGrp[i])); return; }
  if( p==0 ){ printf("no group\n"); return; }
  if( TSOP("schema") ){ printf("rc %d\n", sqlite3changegroup_schema(p, db, a[3]));
  }else if( TSOP("add") ){ printf("rc %d\n", sqlite3changegroup_add(p, tsN[v], tsBuf[v]));
  }else if( TSOP("adds") ){
    x = tsIn(v);
    printf("rc %d\n", sqlite3changegroup_add_strm(p, tsInput, &x));
  }else if( TSOP("addc") ){
    sqlite3_changeset_iter *pIter = 0;
    sqlite3changeset_start(&pIter, tsN[v], tsBuf[v]);
    printf("rc %d\n", sqlite3changegroup_add_change(p, pIter));
    while( sqlite3changeset_next(pIter)==SQLITE_ROW ) printf("rc %d\n", sqlite3changegroup_add_change(p, pIter));
    printf("end %d\n", sqlite3changeset_finalize(pIter));
  }else if( TSOP("out") ){
    void *pOut = 0;
    int n = 0;
    int rc = sqlite3changegroup_output(p, &n, &pOut);
    tsGot(rc, v, pOut, n);
  }else if( TSOP("outs") ){
    int rc = sqlite3changegroup_output_strm(p, tsOutput, &x);
    tsStreamed(rc, v, &x);
  }else{ sqlite3changegroup_delete(p); tsGrp[i] = 0; }
}
static void tsRebase(int i, char **a){
  sqlite3_rebaser *p = tsReb[i];
  int v = atoi(a[3]), w = atoi(a[4]);
  if( TSOP("new") ){ printf("rc %d\n", sqlite3rebaser_create(&tsReb[i])); return; }
  if( p==0 ){ printf("no rebaser\n"); return; }
  if( TSOP("conf") ){ printf("rc %d\n", sqlite3rebaser_configure(p, tsN[v], tsBuf[v]));
  }else if( TSOP("rebase") ){
    void *pOut = 0;
    int n = 0;
    int rc = sqlite3rebaser_rebase(p, tsN[v], tsBuf[v], &n, &pOut);
    tsGot(rc, w, pOut, n);
  }else if( TSOP("rebases") ){
    TsIn x = tsIn(v), y = {0, 0, 0};
    int rc = sqlite3rebaser_rebase_strm(p, tsInput, &x, tsOutput, &y);
    tsStreamed(rc, w, &y);
  }else{ sqlite3rebaser_delete(p); tsReb[i] = 0; }
}
/* Runs the command if it is one of these. */
static int tsCommand(sqlite3 *db, const char *zLine0){
  static char zBuf[1<<16];
  char *a[8], *zLine = zBuf;
  int n = 0;
  if( strncmp(zLine0, "@ses ", 5) && strncmp(zLine0, "@cs", 3) ) return 0;
  snprintf(zBuf, sizeof(zBuf), "%s", zLine0);
  a[n++] = zLine;
  while( n<8 && (zLine = strchr(zLine, ' '))!=0 ){ *zLine++ = 0; a[n++] = zLine; }
  while( n<8 ) a[n++] = "";
  if( strcmp(a[0], "@ses")==0 ) tsSession(db, atoi(a[1]), a);
  else if( strcmp(a[0], "@csb")==0 ) tsBuffer(atoi(a[1]), a);
  else if( strcmp(a[0], "@csa")==0 ) tsApply(db, atoi(a[1]), a);
  else if( strcmp(a[0], "@csg")==0 ) tsGroup(db, atoi(a[1]), a);
  else if( strcmp(a[0], "@csr")==0 ) tsRebase(atoi(a[1]), a);
  else return 0;
  return 1;
}
