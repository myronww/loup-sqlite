/* The virtual tables that the scripts of "kat sql" use after the command @vtab: modules that keep their rows in memory,
** print each call of a method, and give the core whatever answers the arguments of the table ask for. The port has the
** same in packages/sqlite/tests/testvtab.lphc: the lines must be the same. kat.c includes this file.
**
** The modules: "tv" has all methods (version 4), and xCreate is not xConnect. "tvc" has xCreate==xConnect: its tables
** may also be used without CREATE VIRTUAL TABLE. "tve" has no xCreate. "tvr" has only the methods that a module must
** have (version 1): no xUpdate.
**
** The arguments of a table are its columns, and the options:
**    o_quiet                 does not print the calls
**    o_use OP...             xBestIndex uses the constraints with these operators
**    o_omit                  and the core does not test them again
**    o_order                 xBestIndex takes over the ORDER BY
**    o_in                    xFilter gets all values of an IN at once
**    o_rhs                   xBestIndex prints the values of the right-hand sides
**    o_need N                xBestIndex gives SQLITE_CONSTRAINT if there is an unusable constraint on column N
**    o_unique                the plan with an == on column 0 or the rowid gives at most one row
**    o_cost N, o_rows N      the plan's estimates
**    o_func NAME             xFindFunction overloads the function NAME: with an operator of its own if it is "tvop"
**    o_config N...           calls sqlite3_vtab_config with these operations
**    o_worowid               the table is WITHOUT ROWID
**    o_shadow                keeps an (empty) shadow table, which xRename renames
**    o_decl TEXT             declares TEXT in place of the CREATE TABLE statement that the columns give
**    o_nodecl                does not call sqlite3_declare_vtab
**    o_bad N                 xBestIndex gives a wrong argvIndex: with a gap (1), twice the same (2), to an unusable
**                            constraint (3)
** Rows are kept when the table is disconnected, under the name of the module, the schema and the table. */
typedef struct TvVal TvVal;
struct TvVal { int t; sqlite3_int64 i; double r; int n; char *z; };
typedef struct TvRow TvRow;
struct TvRow { sqlite3_int64 rowid; TvVal a[8]; TvRow *pNext; };
typedef struct TvStore TvStore;
struct TvStore { char zKey[120]; int nCol; TvRow *pRow; TvStore *pNext; };
typedef struct TvTab TvTab;
struct TvTab {
  sqlite3_vtab base;
  sqlite3 *db;
  char zDb[32], zName[64], zKey[120], zUse[120], zFunc[32];
  int bQuiet, bOmit, bOrder, bIn, bRhs, iNeed, bUnique, bWoRowid, bShadow, bNoDecl, iBad;
  double rCost;
  sqlite3_int64 nRows;
  TvStore *pStore;
};
typedef struct TvCur TvCur;
struct TvCur { sqlite3_vtab_cursor base; TvRow **ap; int n, i; };

static TvStore *tvStores = 0;
static char tvFailOp[32];
static int tvFailN = 0, tvFailRc = 0;

