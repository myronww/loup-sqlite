/* The hooks of the AST oracle (oracle/kat/ast.c, decision 0006). patch-ast.py includes this file in its copy of
** the amalgamation just before yy_reduce, and makes the grammar's actions call these hooks in place of the code
** generators that the port has not reached yet. A hook records its call and its arguments as text, as the
** port's stubs do (packages/sqlite/util/treeview.lphc), and generates no code. sqlite3MultiValues always takes
** its UNION ALL way (the co-routine comes with E14), and sqlite3MultiValuesEnd then has nothing to do.
**
** The hooks own nothing: the actions free what they pass, as they do after the real calls, except where a real
** code generator takes ownership. Those hooks free what they were given.
**
** %p prints the order in which an object was first printed since the last recorded call, not its address
** (katPtrId, which the patched printf calls). */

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
static void katFinishCoding(Parse *pParse){
  recCall("sqlite3FinishCoding");
  /* Of what sqlite3FinishCoding does, the result code that ends the statement */
  if( pParse->nested ) return;
  if( pParse->nErr ) return;
  pParse->rc = SQLITE_DONE;
}
static void katBeginTransaction(Parse *pParse, int type){
  recCall("sqlite3BeginTransaction");
  recInt("type", type);
}
static void katEndTransaction(Parse *pParse, int eType){
  recCall("sqlite3EndTransaction");
  recInt("eType", eType);
}
static void katSavepoint(Parse *pParse, int op, Token *pName){
  recCall("sqlite3Savepoint");
  recInt("op", op);
  recTok("pName", pName);
}
static void katStartTable(Parse *pParse, Token *pName1, Token *pName2, int isTemp, int isView, int isVirtual,
                          int noErr){
  recCall("sqlite3StartTable");
  recTok("pName1", pName1);
  recTok("pName2", pName2);
  recInt("isTemp", isTemp);
  recInt("isView", isView);
  recInt("isVirtual", isVirtual);
  recInt("noErr", noErr);
}
static void katEndTable(Parse *pParse, Token *pCons, Token *pEnd, u32 tabOpts, Select *pSelect){
  recCall("sqlite3EndTable");
  recTok("pCons", pCons);
  recTok("pEnd", pEnd);
  recInt("tabOpts", (int)tabOpts);
  recSelect("pSelect", pSelect);
}
static void katAddColumn(Parse *pParse, Token sName, Token sType){
  recCall("sqlite3AddColumn");
  recTok("sName", &sName);
  recTok("sType", &sType);
}
static void katAddDefaultValue(Parse *pParse, Expr *pExpr, const char *zStart, const char *zEnd){
  recCall("sqlite3AddDefaultValue");
  recExpr("pExpr", pExpr);
  recSpan("span", zStart, zEnd);
  sqlite3ExprDelete(pParse->db, pExpr);
}
static void katAddNotNull(Parse *pParse, int onError){
  recCall("sqlite3AddNotNull");
  recInt("onError", onError);
}
static void katAddPrimaryKey(Parse *pParse, ExprList *pList, int onError, int autoInc, int sortOrder){
  recCall("sqlite3AddPrimaryKey");
  recExprList("pList", pList);
  recInt("onError", onError);
  recInt("autoInc", autoInc);
  recInt("sortOrder", sortOrder);
  sqlite3ExprListDelete(pParse->db, pList);
}
static void katCreateIndex(Parse *pParse, Token *pName1, Token *pName2, SrcList *pTblName, ExprList *pList,
                           int onError, Token *pStart, Expr *pPIWhere, int sortOrder, int ifNotExist, u8 idxType){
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
  recCall("sqlite3AddCheckConstraint");
  recExpr("pCheckExpr", pCheckExpr);
  recSpan("span", zStart, zEnd);
  sqlite3ExprDelete(pParse->db, pCheckExpr);
}
static void katCreateForeignKey(Parse *pParse, ExprList *pFromCol, Token *pTo, ExprList *pToCol, int flags){
  recCall("sqlite3CreateForeignKey");
  recExprList("pFromCol", pFromCol);
  recTok("pTo", pTo);
  recExprList("pToCol", pToCol);
  recInt("flags", flags);
  sqlite3ExprListDelete(pParse->db, pFromCol);
  sqlite3ExprListDelete(pParse->db, pToCol);
}
static void katDeferForeignKey(Parse *pParse, int isDeferred){
  recCall("sqlite3DeferForeignKey");
  recInt("isDeferred", isDeferred);
}
static void katAddCollateType(Parse *pParse, Token *pToken){
  recCall("sqlite3AddCollateType");
  recTok("pToken", pToken);
}
static void katAddGenerated(Parse *pParse, Expr *pExpr, Token *pType){
  recCall("sqlite3AddGenerated");
  recExpr("pExpr", pExpr);
  recTok("pType", pType);
  sqlite3ExprDelete(pParse->db, pExpr);
}
static void katDropTable(Parse *pParse, SrcList *pName, int isView, int noErr){
  recCall("sqlite3DropTable");
  recSrcList("pName", pName);
  recInt("isView", isView);
  recInt("noErr", noErr);
  sqlite3SrcListDelete(pParse->db, pName);
}
static void katCreateView(Parse *pParse, Token *pBegin, Token *pName1, Token *pName2, ExprList *pCNames,
                          Select *pSelect, int isTemp, int noErr){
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
static int katSelect(Parse *pParse, Select *p, SelectDest *pDest){
  recCall("sqlite3Select");
  recSelect("p", p);
  recInt("eDest", pDest->eDest);
  return 0;
}
static void katDeleteFrom(Parse *pParse, SrcList *pTabList, Expr *pWhere, ExprList *pOrderBy, Expr *pLimit){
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
  recCall("sqlite3AddReturning");
  recExprList("pList", pList);
  sqlite3ExprListDelete(pParse->db, pList);
}
static void katDropIndex(Parse *pParse, SrcList *pName, int ifExists){
  recCall("sqlite3DropIndex");
  recSrcList("pName", pName);
  recInt("ifExists", ifExists);
  sqlite3SrcListDelete(pParse->db, pName);
}
static void katVacuum(Parse *pParse, Token *pNm, Expr *pInto){
  recCall("sqlite3Vacuum");
  recTok("pNm", pNm);
  recExpr("pInto", pInto);
  sqlite3ExprDelete(pParse->db, pInto);
}
static void katPragma(Parse *pParse, Token *pId1, Token *pId2, Token *pValue, int minusFlag){
  recCall("sqlite3Pragma");
  recTok("pId1", pId1);
  recTok("pId2", pId2);
  recTok("pValue", pValue);
  recInt("minusFlag", minusFlag);
}
static void katFinishTrigger(Parse *pParse, TriggerStep *pStepList, Token *pAll){
  recCall("sqlite3FinishTrigger");
  recTriggerSteps("pStepList", pStepList);
  recTok("pAll", pAll);
  sqlite3DeleteTriggerStep(pParse->db, pStepList);
}
static void katBeginTrigger(Parse *pParse, Token *pName1, Token *pName2, int tr_tm, int op, IdList *pColumns,
                            SrcList *pTableName, Expr *pWhen, int isTemp, int noErr){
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
  recCall("sqlite3DropTrigger");
  recSrcList("pName", pName);
  recInt("noErr", noErr);
  sqlite3SrcListDelete(pParse->db, pName);
}
static void katAttach(Parse *pParse, Expr *p, Expr *pDbname, Expr *pKey){
  recCall("sqlite3Attach");
  recExpr("p", p);
  recExpr("pDbname", pDbname);
  recExpr("pKey", pKey);
  sqlite3ExprDelete(pParse->db, p);
  sqlite3ExprDelete(pParse->db, pDbname);
  sqlite3ExprDelete(pParse->db, pKey);
}
static void katDetach(Parse *pParse, Expr *pDbname){
  recCall("sqlite3Detach");
  recExpr("pDbname", pDbname);
  sqlite3ExprDelete(pParse->db, pDbname);
}
static void katReindex(Parse *pParse, Token *pName1, Token *pName2){
  recCall("sqlite3Reindex");
  recTok("pName1", pName1);
  recTok("pName2", pName2);
}
static void katAnalyze(Parse *pParse, Token *pName1, Token *pName2){
  recCall("sqlite3Analyze");
  recTok("pName1", pName1);
  recTok("pName2", pName2);
}
static void katAlterRenameTable(Parse *pParse, SrcList *pSrc, Token *pName){
  recCall("sqlite3AlterRenameTable");
  recSrcList("pSrc", pSrc);
  recTok("pName", pName);
  sqlite3SrcListDelete(pParse->db, pSrc);
}
static void katAlterFinishAddColumn(Parse *pParse, Token *pColDef){
  recCall("sqlite3AlterFinishAddColumn");
  recTok("pColDef", pColDef);
}
static void katAlterDropColumn(Parse *pParse, SrcList *pSrc, const Token *pName){
  recCall("sqlite3AlterDropColumn");
  recSrcList("pSrc", pSrc);
  recTok("pName", pName);
  sqlite3SrcListDelete(pParse->db, pSrc);
}
static void katAlterBeginAddColumn(Parse *pParse, SrcList *pSrc){
  recCall("sqlite3AlterBeginAddColumn");
  recSrcList("pSrc", pSrc);
  sqlite3SrcListDelete(pParse->db, pSrc);
}
static void katAlterRenameColumn(Parse *pParse, SrcList *pSrc, Token *pOld, Token *pNew){
  recCall("sqlite3AlterRenameColumn");
  recSrcList("pSrc", pSrc);
  recTok("pOld", pOld);
  recTok("pNew", pNew);
  sqlite3SrcListDelete(pParse->db, pSrc);
}
static void katVtabFinishParse(Parse *pParse, Token *pEnd){
  recCall("sqlite3VtabFinishParse");
  recTok("pEnd", pEnd);
}
static void katVtabBeginParse(Parse *pParse, Token *pName1, Token *pName2, Token *pModuleName, int ifNotExists){
  recCall("sqlite3VtabBeginParse");
  recTok("pName1", pName1);
  recTok("pName2", pName2);
  recTok("pModuleName", pModuleName);
  recInt("ifNotExists", ifNotExists);
}
static void katVtabArgInit(Parse *pParse){
  recCall("sqlite3VtabArgInit");
}
static void katVtabArgExtend(Parse *pParse, Token *p){
  recCall("sqlite3VtabArgExtend");
  recTok("p", p);
}

/* sqlite3MultiValues, its UNION ALL way only (see the comment at the top) */
static void katMultiValuesEnd(Parse *pParse, Select *pVal){
  (void)pParse; (void)pVal;
}
static Select *katMultiValues(Parse *pParse, Select *pLeft, ExprList *pRow){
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
