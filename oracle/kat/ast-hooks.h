/* The hooks of the AST oracle (oracle/kat/ast.c, decision 0006). patch-ast.py includes this file in its copy of
** the amalgamation just before yy_reduce, and makes the grammar's actions call these hooks in place of the code
** generators that the port has not reached yet. A hook records its call and its arguments as text, as the
** port's stubs do (packages/sqlite/util/treeview.lphc), and generates no code. sqlite3MultiValues takes its
** UNION ALL way, and sqlite3MultiValuesEnd then has nothing to do, except in the codegen oracle's mode 4096,
** where both are C's own and a VALUES clause may become a co-routine, as the port's do while its coder is on.
** In the codegen oracle's mode 32768, sqlite3Insert, sqlite3DeleteFrom and sqlite3Update are C's own too (E14), and in
** its mode 1048576 the code generators of build.c and trigger.c (E13).
**
** The hooks own nothing: the actions free what they pass, as they do after the real calls, except where a real
** code generator takes ownership. Those hooks free what they were given.
**
** %p prints the order in which an object was first printed since the last recorded call, not its address
** (katPtrId, which the patched printf calls).
**
** While katPass is set, or while the schema is read from sqlite_schema (db->init.busy), a hook calls the code
** generator it stands for: the schema oracle (ast.c) creates and reloads real schemas that way. */

#ifndef SQLITE_DEBUG
/* The codegen oracle (build/ast-cg) is built without SQLITE_DEBUG, which changes the code generated (OP_ReleaseReg,
** OP_Noop comments, ...). That build has no sqlite3TreeView, and its record holds no trees. */
#define sqlite3TreeViewExpr(...) ((void)0)
#define sqlite3TreeViewExprList(...) ((void)0)
#define sqlite3TreeViewIdList(...) ((void)0)
#define sqlite3TreeViewLine(...) ((void)0)
#define sqlite3TreeViewPop(...) ((void)0)
#define sqlite3TreeViewPush(...) ((void)0)
#define sqlite3TreeViewSelect(...) ((void)0)
#define sqlite3TreeViewSrcList(...) ((void)0)
#define sqlite3TreeViewUpsert(...) ((void)0)
#define sqlite3TreeViewWith(...) ((void)0)
#define sqlite3TreeView(...) ((void)0)
#endif

/* ---- %p: objects in the order they were first printed ---- */
static u64 katPtrs[4096];
static int nKatPtrs = 0;
static u64 katPtrId(u64 v){
  int i;
  for(i=0; i<nKatPtrs; i++){
    if( katPtrs[i]==v ) return (u64)(i+1);
  }
  if( nKatPtrs<(int)(sizeof(katPtrs)/sizeof(katPtrs[0])) ){
    katPtrs[nKatPtrs++] = v;
    return (u64)nKatPtrs;
  }
  return 0;
}

/* ---- The record ---- */
static void recCall(const char *zName){
  nKatPtrs = 0;
  printf("call %s\n", zName);
}
static void recInt(const char *zName, int v){
  printf("  %s=%d\n", zName, v);
}
static void recTok(const char *zName, const Token *t){
  if( t==0 ){
    printf("  %s=NULL\n", zName);
  }else if( t->z==0 ){
    printf("  %s=T(n=%u) NULL\n", zName, t->n);
  }else{
    printf("  %s=T(n=%u) %.*s\n", zName, t->n, (int)t->n, t->z);
  }
}
static void recStr(const char *zName, const char *z){
  if( z==0 ){
    printf("  %s=NULL\n", zName);
  }else{
    printf("  %s=\"%s\"\n", zName, z);
  }
}
static void recSpan(const char *zName, const char *zStart, const char *zEnd){
  printf("  %s=\"%.*s\"\n", zName, (int)(zEnd-zStart), zStart);
}
static int recHead(const char *zName, const void *p){
  if( p ){
    printf("  %s:\n", zName);
  }else{
    printf("  %s=NULL\n", zName);
  }
  fflush(stdout);
  return p!=0;
}
static void recExpr(const char *zName, const Expr *p){
  if( recHead(zName, p) ) sqlite3TreeViewExpr(0, p, 0);
}
static void recExprList(const char *zName, const ExprList *p){
  if( recHead(zName, p) ) sqlite3TreeViewExprList(0, p, 0, 0);
}
static void recSelect(const char *zName, const Select *p){
  if( recHead(zName, p) ) sqlite3TreeViewSelect(0, p, 0);
}
static void recSrcList(const char *zName, const SrcList *p){
  if( recHead(zName, p) ){
    TreeView *pView = 0;
    sqlite3TreeViewPush(&pView, 0);
    sqlite3TreeViewLine(pView, "SrcList");
    sqlite3TreeViewSrcList(pView, p);
    sqlite3TreeViewPop(&pView);
  }
}
static void recIdList(const char *zName, const IdList *p){
  if( recHead(zName, p) ) sqlite3TreeViewIdList(0, p, 0, 0);
}
static void recUpsert(const char *zName, const Upsert *p){
  if( recHead(zName, p) ) sqlite3TreeViewUpsert(0, p, 0);
}
static void recWith(const char *zName, const With *p){
  if( recHead(zName, p) ){
    TreeView *pView = 0;
    sqlite3TreeViewPush(&pView, 0);
    sqlite3TreeViewLine(pView, "With");
    sqlite3TreeViewWith(pView, p, 0);
    sqlite3TreeViewPop(&pView);
  }
}
static void recTriggerSteps(const char *zName, const TriggerStep *p){
  int i = 0;
  if( !recHead(zName, p) ) return;
  for(; p; p=p->pNext, i++){
    printf("  step %d op=%d orconf=%d\n", i, p->op, p->orconf);
    recStr("zTarget", p->zTarget);
    recStr("zSpan", p->zSpan);
    recSelect("pSelect", p->pSelect);
    recSrcList("pFrom", p->pFrom);
    recExpr("pWhere", p->pWhere);
    recExprList("pExprList", p->pExprList);
    recIdList("pIdList", p->pIdList);
    recUpsert("pUpsert", p->pUpsert);
  }
}

