/*
** What the scripts of the end-to-end tests add to FTS5 after the command @fts5, with the interface that an application
** has. packages/sqlite/tests/testfts5.lphc is the same in Loup: the lines must be the same.
**
**   f5(tbl, OP, ...)     an auxiliary function that calls one method of the extension API and gives its results as text:
**     'cols'             xColumnCount
**     'rows'             xRowCount
**     'total', I         xColumnTotalSize
**     'phrases'          xPhraseCount
**     'psize', I         xPhraseSize
**     'insts'            xInstCount
**     'inst', I          xInst
**     'rowid'            xRowid
**     'text', I          xColumnText
**     'size', I          xColumnSize
**     'tok', TEXT        xTokenize: flags, token and offsets of each token
**     'query', I, N      xQueryPhrase: rowid and number of instances of each row, stops after N rows with SQLITE_DONE,
**                        or after -N with SQLITE_ERROR
**     'aux', TEXT        xGetAuxdata, then xSetAuxdata if TEXT is not NULL
**     'auxc'             xGetAuxdata, and forgets it
**     'iter', I          xPhraseFirst and xPhraseNext
**     'citer', I         xPhraseFirstColumn and xPhraseNextColumn
**     'qtok', I, J       xQueryToken
**     'itok', I, J       xInstToken
**     'err', TEXT        an error
**   tsyn [syn q|d|both]  a tokenizer: words of letters and digits in lower case; one and two have the synonyms 1, i and
**                        2, ii, which it gives for documents (d), queries (q) or both. It fails at the word "bad",
**                        and ends the text at the word "stop" with SQLITE_DONE.
*/
typedef struct TfTok TfTok;
struct TfTok { int mSyn; };
typedef struct TfOut TfOut;
struct TfOut { sqlite3_str *s; int nMax; int nRow; };

