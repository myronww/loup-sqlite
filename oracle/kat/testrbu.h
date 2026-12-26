/*
** The commands of the end-to-end tests for RBU, with the interface of sqlite3rbu.h. packages/sqlite/tests/testrbu.lphc
** is the same in Loup: the lines must be the same. There are two RBU handles (N). "-" for a name is NULL.
**
**   @rbu N open TARGET RBU STATE    sqlite3rbu_open       @rbu N vacuum TARGET STATE   sqlite3rbu_vacuum
**   @rbu N step K          sqlite3rbu_step, K times at most: until it returns something other than SQLITE_OK. Prints how
**                          many calls there were, and all there is to know about the handle
**   @rbu N save            sqlite3rbu_savestate           @rbu N state     prints what "step" prints
**   @rbu N limit V         sqlite3rbu_temp_size_limit     @rbu N close     sqlite3rbu_close
**   @rbu N db B K          makes the database handle of the target (B is 0) or of the RBU database (1) connection K
**   @rbu N drop K          forgets connection K, which is not closed
**   @rbu N delta           gives the target the function rbu_delta(), which concatenates its arguments
**   @rbu N rename HOW      sqlite3rbu_rename_handler: "kv" renames a file of the VFS "kv", "fail" fails, - is the default
**   @rbu 0 vfs NAME PARENT sqlite3rbu_create_vfs          @rbu 0 novfs NAME    sqlite3rbu_destroy_vfs
**   @rbu 0 rm FILE         removes a file of the VFS "kv"
*/
static sqlite3rbu *rbTest[2];
static int rbRename(void *p, const char *zOld, const char *zNew){
  KvFile *pOld = kvFind(zOld), *pNew = kvFind(zNew);
  printf("rename %s %s\n", zOld, zNew);
  if( p==0 || pOld==0 ) return SQLITE_IOERR_ACCESS;
  if( pNew ) kvUnlink(pNew);
  snprintf(pOld->zName, sizeof(pOld->zName), "%s", zNew);
  return SQLITE_OK;
}
static void rbDelta(sqlite3_context *ctx, int n, sqlite3_value **a){
  char *z = sqlite3_mprintf("%s+%s", sqlite3_value_text(a[0]), sqlite3_value_text(a[1]));
  sqlite3_result_text(ctx, z, -1, sqlite3_free);
}
static void rbState(sqlite3rbu *p){
  int a = 0, b = 0;
  sqlite3rbu_bp_progress(p, &a, &b);
  printf("state %d progress %lld bp %d %d temp %lld\n", sqlite3rbu_state(p), sqlite3rbu_progress(p), a, b,
         sqlite3rbu_temp_size(p));
}
static int rbCommand(const char *zLine0){
  static char zBuf[1<<12];
  char *a[8], *z = zBuf;
  int n = 0, i, k, rc = SQLITE_OK;
  sqlite3rbu *p;
  if( strncmp(zLine0, "@rbu ", 5) ) return 0;
  snprintf(zBuf, sizeof(zBuf), "%s", zLine0);
  a[n++] = z;
  while( n<8 && (z = strchr(z, ' '))!=0 ){ *z++ = 0; a[n++] = z; }
  while( n<8 ) a[n++] = "-";
#define RBN(X) (strcmp(a[X], "-") ? a[X] : 0)
#define RBOP(X) (strcmp(a[2], X)==0)
  i = atoi(a[1]);
  if( RBOP("vfs") ){ printf("rc %d\n", sqlite3rbu_create_vfs(a[3], RBN(4))); return 1; }
  if( RBOP("novfs") ){ sqlite3rbu_destroy_vfs(a[3]); return 1; }
  if( RBOP("open") ){ rbTest[i] = sqlite3rbu_open(a[3], a[4], RBN(5)); rbState(rbTest[i]); return 1; }
  if( RBOP("vacuum") ){ rbTest[i] = sqlite3rbu_vacuum(a[3], RBN(4)); rbState(rbTest[i]); return 1; }
  if( RBOP("rm") ){ if( kvFind(a[3]) ) kvUnlink(kvFind(a[3])); return 1; }
  p = rbTest[i];
  if( RBOP("step") ){
    for(k=0; k<atoi(a[3]) && rc==SQLITE_OK; k++) rc = sqlite3rbu_step(p);
    printf("step %d rc %d ", k, rc);
    rbState(p);
  }else if( RBOP("save") ){ printf("rc %d\n", sqlite3rbu_savestate(p));
  }else if( RBOP("state") ){ rbState(p);
  }else if( RBOP("limit") ){ printf("limit %lld\n", sqlite3rbu_temp_size_limit(p, atoi(a[3])));
  }else if( RBOP("close") ){
    char *zErr = 0;
    rc = sqlite3rbu_close(p, &zErr);
    printf("rc %d %s\n", rc, zErr ? zErr : "-");
    sqlite3_free(zErr);
    rbTest[i] = 0;
  }else if( RBOP("db") ){
    ksDb[atoi(a[4])] = sqlite3rbu_db(p, atoi(a[3]));
    if( ksDb[atoi(a[4])]==0 ) printf("no connection\n"); else ksCur = atoi(a[4]);
  }else if( RBOP("drop") ){ ksDb[atoi(a[3])] = 0;
  }else if( RBOP("delta") ){
    printf("rc %d\n", sqlite3_create_function(sqlite3rbu_db(p, 0), "rbu_delta", 2, SQLITE_UTF8, 0, rbDelta, 0, 0));
  }else if( RBOP("rename") ){
    sqlite3rbu_rename_handler(p, strcmp(a[3], "kv") ? 0 : a, strcmp(a[3], "-") ? rbRename : 0);
  }
  return 1;
}