/* ---- The hooks: one per code generator the actions call ---- */
/* Pass-through: while katPass is set, or while a schema is being read (db->init.busy), each hook calls the real
** code generator instead, so that statements build a real schema (the schema oracle, ast.c). */
static int katPass = 0;
#define KAT_PASS(pParse) (katPass || (pParse)->db->init.busy)
/* Whether a hook of build.c or trigger.c does: also in the codegen oracle's mode 1048576 (E13) */
static int katCodegenMode = 0;
#define KAT_DDL(pParse) (KAT_PASS(pParse) || (katCodegenMode & 1048576))
/* The codegen oracle (ast.c codegen): while katCodegen is set, the hook of sqlite3Select codes the SELECT it
** has prepared (katCodegenSelect, below), and the hook of sqlite3FinishCoding records its call, then finishes
** the program with the real sqlite3FinishCoding. */
static int katCodegen = 0;
static void katFinishCoding(Parse *pParse){
  if( KAT_PASS(pParse) ){ sqlite3FinishCoding(pParse); return; }
  recCall("sqlite3FinishCoding");
  if( katCodegen ){ sqlite3FinishCoding(pParse); return; }
  /* Of what sqlite3FinishCoding does, the result code that ends the statement */
  if( pParse->nested ) return;
  if( pParse->nErr ) return;
  pParse->rc = SQLITE_DONE;
}
static void katBeginTransaction(Parse *pParse, int type){
  if( KAT_DDL(pParse) ){ sqlite3BeginTransaction(pParse, type); return; }
  recCall("sqlite3BeginTransaction");
  recInt("type", type);
}
static void katEndTransaction(Parse *pParse, int eType){
  if( KAT_DDL(pParse) ){ sqlite3EndTransaction(pParse, eType); return; }
  recCall("sqlite3EndTransaction");
  recInt("eType", eType);
}
static void katSavepoint(Parse *pParse, int op, Token *pName){
  if( KAT_DDL(pParse) ){ sqlite3Savepoint(pParse, op, pName); return; }
  recCall("sqlite3Savepoint");
  recInt("op", op);
  recTok("pName", pName);
}
static void katStartTable(Parse *pParse, Token *pName1, Token *pName2, int isTemp, int isView, int isVirtual,
                          int noErr){
  if( KAT_DDL(pParse) ){ sqlite3StartTable(pParse, pName1, pName2, isTemp, isView, isVirtual, noErr); return; }
  recCall("sqlite3StartTable");
  recTok("pName1", pName1);
  recTok("pName2", pName2);
  recInt("isTemp", isTemp);
  recInt("isView", isView);
  recInt("isVirtual", isVirtual);
  recInt("noErr", noErr);
}
static void katEndTable(Parse *pParse, Token *pCons, Token *pEnd, u32 tabOpts, Select *pSelect){
  if( KAT_DDL(pParse) ){ sqlite3EndTable(pParse, pCons, pEnd, tabOpts, pSelect); return; }
  recCall("sqlite3EndTable");
  recTok("pCons", pCons);
  recTok("pEnd", pEnd);
  recInt("tabOpts", (int)tabOpts);
  recSelect("pSelect", pSelect);
}
static void katAddColumn(Parse *pParse, Token sName, Token sType){
  if( KAT_DDL(pParse) ){ sqlite3AddColumn(pParse, sName, sType); return; }
  recCall("sqlite3AddColumn");
  recTok("sName", &sName);
  recTok("sType", &sType);
}
static void katAddDefaultValue(Parse *pParse, Expr *pExpr, const char *zStart, const char *zEnd){
  if( KAT_DDL(pParse) ){ sqlite3AddDefaultValue(pParse, pExpr, zStart, zEnd); return; }
  recCall("sqlite3AddDefaultValue");
  recExpr("pExpr", pExpr);
  recSpan("span", zStart, zEnd);
  sqlite3ExprDelete(pParse->db, pExpr);
}
static void katAddNotNull(Parse *pParse, int onError){
  if( KAT_DDL(pParse) ){ sqlite3AddNotNull(pParse, onError); return; }
  recCall("sqlite3AddNotNull");
  recInt("onError", onError);
}
static void katAddPrimaryKey(Parse *pParse, ExprList *pList, int onError, int autoInc, int sortOrder){
  if( KAT_DDL(pParse) ){ sqlite3AddPrimaryKey(pParse, pList, onError, autoInc, sortOrder); return; }
  recCall("sqlite3AddPrimaryKey");
  recExprList("pList", pList);
  recInt("onError", onError);
  recInt("autoInc", autoInc);
  recInt("sortOrder", sortOrder);
  sqlite3ExprListDelete(pParse->db, pList);
}
static void katCreateIndex(Parse *pParse, Token *pName1, Token *pName2, SrcList *pTblName, ExprList *pList,
                           int onError, Token *pStart, Expr *pPIWhere, int sortOrder, int ifNotExist, u8 idxType){
  if( KAT_DDL(pParse) ){
    sqlite3CreateIndex(pParse, pName1, pName2, pTblName, pList, onError, pStart, pPIWhere, sortOrder,
      ifNotExist, idxType);
    return;
  }
  recCall("sqlite3CreateIndex");
  recTok("pName1", pName1);
  recTok("pName2", pName2);
  recSrcList("pTblName", pTblName);
  recExprList("pList", pList);
  recInt("onError", onError);
  recTok("pStart", pStart);
  recExpr("pPIWhere", pPIWhere);
  recInt("sortOrder", sortOrder);
  recInt("ifNotExist", ifNotExist);
  recInt("idxType", idxType);
  sqlite3SrcListDelete(pParse->db, pTblName);
  sqlite3ExprListDelete(pParse->db, pList);
  sqlite3ExprDelete(pParse->db, pPIWhere);
}
static void katAddCheckConstraint(Parse *pParse, Expr *pCheckExpr, const char *zStart, const char *zEnd){
  if( KAT_DDL(pParse) ){ sqlite3AddCheckConstraint(pParse, pCheckExpr, zStart, zEnd); return; }
  recCall("sqlite3AddCheckConstraint");
  recExpr("pCheckExpr", pCheckExpr);
  recSpan("span", zStart, zEnd);
  sqlite3ExprDelete(pParse->db, pCheckExpr);
}
static void katCreateForeignKey(Parse *pParse, ExprList *pFromCol, Token *pTo, ExprList *pToCol, int flags){
  if( KAT_DDL(pParse) ){ sqlite3CreateForeignKey(pParse, pFromCol, pTo, pToCol, flags); return; }
  recCall("sqlite3CreateForeignKey");
  recExprList("pFromCol", pFromCol);
  recTok("pTo", pTo);
  recExprList("pToCol", pToCol);
  recInt("flags", flags);
  sqlite3ExprListDelete(pParse->db, pFromCol);
  sqlite3ExprListDelete(pParse->db, pToCol);
}
static void katDeferForeignKey(Parse *pParse, int isDeferred){
  if( KAT_DDL(pParse) ){ sqlite3DeferForeignKey(pParse, isDeferred); return; }
  recCall("sqlite3DeferForeignKey");
  recInt("isDeferred", isDeferred);
}
static void katAddCollateType(Parse *pParse, Token *pToken){
  if( KAT_DDL(pParse) ){ sqlite3AddCollateType(pParse, pToken); return; }
  recCall("sqlite3AddCollateType");
  recTok("pToken", pToken);
}
static void katAddGenerated(Parse *pParse, Expr *pExpr, Token *pType){
  if( KAT_DDL(pParse) ){ sqlite3AddGenerated(pParse, pExpr, pType); return; }
  recCall("sqlite3AddGenerated");
  recExpr("pExpr", pExpr);
  recTok("pType", pType);
  sqlite3ExprDelete(pParse->db, pExpr);
}
static void katDropTable(Parse *pParse, SrcList *pName, int isView, int noErr){
  if( KAT_DDL(pParse) ){ sqlite3DropTable(pParse, pName, isView, noErr); return; }
  recCall("sqlite3DropTable");
  recSrcList("pName", pName);
  recInt("isView", isView);
  recInt("noErr", noErr);
  sqlite3SrcListDelete(pParse->db, pName);
}
static void katCreateView(Parse *pParse, Token *pBegin, Token *pName1, Token *pName2, ExprList *pCNames,
                          Select *pSelect, int isTemp, int noErr){
  if( KAT_DDL(pParse) ){
    sqlite3CreateView(pParse, pBegin, pName1, pName2, pCNames, pSelect, isTemp, noErr);
    return;
  }
  recCall("sqlite3CreateView");
  recTok("pBegin", pBegin);
  recTok("pName1", pName1);
  recTok("pName2", pName2);
  recExprList("pCNames", pCNames);
  recSelect("pSelect", pSelect);
  recInt("isTemp", isTemp);
  recInt("noErr", noErr);
  sqlite3SelectDelete(pParse->db, pSelect);
  sqlite3ExprListDelete(pParse->db, pCNames);
}
/* The resolve oracle (ast.c resolve): while katResolve is set, the hook of sqlite3Select does what sqlite3Select
** starts with, the authorizer's SQLITE_SELECT check and sqlite3SelectPrep, before it records the SELECT: the
** record is then the expanded and resolved tree. */
static int katResolve = 0;

