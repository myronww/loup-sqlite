/* The commands of the end-to-end scripts for the functions of the public API (katSql in kat.c includes this file).
** packages/sqlite/tests/apirun.lphc is the same for the port. Arguments are separated by one space; the last of some
** commands is the rest of the line. A command for a statement, a blob handle or a connection that is
** not there prints that. "-" stands for a NULL name. Slots of blobs are 0 to 3. A HEX is bytes in hex.
**
**   @logs 0|1       the error log (SQLITE_CONFIG_LOG): prints its calls. Left out are messages that name a line of the
**                   amalgamation outside os_unix.c, and those of a malloc() that fails (decision 0014)
**   @log N TEXT     sqlite3_log
**   @trace M        sqlite3_trace_v2 with the mask M     @trace1 0|1, @prof1 0|1  sqlite3_trace, sqlite3_profile
**   @hooks M R      the hooks in the mask M: 1 commit (which returns R), 2 rollback, 4 update, 8 pre-update
**   @avp N          sqlite3_autovacuum_pages: a callback that frees no more than N pages, or "-" for none
**   @close2 N       sqlite3_close_v2     @open16 N NAME  sqlite3_open16
**   @conn           prints what the functions that ask a connection for something say
**   @cfg OP V       sqlite3_db_config     @cfgname NAME  the same with SQLITE_DBCONFIG_MAINDBNAME
**   @stat OP R      sqlite3_db_status     @flush  sqlite3_db_cacheflush     @setrow V  sqlite3_set_last_insert_rowid
**   @relmem         sqlite3_db_release_memory
**   @meta DB T C    sqlite3_table_column_metadata
**   @stmt K         prints what the functions that ask a statement for something say, and its columns and parameters
**   @explain K M    sqlite3_stmt_explain     @sstat K OP R  sqlite3_stmt_status
**   @next           sqlite3_next_stmt, to the end
**   @prep16 K SQL   sqlite3_prepare16_v2     @prep3 K F SQL  sqlite3_prepare_v3 with the flags F
**   @bindx K I V    binds V: t16:HEX, t64:ENC:HEX, b64:HEX, s:HEX (static text), p:TYPE (a pointer), st:J (one to
**                   statement J, for bytecode), z:N, z64:N, i:N (sqlite3_bind_int), v:J:C (the
**                   value of column C of statement J)
**   @xfer K J       sqlite3_transfer_bindings from K to J
**   @col K I        all the forms of a column's value
**   @func KIND NAME N ENC   creates a function of N arguments; KIND is one of kzFuncs, or "-" to delete it. With a
**                           fifth word, q, it has no destructor: the order in which closing destroys functions depends
**                           on which others the connection has, and the port has no extensions yet
**   @func16 KIND NAME N ENC the same with sqlite3_create_function16
**   @coll KIND NAME ENC FN  creates a collation, KIND rev or len or "-", with FN 1, 2 (_v2) or 16
**   @collneed N     sqlite3_collation_needed (1), sqlite3_collation_needed16 (2) or neither (0)
**   @auto add|del|reset KIND   an automatic extension: good, which creates a function, or bad, which fails, or badmsg
**   @cdata set|get|del NAME V  sqlite3_set_clientdata, sqlite3_get_clientdata
**   @blob I DB T C ROW W    sqlite3_blob_open
**                   @bread I OFF N, @bwrite I OFF HEX, @breopen I ROW, @bbytes I, @bclose I
**   @table SQL      sqlite3_get_table
**   @ser NAME F     sqlite3_serialize; keeps the result
**   @deser NAME N M F  sqlite3_deserialize of the first N bytes of what
**                   @ser kept, in a buffer of M bytes
**   @fname D J W P ...  sqlite3_create_filename, and the functions that take such a name
**   @glob P S, @like P S E  sqlite3_strglob, sqlite3_strlike with the escape character E (a number)
**   @vers           sqlite3_libversion and its like     @null  the functions that accept a NULL statement or handle */
static void kzHex(const void *p, int n){
  int i;
  if( p==0 ){ printf(" -"); return; }
  printf(" ");
  for(i=0; i<n; i++) printf("%02x", ((const unsigned char*)p)[i]);
}
static int kzLen16(const void *p){
  const unsigned char *z = p;
  int n = 0;
  if( z==0 ) return 0;
  while( z[n] || z[n+1] ) n += 2;
  return n;
}
static void kzHex16(const void *p){ kzHex(p, kzLen16(p)); }
static void kzStr(const char *z){
  if( z==0 ){ printf(" -"); return; }
  printf(" \"");
  ksText((const unsigned char*)z, (int)strlen(z));
  printf("\"");
}
static int kzUnhex(const char *z, unsigned char *a){
  int n = 0;
  for(; z[0] && z[1] && z[0]!=' '; z+=2) a[n++] = (unsigned char)(sqlite3HexToInt(z[0])*16 + sqlite3HexToInt(z[1]));
  return n;
}
/* ASCII to UTF-16LE with a terminator */
static void *kzTo16(const char *z){
  static unsigned char a[4][8192];
  static int i = 0;
  unsigned char *p = a[i++ & 3];
  int n = 0;
  for(; *z && n<8000; z++){ p[n++] = (unsigned char)*z; p[n++] = 0; }
  p[n] = p[n+1] = 0;
  return p;
}
static void kzGone(void *p){ printf("gone %s\n", (const char*)p); free(p); }
static char *kzDup(const char *z){ char *p = malloc(strlen(z)+1); strcpy(p, z); return p; }
static void kzLog(void *p, int rc, const char *z){
  if( strstr(z, " at line ") || strstr(z, "failed to allocate") || strstr(z, "failed memory resize") ) return;
  printf("log %d", rc);
  kzStr(z);
  printf("\n");
}
static int kzTraceV2(unsigned op, void *pCtx, void *p, void *x){
  if( op==SQLITE_TRACE_CLOSE ){ printf("trace close %d\n", ((sqlite3*)p)->nDb); return 0; }
  printf("trace %d", op);
  if( op==SQLITE_TRACE_STMT ){
    char *z = sqlite3_expanded_sql(p);
    kzStr((const char*)x);
    kzStr(z);
    sqlite3_free(z);
  }else{
    kzStr(sqlite3_sql(p));
    if( op==SQLITE_TRACE_PROFILE ) printf(" %d", *(sqlite3_int64*)x>=0);
  }
  printf("\n");
  return 0;
}
static void kzTrace1(void *p, const char *z){ printf("trace1"); kzStr(z); printf("\n"); }
static void kzProf1(void *p, const char *z, sqlite3_uint64 n){ printf("prof1"); kzStr(z); printf("\n"); }
static int kzCommitRc = 0;
static int kzCommit(void *p){ printf("commit\n"); return kzCommitRc; }
static void kzRollback(void *p){ printf("rollback\n"); }
static void kzUpdate(void *p, int op, const char *zDb, const char *zTab, sqlite3_int64 iRow){
  printf("update %d %s %s %lld\n", op, zDb, zTab, iRow);
}
static void kzPre(void *p, sqlite3 *db, int op, const char *zDb, const char *zTab, sqlite3_int64 i1, sqlite3_int64 i2){
  int i, n = sqlite3_preupdate_count(db);
  sqlite3_value *v;
  printf("pre %d %s %s", op, zDb, zTab);
  if( op!=SQLITE_INSERT ) printf(" %lld", i1); else printf(" -");
  if( op!=SQLITE_DELETE ) printf(" %lld", i2); else printf(" -");
  printf(" %d %d %d old", n, sqlite3_preupdate_depth(db), sqlite3_preupdate_blobwrite(db));
  for(i=-1; i<=n; i++){
    int rc;
    v = 0;
    rc = sqlite3_preupdate_old(db, i, &v);
    if( rc ) printf(" !%d", rc); else if( v ) ksValue(v); else printf(" -");
  }
  printf(" new");
  for(i=-1; i<=n; i++){
    int rc;
    v = 0;
    rc = sqlite3_preupdate_new(db, i, &v);
    if( rc ) printf(" !%d", rc); else if( v ) ksValue(v); else printf(" -");
  }
  printf("\n");
}
static int kzAvpN = 0;
static unsigned kzAvp(void *p, const char *zDb, unsigned nPage, unsigned nFree, unsigned szPage){
  printf("avp %s %u %u %u\n", zDb, nPage, nFree, szPage);
  return nFree<(unsigned)kzAvpN ? nFree : (unsigned)kzAvpN;
}
/* ---- functions */
static void kzArg(sqlite3_value *p){
  int t = sqlite3_value_type(p);
  if( t==SQLITE_TEXT || t==SQLITE_BLOB ) printf(" [%d", sqlite3_value_encoding(p));
  else printf(" [-");                /* sqlite3VdbeMemInit etc. leave the encoding of the others unset */
  printf(" %d %d %u", sqlite3_value_nochange(p), sqlite3_value_frombind(p), sqlite3_value_subtype(p));
  ksValue(p);
  printf("]");
}
static void kzEcho(sqlite3_context *c, int n, sqlite3_value **a){
  int i;
  printf("echo %d", n);
  for(i=0; i<n; i++) kzArg(a[i]);
  printf("\n");
  if( n ) sqlite3_result_value(c, a[n-1]);
}
static void kzNum(sqlite3_context *c, int n, sqlite3_value **a){
  printf("num %d", sqlite3_value_numeric_type(a[0]));
  ksValue(a[0]);
  kzHex16(sqlite3_value_text16(a[0]));
  printf(" %d", sqlite3_value_bytes16(a[0]));
  kzHex(sqlite3_value_text16be(a[0]), sqlite3_value_bytes16(a[0]));
  printf(" %d\n", sqlite3_value_int(a[0]));
  sqlite3_result_int(c, sqlite3_value_bytes(a[0]));
}
/* The forms of a result, by the number a[0]; a[1] is the content. */
static void kzRes(sqlite3_context *c, int n, sqlite3_value **a){
  const void *z = sqlite3_value_blob(a[1]);
  int nByte = sqlite3_value_bytes(a[1]);
  switch( sqlite3_value_int(a[0]) ){
    case 0: sqlite3_result_text(c, z, nByte, SQLITE_TRANSIENT); break;
    case 1: sqlite3_result_text(c, kzDup((const char*)sqlite3_value_text(a[1])), -1, kzGone); break;
    case 2: sqlite3_result_text(c, "static text", 6, SQLITE_STATIC); break;
    case 3: sqlite3_result_text16(c, z, nByte, SQLITE_TRANSIENT); break;
    case 4: sqlite3_result_text16be(c, z, nByte, SQLITE_TRANSIENT); break;
    case 5: sqlite3_result_text16le(c, z, nByte, SQLITE_TRANSIENT); break;
    case 6: sqlite3_result_text64(c, z, nByte, SQLITE_TRANSIENT, SQLITE_UTF8); break;
    case 7: sqlite3_result_text64(c, z, nByte, SQLITE_TRANSIENT, SQLITE_UTF16); break;
    case 8: sqlite3_result_text64(c, z, nByte, SQLITE_TRANSIENT, SQLITE_UTF16BE); break;
    case 9: sqlite3_result_blob(c, z, nByte, SQLITE_TRANSIENT); break;
    case 10: sqlite3_result_blob64(c, z, nByte, SQLITE_TRANSIENT); break;
    case 11: sqlite3_result_error(c, z, nByte); break;
    case 12: sqlite3_result_error16(c, z, nByte); break;
    case 13: sqlite3_result_error(c, "msg first", -1); sqlite3_result_error_code(c, SQLITE_CONSTRAINT); break;
    case 14: sqlite3_result_error_code(c, sqlite3_value_int(a[1])); break;
    case 15: sqlite3_result_error_toobig(c); break;
    case 16: sqlite3_result_error_nomem(c); break;
    case 17: sqlite3_result_zeroblob(c, sqlite3_value_int(a[1])); break;
    case 18: printf("zb %d\n", sqlite3_result_zeroblob64(c, sqlite3_value_int64(a[1]))); break;
    case 19: sqlite3_result_double(c, sqlite3_value_double(a[1])); break;
    case 20: sqlite3_result_int64(c, sqlite3_value_int64(a[1])); break;
    case 21: sqlite3_result_int(c, 7); sqlite3_result_null(c); break;
    case 22: sqlite3_result_value(c, a[1]); sqlite3_result_subtype(c, 300); break;
    case 23: sqlite3_result_pointer(c, kzDup("ptr"), "kind", kzGone); break;
    case 24: sqlite3_result_text(c, 0, -1, SQLITE_STATIC); break;
    case 25: sqlite3_result_text(c, "abc", 0, SQLITE_STATIC); break;
    default: break;
  }
}
static void kzPtr(sqlite3_context *c, int n, sqlite3_value **a){
  const char *z = sqlite3_value_pointer(a[0], "kind");
  const char *z2 = sqlite3_value_pointer(a[0], "other");
  printf("ptr %s %s\n", z?z:"-", z2?z2:"-");
  sqlite3_result_int(c, z!=0);
}
static void kzAux(sqlite3_context *c, int n, sqlite3_value **a){
  const char *z = sqlite3_get_auxdata(c, 0);
  printf("aux %s\n", z?z:"-");
  if( z==0 && sqlite3_value_text(a[0]) )
    sqlite3_set_auxdata(c, 0, kzDup((const char*)sqlite3_value_text(a[0])), kzGone);
  sqlite3_result_int(c, z!=0);
}
static void kzNest(sqlite3_context *c, int n, sqlite3_value **a){
  sqlite3 *db = sqlite3_context_db_handle(c);
  char *zErr = 0;
  int rc = sqlite3_exec(db, (const char*)sqlite3_value_text(a[0]), ksExecRow, 0, &zErr);
  printf("nest %d %s\n", rc, zErr?zErr:"-");
  sqlite3_free(zErr);
  sqlite3_result_int(c, rc);
}
typedef struct KzSum KzSum;
struct KzSum { sqlite3_int64 n, s; };
static void kzStep(sqlite3_context *c, int n, sqlite3_value **a){
  KzSum *p = sqlite3_aggregate_context(c, sizeof(*p));
  if( p==0 ) return;
  p->n++;
  p->s += sqlite3_value_int64(a[0]);
  printf("step %lld %d\n", p->n, sqlite3_aggregate_count(c));
}
static void kzInverse(sqlite3_context *c, int n, sqlite3_value **a){
  KzSum *p = sqlite3_aggregate_context(c, sizeof(*p));
  if( p==0 ) return;
  p->n--;
  p->s -= sqlite3_value_int64(a[0]);
  printf("inverse %lld\n", p->n);
}
static void kzValue(sqlite3_context *c){
  KzSum *p = sqlite3_aggregate_context(c, 0);
  printf("value\n");
  sqlite3_result_int64(c, p ? p->s : -1);
}
static void kzFinal(sqlite3_context *c){
  KzSum *p = sqlite3_aggregate_context(c, 0);
  printf("final\n");
  if( p ) sqlite3_result_int64(c, p->s); else sqlite3_result_null(c);
}
static void kzFunc(sqlite3 *db, char **a, int b16){
  int nArg = atoi(a[3]), enc = atoi(a[4]), rc;
  char *zData = kzDup(a[2]);
  void (*xFunc)(sqlite3_context*,int,sqlite3_value**) = 0;
  void (*xStep)(sqlite3_context*,int,sqlite3_value**) = 0;
  void (*xFinal)(sqlite3_context*) = 0;
  void (*xGone)(void*) = kzGone;
  if( strcmp(a[1], "echo")==0 ) xFunc = kzEcho;
  else if( strcmp(a[1], "num")==0 ) xFunc = kzNum;
  else if( strcmp(a[1], "res")==0 ) xFunc = kzRes;
  else if( strcmp(a[1], "ptr")==0 ) xFunc = kzPtr;
  else if( strcmp(a[1], "aux")==0 ) xFunc = kzAux;
  else if( strcmp(a[1], "nest")==0 ) xFunc = kzNest;
  else if( strcmp(a[1], "agg")==0 || strcmp(a[1], "win")==0 ){ xStep = kzStep; xFinal = kzFinal; }
  else if( strcmp(a[1], "nofinal")==0 ) xStep = kzStep;
  else if( strcmp(a[1], "both")==0 ){ xFunc = kzEcho; xStep = kzStep; xFinal = kzFinal; }
  if( a[5][0]=='q' ) xGone = 0;
  if( b16 ){
    rc = sqlite3_create_function16(db, kzTo16(a[2]), nArg, enc, 0, xFunc, xStep, xFinal);
    free(zData);
  }else if( strcmp(a[1], "win")==0 || strcmp(a[1], "novalue")==0 ){
    rc = sqlite3_create_window_function(db, a[2], nArg, enc, zData, kzStep, kzFinal,
             strcmp(a[1], "win")==0 ? kzValue : 0, kzInverse, xGone);
  }else{
    rc = sqlite3_create_function_v2(db, a[2], nArg, enc, zData, xFunc, xStep, xFinal, xGone);
  }
  strcpy(ksPre, "func ");
  ksErr(db, rc);
}
/* ---- collations */
static int kzRev(void *p, int n1, const void *z1, int n2, const void *z2){
  int n = n1<n2 ? n1 : n2;
  int c = memcmp(z2, z1, n);
  return c ? c : n2-n1;
}
static int kzLenCmp(void *p, int n1, const void *z1, int n2, const void *z2){ return n1-n2; }
static void kzColl(sqlite3 *db, char **a){
  int enc = atoi(a[3]), fn = atoi(a[4]), rc;
  int (*x)(void*,int,const void*,int,const void*) =
    strcmp(a[1], "rev")==0 ? kzRev : strcmp(a[1], "len")==0 ? kzLenCmp : 0;
  if( fn==1 ) rc = sqlite3_create_collation(db, a[2], enc, 0, x);
  else if( fn==2 ) rc = sqlite3_create_collation_v2(db, a[2], enc, kzDup(a[2]), x, kzGone);
  else rc = sqlite3_create_collation16(db, kzTo16(a[2]), enc, 0, x);
  strcpy(ksPre, "coll ");
  ksErr(db, rc);
}
static void kzNeed(void *p, sqlite3 *db, int enc, const char *z){
  printf("collneed %d %s\n", enc, z);
  if( strncmp(z, "no", 2)!=0 ) sqlite3_create_collation(db, z, enc, 0, kzRev);
}
static void kzNeed16(void *p, sqlite3 *db, int enc, const void *z){
  printf("collneed16 %d", enc);
  kzHex16(z);
  printf("\n");
  sqlite3_create_collation16(db, z, enc, 0, kzRev);
}
/* ---- automatic extensions */
static int kzGood(sqlite3 *db, char **pzErr, const void *pApi){
  printf("auto good\n");
  return sqlite3_create_function(db, "autofn", 1, SQLITE_UTF8, 0, kzEcho, 0, 0);
}
static int kzBad(sqlite3 *db, char **pzErr, const void *pApi){ printf("auto bad\n"); return SQLITE_CONSTRAINT; }
static int kzBadMsg(sqlite3 *db, char **pzErr, const void *pApi){
  printf("auto badmsg\n");
  *pzErr = sqlite3_mprintf("cannot be loaded");
  return SQLITE_ERROR;
}
static void kzConn(sqlite3 *db){
  int i;
  static const char *const azDb[] = { 0, "main", "temp", "aux", "nosuch" };
  printf("conn %lld %d %lld %d %lld %d\n", sqlite3_last_insert_rowid(db), sqlite3_changes(db), sqlite3_changes64(db),
         sqlite3_total_changes(db), sqlite3_total_changes64(db), sqlite3_get_autocommit(db));
  printf("err %d %d %d", sqlite3_errcode(db), sqlite3_extended_errcode(db), sqlite3_error_offset(db));
  kzHex16(sqlite3_errmsg16(db));
  printf(" %d\n", sqlite3_system_errno(db));
  for(i=0; i<5; i++){
    const char *z = sqlite3_db_filename(db, azDb[i]);
    printf("name %s %d %d", azDb[i]?azDb[i]:"-", sqlite3_txn_state(db, azDb[i]), sqlite3_db_readonly(db, azDb[i]));
    kzStr(z);
    kzStr(sqlite3_filename_database(z));
    kzStr(sqlite3_filename_journal(z));
    kzStr(sqlite3_filename_wal(z));
    kzStr(sqlite3_uri_key(z, 0));
    kzStr(sqlite3_uri_key(z, 1));
    kzStr(sqlite3_uri_parameter(z, "k"));
    printf(" %lld\n", sqlite3_uri_int64(z, "n", -5));
  }
  printf("names");
  for(i=-1; i<5; i++) kzStr(sqlite3_db_name(db, i));
  printf(" %d\n", sqlite3_is_interrupted(db));
}
static void kzStmt(sqlite3_stmt *p){
  int i;
  char *z = sqlite3_expanded_sql(p);
  printf("sql");
  kzStr(sqlite3_sql(p));
  kzStr(z);
  sqlite3_free(z);
  kzStr(sqlite3_normalized_sql(p));
  printf(" %d %d %d %d\n", sqlite3_stmt_readonly(p), sqlite3_stmt_isexplain(p), sqlite3_stmt_busy(p),
         sqlite3_expired(p));
  for(i=0; i<=sqlite3_bind_parameter_count(p)+1; i++){
    const char *zName = sqlite3_bind_parameter_name(p, i);
    printf("param %d", i);
    kzStr(zName);
    printf(" %d\n", sqlite3_bind_parameter_index(p, zName));
  }
  for(i=-1; i<=sqlite3_column_count(p); i++){
    printf("col %d", i);
    kzStr(sqlite3_column_name(p, i));
    kzStr(sqlite3_column_decltype(p, i));
    kzStr(sqlite3_column_database_name(p, i));
    kzStr(sqlite3_column_table_name(p, i));
    kzStr(sqlite3_column_origin_name(p, i));
    kzHex16(sqlite3_column_name16(p, i));
    kzHex16(sqlite3_column_decltype16(p, i));
    kzHex16(sqlite3_column_database_name16(p, i));
    kzHex16(sqlite3_column_table_name16(p, i));
    kzHex16(sqlite3_column_origin_name16(p, i));
    printf("\n");
  }
}
static void kzBind(char **a){
  sqlite3_stmt *p = ksStmt[atoi(a[1])];
  int k = atoi(a[2]), rc = -1;
  char *z = strchr(a[3], ':')+1;
  static unsigned char b[8192];
  int n;
  if( strncmp(a[3], "t16:", 4)==0 ){ n = kzUnhex(z, b); rc = sqlite3_bind_text16(p, k, b, n, SQLITE_TRANSIENT);
  }else if( strncmp(a[3], "t64:", 4)==0 ){
    n = kzUnhex(strchr(z, ':')+1, b);
    rc = sqlite3_bind_text64(p, k, (char*)b, n, SQLITE_TRANSIENT, (unsigned char)atoi(z));
  }else if( strncmp(a[3], "b64:", 4)==0 ){ n = kzUnhex(z, b); rc = sqlite3_bind_blob64(p, k, b, n, SQLITE_TRANSIENT);
  }else if( strncmp(a[3], "s:", 2)==0 ){
    char *zText = kzDup(z);
    n = kzUnhex(z, (unsigned char*)zText);
    zText[n] = 0;
    rc = sqlite3_bind_text64(p, k, zText, n, kzGone, SQLITE_UTF8);
  }else if( strncmp(a[3], "p:", 2)==0 ){
    rc = sqlite3_bind_pointer(p, k, kzDup("bound"), strcmp(z, "kind")==0 ? "kind" : "other", kzGone);
  }else if( strncmp(a[3], "st:", 3)==0 ){ rc = sqlite3_bind_pointer(p, k, ksStmt[atoi(z)], "stmt-pointer", 0);
  }else if( strncmp(a[3], "z:", 2)==0 ){ rc = sqlite3_bind_zeroblob(p, k, atoi(z));
  }else if( strncmp(a[3], "z64:", 4)==0 ){ rc = sqlite3_bind_zeroblob64(p, k, strtoll(z, 0, 10));
  }else if( strncmp(a[3], "i:", 2)==0 ){ rc = sqlite3_bind_int(p, k, atoi(z));
  }else if( strncmp(a[3], "v:", 2)==0 ){
    sqlite3_value *v = ksStmt[z[0]-'0'] ? sqlite3_value_dup(sqlite3_column_value(ksStmt[z[0]-'0'], atoi(&z[2]))) : 0;
    if( v==0 ){ printf("no value\n"); return; }
    rc = sqlite3_bind_value(p, k, v);
    sqlite3_value_free(v);
  }
  strcpy(ksPre, "bindx ");
  ksErr(sqlite3_db_handle(p), rc);
}
static void kzCol(sqlite3_stmt *p, int i){
  double r;
  sqlite3_uint64 u;
  int n;
  const void *z;
  printf("col %d %d %lld", sqlite3_column_type(p, i), sqlite3_column_int(p, i), sqlite3_column_int64(p, i));
  r = sqlite3_column_double(p, i);
  memcpy(&u, &r, 8);
  printf(" %016llx %d", u, sqlite3_column_bytes(p, i));
  kzHex(sqlite3_column_text(p, i), sqlite3_column_bytes(p, i));
  printf(" %d", sqlite3_column_bytes16(p, i));
  z = sqlite3_column_text16(p, i);
  kzHex(z, sqlite3_column_bytes16(p, i));
  n = sqlite3_column_bytes(p, i);
  kzHex(sqlite3_column_blob(p, i), n);
  printf(" %d %d\n", sqlite3_column_type(p, i), sqlite3_data_count(p));
}
static sqlite3_blob *kzBlob[4];
static unsigned char *kzSer = 0;
static sqlite3_int64 kzSerN = 0;
static void kzNull(void){
  printf("null %d %d %d %d %d %d %d", sqlite3_finalize(0), sqlite3_reset(0), sqlite3_column_count(0),
         sqlite3_data_count(0),
         sqlite3_bind_parameter_count(0), sqlite3_bind_parameter_index(0, "a"), sqlite3_stmt_readonly(0));
  printf(" %d %d %d %d", sqlite3_stmt_isexplain(0), sqlite3_stmt_busy(0), sqlite3_expired(0), sqlite3_blob_close(0));
  kzStr(sqlite3_sql(0));
  kzStr(sqlite3_expanded_sql(0));
  kzStr(sqlite3_bind_parameter_name(0, 1));
  kzStr(sqlite3_uri_parameter(0, "a"));
  kzStr(sqlite3_uri_key(0, 0));
  kzStr(sqlite3_filename_journal(0));
  kzStr(sqlite3_filename_wal(0));
  printf(" %d %d %d\n", sqlite3_close(0), sqlite3_close_v2(0), sqlite3_backup_finish(0));
}
static int kzCommand(const char *zLine0){
  static char zBuf[1<<16];
  char *a[8], *zLine = zBuf;
  int n = 0, i, rc, nMax = 8;
  char zKey[32];
  sqlite3 *db = ksDb[ksCur];
  snprintf(zBuf, sizeof(zBuf), "%s", zLine0);
  if( strncmp(zBuf, "@table ", 7)==0 || strncmp(zBuf, "@cfgname ", 9)==0 ) nMax = 2;
  if( strncmp(zBuf, "@prep16 ", 8)==0 || strncmp(zBuf, "@log ", 5)==0 || strncmp(zBuf, "@open16 ", 8)==0 ) nMax = 3;
  if( strncmp(zBuf, "@prep3 ", 7)==0 ) nMax = 4;
  a[n++] = zLine;
  while( n<nMax && (zLine = strchr(zLine, ' '))!=0 ){ *zLine++ = 0; a[n++] = zLine; }
  while( n<8 ) a[n++] = "";
  i = atoi(a[1]);
  snprintf(zKey, sizeof(zKey), "%s ", a[0]);
  if( ksStmt[i>=0 && i<10 ? i : 0]==0 && strstr("@step @bind @clear @stmt @explain @sstat @bindx @xfer @col ", zKey)
   && a[1][0] ){
    printf("no statement\n");
    return 1;
  }
#define IS(X) (strcmp(a[0], X)==0)
  if( (IS("@bread") || IS("@bwrite") || IS("@breopen") || IS("@bbytes")) && kzBlob[i]==0 ){
    printf("no blob\n");
    return 1;
  }
  if( IS("@xfer") && ksStmt[atoi(a[2])]==0 ){ printf("no statement\n"); return 1; }
  if( (IS("@close") || IS("@close2") || IS("@use")) && ksDb[i]==0 ){ printf("no connection\n"); return 1; }
  if( db==0 && strstr("@prep @prep1 @prep16 @prep3 @conn @trace @trace1 @prof1 @hooks @avp @cfg @cfgname @stat @flush "
                      "@relmem @setrow @meta @next @func @func16 @coll @collneed @cdata @blob @table @ser @deser "
                      "@desermem @exec "
                      "@limit @flag ", zKey) ){
    printf("no connection\n");
    return 1;
  }
#define OPT(X) (strcmp(X, "-")==0 ? 0 : (X))
  if( IS("@logs") ){ sqlite3GlobalConfig.xLog = i ? kzLog : 0;
  }else if( IS("@log") ){ sqlite3_log(i, "%s", a[2]);
  }else if( IS("@trace") ){ printf("rc %d\n", sqlite3_trace_v2(db, i, i ? kzTraceV2 : 0, 0));
  }else if( IS("@trace1") ){ sqlite3_trace(db, i ? kzTrace1 : 0, 0);
  }else if( IS("@prof1") ){ sqlite3_profile(db, i ? kzProf1 : 0, 0);
  }else if( IS("@hooks") ){
    kzCommitRc = atoi(a[2]);
    sqlite3_commit_hook(db, (i&1) ? kzCommit : 0, 0);
    sqlite3_rollback_hook(db, (i&2) ? kzRollback : 0, 0);
    sqlite3_update_hook(db, (i&4) ? kzUpdate : 0, 0);
    sqlite3_preupdate_hook(db, (i&8) ? kzPre : 0, 0);
  }else if( IS("@avp") ){
    kzAvpN = i;
    if( a[1][0]=='-' ) rc = sqlite3_autovacuum_pages(db, 0, 0, 0);
    else rc = sqlite3_autovacuum_pages(db, kzAvp, kzDup("avp"), kzGone);
    printf("rc %d\n", rc);
  }else if( IS("@close2") ){
    rc = sqlite3_close_v2(ksDb[i]);
    if( rc ) ksErr(ksDb[i], rc); else{ ksDb[i] = 0; printf("closed\n"); }
  }else if( IS("@open16") ){
    rc = sqlite3_open16(kzTo16(a[2]), &ksDb[i]);
    if( ksDb[i]==0 ){ printf("no connection %d\n", rc); return 1; }
    ksCur = i;
    if( rc ) ksErr(ksDb[i], rc); else printf("open %d\n", ENC(ksDb[i]));
    sqlite3_db_config(ksDb[i], SQLITE_DBCONFIG_LOOKASIDE, (void*)0, 0, 0);
  }else if( IS("@conn") ){ kzConn(db);
  }else if( IS("@cfg") ){
    int r = -1;
    rc = sqlite3_db_config(db, i, atoi(a[2]), &r);
    printf("cfg %d %d\n", rc, r);
  }else if( IS("@cfgname") ){
    rc = sqlite3_db_config(db, SQLITE_DBCONFIG_MAINDBNAME, kzDup(a[1]));
    printf("cfg %d\n", rc);
  }else if( IS("@stat") ){
    int x = -9, y = -9;
    rc = sqlite3_db_status(db, i, &x, &y, atoi(a[2]));
    printf("stat %d %d %d\n", rc, x, y);
  }else if( IS("@flush") ){ strcpy(ksPre, "flush "); ksErr(db, sqlite3_db_cacheflush(db));
  }else if( IS("@relmem") ){ printf("rc %d\n", sqlite3_db_release_memory(db));
  }else if( IS("@setrow") ){ sqlite3_set_last_insert_rowid(db, strtoll(a[1], 0, 10));
  }else if( IS("@meta") ){
    const char *z1 = "x", *z2 = "x";
    int x = -1, y = -1, z = -1;
    rc = sqlite3_table_column_metadata(db, OPT(a[1]), a[2], OPT(a[3]), &z1, &z2, &x, &y, &z);
    printf("meta");
    kzStr(z1);
    kzStr(z2);
    printf(" %d %d %d ", x, y, z);
    ksErr(db, rc);
  }else if( IS("@stmt") ){ kzStmt(ksStmt[i]);
  }else if( IS("@explain") ){ printf("rc %d\n", sqlite3_stmt_explain(ksStmt[i], atoi(a[2])));
  }else if( IS("@sstat") ){ printf("sstat %d\n", sqlite3_stmt_status(ksStmt[i], atoi(a[2]), atoi(a[3])));
  }else if( IS("@next") ){
    sqlite3_stmt *p = 0;
    printf("next");
    while( (p = sqlite3_next_stmt(db, p))!=0 ) kzStr(sqlite3_sql(p));
    printf("\n");
  }else if( IS("@prep16") ){
    const void *zTail = 0, *z = kzTo16(a[2]);
    rc = sqlite3_prepare16_v2(db, z, -1, &ksStmt[i], &zTail);
    printf("prep16 %d ", zTail ? (int)((const char*)zTail - (const char*)z) : -1);
    ksErr(db, rc);
  }else if( IS("@prep3") ){
    rc = sqlite3_prepare_v3(db, a[3], -1, atoi(a[2]), &ksStmt[i], 0);
    if( rc ) ksErr(db, rc);
  }else if( IS("@bindx") ){ kzBind(a);
  }else if( IS("@xfer") ){ printf("rc %d\n", sqlite3_transfer_bindings(ksStmt[i], ksStmt[atoi(a[2])]));
  }else if( IS("@col") ){ kzCol(ksStmt[i], atoi(a[2]));
  }else if( IS("@func") ){ kzFunc(db, a, 0);
  }else if( IS("@func16") ){ kzFunc(db, a, 1);
  }else if( IS("@coll") ){ kzColl(db, a);
  }else if( IS("@collneed") ){
    if( i==2 ) sqlite3_collation_needed16(db, 0, kzNeed16); else sqlite3_collation_needed(db, 0, i ? kzNeed : 0);
  }else if( IS("@auto") ){
    void (*x)(void) = strcmp(a[2], "good")==0 ? (void(*)(void))kzGood : strcmp(a[2], "bad")==0 ? (void(*)(void))kzBad
                      : (void(*)(void))kzBadMsg;
    rc = -1;
    if( strcmp(a[1], "add")==0 ) rc = sqlite3_auto_extension(x);
    else if( strcmp(a[1], "del")==0 ) rc = sqlite3_cancel_auto_extension(x);
    else sqlite3_reset_auto_extension();
    printf("rc %d\n", rc);
  }else if( IS("@cdata") ){
    if( strcmp(a[1], "set")==0 ) printf("rc %d\n", sqlite3_set_clientdata(db, a[2], kzDup(a[3]), kzGone));
    else if( strcmp(a[1], "del")==0 ) printf("rc %d\n", sqlite3_set_clientdata(db, a[2], 0, 0));
    else{ printf("cdata"); kzStr(sqlite3_get_clientdata(db, a[2])); printf("\n"); }
  }else if( IS("@blob") ){
    rc = sqlite3_blob_open(db, a[2], a[3], a[4], strtoll(a[5], 0, 10), atoi(a[6]), &kzBlob[i]);
    printf("blob %d ", kzBlob[i]!=0);
    ksErr(db, rc);
  }else if( IS("@bread") ){
    static unsigned char b[1<<16];
    int m = atoi(a[3]);
    rc = sqlite3_blob_read(kzBlob[i], b, m, atoi(a[2]));
    printf("bread");
    if( rc==0 ) kzHex(b, m);
    printf(" ");
    ksErr(((Incrblob*)kzBlob[i])->db, rc);
  }else if( IS("@bwrite") ){
    static unsigned char b[1<<16];
    int m = kzUnhex(a[3], b);
    rc = sqlite3_blob_write(kzBlob[i], b, m, atoi(a[2]));
    strcpy(ksPre, "bwrite ");
    ksErr(((Incrblob*)kzBlob[i])->db, rc);
  }else if( IS("@breopen") ){
    rc = sqlite3_blob_reopen(kzBlob[i], strtoll(a[2], 0, 10));
    strcpy(ksPre, "breopen ");
    ksErr(((Incrblob*)kzBlob[i])->db, rc);
  }else if( IS("@bbytes") ){ printf("bbytes %d\n", sqlite3_blob_bytes(kzBlob[i]));
  }else if( IS("@bclose") ){ rc = sqlite3_blob_close(kzBlob[i]); kzBlob[i] = 0; printf("rc %d\n", rc);
  }else if( IS("@table") ){
    char **az = 0, *zErr = 0;
    int nRow = -1, nCol = -1, k;
    rc = sqlite3_get_table(db, a[1], &az, &nRow, &nCol, &zErr);
    printf("table %d %d %d", rc, nRow, nCol);
    kzStr(zErr);
    if( az ) for(k=0; k<(nRow+1)*nCol; k++) kzStr(az[k]);
    printf(" %d\n", sqlite3_errcode(db));
    sqlite3_free(zErr);
    sqlite3_free_table(az);
  }else if( IS("@ser") ){
    sqlite3_int64 sz = -7;
    unsigned char *p = sqlite3_serialize(db, OPT(a[1]), &sz, atoi(a[2]));
    printf("ser %lld", sz);
    if( p ){
      printf(" %08x\n", kvHash(p, (int)sz));
      free(kzSer);
      kzSer = malloc(sz+1);
      memcpy(kzSer, p, sz);
      kzSerN = sz;
      if( (atoi(a[2])&1)==0 ) sqlite3_free(p);
    }else printf(" -\n");
  }else if( IS("@deser") ){
    /* The buffer is not charged in the port: it is malloc()'s here, and SQLITE_DESERIALIZE_FREEONCLOSE is refused */
    int m = atoi(a[2]), mBuf = atoi(a[3]);
    unsigned char *p = calloc(1, mBuf+1);
    memcpy(p, kzSer, m<kzSerN ? m : kzSerN);
    rc = sqlite3_deserialize(db, OPT(a[1]), p, m, mBuf, atoi(a[4]) & ~3);
    strcpy(ksPre, "deser ");
    ksErr(db, rc);
  }else if( IS("@desermem") ){
    /* The same in memory of sqlite3_malloc(), so that the database may grow */
    int m = atoi(a[2]), mBuf = atoi(a[3]);
    unsigned char *p = sqlite3_malloc(mBuf+1);
    if( p==0 ){ printf("no memory\n"); return 1; }
    memset(p, 0, mBuf);
    memcpy(p, kzSer, m<kzSerN ? m : kzSerN);
    rc = sqlite3_deserialize(db, OPT(a[1]), p, m, mBuf, atoi(a[4]) | 1);
    strcpy(ksPre, "deser ");
    ksErr(db, rc);
  }else if( IS("@fname") ){
    const char *azParam[8];
    const char *z;
    int k, np = 0;
    for(k=4; k<8 && a[k][0]; k++) azParam[np++] = a[k];
    if( np&1 ) azParam[np++] = "";
    z = sqlite3_create_filename(a[1], a[2], a[3], np/2, azParam);
    printf("fname");
    kzStr(sqlite3_filename_database(z));
    kzStr(sqlite3_filename_journal(z));
    kzStr(sqlite3_filename_wal(z));
    for(k=-1; k<3; k++) kzStr(sqlite3_uri_key(z, k));
    kzStr(sqlite3_uri_parameter(z, "a"));
    printf(" %lld %d %d\n", sqlite3_uri_int64(z, "a", 77), sqlite3_uri_boolean(z, "a", 0),
           sqlite3_uri_boolean(z, "a", 1));
    sqlite3_free_filename(z);
  }else if( IS("@glob") ){ printf("glob %d\n", sqlite3_strglob(OPT(a[1]), OPT(a[2])));
  }else if( IS("@like") ){ printf("like %d\n", sqlite3_strlike(OPT(a[1]), OPT(a[2]), atoi(a[3])));
  }else if( IS("@vers") ){
    printf("vers %s %d %s %d %s\n", sqlite3_libversion(), sqlite3_libversion_number(), sqlite3_sourceid(),
           sqlite3_errcode(0), sqlite3_errstr(SQLITE_BUSY));
  }else if( IS("@null") ){ kzNull();
  }else return 0;
#undef IS
#undef OPT
  return 1;
}