/* The call zOp fails, if @vfail says so. */
static int tvFail(sqlite3_vtab *pVtab, const char *zOp){
  if( tvFailN>0 && strcmp(zOp, tvFailOp)==0 && --tvFailN==0 ){
    if( tvFailRc==SQLITE_ERROR && pVtab ){
      sqlite3_free(pVtab->zErrMsg);
      pVtab->zErrMsg = sqlite3_mprintf("tv: %s fails", zOp);
    }
    printf("vt %s fails %d\n", zOp, tvFailRc);
    return tvFailRc;
  }
  return 0;
}
static void tvFreeVal(TvVal *p){ free(p->z); memset(p, 0, sizeof(*p)); }
static void tvFreeRow(TvRow *p){
  int i;
  for(i=0; i<8; i++) tvFreeVal(&p->a[i]);
  free(p);
}
static void tvSet(TvVal *p, sqlite3_value *v){
  tvFreeVal(p);
  p->t = sqlite3_value_type(v);
  switch( p->t ){
    case SQLITE_INTEGER: p->i = sqlite3_value_int64(v); p->r = (double)p->i; break;
    case SQLITE_FLOAT: p->r = sqlite3_value_double(v); break;
    case SQLITE_TEXT: case SQLITE_BLOB: {
      const void *z = p->t==SQLITE_TEXT ? (const void*)sqlite3_value_text(v) : sqlite3_value_blob(v);
      p->n = sqlite3_value_bytes(v);
      p->z = malloc(p->n+1);
      if( p->n ) memcpy(p->z, z, p->n);
      p->z[p->n] = 0;
    }
  }
}
/* NULL, then numbers, then TEXT, then BLOBs; texts in the order of their bytes */
static int tvCmp(const TvVal *a, const TvVal *b){
  int ka = a->t==SQLITE_NULL ? 0 : a->t<=SQLITE_FLOAT ? 1 : a->t;
  int kb = b->t==SQLITE_NULL ? 0 : b->t<=SQLITE_FLOAT ? 1 : b->t;
  int c;
  if( ka!=kb ) return ka<kb ? -1 : 1;
  if( ka==0 ) return 0;
  if( ka==1 ) return a->r<b->r ? -1 : a->r>b->r;
  c = memcmp(a->z, b->z, a->n<b->n ? a->n : b->n);
  if( c==0 ) c = a->n-b->n;
  return c<0 ? -1 : c>0;
}
static TvStore *tvStore(const char *zKey, int bCreate, int bForget){
  TvStore **pp, *p;
  for(pp=&tvStores; (p = *pp)!=0; pp=&p->pNext){
    if( strcmp(p->zKey, zKey)==0 ){
      if( !bForget ) return p;
      *pp = p->pNext;
      while( p->pRow ){ TvRow *r = p->pRow; p->pRow = r->pNext; tvFreeRow(r); }
      free(p);
      break;
    }
  }
  if( !bCreate ) return 0;
  p = calloc(1, sizeof(*p));
  snprintf(p->zKey, sizeof(p->zKey), "%s", zKey);
  p->pNext = tvStores;
  tvStores = p;
  return p;
}
static void tvLog(TvTab *p, const char *zOp, const char *zMore){
  if( !p->bQuiet ) printf("vt %s %s%s%s\n", zOp, p->zName, zMore[0] ? " " : "", zMore);
}
static void tvLogN(TvTab *p, const char *zOp, int n){
  char z[30];
  snprintf(z, sizeof(z), "%d", n);
  tvLog(p, zOp, z);
}