/* The authorizer of the resolve oracle. It records each call in the record of the statement, and answers by
** name, whatever the table: reading a column named "secret" is denied, one named "hidden" is ignored, and one
** named "badrc" gets a code that is none of the three; so do the functions upper, lower and hex. With
** katAuthMode 2 a SELECT is denied, with 3 it gets the bad code. Whatever else has the name "denied" is denied, and
** with katAuthMode 4 inserting into and deleting from the schema tables. */
static int katAuthMode = 0;
static const char *katAuthStr(const char *z){ return z ? z : "!"; }
static int katAuth(void *pArg, int code, const char *z1, const char *z2, const char *z3, const char *z4){
  int rc = SQLITE_OK;
  (void)pArg;
  if( code==SQLITE_READ && z2 ){
    if( strcmp(z2, "secret")==0 ) rc = SQLITE_DENY;
    else if( strcmp(z2, "hidden")==0 ) rc = SQLITE_IGNORE;
    else if( strcmp(z2, "badrc")==0 ) rc = 99;
  }else if( code==SQLITE_FUNCTION && z2 ){
    if( strcmp(z2, "upper")==0 ) rc = SQLITE_DENY;
    else if( strcmp(z2, "lower")==0 ) rc = SQLITE_IGNORE;
    else if( strcmp(z2, "hex")==0 ) rc = 99;
  }else if( code==SQLITE_SELECT ){
    if( katAuthMode==2 ) rc = SQLITE_DENY;
    if( katAuthMode==3 ) rc = 99;
  }else if( (z1 && strcmp(z1, "denied")==0) || (z2 && strcmp(z2, "denied")==0) ){
    rc = SQLITE_DENY;
  }else if( katAuthMode==4 && (code==SQLITE_INSERT || code==SQLITE_DELETE) && strncmp(z1, "sqlite_", 7)==0 ){
    rc = SQLITE_DENY;
  }
  printf("  auth %d %s %s %s %s -> %d\n", code, katAuthStr(z1), katAuthStr(z2), katAuthStr(z3), katAuthStr(z4), rc);
  return rc;
}

/* The codegen oracle's program for a SELECT that sqlite3SelectPrep has prepared: a loop over the rows of each
** table of its FROM clause, the outer table first, in which the WHERE clause is coded with sqlite3ExprIfFalse
** (or sqlite3ExprIfTrue, katCodegenMode bit 1) and the result columns with sqlite3ExprCodeExprList, flags
** SQLITE_ECEL_DUP (or SQLITE_ECEL_FACTOR, bit 2), into an OP_ResultRow; bit 16 then records what
** sqlite3FirstAvailableRegister answers. A SELECT that is not that simple (a compound, an aggregate, a window,
** GROUP BY, HAVING, ORDER BY, LIMIT, DISTINCT, a FROM term that is not a table with a rowid, an outer join) is
** recorded as skipped and not coded. With bit 8, the SELECT is analyzed (katExprAnalysis) instead, and with bit
** 64 its WHERE clause (katWhereAnalysis). */

/* The codegen oracle's analysis of a prepared SELECT (katCodegenMode bit 8, in place of coding it): expr.c's
** analysis functions on its result columns and on the terms of its WHERE clause (which holds the ON clauses
** of its joins once prepared), one line each:
**   "a h N": sqlite3SelectExprHeight;
**   "a c<i>" or "a w<i>": "f" sqlite3ExprNeedsNoAffinityChange for the
**     affinities BLOB to REAL, "g" sqlite3ExprIsConstantOrGroupBy (with a GROUP BY), then for each FROM item:
**     "t" sqlite3ExprIsTableConstant without and with subqueries allowed, "n" sqlite3ExprImpliesNonNullRow
**     with isRJ 0 and 1, "x" sqlite3ExprCoveredByIndex for each index of its table, and for a WHERE term
**     "o" sqlite3ExprIsSingleTableConstraint without and with subqueries allowed;
**   "a i<i>": sqlite3ExprImpliesExpr of expression i (the columns, then the terms) and each, with iTab -1 and
**     with the cursor of the first FROM item;
**   "a n": sqlite3ExprImpliesNonNullRow of the whole WHERE clause, for each FROM item, isRJ 0 and 1. */
static int sqlite3ExprIsTableConstant(Expr*, int, int);
static void katAnalyzeExpr(Parse *pParse, Select *p, char cTag, int iExpr, Expr *pE, int isTerm){
  SrcList *pSrc = p->pSrc;
  int nSrc = pSrc ? pSrc->nSrc : 0;
  int k, aff;
  printf("  a %c%d f", cTag, iExpr);
  for(aff=SQLITE_AFF_BLOB; aff<=SQLITE_AFF_REAL; aff++) printf("%d", sqlite3ExprNeedsNoAffinityChange(pE, (char)aff));
  if( p->pGroupBy ) printf(" g%d", sqlite3ExprIsConstantOrGroupBy(pParse, pE, p->pGroupBy)!=0);
  for(k=0; k<nSrc; k++){
    SrcItem *pItem = &pSrc->a[k];
    Index *pIdx;
    printf(" | t%d%d n%d%d x", sqlite3ExprIsTableConstant(pE, pItem->iCursor, 0)!=0,
           sqlite3ExprIsTableConstant(pE, pItem->iCursor, 1)!=0, sqlite3ExprImpliesNonNullRow(pE, pItem->iCursor, 0),
           sqlite3ExprImpliesNonNullRow(pE, pItem->iCursor, 1));
    for(pIdx=pItem->pTab ? pItem->pTab->pIndex : 0; pIdx; pIdx=pIdx->pNext){
      printf("%d", sqlite3ExprCoveredByIndex(pE, pItem->iCursor, pIdx));
    }
    if( isTerm ){
      printf(" o%d%d", sqlite3ExprIsSingleTableConstraint(pE, pSrc, k, 0)!=0,
             sqlite3ExprIsSingleTableConstraint(pE, pSrc, k, 1)!=0);
    }
  }
  printf("\n");
}
static void katExprAnalysis(Parse *pParse, Select *p){
  Expr *aE[64];
  int nCol = 0, nE = 0, i, j, k;
  int nSrc = p->pSrc ? p->pSrc->nSrc : 0;
  printf("  a h %d\n", sqlite3SelectExprHeight(p));
  for(i=0; i<p->pEList->nExpr && nE<64; i++) aE[nE++] = p->pEList->a[i].pExpr;
  nCol = nE;
  /* The terms of the WHERE clause: the operands of its top-level ANDs, left to right */
  if( p->pWhere ){
    Expr *aStack[64];
    int nStack = 0;
    aStack[nStack++] = p->pWhere;
    while( nStack>0 && nE<64 ){
      Expr *pX = aStack[--nStack];
      if( pX->op==TK_AND && nStack<62 ){
        aStack[nStack++] = pX->pRight;
        aStack[nStack++] = pX->pLeft;
      }else{
        aE[nE++] = pX;
      }
    }
  }
  for(i=0; i<nE; i++){
    katAnalyzeExpr(pParse, p, i<nCol ? 'c' : 'w', i<nCol ? i : i-nCol, aE[i], i>=nCol);
  }
  for(i=0; i<nE; i++){
    printf("  a i%d ", i);
    for(j=0; j<nE; j++) printf("%d", sqlite3ExprImpliesExpr(pParse, aE[i], aE[j], -1));
    if( nSrc>0 ){
      printf(" ");
      for(j=0; j<nE; j++) printf("%d", sqlite3ExprImpliesExpr(pParse, aE[i], aE[j], p->pSrc->a[0].iCursor));
    }
    printf("\n");
  }
  if( p->pWhere ){
    printf("  a n");
    for(k=0; k<nSrc; k++){
      printf(" %d%d", sqlite3ExprImpliesNonNullRow(p->pWhere, p->pSrc->a[k].iCursor, 0),
             sqlite3ExprImpliesNonNullRow(p->pWhere, p->pSrc->a[k].iCursor, 1));
    }
    printf("\n");
  }
}

