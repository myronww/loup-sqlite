/*
** What the scripts of the end-to-end tests add to R-Tree after the command @rtree, with the interface of
** sqlite3rtree.h that an application has. packages/sqlite/tests/testrtree.lphc is the same in Loup: the lines must be
** the same. Every call of a callback writes a line; numbers are written eight times as large, without what is behind
** the point; those out of range as nan, big or -big.
**
**   gbox(x0, x1, y0, y1, ...)       a geometry callback: what overlaps the box. An error if it does not have as many
**                                   parameters as the table has coordinates, SQLITE_BUSY at the fourth call if x0 is
**                                   999. It counts its calls in pUser, and xDelUser writes the count.
**   qbox(MODE, x0, x1, y0, y1, ...) a query callback: what is in the box or overlaps it. MODE says how it scores:
**     'd'  depth first: the level
**     'b'  breadth first: 100 less the level
**     'r'  by rowid: an entry has its rowid and a node 0
**     'x'  by the first coordinate
**     'p'  the score of the parent and 1
**     'n'  it sets no score
**     'f'  as 'n', and all that overlaps is within
**     'e'  as 'd', and SQLITE_FULL at the entry with rowid 7
**   Its destructor writes a line.
*/
typedef struct TgUser TgUser;
struct TgUser { int nCall; const char *zFn; };

static void tgDelUser(void *p){
  TgUser *pUser = (TgUser*)p;
  printf("%s ends after %d\n", pUser->zFn, pUser->nCall);
  sqlite3_free(pUser);
}
static int tgCount(void **ppUser, void (**pxDel)(void*), const char *zFn){
  if( *ppUser==0 ){
    TgUser *p = (TgUser*)sqlite3_malloc(sizeof(TgUser));
    p->nCall = 0;
    p->zFn = zFn;
    *ppUser = (void*)p;
    *pxDel = tgDelUser;
  }
  return ++((TgUser*)*ppUser)->nCall;
}
static void tgNumber(double r){
  if( r>-1e15 && r<1e15 ) printf(" %lld", (sqlite3_int64)(r*8.0));
  else printf(" %s", r!=r ? "nan" : r<0.0 ? "-big" : "big");
}
static void tgNumbers(int n, const double *a){
  int i;
  for(i=0; i<n; i++) tgNumber(a[i]);
}
/* 0 if a box and the n coordinates of a do not overlap, 2 if a is in the box, 1 otherwise */
static int tgWithin(const double *aBox, int n, const double *a){
  int i, eWithin = FULLY_WITHIN;
  for(i=0; i<n; i+=2){
    if( a[i]>aBox[i+1] || a[i+1]<aBox[i] ) return NOT_WITHIN;
    if( a[i]<aBox[i] || a[i+1]>aBox[i+1] ) eWithin = PARTLY_WITHIN;
  }
  return eWithin;
}
static int tgGeom(sqlite3_rtree_geometry *p, int nCoord, double *aCoord, int *pRes){
  int n = tgCount(&p->pUser, &p->xDelUser, "gbox");
  printf("gbox %d:", n);
  tgNumbers(nCoord, aCoord);
  printf("\n");
  if( p->nParam!=nCoord ) return SQLITE_ERROR;
  if( p->aParam[0]==999.0 && n==4 ) return SQLITE_BUSY;
  *pRes = tgWithin(p->aParam, nCoord, aCoord)!=NOT_WITHIN;
  return SQLITE_OK;
}
static int tgQuery(sqlite3_rtree_query_info *p){
  int n = tgCount(&p->pUser, &p->xDelUser, "qbox");
  const char *zMode = p->nParam>0 ? (const char*)sqlite3_value_text(p->apSqlParam[0]) : 0;
  char c = zMode ? zMode[0] : 0;
  int i;
  printf("qbox %d: level %d/%d row %lld parent %d", n, p->iLevel, p->mxLevel, p->iRowid, p->eParentWithin);
  tgNumber(p->rParentScore);
  printf(" score");
  tgNumber(p->rScore);
  printf(" within %d queue", p->eWithin);
  for(i=0; i<=p->mxLevel; i++) printf(" %u", p->anQueue[i]);
  printf(" at");
  tgNumbers(p->nCoord, p->aCoord);
  printf("\n");
  if( p->nParam!=p->nCoord+1 ) return SQLITE_ERROR;
  p->eWithin = p->eParentWithin==FULLY_WITHIN ? FULLY_WITHIN : tgWithin(&p->aParam[1], p->nCoord, p->aCoord);
  if( c=='d' || c=='e' ) p->rScore = p->iLevel;
  if( c=='b' ) p->rScore = 100 - p->iLevel;
  if( c=='r' ) p->rScore = p->iLevel==0 ? (double)p->iRowid : 0.0;
  if( c=='x' ) p->rScore = p->aCoord[0];
  if( c=='p' ) p->rScore = p->rParentScore + 1.0;
  if( c=='f' && p->eWithin!=NOT_WITHIN ) p->eWithin = FULLY_WITHIN;
  if( c=='e' && p->iLevel==0 && p->iRowid==7 ) return SQLITE_FULL;
  return SQLITE_OK;
}
static void tgGone(void *p){ printf("gone %s\n", (const char*)p); }
static void tgRegister(sqlite3 *db){
  int rc = sqlite3_rtree_geometry_callback(db, "gbox", tgGeom, 0);
  if( rc==SQLITE_OK ) rc = sqlite3_rtree_query_callback(db, "qbox", tgQuery, (void*)"qbox", tgGone);
  printf("rtree %d\n", rc);
}