static int tvInit(sqlite3 *db, void *pAux, int argc, const char *const*argv, sqlite3_vtab **ppVtab, char **pzErr,
                  const char *zOp){
  TvTab *p;
  char zSql[1000], zMore[1000];
  int i, k, rc = tvFail(0, zOp), nCol = 0, aCfg[8], nCfg = 0;
  const char *zDecl = 0;
  if( rc ){
    if( rc==SQLITE_ERROR ) *pzErr = sqlite3_mprintf("tv: %s fails", zOp);
    return rc;
  }
  p = sqlite3_malloc(sizeof(*p));
  if( p==0 ) return SQLITE_NOMEM;
  memset(p, 0, sizeof(*p));
  p->db = db;
  p->iNeed = -1;
  p->rCost = -1.0;
  p->nRows = -1;
  snprintf(p->zDb, sizeof(p->zDb), "%s", argv[1]);
  snprintf(p->zName, sizeof(p->zName), "%s", argv[2]);
  snprintf(p->zKey, sizeof(p->zKey), "%s.%s.%s", argv[0], argv[1], argv[2]);
  strcpy(zSql, "CREATE TABLE x(");
  zMore[0] = 0;
  for(i=0; i<argc; i++){
    const char *z = argv[i];
    if( i ) strcat(zMore, "|");
    strcat(zMore, z);
    if( i<3 ) continue;
    if( strncmp(z, "o_", 2)!=0 ){
      if( nCol++ ) strcat(zSql, ",");
      strcat(zSql, z);
    }
    else if( strcmp(z, "o_quiet")==0 ) p->bQuiet = 1;
    else if( strncmp(z, "o_use ", 6)==0 ) snprintf(p->zUse, sizeof(p->zUse), " %s ", z+6);
    else if( strcmp(z, "o_omit")==0 ) p->bOmit = 1;
    else if( strcmp(z, "o_order")==0 ) p->bOrder = 1;
    else if( strcmp(z, "o_in")==0 ) p->bIn = 1;
    else if( strcmp(z, "o_rhs")==0 ) p->bRhs = 1;
    else if( strncmp(z, "o_need ", 7)==0 ) p->iNeed = atoi(z+7);
    else if( strcmp(z, "o_unique")==0 ) p->bUnique = 1;
    else if( strncmp(z, "o_cost ", 7)==0 ) p->rCost = atoi(z+7);
    else if( strncmp(z, "o_rows ", 7)==0 ) p->nRows = atoi(z+7);
    else if( strncmp(z, "o_func ", 7)==0 ) snprintf(p->zFunc, sizeof(p->zFunc), "%s", z+7);
    else if( strncmp(z, "o_config ", 9)==0 ) aCfg[nCfg++] = atoi(z+9);
    else if( strcmp(z, "o_worowid")==0 ) p->bWoRowid = 1;
    else if( strcmp(z, "o_shadow")==0 ) p->bShadow = 1;
    else if( strncmp(z, "o_decl ", 7)==0 ) zDecl = z+7;
    else if( strcmp(z, "o_nodecl")==0 ) p->bNoDecl = 1;
    else if( strncmp(z, "o_bad ", 6)==0 ) p->iBad = atoi(z+6);
    else{
      *pzErr = sqlite3_mprintf("tv: unknown option %s", z);
      sqlite3_free(p);
      return SQLITE_ERROR;
    }
  }
  if( nCol==0 ){ strcat(zSql, "a,b,c HIDDEN"); nCol = 3; }
  strcat(zSql, p->bWoRowid ? ") WITHOUT ROWID" : ")");
  tvLog(p, zOp, zMore);
  for(k=0; k<nCfg; k++){
    rc = sqlite3_vtab_config(db, aCfg[k], 1);
    if( !p->bQuiet ) printf("vt config %d %d\n", aCfg[k], rc);
  }
  rc = p->bNoDecl ? SQLITE_OK : sqlite3_declare_vtab(db, zDecl ? zDecl : zSql);
  if( rc ){
    *pzErr = sqlite3_mprintf("%s", sqlite3_errmsg(db));
    sqlite3_free(p);
    return rc;
  }
  if( strcmp(zOp, "xCreate")==0 ){
    p->pStore = tvStore(p->zKey, 1, 1);
    if( p->bShadow ){
      char *z = sqlite3_mprintf("CREATE TABLE \"%w\".\"%w_data\"(k, v)", p->zDb, p->zName);
      rc = z ? sqlite3_exec(db, z, 0, 0, pzErr) : SQLITE_NOMEM;
      sqlite3_free(z);
      if( rc ){ sqlite3_free(p); return rc; }
    }
  }else{
    p->pStore = tvStore(p->zKey, 0, 0);
    if( p->pStore==0 ) p->pStore = tvStore(p->zKey, 1, 0);
  }
  p->pStore->nCol = nCol;
  *ppVtab = &p->base;
  return SQLITE_OK;
}
static int tvCreate(sqlite3 *db, void *pAux, int argc, const char *const*argv, sqlite3_vtab **ppVtab, char **pzErr){
  return tvInit(db, pAux, argc, argv, ppVtab, pzErr, "xCreate");
}
static int tvConnect(sqlite3 *db, void *pAux, int argc, const char *const*argv, sqlite3_vtab **ppVtab, char **pzErr){
  return tvInit(db, pAux, argc, argv, ppVtab, pzErr, "xConnect");
}
/* idxStr is COL:OP:IN; for each constraint used, "|", and COL:DESC; for each term of the ORDER BY taken over. */
static int tvBestIndex(sqlite3_vtab *pVtab, sqlite3_index_info *pInfo){
  TvTab *p = (TvTab*)pVtab;
  int i, nUsed = 0, bRow = 0, rc = tvFail(pVtab, "xBestIndex");
  char zPlan[1000], z[60];
  if( rc ) return rc;
  zPlan[0] = 0;
  if( !p->bQuiet ) printf("vt xBestIndex %s", p->zName);
  for(i=0; i<pInfo->nConstraint; i++){
    const struct sqlite3_index_constraint *c = &pInfo->aConstraint[i];
    int bIn = sqlite3_vtab_in(pInfo, i, -1);
    sprintf(z, " %d ", c->op);
    if( !p->bQuiet ){
      printf(" [%d %d %d %s%s", c->iColumn, c->op, c->usable!=0, sqlite3_vtab_collation(pInfo, i), bIn ? " in" : "");
      if( p->bRhs ){
        sqlite3_value *v = 0;
        int rc2 = sqlite3_vtab_rhs_value(pInfo, i, &v);
        if( rc2 ) printf(" rhs %d", rc2); else ksValue(v);
      }
      printf("]");
    }
    if( !c->usable ){
      if( c->iColumn==p->iNeed ) rc = SQLITE_CONSTRAINT;
      if( p->iBad==3 ) pInfo->aConstraintUsage[i].argvIndex = ++nUsed;
      continue;
    }
    if( strstr(p->zUse, z)==0 ) continue;
    pInfo->aConstraintUsage[i].argvIndex = ++nUsed;
    if( p->iBad==1 ) pInfo->aConstraintUsage[i].argvIndex = nUsed+1;
    if( p->iBad==2 ) pInfo->aConstraintUsage[i].argvIndex = 1;
    pInfo->aConstraintUsage[i].omit = p->bOmit;
    if( bIn && p->bIn ) sqlite3_vtab_in(pInfo, i, 1); else bIn = 0;
    sprintf(z, "%d:%d:%d;", c->iColumn, c->op, bIn);
    strcat(zPlan, z);
    if( c->op==SQLITE_INDEX_CONSTRAINT_EQ && c->iColumn<=0 && !bIn ) bRow = 1;
  }
  strcat(zPlan, "|");
  for(i=0; i<pInfo->nOrderBy; i++){
    sprintf(z, "%d:%d;", pInfo->aOrderBy[i].iColumn, pInfo->aOrderBy[i].desc!=0);
    if( !p->bQuiet ) printf(" (%d %d)", pInfo->aOrderBy[i].iColumn, pInfo->aOrderBy[i].desc!=0);
    if( p->bOrder ) strcat(zPlan, z);
  }
  if( p->bOrder && pInfo->nOrderBy ) pInfo->orderByConsumed = 1;
  if( !p->bQuiet ){
    printf(" distinct %d used %llx cost %d rows %lld -> %s\n", sqlite3_vtab_distinct(pInfo), pInfo->colUsed,
           pInfo->estimatedCost>1e90, pInfo->estimatedRows, zPlan);
  }
  pInfo->idxNum = nUsed;
  pInfo->idxStr = sqlite3_mprintf("%s", zPlan);
  if( pInfo->idxStr==0 ) return SQLITE_NOMEM;
  pInfo->needToFreeIdxStr = 1;
  pInfo->estimatedCost = p->rCost>=0 ? p->rCost : 1000.0/(1+10*nUsed);
  if( p->nRows>=0 ) pInfo->estimatedRows = p->nRows;
  if( p->bUnique && bRow ) pInfo->idxFlags = SQLITE_INDEX_SCAN_UNIQUE;
  return rc;
}
/* The destructors of the modules, and xDisconnect of the tables that have the name of their module. sqlite3_close
** calls them in the order of its hash table, which depends on all other modules that the connection has: the lines are
** printed at the end of the command, in the order of the names. */
static const char *const tvNames[] = { "tv", "tvc", "tve" };
static int tvGoneN[3], tvLeftN[3];
static int tvCount(int *aN, const char *z){
  int i;
  for(i=0; i<3; i++) if( strcmp(tvNames[i], z)==0 ){ aN[i]++; return 1; }
  return 0;
}
static void tvGone(void *p){ tvCount(tvGoneN, (const char*)p); }
static void tvGoneLines(void){
  int i;
  for(i=0; i<3; i++) for(; tvLeftN[i]>0; tvLeftN[i]--) printf("vt xDisconnect %s\n", tvNames[i]);
  for(i=0; i<3; i++) for(; tvGoneN[i]>0; tvGoneN[i]--) printf("vt module %s gone\n", tvNames[i]);
}
static int tvDisconnect(sqlite3_vtab *pVtab){
  TvTab *p = (TvTab*)pVtab;
  if( p->bQuiet || !tvCount(tvLeftN, p->zName) ) tvLog(p, "xDisconnect", "");
  sqlite3_free(pVtab);
  return SQLITE_OK;
}
static int tvDestroy(sqlite3_vtab *pVtab){
  TvTab *p = (TvTab*)pVtab;
  int rc;
  tvLog(p, "xDestroy", "");
  rc = tvFail(pVtab, "xDestroy");
  if( rc ) return rc;
  if( p->bShadow ){
    char *z = sqlite3_mprintf("DROP TABLE \"%w\".\"%w_data\"", p->zDb, p->zName);
    rc = z ? sqlite3_exec(p->db, z, 0, 0, 0) : SQLITE_NOMEM;
    sqlite3_free(z);
    if( rc ) return rc;
  }
  tvStore(p->zKey, 0, 1);
  sqlite3_free(p);
  return SQLITE_OK;
}
static int tvOpen(sqlite3_vtab *pVtab, sqlite3_vtab_cursor **ppCursor){
  TvCur *p;
  int rc = tvFail(pVtab, "xOpen");
  if( rc ) return rc;
  tvLog((TvTab*)pVtab, "xOpen", "");
  p = sqlite3_malloc(sizeof(*p));
  if( p==0 ) return SQLITE_NOMEM;
  memset(p, 0, sizeof(*p));
  *ppCursor = &p->base;
  return SQLITE_OK;
}
static int tvClose(sqlite3_vtab_cursor *pCur){
  tvLog((TvTab*)pCur->pVtab, "xClose", "");
  free(((TvCur*)pCur)->ap);
  sqlite3_free(pCur);
  return SQLITE_OK;
}
static void tvColOf(TvRow *r, int iCol, TvVal *pOut){
  if( iCol>=0 ) *pOut = r->a[iCol];
  else{ memset(pOut, 0, sizeof(*pOut)); pOut->t = SQLITE_INTEGER; pOut->i = r->rowid; pOut->r = (double)r->rowid; }
}
/* Whether the value a of a row meets the constraint op with the value b. */
static int tvMeets(int op, const TvVal *a, const TvVal *b){
  int c, bNull = a->t==SQLITE_NULL || b->t==SQLITE_NULL;
  switch( op ){
    case SQLITE_INDEX_CONSTRAINT_ISNULL: return a->t==SQLITE_NULL;
    case SQLITE_INDEX_CONSTRAINT_ISNOTNULL: return a->t!=SQLITE_NULL;
  }
  c = tvCmp(a, b);
  switch( op ){
    case SQLITE_INDEX_CONSTRAINT_IS: return c==0;
    case SQLITE_INDEX_CONSTRAINT_ISNOT: return c!=0;
    case SQLITE_INDEX_CONSTRAINT_EQ: case SQLITE_INDEX_CONSTRAINT_MATCH: case SQLITE_INDEX_CONSTRAINT_FUNCTION:
      return !bNull && c==0;
    case SQLITE_INDEX_CONSTRAINT_GT: return !bNull && c>0;
    case SQLITE_INDEX_CONSTRAINT_LE: return !bNull && c<=0;
    case SQLITE_INDEX_CONSTRAINT_LT: return !bNull && c<0;
    case SQLITE_INDEX_CONSTRAINT_GE: return !bNull && c>=0;
    case SQLITE_INDEX_CONSTRAINT_NE: return !bNull && c!=0;
  }
  return 1;
}
static int tvFilter(sqlite3_vtab_cursor *pCur, int idxNum, const char *idxStr, int argc, sqlite3_value **argv){
  TvCur *p = (TvCur*)pCur;
  TvTab *pTab = (TvTab*)pCur->pVtab;
  const char *z = idxStr;
  sqlite3_int64 nLimit = -1, nOffset = 0;
  TvRow *r;
  int i, j, n = 0, rc = tvFail(pCur->pVtab, "xFilter");
  if( rc ) return rc;
  if( !pTab->bQuiet ){
    printf("vt xFilter %s %d %s", pTab->zName, idxNum, idxStr);
    for(i=0; i<argc; i++) ksValue(argv[i]);
    putchar('\n');
  }
  for(r=pTab->pStore->pRow; r; r=r->pNext) n++;
  free(p->ap);
  p->ap = malloc(sizeof(TvRow*)*(n+1));
  p->n = p->i = 0;
  for(r=pTab->pStore->pRow; r; r=r->pNext) p->ap[p->n++] = r;
  for(i=0; i<argc; i++){
    int iCol, op, bIn, nVal = 0, k;
    TvVal aVal[50], v;
    memset(aVal, 0, sizeof(aVal));
    sscanf(z, "%d:%d:%d;", &iCol, &op, &bIn);
    z = strchr(z, ';')+1;
    if( bIn ){
      sqlite3_value *pVal = 0;
      if( !pTab->bQuiet ) printf("vt in");
      for(rc=sqlite3_vtab_in_first(argv[i], &pVal); rc==SQLITE_OK && nVal<50; rc=sqlite3_vtab_in_next(argv[i], &pVal)){
        if( !pTab->bQuiet ) ksValue(pVal);
        tvSet(&aVal[nVal++], pVal);
      }
      if( !pTab->bQuiet ) printf(" %d\n", rc);
    }else{
      if( !pTab->bQuiet ){
        /* An argument that is not the values of an IN */
        sqlite3_value *pVal = 0;
        rc = sqlite3_vtab_in_first(argv[i], &pVal);
        if( rc!=SQLITE_ERROR ) printf("vt in %d\n", rc);
      }
      tvSet(&aVal[nVal++], argv[i]);
    }
    if( op==SQLITE_INDEX_CONSTRAINT_LIMIT ) nLimit = sqlite3_value_int64(argv[i]);
    else if( op==SQLITE_INDEX_CONSTRAINT_OFFSET ) nOffset = sqlite3_value_int64(argv[i]);
    else for(j=n=0; j<p->n; j++){
      tvColOf(p->ap[j], iCol, &v);
      for(k=0; k<nVal && !tvMeets(op, &v, &aVal[k]); k++){}
      if( k<nVal ) p->ap[n++] = p->ap[j];
      if( j+1==p->n ){ p->n = n; break; }
    }
    for(k=0; k<nVal; k++) tvFreeVal(&aVal[k]);
  }
  z = strchr(idxStr, '|')+1;
  /* Insertion sort: it leaves rows with equal terms in the order of their rowids */
  for(i=1; i<p->n && *z; i++){
    for(j=i; j>0; j--){
      const char *y = z;
      int c = 0;
      TvVal a, b;
      while( *y && c==0 ){
        int iCol, bDesc;
        sscanf(y, "%d:%d;", &iCol, &bDesc);
        y = strchr(y, ';')+1;
        tvColOf(p->ap[j-1], iCol, &a);
        tvColOf(p->ap[j], iCol, &b);
        c = tvCmp(&a, &b);
        if( bDesc ) c = -c;
      }
      if( c<=0 ) break;
      r = p->ap[j]; p->ap[j] = p->ap[j-1]; p->ap[j-1] = r;
    }
  }
  if( nOffset>0 ) p->i = nOffset<p->n ? (int)nOffset : p->n;
  if( nLimit>=0 && p->i+nLimit<p->n ) p->n = p->i+(int)nLimit;
  return SQLITE_OK;
}
static int tvNext(sqlite3_vtab_cursor *pCur){
  int rc = tvFail(pCur->pVtab, "xNext");
  ((TvCur*)pCur)->i++;
  return rc;
}
static int tvEof(sqlite3_vtab_cursor *pCur){ return ((TvCur*)pCur)->i>=((TvCur*)pCur)->n; }
static int tvColumn(sqlite3_vtab_cursor *pCur, sqlite3_context *ctx, int i){
  TvCur *p = (TvCur*)pCur;
  TvTab *pTab = (TvTab*)pCur->pVtab;
  TvVal *v = &p->ap[p->i]->a[i];
  int rc = tvFail(pCur->pVtab, "xColumn");
  if( rc ) return rc;
  if( sqlite3_vtab_nochange(ctx) ){
    tvLogN(pTab, "nochange", i);
    /* As the documentation has it, no result; but for column 0 */
    if( i>0 ) return SQLITE_OK;
  }
  switch( v->t ){
    case SQLITE_INTEGER: sqlite3_result_int64(ctx, v->i); break;
    case SQLITE_FLOAT: sqlite3_result_double(ctx, v->r); break;
    case SQLITE_TEXT:
      if( v->n==3 && memcmp(v->z, "bad", 3)==0 ) sqlite3_result_error(ctx, "tv: a bad column", -1);
      else sqlite3_result_text(ctx, v->z, v->n, SQLITE_TRANSIENT);
      break;
    case SQLITE_BLOB: sqlite3_result_blob(ctx, v->z, v->n, SQLITE_TRANSIENT); break;
  }
  return SQLITE_OK;
}
static int tvRowid(sqlite3_vtab_cursor *pCur, sqlite3_int64 *pRowid){
  int rc = tvFail(pCur->pVtab, "xRowid");
  *pRowid = ((TvCur*)pCur)->ap[((TvCur*)pCur)->i]->rowid;
  return rc;
}
/* The rows are in the order of their rowids. The row that is replaced or deleted is taken out of the list, but not
** freed before its cursors are closed: it is leaked, as this is only a test. */
static int tvUpdate(sqlite3_vtab *pVtab, int argc, sqlite3_value **argv, sqlite3_int64 *pRowid){
  TvTab *p = (TvTab*)pVtab;
  static const char *const azMode[] = { "", "rollback", "ignore", "fail", "abort", "replace" };
  int i, eMode = sqlite3_vtab_on_conflict(p->db), rc = tvFail(pVtab, "xUpdate");
  TvRow *pOld = 0, *pNew, **pp;
  sqlite3_int64 iNew;
  if( rc ) return rc;
  if( !p->bQuiet ){
    printf("vt xUpdate %s %s", p->zName, azMode[eMode]);
    for(i=0; i<argc; i++){
      if( sqlite3_value_nochange(argv[i]) ) printf(" same"); else ksValue(argv[i]);
    }
    putchar('\n');
  }
  if( sqlite3_value_type(argv[0])!=SQLITE_NULL ){
    TvVal k;
    memset(&k, 0, sizeof(k));
    tvSet(&k, argv[0]);
    for(pp=&p->pStore->pRow; (pOld = *pp)!=0; pp=&pOld->pNext){
      if( p->bWoRowid ? tvCmp(&pOld->a[0], &k)==0 : pOld->rowid==k.i ) break;
    }
    tvFreeVal(&k);
    if( pOld==0 ) return SQLITE_CORRUPT_VTAB;
  }
  if( argc==1 ){
    if( pOld==0 ) return SQLITE_OK;    /* A WITHOUT ROWID table's key may be NULL */
    for(pp=&p->pStore->pRow; *pp!=pOld; pp=&(*pp)->pNext){}
    *pp = pOld->pNext;
    return SQLITE_OK;
  }
  if( !p->bWoRowid && sqlite3_value_type(argv[1])!=SQLITE_NULL ) iNew = sqlite3_value_int64(argv[1]);
  else if( p->bWoRowid && pOld ) iNew = pOld->rowid;
  else{ TvRow *r; iNew = 1; for(r=p->pStore->pRow; r; r=r->pNext) iNew = r->rowid+1; }
  pNew = calloc(1, sizeof(*pNew));
  pNew->rowid = iNew;
  for(i=0; i<8; i++) pNew->a[i].t = SQLITE_NULL;
  for(i=0; i+2<argc; i++){
    if( sqlite3_value_nochange(argv[i+2]) && pOld ){
      pNew->a[i] = pOld->a[i];
      if( pNew->a[i].z ){ pNew->a[i].z = malloc(pOld->a[i].n+1); memcpy(pNew->a[i].z, pOld->a[i].z, pOld->a[i].n+1); }
    }else tvSet(&pNew->a[i], argv[i+2]);
  }
  /* The key: the rowid, or column 0 */
  for(pp=&p->pStore->pRow; *pp; pp=&(*pp)->pNext){
    if( *pp==pOld ) continue;
    if( p->bWoRowid ? tvCmp(&(*pp)->a[0], &pNew->a[0])==0 : (*pp)->rowid==iNew ){
      if( eMode==SQLITE_REPLACE ){ *pp = (*pp)->pNext; break; }
      tvFreeRow(pNew);
      pVtab->zErrMsg = sqlite3_mprintf("tv: conflict in %s", p->zName);
      return SQLITE_CONSTRAINT;
    }
  }
  if( pOld ){
    for(pp=&p->pStore->pRow; *pp!=pOld; pp=&(*pp)->pNext){}
    *pp = pOld->pNext;
  }
  for(pp=&p->pStore->pRow; *pp && (*pp)->rowid<iNew; pp=&(*pp)->pNext){}
  pNew->pNext = *pp;
  *pp = pNew;
  *pRowid = iNew;
  return SQLITE_OK;
}
static int tvBegin(sqlite3_vtab *p){ tvLog((TvTab*)p, "xBegin", ""); return tvFail(p, "xBegin"); }
static int tvSync(sqlite3_vtab *p){ tvLog((TvTab*)p, "xSync", ""); return tvFail(p, "xSync"); }
static int tvCommit(sqlite3_vtab *p){ tvLog((TvTab*)p, "xCommit", ""); return tvFail(p, "xCommit"); }
static int tvRollback(sqlite3_vtab *p){ tvLog((TvTab*)p, "xRollback", ""); return tvFail(p, "xRollback"); }
static int tvSavepoint(sqlite3_vtab *p, int n){ tvLogN((TvTab*)p, "xSavepoint", n); return tvFail(p, "xSavepoint"); }
static int tvRelease(sqlite3_vtab *p, int n){ tvLogN((TvTab*)p, "xRelease", n); return tvFail(p, "xRelease"); }
static int tvRollbackTo(sqlite3_vtab *p, int n){ tvLogN((TvTab*)p, "xRollbackTo", n); return tvFail(p, "xRollbackTo"); }
/* The overloaded function: whether its arguments are the same */
static void tvFunc(sqlite3_context *ctx, int argc, sqlite3_value **argv){
  TvVal a, b;
  memset(&a, 0, sizeof(a));
  memset(&b, 0, sizeof(b));
  tvSet(&a, argv[0]);
  tvSet(&b, argv[argc-1]);
  sqlite3_result_int(ctx, tvCmp(&a, &b)==0 ? 1+SQLITE_PTR_TO_INT(sqlite3_user_data(ctx)) : 0);
  tvFreeVal(&a);
  tvFreeVal(&b);
}
static int tvFindFunction(sqlite3_vtab *pVtab, int nArg, const char *zName,
                          void (**pxFunc)(sqlite3_context*,int,sqlite3_value**), void **ppArg){
  TvTab *p = (TvTab*)pVtab;
  if( p->zFunc[0]==0 || sqlite3_stricmp(zName, p->zFunc)!=0 ) return 0;
  if( !p->bQuiet ) printf("vt xFindFunction %s %d %s\n", p->zName, nArg, zName);
  *pxFunc = tvFunc;
  *ppArg = SQLITE_INT_TO_PTR(6);
  return strcmp(p->zFunc, "tvop")==0 ? SQLITE_INDEX_CONSTRAINT_FUNCTION : 1;
}
static int tvRename(sqlite3_vtab *pVtab, const char *zNew){
  TvTab *p = (TvTab*)pVtab;
  char *zMod;
  int rc;
  tvLog(p, "xRename", zNew);
  rc = tvFail(pVtab, "xRename");
  if( rc ) return rc;
  if( p->bShadow ){
    char *z = sqlite3_mprintf("ALTER TABLE \"%w\".\"%w_data\" RENAME TO \"%w_data\"", p->zDb, p->zName, zNew);
    rc = z ? sqlite3_exec(p->db, z, 0, 0, 0) : SQLITE_NOMEM;
    sqlite3_free(z);
    if( rc ) return rc;
  }
  zMod = strchr(p->zKey, '.');
  *zMod = 0;
  snprintf(p->pStore->zKey, sizeof(p->pStore->zKey), "%s.%s.%s", p->zKey, p->zDb, zNew);
  snprintf(p->zKey, sizeof(p->zKey), "%s", p->pStore->zKey);
  snprintf(p->zName, sizeof(p->zName), "%s", zNew);
  return SQLITE_OK;
}
static int tvShadowName(const char *z){ return sqlite3_stricmp(z, "data")==0; }
/* A row whose column 0 is 'corrupt' is an error */
static int tvIntegrity(sqlite3_vtab *pVtab, const char *zSchema, const char *zTabName, int mFlags, char **pzErr){
  TvTab *p = (TvTab*)pVtab;
  TvRow *r;
  int rc = tvFail(pVtab, "xIntegrity");
  if( !p->bQuiet ) printf("vt xIntegrity %s %s %s %d\n", p->zName, zSchema, zTabName, mFlags);
  if( rc ) return rc;
  for(r=p->pStore->pRow; r; r=r->pNext){
    if( r->a[0].t==SQLITE_TEXT && strcmp(r->a[0].z, "corrupt")==0 ){
      *pzErr = sqlite3_mprintf("tv: row %lld of %s.%s is corrupt", r->rowid, zSchema, zTabName);
      return *pzErr ? SQLITE_OK : SQLITE_NOMEM;
    }
  }
  return SQLITE_OK;
}
static sqlite3_module tvModule = {
  4, tvCreate, tvConnect, tvBestIndex, tvDisconnect, tvDestroy, tvOpen, tvClose, tvFilter, tvNext, tvEof, tvColumn,
  tvRowid, tvUpdate, tvBegin, tvSync, tvCommit, tvRollback, tvFindFunction, tvRename, tvSavepoint, tvRelease,
  tvRollbackTo, tvShadowName, tvIntegrity
};
static sqlite3_module tvModuleC, tvModuleE, tvModuleR;
static void tvRegister(sqlite3 *db){
  int rc;
  tvModuleC = tvModuleE = tvModuleR = tvModule;
  tvModuleC.xCreate = tvConnect;
  tvModuleC.xDestroy = tvDisconnect;
  tvModuleE.xCreate = 0;
  tvModuleE.xDestroy = 0;
  memset(&tvModuleR.xUpdate, 0, sizeof(tvModuleR)-offsetof(sqlite3_module, xUpdate));
  tvModuleR.iVersion = 1;
  rc = sqlite3_create_module_v2(db, "tv", &tvModule, "tv", tvGone);
  if( rc==0 ) rc = sqlite3_create_module_v2(db, "tvc", &tvModuleC, "tvc", tvGone);
  if( rc==0 ) rc = sqlite3_create_module_v2(db, "tve", &tvModuleE, "tve", tvGone);
  if( rc==0 ) rc = sqlite3_create_module(db, "tvr", &tvModuleR, 0);
  /* The function that xFindFunction overloads needs one to overload */
  if( rc==0 ) rc = sqlite3_overload_function(db, "tvop", 2);
  if( rc==0 ) rc = sqlite3_overload_function(db, "tvfn", 2);
  printf("vtab %d\n", rc);
}