/* The codegen oracle's dump of the analysis of a SELECT's WHERE clause (katCodegenMode bit 64, in place of coding
** it): the steps of sqlite3WhereBegin up to sqlite3WhereAddLimit (the mask set, sqlite3WhereSplit,
** sqlite3WhereTabFuncArgs, sqlite3WhereExprAnalyze), then each WhereClause, its terms and the clauses of their
** OR and AND subterms:
**   "c <path> op hasOr nTerm nBase"
**   "t <path>.<i> wtFlags eOperator nChild iParent leftCursor leftColumn iField prereqRight prereqAll truthProb
**      eMatchOp <expression>", leftColumn and iField "-" for a term with an OR or AND subclause;
**   "o <path>.<i> indexable" for an OR term, whose subclause's path is <path>.<i>o (an AND subterm's <path>.<i>a);
**   "m <expmask of the program>".
** An expression is written "(op flags iTable iColumn w token-or-value left right [list] S)". */
static void katSerHex(const char *z){
  size_t i, n = strlen(z);
  if( n==0 ){ printf("-"); return; }
  for(i=0; i<n; i++) printf("%02x", (unsigned char)z[i]);
}
static void katSerExpr(Expr *p){
  if( p==0 ){ printf("-"); return; }
  printf("(%d %x %d %d %d ", p->op, p->flags, p->iTable, p->iColumn, p->w.iJoin);
  if( ExprHasProperty(p, EP_IntValue) ){
    printf("#%d", p->u.iValue);
  }else if( p->u.zToken ){
    printf(":"); katSerHex(p->u.zToken);
  }else{
    printf("!");
  }
  if( !ExprHasProperty(p, EP_TokenOnly) ){
    printf(" "); katSerExpr(p->pLeft);
    printf(" "); katSerExpr(p->pRight);
    if( ExprUseXSelect(p) ){
      printf(" S");
    }else if( p->x.pList ){
      int i;
      printf(" [");
      for(i=0; i<p->x.pList->nExpr; i++){ if( i ) printf(" "); katSerExpr(p->x.pList->a[i].pExpr); }
      printf("]");
    }
  }
  printf(")");
}
static void katDumpWhereClause(WhereClause *pWC, const char *zPath){
  int i;
  printf("  c %s %d %d %d %d\n", zPath, pWC->op, pWC->hasOr, pWC->nTerm, pWC->nBase);
  for(i=0; i<pWC->nTerm; i++){
    WhereTerm *pT = &pWC->a[i];
    char zSub[200];
    printf("  t %s.%d %x %x %d %d %d ", zPath, i, pT->wtFlags, pT->eOperator, pT->nChild, pT->iParent,
           pT->leftCursor);
    if( pT->wtFlags & (TERM_ORINFO|TERM_ANDINFO) ){
      printf("- -");
    }else{
      printf("%d %d", pT->u.x.leftColumn, pT->u.x.iField);
    }
    printf(" %llx %llx %d %d ", (unsigned long long)pT->prereqRight, (unsigned long long)pT->prereqAll,
           pT->truthProb, pT->eMatchOp);
    katSerExpr(pT->pExpr);
    printf("\n");
    if( pT->wtFlags & TERM_ORINFO ){
      printf("  o %s.%d %llx\n", zPath, i, (unsigned long long)pT->u.pOrInfo->indexable);
      snprintf(zSub, sizeof(zSub), "%s.%do", zPath, i);
      katDumpWhereClause(&pT->u.pOrInfo->wc, zSub);
    }else if( pT->wtFlags & TERM_ANDINFO ){
      snprintf(zSub, sizeof(zSub), "%s.%da", zPath, i);
      katDumpWhereClause(&pT->u.pAndInfo->wc, zSub);
    }
  }
}
static void katWhereAnalysis(Parse *pParse, Select *p){
  sqlite3 *db = pParse->db;
  SrcList *pTabList = p->pSrc;
  int nSrc = pTabList ? pTabList->nSrc : 0;
  WhereInfo *pWInfo;
  WhereMaskSet *pMaskSet;
  Vdbe *v = sqlite3GetVdbe(pParse);
  int ii;
  if( v==0 ) return;
  pWInfo = sqlite3DbMallocZero(db, sizeof(WhereInfo));
  if( pWInfo==0 ) return;
  pWInfo->pParse = pParse;
  pWInfo->pTabList = pTabList;
  pWInfo->pSelect = p;
  pMaskSet = &pWInfo->sMaskSet;
  pMaskSet->n = 0;
  pMaskSet->ix[0] = -99;
  sqlite3WhereClauseInit(&pWInfo->sWC, pWInfo);
  sqlite3WhereSplit(&pWInfo->sWC, p->pWhere, TK_AND);
  if( nSrc>0 ){
    ii = 0;
    do{
      createMask(pMaskSet, pTabList->a[ii].iCursor);
      sqlite3WhereTabFuncArgs(pParse, &pTabList->a[ii], &pWInfo->sWC);
    }while( (++ii)<nSrc );
  }
  sqlite3WhereExprAnalyze(pTabList, &pWInfo->sWC);
  if( p->pLimit ){
    sqlite3WhereAddLimit(&pWInfo->sWC, p);
  }
  katDumpWhereClause(&pWInfo->sWC, "w");
  printf("  m %x\n", v->expmask);
  sqlite3WhereClauseClear(&pWInfo->sWC);
  sqlite3DbFree(db, pWInfo);
}