static int tfTokCb(void *p, int f, const char *z, int n, int iStart, int iEnd){
  sqlite3_str_appendf((sqlite3_str*)p, " %d:%.*s:%d:%d", f, n, z, iStart, iEnd);
  return SQLITE_OK;
}
static int tfQueryCb(const Fts5ExtensionApi *pApi, Fts5Context *pFts, void *pCtx){
  TfOut *p = (TfOut*)pCtx;
  int nInst = 0, nText = 0;
  const char *z = 0;
  int rc = pApi->xInstCount(pFts, &nInst);
  int rc2 = pApi->xColumnText(pFts, 0, &z, &nText);
  sqlite3_str_appendf(p->s, " %lld:%d:%d:%d:%d", pApi->xRowid(pFts), rc, nInst, rc2, rc2 ? 0 : nText);
  p->nRow++;
  if( p->nMax>0 && p->nRow>=p->nMax ) return SQLITE_DONE;
  if( p->nMax<0 && p->nRow>=-p->nMax ) return SQLITE_ERROR;
  return SQLITE_OK;
}
static void tfFunc(const Fts5ExtensionApi *pApi, Fts5Context *pFts, sqlite3_context *ctx, int argc, sqlite3_value **argv){
  sqlite3_str *s = sqlite3_str_new(0);
  const char *zOp = argc>0 ? (const char*)sqlite3_value_text(argv[0]) : "";
  const char *zArg = argc>1 ? (const char*)sqlite3_value_text(argv[1]) : 0;
  int i = argc>1 ? sqlite3_value_int(argv[1]) : 0;
  int j = argc>2 ? sqlite3_value_int(argv[2]) : 0;
  if( zOp==0 ) zOp = "";
  if( strcmp(zOp, "cols")==0 ){
    sqlite3_str_appendf(s, "%d", pApi->xColumnCount(pFts));
  }else if( strcmp(zOp, "rows")==0 ){
    sqlite3_int64 n = -7;
    int rc = pApi->xRowCount(pFts, &n);
    sqlite3_str_appendf(s, "%d %lld", rc, rc ? 0 : n);
  }else if( strcmp(zOp, "total")==0 ){
    sqlite3_int64 n = -7;
    int rc = pApi->xColumnTotalSize(pFts, i, &n);
    sqlite3_str_appendf(s, "%d %lld", rc, rc ? 0 : n);
  }else if( strcmp(zOp, "phrases")==0 ){
    sqlite3_str_appendf(s, "%d", pApi->xPhraseCount(pFts));
  }else if( strcmp(zOp, "psize")==0 ){
    sqlite3_str_appendf(s, "%d", pApi->xPhraseSize(pFts, i));
  }else if( strcmp(zOp, "insts")==0 ){
    int n = 0;
    int rc = pApi->xInstCount(pFts, &n);
    sqlite3_str_appendf(s, "%d %d", rc, rc ? 0 : n);
  }else if( strcmp(zOp, "inst")==0 ){
    int ip = 0, ic = 0, io = 0;
    int rc = pApi->xInst(pFts, i, &ip, &ic, &io);
    if( rc ) sqlite3_str_appendf(s, "%d", rc);
    else sqlite3_str_appendf(s, "%d %d %d %d", rc, ip, ic, io);
  }else if( strcmp(zOp, "rowid")==0 ){
    sqlite3_str_appendf(s, "%lld", pApi->xRowid(pFts));
  }else if( strcmp(zOp, "text")==0 ){
    const char *z = 0;
    int n = 0;
    int rc = pApi->xColumnText(pFts, i, &z, &n);
    if( rc ) sqlite3_str_appendf(s, "%d", rc);
    else sqlite3_str_appendf(s, "%d %d %.*s", rc, n, n, z ? z : "");
  }else if( strcmp(zOp, "size")==0 ){
    int n = 0;
    int rc = pApi->xColumnSize(pFts, i, &n);
    sqlite3_str_appendf(s, "%d %d", rc, rc ? 0 : n);
  }else if( strcmp(zOp, "tok")==0 ){
    int rc = pApi->xTokenize(pFts, zArg, zArg ? (int)strlen(zArg) : 0, (void*)s, tfTokCb);
    sqlite3_str_appendf(s, " %d", rc);
  }else if( strcmp(zOp, "query")==0 ){
    TfOut o;
    int rc;
    o.s = s; o.nMax = j; o.nRow = 0;
    rc = pApi->xQueryPhrase(pFts, i, (void*)&o, tfQueryCb);
    sqlite3_str_appendf(s, " %d", rc);
  }else if( strcmp(zOp, "aux")==0 ){
    const char *z = (const char*)pApi->xGetAuxdata(pFts, 0);
    sqlite3_str_appendf(s, "%s", z ? z : "-");
    if( zArg ) sqlite3_str_appendf(s, " %d", pApi->xSetAuxdata(pFts, sqlite3_mprintf("%s", zArg), sqlite3_free));
  }else if( strcmp(zOp, "auxc")==0 ){
    char *z = (char*)pApi->xGetAuxdata(pFts, 1);
    sqlite3_str_appendf(s, "%s", z ? z : "-");
    sqlite3_free(z);
  }else if( strcmp(zOp, "iter")==0 ){
    Fts5PhraseIter it;
    int ic = -1, io = 0;
    int rc = i<0 || i>=pApi->xPhraseCount(pFts) ? SQLITE_RANGE : pApi->xPhraseFirst(pFts, i, &it, &ic, &io);
    sqlite3_str_appendf(s, "%d", rc);
    while( rc==0 && ic>=0 ){
      sqlite3_str_appendf(s, " %d.%d", ic, io);
      pApi->xPhraseNext(pFts, &it, &ic, &io);
    }
  }else if( strcmp(zOp, "citer")==0 ){
    Fts5PhraseIter it;
    int ic = -1;
    int rc = i<0 || i>=pApi->xPhraseCount(pFts) ? SQLITE_RANGE : pApi->xPhraseFirstColumn(pFts, i, &it, &ic);
    sqlite3_str_appendf(s, "%d", rc);
    while( rc==0 && ic>=0 ){
      sqlite3_str_appendf(s, " %d", ic);
      pApi->xPhraseNextColumn(pFts, &it, &ic);
    }
  }else if( strcmp(zOp, "qtok")==0 || strcmp(zOp, "itok")==0 ){
    const char *z = 0;
    int n = 0;
    int rc = zOp[0]=='q' ? pApi->xQueryToken(pFts, i, j, &z, &n) : pApi->xInstToken(pFts, i, j, &z, &n);
    if( rc ) sqlite3_str_appendf(s, "%d", rc);
    else if( z==0 ) sqlite3_str_appendf(s, "0 -");
    else sqlite3_str_appendf(s, "0 %d %.*s", n, n, z);
  }else if( strcmp(zOp, "err")==0 ){
    sqlite3_result_error(ctx, zArg ? zArg : "", -1);
    sqlite3_free(sqlite3_str_finish(s));
    return;
  }else{
    sqlite3_str_appendf(s, "args %d", argc);
  }
  sqlite3_result_text(ctx, sqlite3_str_finish(s), -1, sqlite3_free);
}
static int tfCreate(void *pCtx, const char **azArg, int nArg, Fts5Tokenizer **ppOut){
  TfTok *p;
  if( nArg!=0 && nArg!=2 ) return SQLITE_ERROR;
  if( nArg==2 && strcmp(azArg[0], "syn") ) return SQLITE_ERROR;
  p = (TfTok*)sqlite3_malloc(sizeof(*p));
  p->mSyn = 0;
  if( nArg==2 ){
    if( azArg[1][0]=='q' ) p->mSyn = FTS5_TOKENIZE_QUERY;
    if( azArg[1][0]=='d' ) p->mSyn = FTS5_TOKENIZE_DOCUMENT;
    if( azArg[1][0]=='b' ) p->mSyn = FTS5_TOKENIZE_QUERY|FTS5_TOKENIZE_DOCUMENT;
  }
  *ppOut = (Fts5Tokenizer*)p;
  return SQLITE_OK;
}
static void tfDelete(Fts5Tokenizer *p){ sqlite3_free(p); }
static int tfTokenize(Fts5Tokenizer *pTok, void *pCtx, int flags, const char *z, int n,
                      int (*xToken)(void*, int, const char*, int, int, int)){
  TfTok *p = (TfTok*)pTok;
  int i = 0, rc = SQLITE_OK;
  while( rc==SQLITE_OK ){
    char a[64];
    int k = 0, iStart;
    while( i<n && !sqlite3Isalnum(z[i]) ) i++;
    if( i>=n ) break;
    iStart = i;
    while( i<n && sqlite3Isalnum(z[i]) ){ if( k<60 ) a[k++] = sqlite3Tolower(z[i]); i++; }
    a[k] = 0;
    if( strcmp(a, "bad")==0 ) return SQLITE_ERROR;
    if( strcmp(a, "stop")==0 ) return SQLITE_DONE;
    rc = xToken(pCtx, 0, a, k, iStart, i);
    if( flags & p->mSyn ){
      if( rc==SQLITE_OK && strcmp(a, "one")==0 ){
        rc = xToken(pCtx, FTS5_TOKEN_COLOCATED, "1", 1, iStart, i);
        if( rc==SQLITE_OK ) rc = xToken(pCtx, FTS5_TOKEN_COLOCATED, "i", 1, iStart, i);
      }
      if( rc==SQLITE_OK && strcmp(a, "two")==0 ){
        rc = xToken(pCtx, FTS5_TOKEN_COLOCATED, "2", 1, iStart, i);
        if( rc==SQLITE_OK ) rc = xToken(pCtx, FTS5_TOKEN_COLOCATED, "ii", 2, iStart, i);
      }
    }
  }
  return rc;
}
static void tfGone(void *p){ printf("gone %s\n", (const char*)p); }
static void tfRegister(sqlite3 *db){
  static fts5_tokenizer tok = { tfCreate, tfDelete, tfTokenize };
  fts5_api *pApi = 0;
  sqlite3_stmt *pStmt = 0;
  int rc = sqlite3_prepare_v2(db, "SELECT fts5(?1)", -1, &pStmt, 0);
  if( rc==SQLITE_OK ){
    sqlite3_bind_pointer(pStmt, 1, (void*)&pApi, "fts5_api_ptr", 0);
    sqlite3_step(pStmt);
    rc = sqlite3_finalize(pStmt);
  }
  if( rc==SQLITE_OK ) rc = pApi->xCreateFunction(pApi, "f5", 0, tfFunc, 0);
  if( rc==SQLITE_OK ) rc = pApi->xCreateFunction(pApi, "f5b", (void*)"f5b", tfFunc, tfGone);
  if( rc==SQLITE_OK ) rc = pApi->xCreateTokenizer(pApi, "tsyn", (void*)"tsyn", &tok, tfGone);
  printf("fts5 %d\n", rc);
}
