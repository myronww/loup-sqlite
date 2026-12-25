/*
** What the scripts of the end-to-end tests add to FTS3 after the command @fts3, by fts3_tokenizer(?1,?2), as an
** application does. packages/sqlite/tests/testfts3.lphc is the same in Loup: the lines must be the same.
**
**   twords [err]   a tokenizer: words of ASCII letters and digits, in lower case; with the language 1 as they are, with
**                  the language 2 backwards, and with the language 9 it fails, as it does with the argument err. The
**                  words "bad" (an error), "stop" (the end of the text), "skip" (no token, and three positions more),
**                  "nul" (an empty token) and "neg" (a position below zero) are special.
*/
typedef struct TwCsr TwCsr;
struct TwCsr {
  sqlite3_tokenizer_cursor base;
  const char *z; int n, i, iPos, iLang; char *zOut;
};
static int twCreate(int argc, const char *const*argv, sqlite3_tokenizer **pp){
  if( argc>0 && strcmp(argv[0], "err")==0 ) return SQLITE_ERROR;
  *pp = (sqlite3_tokenizer*)calloc(1, sizeof(sqlite3_tokenizer));
  return SQLITE_OK;
}
static int twDestroy(sqlite3_tokenizer *p){ free(p); return SQLITE_OK; }
static int twOpen(sqlite3_tokenizer *p, const char *z, int n, sqlite3_tokenizer_cursor **pp){
  TwCsr *c = (TwCsr*)calloc(1, sizeof(TwCsr));
  c->z = z; c->n = z==0 ? 0 : n<0 ? (int)strlen(z) : n; c->zOut = malloc(c->n+1);
  *pp = &c->base;
  return SQLITE_OK;
}
static int twClose(sqlite3_tokenizer_cursor *p){ free(((TwCsr*)p)->zOut); free(p); return SQLITE_OK; }
static int twAlnum(char c){ return (c>='0' && c<='9') || (c>='A' && c<='Z') || (c>='a' && c<='z'); }
static int twNext(sqlite3_tokenizer_cursor *p, const char **pz, int *pn, int *piStart, int *piEnd, int *piPos){
  TwCsr *c = (TwCsr*)p;
  while( 1 ){
    int iStart, k, n;
    while( c->i<c->n && !twAlnum(c->z[c->i]) ) c->i++;
    if( c->i>=c->n ) return SQLITE_DONE;
    iStart = c->i;
    while( c->i<c->n && twAlnum(c->z[c->i]) ) c->i++;
    n = c->i - iStart;
    for(k=0; k<n; k++){
      char x = c->z[c->iLang==2 ? c->i-1-k : iStart+k];
      c->zOut[k] = c->iLang!=1 && x>='A' && x<='Z' ? x+32 : x;
    }
    c->zOut[n] = 0;
    if( strcmp(c->zOut, "bad")==0 ) return SQLITE_IOERR;
    if( strcmp(c->zOut, "stop")==0 ) return SQLITE_DONE;
    if( strcmp(c->zOut, "skip")==0 ){ c->iPos += 3; continue; }
    *pz = c->zOut; *pn = strcmp(c->zOut, "nul")==0 ? 0 : n;
    *piStart = iStart; *piEnd = c->i;
    *piPos = strcmp(c->zOut, "neg")==0 ? -2 : c->iPos;
    c->iPos++;
    return SQLITE_OK;
  }
}
static int twLanguageid(sqlite3_tokenizer_cursor *p, int iLang){
  ((TwCsr*)p)->iLang = iLang;
  return iLang==9 ? SQLITE_ERROR : SQLITE_OK;
}
static const sqlite3_tokenizer_module twModule = {
  1, twCreate, twDestroy, twOpen, twClose, twNext, twLanguageid
};
static void twRegister(sqlite3 *db){
  const sqlite3_tokenizer_module *p = &twModule;
  sqlite3_stmt *pStmt = 0;
  sqlite3_prepare_v2(db, "SELECT fts3_tokenizer(?1,?2)", -1, &pStmt, 0);
  sqlite3_bind_text(pStmt, 1, "twords", -1, SQLITE_STATIC);
  sqlite3_bind_blob(pStmt, 2, &p, sizeof(p), SQLITE_STATIC);
  sqlite3_step(pStmt);
  sqlite3_finalize(pStmt);
}