/* The plan of the query planner (mode 128): sqlite3WhereBegin calls katWherePlanHook (patch-ast.py) once it
** has chosen the loops and before it opens the tables, and the hook, while katWherePlanOn is set, records
** the plan: a "W" line of the WhereInfo, an "l" line per level with its loop, an "a" line per loop in
** pWInfo->pLoops (every loop considered and kept), then the WHERE clause as mode 64 does. A loop is
** "iTab iSortIdx rSetup rRun nOut wsFlags prereq maskSelf nLTerm nSkip nEq nBtm nTop nDistinctCol index terms",
** each term its position in pWInfo->sWC (or - for a skip-scan column, ? if not there). */
static int katWherePlanOn = 0;
static unsigned katWherePlanFlags = 0;
static int katWherePlanNQ = 0;
/* The paths wherePathSolver ends with (patch-ast.py), while the plan is recorded: a "P" line with nRowEst and
** their number, then a "q" line per path, "maskLoop revLoop nRow rCost rUnsorted isOrdered" and the position
** in pWInfo->pLoops of each of its loops. */
static void katPathHook(WhereInfo *pWInfo, LogEst nRowEst, WherePath *aPath, int nPath){
  int ii, i;
  if( !katWherePlanOn ) return;
  printf("  P %d %d\n", nRowEst, nPath);
  for(ii=0; ii<nPath; ii++){
    WherePath *p = &aPath[ii];
    printf("  q %d %llx %llx %d %d %d %d", ii, (unsigned long long)p->maskLoop, (unsigned long long)p->revLoop,
           p->nRow, p->rCost, p->rUnsorted, p->isOrdered);
    for(i=0; i<pWInfo->nLevel; i++){
      WhereLoop *pL;
      int k = 0;
      for(pL=pWInfo->pLoops; pL && pL!=p->aLoop[i]; pL=pL->pNextLoop) k++;
      printf(" %d", pL ? k : -1);
    }
    printf("\n");
  }
}
static void katDumpLoop(WhereInfo *pWInfo, WhereLoop *p){
  int i;
  printf("%d %d %d %d %d %x %llx %llx %d %d %d %d %d %d %s", p->iTab, p->iSortIdx, p->rSetup, p->rRun, p->nOut,
         p->wsFlags, (unsigned long long)p->prereq, (unsigned long long)p->maskSelf, p->nLTerm, p->nSkip,
         p->u.btree.nEq, p->u.btree.nBtm, p->u.btree.nTop, p->u.btree.nDistinctCol,
         p->u.btree.pIndex ? p->u.btree.pIndex->zName : "-");
  for(i=0; i<p->nLTerm; i++){
    WhereTerm *pT = p->aLTerm[i];
    int k;
    if( pT==0 ){
      printf(" -");
      continue;
    }
    for(k=0; k<pWInfo->sWC.nTerm && &pWInfo->sWC.a[k]!=pT; k++){}
    if( k<pWInfo->sWC.nTerm ) printf(" %d", k); else printf(" ?");
  }
  printf("\n");
}
static void katWherePlanHook(WhereInfo *pWInfo){
  int i;
  WhereLoop *p;
  if( !katWherePlanOn ) return;
  katWherePlanOn = 0;
  printf("  W %d %d %d %x %d %d %d %llx %d %d\n", pWInfo->nLevel, pWInfo->nOBSat, pWInfo->eDistinct,
         pWInfo->wctrlFlags, pWInfo->bOrderedInnerLoop, pWInfo->sorted, pWInfo->nRowOut,
         (unsigned long long)pWInfo->revMask, pWInfo->eOnePass, pWInfo->pParse->nQueryLoop);
  for(i=0; i<pWInfo->nLevel; i++){
    printf("  l %d %d %d ", i, pWInfo->a[i].iFrom, pWInfo->a[i].iTabCur);
    katDumpLoop(pWInfo, pWInfo->a[i].pWLoop);
  }
  for(i=0, p=pWInfo->pLoops; p; p=p->pNextLoop, i++){
    printf("  a %d ", i);
    katDumpLoop(pWInfo, p);
  }
  katDumpWhereClause(&pWInfo->sWC, "w");
}
/* Plans the SELECT with sqlite3WhereBegin as sqlite3Select would: GROUP BY (WHERE_GROUPBY, and
** WHERE_SORTBYGROUP with an ORDER BY too) or else ORDER BY, WHERE_WANT_DISTINCT for DISTINCT, WHERE_USE_LIMIT
** with the LogEst of a positive integer LIMIT, and the flags given in the statement ("*{hex}"); with
** WHERE_ONEPASS_DESIRED, the next cursor as the first index cursor. "*{hex,n}" plans it as if inside loops
** that run LogEst n times (pParse->nQueryLoop, as for a subquery). Then sqlite3WhereEnd, and the program,
** registers, cursors, labels, constants and schema cookies coded since are dropped: the port codes the loops
** with E16 s3. */
static void katWherePlan(Parse *pParse, Select *p){
  Vdbe *v = sqlite3GetVdbe(pParse);
  ExprList *pOrderBy = p->pOrderBy;
  u16 wctrlFlags = (u16)katWherePlanFlags;
  int iAuxArg = 0, i, nOp0, nMem0, nTab0, nLabel0, nConst0;
  IndexedExpr *pIdxEpr0, *pIdxPartExpr0;
  yDbMask cookieMask0, writeMask0;
  WhereInfo *pWInfo;
  if( v==0 ) return;
  if( p->pGroupBy ){
    pOrderBy = p->pGroupBy;
    wctrlFlags |= WHERE_GROUPBY;
    if( p->pOrderBy ) wctrlFlags |= WHERE_SORTBYGROUP;
  }
  if( p->selFlags & SF_Distinct ) wctrlFlags |= WHERE_WANT_DISTINCT;
  if( p->pLimit ){
    int n;
    if( sqlite3ExprIsInteger(p->pLimit->pLeft, &n) && n>0 ){
      wctrlFlags |= WHERE_USE_LIMIT;
      iAuxArg = sqlite3LogEst((u64)n);
    }
  }
  if( wctrlFlags & WHERE_ONEPASS_DESIRED ) iAuxArg = pParse->nTab;
  nOp0 = v->nOp;
  nMem0 = pParse->nMem;
  nTab0 = pParse->nTab;
  nLabel0 = pParse->nLabel;
  nConst0 = pParse->pConstExpr ? pParse->pConstExpr->nExpr : 0;
  pIdxEpr0 = pParse->pIdxEpr;
  pIdxPartExpr0 = pParse->pIdxPartExpr;
  cookieMask0 = pParse->cookieMask;
  writeMask0 = pParse->writeMask;
  pParse->nQueryLoop = (LogEst)katWherePlanNQ;
  katWherePlanOn = 1;
  pWInfo = sqlite3WhereBegin(pParse, p->pSrc, p->pWhere, pOrderBy, p->pEList, p, wctrlFlags, iAuxArg);
  katWherePlanOn = 0;
  if( pWInfo ) sqlite3WhereEnd(pWInfo);
  v->nOp = nOp0;
  pParse->nMem = nMem0;
  pParse->nTab = nTab0;
  pParse->nLabel = nLabel0;
  if( pParse->pConstExpr ) pParse->pConstExpr->nExpr = nConst0;
  pParse->pIdxEpr = pIdxEpr0;
  pParse->pIdxPartExpr = pIdxPartExpr0;
  pParse->nQueryLoop = 0;
  pParse->cookieMask = cookieMask0;
  pParse->writeMask = writeMask0;
  DbMaskZero(v->btreeMask);
  v->lockMask = 0;
}

/* The whole query through the code generator of where.c (mode 256, "^" or "^{hex,n}"): sqlite3WhereBegin with
** the flags and iAuxArg katWherePlan gives it, the result columns coded with sqlite3ExprCodeExprList (flags
** SQLITE_ECEL_DUP) into an OP_ResultRow, then sqlite3WhereEnd; the program is kept. With an ORDER BY, GROUP BY
** or DISTINCT the rows are as the loops give them: what sorts them or groups them is select.c's (E15). */
static void katWhereCode(Parse *pParse, Select *p){
  Vdbe *v = sqlite3GetVdbe(pParse);
  ExprList *pOrderBy = p->pOrderBy;
  ExprList *pEList = p->pEList;
  u16 wctrlFlags = (u16)katWherePlanFlags;
  int iAuxArg = 0, regResult;
  WhereInfo *pWInfo;
  if( v==0 ) return;
  if( p->pGroupBy ){
    pOrderBy = p->pGroupBy;
    wctrlFlags |= WHERE_GROUPBY;
    if( p->pOrderBy ) wctrlFlags |= WHERE_SORTBYGROUP;
  }
  if( p->selFlags & SF_Distinct ) wctrlFlags |= WHERE_WANT_DISTINCT;
  if( p->pLimit ){
    int n;
    if( sqlite3ExprIsInteger(p->pLimit->pLeft, &n) && n>0 ){
      wctrlFlags |= WHERE_USE_LIMIT;
      iAuxArg = sqlite3LogEst((u64)n);
    }
  }
  if( wctrlFlags & WHERE_ONEPASS_DESIRED ) iAuxArg = pParse->nTab;
  sqlite3VdbeSetNumCols(v, pEList->nExpr);
  pParse->nQueryLoop = (LogEst)katWherePlanNQ;
  pWInfo = sqlite3WhereBegin(pParse, p->pSrc, p->pWhere, pOrderBy, pEList, p, wctrlFlags, iAuxArg);
  if( pWInfo==0 ) return;
  regResult = pParse->nMem+1;
  pParse->nMem += pEList->nExpr;
  sqlite3ExprCodeExprList(pParse, pEList, regResult, 0, SQLITE_ECEL_DUP);
  sqlite3VdbeAddOp2(v, OP_ResultRow, regResult, pEList->nExpr);
  sqlite3WhereEnd(pWInfo);
}

static void katCodegenSelect(Parse *pParse, Select *p){
  Vdbe *v;
  SrcList *pSrc = p->pSrc;
  ExprList *pEList = p->pEList;
  int i, nSrc, iCont, regResult;
  int aTop[64];
  nSrc = pSrc ? pSrc->nSrc : 0;
  if( katCodegenMode & 8 ){
    katExprAnalysis(pParse, p);
    return;
  }
  if( katCodegenMode & 64 ){
    katWhereAnalysis(pParse, p);
    return;
  }
  if( katCodegenMode & 128 ){
    katWherePlan(pParse, p);
    return;
  }
  if( katCodegenMode & 256 ){
    katWhereCode(pParse, p);
    return;
  }
  if( p->pPrior || (p->selFlags & (SF_Aggregate|SF_Distinct)) || p->pWin || p->pGroupBy || p->pHaving
   || p->pOrderBy || p->pLimit || nSrc>64 ){
    printf("  skip select\n");
    return;
  }
  for(i=0; i<nSrc; i++){
    SrcItem *pItem = &pSrc->a[i];
    if( pItem->pSelect || pItem->pTab==0 || IsView(pItem->pTab) || IsVirtual(pItem->pTab) || !HasRowid(pItem->pTab)
     || (pItem->fg.jointype & (JT_LEFT|JT_RIGHT))!=0 ){
      printf("  skip from %d\n", i);
      return;
    }
  }
  v = sqlite3GetVdbe(pParse);
  if( v==0 ) return;
  sqlite3VdbeSetNumCols(v, pEList->nExpr);
  for(i=0; i<nSrc; i++){
    SrcItem *pItem = &pSrc->a[i];
    Table *pTab = pItem->pTab;
    int iDb = sqlite3SchemaToIndex(pParse->db, pTab->pSchema);
    sqlite3CodeVerifySchema(pParse, iDb);
    sqlite3VdbeAddOp4Int(v, OP_OpenRead, pItem->iCursor, pTab->tnum, iDb, pTab->nNVCol);
  }
  for(i=0; i<nSrc; i++){
    aTop[i] = sqlite3VdbeAddOp1(v, OP_Rewind, pSrc->a[i].iCursor);
  }
  iCont = sqlite3VdbeMakeLabel(pParse);
  if( p->pWhere ){
    if( katCodegenMode & 1 ){
      int iRow = sqlite3VdbeMakeLabel(pParse);
      sqlite3ExprIfTrue(pParse, p->pWhere, iRow, 0);
      sqlite3VdbeGoto(v, iCont);
      sqlite3VdbeResolveLabel(v, iRow);
    }else{
      sqlite3ExprIfFalse(pParse, p->pWhere, iCont, SQLITE_JUMPIFNULL);
    }
  }
  regResult = pParse->nMem+1;
  pParse->nMem += pEList->nExpr;
  sqlite3ExprCodeExprList(pParse, pEList, regResult, 0, (katCodegenMode & 2) ? SQLITE_ECEL_FACTOR : SQLITE_ECEL_DUP);
  sqlite3VdbeAddOp2(v, OP_ResultRow, regResult, pEList->nExpr);
  sqlite3VdbeResolveLabel(v, iCont);
  for(i=nSrc-1; i>=0; i--){
    sqlite3VdbeAddOp2(v, OP_Next, pSrc->a[i].iCursor, aTop[i]+1);
    sqlite3VdbeJumpHere(v, aTop[i]);
  }
  if( katCodegenMode & 16 ){
    /* The registers free past the factored constants, which also forgets the temporary registers */
    int iMid = pParse->nMem/2 + 1;
    printf("  a r %d", sqlite3FirstAvailableRegister(pParse, 1));
    printf(" %d %d\n", sqlite3FirstAvailableRegister(pParse, iMid), pParse->nMem);
  }
}

static int katSelect(Parse *pParse, Select *p, SelectDest *pDest){
  if( KAT_PASS(pParse) || (katCodegenMode & 4096) ) return sqlite3Select(pParse, p, pDest);
  recCall("sqlite3Select");
  if( (katResolve || katCodegen) && p!=0 && pParse->nErr==0
   && sqlite3AuthCheck(pParse, SQLITE_SELECT, 0, 0, 0)==SQLITE_OK ){
    sqlite3SelectPrep(pParse, p, 0);
    if( katCodegen && pParse->nErr==0 ) katCodegenSelect(pParse, p);
  }
  if( katCodegen ) return 0;
  recSelect("p", p);
  recInt("eDest", pDest->eDest);
  return 0;
}
static void katDeleteFrom(Parse *pParse, SrcList *pTabList, Expr *pWhere, ExprList *pOrderBy, Expr *pLimit){
  if( KAT_PASS(pParse) || (katCodegenMode & 32768) ){
    sqlite3DeleteFrom(pParse, pTabList, pWhere, pOrderBy, pLimit);
    return;
  }
  recCall("sqlite3DeleteFrom");
  recSrcList("pTabList", pTabList);
  recExpr("pWhere", pWhere);
  recExprList("pOrderBy", pOrderBy);
  recExpr("pLimit", pLimit);
  recWith("pParse->pWith", pParse->pWith);
  sqlite3SrcListDelete(pParse->db, pTabList);
  sqlite3ExprDelete(pParse->db, pWhere);
  sqlite3ExprListDelete(pParse->db, pOrderBy);
  sqlite3ExprDelete(pParse->db, pLimit);
}
static void katUpdate(Parse *pParse, SrcList *pTabList, ExprList *pChanges, Expr *pWhere, int onError,
                      ExprList *pOrderBy, Expr *pLimit, Upsert *pUpsert){
  if( KAT_PASS(pParse) || (katCodegenMode & 32768) ){
    sqlite3Update(pParse, pTabList, pChanges, pWhere, onError, pOrderBy, pLimit, pUpsert);
    return;
  }
  recCall("sqlite3Update");
  recSrcList("pTabList", pTabList);
  recExprList("pChanges", pChanges);
  recExpr("pWhere", pWhere);
  recInt("onError", onError);
  recExprList("pOrderBy", pOrderBy);
  recExpr("pLimit", pLimit);
  recUpsert("pUpsert", pUpsert);
  recWith("pParse->pWith", pParse->pWith);
  sqlite3SrcListDelete(pParse->db, pTabList);
  sqlite3ExprListDelete(pParse->db, pChanges);
  sqlite3ExprDelete(pParse->db, pWhere);
  sqlite3ExprListDelete(pParse->db, pOrderBy);
  sqlite3ExprDelete(pParse->db, pLimit);
}
static void katInsert(Parse *pParse, SrcList *pTabList, Select *pSelect, IdList *pColumn, int onError,
                      Upsert *pUpsert){
  if( KAT_PASS(pParse) || (katCodegenMode & 32768) ){
    sqlite3Insert(pParse, pTabList, pSelect, pColumn, onError, pUpsert);
    return;
  }
  recCall("sqlite3Insert");
  recSrcList("pTabList", pTabList);
  recSelect("pSelect", pSelect);
  recIdList("pColumn", pColumn);
  recInt("onError", onError);
  recUpsert("pUpsert", pUpsert);
  recWith("pParse->pWith", pParse->pWith);
  sqlite3SrcListDelete(pParse->db, pTabList);
  sqlite3SelectDelete(pParse->db, pSelect);
  sqlite3IdListDelete(pParse->db, pColumn);
  if( pUpsert ) sqlite3UpsertDelete(pParse->db, pUpsert);
}
static void katAddReturning(Parse *pParse, ExprList *pList){
  if( KAT_PASS(pParse) || (katCodegenMode & 32768) ){ sqlite3AddReturning(pParse, pList); return; }
  recCall("sqlite3AddReturning");
  recExprList("pList", pList);
  sqlite3ExprListDelete(pParse->db, pList);
}
static void katDropIndex(Parse *pParse, SrcList *pName, int ifExists){
  if( KAT_DDL(pParse) ){ sqlite3DropIndex(pParse, pName, ifExists); return; }
  recCall("sqlite3DropIndex");
  recSrcList("pName", pName);
  recInt("ifExists", ifExists);
  sqlite3SrcListDelete(pParse->db, pName);
}
static void katVacuum(Parse *pParse, Token *pNm, Expr *pInto){
  if( KAT_PASS(pParse) ){ sqlite3Vacuum(pParse, pNm, pInto); return; }
  recCall("sqlite3Vacuum");
  recTok("pNm", pNm);
  recExpr("pInto", pInto);
  sqlite3ExprDelete(pParse->db, pInto);
}
static void katPragma(Parse *pParse, Token *pId1, Token *pId2, Token *pValue, int minusFlag){
  if( KAT_PASS(pParse) ){ sqlite3Pragma(pParse, pId1, pId2, pValue, minusFlag); return; }
  recCall("sqlite3Pragma");
  recTok("pId1", pId1);
  recTok("pId2", pId2);
  recTok("pValue", pValue);
  recInt("minusFlag", minusFlag);
}
static void katFinishTrigger(Parse *pParse, TriggerStep *pStepList, Token *pAll){
  if( KAT_DDL(pParse) ){ sqlite3FinishTrigger(pParse, pStepList, pAll); return; }
  recCall("sqlite3FinishTrigger");
  recTriggerSteps("pStepList", pStepList);
  recTok("pAll", pAll);
  sqlite3DeleteTriggerStep(pParse->db, pStepList);
}
static void katBeginTrigger(Parse *pParse, Token *pName1, Token *pName2, int tr_tm, int op, IdList *pColumns,
                            SrcList *pTableName, Expr *pWhen, int isTemp, int noErr){
  if( KAT_DDL(pParse) ){
    sqlite3BeginTrigger(pParse, pName1, pName2, tr_tm, op, pColumns, pTableName, pWhen, isTemp, noErr);
    return;
  }
  recCall("sqlite3BeginTrigger");
  recTok("pName1", pName1);
  recTok("pName2", pName2);
  recInt("tr_tm", tr_tm);
  recInt("op", op);
  recIdList("pColumns", pColumns);
  recSrcList("pTableName", pTableName);
  recExpr("pWhen", pWhen);
  recInt("isTemp", isTemp);
  recInt("noErr", noErr);
  sqlite3IdListDelete(pParse->db, pColumns);
  sqlite3SrcListDelete(pParse->db, pTableName);
  sqlite3ExprDelete(pParse->db, pWhen);
}
static void katDropTrigger(Parse *pParse, SrcList *pName, int noErr){
  if( KAT_DDL(pParse) ){ sqlite3DropTrigger(pParse, pName, noErr); return; }
  recCall("sqlite3DropTrigger");
  recSrcList("pName", pName);
  recInt("noErr", noErr);
  sqlite3SrcListDelete(pParse->db, pName);
}
static void katAttach(Parse *pParse, Expr *p, Expr *pDbname, Expr *pKey){
  if( KAT_PASS(pParse) ){ sqlite3Attach(pParse, p, pDbname, pKey); return; }
  recCall("sqlite3Attach");
  recExpr("p", p);
  recExpr("pDbname", pDbname);
  recExpr("pKey", pKey);
  sqlite3ExprDelete(pParse->db, p);
  sqlite3ExprDelete(pParse->db, pDbname);
  sqlite3ExprDelete(pParse->db, pKey);
}
static void katDetach(Parse *pParse, Expr *pDbname){
  if( KAT_PASS(pParse) ){ sqlite3Detach(pParse, pDbname); return; }
  recCall("sqlite3Detach");
  recExpr("pDbname", pDbname);
  sqlite3ExprDelete(pParse->db, pDbname);
}
static void katReindex(Parse *pParse, Token *pName1, Token *pName2){
  if( KAT_DDL(pParse) ){ sqlite3Reindex(pParse, pName1, pName2); return; }
  recCall("sqlite3Reindex");
  recTok("pName1", pName1);
  recTok("pName2", pName2);
}
/* The codegen oracle's mode 512 ("!") codes ANALYZE with the real sqlite3Analyze. */
static void katAnalyze(Parse *pParse, Token *pName1, Token *pName2){
  if( KAT_PASS(pParse) || (katCodegenMode & 512) ){ sqlite3Analyze(pParse, pName1, pName2); return; }
  recCall("sqlite3Analyze");
  recTok("pName1", pName1);
  recTok("pName2", pName2);
}
static void katAlterRenameTable(Parse *pParse, SrcList *pSrc, Token *pName){
  if( KAT_PASS(pParse) ){ sqlite3AlterRenameTable(pParse, pSrc, pName); return; }
  recCall("sqlite3AlterRenameTable");
  recSrcList("pSrc", pSrc);
  recTok("pName", pName);
  sqlite3SrcListDelete(pParse->db, pSrc);
}
static void katAlterFinishAddColumn(Parse *pParse, Token *pColDef){
  if( KAT_PASS(pParse) ){ sqlite3AlterFinishAddColumn(pParse, pColDef); return; }
  recCall("sqlite3AlterFinishAddColumn");
  recTok("pColDef", pColDef);
}
static void katAlterDropColumn(Parse *pParse, SrcList *pSrc, const Token *pName){
  if( KAT_PASS(pParse) ){ sqlite3AlterDropColumn(pParse, pSrc, pName); return; }
  recCall("sqlite3AlterDropColumn");
  recSrcList("pSrc", pSrc);
  recTok("pName", pName);
  sqlite3SrcListDelete(pParse->db, pSrc);
}
static void katAlterBeginAddColumn(Parse *pParse, SrcList *pSrc){
  if( KAT_PASS(pParse) ){ sqlite3AlterBeginAddColumn(pParse, pSrc); return; }
  recCall("sqlite3AlterBeginAddColumn");
  recSrcList("pSrc", pSrc);
  sqlite3SrcListDelete(pParse->db, pSrc);
}
static void katAlterRenameColumn(Parse *pParse, SrcList *pSrc, Token *pOld, Token *pNew){
  if( KAT_PASS(pParse) ){ sqlite3AlterRenameColumn(pParse, pSrc, pOld, pNew); return; }
  recCall("sqlite3AlterRenameColumn");
  recSrcList("pSrc", pSrc);
  recTok("pOld", pOld);
  recTok("pNew", pNew);
  sqlite3SrcListDelete(pParse->db, pSrc);
}
static void katVtabFinishParse(Parse *pParse, Token *pEnd){
  if( KAT_PASS(pParse) ){ sqlite3VtabFinishParse(pParse, pEnd); return; }
  recCall("sqlite3VtabFinishParse");
  recTok("pEnd", pEnd);
}
static void katVtabBeginParse(Parse *pParse, Token *pName1, Token *pName2, Token *pModuleName, int ifNotExists){
  if( KAT_PASS(pParse) ){ sqlite3VtabBeginParse(pParse, pName1, pName2, pModuleName, ifNotExists); return; }
  recCall("sqlite3VtabBeginParse");
  recTok("pName1", pName1);
  recTok("pName2", pName2);
  recTok("pModuleName", pModuleName);
  recInt("ifNotExists", ifNotExists);
}
static void katVtabArgInit(Parse *pParse){
  if( KAT_PASS(pParse) ){ sqlite3VtabArgInit(pParse); return; }
  recCall("sqlite3VtabArgInit");
}
static void katVtabArgExtend(Parse *pParse, Token *p){
  if( KAT_PASS(pParse) ){ sqlite3VtabArgExtend(pParse, p); return; }
  recCall("sqlite3VtabArgExtend");
  recTok("p", p);
}

/* sqlite3MultiValues, its UNION ALL way only, except in mode 4096 (see the comment at the top) */
static void katMultiValuesEnd(Parse *pParse, Select *pVal){
  if( KAT_PASS(pParse) || (katCodegenMode & 4096) ){ sqlite3MultiValuesEnd(pParse, pVal); return; }
  (void)pParse; (void)pVal;
}
static Select *katMultiValues(Parse *pParse, Select *pLeft, ExprList *pRow){
  if( KAT_PASS(pParse) || (katCodegenMode & 4096) ) return sqlite3MultiValues(pParse, pLeft, pRow);
  Select *pSelect = 0;
  int f = SF_Values | SF_MultiValue;
  if( pLeft->pSrc->nSrc ){
    katMultiValuesEnd(pParse, pLeft);
    f = SF_Values;
  }else if( pLeft->pPrior ){
    /* In this case set the SF_MultiValue flag only if it was set on pLeft */
    f = (f & pLeft->selFlags);
  }
  pSelect = sqlite3SelectNew(pParse, pRow, 0, 0, 0, 0, 0, f, 0);
  pLeft->selFlags &= ~SF_MultiValue;
  if( pSelect ){
    pSelect->op = TK_ALL;
    pSelect->pPrior = pLeft;
    pLeft = pSelect;
  }
  return pLeft;
}

/* ANALYZE's functions (patch-ast.py, change 5): while katStatLog is set, each call of stat_init, stat_push and
** stat_get is recorded, a line each, with its arguments and its result (ast.c statfn):
**   fi <id> <nCol> <nKeyCol> <nEst> <nLimit> <stat4 off>
**   fp <id> <iChng> <R> <result>
**   fg <id> <J> <result>
** id numbers the StatAccum objects in the order stat_init made them; R and the result are "!" for NULL,
** "i <n>" for an integer, "t <hex>" for text and "b <hex>" for a BLOB. */
static int katStatLog = 0;
static StatAccum *katStatObj[1024];
static int katStatNObj = 0;
static void katStatHex(const unsigned char *z, int n){
  int i;
  if( n==0 ){ printf("-"); return; }
  for(i=0; i<n; i++) printf("%02x", z[i]);
}
static void katStatValue(sqlite3_value *p){
  switch( sqlite3_value_type(p) ){
    case SQLITE_NULL: printf("!"); break;
    case SQLITE_INTEGER: printf("i %lld", sqlite3_value_int64(p)); break;
    case SQLITE_TEXT: {
      const unsigned char *z = sqlite3_value_text(p);
      printf("t ");
      katStatHex(z, sqlite3_value_bytes(p));
      break;
    }
    default: {
      const unsigned char *z = (const unsigned char*)sqlite3_value_blob(p);
      printf("b ");
      katStatHex(z, sqlite3_value_bytes(p));
      break;
    }
  }
}
static int katStatId(sqlite3_value *p){
  StatAccum *pAccum = (StatAccum*)sqlite3_value_blob(p);
  int i;
  for(i=katStatNObj-1; i>=0; i--){
    if( katStatObj[i]==pAccum ) return i;
  }
  return -1;
}
static void katStatInit(sqlite3_context *context, int argc, sqlite3_value **argv){
  sqlite3 *db = sqlite3_context_db_handle(context);
  statInit(context, argc, argv);
  if( katStatLog ){
    if( katStatNObj>=1024 ){
      fprintf(stderr, "ast statfn: too many stat_init calls\n");
      exit(1);
    }
    katStatObj[katStatNObj] = (StatAccum*)sqlite3_value_blob(context->pOut);
    printf("fi %d %d %d %lld %lld %d\n", katStatNObj, sqlite3_value_int(argv[0]), sqlite3_value_int(argv[1]),
           sqlite3_value_int64(argv[2]), sqlite3_value_int64(argv[3]), OptimizationDisabled(db, SQLITE_Stat4));
    katStatNObj++;
  }
}
static void katStatPush(sqlite3_context *context, int argc, sqlite3_value **argv){
  int id = katStatLog ? katStatId(argv[0]) : 0;
  statPush(context, argc, argv);
  if( katStatLog ){
    printf("fp %d %d ", id, sqlite3_value_int(argv[1]));
    katStatValue(argv[2]);
    printf(" ");
    katStatValue(context->pOut);
    printf("\n");
  }
}
static void katStatGet(sqlite3_context *context, int argc, sqlite3_value **argv){
  int id = katStatLog ? katStatId(argv[0]) : 0;
  statGet(context, argc, argv);
  if( katStatLog ){
    printf("fg %d %d ", id, sqlite3_value_int(argv[1]));
    katStatValue(context->pOut);
    printf("\n");
  }
}
