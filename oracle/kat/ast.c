/* The AST oracle (decision 0006): known answers for the trees the grammar's actions build, before the code
** generators that take them exist. It builds on oracle/build/sqlite3-ast.c, the amalgamation as patch-ast.py
** changes it: the actions call the hooks of ast-hooks.h in place of those code generators, and each hook
** records its call and its arguments as text (sqlite3TreeView for the trees), as the port's stubs do.
**
** For each statement, sqlite3RunParser runs on a fresh Parse and the record is captured, then printed with the
** outcome:
**   q <hex sql>
**   r <hex record>
**   e <rc> <nErr> <pParse.nErr> <tail> <errByteOffset> <hex message|!>
** Built with -DSQLITE_DEBUG, for sqlite3TreeView. Usage: ast > packages/sqlite/tests/data/ast.kat
**
** "ast-cg codegen" is the codegen oracle (codegen.kat): see codegenCase. It is this file built without
** SQLITE_DEBUG (build/ast-cg), which would change the code generated.
**
** "ast schema" is the schema oracle (schema.kat): see schemaCase below. "ast resolve" is the resolve oracle
** (resolve.kat): see resolveCase. */
#include "sqlite3-ast.c"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "parse_corpus.h"

/* Statements for the actions beyond azParseSql: each builder, the spans, the flags and the errors they raise */
static const char *azAstSql[] = {
  "select a, b+1 as c from t1 where x>5 order by 1 limit 3",
  "select * from t1, t2 as u, main.t3 natural join t4 left outer join t5 on t5.a=t4.a cross join t6 using(a,b)",
  "select * from a right join b on 1 full outer join c on 2",
  "select * from a natural left join b",
  "select * from a left left join b",
  "select * from a natural natural join b",
  "select * from a outer join b",
  "select * from a natural join b on 1",
  "select * from a join b using(x) on 1",
  "select * from a bogus join b",
  "select * from a left bogus join b",
  "select * from a left inner join b",
  "select * from t indexed by i1, u not indexed",
  "select * from (select 1), (select 2) as s",
  "select * from (t1, t2)",
  "select * from (t1 join t2 on 1) as x",
  "select * from (t1 join t2) join t3",
  "select * from ((t1))",
  "select * from main.f(1, 2) as g",
  "select * from f() join t1",
  "select * from pragma_table_info('t') where name='x'",
  "with w(x) as (select 1) select * from w join t2 using(y) group by x having count(*)>1",
  "with recursive r(n) as (select 1 union all select n+1 from r where n<10) select n from r",
  "with a as materialized (select 1), b as not materialized (select 2) select * from a, b",
  "with a(x,y) as (values(1,2)) insert into t select * from a",
  "with a as (select 1) update t set x=1 where y in a",
  "with a as (select 1) delete from t where x in a",
  "with a as (select 1), a as (select 2) select 1",
  "select 1 union select 2 except select 3 intersect select 4 union all select 5",
  "select 1 union select 2 order by 1",
  "select 1 order by 1 union select 2",
  "select 1 limit 1 union select 2",
  "values(1,2),(3,4),(5,6)",
  "values(1),(2) union all values(3)",
  "select * from (values(1,'a'),(2,'b'))",
  "values(1,2),(3)",
  "insert into t values(1,2),(3,4)",
  "insert into t(a,b) values(1,2),(3,x),(5,6)",
  "insert into t select * from u",
  "insert into t default values",
  "insert or replace into t(a) values(1)",
  "replace into main.t as x values(1)",
  "insert into t values(1) on conflict do nothing",
  "insert into t values(1,2) on conflict(a) do update set b=excluded.b",
  "insert into t values(1) on conflict(a) where a>0 do update set b=1 where b<0 on conflict do nothing",
  "insert into t values(1) on conflict(a collate nocase desc) do nothing",
  "insert into t values(1) returning *",
  "insert into t values(1) returning a, b as c, t.*",
  "update t set a=1, (b,c)=(2,3), d=d+1 where e=4 returning a",
  "update or ignore main.t as x indexed by i set a=1 from u, v where u.a=x.a",
  "update t set (a,b)=(select 1,2)",
  "update t set (a,b)=(1,2,3)",
  "delete from t where a=1",
  "delete from main.t as x indexed by i returning *",
  "create table t(a integer primary key autoincrement, b text default 'x' not null, check(a>0))",
  "create table t(a primary key desc on conflict replace, b unique, c references u(x) on delete cascade on update set null)",
  "create table t(a, b, primary key(a, b), unique(b collate nocase), foreign key(a) references u(x) deferrable initially deferred)",
  "create table t(a default -1, b default +2, c default (1+2), d default 'x', e default x'00', f default null, g default true, h default current_time)",
  "create table t(a default -'x', b default \"q\", c default 1.5e3, d default -0x10)",
  "create table t(a as (b+1) stored, b generated always as (c*2) virtual, c int collate binary)",
  "create table t(a int constraint pk primary key constraint nn not null constraint ck check(a>0) constraint d default 1)",
  "create temp table if not exists main.t(a varchar(10), b decimal(10,2), c unsigned big int)",
  "create table t(a) without rowid, strict",
  "create table t as select 1 as x",
  "create table t(a, constraint c1 check(a<>0) on conflict fail)",
  "create table t(a references u, b references u(x,y) match full not deferrable)",
  "create table t(a, foreign key(a) references u on insert set default)",
  "create unique index if not exists main.i on t(a collate nocase desc, b+1) where c>0",
  "create index i on t(a asc, b)",
  "create view v(x,y) as select 1, 2",
  "create temp view if not exists main.v as select * from t",
  "create trigger tr after update on t begin update t2 set a=new.a where b=old.b; end",
  "create temp trigger if not exists main.tr before insert on t for each row when new.a>0 begin insert into u values(new.a); delete from u where a=new.a; select raise(ignore); end",
  "create trigger tr instead of update of a, b on v begin insert or replace into u(x) select a from t; update or fail u set x=1; end",
  "create trigger tr after delete on t begin insert into u values(1) on conflict do nothing; select raise(abort, 'no'); select raise(rollback, 'x'); select raise(fail, 'y'); end",
  "create trigger tr after insert on t begin insert into main.u values(1); end",
  "create trigger tr after insert on t begin update main.u set x=1; end",
  "create trigger tr after insert on t begin delete from main.u; end",
  "create trigger tr after insert on t begin update u indexed by i set x=1; end",
  "create trigger tr after insert on t begin delete from u indexed by i; end",
  "create trigger tr after insert on t begin update u set x=1 from v where v.a=u.a; end",
  "create trigger tr after insert on t begin insert into u values(1) returning *; end",
  "drop table if exists main.t",
  "drop view v",
  "drop index if exists i",
  "drop trigger if exists main.tr",
  "begin", "begin deferred transaction", "begin immediate", "begin exclusive transaction x",
  "commit", "end transaction", "rollback", "rollback to savepoint s", "savepoint s", "release savepoint s", "release s",
  "pragma main.cache_size=-100", "pragma cache_size=on", "pragma foreign_keys", "pragma table_info(t)",
  "pragma x = 'abc'", "pragma x = -5", "pragma x = +5", "pragma main.x(y)",
  "attach database 'f.db' as aux key 'k'", "attach 'f.db' as aux", "detach database aux", "detach aux",
  "vacuum", "vacuum main", "vacuum into 'f.db'", "vacuum aux into :name",
  "analyze", "analyze main", "analyze main.t",
  "reindex", "reindex t", "reindex main.i",
  "alter table main.t rename to u", "alter table t add column c int default 1",
  "alter table t add d text not null default ''", "alter table t drop column c", "alter table t drop d",
  "alter table t rename column a to b", "alter table t rename a to b",
  "create virtual table t using fts5(a, b, tokenize='porter')",
  "create virtual table if not exists main.t using rtree(id, x0, x1)",
  "create virtual table t using m",
  "create virtual table t using m(a (b c) [d], 'e' \"f\", ((g)))",
  "explain select 1", "explain query plan select 1",
  "select x in (1,2,3), y not in (), z in (select 1), w not in t, v in main.f(1), u in (1)",
  "select x in (), y in t, z not in (2)",
  "select y not like 'a%' escape '\\', z glob 'x*', w regexp 'q', v match 'm', u not glob 'g'",
  "select cast(z as int), cast(1 as varchar(10)), cast(x as)",
  "select ?, ?1, ?3, ?, :a, @b, $c, :a, ?2",
  "select ?0", "select ?1000000", "select ?250000", "select ?32767", "select ?32766", "select #1",
  "select case when a then 1 when b then 2 else 3 end, case x when 1 then 'a' end",
  "select a between 1 and 2, b not between 3 and 4",
  "select a is null, b isnull, c notnull, d not null, e is not null, f is g, h is not i",
  "select a is distinct from b, c is not distinct from d",
  "select a is true, b is not false, c is null",
  "select true, false, not true, -1, +1, ~1, - -1, not not x",
  "select a collate nocase, (b collate binary) collate rtrim",
  "select a || b, a -> 'x', a ->> 'y', a & b | c << 1 >> 2, a % b * c / d - e + f",
  "select a < b <= c > d >= e = f == g <> h != i",
  "select a and b or c and not d",
  "select exists (select 1), not exists (select 2), (select 3)",
  "select (1, 2), (1, 2) = (3, 4), (a, b) in (select 1, 2)",
  "select x'0102', X'', 'it''s', \"dq\", [br], `bt`, 1.5, .5e-3, 0x1F, 1_000, 12345678901234567890",
  "select count(*), count(distinct a), count(), max(a, b), f(all a)",
  "select count(distinct)", "select f(distinct a, b)", "select f(*) filter (where 1)",
  "select group_concat(a order by b desc, c), string_agg(distinct a, ',' order by a)",
  "select sum(a) filter (where a>0), count(*) filter (where b) over w from t window w as (partition by c)",
  "select sum(x) over (partition by y order by z rows between 1 preceding and current row) from t",
  "select sum(x) over (order by y range between unbounded preceding and unbounded following exclude ties) from t",
  "select sum(x) over (groups between current row and 2 following exclude current row) from t",
  "select sum(x) over (rows 2 preceding exclude group), sum(y) over (rows unbounded preceding exclude no others) from t",
  "select sum(x) over w2 from t window w1 as (partition by a), w2 as (w1 order by b), w3 as (w2 rows current row)",
  "select sum(x) over (w1 rows between 1 following and 2 following) from t window w1 as ()",
  "select sum(x) over (rows between unbounded following and current row) from t",
  "select sum(x) over (rows between current row and unbounded preceding) from t",
  "select sum(x) over (rows between 1 following and current row) from t",
  "select sum(x) over (rows between current row and 1 preceding) from t",
  "select sum(x) over (rows between ? preceding and ? following) from t",
  /* frame offsets that are function calls: constant only for a known, non-aggregate, deterministic or
  ** slow-changing function (exprNodeIsConstantFunction, which finds functions with sqlite3FindFunction) */
  "select sum(x) over (rows between abs(1) preceding and current row) from t",
  "select sum(x) over (rows between random() preceding and current row) from t",
  "select sum(x) over (rows between count(*) preceding and current row) from t",
  "select sum(x) over (rows between nosuch(1) preceding and current row) from t",
  "select sum(x) over (rows between date('now') preceding and current row) from t",
  "select sum(x) over (rows between max(1,2) preceding and current row) from t",
  "select sum(x) over (rows between max(1) preceding and current row) from t",
  "select sum(x) over (rows between ABS(abs(-1)) preceding and coalesce(1,2) following) from t",
  "select sum(x) over (rows between coalesce() preceding and current row) from t",
  "select sum(x) over (rows between row_number() preceding and current row) from t",
  "select sum(x) over (rows between abs(y) preceding and current row) from t",
  "select sum(x) over (rows between unlikely(1) preceding and current row) from t",
  "select sum(x) over (range between 'a' preceding and current row) from t",
  "select f(a) over () from t",
  "select f(a order by b) over () from t",
  "select f(a order by b) filter (where c) over w from t window w as ()",
  "select f(*) over (), f(*) filter (where 1) over w from t window w as ()",
  "select a from t window w as (), w as ()",
  "select * from t where a = 1 and b = 2 and c = 3 and d = 4",
  "select * from t where 0 and a",
  "select * from t where 1 and a",
  "select * from t where a and 0",
  "select * from t where a and false",
  "select * from t limit 1, 2",
  "select * from t limit 1 offset 2",
  "select a.*, main.t.b, t.c.d from t as a",
  "select a from t group by 1, 2 having 1 order by a asc nulls first, b desc nulls last, c nulls first",
  "select distinct a, all b from t",
  "select rowid, oid, _rowid_ from t",
  "select raise(ignore)",
  "select 1 from t where a in (select b from u order by 1 limit 1)",
  "select (select 1 union select 2)",
  "select * from t where exists (values (1),(2))",
  "select 'a' 'b'",
  "select a b c",
  "select f(a,)",
  "select 1 + ",
  "select count(*) order by",
  "select x from t where a ->",
  "select current_date, current_timestamp, current_time",
  "select null, -null, (null)",
  "select +'abc', -'abc', -x'01', -(1)",
  "select 1 as \"a\", 2 \"b\", 3 'c', 4 [d], 5 as `e`",
  "select 9223372036854775807, -9223372036854775808, 9223372036854775808, -9223372036854775809",
  "select 2147483647, -2147483648, 2147483648, 0x7fffffff, 0xffffffff, 0x8000000000000000",
  "select 1_0, 1__0, 1_, 0x_1, 1e_1",
  "select 1 from t where a = ?1 and b = ?1 and c = :x and d = :x",
  "select abs(1), coalesce(a, b), ifnull(a, 1), iif(a, b, c), nullif(a, b), likely(a), unlikely(b), likelihood(c, 0.5)",
  "select date('now'), random(), changes(), sqlite_version()",
  "select a from t where a in (1, 2) and b in (1)",
  "select (select a from u where u.x = t.x) from t",
  "select * from t, (select * from u) as v join w using (k)",
  "select * from t join (u join v on 1) using(x)",
  "select * from t left join u",
  "select * from t as x(a, b)",
  "select 1;select 2",
  "select 1; select 2;",
  ";;select 1",
  "select (((1)))",
  "select a = 1 = 2",
  "select a not null not null",
  "select - - - 1",
  "select x'0g'",
  "select 'unterminated",
  "select [unterminated",
  "select 1e",
  "select 1x",
  "select 0x",
  "select $",
  "select ?a",
  "select @",
  "select a from t order by a collate",
  "create table t(a, b, primary key(a autoincrement))",
  "create table t(a integer, primary key(a desc autoincrement))",
  "create table t(a default (select 1))",
  "create table t(a check(b in (select 1)))",
  "create table t(a int, b int, c as (a+b) stored, d as (c*2))",
  "create table t(a int primary key, b, unique(a, b) on conflict ignore, check(a) on conflict rollback)",
  "create table t(\"a\" int, [b] text, `c` blob, 'd' real)",
  "create table \"t\"(a)",
  "create table t(a) without rowid",
  "create table t(a) strict",
  "create table t(a) without rowid without rowid",
  "create table t(a) without x",
  "create table t(a) strict, strict",
  "create table t(a) foo",
  "create table t(a int not null on conflict abort, b text null)",
  "create table t(a int not null not null)",
  "create table t(a int default 1 default 2)",
  "create table t(a collate x collate y)",
  "create table t(a as (1) as (2))",
  "create table t(a primary key primary key)",
  "create table t(a references b (c) on delete restrict on delete no action)",
  "create table t(a references b match simple)",
  "create table t(a, foreign key (a) references b (c) on update cascade not deferrable initially immediate)",
  "select (a,b) in ((1,2),(3,4)) from t",
  "select (a,b) in ((1,2),(3,4,5)) from t",
  "select (a,b) in ((1,2)) from t",
  "select (1,2,3) not in ((1,2,3),(4,5,6),(7,8,9))",
  "select (a,b) in ((1,2),(3,4)), (c,d) in ((5,6))",
};

static void hexBytes(const char *z, size_t n){
  size_t i;
  if( n==0 ){ printf("-"); return; }
  for(i=0; i<n; i++) printf("%02x", (unsigned char)z[i]);
}

/* The codegen oracle's dump of a statement's program (see codegenCase), then, for a program that is ready and
** neither opens a table nor calls a function (their implementations come with E19 in the port), its rows. */
/* The lines of the instructions aOp[0..nOp) of a program of v: "o" each, and after an OP_Program "g" with the index
** of its sub-program in the list v->pProgram. Returns 0 if one of them keeps the program from being run. */
static int katDumpOps(sqlite3 *db, Vdbe *v, Op *aOp, int nOp){
  int i, canRun = 1;
  for(i=0; i<nOp; i++){
    Op *pOp = &aOp[i];
    char *z = sqlite3VdbeDisplayP4(db, pOp);
    printf("o %s %d %d %d %d ", sqlite3OpcodeName(pOp->opcode), pOp->p1, pOp->p2, pOp->p3, (int)pOp->p5);
    if( z ){
      hexBytes(z, strlen(z));
    }else{
      printf("!");
    }
    printf("\n");
    sqlite3DbFree(db, z);
    if( pOp->opcode==OP_Program ){
      SubProgram *p;
      int n = 0;
      for(p=v->pProgram; p && p!=pOp->p4.pProgram; p=p->pNext) n++;
      printf("g %d\n", p ? n : -1);
    }
    if( pOp->opcode==OP_OpenRead || pOp->opcode==OP_Transaction || pOp->opcode==OP_Function
     || pOp->opcode==OP_PureFunc || pOp->opcode==OP_AggStep || pOp->opcode==OP_AggFinal
     || pOp->opcode==OP_Program || pOp->opcode==OP_JournalMode ){
      canRun = 0;
    }
  }
  return canRun;
}

static void katDumpProgram(sqlite3 *db, Parse *pParse){
  Vdbe *v = pParse->pVdbe;
  int i, canRun;
  if( v==0 ){
    printf("p none\n");
    return;
  }
  canRun = v->eVdbeState==VDBE_READY_STATE;
  if( canRun ){
    printf("p %d %d %d %d %d %x %d %d\n", v->nOp, (int)v->eVdbeState, v->nMem, v->nCursor, v->nVar, v->expmask,
           (int)v->usesStmtJournal, (int)v->changeCntOn);
  }else{
    printf("p %d %d\n", v->nOp, (int)v->eVdbeState);
  }
  if( !katDumpOps(db, v, v->aOp, v->nOp) ) canRun = 0;
  {
    /* The programs of the triggers, each with its size, its memory cells and cursors, and the index of the first
    ** with its token (that of the same trigger) */
    SubProgram *p, *q;
    for(p=v->pProgram; p; p=p->pNext){
      int n = 0;
      for(q=v->pProgram; q->token!=p->token; q=q->pNext) n++;
      printf("s %d %d %d %d\n", p->nOp, p->nMem, p->nCsr, n);
      katDumpOps(db, v, p->aOp, p->nOp);
    }
  }
  if( katCodegenMode & 4096 ){
    /* The result columns' names: COLNAME_NAME, _DECLTYPE, _DATABASE, _TABLE and _COLUMN, '!' for none (of the
    ** SELECT's columns: EXPLAIN's own column names are not stored in aColName) */
    int j;
    for(i=0; i<v->nResAlloc; i++){
      printf("c %d", i);
      for(j=0; j<COLNAME_N; j++){
        const char *zName = (const char*)sqlite3_value_text(&v->aColName[i + j*v->nResAlloc]);
        printf(" ");
        if( zName ){
          hexBytes(zName, strlen(zName));
        }else{
          printf("!");
        }
      }
      printf("\n");
    }
  }
  if( canRun ){
    int rc;
    while( (rc = sqlite3_step((sqlite3_stmt*)v))==SQLITE_ROW ){
      printf("x");
      for(i=0; i<v->nResColumn; i++){
        Mem *pM = &v->pResultRow[i];
        int t = sqlite3_value_type(pM);
        printf(" %d ", t);
        if( t==SQLITE_NULL ){
          printf("!");
        }else if( t==SQLITE_BLOB ){
          hexBytes((const char*)sqlite3_value_blob(pM), (size_t)sqlite3_value_bytes(pM));
        }else{
          const char *z = (const char*)sqlite3_value_text(pM);
          hexBytes(z, (size_t)sqlite3_value_bytes(pM));
        }
      }
      printf("\n");
    }
    printf("x end %d ", rc);
    if( v->zErrMsg ){
      hexBytes(v->zErrMsg, strlen(v->zErrMsg));
    }else{
      printf("!");
    }
    printf("\n");
  }
  sqlite3VdbeFinalize(v);
  pParse->pVdbe = 0;
}

static void runOne(sqlite3 *db, const char *zSql){
  Parse sParse;
  char *zRec = 0;
  size_t nRec = 0;
  FILE *pSaved;
  int nErr;
  db->errByteOffset = -1;
  sqlite3ParseObjectInit(&sParse, db);
  fflush(stdout);
  pSaved = stdout;
  stdout = open_memstream(&zRec, &nRec);
  nErr = sqlite3RunParser(&sParse, zSql);
  fflush(stdout);
  fclose(stdout);
  stdout = pSaved;
  printf("q "); hexBytes(zSql, strlen(zSql)); printf("\n");
  printf("r "); hexBytes(zRec, nRec); printf("\n");
  printf("e %d %d %d %d %d ", sParse.rc, nErr, sParse.nErr, (int)(sParse.zTail - zSql), db->errByteOffset);
  if( sParse.zErrMsg ){
    hexBytes(sParse.zErrMsg, strlen(sParse.zErrMsg));
    sqlite3DbFree(db, sParse.zErrMsg);
    sParse.zErrMsg = 0;
  }else{
    printf("!");
  }
  printf("\n");
  free(zRec);
  if( katCodegen ) katDumpProgram(db, &sParse);
  sqlite3ParseObjectReset(&sParse);
}

/* ---- The schema oracle (E12): "ast schema" ----
** Each case runs its statements on a new database file with the hooks passing through (katPass), so that they
** build a real schema, and prints the rows of sqlite_schema. A new connection then reads the file: the case prints
** what sqlite3InitOne reads before the rows, runs sqlite3Init (the hooks pass through while db->init.busy), and
** prints the outcome and the schemas as the port's test prints them:
**   case <n>
**   row <iDb> <type> <name> <tbl_name> <rootpage> <sql>  (each in hex, "-" if empty, "!" if NULL)
**   db <iDb> <name> <bt> <meta 1..5> <mxPage>        (bt 0: no b-tree, then no meta)
**   init <rc> <hex message|!> enc=<db enc> flags=<db flags> mDbFlags=<db mDbFlags>
**   schema <iDb> file_format enc schemaFlags iGeneration cookie seqtab
**   table, col, index and fkey lines, and the trees (sqlite3TreeView) of DEFAULTs, CHECKs, views, partial
**   indexes and index expressions, each followed by "."
**   unlink <trigger|index|table> <hex name>          (then mDbFlags and the schema of main again: schemaUnlink)
**   fires <table> <trigger>...                       (the triggers a table still lists) */
static const char *azSchemaCase[] = {
  "CREATE TABLE t1(a, b, c)",
  "CREATE TABLE t(a INTEGER PRIMARY KEY, b TEXT NOT NULL, c REAL DEFAULT 3.5, d BLOB, e VARCHAR(30) COLLATE nocase,"
  " f DECIMAL(10,2), g \"unsigned big int\", h)",
  "CREATE TABLE ty(a INT, b INTEGER, c TINYINT, d CHARACTER(20), e NCHAR(55), f CLOB, g TEXT, h BLOB, i REAL,"
  " j DOUBLE, k \"DOUBLE PRECISION\", l FLOAT, m NUMERIC, n BOOLEAN, o DATE, p DATETIME, q CHARINT, r BLOBINT,"
  " s \"floating point\", t VARCHAR(255), u CHAR(1000000), v BLOB(12), w \"text\", x ANY, y int8 generated, z,"
  " za \"REAL NUMBER\", zb BIGREAL, zc \"blob real\", zd \"real blob\")",
  "CREATE TABLE pk(a, b, c UNIQUE, PRIMARY KEY(a DESC, b), UNIQUE(b, c), UNIQUE(c))",
  "CREATE TABLE pk2(a INTEGER PRIMARY KEY DESC, b UNIQUE NOT NULL ON CONFLICT FAIL, c UNIQUE)",
  "CREATE TABLE pk3(a INTEGER, b, PRIMARY KEY(a COLLATE nocase)); CREATE TABLE pk4(a integer PRIMARY KEY ON CONFLICT "
  "REPLACE, b); CREATE TABLE pk5(a INT PRIMARY KEY, b)",
  "CREATE TABLE ai(id INTEGER PRIMARY KEY AUTOINCREMENT, x); CREATE TABLE ai2(y INTEGER PRIMARY KEY AUTOINCREMENT)",
  "CREATE TABLE wr(a TEXT, b INT, c, d, PRIMARY KEY(b, a, b)) WITHOUT ROWID; CREATE INDEX wri ON wr(c);"
  " CREATE UNIQUE INDEX wru ON wr(d, a); CREATE INDEX wrb ON wr(b, c DESC)",
  "CREATE TABLE wi(id INTEGER PRIMARY KEY, v, w UNIQUE) WITHOUT ROWID",
  "CREATE TABLE wd(a, b, c, PRIMARY KEY(c DESC, a)) WITHOUT ROWID; CREATE INDEX wdi ON wd(b);"
  " CREATE TABLE wk(a, b UNIQUE, c, PRIMARY KEY(a DESC, c)) WITHOUT ROWID",
  "CREATE TABLE st(a INT, b TEXT, c ANY, d INTEGER PRIMARY KEY, e REAL, f BLOB) STRICT;"
  " CREATE TABLE st2(a TEXT PRIMARY KEY, b ANY) STRICT, WITHOUT ROWID",
  "CREATE TABLE ck(a INT CHECK(a>0), b CHECK(b<>a AND length(b)<10) CONSTRAINT named CHECK(a+b IS NOT NULL), c,"
  " CHECK( c IN (1,2,3) ), CONSTRAINT \"two\" CHECK(c NOT NULL), CHECK(\"a\" > 'x' COLLATE nocase))",
  "CREATE TABLE g(a INT, b AS (a*2), c GENERATED ALWAYS AS (a+b) STORED, d TEXT AS (upper(e)) VIRTUAL, e,"
  " f INT GENERATED ALWAYS AS (e) UNIQUE)",
  "CREATE TABLE d(a DEFAULT 1, b DEFAULT -2.5, c DEFAULT 'x', d DEFAULT (1+2), e DEFAULT CURRENT_TIMESTAMP,"
  " f DEFAULT NULL, g DEFAULT x'00ff', h DEFAULT true, i DEFAULT (abs(-1)), j DEFAULT +7, k DEFAULT ('a'||'b'))",
  "CREATE TABLE p(id INTEGER PRIMARY KEY, k UNIQUE); CREATE TABLE c1(x REFERENCES p, y REFERENCES p(k)"
  " ON DELETE CASCADE ON UPDATE SET NULL DEFERRABLE INITIALLY DEFERRED, z, FOREIGN KEY(z, x) REFERENCES p(id, k)"
  " ON DELETE RESTRICT); CREATE TABLE c2(w REFERENCES p(id) ON DELETE SET DEFAULT ON UPDATE NO ACTION"
  " NOT DEFERRABLE, v REFERENCES nowhere MATCH full, FOREIGN KEY(v) REFERENCES c1 DEFERRABLE INITIALLY IMMEDIATE)",
  "CREATE TABLE ix(a, b, c, d INT, e TEXT COLLATE nocase); CREATE INDEX i1 ON ix(a); CREATE UNIQUE INDEX i2 ON"
  " ix(b DESC, c COLLATE rtrim); CREATE INDEX i3 ON ix(a+b, lower(e)); CREATE INDEX i4 ON ix(d) WHERE d>0 AND e IS"
  " NOT NULL; CREATE INDEX i6 ON ix(a,b,c,d,e,a,b); CREATE INDEX i7 ON ix(e COLLATE binary, 'b', \"c\")",
  "CREATE TABLE rp(a UNIQUE ON CONFLICT REPLACE, b UNIQUE, c PRIMARY KEY ON CONFLICT IGNORE, d UNIQUE ON CONFLICT"
  " ROLLBACK); CREATE UNIQUE INDEX rpx ON rp(d) ; CREATE INDEX rpy ON rp(b,c)",
  "CREATE TABLE vt(a, b); CREATE VIEW v1 AS SELECT a, b+1 FROM vt WHERE a>0; CREATE VIEW v2(x, y) AS SELECT *"
  " FROM main.vt; CREATE VIEW v3 AS WITH w AS (SELECT 1) SELECT * FROM w, vt   ;",
  "CREATE TABLE \"Tab One\"([col 1] INT, \"col\"\"2\" TEXT, `c3`, 'c4'); CREATE INDEX \"idx x\" ON \"Tab One\""
  "(\"col\"\"2\", 'c4')",
  "CREATE TABLE cv(id INTEGER PRIMARY KEY, a, b); CREATE INDEX cv1 ON cv(a, b, id); CREATE INDEX cv2 ON cv(b)",
  "PRAGMA encoding='UTF-16le'; CREATE TABLE u16(a TEXT COLLATE nocase, b); CREATE INDEX u16i ON u16(b)",
  "CREATE TABLE ins(a,b); INSERT INTO ins VALUES(1,2); CREATE INDEX insi ON ins(a)",
  /* Rows the reading rejects: written with writable_schema, which is then turned off again */
  "CREATE TABLE ok(a); PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('table','bad','bad',0,"
  "'CREATE TABLE bad(a, a)'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a); PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('index','oi','ok',5,NULL);"
  " PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a); PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('table','x','x',2,"
  "'CREATE TABLE y(a)'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a); PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('table','big','big',999,"
  "'CREATE TABLE big(a)'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a); PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('table','z','z',3,''); PRAGMA"
  " writable_schema=OFF",
  "CREATE TABLE ok(a); PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('table','n','n',NULL,"
  "'CREATE TABLE n(a)'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a); PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('table','m','m',2,"
  "'CREATE TABLE m(a CHECK(nosuch>0))'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a); PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('view','w','w',0,"
  "'create view w as select 1'), ('table','k','k',2,'create table k(a); garbage'),"
  " ('index','ok2','ok',2,'CREATE INDEX ok2 ON ok(nosuch)'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('table','q','q',2,"
  "'CREATE TABLE q(a, b CHECK(b>?))'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('table','q','q',2,"
  "'CREATE TABLE q(a DEFAULT (random()), b)'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('index','oki','ok',2,"
  "'CREATE INDEX oki ON ok(a) WHERE b>random()'); PRAGMA writable_schema=OFF",
  /* An unknown function is no error while reading a schema */
  "CREATE TABLE ok(a, b); PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('table','r','r',2,"
  "'CREATE TABLE r(a, c AS (a) STORED, d AS (nosuchfn(a)), e CHECK(nosuchfn(e)) DEFAULT (nosuchfn(1)))');"
  " PRAGMA writable_schema=OFF",
  "CREATE TABLE wide(c0, c1, c2, c3, c4, c5, c6, c7, c8, c9, c10, c11, c12, c13, c14, c15, c16, c17, c18, c19, c20, "
  "c21, c22, c23, c24, c25, c26, c27, c28, c29, c30, c31, c32, c33, c34, c35, c36, c37, c38, c39, c40, c41, c42, "
  "c43, c44, c45, c46, c47, c48, c49, c50, c51, c52, c53, c54, c55, c56, c57, c58, c59, c60, c61, c62, c63, c64, "
  "c65); CREATE INDEX wide1 ON wide(c61, c62, c63, c64)",
  "CREATE TABLE rq(a UNIQUE, b UNIQUE ON CONFLICT REPLACE, c UNIQUE)",
  "CREATE TABLE ok(a); PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('table','cf','cf',2,"
  "'CREATE TABLE cf(a UNIQUE ON CONFLICT FAIL, UNIQUE(a) ON CONFLICT IGNORE)'); PRAGMA writable_schema=OFF",
  "CREATE TABLE du(a UNIQUE, b UNIQUE); PRAGMA writable_schema=ON; UPDATE sqlite_schema SET rootpage=3"
  " WHERE name='sqlite_autoindex_du_2'; PRAGMA writable_schema=OFF",
  /* Triggers (E18 s1): in the hash table and on their tables, and the errors of CREATE TRIGGER while reading */
  "CREATE TABLE t1(a, b, c); CREATE TABLE t2(x INTEGER PRIMARY KEY, y); CREATE VIEW v1 AS SELECT a, x FROM t1, t2; CREATE TRIGGER r1 AFTER INSERT ON t1 BEGIN INSERT INTO t2 VALUES(new.a, new.b); END; CREATE TRIGGER r2 BEFORE UPDATE OF b, C ON t1 WHEN new.b>old.b AND new.c IN (SELECT y FROM t2) BEGIN UPDATE OR IGNORE t2 SET y=new.b, x=x+1 WHERE x=old.a; DELETE FROM t2 WHERE y IS NULL; SELECT 1, 'a  b'; END; CREATE TRIGGER r3 DELETE ON t1 BEGIN INSERT OR REPLACE INTO t2(y) SELECT old.c FROM t1 ORDER BY 1 LIMIT 3; END; CREATE TRIGGER \"r 4\" INSTEAD OF DELETE ON v1 FOR EACH ROW BEGIN SELECT RAISE(ABORT, 'x'); END; CREATE TRIGGER r5 AFTER UPDATE ON t2 BEGIN INSERT INTO t2 VALUES(1, 2) ON CONFLICT(x) DO UPDATE SET y=3 WHERE y>1; UPDATE t2 SET y=a FROM t1 WHERE a=x; END; CREATE TRIGGER r6 BEFORE INSERT ON t1 WHEN new.a BEGIN SELECT 1; END;",
  "CREATE TABLE T1(A); CREATE TRIGGER main.r1 AFTER INSERT ON t1 BEGIN DELETE FROM T1; END; CREATE TRIGGER R0 AFTER DELETE ON 't1' BEGIN SELECT * FROM t1; END",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','ok',0,'CREATE TRIGGER t AFTER INSERT ON aux.ok BEGIN SELECT 1; END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','ok',0,'CREATE TRIGGER t AFTER INSERT ON nosuch BEGIN SELECT 1; END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','vw',0,'CREATE TRIGGER t BEFORE INSERT ON vw BEGIN SELECT 1; END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','vw',0,'CREATE TRIGGER t AFTER INSERT ON vw BEGIN SELECT 1; END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','ok',0,'CREATE TRIGGER t INSTEAD OF INSERT ON ok BEGIN SELECT 1; END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','sqlite_master',0,'CREATE TRIGGER t INSERT ON sqlite_schema BEGIN SELECT 1; END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','ok',0,'CREATE TRIGGER t INSERT ON ok BEGIN SELECT 1; END'); INSERT INTO sqlite_schema VALUES('trigger','t','ok2',0,'CREATE TRIGGER t INSERT ON ok2 BEGIN SELECT 1; END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','ok',0,'CREATE TRIGGER t INSERT ON ok BEGIN SELECT * FROM temp.x; END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','ok',0,'CREATE TRIGGER t INSERT ON ok BEGIN DELETE FROM ok WHERE a IN (SELECT 1 FROM temp.x); END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','ok',0,'CREATE TRIGGER t INSERT ON ok BEGIN UPDATE ok SET a=(SELECT 1 FROM temp.x); END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','ok',0,'CREATE TRIGGER t INSERT ON ok BEGIN UPDATE ok SET a=1 FROM temp.x; END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','ok',0,'CREATE TRIGGER t INSERT ON ok BEGIN INSERT INTO ok VALUES(1, 2) ON CONFLICT(a) WHERE (SELECT 1 FROM temp.x) DO NOTHING; END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','ok',0,'CREATE TRIGGER t INSERT ON ok BEGIN INSERT INTO ok VALUES(1, 2) ON CONFLICT((SELECT 1 FROM temp.x)) DO NOTHING; END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','ok',0,'CREATE TRIGGER t INSERT ON ok BEGIN INSERT INTO ok VALUES(1, 2) ON CONFLICT(a) DO NOTHING ON CONFLICT(b) DO UPDATE SET a=(SELECT 1 FROM temp.x); END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','ok',0,'CREATE TRIGGER t INSERT ON ok BEGIN INSERT INTO ok VALUES(1, 2) ON CONFLICT(a) DO UPDATE SET a=1 WHERE (SELECT 1 FROM temp.x); END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','ok',0,'CREATE TRIGGER t INSERT ON ok WHEN (SELECT 1 FROM temp.x) BEGIN SELECT 1; END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','ok',0,'CREATE TRIGGER t INSERT ON ok BEGIN INSERT INTO ok VALUES(1, 2) RETURNING a; END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','ok',0,'CREATE TRIGGER t INSERT ON ok BEGIN INSERT INTO main.ok VALUES(1, 2); END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','ok',0,'CREATE TRIGGER t INSERT ON ok BEGIN INSERT INTO ok DEFAULT VALUES; END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','ok',0,'CREATE TRIGGER t INSERT ON ok BEGIN SELECT 1 END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','ok',0,'CREATE TRIGGER t INSERT ON ok WHEN ?1 BEGIN SELECT 1; END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','u','ok',0,'CREATE TRIGGER t INSERT ON ok BEGIN SELECT 1; END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','ok2',0,'CREATE TRIGGER t INSERT ON ok BEGIN SELECT 1; END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','sqlite_t','ok',0,'CREATE TRIGGER sqlite_t INSERT ON ok BEGIN SELECT 1; END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','ok',0,'CREATE TRIGGER nodb.t INSERT ON ok BEGIN SELECT 1; END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','ok',0,'CREATE TRIGGER temp.t INSERT ON ok BEGIN SELECT 1; END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','ok',0,'CREATE TEMP TRIGGER t INSERT ON ok BEGIN SELECT 1; END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','ok',0,'CREATE TEMP TRIGGER main.t INSERT ON ok BEGIN SELECT 1; END'); PRAGMA writable_schema=OFF",
  "CREATE TABLE ok(a, b); CREATE TABLE ok2(a, b); CREATE VIEW vw AS SELECT * FROM ok; PRAGMA writable_schema=ON; INSERT INTO sqlite_schema VALUES('trigger','t','ok',0,'CREATE TRIGGER t UPDATE OF nosuch ON ok BEGIN SELECT nosuch; UPDATE nosuch SET a=1; END'); PRAGMA writable_schema=OFF",
  /* Several triggers on a table, of which schemaUnlink drops some (E13) */
  "CREATE TABLE t1(a, b); CREATE TABLE t2(a);"
  "CREATE TRIGGER r1 AFTER INSERT ON t1 BEGIN SELECT 1; END;"
  "CREATE TRIGGER r2 AFTER UPDATE ON t1 BEGIN SELECT 2; END;"
  "CREATE TRIGGER r3 AFTER DELETE ON t1 BEGIN SELECT 3; END;"
  "CREATE TRIGGER r4 BEFORE INSERT ON t1 BEGIN SELECT 4; END;"
  "CREATE TRIGGER r5 BEFORE UPDATE ON t1 BEGIN SELECT 5; END;"
  "CREATE TRIGGER r6 BEFORE DELETE ON t2 BEGIN SELECT 6; END;"
  "CREATE TRIGGER r7 BEFORE INSERT ON t2 BEGIN SELECT 7; END;",
};

static void schemaStr(const char *z){
  printf(" %s", z ? z : "!");
}
static void schemaTree(const char *zLabel){
  printf("%s\n", zLabel);
  fflush(stdout);
}
static void schemaDump(sqlite3 *db, int iDb){
  Schema *pSchema = db->aDb[iDb].pSchema;
  HashElem *k;
  printf("schema %d %d %d %d %d %d", iDb, pSchema->file_format, pSchema->enc, pSchema->schemaFlags,
         pSchema->iGeneration, pSchema->schema_cookie);
  schemaStr(pSchema->pSeqTab ? pSchema->pSeqTab->zName : 0);
  printf("\n");
  for(k=sqliteHashFirst(&pSchema->tblHash); k; k=sqliteHashNext(k)){
    Table *pTab = sqliteHashData(k);
    Index *pIdx;
    FKey *pFKey;
    int i, j;
    nKatPtrs = 0;
    printf("table %s tnum=%u tabFlags=%x iPKey=%d nCol=%d nNVCol=%d nRowLogEst=%d szTabRow=%d keyConf=%d"
           " eTabType=%d nTabRef=%u", pTab->zName, pTab->tnum, pTab->tabFlags, pTab->iPKey, pTab->nCol, pTab->nNVCol,
           pTab->nRowLogEst, pTab->szTabRow, pTab->keyConf, pTab->eTabType, pTab->nTabRef);
    if( IsOrdinaryTable(pTab) ) printf(" addColOffset=%d", pTab->u.tab.addColOffset);
    printf("\n");
    for(i=0; i<pTab->nCol; i++){
      Column *pCol = &pTab->aCol[i];
      printf("col %d %s", i, pCol->zCnName);
      schemaStr((pCol->colFlags & COLFLAG_HASTYPE) ? pCol->zCnName + strlen(pCol->zCnName) + 1 : 0);
      schemaStr(sqlite3ColumnColl(pCol));
      printf(" notNull=%d eCType=%d affinity=%d szEst=%d hName=%d iDflt=%d colFlags=%x\n", pCol->notNull,
             pCol->eCType, pCol->affinity, pCol->szEst, pCol->hName, pCol->iDflt, pCol->colFlags);
    }
    if( IsOrdinaryTable(pTab) && pTab->u.tab.pDfltList ){
      schemaTree("defaults");
      sqlite3TreeViewExprList(0, pTab->u.tab.pDfltList, 0, 0);
      schemaTree(".");
    }
    if( pTab->pTrigger ){
      Trigger *pTrig;
      printf("triggers");
      for(pTrig=pTab->pTrigger; pTrig; pTrig=pTrig->pNext) printf(" %s", pTrig->zName);
      printf("\n");
    }
    if( pTab->pCheck ){
      schemaTree("check");
      sqlite3TreeViewExprList(0, pTab->pCheck, 0, 0);
      schemaTree(".");
    }
    if( IsView(pTab) ){
      schemaTree("view");
      sqlite3TreeViewSelect(0, pTab->u.view.pSelect, 0);
      schemaTree(".");
    }
    for(pIdx=pTab->pIndex; pIdx; pIdx=pIdx->pNext){
      printf("index %s table=%s tnum=%u nKeyCol=%d nColumn=%d onError=%d idxType=%d uniqNotNull=%d isResized=%d"
             " isCovering=%d bAscKeyBug=%d bHasVCol=%d bHasExpr=%d hasStat1=%d szIdxRow=%d colNotIdxed=%llx\n",
             pIdx->zName, pIdx->pTable->zName, pIdx->tnum, pIdx->nKeyCol, pIdx->nColumn, pIdx->onError,
             pIdx->idxType, pIdx->uniqNotNull, pIdx->isResized, pIdx->isCovering, pIdx->bAscKeyBug, pIdx->bHasVCol,
             pIdx->bHasExpr, pIdx->hasStat1, pIdx->szIdxRow, (unsigned long long)pIdx->colNotIdxed);
      printf("key");
      for(j=0; j<pIdx->nColumn; j++){
        printf(" %d:%s:%d", pIdx->aiColumn[j], pIdx->azColl[j], pIdx->aSortOrder[j]);
      }
      printf("\nrowest");
      for(j=0; j<=pIdx->nKeyCol; j++) printf(" %d", pIdx->aiRowLogEst[j]);
      printf("\n");
      if( pIdx->pPartIdxWhere ){
        schemaTree("where");
        sqlite3TreeViewExpr(0, pIdx->pPartIdxWhere, 0);
        schemaTree(".");
      }
      if( pIdx->aColExpr ){
        schemaTree("exprs");
        sqlite3TreeViewExprList(0, pIdx->aColExpr, 0, 0);
        schemaTree(".");
      }
    }
    if( IsOrdinaryTable(pTab) ){
      for(pFKey=pTab->u.tab.pFKey; pFKey; pFKey=pFKey->pNextFrom){
        printf("fkey to=%s nCol=%d isDeferred=%d actions=%d,%d prevTo=%s nextTo=%s cols", pFKey->zTo, pFKey->nCol,
               pFKey->isDeferred, pFKey->aAction[0], pFKey->aAction[1],
               pFKey->pPrevTo ? pFKey->pPrevTo->pFrom->zName : "!",
               pFKey->pNextTo ? pFKey->pNextTo->pFrom->zName : "!");
        for(j=0; j<pFKey->nCol; j++){
          printf(" %d:%s", pFKey->aCol[j].iFrom, pFKey->aCol[j].zCol ? pFKey->aCol[j].zCol : "!");
        }
        printf("\n");
      }
    }
  }
  for(k=sqliteHashFirst(&pSchema->idxHash); k; k=sqliteHashNext(k)){
    Index *pIdx = sqliteHashData(k);
    printf("idxhash %s %s\n", k->pKey, pIdx->pTable->zName);
  }
  for(k=sqliteHashFirst(&pSchema->trigHash); k; k=sqliteHashNext(k)){
    Trigger *pTrig = sqliteHashData(k);
    TriggerStep *pStep;
    int j;
    nKatPtrs = 0;
    printf("trighash %s %s table=%s op=%d tr_tm=%d bReturning=%d schema=%d,%d columns", k->pKey, pTrig->zName,
           pTrig->table, pTrig->op, pTrig->tr_tm, pTrig->bReturning, sqlite3SchemaToIndex(db, pTrig->pSchema),
           sqlite3SchemaToIndex(db, pTrig->pTabSchema));
    for(j=0; pTrig->pColumns && j<pTrig->pColumns->nId; j++) printf(" %s", pTrig->pColumns->a[j].zName);
    printf("\n");
    if( pTrig->pWhen ){
      schemaTree("when");
      sqlite3TreeViewExpr(0, pTrig->pWhen, 0);
      schemaTree(".");
    }
    for(pStep=pTrig->step_list; pStep; pStep=pStep->pNext){
      printf("step op=%d orconf=%d own=%d", pStep->op, pStep->orconf, pStep->pTrig==pTrig);
      schemaStr(pStep->zTarget);
      printf(" ");
      if( pStep->zSpan ) hexBytes(pStep->zSpan, strlen(pStep->zSpan)); else printf("!");
      printf("\n");
      if( pStep->pSelect ){
        schemaTree("select");
        sqlite3TreeViewSelect(0, pStep->pSelect, 0);
        schemaTree(".");
      }
      if( pStep->pExprList ){
        schemaTree("exprlist");
        sqlite3TreeViewExprList(0, pStep->pExprList, 0, 0);
        schemaTree(".");
      }
      if( pStep->pWhere ){
        schemaTree("where");
        sqlite3TreeViewExpr(0, pStep->pWhere, 0);
        schemaTree(".");
      }
    }
  }
  for(k=sqliteHashFirst(&pSchema->fkeyHash); k; k=sqliteHashNext(k)){
    FKey *pFKey = sqliteHashData(k);
    printf("fkeyhash %s", k->pKey);
    for(; pFKey; pFKey=pFKey->pNextTo) printf(" %s", pFKey->pFrom->zName);
    printf("\n");
  }
}

static int schemaRow(void *pArg, int nCol, char **azVal, char **azCol){
  int iDb = *(int*)pArg;
  int i;
  (void)nCol; (void)azCol;
  printf("row %d", iDb);
  for(i=0; i<5; i++){
    printf(" ");
    if( azVal[i] ) hexBytes(azVal[i], strlen(azVal[i])); else printf("!");
  }
  printf("\n");
  return 0;
}

/* Unlinks every other trigger, then index, then table of main, as OP_DropTrigger, OP_DropIndex and OP_DropTable do,
** and dumps what is left. The tables of SQLite itself stay: DROP TABLE refuses them, and the schema keeps a pointer to
** sqlite_sequence. */
static void schemaUnlink(sqlite3 *db){
  static const char *const azType[] = { "trigger", "index", "table" };
  Schema *pSchema = db->aDb[0].pSchema;
  Hash *aHash[3];
  int i;
  aHash[0] = &pSchema->trigHash;
  aHash[1] = &pSchema->idxHash;
  aHash[2] = &pSchema->tblHash;
  for(i=0; i<3; i++){
    char *azName[200];
    int n = 0, k;
    HashElem *p;
    for(p=sqliteHashFirst(aHash[i]); p && n<200; p=sqliteHashNext(p)){
      if( i<2 || sqlite3StrNICmp(p->pKey, "sqlite_", 7)!=0 ) azName[n++] = sqlite3_mprintf("%s", p->pKey);
    }
    for(k=0; k<n; k++){
      if( k%2==0 ){
        printf("unlink %s ", azType[i]); hexBytes(azName[k], strlen(azName[k])); printf("\n");
        if( i==0 ) sqlite3UnlinkAndDeleteTrigger(db, 0, azName[k]);
        if( i==1 ) sqlite3UnlinkAndDeleteIndex(db, 0, azName[k]);
        if( i==2 ) sqlite3UnlinkAndDeleteTable(db, 0, azName[k]);
      }
      sqlite3_free(azName[k]);
    }
  }
  printf("mDbFlags=%x\n", db->mDbFlags);
  schemaDump(db, 0);
  {
    /* The triggers each table still lists */
    HashElem *p;
    for(p=sqliteHashFirst(&pSchema->tblHash); p; p=sqliteHashNext(p)){
      Table *pTab = sqliteHashData(p);
      Trigger *pTrig;
      if( pTab->pTrigger==0 ) continue;
      printf("fires"); schemaStr(pTab->zName);
      for(pTrig=pTab->pTrigger; pTrig; pTrig=pTrig->pNext) schemaStr(pTrig->zName);
      printf("\n");
    }
  }
}
static void schemaCase(int n, const char *zSql, const char *zFile){
  sqlite3 *db;
  char *zErr = 0;
  int iDb, rc;
  /* Build the schema, and print its rows while the hooks still pass through */
  remove(zFile);
  if( sqlite3_open(zFile, &db)!=SQLITE_OK ) exit(1);
  katPass = 1;
  rc = sqlite3_exec(db, zSql, 0, 0, &zErr);
  if( rc!=SQLITE_OK ){
    fprintf(stderr, "ast schema: case %d: %s\n", n, zErr);
    exit(1);
  }
  printf("case %d\n", n);
  iDb = 0;
  if( sqlite3_exec(db, "SELECT*FROM\"main\".sqlite_master ORDER BY rowid", schemaRow, &iDb, &zErr)!=SQLITE_OK ){
    fprintf(stderr, "ast schema: case %d: %s\n", n, zErr);
    exit(1);
  }
  katPass = 0;
  sqlite3_close(db);
  /* A new connection reads it */
  if( sqlite3_open(zFile, &db)!=SQLITE_OK ) exit(1);
  sqlite3_mutex_enter(db->mutex);
  for(iDb=0; iDb<2; iDb++){
    Btree *pBt = db->aDb[iDb].pBt;
    printf("db %d %s %d", iDb, db->aDb[iDb].zDbSName, pBt!=0);
    if( pBt ){
      u32 m;
      int i;
      sqlite3BtreeEnter(pBt);
      sqlite3BtreeBeginTrans(pBt, 0, 0);
      for(i=1; i<=5; i++){
        sqlite3BtreeGetMeta(pBt, i, &m);
        printf(" %u", m);
      }
      printf(" %u", sqlite3BtreeLastPage(pBt));
      sqlite3BtreeCommit(pBt);
      sqlite3BtreeLeave(pBt);
    }
    printf("\n");
  }
  zErr = 0;
  rc = sqlite3Init(db, &zErr);
  printf("init %d ", rc);
  if( zErr ){ hexBytes(zErr, strlen(zErr)); sqlite3DbFree(db, zErr); }else{ printf("!"); }
  printf(" enc=%d flags=%llx mDbFlags=%x\n", ENC(db), (unsigned long long)db->flags, db->mDbFlags);
  for(iDb=0; iDb<2; iDb++) schemaDump(db, iDb);
  schemaUnlink(db);
  sqlite3_mutex_leave(db->mutex);
  sqlite3_close(db);
  remove(zFile);
}

/* ---- The resolve oracle (E12): "ast resolve" ----
** Each case is a schema and SELECT statements. The schema is built on a new database file, and its rows and
** meta values printed, as the schema oracle does. A new connection then opens the file, without reading the
** schema: the first statement that looks up a table reads it (sqlite3ReadSchema). Each statement is parsed
** with katResolve set, so that the hook of sqlite3Select prepares the SELECT (sqlite3SelectPrep: expansion,
** name resolution, the types of subqueries' columns) and records the tree that results:
**   case <n>
**   row and db lines, as in the schema oracle
**   stmt <auth mode>
**   q, r and e lines, as in the AST oracle
** The mode of a statement is given by its first character: '@', '!' or '~' run it with the authorizer katAuth
** (ast-hooks.h) in mode 1, 2 or 3, and its calls are part of the record; '^' (mode 4) runs it with views
** disabled (SQLITE_DBCONFIG_ENABLE_VIEW off), '%' (mode 5) with full column names (PRAGMA full_column_names on
** and short_column_names off), '#' (mode 6) with a limit of 10 columns (SQLITE_LIMIT_COLUMN). */
typedef struct ResolveCase ResolveCase;
struct ResolveCase {
  const char *zSchema;
  const char *azSql[600];
  const char *zTemp;       /* The codegen oracle's: SQL that fills the temp schema of the new connection */
};
/* The statements of a case end at the first NULL: with -w, GCC drops initializers past the array's end without a
** word, so a case whose last slot is used may have lost statements. */
static void checkCaseSize(const ResolveCase *pCase){
  if( pCase->azSql[sizeof(pCase->azSql)/sizeof(pCase->azSql[0])-1] ){
    fprintf(stderr, "a case has too many statements for ResolveCase.azSql\n");
    exit(1);
  }
}
static const ResolveCase aResolveCase[] = {
  { "CREATE TABLE t1(a INTEGER PRIMARY KEY, b TEXT, c REAL DEFAULT 1.5, d BLOB);"
    "CREATE TABLE t2(a INT, b TEXT COLLATE nocase, e, f NUMERIC);"
    "CREATE TABLE t3(x, y, z, secret, hidden, badrc);"
    "CREATE INDEX t1b ON t1(b);"
    "CREATE VIEW v1 AS SELECT a, b AS bb, c+1 FROM t1 WHERE d IS NOT NULL;"
    "CREATE VIEW v2(p, q) AS SELECT a, e FROM t2;"
    "CREATE VIEW v3 AS SELECT * FROM v1, t3;"
    "CREATE VIEW v4 AS WITH w(n) AS (SELECT a FROM t2) SELECT n, x FROM w, t3;"
    "CREATE VIEW one AS SELECT * FROM two;"
    "CREATE VIEW two AS SELECT * FROM one;"
    "CREATE VIEW vbad AS SELECT * FROM nosuch;"
    "CREATE VIEW vsec AS SELECT secret, hidden, x FROM t3;"
    "CREATE TABLE wr(k TEXT PRIMARY KEY, v) WITHOUT ROWID;"
    "CREATE TABLE g(a INT, b AS (a*2), c TEXT AS (a||'x') STORED);"
    "CREATE TABLE st(i INT, t TEXT, r REAL, b BLOB, n ANY) STRICT;"
    "CREATE TABLE \"true\"(\"false\", \"rowid\", oid)",
    {
      /* tables, columns and stars */
      "select * from t1",
      "select a, b from t1 where c > 1 order by b",
      "select t1.*, t2.b, main.t2.e from t1, t2",
      "select x.a, x.rowid, y.* from t1 as x, main.t1 as y where x.a = y.oid",
      "select main.t1.a from main.t1",
      "select * from temp.t1",
      "select * from nosuch",
      "select * from main.nosuch",
      "select nosuch from t1",
      "select t9.a from t1",
      "select a from t1, t2",
      "select t1.* from t2",
      "select *",
      "select 1, 'x', null, 2.5",
      "select rowid, oid, _rowid_ from t1",
      "select rowid from wr",
      "select rowid, * from \"true\"",
      "select _rowid_ from \"true\"",
      "select * from g",
      "select * from st",
      "select * from wr",
      "select a as x, x+1 from t1",
      "select a as x from t1 where x > 1 group by x having x order by x",
      "select b, count(*), max(a), sum(c) filter (where a > 0) from t1 group by b having count(*) > 1 order by 2",
      "select count(*) from t1 where count(*) > 1",
      "select max(count(*)) from t1",
      "select a from t1 order by 1, 2",
      "select a from t1 group by 3",
      "select a, b from t1 order by b collate nocase desc, 1",
      "select a from t1 limit 5 offset 2",
      "select a from t1 limit a",
      "select abs(a), coalesce(b, 'x'), length(b), typeof(c), a+1, -a, not a, b||'z', a between 1 and 2 from t1",
      "select nosuch(1)",
      "select abs(1, 2)",
      "select a in (1, 2), a in (select a from t2), b like 'x%', c is null, case when a then b else c end from t1",
      "select cast(a as text), cast(b as integer), cast(c as numeric), cast(d as blob) from t1",
      "select \"a\", \"nosuch\", 'a' from t1",
      "select a from t1 where b = \"zz\"",
      "select true, false, a is true from t1",
      "select \"false\", \"true\".oid from \"true\" where \"false\" is not false",
      /* joins */
      "select * from t1 join t2 using(a)",
      "select * from t1 natural join t2",
      "select * from t1 left join t2 on t1.a = t2.a and t2.e > 1 where t1.b is null",
      "select * from t1 cross join t2 on t1.a = t2.a join t3 on x = e",
      "select * from t1 natural join t2 on 1",
      "select * from t1 natural join t2 using(a)",
      "select * from t1 join t2 using(nosuch)",
      "select * from t1 join t2 using(c)",
      "select * from t1 natural join t3",
      "select * from t1 right join t2 using(a)",
      "select * from t1 full outer join t2 using(a, b)",
      "select * from t1 join t2 using(a) right join g using(a)",
      "select * from t1 join t2 on 1 right join g using(a)",
      "select * from t1 join t2 using(a) join g using(a) full join st on 1",
      "select a from t1 join t2 using(a)",
      "select t1.a, t2.a, b from t1 natural join t2",
      "select * from t1 natural left join t2 natural join g",
      "select * from t1 as x join t1 as y using(a, b)",
      "select * from t1 indexed by t1b",
      "select * from t1 indexed by nosuch",
      "select * from t1 not indexed, t2",
      "select * from t1(1)",
      "select * from (t1 join t2 using(a)) join t3 on 1",
      "select * from t1 join (t2 join t3 on 1) using(a)",
      "select * from (t1 join t2 using(a)) as j",
      "select * from (t1 natural join t2) natural join g",
      "select t2.* from (t1 join t2 on 1)",
      "select * from t3 join (t1 right join t2 using(a)) on 1",
      "select t1.rowid from (t1 join t2 using(a))",
      /* subqueries */
      "select * from (select a, b from t1) as s",
      "select x.* from (select * from t2) x where x.e > 1",
      "select * from (select 1, 2, 3)",
      "select * from (select a, a, a, a, b, b from t1)",
      "select * from (select true, false, 1+1, a+1, 'x', nosuchcol from t1)",
      "select * from (select true, false, 1+1, a+1, 'x', t1.b, t1.a as \"q:1\", c as \"q\", d as \"Q\" from t1)",
      "select * from (select a, b, c, d, a+1, b||'x', cast(c as text), cast(a as numeric), count(*), abs(a), -a, +b from t1)",
      "select * from (select a from t1 union all select b from t2 union all select 1.5)",
      "select * from (select b from t1 union select a from t2), (select a from t1 union all select x'00' from t2)",
      "select * from (select a from t2 union all select cast(b as int) from t1), (select 1 union all select 'x')",
      "select * from (select b collate rtrim from t1), (select b from t2)",
      "select * from (select * from (select * from t1))",
      "select (select b from t2 where t2.a = t1.a) from t1",
      "select a from t1 where exists (select 1 from t2 where t2.a = t1.a and exists (select 1 from t3 where x = t1.b))",
      "select a from t1 where a in (select a from t2 where e = t1.c)",
      "select (select max(t1.a) from t2) from t1",
      "select (select count(*) from t2 where t2.a = t1.a), (select t1.a) from t1 group by b",
      "select a, (select a from t2 order by t1.b limit 1) from t1",
      "select * from t1 where a = (select a, b from t2)",
      "select * from t1, (select t1.a)",
      "select s.a, (select s.b) from (select a, b from t1) as s, (select a as z from t2) as u where u.z = s.a",
      "values(1, 2)",
      "select * from (values(1, 'a'))",
      /* views */
      "select * from v1",
      "select bb, a from v1 where bb > 'x'",
      "select * from v2 where p > 1",
      "select * from v3",
      "select * from v4",
      "select v1.a, x.bb from v1, v1 as x",
      "select * from v1 join v2 on a = p",
      "select * from one",
      "select * from vbad",
      "select rowid from v1",
      "select * from v1 indexed by t1b",
      "select * from v1(2)",
      /* common table expressions */
      "with w(x) as (select a from t1) select * from w",
      "with w as (select a, b from t1) select w.b, y.a from w, w as y",
      "with w(x, y) as (select a from t1) select * from w",
      "with w as materialized (select 1), u as not materialized (select 2) select * from w, u, w as w2",
      "with recursive r(n) as (select 1 union all select n+1 from r where n < 10) select n from r",
      "with recursive r(n) as (select 1 union select n+1 from r, t1 where n < a) select * from r, r as r2",
      "with r(n) as (select 1 union all select n+1 from r union all select n+2 from r) select n from r",
      "with r(n) as (select 1 union all select n+1 from r, r as q) select n from r",
      "with r(n) as (select 1 union all select (select n from r)) select n from r",
      "with r(n) as (select 1 union all select 2 from (select * from r)) select n from r",
      "with r(n) as (select n from r) select n from r",
      "with a as (select * from b), b as (select * from a) select * from a",
      "with r(n) as (select 1 intersect select n from r) select n from r",
      "with w as (select 1) select * from w indexed by i",
      "with w as (select 1) select * from w(3)",
      "with w as (select 1) select * from main.w",
      "with t1 as (select 5 as five) select * from t1, main.t1 as m",
      "with w as (select a from t1), u as (select * from w where a > 1) select * from u, w",
      "with w as (select a from t1) select * from (with w as (select b from t2) select * from w), w",
      "with w as (select a from t1) select (with u as (select * from w) select count(*) from u) from w",
      "with w(x) as (select a from t1) select * from v4, w",
      "with w(n) as (select 'outer') select * from v4",
      "with w as (select nosuch from t1) select 1",
      "with w as (select nosuch from t1) select * from w",
      "with recursive r(a, b) as (select a, b from t1 union all select r.a+1, t2.b from r join t2 using(a)) select * from r",
      /* compound SELECTs */
      "select a from t1 union select a from t2 order by 1",
      "select a, b from t1 union all select a, b from t2 order by b, a",
      "select a from t1 union select a, b from t2",
      "select a from t1 except select a from t2 intersect select x from t3 order by a",
      "select b from t1 union select b from t2 order by b collate nocase",
      "select b from t1 union all select b from t2 order by b collate nocase",
      "select a, b from t1 except select a, b from t2 order by 2 collate rtrim, 1 limit 3",
      "select b from t1 intersect select b from t2 order by nosuch",
      "select b from t1 union select b from t2 order by 2",
      "select b as k from t1 union select e from t2 order by k",
      "select a from t1 union select e from t2 order by e",
      "select * from (select b from t1 union select b from t2 order by 1 collate nocase) join t3",
      "select a from t1 where b in (select b from t2 union select y from t3 order by 1 collate binary)",
      /* the authorizer */
      "@select a, b from t1",
      "@select rowid, a from t1 as x where c > 1",
      "@select oid, v from wr, t2",
      "@select x, secret from t3",
      "@select x, hidden, t3.hidden + 1 from t3 where hidden is null order by hidden",
      "@select badrc from t3",
      "@select * from t3",
      "@select upper(b) from t1",
      "@select lower(b), abs(a), length(lower(b)) from t1",
      "@select hex(b) from t1",
      "@select count(*), max(a) from t1",
      "@select * from v1",
      "@select x from vsec",
      "@select * from vsec",
      "@select * from (select x, y from t3) as sq, (select a from t1)",
      "@select (select y from t3 where x = t1.a) from t1",
      "@select * from (select hidden from t3) as sq",
      "@with w as (select x, hidden from t3) select * from w",
      "@select main.t1.a from main.t1 join t2 using(a)",
      "@select 1",
      "!select 1",
      "!select a from t1",
      "~select 1",
      "@select * from nosuch",
      /* the other modes */
      "^select * from v1",
      "^select * from t1, (select * from v2)",
      "^select * from t1",
      "%select * from t1, t2",
      "%select * from (select * from t1, t2 as u), v1",
      "%select t2.*, x.* from t1 as x join t2 using(a)",
      "%select * from (t1 join t2 using(a))",
      "#select *, * from t3",
      "#select * from t1, t2, t3",
      "#select * from (select *, * from t3)",
      "#select x, y, z, secret, hidden, badrc, x, y, z, secret from t3",
      "#select x, y, z, secret, hidden, badrc, x, y, z, secret, hidden from t3",
      /* recursion that is not allowed */
      "with r(n) as (select 1 union all select n+1 from r where n in (select n from r)) select n from r",
      "with r(n) as (select 1 union select n from r where exists (select 1 from r)) select 1 from r",
      "with r(n) as (select 1 union all select n+1 from r, (select * from r) as q) select n from r",
      "with r(n) as (select 1 union all select n+1 from r order by (select max(n) from r)) select n from r",
      "with r(n) as (select 1 union all select n from r2), r2 as (select * from r) select * from r",
      "with r(n) as (select 1 union all select (select 1 from r2)), r2 as (select * from r) select * from r2",
      "with r(n) as (select n from t9 union all select n+1 from r) select n from r",
      "with r(n) as (select 1 union all select n+1 from r) select * from r as a join r as b using(n)",
      /* the tables of a view are not the CTEs of the statement that uses it */
      "with t1 as (select 5 as five) select * from v1",
      "with t1(a, b, c, d) as (select 1, 2, 3, 4), t3 as (select 6) select * from v3, t1, t3",
      "with t2 as (select 7 as seven) select * from (select * from v2), t2",
      0
    }
  },
  { "PRAGMA user_version=7",
    {
      "select 1",
      "select * from t1",
      "select * from sqlite_schema",
      "select name, sql from sqlite_master where type = 'table'",
      "select * from sqlite_temp_schema",
      "select * from main.sqlite_temp_master",
      "@select name from sqlite_master",
      0
    }
  },
  /* Window functions (E17): each SELECT's list of them, with the windows they take their parts from. A window that
  ** is not there is not among them: sqlite3TreeViewWinFunc reads the function that sqlite3WindowUpdate then left out */
  { "CREATE TABLE t1(a INTEGER PRIMARY KEY, b, c);"
    "CREATE VIEW v1 AS SELECT a, sum(b) OVER w AS s FROM t1 WINDOW w AS (ORDER BY c)",
    {
      "select row_number() over () from t1",
      "select a, sum(b) over (partition by c order by a), max(c) over (order by b desc nulls last) from t1",
      "select sum(b) filter (where a>1) over w, count(*) over w from t1 window w as (partition by c order by a rows 1 preceding)",
      "select sum(b) over w2, sum(b) over (w order by a) from t1 window w as (partition by c), w2 as (w order by b groups between 1 following and 2 following exclude ties)",
      "select rank() over w, ntile(3) over w, lag(b, 1, 0) over w from t1 window w as (order by a range between 1 preceding and current row)",
      "select first_value(b) over (rows between unbounded preceding and unbounded following exclude group) from t1",
      "select s from v1 where a>1",
      "select (select sum(a) over (order by x.b) from t1) from t1 as x",
      "select (select sum(x.a) over () from t1) from t1 as x",
      "select b, sum(count(*)) over (order by b) from t1 group by b order by rank() over (order by count(*))",
      "select a from t1 order by sum(a) over ()",
      "select sum(sum(a) over ()) over () from t1",
      "select row_number() from t1",
      "select a from t1 where rank() over ()",
      "select nosuch(a) over () from t1",
      "select sum(distinct a) over () from t1",
      0
    }
  },
};

static void resolveCase(int n, const ResolveCase *pCase, const char *zFile){
  sqlite3 *db;
  char *zErr = 0;
  int iDb, rc, k;
  remove(zFile);
  if( sqlite3_open(zFile, &db)!=SQLITE_OK ) exit(1);
  katPass = 1;
  rc = sqlite3_exec(db, pCase->zSchema, 0, 0, &zErr);
  if( rc!=SQLITE_OK ){
    fprintf(stderr, "ast resolve: case %d: %s\n", n, zErr);
    exit(1);
  }
  printf("case %d\n", n);
  iDb = 0;
  if( sqlite3_exec(db, "SELECT*FROM\"main\".sqlite_master ORDER BY rowid", schemaRow, &iDb, &zErr)!=SQLITE_OK ){
    fprintf(stderr, "ast resolve: case %d: %s\n", n, zErr);
    exit(1);
  }
  katPass = 0;
  sqlite3_close(db);
  /* A new connection, which has not read the schema */
  if( sqlite3_open(zFile, &db)!=SQLITE_OK ) exit(1);
  sqlite3_mutex_enter(db->mutex);
  for(iDb=0; iDb<2; iDb++){
    Btree *pBt = db->aDb[iDb].pBt;
    printf("db %d %s %d", iDb, db->aDb[iDb].zDbSName, pBt!=0);
    if( pBt ){
      u32 m;
      int i;
      sqlite3BtreeEnter(pBt);
      sqlite3BtreeBeginTrans(pBt, 0, 0);
      for(i=1; i<=5; i++){
        sqlite3BtreeGetMeta(pBt, i, &m);
        printf(" %u", m);
      }
      printf(" %u", sqlite3BtreeLastPage(pBt));
      sqlite3BtreeCommit(pBt);
      sqlite3BtreeLeave(pBt);
    }
    printf("\n");
  }
  katResolve = 1;
  checkCaseSize(pCase);
  for(k=0; pCase->azSql[k]; k++){
    const char *zSql = pCase->azSql[k];
    u64 savedFlags = db->flags;
    int mode = zSql[0]=='@' ? 1 : zSql[0]=='!' ? 2 : zSql[0]=='~' ? 3 : zSql[0]=='^' ? 4 : zSql[0]=='%' ? 5 :
               zSql[0]=='#' ? 6 : 0;
    if( mode ) zSql++;
    katAuthMode = mode<=3 ? mode : 0;
    sqlite3_set_authorizer(db, katAuthMode ? katAuth : 0, 0);
    if( mode==4 ) db->flags &= ~(u64)SQLITE_EnableView;
    if( mode==5 ) db->flags = (db->flags | SQLITE_FullColNames) & ~(u64)SQLITE_ShortColNames;
    if( mode==6 ) db->aLimit[SQLITE_LIMIT_COLUMN] = 10;
    printf("stmt %d\n", mode);
    runOne(db, zSql);
    db->flags = savedFlags;
    db->aLimit[SQLITE_LIMIT_COLUMN] = SQLITE_MAX_COLUMN;
  }
  katResolve = 0;
  sqlite3_set_authorizer(db, 0, 0);
  sqlite3_mutex_leave(db->mutex);
  sqlite3_close(db);
  remove(zFile);
}

/* ---- The codegen oracle (E12 s2): "ast codegen" ----
** Each case is a schema and SELECT statements, built and read as in the resolve oracle. Each statement is parsed
** with katCodegen set: the hook of sqlite3Select prepares the SELECT and codes it (katCodegenSelect in
** ast-hooks.h), and the hook of sqlite3FinishCoding finishes the program. After the q, r and e lines of the
** statement come its program and, when it can run, its rows (katDumpProgram):
**   p <nOp> <eVdbeState> [<nMem> <nCursor> <nVar> <hex expmask> <usesStmtJournal> <changeCntOn>, for a
**     program that is ready] ("p none": no program)
**   o <opcode> <p1> <p2> <p3> <p5> <hex P4|!>         (one per instruction, P4 as sqlite3VdbeDisplayP4 has it)
**   x <type> <hex value> ...                          (one per row: each column's type, and its text or bytes)
**   g <n>                                             (after an OP_Program: its sub-program, the n-th below)
**   s <nOp> <nMem> <nCsr> <n>                         (one per trigger program, then its instructions; n is the
**                                                      first program of the same trigger)
**   x end <rc> <hex message|!>
** The characters that start a statement are its mode: '>' codes the WHERE clause with sqlite3ExprIfTrue, '+'
** codes the result columns with SQLITE_ECEL_FACTOR, '-' turns off the SQLITE_FactorOutConst optimization, '?'
** records expr.c's analysis of the SELECT in place of coding it (katExprAnalysis), and '=' records
** sqlite3FirstAvailableRegister after coding it, and '&' allows the internal test functions
** (SQLITE_TESTCTRL_INTERNAL_FUNCTIONS), and '~' records the analysis of the WHERE clause in place of coding the
** SELECT (katWhereAnalysis), and '*' its plan (katWherePlan), with the WHERE_* flags and the outer loops' LogEst
** of an optional "{hex}" or "{hex,n}" after it, which the stmt line gives after the mode.
** ':' codes INSERT, DELETE, UPDATE and RETURNING too, '<' turns PRAGMA count_changes on, '@' the triggers of the
** main schema off, '/' PRAGMA recursive_triggers on, and ',' records the authorizer's calls (katAuth).
** ';' turns PRAGMA foreign_keys on, ')' PRAGMA defer_foreign_keys on, '(' SQLITE_FkNoAction on, ']' codes the
** statements of build.c and trigger.c (E13), and '[' records the authorizer's calls and denies writing the
** schema tables (katAuthMode 4).
** A case whose schema has sqlite_stat1 or sqlite_stat4 gives, after its rows of sqlite_schema, the rows of the
** SELECTs sqlite3AnalysisLoad runs on them (t1, t4c and t4 lines: see statRows), and after its statements the
** statistics C loaded (st, si and ss lines: see statDump). A case whose foreign keys have come to hold triggers for
** their actions ends with their number in main and in temp, before and after sqlite3FkClearTriggerCache of main
** (ft). */
static const ResolveCase aCodegenCase[] = {
  { "CREATE TABLE t1(a INTEGER PRIMARY KEY, b TEXT, c REAL DEFAULT 1.5, d BLOB, e INT DEFAULT -7,"
    " f NUMERIC DEFAULT 'x', g DEFAULT (1+2), h TEXT COLLATE nocase DEFAULT x'00ff', i DEFAULT true,"
    " j DEFAULT -2.5, k DEFAULT CURRENT_TIMESTAMP, l INT DEFAULT '12', m REAL DEFAULT 3, n DEFAULT NULL,"
    " o DEFAULT +4, p TEXT DEFAULT 5);"
    "CREATE TABLE t2(x INT, y TEXT, z ANY, w REAL);"
    "CREATE TABLE g(a INT, b AS (a*2), c TEXT AS (a||'x') STORED, d REAL AS (a/2.0), e AS (b+1));"
    "CREATE TABLE wr(k TEXT PRIMARY KEY, v) WITHOUT ROWID;"
    "CREATE VIEW v1 AS SELECT a, b FROM t1;"
    "CREATE INDEX t1b ON t1(b);"
    "CREATE TABLE t4(a DEFAULT (-(-5)), b DEFAULT (-(-2.5)), c DEFAULT (-(-9223372036854775808)), d DEFAULT (-(-'7')));"
    "CREATE INDEX t2xy ON t2(x, y);"
    "CREATE INDEX t1ce ON t1(c, e);"
    "CREATE INDEX t2e ON t2(x+y, lower(y));"
    "CREATE INDEX t4k ON t4(a, abs(-3))",
    {
      /* literals */
      "select 1, -1, 0, 2147483647, 2147483648, -2147483648, -2147483649",
      "select 9223372036854775807, -9223372036854775808, 9223372036854775808, -9223372036854775809",
      "select 0x7fffffffffffffff, 0xffffffffffffffff, -0x1, 0x8000000000000000",
      "select 0x10000000000000000",
      "select -0x10000000000000000",
      "select 1.5, -1.5e10, .5, 1e400, -1e400, 2.0, 1e-400",
      "select 'abc', '', x'0aff', x'', NULL, true, false",
      "select ?1, :a, @b, $c, ?",
      /* operators */
      "select 1+2, 3-4, 5*6, 7/2, 7%3, 1<<3, 256>>2, 6&3, 6|3, 'a'||'b', ~5",
      "select -(1+2), +3, -'4', -x'01', not 1, not 0, not null, - -5",
      "select 1=1, 1<2, 2<=1, 'a'>'b', 1>=1, 1<>2, null=1",
      "select null is null, 1 is not null, 1 is 1, null is not 1, 1 isnull, null notnull",
      "select 1 is true, 0 is false, null is not true, 2 is not false, 0 is true, 1 is not true",
      "select 1 and 0, 1 or null, null and 0, 1 and 1 and 1, 0 or 0 or 1, (1 and null) or 0",
      "select 2 between 1 and 3, 5 between 1 and 3, null between 1 and 2, 2 not between 1 and 3",
      "select 1 in (1,2,3), 4 in (1,2,3), null in (1,2,3), 1 in (null,2,3), 3 not in (1,2,4), 5 not in (1,null,3)",
      "select 1 in (1), 1 in (2,null), 2 not in (1,2), 1 in (), 1 not in (), null in (1,2)",
      "select case 1 when 1 then 'one' when 2 then 'two' else 'many' end, case when 0 then 1 end,"
      " case 2 when 1 then 'x' end, case when null then 1 when 1 then 2 end",
      "select cast('12' as integer), cast(3.7 as int), cast(1 as text), cast('1e3' as real), cast(x'41' as text),"
      " cast(5 as blob), cast('9' as numeric), cast(null as text)",
      "select 'a' = 'A' collate nocase, 'a' < 'B' collate nocase, 'x ' = 'x' collate rtrim, 'b' collate binary > 'B'",
      "select (1,2) = (1,2), (1,2) < (1,3), (1,2) is (1,null), (1,2) <> (1,2), (1,null) = (1,2)",
      "select (1,2,3) >= (1,2,3), (1,2) > (1,1), (1,2,3) <= (1,2,4), (1,2) is not (1,2), (null,1) < (1,1)",
      "select (1,2) = (1,2,3)",
      "select (1,2)",
      "select (1,2) + 1",
      "select coalesce(null, null, 3), ifnull(null, 'x'), iif(0, 1, 2), likely(5), unlikely(6), likelihood(7, 0.25)",
      "select coalesce(1, 2), iif(null, 1, 2), coalesce(null, null)",
      "select abs(-1), nullif(1, 2), random(), length('abc'), instr('abc', 'b'), min(1, 2), max('a', 'b' collate nocase)",
      "select upper('x') || lower('Y'), abs(1) + abs(1), random() + random()",
      "select raise(ignore)",
      "select raise(abort, 'no')",
      /* WHERE without a FROM clause */
      "select 1 where 0",
      "select 2 where 1",
      "select 3 where null",
      "select 4 where 1 between 0 and 2",
      "select 5 where 2 in (1,2,3)",
      "select 6 where 7 not in (1,2,3)",
      "select 7 where 1 and (0 or 1)",
      "select 8 where (1,2) < (1,3)",
      "select 9 where null is null and 1 is not false",
      ">select 1 where 0",
      ">select 2 where 1",
      ">select 3 where null",
      ">select 4 where 1 between 0 and 2",
      ">select 5 where 2 in (1,2,3)",
      ">select 6 where 7 not in (1,2,3)",
      ">select 7 where 1 and (0 or 1)",
      ">select 8 where (1,2) < (1,3)",
      ">select 9 where null is null and 1 is not false",
      "+select 1, 'two', 3.5, x'04', 2+3, -6",
      "-select 1, 'two', 3.5, x'04', 2+3, -6",
      "-select 5 where 2 in (1,2,3)",
      /* tables and columns */
      "select * from t1",
      "select a, rowid, oid, _rowid_, t1.a from t1",
      "select * from t2",
      "select * from g",
      "select b, e, d from g where a > 1",
      "select x from t2 where x > 1",
      ">select x from t2 where x > 1",
      "select t1.a, t2.x from t1, t2 where t1.a = t2.x",
      "select p.a, q.x, r.b from t1 as p, t2 as q, t1 as r where p.a = r.a and q.y = r.b",
      "select length(b), typeof(c), octet_length(d), length(a), typeof(t1.rowid), length(x || y) from t1, t2",
      "select b = 'x', b = 1, x = '1', y < x, z = 1, w = 1, c > 1, b collate nocase = 'x', h = 'X', h < b from t1, t2",
      "select x = y, y = x, x < z, z < x, w = y, y = w, z = w, x is y, x is not w from t2",
      "select a in (b, c, 1), b in ('a', 'b', 'c'), c in (1.5, 2.5, 3.5), a in (1, 2), x in (y, z) from t1, t2",
      "select b not in ('a', 'b', 'c'), a not in (1, 2), x not in (1, null, 3), h in ('a', 'B', 'c') from t1, t2",
      "select a from t1 where b in ('a', 'b', 'c')",
      "select a from t1 where b not in ('a', 'b', 'c')",
      ">select a from t1 where b in ('a', 'b', 'c')",
      ">select a from t1 where b not in ('a', 'b', 'c')",
      "select a from t1 where a in (1, 2)",
      ">select a from t1 where a in (1, 2)",
      "select a from t1 where a in (b, c, d)",
      "select x from t2 where x in (1, null, 3)",
      "select x from t2 where (x in (1, 2, 3)) is not false",
      "select x from t2 where x in (1, 2, 3) and y in (x, z)",
      "select x from t2 where x is true",
      "select x from t2 where x is not false",
      "select x from t2 where x is false or y is not true",
      ">select x from t2 where x is true",
      ">select x from t2 where x is not false",
      ">select x from t2 where x is false or y is not true",
      "select x from t2 where not x",
      "select x from t2 where x isnull or y notnull",
      ">select x from t2 where x isnull or y notnull",
      "select x from t2 where x and y",
      "select x from t2 where x or y",
      ">select x from t2 where x and y",
      ">select x from t2 where x or y",
      "select x from t2 where x and 0",
      "select x from t2 where x or 1",
      "select x from t2 where 1 and x",
      "select x from t2 where 0 or x",
      ">select x from t2 where x and 0",
      ">select x from t2 where x or 1",
      "select x from t2 where x",
      ">select x from t2 where x",
      "select x from t2 where x is y and y is not z",
      ">select x from t2 where x is y and y is not z",
      "select x between y and z, x not between 1 and 2, w between 1 and x from t2",
      "select x from t2 where x between 1 and 2",
      "select x from t2 where x not between y and 2",
      ">select x from t2 where x between 1 and 2",
      ">select x from t2 where x not between y and 2",
      "select x from t2 where (x, y) = (1, 'a')",
      "select x from t2 where (x, y) < (z, w)",
      ">select x from t2 where (x, y) is (1, 'a')",
      "select (x, y) = (1, 2), (x, y) <= (z, w), (x, y, z) is not (1, 2, 3) from t2",
      "select case b when 'x' then 1 when 'y' then 2 end, case when a > 1 then b else c end from t1",
      "select case x when y then z else w end, case when x then 1 when y then 2 else 3 end from t2",
      "select coalesce(b, c, d), ifnull(e, 0), iif(a > 1, b, c), likely(a), unlikely(b) from t1",
      "select abs(a), abs(1), upper('x'), random(), abs(a) + abs(1) from t1",
      "-select abs(a), abs(1), upper('x'), random(), abs(a) + abs(1) from t1",
      /* functions of SQLITE_FUNC_SLOCHNG are constants, each coded under its own OP_Once */
      "select sqlite_version(), sqlite_source_id(), sqlite_version(), sqlite_source_id()",
      /* defaults of nested minus signs (sqlite3ValueFromExpr) */
      "select * from t4",
      /* AND and OR with a constant side (sqlite3ExprSimplifiedAndOr) */
      "select a from t1 where a = 2 or 0",
      ">select a from t1 where a = 2 or 1",
      ">select a from t1 where a = 2 and 1",
      /* expr.c's analysis (katExprAnalysis) */
      "?select a, b, c, a + 1, -b, x'01', 'q', -'q', 1.5, -2, -x'01', a is not null, +c, e from t1",
      "?select ((((1)))), (1+(2*(3-4))), b from t1 where (b = 1 or (c = 2 and (d = 3 or e = 4)))",
      "?select * from t1, t2 where a = x and b = y and x > 5 and c + w > 1 and 1",
      "?select a, x from t1 left join t2 on a = x and y = 'k' where w is null",
      "?select a, x from t1 left join t2 on a = x where x is not null and t2.y = 3 and w + 1 > 0",
      "?select a, x from t2 right join t1 on a = x where b = 1 and x = 2",
      "?select t1.a, t4.a from t1 join t2 on t1.a = x right join t4 on t4.a = t1.a where t4.b = y",
      "?select t1.a, x from t1 cross join t2 left join t4 on t4.a = x and t4.b = 1 where t4.c is null",
      "?select b, count(*) from t1 group by b, c having b > 'm' and c = 1 and count(*) > 2 and upper(b) = 'X'",
      "?select h, b from t1 group by h, b collate nocase having h = 'a' and b = 'b' and h || b = 'c'",
      "?select a > 5, a > 5 or b = 1, a is not null, b = 1, b notnull, a + b notnull, b in (1,2), b between 1 and 2,"
      " not b, b is true, ~b, c * 2, b is not true, (b = 1) is not null, -b notnull, b collate nocase notnull from t1",
      "?select b = 1 or c = 2, b = 1, c = 2, (b = 1 or c = 2) or d = 3, b notnull, c notnull, b > 1 and c > 1,"
      " b + c > 1, b || c notnull, b - c notnull, b % 2 notnull, b & 2 notnull, b < c, b is c from t1",
      "?select * from t1 where b in (select y from t2 where y = t1.c) and c in (select w from t2) and exists (select 1)",
      "?select (select x from t2), b in (select y from t2 where y = t1.c), a from t1",
      "?select a from t1 where (a = 1 or b = 2) and not (c is null) and (d = 1 and e = 2) and case when a then 1 end",
      "?select a from t1 where not (a > 1 and b > 2) and (c is not null or d is null) and f in (1) and g not in (2, 3)",
      "?select a from t1 where h between 1 and 2 and i not between j and k and l is 1 and m is not 2 and (n, o) = (1, 2)",
      "?select * from t1, t2 where coalesce(a, x) = 1 and abs(a) = 1 and random() = x and a = abs(x) and upper(y) = b",
      "?select b, a, c, e, b || a, c + e, x from t1, t2",
      "?select a from t1 where a = ?1 and b = :b and c = 1.5 and d = x'00' and e = -1 and f = 'z'",
      "?select t1.a from t1 left join t2 on ?1 = 2 left join t4 on t4.a = 1",
      "?select b from t1 group by b collate binary having b = 'x'",
      "?select not (b in (select y from t2)), not (b between 1 and 2), (b between 1 and 2) = 1, null + 1, b notnull,"
      " null notnull from t1",
      "?select x = 1 or b = 2, b between x and 1 from t1, t2 where x = 1 or b = 2",
      /* the analysis of WHERE clauses (katWhereAnalysis) */
      "~select * from t1 where a = 1 and b > 'x' and 2 < c and e between 1 and 5 and d is null and f is not null",
      "~select * from t1, t2 where a = x and b = y and t1.c is w and x in (1,2,3) and y in (select b from t1)",
      "~select * from t1 where a = 1 or a = 2 or a = 3",
      "~select * from t1, t2 where (a = x or a = y) and (b = 1 or c = 2) and (a < 5 or a = 5)"
      " and (x > 1 or (x = 1 and y > 2))",
      "~select * from t1 where b like 'abc%' and h like 'ab%' and b glob 'xy*' and b like '%x' and b like 'a_c'"
      " and e like '12%' and b like 'a\\%%' escape '\\' and h like 'a@%' and b like 'z' and h like '-%'",
      "~select * from t1 where b like ?1 and h like :p and b glob $g",
      "~select * from t1 where (a, b) = (1, 'x') and (c, e) in (select x, w from t2) and (a, b) < (2, 'y')"
      " and (a, b) is (3, 'z')",
      "~select * from t1 left join t2 on x = a and y > 'q' where w is null and t2.x = 3 and x between 1 and 2",
      "~select * from t1 join t2 on x = 5 right join t4 on t4.a = y where t1.b = 1 and t4.b notnull",
      "~select * from t2 where x + y = 3 and lower(y) = 'q' and 4 = x + y and y + x = 1",
      "~select * from t1 where likely(a = 1) and unlikely(b = 2) and likelihood(c = 3, 0.25) and +e = 4"
      " and b collate nocase = 'x'",
      "~select * from t1 where e is not null and a is not null and a isnull and e isnull and t1.rowid notnull",
      "~select * from t1 where b in (1) and c not in (1,2) and b = (select y from t2 where x = a)"
      " and exists (select 1 from t2 where x = t1.a)",
      "~select * from t1 where b in () and a = 1",
      "~select * from t1 where b like 'ab%c' and e like '-%' and e like '1%' and e like '-1%'",
      "~select * from t1 where (f notnull and c = 1) or (f notnull and e = 2)",
      "~select * from t1, t2 where t1.h = t2.y collate binary and t1.b = t2.y collate nocase",
      "~select * from t1 join t2 on t2.x = t4.a join t4",
      "~select * from t1 left join t2 on 1 where t2.rowid notnull and t2.x notnull",
      "~select * from t1 where (e between 1 and 5 or a = 1)",
      "~select * from t1, t2 where (select a, b from t1) = (select x, y from t2)"
      " and (c, e) in (select x, w from t2 union select 1, 2) and (c, e) in (values (1, 2), (3, 4))",
      "~select * from t1 left join t2 on t2.x between a and 5 and t2.y like 'q%'",
      "~select * from t4 where abs(-3) = b and abs(-3) = t4.a",
      "~select * from t1 join t2 on t1.a isnull and t2.rowid notnull and x = 1",
      "~select * from t1 where unlikely(e between 1 and 5) and likelihood(b like 'x%', 0.125)",
      "~select * from t1, t2 where a = x and x = a and b = b and c = c + 1 and t1.e = t2.w and t1.b = t2.x",
      "~select * from t1, t2 where b = y collate nocase and y = b and h = y and h is y",
      "~select * from t1 left join t2 on t2.x = t4.a join t4 on 1",
      "~select * from t1 join t2 on t2.x = t4.a right join t4 on 1",
      "~select * from t1 where (a = 1 and b = 2) or (a = 3 and c = 4)",
      "~select * from t1, t2 where (a = x or a = y) and (x = a or x = b or x = 5)",
      "~select a from t1 where a = 1 limit 5",
      "~select * from t1 where (a > 1 or a = 1) and (b < 'x' or b = 'x') and (c = 1 or c = 1) and (e < 1 or e > 1)"
      " and (e <= 2 or e < 2) and (e >= 3 or e is 3)",
      "~select * from t1, t2 where (t1.b = x or t1.b = 1) and (x = 1 or y = 2 or x = 3) and (a = 1 or a = x + 1)",
      "~select 1 where 1 = 1 and ?1 = 2",
      /* the internal test functions, coded inline */
      "&select expr_implies_expr(a > 5, a notnull), expr_implies_expr(b = 1, b = 2 or b = 1), expr_compare(a, a),"
      " expr_compare(a, b), implies_nonnull_row(b = 1, b), implies_nonnull_row(b is null, b), implies_nonnull_row(b, 1),"
      " affinity(c) from t1",
      "select expr_compare(1, 1)",
      /* registers free past the factored constants (sqlite3FirstAvailableRegister) */
      "=select a + b, a * 2 + c, b || c || d, max(a, b, c), a in (1, 2, 3), case a when 1 then b else c end from t1",
      "=select 1 + 2, abs(-3), 'x' || 'y', 4 * 5 from t1 where a > 10 + 1",
      "=select 1, 2, 3",
      "+select 1, abs(2), 'x', a, a + 1, 3 * 4 from t1",
      "select a + 1 from t1 where a + 1 > 0 and 1 + 1 = 2 and b = 'x' || 'y'",
      "-select a + 1 from t1 where a + 1 > 0 and 1 + 1 = 2 and b = 'x' || 'y'",
      "select max(a, b), min(b, h), max(h, b), max(b collate nocase, c) from t1",
      "select glob('a*', b), b glob 'a*', b like 'x', b like 'x' escape '!', b not like 'y' from t1",
      "select * from t1 where b = ?1 and c = :x and d = ?",
      "select cast(a as text), cast(b as integer), cast(c as blob), cast(x as real) from t1, t2",
      "select b collate nocase, b collate nocase < 'x', 'x' < b collate nocase from t1",
      "select ~a, -a, +a, not a, - -a, -(-a), -b, - 1 from t1",
      "select a & b, a | b, a << 2, b >> a, a % 3, a / b, a * b, a - b, a + b, a || b from t1",
      "select x isnull, x notnull, x is null, y is not null, z is true, w is not false from t2",
      "select new.a from t1",
      "select raise(ignore) from t1",
      /* FROM terms and SELECTs the oracle does not code */
      "select * from wr",
      "select * from v1",
      "select count(*) from t1",
      "select a from t1 order by 1",
      "select a from t1 limit 1",
      "select distinct a from t1",
      "select 1 union select 2",
      "select * from t1 left join t2 on 1",
      "select a from t1 group by b",
      0
    }
  },
  /* The query planner (E16 s2): plans, mode 128; and the code of its loops (E16 s3), mode 256 */
  { "CREATE TABLE p1(a INTEGER PRIMARY KEY, b INT, c TEXT, d REAL, e INT, f);"
    "CREATE INDEX p1b ON p1(b);"
    "CREATE INDEX p1cd ON p1(c, d);"
    "CREATE UNIQUE INDEX p1e ON p1(e);"
    "CREATE TABLE p2(x INT NOT NULL, y TEXT COLLATE nocase, z INT, w INT);"
    "CREATE UNIQUE INDEX p2xy ON p2(x, y);"
    "CREATE INDEX p2z ON p2(z) WHERE z>0;"
    "CREATE INDEX p2wz ON p2(w DESC, z);"
    "CREATE INDEX p2y ON p2(y);"
    "CREATE TABLE p3(k TEXT PRIMARY KEY, v INT, u INT) WITHOUT ROWID;"
    "CREATE INDEX p3v ON p3(v);"
    "CREATE TABLE p4(m INT, n INT, o TEXT);"
    "CREATE INDEX p4mn ON p4(m+n);"
    "CREATE TABLE p5(id INTEGER PRIMARY KEY, r INT NOT NULL, s INT NOT NULL, t);"
    "CREATE UNIQUE INDEX p5rs ON p5(r, s);"
    "CREATE TABLE p6(g, h);"
    "CREATE TABLE p7(a, b);"
    "CREATE INDEX p7a1 ON p7(a);"
    "CREATE INDEX p7a2 ON p7(a);"
    "CREATE VIEW pv AS SELECT b, c FROM p1 WHERE d>0;"
    "CREATE TABLE p8(q TEXT COLLATE BINARY, r, s TEXT);"
    "CREATE INDEX p8q ON p8(q);"
    "CREATE INDEX p8rs ON p8(r COLLATE binary, s);"
    "CREATE TABLE p9(u INT, v TEXT, w);"
    "CREATE INDEX p9u ON p9(u) WHERE v='k' AND w IS 3;",
    {
      "*select * from p1",
      "*select * from p1 where a=5",
      "*select * from p1 where e=7",
      "*select * from p1 where e is 7",
      "*select * from p1 where b=3",
      "*select * from p1 where b>3",
      "*select * from p1 where b>3 and b<10",
      "*select * from p1 where b between 3 and 10",
      "*select * from p1 where b in (1,2,3)",
      "*select * from p1 where b in (select z from p2)",
      "*select * from p1 where b is null",
      "*select * from p1 where b is not null",
      "*select * from p1 where c='x' and d>1.5",
      "*select * from p1 where c='x' and d=2 and b=1",
      "*select * from p1 where b=1 or c='x'",
      "*select * from p1 where b=1 or f=2",
      "*select * from p1 where b=1 or b=2 or e=3",
      "*select * from p1 where a=1 or a=2",
      "*select * from p1 where a>10 and a<20",
      "*select * from p1 where a in (1,2)",
      "*select * from p1 where b>?1 and b<?2",
      "*select * from p1 where b=?1",
      "*select b from p1",
      "*select b from p1 order by b",
      "*select * from p1 order by b desc",
      "*select * from p1 order by c, d",
      "*select * from p1 order by c desc, d",
      "*select * from p1 where c='x' order by d",
      "*select * from p1 order by a desc",
      "*select * from p1 where b=1 order by a",
      "*select * from p1 order by b limit 5",
      "*select * from p1 where b>0 order by e limit 10",
      "*select b, count(*) from p1 group by b",
      "*select count(*) from p1 group by b, c",
      "*select b from p1 group by b order by b",
      "*select distinct b from p1",
      "*select distinct a, b from p1",
      "*select distinct e from p1",
      "*select distinct c, d from p1 where c='x'",
      "*select * from p1, p2 where p1.b=p2.z",
      "*select * from p1, p2 where p1.b=p2.x and p2.y='q'",
      "*select * from p1, p2 where p1.b=p2.x order by p2.x",
      "*select * from p1, p2 where p1.b=p2.x and p1.a=p2.z",
      "*select * from p1 join p4 on p1.b=p4.m",
      "*select * from p1, p6 where p1.b=p6.g and p6.h=1",
      "*select * from p1 left join p5 on p5.id=p1.b",
      "*select p1.a from p1 left join p5 on p5.id=p1.b",
      "*select distinct p1.a from p1 left join p6 on p6.g=p1.b",
      "*select * from p1 left join p2 on p2.x=p1.b where p2.z=3",
      "*select * from p1 cross join p2 where p1.b=p2.x",
      "*select * from p1 right join p2 on p1.b=p2.x",
      "*select * from p1, p2, p5 where p1.b=p2.x and p2.z=p5.r and p5.s=1",
      "*select * from p1, p2, p3, p5 where p1.b=p2.x and p2.w=p3.v and p3.u=p5.id",
      "*select * from p1 x, p1 y where x.b=y.e",
      "*select * from p2 where z=5",
      "*select * from p2 where z=-5",
      "*select * from p2 where w=1 order by w desc, z desc",
      "*select * from p2 where x=1 and y='Q'",
      "*select * from p2 where x in (1,2) and y='a'",
      "*select * from p2 where y like 'ab%'",
      "*select * from p1 where c like 'ab%'",
      "*select * from p3 where k='a'",
      "*select * from p3 where v=1",
      "*select * from p3 order by k",
      "*select * from p4 where m+n=5",
      "*select m+n from p4 order by m+n",
      "*select * from p1 indexed by p1b where b>0",
      "*select * from p1 not indexed where b=1",
      "*select * from p1 where (c,d) > ('a',1)",
      "*select * from p1 where (c,d) = ('a',1)",
      "*select * from p1 where likelihood(b=1, 0.9)",
      "*select * from p1 where unlikely(b>5)",
      "*select * from p1 where 0 and b=1",
      "*select * from p1 where random()>0 and b=1",
      "*select * from p1 where exists(select 1 from p2 where p2.x=p1.b)",
      "*select * from pv where b=1",
      "*select * from p5 where r=1 and s=2",
      "*select * from p5 where r=1 order by s",
      "*select * from p1 where b=1 and c='x' and e>0",
      "*select 1",
      "*select * from p1 where a=b and b=5",
      "*select * from p7 where a=1",
      "*select * from p7, p1 where p7.a=p1.b",
      "*select * from p1 order by c, f limit 5",
      "*select * from p1 order by c, f",
      "*select distinct f from p1",
      "*select distinct f from p1 limit 3",
      "*select * from p1 where c='x' order by d, a, f",
      "*select * from p2 where x in (1,2) order by y",
      "*select * from p1, p2 where p2.x in (1,2) and p2.z=p1.b order by p2.y",
      "*select * from p1 where likelihood(b>3, 0.99)",
      "*select * from p1 where likelihood(b>3, 0.99) and likelihood(b<9, 0.99)",
      "*select * from p1 where d=2 order by c",
      "*{0,50}select * from p1 where b=1",
      "*{0,30}select * from p1, p2 where p1.b=p2.z",
      "*{0,2}select * from p6 where g=5",
      "*{0,60}select * from p6 where g=5",
      "*select b from p1 where likelihood(b>3, 1.0)",
      "*select b from p1 where likelihood(b>3, 1.0) and b<8",
      "*select * from p1 where d=2 and d<9 order by c",
      "*select * from p2 where z=1 order by w",
      "*select * from p2 where z=1 and z<>4 order by w",
      "*select * from p6 x, p6 y",
      "*select * from p6 x, p6 y where x.g=y.h",
      "*select * from p7 x, p7 y where x.b=y.b",
      "*select * from p1 where e=b and b=7",
      "*select * from p1, p2 where p1.a=p2.x and p2.x=3",
      "*{4}select * from p1 where a=5",
      "*{c}select * from p1 where b>5",
      "*{1c}select * from p1 where b=1 or e=2",
      "*{1}select b from p1 order by b",
      /* The code of the loops (E16 s3): sqlite3WhereBegin and sqlite3WhereEnd, mode 256 */
      "^select * from p1",
      "^select * from p1 where a=5",
      "^select * from p1 where a>10 and a<20",
      "^select * from p1 where a>=?1",
      "^select * from p1 where a in (1,2)",
      "^select * from p1 where e=7",
      "^select b from p1 where b=3",
      "^select * from p1 where b>3 and b<10",
      "^select * from p1 where b between ?1 and ?2",
      "^select * from p1 where b<=4",
      "^select * from p1 where b in (1,2,3)",
      "^select b from p1 where b in (?1,?2)",
      "^select * from p1 where b is null",
      "^select * from p1 where b is not null",
      "^select * from p1 where c='x' and d>1.5",
      "^select * from p1 where c='x' and d=2 and b=1",
      "^select * from p1 where b=1 or c='x'",
      "^select * from p1 where b=1 or b=2 or e=3",
      "^select * from p1 where a=1 or a=2",
      "^select * from p1 where b=1 or f=2",
      "^select * from p1 order by b desc",
      "^select * from p1 order by a desc",
      "^select * from p1 where b>0 order by e limit 10",
      "^select distinct b from p1",
      "^select distinct c, d from p1 where c='x'",
      "^select b from p1 group by b",
      "^select * from p1, p2 where p1.b=p2.z",
      "^select * from p1, p2 where p1.b=p2.x and p2.y='q'",
      "^select * from p1 join p4 on p1.b=p4.m",
      "^select * from p1 left join p5 on p5.id=p1.b",
      "^select p1.a from p1 left join p5 on p5.id=p1.b",
      "^select * from p1 left join p2 on p2.x=p1.b where p2.z=3",
      "^select * from p1 left join p6 on p6.g=p1.b",
      "^select * from p1 right join p2 on p1.b=p2.x",
      "^select * from p1 full join p5 on p5.id=p1.b",
      "^select * from p2 where z=5",
      "^select * from p2 where w=1 order by w desc, z desc",
      "^select * from p2 where x=1 and y='Q'",
      "^select * from p2 where x in (1,2) and y='a'",
      "^select * from p2 where y like 'ab%'",
      "^select * from p1 where c like 'ab%'",
      "^select * from p1 where c glob 'ab*'",
      "^select * from p3 where k='a'",
      "^select * from p3 where v=1",
      "^select * from p3 order by k",
      "^select * from p4 where m+n=5",
      "^select m+n from p4 order by m+n",
      "^select * from p1 where (c,d) > ('a',1)",
      "^select * from p1 where (c,d) = ('a',1)",
      "^select * from p1 where 0 and b=1",
      "^select * from p1 where random()>0 and b=1",
      "^select * from p5 where r=1 and s=2",
      "^select * from p5 where r=1 order by s",
      "^select * from p5 where r=1 order by s desc",
      "^select * from p6 x, p6 y where x.g=y.h",
      "^select * from p1, p6 where p1.b=p6.g and p6.h=1",
      "^select * from p1 x, p1 y where x.b=y.e",
      "^select * from p1 where a=b and b=5",
      "^select * from p7 where a=1",
      "^select * from p1, p2, p5 where p1.b=p2.x and p2.z=p5.r and p5.s=1",
      "^{4}select * from p1 where a=5",
      "^{c}select * from p1 where b>5",
      "^{0,30}select * from p1, p2 where p1.b=p2.z",
      "^explain query plan select * from p1 where b=1",
      "^explain query plan select * from p1, p2 where p1.b=p2.z and p2.y>'a'",
      "^explain query plan select * from p1 where b=1 or c='x'",
      "^explain query plan select * from p6 x, p6 y where x.g=y.h",
      "^explain query plan select * from p1 where (c,d) > ('a',1) and a<9",
      "^select * from p8 where q='a'",
      "^select * from p8 where r=1 and s>'b'",
      "^select * from p8 x, p6 y where x.s=y.g",
      "^select u, v, w from p9 where u=1 and v='k' and w is 3",
      "^select v from p9 left join p6 on p9.u=p6.g and p9.v='k' and p9.w is 3",
      "^select * from p6 x cross join p6 y where x.g=y.g and y.g=5",
      "^explain query plan select * from p6 x, p6 y where x.g=y.h and y.g>5 and x.g>5",
      "^explain query plan select * from p1 right join p2 on p1.b=p2.x",
      0
    }
  },
  /* Case 2: the statistics of sqlite_stat1 and sqlite_stat4, made by ANALYZE of rows deleted afterwards (the
  ** port's tables are empty), and some rows of sqlite_stat1 changed or added: the planner's estimates from them */
  { "CREATE TABLE s1(a INT, b TEXT, c INT, d REAL, e INT); "
    "CREATE INDEX s1a ON s1(a); "
    "CREATE INDEX s1bc ON s1(b, c); "
    "CREATE INDEX s1cd ON s1(c DESC, d); "
    "CREATE INDEX s1e ON s1(e) WHERE e IS NOT NULL; "
    "CREATE INDEX s1u ON s1(d); "
    "CREATE TABLE s2(k TEXT PRIMARY KEY, v INT, w) WITHOUT ROWID; "
    "CREATE INDEX s2v ON s2(v); "
    "CREATE TABLE s3(x INTEGER PRIMARY KEY, y INT, z INT, t INT); "
    "CREATE INDEX s3y ON s3(y); "
    "CREATE INDEX s3t ON s3(t); "
    "CREATE TABLE s4(p, q); "
    "CREATE TABLE s5(m INT, n INT); "
    "CREATE INDEX s5mn ON s5(m, n); "
    "CREATE TABLE s6(m INT, n INT); "
    "CREATE INDEX s6mn ON s6(m, n); "
    "CREATE TABLE s7(id INTEGER PRIMARY KEY, f INT); "
    "CREATE TABLE s8(id INTEGER PRIMARY KEY, g INT); "
    "CREATE TABLE s9(u INT, v INT); "
    "CREATE TABLE s10(t INT, z INT); "
    "CREATE INDEX s10t ON s10(t); "
    "CREATE TABLE s11(h INT); "
    "CREATE INDEX s11h ON s11(h) WHERE h>0; "
    "CREATE TABLE s12(x INT, y INT); "
    "CREATE INDEX s12xy ON s12(x, y); "
    "WITH RECURSIVE c(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM c WHERE i<2000) "
    "  INSERT INTO s1 SELECT CASE WHEN i%3=0 THEN 7 ELSE i%100 END, 'k'||(i%40), i%200, i*0.5, "
    "                        CASE WHEN i%10=0 THEN i END FROM c; "
    "WITH RECURSIVE c(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM c WHERE i<500) "
    "  INSERT INTO s2 SELECT 'key'||i, i%25, i FROM c; "
    "WITH RECURSIVE c(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM c WHERE i<3000) "
    "  INSERT INTO s3 SELECT i, i%300, i%7, 1 FROM c; "
    "WITH RECURSIVE c(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM c WHERE i<100) "
    "  INSERT INTO s4 SELECT i, i FROM c; "
    "WITH RECURSIVE c(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM c WHERE i<2000) "
    "  INSERT INTO s5 SELECT i%4, i FROM c; "
    "INSERT INTO s6 SELECT * FROM s5; "
    "WITH RECURSIVE c(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM c WHERE i<100) "
    "  INSERT INTO s7 SELECT i, i%4 FROM c; "
    "INSERT INTO s8 SELECT * FROM s7; "
    "WITH RECURSIVE c(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM c WHERE i<2000) "
    "  INSERT INTO s9 SELECT i%150, i%170 FROM c; "
    "WITH RECURSIVE c(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM c WHERE i<1000) "
    "  INSERT INTO s10 SELECT 1, i FROM c; "
    "WITH RECURSIVE c(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM c WHERE i<300) "
    "  INSERT INTO s11 SELECT CASE WHEN i%2 THEN i END FROM c; "
    "WITH RECURSIVE c(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM c WHERE i<2000) "
    "  INSERT INTO s12 SELECT CASE WHEN i%200 THEN NULL ELSE i END, i%5 FROM c; "
    "ANALYZE; "
    "UPDATE sqlite_stat1 SET stat=stat||' sz=20' WHERE tbl='s4'; "
    "UPDATE sqlite_stat1 SET stat=stat||' unordered sz=3' WHERE idx='s1u'; "
    "UPDATE sqlite_stat1 SET stat=stat||' noskipscan' WHERE idx='s6mn'; "
    "UPDATE sqlite_stat1 SET stat='50 50' WHERE idx='s10t'; "
    "DELETE FROM sqlite_stat1 WHERE tbl='s11' AND idx IS NULL; "
    "INSERT INTO sqlite_stat1 VALUES('nosuch','nosuch','10 1'); "
    "INSERT INTO sqlite_stat1 VALUES('s4','s4x',NULL); "
    "INSERT INTO sqlite_stat1 VALUES(NULL,'s1a','5 5'); "
    "DELETE FROM s1; DELETE FROM s2; DELETE FROM s3; DELETE FROM s4; DELETE FROM s5; DELETE FROM s6; DELETE FROM s7; DELETE FROM s8; DELETE FROM s9; DELETE FROM s10; DELETE FROM s11; DELETE FROM s12; ",
    {
      "*select * from s1 where a=7",
      "*select * from s1 where a=13",
      "*select * from s1 where a=+7",
      "*select * from s1 where a=-3",
      "*select * from s1 where a='7'",
      "*select * from s1 where a=cast('13' as int)",
      "*select * from s1 where a=random()",
      "*select * from s1 where a=?1",
      "*select * from s1 where a is null",
      "*select * from s1 where a>90",
      "*select * from s1 where a<5",
      "*select * from s1 where a between 10 and 20",
      "*select * from s1 where a>=7 and a<=7",
      "*select * from s1 where a>?1 and a<20",
      "*select * from s1 where a in (7, 13, 99)",
      "*select * from s1 where a in (7, ?1)",
      "*select * from s1 where b='k3' and c>100",
      "*select * from s1 where b='k3' and c=17",
      "*select * from s1 where b='k3' and c in (1, 2, 3)",
      "*select * from s1 where b>'k3' and b<'k5'",
      "*select * from s1 where (b,c)>('k3',5)",
      "*select * from s1 where (b,c)>('k3',?1) and b<'k4'",
      "*select * from s1 where c>50 and c<60",
      "*select * from s1 where c=17 and d>3.5",
      "*select * from s1 where c<=10",
      "*select * from s1 where a=7 and c=3",
      "*select * from s1 where a=13 and b='k13'",
      "*select * from s1 where d>100.0",
      "*select * from s1 where e>100",
      "*select * from s1 where e=1000",
      "*select * from s1 where a=7 or b='k5'",
      "*select * from s2 where k>'key5'",
      "*select * from s2 where k='key17'",
      "*select * from s2 where v=3",
      "*select * from s2 where v>20",
      "*select * from s3 where t=1",
      "*select * from s3 indexed by s3t where t=1",
      "*select * from s3 where y=5 and z=2",
      "*select * from s3 where x>2900",
      "*select * from s4 where p=1",
      "*select * from s5 where n=17",
      "*select * from s5 where n between 10 and 20",
      "*select * from s5 where n>1990",
      "*select * from s5 where n<?1",
      "*select * from s5 where m=2 and n>100",
      "*select * from s5 where m in (1,2) and n=40",
      "*select * from s6 where n=17",
      "*select * from s1, s3 where s1.c=s3.x",
      "*select * from s1, s3 where s1.c=s3.y and s3.z=1",
      "*select * from s1 cross join s7 where s7.id=s1.c and s7.f=3",
      "*select * from s1 cross join s7 cross join s8 where s7.id=s1.c and s8.id=s1.a and s7.f=3 and s8.g=2",
      "*select * from s7, s8, s1 where s7.id=s1.c and s8.id=s1.a and s7.f=3 and s8.g=2",
      "^select * from s1 where a=7",
      "^select * from s5 where n between 10 and 20",
      "^select * from s1 cross join s7 where s7.id=s1.c and s7.f=3",
      "^select * from s1 cross join s7 cross join s8 where s7.id=s1.c and s8.id=s1.a and s7.f=3 and s8.g=2",
      "^select * from s1 cross join s3 where s3.y=s1.c and s3.z=1",
      "^explain query plan select * from s1 cross join s7 cross join s8 where s7.id=s1.c and s8.id=s1.a and s7.f=3 and s8.g=2",
      "^explain query plan select * from s5 where n=17",
      "*select * from s5 where (m,n)>(2,1990)",
      "*select * from s5 where (m,n)<(1,30)",
      "*select * from s1 where a>150",
      "*select * from s1 where c>500",
      "*select * from s1 where a>50 and a<40",
      "*select * from s5 where n>=636 and n<=1304",
      "*select * from s1 where a=7 and rowid=5",
      "*select * from s2 where v=3 and k='key17'",
      "*select * from s1 where b=?1 and c=17",
      "*select * from s1 where a in (7, 7, 7, 7)",
      "*select * from s10 where t=1",
      "*select * from s11 where h>5",
      "*select * from s9, s7, s8 where s7.id=s9.u and s8.id=s9.v and s7.f=3 and s8.g=2",
      "^select * from s9, s7, s8 where s7.id=s9.u and s8.id=s9.v and s7.f=3 and s8.g=2",
      "^select * from s9 left join s7 on s7.id=s9.u and s7.f=3 left join s8 on s8.id=s9.v and s8.g=2",
      "^select * from s1 where a=?1",
      "^select * from s1 where b like ?1",
      "*select * from s12 where x=?1 and y=3",
      "*select * from s12 where x is null and y=3",
      "*select k, v from s2 where v=3 and k in ('key17','key18')",
      "*select a from s1 where a=7 and rowid in (5, 6)",
      "*select a from s1 where a=7 and rowid=5",
      0
    }
  },
  /* Case 3: the code of ANALYZE (mode 512), of a database whose statistics tables exist (making them, or
  ** deleting the rows of one table, takes a nested statement, E13 and E14); with an analysis limit (mode 1024)
  ** or STAT4 turned off (mode 2048) */
  { "CREATE TABLE a1(a INT, b TEXT COLLATE NOCASE, c INT, d INT NOT NULL, e); "
    "CREATE INDEX a1ab ON a1(a, b); "
    "CREATE INDEX a1cd ON a1(c DESC, d); "
    "CREATE UNIQUE INDEX a1c ON a1(c); "
    "CREATE UNIQUE INDEX a1d ON a1(d); "
    "CREATE INDEX a1e ON a1(e) WHERE e IS NOT NULL; "
    "CREATE INDEX a1x ON a1(a+c, lower(b)); "
    "CREATE TABLE a2(k TEXT, j INT, v INT, w, PRIMARY KEY(k, j)) WITHOUT ROWID; "
    "CREATE INDEX a2v ON a2(v, w); "
    "CREATE TABLE a3(p, q); "
    "CREATE TABLE a4(h INT); "
    "CREATE INDEX a4h ON a4(h) WHERE h>0; "
    "CREATE TABLE a5(x INTEGER PRIMARY KEY, y INT, z AS (y*2)); "
    "CREATE INDEX a5z ON a5(z, y); "
    "CREATE TABLE a6(k INT PRIMARY KEY, v) WITHOUT ROWID; "
    "CREATE VIEW a7 AS SELECT * FROM a1; "
    "CREATE TABLE a8(a, b, c, d); "
    "CREATE INDEX a8abcd ON a8(a, b, c, d); "
    "CREATE INDEX a8a ON a8(a); "
    "CREATE TABLE a9(k INT, j INT, u, v, PRIMARY KEY(k, j)) WITHOUT ROWID; "
    "CREATE INDEX a9u ON a9(u); "
    "CREATE INDEX a9v ON a9(v); "
    "INSERT INTO a1 VALUES(1, 'x', 1, 1, NULL); "
    "INSERT INTO a3 VALUES(1, 2); "
    "ANALYZE; ",
    {
      "!analyze",
      "!analyze main",
      "!analyze \"main\"",
      "%!analyze",
      "$!analyze main",
      "%$!analyze",
      "!analyze nosuch",
      "!analyze nosuch.a1",
      0
    }
  },
  /* sqlite3Select (E15 s1): '|' codes the SELECT with the real sqlite3Select and dumps the result columns'
  ** names; '#' turns full_column_names on and '_' short_column_names off. SELECTs without FROM run. */
  { "CREATE TABLE t1(a INTEGER PRIMARY KEY, b TEXT, c INT, d REAL); "
    "CREATE INDEX t1b ON t1(b); "
    "CREATE INDEX t1cd ON t1(c, d); "
    "CREATE TABLE t2(x INT, y TEXT COLLATE nocase, z); "
    "CREATE INDEX t2x ON t2(x); "
    "CREATE TABLE t3(p, q BLOB, r ANY); "
    "CREATE TABLE wr(k TEXT PRIMARY KEY, v INT) WITHOUT ROWID; "
    "CREATE UNIQUE INDEX t3pq ON t3(p, q); "
    "CREATE TABLE t4(m INT NOT NULL, n INT NOT NULL); "
    "CREATE TABLE t5(e INT, f INT, g TEXT); "
    "CREATE INDEX t5ef ON t5(e+f, g); "
    "CREATE TABLE t7(e INT, f INT, g TEXT); "
    "CREATE INDEX t7gef ON t7(g, e*f); "
    "CREATE TABLE t6(u INT, w INT); "
    "CREATE INDEX t6uw ON t6(u, w); "
    "CREATE TABLE wr2(k TEXT PRIMARY KEY, v INT, w TEXT) WITHOUT ROWID; "
    "CREATE INDEX wr2v ON wr2(v); "
    "CREATE TABLE g(a INT, b INT); "
    "CREATE INDEX gab ON g(a, b); "
    "ANALYZE g; "
    "DELETE FROM sqlite_stat1; "
    "INSERT INTO sqlite_stat1 VALUES('g', 'gab', '10000 1000 2'); "
    "CREATE TABLE t8(h INT, i INT, j INT); "
    "CREATE INDEX t8h ON t8(h) WHERE i > 0; "
    "CREATE UNIQUE INDEX t8i ON t8(i DESC); "
    "CREATE INDEX t8ij ON t8(i DESC, j); "
    "CREATE VIEW v1 AS SELECT a, b FROM t1 WHERE c > 0; "
    "CREATE VIEW v2(k, n) AS SELECT x, count(*) FROM t2 GROUP BY x; "
    "CREATE VIEW vu AS SELECT a, b FROM t1 UNION ALL SELECT x, y FROM t2; "
    "CREATE VIEW vbad(k, n) AS SELECT 1; ",
    {
      /* without FROM: these run */
      "|select 1",
      "|select 1 as one, 'x', 2+3, null, x'0102', 1.5",
      "|select 1 limit 0",
      "|select 1 limit 1",
      "|select 1 limit 1 offset 1",
      "|select 1 limit 2 offset 0",
      "|select 1 limit -1 offset -1",
      "|select 1 limit 1+1",
      "|select 1 limit ?1",
      "|select 1 limit 1 offset ?1",
      "|select 7 where 0",
      "|select 7 where 1",
      "|select 5 order by 1",
      "|select 5, 6 order by 2 desc, 1",
      "|select 5 order by 1 limit 1",
      "|select 5 order by 1 limit 0",
      "|select 5 order by 1 limit 3 offset 1",
      "|select distinct 3",
      "|select distinct 3, 4 order by 2",
      "|select distinct 3 limit 1",
      "|select distinct 3 limit 1 offset 1",
      /* one table */
      "|select * from t1",
      "|select a, b from t1 where b = 'x'",
      "|select b from t1 order by b",
      "|select b from t1 order by c",
      "|select c, d from t1 order by c desc, d",
      "|select b, c from t1 order by b, c",
      "|select b, c from t1 where b > 'a' order by b, c",
      "|select c, d, b from t1 order by c, b",
      "|select * from t1 order by b limit 5",
      "|select * from t1 order by c limit 3 offset 2",
      "|select c, b from t1 order by c, b limit 3",
      "|select c, b from t1 order by c, b limit 3 offset 1",
      "|select * from t1 limit 4 offset 2",
      "|select b, a, c from t1 order by a desc limit 2",
      "|select d from t1 order by d, c, b",
      "|select distinct b from t1",
      "|select distinct z from t2",
      "|select distinct a, b from t1",
      "|select distinct c from t1",
      "|select distinct z, x from t2 order by z",
      "|select distinct p, q from t3",
      "|select distinct q from t3",
      "|select distinct b, c from t1 order by c",
      "|select distinct z from t2 limit 2 offset 1",
      "|select x from t2 where x = 5 and y = x",
      "|select k, v from wr order by v limit 10",
      "|select k, v from wr where k > 'm' order by k",
      "|select rowid, _rowid_, oid from t3",
      "|select a as 'my col', b, c+1, t2.x, t2.*, * from t1, t2",
      "|select t1.a, t1.b as bb, (b), -c from t1",
      "|select * from t3 where p = q and q = 4 and r = p",
      /* joins */
      "|select * from t1, t2 where t1.c = 7 and t2.x = t1.c",
      "|select * from t1, t2 where t1.c = t2.x and t2.x = 'a' and t1.b = t1.c",
      "|select * from t1 left join t2 on t1.a=t2.x where t2.x > 3",
      "|select * from t1 left join t2 on t1.a=t2.x where t2.z is null",
      "|select * from t1 left join t2 on t1.a=t2.x",
      "|select * from t1 left join t2 on t1.a=t2.x and t2.x = 3 where t1.c = 2 and t1.d = t1.c",
      "|select * from t1 left join t2 on t1.a=t2.x where coalesce(t2.x, 1) > 3",
      "|select * from t1 left join t2 on t1.a=t2.x left join t3 on t3.p = t2.x where t3.q > 0",
      "|select t1.a, t2.* from t1 join t2 on t2.x = t1.a order by t2.y",
      "|select * from t1 cross join t2 where t1.a = t2.x order by t1.b, t2.y",
      "|select distinct t1.b, t2.y from t1, t2 where t1.a = t2.x",
      /* ORDER BY partly satisfied by an index, with a LIMIT; DESC sort keys */
      "|select b, c from t1 order by b, c limit 3",
      "|select b, c from t1 order by b, c limit 3 offset 2",
      "|select b, c, d from t1 where b > 'a' order by b, c, d limit 3",
      "|select b, d from t1 order by d desc",
      "|select b, c from t1 order by b desc, c desc",
      "|select b, c from t1 order by b desc, c limit 2",
      "|select t1.b, t2.x from t1, t2 where t2.x > t1.c order by t1.b, t2.x limit 5",
      "|select t1.c, t2.x from t1, t2 where t2.x = t1.d order by t1.c, t2.x limit 5",
      "|select t1.a, t2.x from t1 join t2 on t2.x >= t1.a order by t1.a, t2.x limit 4",
      "|select * from t2, t1 where t1.b = t2.y order by t1.b, t1.a limit 3",
      "|select t1.b, t2.x, t2.y from t1, t2 where t2.x = t1.d order by t2.x limit 5",
      "|select abs(-3), b, upper('x') from t1",
      /* EXPLAIN QUERY PLAN */
      "|explain query plan select distinct c from t1",
      "|explain query plan select distinct b, d from t1",
      "|explain query plan select c, b from t1 order by c, b",
      "|explain query plan select c, b, a from t1 order by c, b, a",
      "|explain query plan select b from t1 order by d",
      /* constant propagation */
      "|select * from t1 where a = -c and c = 4 and d > a",
      "|select * from t1 where 4 = c and d = c",
      "|select * from t2 where y = 'a' and z = y",
      "|select * from t1 where c = 4 and c = 5 and d = c",
      "|select * from t3, t1 where t3.q = 4 and t1.b = t3.q",
      "|select * from t3, t1 where t3.q = 4 and t1.d = t3.q and t1.b > t3.q",
      "|select * from t1, t2 where t1.c = t2.x and t2.x = 3 and t1.d = t2.x + 1",
      /* outer joins against NOT NULL columns, RIGHT JOIN */
      "|select * from t1 left join t4 on t4.m = t1.a where t4.n > 0 and t4.m is not null",
      "|select t4.n is null, t4.m in (1, 2) from t1 left join t4 on t4.m = t1.a where t4.n > 0",
      "|select * from t1 left join t4 on t4.m = t1.a and t4.n = 2 where t4.n is not null",
      "|select * from t1 right join t2 on t1.a = t2.x where t1.b = 'a'",
      "|select * from t1 right join t2 on t1.a = t2.x where t1.b = 'a' and t2.x = t1.c",
      "|select * from t1 full join t4 on t4.m = t1.a where t4.n > 0",
      "|select * from t1 full join t4 on t4.m = t1.a where t1.c > 0",
      "|select * from t4 left join t1 on t4.m = t1.a right join t2 on t2.x = t4.n where t1.c > 0",
      /* column names */
      "#|select a, b, t2.x, c+1, a as aa from t1, t2",
      "_|select a, b, t2.x, c+1, a as aa, rowid from t1, t2",
      "#_|select a, b, x from t1, t2",
      "#|select a, rowid, k from t1, wr",
      "_|select 1, 'a', ?1",
      "|select * from t1 where a = ?1",
      /* errors */
      "|select nosuch from t1",
      "|select * from nosuch",
      /* aggregates (E15 s1 part B): their functions' bodies come with E19, so none runs */
      "|select count(*)",
      "|select sum(1), max(2), min(3, 4)",
      "|select 1 group by 1",
      "|select count(*) from t1",
      "|select count(*) from wr",
      "|select count(*) from t4",
      "|select count(*) from t1 not indexed",
      "|explain query plan select count(*) from t1",
      "|explain query plan select count(*) from wr",
      "|explain query plan select count(*) from t4",
      "|select count(*) from t2 where x > 1",
      "|select count(*), count(a) from t1",
      "|select count(*) from t1, t2",
      "|select count(distinct x) from t2",
      "|select count(distinct z) from t2",
      "|explain query plan select count(distinct z) from t2",
      "|select count(distinct a, b) from t1",
      "|select count(x), sum(c) from t1, t2",
      "|select min(c) from t1",
      "|select max(c) from t1",
      "|select min(a) from t1",
      "|select min(m) from t4",
      "|select max(x) from t2 where x < 10",
      "|select max(a) from t1 where a < 5",
      "|select max(c), min(c) from t1",
      "|select min(c+1) from t1",
      "|select a, max(c) from t1",
      "|select a, sum(c) from t1",
      "|select b, min(y) from t1, t2",
      "|select avg(d), total(d) from t1 where c = 1",
      "|select sum(c) from t1 having sum(c) > 0",
      "|select count(*) from t1 having 1",
      "|select c, count(*) from t1 group by c",
      "|select z, count(*) from t2 group by z",
      "|explain query plan select z, count(*) from t2 group by z",
      "|select b, c, sum(d) from t1 group by b, c",
      "|select x, y, sum(z) from t2 group by x",
      "|select z, y, count(*) from t2 group by z",
      "|select a, b from t1 group by a",
      "|select v, count(*) from wr group by v",
      "|select c, count(*) from t1 group by c order by c",
      "|select z, count(*) from t2 group by z order by z",
      "|select z, count(*) from t2 group by z order by z desc",
      "|select z, count(*) from t2 group by z order by count(*)",
      "|select sum(c), b from t1 group by b order by sum(c) desc limit 3",
      "|select z, count(*) from t2 group by z having z > 1",
      "|select z, count(*) from t2 group by z having count(*) > 1",
      "|select z from t2 group by z having count(*) > 1 and z < 5 and 1",
      "|select count(*) from t1 group by a having a > 2",
      "|select x, count(distinct z) from t2 group by x",
      "|select z, count(distinct x) from t2 group by z",
      "|select distinct y from t2 order by y",
      "|select distinct c from t1 order by c",
      "|select distinct b, c from t1 order by b, c",
      "|explain query plan select distinct z from t2 order by z",
      "|select distinct count(*) from t2 group by z",
      "|select z, count(*) from t2 group by z limit 2",
      "|select z, count(*) from t2 group by z order by 2 limit 1 offset 1",
      "|select group_concat(b, ',' order by c) from t1",
      "|select group_concat(b order by b) from t1",
      "|select group_concat(distinct b order by b) from t1",
      "|select max(c order by d) from t1",
      "|select json_group_array(c order by d) from t1",
      "|select x, group_concat(y order by z desc) from t2 group by x",
      "|select count(*) filter (where c > 1) from t1",
      "|select a, max(c) filter (where d > 0) from t1",
      "|select a, sum(c) filter (where d > 0), max(d) from t1",
      "|select e+f, count(*) from t5 group by e+f",
      "|select g, sum(e+f) from t5 group by g",
      "|select e+f, sum(e+f) from t5 where e+f > 0 group by e+f, g",
      "|select count(*) from t5 where e+f = 3",
      "|select a from t1 group by sum(c)",
      "|select sum(max(c)) from t1",
      "|select z from t2 group by z having false",
      "|select max(c) from t1 having max(c) > 0",
      "|select sum(c) from t1 order by 1",
      "|select g, sum(e*f) from t7 group by g",
      "|select g, max(e*f) from t7 where g > 'a' group by g",
      "|explain query plan select group_concat(b, ',' order by c) from t1",
      "|select json_group_array(c order by c) from t1",
      "|select json_group_object(b, c order by d) from t1",
      "|select sum(abs(1)), count(length('x')) from t1",
      "|select count(*) from wr not indexed",
      "|select count(*) from t6",
      "|explain query plan select count(*) from t6",
      "|select count(*) from wr2",
      "|explain query plan select count(*) from wr2",
      "|select c, count(distinct d) from t1 group by c",
      "|select distinct a from g order by a",
      "|select distinct a, b from g order by a, b",
      "|select a, count(*) from g group by a",
      /* NATURAL and USING joins */
      "|select * from t5 natural join t7",
      "|select * from t5 join t7 using (e)",
      "|select t7.*, t5.f from t5 natural join t7",
      "|select * from t5 left join t7 using (e, g)",
      "|select * from t5 right join t7 using (e)",
      "|select * from t5 full join t7 using (g)",
      "|select e, f, g from t5 full join t7 using (e, f, g)",
      "|select * from t1 natural left join g",
      "|select * from t1 natural join g where a > 2",
      "|select * from t5 cross join t7 where t5.e = t7.e",
      "|select * from t5 join t7 using (e) join g on g.a = t5.e",
      "|select * from t5 join t7 using (e) join t6 on u = e",
      "|select * from t5 full join t7 using (e) full join g on g.a = e",
      "|select * from t5, t7 left join t6 on t6.u = t7.e",
      "|select * from t5 natural join t7 natural join g",
      "|select * from t1 join t2 on t2.x = t1.a join t3 on t3.p = t2.y where t3.r is not null",
      "|select count(*), e from t5 natural join t7 group by e",
      "|select * from t5 join t7 using (nosuch)",
      "|select * from t5 natural join t7 on t5.e = t7.e",
      "|select * from t1 left join t2 using (a)",
      "|select * from t5 join t7 using (e) where t5.e = 1 and t7.e = 2",
      "|select * from t5 join t7 using (e) full join t5 as t8 using (e)",
      "|select * from t5 cross join t7 full join t5 as t8 using (e)",
      "|select e, t5.e, t7.e from t5 full join t7 using (e)",
      "|select 1 from t5 join t7 using (g)",
      "|select 1 from t7 join t5 using (g)",
      "|select 1 from t7 left join t5 using (g)",
      /* subqueries in expressions (E15 s2 part A) */
      "|select (select max(x) from t2)",
      "|select a, (select y from t2 where x = t1.a) from t1",
      "|select * from t1 where a in (select x from t2)",
      "|select * from t1 where a in (select rowid from t3)",
      "|select * from t1 where b in (select k from wr)",
      "|select * from t1 where c in (select v from wr2)",
      "|select * from t1 where c in (select u from t6)",
      "|select * from t1 where a in (select a from g)",
      "|select * from t6 where u in (select u from t6)",
      "|select * from t1 where b in (select y from t2)",
      "|select * from t2 where y in (select b from t1)",
      "|select * from t2 where x in (select p from t3)",
      "|select * from t1 where c in (select x from t2 order by y limit 2)",
      "|select * from t1 where a in (select distinct x from t2)",
      "|select * from t1 where a in (select x from t2 where y = 'a')",
      "|select a not in (select x from t2) from t1",
      "|select a in (select x from t2), c not in (select m from t4) from t1",
      "|select 1 from t4 where m in (select m from t4)",
      "|select (a, c) in (select e, f from t5) from t1",
      "|select * from t1 where (a, c) in (select p, q from t3)",
      "|select * from t1 where (c, d) in (select x, z from t2)",
      "|select exists (select 1 from t2 where x = t1.a) from t1",
      "|select * from t1 where not exists (select * from t2 where t2.x = t1.c)",
      "|select (select x from t2 limit 3)",
      "|select (select x from t2 limit 0)",
      "|select (select x from t2 limit ?1 offset 1)",
      "|select (select x, y from t2)",
      "|select a in (select x, y from t2) from t1",
      "|select * from t1 where a = (select max(x) from t2)",
      "|select * from t1 where a > (select avg(x) from t2) order by b",
      "|select (a, b) = (select x, y from t2) from t1",
      "|select (a, b) < (select x, y from t2 where x = t1.c) from t1",
      "|select c, (select count(*) from t2 where x = t1.c) from t1 group by c",
      "|select c, count(*) from t1 group by c having count(*) > (select count(*) from t2)",
      "|select (select a from t1 where a = t2.x) from t2",
      "|select * from t1 where a in (select x from t2) and c in (1, 2)",
      "|select * from t1 where c in (select x from t2) order by c",
      "|select x from t2 where x in (select x from t2 where x > t2.x)",
      "|select * from t1 where a in (select x from t2 where x = t1.c)",
      "|select case when a in (select x from t2) then 1 else 2 end from t1",
      "|select coalesce((select y from t2 where x = a), 'none') from t1",
      "|explain query plan select * from t1 where a in (select x from t2)",
      "|explain query plan select a, (select y from t2 where x = t1.a) from t1",
      "|explain query plan select * from t1 where b in (select k from wr)",
      "|explain query plan select * from t1 where a in (select rowid from t3)",
      "|explain query plan select exists (select 1 from t2 where x = t1.a) from t1",
      "|explain query plan select * from t1 where a in (select x from t2 where x = t1.c)",
      "|explain query plan select (select max(x) from t2), (select max(x) from t2) from t1",
      "|select (select max(x) from t2) between a and c from t1",
      "|explain query plan select (select max(x) from t2) between a and c from t1",
      "|select (select y from t2 where x = t1.a) between b and 'z' from t1",
      "|select (a in (select x from t2)) between b and c from t1",
      "|explain query plan select (a in (select x from t2)) between b and c from t1",
      "|select (c in (select max(x) from t2 where x > t1.a)) between 0 and 1 from t1",
      "|select (b in (select y from t2 group by y)) between 0 and d from t1",
      "|select (p, q, r) in (select x, y, z from t2) from t3",
      "|select * from t3 where p in (select k from wr)",
      "|select * from t3 where p in (select p from t3)",
      "|select (q, p) in (select q, p from t3) from t3",
      "|select * from t1 where c in (select h from t8)",
      "|select * from t1 where a in (select i from t8)",
      "|select c in (select i from t8) from t1",
      "|select (c, a) in (select j, i from t8) from t1",
      "|explain query plan select * from t1 where a in (select i from t8)",
      "|select * from t1 where (c, d) > (select x, z from t2)",
      "|explain query plan select * from t1 where (c, d) > (select x, z from t2)",
      "|select 'x' in (select k from wr)",
      "|select * from t1 where b || 'x' in (select k from wr)",
      "|select c in (select h from t8) from t1",
      "|select (p, q, q) in (select x, y, z from t2) from t3",
      /* compound SELECTs (E15 s2 part B) */
      "|select a, b from t1 union all select x, y from t2",
      "|select a from t1 union all select x from t2 union all select p from t3",
      "|select a, b from t1 union all select x, y from t2 limit 5",
      "|select a, b from t1 union all select x, y from t2 limit 5 offset 2",
      "|select a from t1 union all select x from t2 union all select p from t3 limit 3 offset 1",
      "|select a, b from t1 union select x, y from t2",
      "|select a, b from t1 except select x, y from t2",
      "|select a, b from t1 intersect select x, y from t2",
      "|select a from t1 union select x from t2 union select p from t3",
      "|select a from t1 union all select x from t2 union select p from t3",
      "|select a from t1 union select x from t2 union all select p from t3",
      "|select a from t1 except select x from t2 intersect select p from t3",
      "|select a, b from t1 union select x, y from t2 limit 4 offset 1",
      "|select a, b from t1 intersect select x, y from t2 limit 3",
      "|select y from t2 union select b from t1",
      "|select b from t1 union select y from t2",
      "|select y, z from t2 intersect select b, c from t1",
      "|select distinct b from t1 union all select distinct y from t2",
      "|select count(*) from t1 union all select max(x) from t2",
      "|select c, count(*) from t1 group by c union select x, 1 from t2",
      "|select 1, 'a' union all select 2, 'b'",
      "|select 1 union select 2 union select 1",
      "|select 1 except select 2",
      "|select 1 intersect select 1",
      "|select a, b from t1 union all select x, y from t2 order by 1",
      "|select a, b from t1 union all select x, y from t2 order by 2 desc, 1",
      "|select a, b from t1 union select x, y from t2 order by 1",
      "|select a, b from t1 union select x, y from t2 order by b",
      "|select a, b from t1 except select x, y from t2 order by 2",
      "|select a, b from t1 intersect select x, y from t2 order by 1 desc",
      "|select a, b from t1 union all select x, y from t2 order by 1 limit 3",
      "|select a, b from t1 union all select x, y from t2 order by 1 limit 3 offset 2",
      "|select a, b from t1 union select x, y from t2 order by 1 limit 3 offset 2",
      "|select b from t1 union select y from t2 order by 1",
      "|select y from t2 union select b from t1 order by 1",
      "|select b from t1 union all select y from t2 order by 1 collate rtrim desc",
      "|select a, b, c from t1 union select x, y, z from t2 order by 3, 1",
      "|select a, b from t1 union select x, y from t2 order by 1 desc nulls first",
      "|select a from t1 union all select x from t2 union all select p from t3 union all select e from t5 order by 1",
      "|select a from t1 union select x from t2 union select p from t3 union select e from t5 union select"
      " h from t8 order by 1",
      "|select a from t1 union all select x from t2 union select p from t3 order by 1",
      "|select a from t1 except select x from t2 union all select p from t3 order by 1",
      "|select c, count(*) from t1 group by c union all select x, y from t2 order by 2",
      "|explain query plan select a, b from t1 union all select x, y from t2",
      "|explain query plan select a from t1 union select x from t2 union select p from t3",
      "|explain query plan select a from t1 except select x from t2",
      "|explain query plan select a from t1 intersect select x from t2",
      "|explain query plan select a, b from t1 union select x, y from t2 order by 1",
      "|explain query plan select a from t1 union all select x from t2 union all select p from t3 union"
      " all select e from t5 order by 1",
      "|select * from t1 where a in (select x from t2 union select p from t3)",
      "|select * from t1 where a in (select x from t2 intersect select p from t3)",
      "|select * from t1 where a in (select x from t2 union all select p from t3 order by 1 limit 2)",
      "|select (select x from t2 union select p from t3)",
      "|select (select x from t2 union all select p from t3 order by 1)",
      "|select (select y from t2 except select b from t1 order by 1 desc)",
      "|select exists (select x from t2 union select p from t3)",
      "|values (1, 2), (3, 4)",
      "|values (1), (2), (3)",
      "|select (values (1), (2))",
      "|select * from t1 where a in (values (1), (2))",
      "|select a from t1 union select x, y from t2",
      "|select a from t1 union select x from t2 order by 2",
      "|select a from t1 union select x from t2 order by nosuch",
      "|select a from t1 order by a union select x from t2",
      "|select a from t1 limit 1 union select x from t2",
      "|explain query plan select * from t1 where a in (values (1), (2)) and b in (select y from t2)",
      "|select 1 union select 2 union all select y from t2",
      "|select a from t1 union select x from t2 union all select p from t3 union all select e from t5 order by 1",
      "|explain query plan values (1), (2), (3)",
      "|explain query plan select (values (1), (2))",
      "|select a from t1 union all select x from t2 union all select p from t3 order by 1",
      "|explain query plan select * from t1 where a in (select x from t2 union all select p from t3 order"
      " by 1 limit 2) and b in (select y from t2)",
      "|explain query plan select * from t1 where a in (select x from t2 union select p from t3) and b in"
      " (select y from t2)",
      /* subqueries and views in FROM (E15 s2 part C) */
      "|select * from (select a, b from t1 where c > 5)",
      "|select a + 1 from (select a, b from t1) where b = 'x'",
      "|select * from v1",
      "|select * from v1 where a > 10 order by b",
      "|select * from v2",
      "|select * from v2 where k > 3",
      "|select * from t3, v2 where k > 3",
      "|select * from v2 as a1, v2 as a2 where a1.k = a2.k",
      "|explain query plan select * from v2 as a1, v2 as a2 where a1.k = a2.k",
      "|select * from vu",
      "|select * from vu where a > 1",
      "|select count(*) from vu",
      "|explain query plan select count(*) from vu",
      "|select * from t1, vu where t1.a = vu.a",
      "|select * from t1 left join (select x, y from t2) as s on t1.a = s.x",
      "|select * from t1 left join (select x, 5 as five from t2) as s on t1.a = s.x",
      "|select * from (select x from t2 order by y limit 3)",
      "|select upper(b) from (select b from t1 order by c limit 10)",
      "|explain query plan select upper(b) from (select b from t1 order by c limit 10)",
      "|select * from t1 where a in (select k from v2)",
      "|select * from (select x, y from t2 union select a, b from t1) where x > 2",
      "|select * from (select a, c from t1 union select x, x from t2) where a > 2",
      "|select * from t1 left join (select x, count(*) as n from t2 group by x) as s on s.x = t1.a",
      "|explain query plan select * from t1 left join (select x, count(*) as n from t2 group by x) as s on"
      " s.x = t1.a",
      "|select * from t1, (select x, count(*) as n from t2 group by x) as s where s.n = t1.a",
      "|select * from (select a, b from t1 order by b) order by a",
      "|select distinct * from (select x from t2 limit 2)",
      "|select * from vbad",
      "|select b from t1 union select y from t2 order by 1 collate nocase",
      "|select 1 union all values (2), (3)",
      "|select * from t1 where exists (select 1 from (select x from t2) where x = t1.a)",
      "|with c as (select x, y from t2 where x > 1) select * from c",
      "|with c as materialized (select x, y from t2) select * from c, t1 where c.x = t1.a",
      "|with c as (select x, count(*) as n from t2 group by x) select * from c as c1, c as c2 where c1.x = c2.n",
      "|explain query plan with c as (select x, count(*) as n from t2 group by x) select * from c as c1, c"
      " as c2 where c1.x = c2.n",
      "|with c as not materialized (select x from t2) select * from c as c1, c as c2",
      "|select * from (select * from (select a, b, c from t1 where a > 1) where b > 'm') where c < 5",
      "|select s.p from (select p, q from t3 limit 4) as s, t1 where s.p = t1.a",
      "|select * from (select a from t1 union all select x from t2) order by 1",
      "|select x from (select x, y, z from t2) where y = 'q'",
      "|select * from (select max(a) as m from t1), (select min(x) as n from t2)",
      "|select s.m in (1, 2) from t1 left join (select m from t4) as s on t1.a = s.m",
      "|select a from (select a, true as t from t1) where t",
      "|select a from (select a, false as f from t1) where f",
      "|select * from t2 left join (select a, b from t1) as s on s.a = t2.x and s.b > 'k'",
      "|select (select count(*) from t3 where p = s.a) from (select a from t1) as s",
      "|select a, count(*) from (select a, b from t1 where c > 1) group by a having max(b) > 'q'",
      "|select upper(b) from (select a, b from t1)",
      "|select * from (select a from t1) as s where exists (select 1 from (select x from t2 where x = s.a))",
      "|select a from (select a from t1) as s where a in (select x from t2 where x > s.a union all select p"
      " from t3 where p < s.a)",
      "|select * from (select x from t2 limit 3) limit 2",
      "|select * from t1, (select distinct x from t2) as s where s.x = t1.a",
      "|select * from t1, (select x from t2 limit 3) as s where s.x = t1.a",
      "|select count(*) from (select x from t2 limit 3)",
      "|select * from (select x, y from t2 order by y limit 5) order by x",
      "|select count(*) from (select x from t2 order by y)",
      "|select * from (select x from t2 limit 3) where x > 1",
      "|select * from t3 left join (select a, x from t1, t2 where t1.a = t2.x) as s on s.a = t3.p",
      "|select * from (select x from t2 union all select count(*) from t3)",
      "|select * from (select x from t2 union select e from t5 union all select a from t1)",
      "|select * from (select x from t2 union all select e from t5 order by 1)",
      "|select x from (select x, y from t2 union all select e, g from t5) order by y",
      "|select x from (select x, y from t2 union all select e, g from t5) order by 1",
      "|select * from (select x from t2 union all select q from t3)",
      "|select * from t1 left join (select x, y from t2 where y > 'k') as s on t1.a = s.x",
      "|select y from (select x, y from t2 order by x)",
      "|select * from v2 where n > 1",
      "|select * from v2 as a1, v2 as a2 where a1.k = a2.k and a2.k > 5",
      "|select * from v2 where k > 3 and n < 9",
      "|with c as (select x, count(*) as n from t2 group by x) select * from c where x in (select n from c)"
      " and x > 2",
      "|select x from (select x, y from t2 order by y limit 5)",
      "|select x from (select x, y from t2 union select e, g from t5)",
      "|with c as materialized (select x, y from t2) select x from c",
      "|select * from v2 as a1, t1, v2 as a2 where a1.k = t1.a and a2.k = t1.c",
      "|select * from t1 where a in (select x from (select x, y from t2 order by y))",
      "|select x, count(*) from (select x, y from t2 order by y) group by x",
      "|select * from (select x from t2 union all select cast(count(*) as int) from t3)",
      "|select * from (select x from t2 union all select distinct e from t5)",
      "|select x from (select x, y from t2 order by y) group by x",
      "|select * from (select cast(count(*) as int) from t3 union all select x from t2)",
      "|select * from (select distinct e from t5 union all select x from t2)",
      "|select * from (select x from t2 union select e from t5) as s1, t2 where s1.x = t2.z",
      "|select * from (select x from t2 where x = 5 intersect select e from t5) as s1, t2 where s1.x = t2.z",
      "|select * from (select x from t2 union all select e from t5 order by 1) as s1, t2 where s1.x = t2.z",
      "|select * from (select x from t2 union all select q from t3) as s1, t2 where s1.x = t2.z",
      "|select * from v2 as a1, v2 as a2, t3 where a1.k = t3.p and a2.k = t3.r",
      /* recursive common table expressions (E15 s2 part C2) */
      "|with recursive c(n) as (select 1 union all select n + 1 from c where n < 10) select n from c",
      "|with recursive c(n) as (select 1 union select n + 1 from c where n < 10) select n from c",
      "|with recursive c(n) as (select 1 union all select n + 1 from c order by 1 limit 20) select n from c",
      "|with recursive c(n) as (select 1 union select n + 1 from c order by 1 desc) select n from c limit 5",
      "|with recursive c(n) as (select 1 union all select n + 1 from c limit 10 offset 2) select * from c",
      "|with recursive c(n) as (select 1 union all select count(*) from c) select * from c",
      "|with recursive c(n) as (select 1 union all select n + 1 from c where n < 5 union all select n * 2"
      " from c where n < 3) select * from c",
      "|with recursive c(n) as (select 1 union all select 2 union all select n + 1 from c where n < 5)"
      " select * from c",
      "|with recursive c(n, s) as (select 1, 'a' union all select n + 1, s || y from c, t2 where c.n ="
      " t2.x) select * from c",
      "|explain query plan with recursive c(n) as (select 1 union all select n + 1 from c where n < 10)"
      " select n from c",
      "|with recursive c(n) as (select 1 union all select n + 1 from c where n < 10) select * from t1 where"
      " a in (select n from c)",
      "|with recursive c(n) as (select x from t2 union all select n + 1 from c where n < 100) select"
      " count(*) from c",
      "|with recursive c(n, d) as (select 1, 0 union all select n * 2, d + 1 from c where d < 3 union all"
      " select n * 2 + 1, d + 1 from c where d < 3 order by 2 desc) select * from c",
      "|with recursive c(n, s) as (select 1, 'x' union select n + 1, s collate nocase from c where n < 4"
      " order by s collate nocase) select * from c",
      "|with recursive c(n) as (select 1 union all select n + 1 from c where n < 3), d(m) as (select n from"
      " c union all select m * 10 from d where m < 100) select * from d",
      "|with recursive c(n) as (select 1 union all select n + 1 from c where n < 3) select * from c as c1, c as c2",
      "|explain query plan with recursive c(n) as (select 1 union all select 2 union all select n + 1 from"
      " c where n < 5) select * from c",
      "|with recursive c(n) as (select 1 union select n + 1 from c where n < 5 union select n * 2 from c"
      " where n < 3) select * from c",
      "|select * from t1, (select x from t2 union select e from t5) as s where s.x = t1.b",
      "|select * from t1, (select x from t2 union all select e from t5 limit 4) as s where s.x = t1.b",
      "|select * from t1, (select x from t2 intersect select e from t5) as s where s.x = t1.b",
      "|select * from t1, (select x from t2 union select e from t5 order by 1) as s where s.x = t1.b",
      "|select * from t1 left join (select x from t2 union select e from t5) as s on s.x = t1.b, t3 where"
      " t3.p = s.x",
      "|select * from (select * from (select x from t2 limit 3) union all select e from t5)",
      "|select * from t1 left join t4 on t4.m = t1.a, (select x from t2 union all select e from t5) as s"
      " where s.x = t1.a",
      /* VALUES as a co-routine (sqlite3MultiValues) */
      "|values (1, 'a'), (2, 'b'), (3, 'c')",
      "|values (1, 2), (3)",
      "|values (cast(1 as text)), (2), (3)",
      "|values (1), (random())",
      "|values (1), (2), (random()), (4)",
      "|values (1), (2), (random()), (4), (5)",
      "|with x as (select 1) values (1), (2)",
      "|select * from (values (1, 'x'), (2, 'y')) where column1 > 1",
      "|explain query plan select * from (values (1, 'x'), (2, 'y'), (3, 'z'))",
      "|select * from t1 where a in (values (1), (2), (3 + 4))",
      "|select * from t1, (values (1), (2)) as v where t1.a = v.column1",
      "|values (1), (2) union all values (3), (4)",
      "|select (values (1, 2), (3, 4))",
      "|values (x'01', 1.5, null), (x'02', 2.5, 'z')",
      0
    }
  },
  /* INSERT, DELETE and UPDATE (E14): ':' codes the statement with the real sqlite3Insert, sqlite3DeleteFrom or
  ** sqlite3Update, '<' turns PRAGMA count_changes on (SQLITE_CountRows). i9 is a copy of i1, i10 of i3 and i12 of i11, for the transfer
  ** optimization. */
  { "CREATE TABLE i1(a INTEGER PRIMARY KEY, b TEXT NOT NULL, c INT DEFAULT 7, d REAL CHECK(d > 0), e BLOB); "
    "CREATE UNIQUE INDEX i1b ON i1(b); "
    "CREATE INDEX i1ce ON i1(c, e); "
    "CREATE TABLE i2(x INTEGER PRIMARY KEY AUTOINCREMENT, y TEXT UNIQUE, z INT); "
    "CREATE TABLE i3(p TEXT, q INT, r, PRIMARY KEY(p, q)) WITHOUT ROWID; "
    "CREATE UNIQUE INDEX i3r ON i3(r); "
    "CREATE TABLE i4(m INT NOT NULL ON CONFLICT REPLACE DEFAULT 0, n TEXT NOT NULL ON CONFLICT IGNORE, "
    "  o INT UNIQUE ON CONFLICT REPLACE, p INT UNIQUE ON CONFLICT FAIL); "
    "CREATE TABLE i5(a INT, b INT, c INT GENERATED ALWAYS AS (a + b) STORED, d INT AS (a * 2) VIRTUAL, e TEXT); "
    "CREATE TABLE i6(a INT, b TEXT) STRICT; "
    "CREATE TABLE i7(a INT, b INT, c INT); "
    "CREATE UNIQUE INDEX i7ab ON i7(a, b) WHERE c > 0; "
    "CREATE UNIQUE INDEX i7e ON i7(a + b); "
    "CREATE TABLE i8(k INTEGER PRIMARY KEY ON CONFLICT REPLACE, v TEXT); "
    "CREATE INDEX i8v ON i8(v); "
    "CREATE TABLE i9(a INTEGER PRIMARY KEY, b TEXT NOT NULL, c INT DEFAULT 7, d REAL CHECK(d > 0), e BLOB); "
    "CREATE UNIQUE INDEX i9b ON i9(b); "
    "CREATE INDEX i9ce ON i9(c, e); "
    "CREATE TABLE i10(p TEXT, q INT, r, PRIMARY KEY(p, q)) WITHOUT ROWID; "
    "CREATE UNIQUE INDEX i10r ON i10(r); "
    "CREATE TABLE i11(a, b); "
    "CREATE TABLE i12(a, b); "
    "CREATE TABLE i13(a INT, b TEXT COLLATE nocase, c INT GENERATED ALWAYS AS (a * 3) STORED NOT NULL); "
    "CREATE TABLE i14(w TEXT, x INT, y INT AS (x + 1), z INT, CHECK (z <> x)); "
    "CREATE TABLE i15(a INT DEFAULT (1 + 2), b TEXT DEFAULT CURRENT_TIMESTAMP, c DEFAULT -5, d DEFAULT 'q'); "
    "CREATE VIEW iv AS SELECT a, b FROM i1; "
    "CREATE TABLE i16(g AS (k * 2), k INTEGER PRIMARY KEY, v); "
    "CREATE TABLE i17(a INT, b AS (c + 1), c AS (a * 2)); "
    "CREATE TABLE i18(a INT NOT NULL ON CONFLICT REPLACE DEFAULT 5, b AS (a + 1) STORED NOT NULL); "
    "CREATE TABLE i19(a INT, b TEXT, c INT AS (a + 1) STORED) STRICT; "
    "CREATE INDEX i19b ON i19(b); "
    "CREATE TABLE i20(k INTEGER PRIMARY KEY NOT NULL, v); "
    "CREATE TABLE i21(a INT, v AS (a * 2), b INT); "
    "CREATE UNIQUE INDEX i21b ON i21(b); "
    /* The transfer optimization's tests: x2 is a copy of x1, each other table differs from x1 in one way */
    "CREATE TABLE x1(a INT, b TEXT); "
    "CREATE TABLE x2(a INT, b TEXT); "
    "CREATE TABLE x3(a INT, b TEXT) STRICT; "
    "CREATE TABLE x4(a INT, b TEXT COLLATE nocase); "
    "CREATE TABLE x5(a INT NOT NULL, b TEXT); "
    "CREATE TABLE x6(a INT, b TEXT DEFAULT 'd'); "
    "CREATE TABLE x7(a INT, b TEXT DEFAULT 'e'); "
    "CREATE TABLE x8(a INT, b TEXT, CHECK (a > 0)); "
    "CREATE TABLE x9(a INT, b TEXT, CHECK (a > 1)); "
    "CREATE TABLE x10(a INT, b TEXT); CREATE INDEX x10a ON x10(a); "
    "CREATE TABLE x11(a INT, b TEXT); CREATE INDEX x11a ON x11(a); "
    "CREATE TABLE x12(a INT, b TEXT); CREATE INDEX x12b ON x12(b); "
    "CREATE TABLE x13(a INT, b TEXT); CREATE INDEX x13a ON x13(a DESC); "
    "CREATE TABLE x14(a INT, b TEXT); CREATE INDEX x14a ON x14(a COLLATE nocase); "
    "CREATE TABLE x15(a INT, b TEXT); CREATE INDEX x15a ON x15(a) WHERE b > 'a'; "
    "CREATE TABLE x16(a INT, b TEXT); CREATE UNIQUE INDEX x16a ON x16(a); "
    "CREATE TABLE x17(a INT, b TEXT); CREATE INDEX x17e ON x17(a + 1); "
    "CREATE TABLE x18(a INT, b TEXT); CREATE INDEX x18e ON x18(a + 2); "
    "CREATE TABLE x19(a INT, b TEXT, c AS (a + 1)); "
    "CREATE TABLE x20(a INT, b TEXT, c AS (a + 2)); "
    "CREATE TABLE x21(a INT, b TEXT, c); "
    "CREATE TABLE x22(a INTEGER PRIMARY KEY, b TEXT); "
    "CREATE TABLE x23(a INTEGER PRIMARY KEY ON CONFLICT REPLACE, b TEXT); "
    "CREATE TABLE x24(a INT, b REAL); "
    "CREATE TABLE x25(a INT, b TEXT, PRIMARY KEY(a)) WITHOUT ROWID; "
    "CREATE TABLE x26(a INT, b TEXT, PRIMARY KEY(a)) WITHOUT ROWID; "
    "CREATE TABLE x27(a INTEGER PRIMARY KEY AUTOINCREMENT, b TEXT); "
    "CREATE TABLE x28(a INT); "
    "CREATE TABLE x29(a INT); "
    "CREATE TABLE x30(a INT, b TEXT); CREATE UNIQUE INDEX x30a ON x30(a); "
    "CREATE TABLE x31(a INT, b TEXT, c AS (a + 1)); "
    "CREATE TABLE x32(a INT, b TEXT DEFAULT 'd'); "
    "CREATE TABLE x33(a INT, b TEXT, CHECK (a > 0)); "
    "CREATE TABLE x34(a INT, b TEXT); CREATE INDEX x34e ON x34(a + 1); "
    "CREATE TABLE i22(a INT, b INT, c INT); CREATE INDEX i22ab ON i22(a, b); CREATE INDEX i22ac ON i22(a, c); "
    /* UPDATE's: a PRIMARY KEY that is not the rowid with a partial index, and a generated column that depends on
    ** one defined after it, indexed */
    "CREATE TABLE i23(a TEXT PRIMARY KEY, b INT, c INT, d INT AS (b + 1), e INT); "
    "CREATE INDEX i23b ON i23(b) WHERE c > 0; "
    "CREATE TABLE i24(a INT, b INT AS (c + 1), c INT AS (a * 2), d INT); CREATE INDEX i24b ON i24(b); "
    "CREATE TABLE i25(a INT, b INT, c INT, PRIMARY KEY(c, a)) WITHOUT ROWID; CREATE INDEX i25b ON i25(b); "
    "CREATE TABLE i26(p TEXT PRIMARY KEY, u INT, v) WITHOUT ROWID; CREATE UNIQUE INDEX i26u ON i26(u); "
    "CREATE TABLE i27(k INTEGER PRIMARY KEY, v INT, w INT, CHECK (k > 0), CHECK (v < k), CHECK (w > 0));",
    {
      ":|insert into i1 values (1, 'x', 3, 1.5, x'00')",
      ":|insert into i1(b, d) values ('y', 2.5)",
      ":|insert into i1(d, b, a) values (1.0, 'z', null)",
      ":|insert into i1(b, a) values ('n', 5)",
      ":|insert into i1 default values",
      ":|insert into i1 values (null, 'a', 1, 2, 3), (null, 'b', 4, 5, 6)",
      ":|insert into i1(b, c) values ('m', abs(-1)), ('n', 2)",
      ":|insert into i1 select * from i9",
      ":|insert into i1 select a, b, c, d, e from i9 where a > 1",
      ":|insert into i1(b, c, d, e, a) select b, c, d, e, a from i9",
      ":|insert into i1(c, b) select * from i12",
      ":|insert into i1 select * from i1",
      ":|insert into i1(b) select b || 'x' from i1 where a < 3",
      ":|insert or replace into i1 values (1, 'x', 3, 1.5, null)",
      ":|insert or ignore into i1(b) values ('q')",
      ":|insert or fail into i1(a, b) values (5, 'w')",
      ":|insert or rollback into i1(b) values (null)",
      ":|insert or abort into i1(b, d) values ('x', -1)",
      ":|replace into i1(rowid, b) values (3, 'r')",
      ":|insert into i1(oid, b) values (7, 'o')",
      ":|insert into i1 as t(b) values ('al')",
      ":|insert into i1 values ((select max(a) from i9), 'sub', 1, 1, 1)",
      ":|insert into i2(y, z) values ('a', 1)",
      ":|insert into i2 values (null, 'b', 2)",
      ":|insert into i2 select null, b, c from i1",
      ":|insert or replace into i2(x, y) values (1, 'c')",
      ":|insert into i3 values ('k', 1, 'v')",
      ":|insert or replace into i3 values ('k', 1, 'w')",
      ":|insert into i3(r, p, q) values (1, 'a', 2)",
      ":|insert into i3 select * from i10",
      ":|insert into i4 values (null, null, 1, 2)",
      ":|insert or abort into i4 values (1, 'x', 2, 3)",
      ":|insert into i4(n) values ('d')",
      ":|insert into i5(a, b, e) values (1, 2, 'z')",
      ":|insert into i5 values (1, 2, 'q')",
      ":|insert into i5(c) values (1)",
      ":|insert into i6 values (1, 'a')",
      ":|insert into i6 select a, b from i7",
      ":|insert into i7 values (1, 2, 3)",
      ":|insert or replace into i7 values (1, 2, 3)",
      ":|insert into i8 values (1, 'a')",
      ":|insert or fail into i8 values (1, 'a')",
      ":|insert into i8(v) values ('b')",
      ":|insert into i9 select * from i1",
      ":|insert into i11 values (1, 2)",
      ":|insert into i11 select * from i12",
      ":|insert or ignore into i11 select * from i12",
      ":|insert into i11 select * from i11",
      ":|insert into i13 values (1, 'x')",
      ":|insert or replace into i13(a) values (null)",
      ":|insert into i14 values ('a', 1, 2)",
      ":|insert or ignore into i14(w, x, z) values ('a', 1, 1)",
      ":|insert into i15 default values",
      ":|insert into i15(d) values (1)",
      ":|with w(x) as (select 1) insert into i11 select x, x from w",
      "<:|insert into i1(b) values ('cc')",
      "<:|insert into i11 select * from i12",
      "<:|insert into i1(b) select b from i9",
      ":|insert into iv values (1, 'a')",
      ":|insert into sqlite_master values (1, 2, 3, 4, 5)",
      ":|insert into i1(zz) values (1)",
      ":|insert into i1 values (1, 2)",
      ":|insert into i1(a, b) values (1)",
      ":|insert into nosuch values (1)",
      ":|insert into i1 as t(zz) values (1)",
      ":|insert into i1 select 1, 2",
      ":|insert into i1(b) values ('u') on conflict do nothing",
      ":|insert into i1(b) values ('u') on conflict(b) do nothing",
      ":|insert into i1(a, b) values (1, 'u') on conflict(a) do nothing",
      ":|insert into i1(a, b) values (1, 'u') on conflict(b) do nothing on conflict(a) do nothing",
      ":|insert into i1(a, b) values (1, 'u') on conflict(rowid) do nothing on conflict(b) do nothing",
      ":|insert into i1(a, b) values (1, 'u') on conflict(b) do nothing on conflict(b) do nothing",
      ":|insert into i1(a, b) values (1, 'u') on conflict(b) do nothing on conflict do nothing",
      ":|insert into i1(b) values ('u') on conflict(c) do nothing",
      ":|insert into i1(b) values ('u') on conflict(b) do nothing on conflict(c) do nothing",
      ":|insert into i1(b) values ('u') on conflict(b collate nocase) do nothing",
      ":|insert into i1(b) values ('u') on conflict(b collate binary) do nothing",
      ":|insert into i1(b) values ('u') on conflict(b nulls first) do nothing",
      ":|insert into i1 as t(b) values ('u') on conflict(t.b) do nothing",
      ":|insert into i1 select * from i9 where true on conflict do nothing",
      ":|insert into i7 values (1, 2, 3) on conflict(a, b) where c > 0 do nothing",
      ":|insert into i7 values (1, 2, 3) on conflict(b, a) where c > 0 do nothing",
      ":|insert into i7 values (1, 2, 3) on conflict(a, b) do nothing",
      ":|insert into i7 values (1, 2, 3) on conflict(a, b) where c > 1 do nothing",
      ":|insert into i7 values (1, 2, 3) on conflict(a + b) do nothing",
      ":|insert into i3 values ('k', 1, 'v') on conflict(p, q) do nothing",
      ":|insert into i3 values ('k', 1, 'v') on conflict(r) do nothing",
      ":|insert into i4 values (1, 'x', 2, 3) on conflict(o) do nothing",
      ":|insert into i8 values (1, 'a') on conflict(k) do nothing",
      ":|insert into iv values (1, 'a') on conflict do nothing",
      ":|insert into x1 select * from x2",
      ":|insert into x3 select * from x1",
      ":|insert into x1 select * from x3",
      ":|insert into x1 select * from x4",
      ":|insert into x5 select * from x1",
      ":|insert into x1 select * from x5",
      ":|insert into x6 select * from x7",
      ":|insert into x6 select * from x1",
      ":|insert into x1 select * from x6",
      ":|insert into x6 select * from x32",
      ":|insert into x8 select * from x9",
      ":|insert into x8 select * from x33",
      ":|insert into x1 select * from x8",
      ":|insert into x10 select * from x11",
      ":|insert or abort into x1 select * from x2",
      ":|insert or fail into x1 select * from x2",
      ":|insert into x10 select * from x12",
      ":|insert into x10 select * from x13",
      ":|insert into x10 select * from x14",
      ":|insert into x10 select * from x15",
      ":|insert into x10 select * from x16",
      ":|insert into x16 select * from x10",
      ":|insert into x16 select * from x30",
      ":|insert into x17 select * from x18",
      ":|insert into x17 select * from x34",
      ":|insert into x10 select * from x1",
      ":|insert into x19 select * from x20",
      ":|insert into x19 select * from x31",
      ":|insert into x19 select * from x21",
      ":|insert into x21 select * from x19",
      ":|insert into x22 select * from x1",
      ":|insert into x22 select * from x23",
      ":|insert into x23 select * from x22",
      ":|insert or replace into x22 select * from x23",
      ":|insert into x1 select * from x24",
      ":|insert into x25 select * from x26",
      ":|insert or ignore into x25 select * from x26",
      ":|insert into x25 select * from x1",
      ":|insert into x1 select * from x25",
      ":|insert into x27 select * from x22",
      ":|insert or ignore into x27 select * from x22",
      ":|insert into x1 select * from iv",
      ":|insert into x1 select * from x2, x2 as z",
      ":|insert into x1 select * from (select * from x2)",
      ":|insert into x1 select * from x2 where a > 0",
      ":|insert into x1 select * from x2 order by a",
      ":|insert into x1 select * from x2 group by a",
      ":|insert into x1 select * from x2 limit 1",
      ":|insert into x1 select * from x2 union all select * from x2",
      ":|insert into x1 select distinct * from x2",
      ":|insert into x28 select a from x29",
      ":|insert into x28 select * from x29",
      ":|insert into x1 select x2.* from x2",
      ":|with w as (select 1) insert into x1 select * from x2",
      "<:|insert into x1 select * from x2",
      ":|insert into i11(rowid, a) values (1, 2)",
      ":|insert into x1(a, b) select * from x2",
      ":|insert into i3(rowid, p) values (1, 'a')",
      ":|explain query plan insert into i1 values (1, 'a', 1, 1, 1), (2, 'b', 2, 2, 2)",
      ":|insert into i16 values (1, 'a')",
      ":|insert into i17(a) values (1)",
      ":|insert into i18 values (null)",
      ":|insert into i19(a, b) values (1, 'x')",
      ":|insert into i19 select a, b from i7",
      ":|insert into i20 values (null, 1)",
      ":|insert into i1(b) values ('u') on conflict(c, e) do nothing",
      ":|insert into i21(a, b) values (1, 2)",
      ":|insert into i1(b) select b from i1 where b > 'm'",
      ":|insert into i1(b) values ((select b from i9))",
      ":|insert into i7 values (1, 2, 3) on conflict(a, b) where (c > 0) collate nocase do nothing",
      ":|insert into i1(b) select b from i9 where true on conflict(b) do nothing",
      ":|insert into i7 values (1, 2, 3) on conflict((a + b) collate nocase) do nothing",
      ":|insert into i7 values (1, 2, 3) on conflict((a + b) collate binary) do nothing",
      ":|delete from i11",
      ":|delete from i1",
      ":|delete from i3",
      "<:|delete from i1",
      "<:|delete from i3",
      ":|delete from i1 where a = 1",
      ":|delete from i1 where b = 'x'",
      ":|delete from i1 where c > 1",
      ":|delete from i1 where c = 1 and e = 2",
      ":|delete from i1 where rowid between 1 and 5",
      ":|delete from i11 where a > 1",
      ":|delete from i1 where a in (select a from i9)",
      ":|delete from i1 where a = (select max(a) from i9)",
      ":|delete from i3 where q > 1",
      ":|delete from i3 where p = 'k' and q = 1",
      ":|delete from i3 where r in (select a from i9)",
      ":|delete from i7 where c > 0",
      ":|delete from i7 where a + b = 3",
      ":|delete from i5 where d = 2",
      ":|delete from i2 where x = 1",
      ":|delete from i8 where v = 'a'",
      ":|delete from x25 where b = 'x'",
      ":|delete from x2 where a = 1 or b = 'x'",
      ":|delete from i1 indexed by i1ce where c = 1",
      ":|delete from i1 not indexed where b = 'x'",
      ":|delete from main.i11 where a = 1",
      ":|with w(k) as (select 1) delete from i8 where k in (select k from w)",
      "<:|delete from i1 where c = 3",
      "<:|delete from i3 where r in (select a from i9)",
      "<:|delete from i11 where a > 1",
      ":|delete from iv",
      ":|delete from sqlite_master",
      ":|delete from nosuch",
      ":|delete from i1 where zz = 1",
      ":|delete from i1 indexed by nosuch where c = 1",
      ":|delete from i22 where c > 5",
      ":|delete from i22 where rowid in (select a from i9)",
      ":|update i11 set a = 1",
      ":|update i11 set a = a + 1, b = 'x' where a > 3",
      ":|update i11 set a = 1 where rowid = 5",
      ":|update i11 set rowid = 7 where a = 1",
      ":|update i11 set _rowid_ = rowid + 1",
      ":|update i11 set oid = 3, a = 2",
      ":|update i1 set c = 1",
      ":|update i1 set c = c + 1 where c > 5",
      ":|update i1 set b = 'q' where a = 3",
      ":|update i1 set d = d * 2",
      ":|update i1 set d = 2.0 where a = 1",
      ":|update i1 set a = a + 10",
      ":|update i1 set a = 5 where a = 4",
      ":|update i1 set e = x'01' where c = 2",
      ":|update i1 set b = 'z' where c > 1",
      ":|update i1 set c = 2 where b = 'x'",
      ":|update i1 set c = 1, c = 2 where a = 1",
      ":|update i1 set b = null",
      ":|update i1 set (b, c) = ('p', 4) where a = 2",
      ":|update i1 set (b, c) = (select b, c from i9 where i9.a = i1.a)",
      ":|update i1 set c = (select max(c) from i9)",
      ":|update i1 set c = 1 where a in (select a from i9)",
      ":|update i1 set c = 1 where exists (select 1 from i9 where i9.a = i1.a)",
      ":|update i1 indexed by i1ce set d = 1.0 where c = 1",
      ":|update i1 not indexed set d = 1.0 where b = 'x'",
      ":|update i1 as t set c = t.c + 1 where t.b = 'x'",
      ":|update main.i1 set c = 9",
      ":|update i1 set d = 1.0 where b in ('x', 'y')",
      ":|update i1 set d = 1.0 where c = 1 or b = 'x'",
      ":|update or replace i1 set b = 'x'",
      ":|update or ignore i1 set b = 'x' where c = 1",
      ":|update or fail i1 set b = 'x', d = -1",
      ":|update or rollback i1 set a = 1",
      ":|update or abort i1 set b = 'x'",
      ":|update or ignore i1 set d = 0",
      ":|update or replace i1 set d = 0, b = null",
      ":|update or ignore i1 set a = 3 where b = 'x'",
      ":|update or replace i1 set a = 3 where b = 'x'",
      ":|update i2 set x = x + 1",
      ":|update i2 set y = 'a', z = 3 where x > 2",
      ":|update i4 set m = null",
      ":|update i4 set n = null",
      ":|update i4 set o = 1",
      ":|update i4 set p = 1",
      ":|update i4 set o = 1, p = 2 where rowid = 1",
      ":|update i4 set m = 1 where o = 3",
      ":|update i8 set k = 1 where v = 'a'",
      ":|update i8 set v = 'b'",
      ":|update i8 set k = k + 1, v = 'c'",
      ":|update x22 set a = a + 1",
      ":|update x23 set a = a + 1",
      ":|update x27 set a = 100",
      ":|update i22 set c = 1 where a = 1",
      ":|update i22 set b = 1 where a = 1",
      ":|update i22 set a = 1 where a = 2 and c = 3",
      ":|update i3 set r = 1",
      ":|update i3 set p = 'a'",
      ":|update i3 set q = q + 1 where p = 'k'",
      ":|update i3 set r = 5 where p = 'k' and q = 1",
      ":|update i3 set r = r where r = 2",
      ":|update i3 set p = 'x', q = 1, r = 2 where r = 3",
      ":|update or replace i3 set r = 1",
      ":|update or replace i3 set p = 'a', q = 2",
      ":|update or ignore i3 set p = 'a' where q > 1",
      ":|update x25 set b = 'x'",
      ":|update x25 set b = 'x' where a > 1",
      ":|update x25 set a = 1 where b = 'x'",
      ":|update i3 set rowid = 1",
      ":|update i3 set r = 1 where r in (select a from i9)",
      ":|update i5 set a = 1",
      ":|update i5 set b = 1 where a = 2",
      ":|update i5 set e = 'x' where d = 4",
      ":|update i5 set c = 1",
      ":|update i5 set d = 1",
      ":|update i6 set a = 1, b = 2",
      ":|update i6 set b = 'x' where a = 1",
      ":|update i7 set a = 1",
      ":|update i7 set b = 2 where a = 1",
      ":|update i7 set c = 3",
      ":|update i7 set c = 3 where a + b = 3",
      ":|update i7 set rowid = 2",
      ":|update i7 set a = 1, c = 0 where rowid = 1",
      ":|update or replace i7 set a = 1",
      ":|update i13 set a = 1",
      ":|update i13 set b = 'x'",
      ":|update i14 set x = 1",
      ":|update i14 set z = 1",
      ":|update i14 set w = 'x'",
      ":|update i14 set w = 'y', z = 2 where x = 1",
      ":|update i16 set v = 1",
      ":|update i16 set k = 2",
      ":|update i17 set a = 3",
      ":|update i18 set a = null",
      ":|update i18 set a = 1 where rowid = 2",
      ":|update i19 set a = 3",
      ":|update i19 set b = 'x'",
      ":|update i20 set v = 1",
      ":|update i20 set k = null",
      ":|update i21 set a = 1",
      ":|update i21 set b = 1",
      ":|update x8 set a = 1",
      ":|update x8 set b = 'x'",
      ":|update x15 set b = 'c'",
      ":|update x15 set a = 2",
      ":|update x17 set a = 2",
      ":|update x17 set b = 'x'",
      "<:|update i11 set a = 1",
      "<:|update i1 set c = 1 where a = 1",
      "<:|update i1 set b = 'x' where c = 1",
      "<:|update i3 set r = 5",
      "<:|update i1 set c = i9.c from i9 where i9.a = i1.a",
      ":|update i1 set c = i9.c from i9 where i9.a = i1.a",
      ":|update i1 set c = i9.c, a = i9.a + 1 from i9 where i9.b = i1.b",
      ":|update i11 set a = x.a from i12 as x where x.b = i11.b",
      ":|update i11 set rowid = x.a from i12 as x where x.b = i11.b",
      ":|update i3 set r = i9.c from i9 where i9.b = i3.p",
      ":|update i3 set p = i9.b, q = i9.a from i9 where i9.c = i3.q",
      ":|update i11 set a = x.a, b = y.b from i12 as x, i9 as y where x.b = i11.b and y.a = x.a",
      ":|update i11 set a = x.a from i12 as x join i9 using (b) where i11.b = x.b",
      ":|update i11 set a = s.m from (select b, max(a) as m from i12 group by b) as s where s.b = i11.b",
      ":|update i11 set a = s.a from (select a, b from i12 where a > 1) as s where s.b = i11.b",
      ":|update i11 set a = v.a from iv as v where v.b = i11.b",
      ":|with w(k, n) as (select a, b from i12) update i11 set a = k from w where n = b",
      ":|update i5 set a = i12.a from i12 where i12.b = i5.e",
      ":|update i7 set c = i12.a from i12 where i12.b = i7.b",
      ":|update or replace i1 set b = i9.b from i9 where i9.a = i1.c",
      ":|update or ignore i1 set b = i9.b from i9 where i9.a = i1.c",
      ":|update i11 set a = 1 from i11",
      ":|update i11 as t set a = 1 from i12 as t",
      ":|update i11 as t set a = u.a from i11 as u where u.b = t.b",
      ":|update i11 set a = 1 from i12, i11",
      ":|update i11 set a = s.a from (select a, b from i11) as s where s.b = i11.b",
      ":|update i11 set a = nosuch.a from i12",
      ":|update i11 set zz = 1 from i12",
      ":|update i11 set a = i12.a from i12",
      ":|update i11 set a = x.a from i12 as x left join i9 on i9.a = x.a where x.b = i11.b",
      ":|update i11 set a = x.a from (select a, b from i12 union all select a, b from i9) as x where x.b = i11.b",
      ":|update iv set a = 1",
      ":|update sqlite_master set name = 'x'",
      ":|update nosuch set a = 1",
      ":|update i1 set zz = 1",
      ":|update i1 set c = zz",
      ":|update i1 set c = 1 where zz = 1",
      ":|update i1 indexed by nosuch set c = 1 where c = 1",
      ":|update i1 set (b, c) = (1, 2, 3)",
      ":|update i1 set c = excluded.c",
      ":|insert into i1(a, b) values (1, 'x') on conflict(a) do update set b = excluded.b",
      ":|insert into i1(a, b) values (1, 'x') on conflict(b) do update set c = excluded.c + 1",
      ":|insert into i1(a, b, d) values (1, 'x', 2) on conflict(b) do update set d = excluded.d, c = i1.c + 1 where excluded.a > i1.a",
      ":|insert into i1 values (1, 'x', 3, 1.5, null) on conflict do update set c = 5",
      ":|insert into i1(b, d) values ('x', 1) on conflict(b) do update set a = excluded.a",
      ":|insert into i1(b, d) values ('x', 1) on conflict(b) do update set a = excluded.rowid + 1",
      ":|insert into i1 values (1, 'x', 3, 1.5, null) on conflict(b) do update set c = 1 on conflict(a) do update set c = 2",
      ":|insert into i1 values (1, 'x', 3, 1.5, null) on conflict(a) do nothing on conflict(b) do update set c = 2",
      ":|insert into i1 values (1, 'x', 3, 1.5, null) on conflict(b) do update set c = 1 on conflict do nothing",
      ":|insert into i1 values (1, 'x', 3, 1.5, null) on conflict(b) do nothing on conflict do update set c = 1",
      ":|insert into i3 values ('a', 1, 2) on conflict(p, q) do update set r = excluded.r",
      ":|insert into i3 values ('a', 1, 2) on conflict(r) do update set r = i3.r + 1",
      ":|insert into i3 values ('a', 1, 2) on conflict(r) do update set p = excluded.p where q > 1",
      ":|insert into i3 values ('a', 1, 2) on conflict do update set r = 9",
      ":|insert into i5(a, b, e) values (1, 2, 'x') on conflict do update set e = excluded.d",
      ":|insert into i21(a, b) values (1, 2) on conflict(b) do update set a = excluded.v",
      ":|insert into i7 values (1, 2, 3) on conflict(a, b) where c > 0 do update set c = excluded.c",
      ":|insert into i7 values (1, 2, 3) on conflict(a + b) do update set a = excluded.b, b = excluded.a",
      ":|insert into i1(b, d) select b, d from i9 where true on conflict(b) do update set d = excluded.d",
      ":|insert into i1(b, d) values ('x', 1), ('y', 2) on conflict(b) do update set d = excluded.d + i1.d",
      ":|insert into i2(y, z) values ('a', 1) on conflict(y) do update set z = z + 1",
      ":|insert into i8 values (1, 'a') on conflict(k) do update set v = excluded.v || v",
      ":|insert into i4 values (1, 'a', 2, 3) on conflict(o) do update set p = excluded.p",
      ":|insert into i1(a, b) values (1, 'x') on conflict(b) do update set c = (select max(a) from i9 where i9.b = excluded.b)",
      ":|insert into i1(a, b) values (1, 'x') on conflict(b) do update set zz = 1",
      ":|insert into i1(a, b) values (1, 'x') on conflict(b) do update set c = excluded.zz",
      ":|insert into i1(a, b) values (1, 'x') on conflict(b) do update set c = other.c",
      ":|insert into i1 as t(a, b) values (1, 'x') on conflict(b) do update set c = t.c + excluded.c where t.c is not excluded.c",
      ":|insert into iv values (1, 'x') on conflict do update set a = 1",
      "<:|insert into i1(a, b) values (1, 'x') on conflict(b) do update set c = 1",
      ":|update i23 set a = 'x'",
      ":|update i23 set a = 'x' where b = 3",
      ":|update i23 set b = 1 where a = 'x'",
      ":|update i23 set c = 1 where a = 'x'",
      ":|update i23 set e = 1 where a = 'x'",
      ":|update i23 set e = 1",
      ":|update i23 set e = e + 1 where b = 2 and c > 0",
      ":|update or replace i23 set a = 'y' where b > 2",
      ":|update or replace i23 set e = 2 where b > 2",
      ":|update i23 set a = i12.b from i12 where i12.a = i23.b",
      ":|insert into i23(a, b, c) values ('k', 1, 2) on conflict(a) do update set b = excluded.b, c = excluded.d",
      ":|insert into i23(a, b, e) values ('k', 1, 2) on conflict(a) do update set e = excluded.e",
      ":|update i24 set a = 1",
      ":|update i24 set d = 1",
      ":|update i24 set a = d where b = 4",
      ":|update i24 set d = 1 where b > 4",
      ":|update x10 set b = 'q' where a > 5",
      ":|update or ignore i4 set o = 5 where m = 1",
      ":|update or ignore i4 set m = 5 where o = 1",
      ":|update or replace i4 set n = 'q' where m = 1",
      ":|update or fail i4 set p = 5",
      ":|update i4 set o = 5, p = 6 where n = 'x'",
      ":|update i4 set n = null, m = null",
      ":|update or ignore i8 set k = 5 where v = 'x'",
      ":|update i8 set v = 'y' where v = 'x'",
      ":|update i25 set b = 5 where c = 1 and a = 2",
      ":|update i25 set b = 5 where b = 1",
      ":|update i25 set a = a + 1 where b = 1",
      ":|update i25 set c = 1, b = 2",
      ":|update i25 set b = i12.b from i12 where i12.a = i25.a",
      ":|update i25 set a = i12.b from i12 where i12.a = i25.a",
      ":|insert into i25 values (1, 2, 3) on conflict(a, c) do update set b = excluded.b",
      ":|insert into i25 values (1, 2, 3) on conflict do update set a = excluded.a + i25.c",
      ":|insert or ignore into i26 select b, a, 1 from i9 where true on conflict(u) do update set v = 1",
      ":|insert into i26 values ('a', 1, 2) on conflict(u) do update set v = excluded.v",
      ":|update i27 set v = 1",
      ":|update i27 set k = 1",
      ":|update i27 set w = 1",
      ":|update i27 set w = 1, k = k + 1 where v = 2",
      ":|update i27 set rowid = 5 where w = 3",
      ":|insert into i1 values (1, 'x', 3, 1.5, null) returning *",
      ":|insert into i1(b, d) values ('y', 2) returning a, rowid, b as bb, c + 1, d",
      ":|insert into i1(b) values ('y') returning i1.a, main.i1.b, I1.C",
      "#:|insert into i1(b) values ('y') returning a, b, d * 2",
      "#:|insert into i1(b) values ('y') returning i1.rowid",
      "_:|insert into i1(b) values ('y') returning a, i1.b",
      "-:|insert into i1(b) values ('y') returning 5, 'k', b",
      ":|insert into i1 default values returning *",
      ":|insert into i1(b) values ('p'), ('q') returning a, b",
      ":|insert into i1(b, d) select b, d from i9 returning *",
      ":|insert into i1(b, d) select b, d from i1 returning a",
      ":|insert or replace into i1 values (1, 'x', 3, 1.5, null) returning c",
      ":|insert or ignore into i1 values (1, 'x', 3, 1.5, null) returning c, c, c",
      ":|insert into i1(a, b) values (1, 'x') returning (select max(a) from i1), exists (select 1 from i9), a in (select a from i1)",
      ":|insert into i1(a, b) values (1, 'x') returning (select c from i9 where i9.a = i1.a)",
      ":|insert into i1(a, b) values (1, 'x') returning (select c from i9 where a = 3), 2",
      ":|insert into i1(a, b) values (1, 'x') returning (select x.c from i9 as x where x.b = b)",
      ":|insert into i1(a, b) values (1, 'x') returning case when a > 1 then b else upper(b) end, coalesce(e, a), typeof(d)",
      ":|insert into i2(y) values ('a') returning *",
      ":|insert into i3 values ('a', 1, 2) returning *",
      ":|insert into i3 values ('a', 1, 2) returning r, q",
      ":|insert into i3 values ('a', 1, 2) returning rowid",
      ":|insert into i5(a, b, e) values (1, 2, 'x') returning *",
      ":|insert into i21(a, b) values (1, 2) returning v, b",
      ":|insert into i6 values (1, 'a') returning b || a",
      ":|insert into x1 select * from x2 returning a",
      ":|insert into iv values (1, 'x') returning a",
      ":|insert into i11 values (1, 2) returning i11.*",
      ":|insert into i11 values (1, 2) returning nosuch",
      ":|insert into i11 values (1, 2) returning i12.a",
      ":|insert into i11 values (1, 2) returning new.a",
      ":|insert into i11 values (1, 2) returning count(*)",
      ":|insert into i11 values (1, 2) returning abs(a), -b, a is not null, a between 1 and b",
      ":|insert into i11 values (1, 2) returning *, *, a as z",
      ":|insert into i11 as t values (1, 2) returning t.a",
      ":|insert into i11 as t values (1, 2) returning a, i11.b",
      ":|insert into nosuch values (1) returning *",
      ":|insert into i11 values (1) returning *",
      "<:|insert into i11 values (1, 2) returning a",
      ":|insert into i1(a, b) values (1, 'x') on conflict(b) do update set c = 1 returning *",
      ":|insert into i1(a, b) values (1, 'x') on conflict(b) do update set c = excluded.c + c returning a, c",
      ":|insert into i1(a, b) values (1, 'x') on conflict(b) do update set a = 9 returning excluded.a",
      ":|insert into i1(a, b) values (1, 'x') on conflict(b) do nothing returning a",
      ":|insert into i3 values ('a', 1, 2) on conflict(p, q) do update set r = 1 returning *",
      ":|insert into i3 select b, a, c from i9 where true on conflict(r) do update set q = q + 1 returning q, r",
      ":|update i11 set a = 1 returning *",
      ":|update i11 set a = b where rowid = 3 returning a, b, rowid",
      ":|update i11 set rowid = 7 where a = 1 returning rowid",
      ":|update i1 set c = 2 where b = 'x' returning a, c, d",
      ":|update i1 set c = 2 where c = 1 returning *",
      ":|update i1 set d = d * 2 returning d",
      ":|update i1 set a = a + 1 where a > 3 returning a",
      ":|update or replace i1 set b = 'z' where c > 3 returning b",
      ":|update i3 set r = 1 where p = 'k' returning *",
      ":|update i3 set p = 'm' where q = 4 returning p || q",
      ":|update i5 set a = 1 returning c, d",
      ":|update i11 set a = x.a from i12 as x where x.b = i11.b returning i11.a, b",
      ":|update i11 set a = x.a from i12 as x where x.b = i11.b returning x.a",
      ":|update i11 set a = x.a from i12 as x where x.b = i11.b returning *",
      ":|update i11 as t set a = 1 returning t.a",
      ":|update i11 set a = 1 returning old.a",
      ":|update i11 set a = 1 where b = 2 returning (select count(*) from i11), (select b from i12 where i12.a = i11.a)",
      ":|update iv set a = 1 returning a",
      "<:|update i11 set a = 1 returning a",
      ":|update i11 set zz = 1 returning a",
      ":|delete from i11 returning *",
      ":|delete from i11 where a = 1 returning a + b",
      ":|delete from i11 where rowid = 4 returning rowid, b",
      ":|delete from i1 where a = 3 returning b, d",
      ":|delete from i1 where b = 'x' returning *",
      ":|delete from i1 where c > 5 returning a",
      ":|delete from i3 returning *",
      ":|delete from i3 where p = 'a' and q = 1 returning r",
      ":|delete from i3 where r = 5 returning p, q",
      ":|delete from i5 where c = 3 returning d, c, e",
      ":|delete from i24 where a = 3 returning *",
      ":|delete from i11 where a in (select a from i12) returning a",
      ":|delete from i11 returning i11.*",
      ":|delete from i11 returning old.a",
      ":|delete from i11 returning exists (select 1 from i11 as y where y.a > i11.a)",
      ":|delete from iv returning a",
      "<:|delete from i11 returning a",
      ":|with w as (select 1 as k) insert into i11 select k, k from w returning a",
      ":|with w as (select 1 as k) delete from i11 where a in (select k from w) returning (select k from w)",
      ":|update i9 set b = 'n' where a = 3 returning b",
      ":|update i9 set c = c + 1, b = b || c where rowid = 3 returning *",
      0
    }
  },
  /* Triggers (E18 s1): of tables and views, each time and event, with every kind of step; TEMP triggers */
  { "CREATE TABLE log(id INTEGER PRIMARY KEY, op TEXT, a, b); "
    "CREATE TABLE cnt(n INT); "
    "CREATE TABLE a1(a, b, c); "
    "CREATE TABLE a2(id INTEGER PRIMARY KEY, x TEXT UNIQUE, y INT, z REAL); "
    "CREATE INDEX a2y ON a2(y); "
    "CREATE TABLE a3(p TEXT, q INT, r, s, PRIMARY KEY(p, q)) WITHOUT ROWID; "
    "CREATE INDEX a3r ON a3(r); "
    "CREATE TABLE a4(a INT, v AS (a+1), b INT, w AS (a*b) STORED, c TEXT); "
    "CREATE TABLE a5(a, b, c); "
    "CREATE TABLE a6(a INT, b INT); "
    "CREATE TABLE a7(a INT, b INT); "
    "CREATE TABLE a8(c0, c1, c2, c3, c4, c5, c6, c7, c8, c9, c10, c11, c12, c13, c14, c15, c16, c17, c18, c19, c20, c21, c22, c23, c24, c25, c26, c27, c28, c29, c30, c31, c32, c33, c34, c35, c36, c37, c38, c39); "
    "CREATE TABLE a9(a INTEGER PRIMARY KEY AUTOINCREMENT, b); "
    "CREATE TABLE b1(a UNIQUE, b UNIQUE ON CONFLICT REPLACE, c); "
    "CREATE TABLE b2(a, b); "
    "CREATE TABLE b3(a, b); "
    "CREATE TABLE b4(a, b); "
    "CREATE TABLE b5(k INTEGER PRIMARY KEY, n INT, UNIQUE(n)); "
    "CREATE TABLE b6(a, b); "
    "CREATE TABLE b7(a INTEGER PRIMARY KEY, b, c AS (a||b)); "
    "CREATE TABLE b8(a, b); "
    "CREATE TABLE b9(a, b); "
    "CREATE TABLE bad(a, b); "
    "CREATE TABLE bad2(a, b); "
    "CREATE TABLE bad3(a, b); "
    "CREATE TABLE bad4(a, b); "
    "CREATE TABLE bad5(a, b); "
    "CREATE TABLE plain(a, b); "
    "CREATE TABLE dup(a, b); "
    "CREATE TABLE bad6(a, b); "
    "CREATE VIEW dupv AS SELECT a, b FROM dup; "
    "CREATE VIEW v1 AS SELECT a, b FROM b2; "
    "CREATE VIEW v2(k, l, m) AS SELECT a2.id, a2.x, b2.b FROM a2, b2 WHERE a2.y=b2.a; "
    "CREATE VIEW v3 AS SELECT a, count(*) AS n FROM b3 GROUP BY a; "
    "CREATE VIEW v4 AS SELECT a, b FROM b4; "
    "CREATE VIEW v5 AS SELECT a, b FROM v1 WHERE a>1; "
    "CREATE TRIGGER a1i AFTER INSERT ON a1 BEGIN INSERT INTO log(op, a, b) VALUES('ins', new.a, new.b); END; "
    "CREATE TRIGGER a1d AFTER DELETE ON a1 BEGIN INSERT INTO log(op, a, b) VALUES('del', old.a, old.b); UPDATE cnt SET n=n-1; END; "
    "CREATE TRIGGER a1u AFTER UPDATE ON a1 BEGIN INSERT INTO log(op, a, b) SELECT 'upd', old.a, new.a WHERE old.a<>new.a; END; "
    "CREATE TRIGGER a2bi BEFORE INSERT ON a2 WHEN new.y>10 BEGIN SELECT RAISE(ABORT, 'too big'); END; "
    "CREATE TRIGGER a2bu BEFORE UPDATE ON a2 WHEN new.y<>old.y BEGIN DELETE FROM log WHERE a=old.id AND b=new.y; SELECT RAISE(IGNORE) WHERE new.z IS NULL; END; "
    "CREATE TRIGGER a2bd BEFORE DELETE ON a2 BEGIN SELECT CASE WHEN old.y=1 THEN RAISE(ROLLBACK, 'no') WHEN old.y=2 THEN RAISE(FAIL, 'nope') END; UPDATE cnt SET n=old.id WHERE n IN (SELECT y FROM a2 WHERE id=old.id); END; "
    "CREATE TRIGGER a2ai AFTER INSERT ON a2 BEGIN UPDATE cnt SET n=n+1; INSERT INTO a1 VALUES(new.id, new.x, new.rowid); END; "
    "CREATE TRIGGER a3bi BEFORE INSERT ON a3 BEGIN DELETE FROM a3 WHERE p=new.p AND q=new.q-1; END; "
    "CREATE TRIGGER a3bu BEFORE UPDATE OF r ON a3 BEGIN UPDATE a3 SET s=old.s WHERE p=old.p; END; "
    "CREATE TRIGGER a3ad AFTER DELETE ON a3 BEGIN INSERT OR IGNORE INTO a3(p, q) VALUES(old.p, old.q+1); END; "
    "CREATE TRIGGER a4bi BEFORE INSERT ON a4 BEGIN INSERT INTO log(a, b) VALUES(new.v, new.w); END; "
    "CREATE TRIGGER a4ai AFTER INSERT ON a4 WHEN new.w>new.v BEGIN INSERT INTO log(a, b) VALUES(new.v, new.c); END; "
    "CREATE TRIGGER a4bu BEFORE UPDATE ON a4 BEGIN INSERT INTO log(a, b) VALUES(old.w, new.w); END; "
    "CREATE TRIGGER a4ad AFTER DELETE ON a4 BEGIN INSERT INTO log(a, b) VALUES(old.w, old.v); END; "
    "CREATE TRIGGER a5u1 AFTER UPDATE OF a ON a5 BEGIN UPDATE cnt SET n=1; END; "
    "CREATE TRIGGER a5u2 AFTER UPDATE OF b, c ON a5 BEGIN UPDATE cnt SET n=2 WHERE n=old.c; END; "
    "CREATE TRIGGER a5u3 BEFORE UPDATE OF c ON a5 BEGIN UPDATE cnt SET n=3 WHERE n=new.b; END; "
    "CREATE TRIGGER a6i AFTER INSERT ON a6 WHEN new.a>0 BEGIN INSERT INTO a6 VALUES(new.a-1, new.b); END; "
    "CREATE TRIGGER a7i AFTER INSERT ON a7 BEGIN INSERT INTO a6 VALUES(new.a, 1); UPDATE a7 SET b=b+1 WHERE a=new.a; END; "
    "CREATE TRIGGER a7u AFTER UPDATE ON a7 BEGIN INSERT INTO a7 SELECT old.a, new.b LIMIT 1; DELETE FROM a6 WHERE a=old.a; END; "
    "CREATE TRIGGER a8u AFTER UPDATE ON a8 BEGIN INSERT INTO log(a, b) VALUES(old.c3, new.c5); END; "
    "CREATE TRIGGER a8u2 BEFORE UPDATE OF c1 ON a8 BEGIN INSERT INTO log(a, b) VALUES(old.c35, new.c36); END; "
    "CREATE TRIGGER a8d BEFORE DELETE ON a8 BEGIN INSERT INTO log(a, b) VALUES(old.c31, old.c0); END; "
    "CREATE TRIGGER a9i AFTER INSERT ON a9 BEGIN INSERT INTO a9(b) SELECT new.a WHERE new.a<3; END; "
    "CREATE TRIGGER b1d AFTER DELETE ON b1 BEGIN INSERT INTO log(a) VALUES(old.c); END; "
    "CREATE TRIGGER b1u AFTER UPDATE ON b1 BEGIN INSERT INTO log(b) VALUES(new.c); END; "
    "CREATE TRIGGER b2i AFTER INSERT ON b2 BEGIN INSERT INTO b5(k, n) VALUES(new.a, new.b) ON CONFLICT(k) DO UPDATE SET n=excluded.n+n WHERE n<100 ON CONFLICT(n) DO NOTHING; END; "
    "CREATE TRIGGER b2u AFTER UPDATE ON b2 BEGIN UPDATE b5 SET n=new.b FROM b6 WHERE b6.a=b5.k AND b6.b=old.b; END; "
    "CREATE TRIGGER b2d AFTER DELETE ON b2 BEGIN UPDATE b5 SET n=x.b FROM b6 AS x, b3 AS y WHERE x.a=b5.k AND y.b=x.b AND y.a=old.a; END; "
    "CREATE TRIGGER b3i AFTER INSERT ON b3 BEGIN INSERT OR REPLACE INTO b1 VALUES(new.a, new.b, 1); UPDATE OR FAIL b1 SET a=new.b WHERE b=new.a; END; "
    "CREATE TRIGGER b3d BEFORE DELETE ON b3 WHEN (SELECT count(*) FROM b1 WHERE a=old.a)>0 BEGIN SELECT a FROM (SELECT a FROM b1 WHERE b=old.b); END; "
    "CREATE TRIGGER b4i AFTER INSERT ON b4 BEGIN DELETE FROM b4 WHERE a IN (SELECT a FROM b4 WHERE b=new.b ORDER BY a LIMIT 2) AND rowid<>new.rowid; END; "
    "CREATE TRIGGER b6i AFTER INSERT ON b6 BEGIN INSERT INTO v1 VALUES(new.a, new.b); DELETE FROM v1 WHERE a=new.b; UPDATE v1 SET b=1 WHERE a=new.a; END; "
    "CREATE TRIGGER b7bi BEFORE INSERT ON b7 BEGIN SELECT new.a, new.c, new.rowid; END; "
    "CREATE TRIGGER b7bu BEFORE UPDATE ON b7 BEGIN SELECT new.a, old.c, new.rowid, old._rowid_; END; "
    "CREATE TRIGGER b8i INSERT ON b8 BEGIN INSERT INTO plain SELECT * FROM b8; INSERT INTO plain VALUES(1, 2), (3, new.a); END; "
    "CREATE TRIGGER b8d AFTER DELETE ON b8 WHEN old.a IS NOT NULL AND EXISTS(SELECT 1 FROM plain WHERE a=old.b) BEGIN DELETE FROM plain; SELECT sum(a)  FROM plain; END; "
    "CREATE TRIGGER b9i AFTER INSERT ON b9 BEGIN SELECT a, b FROM plain UNION SELECT new.a, new.b ORDER BY 1; SELECT DISTINCT a FROM plain GROUP BY a HAVING count(*)>new.a; END; "
    "CREATE TRIGGER bad1 AFTER INSERT ON bad BEGIN INSERT INTO nosuch VALUES(1); END; "
    "CREATE TRIGGER bad2 AFTER DELETE ON bad BEGIN UPDATE plain SET zz=1; INSERT INTO nosuch VALUES(2); END; "
    "CREATE TRIGGER bad3 AFTER UPDATE ON bad BEGIN SELECT new.nosuch; END; "
    "CREATE TRIGGER bad2i AFTER INSERT ON bad2 WHEN new.q=1 BEGIN SELECT 1; END; "
    "CREATE TRIGGER bad2d AFTER DELETE ON bad2 BEGIN SELECT new.a; END; "
    "CREATE TRIGGER bad3i AFTER INSERT ON bad3 BEGIN INSERT INTO plain(a) VALUES(1, 2); SELECT 1; END; "
    "CREATE TRIGGER bad3u BEFORE UPDATE ON bad3 BEGIN INSERT INTO v3 VALUES(1); END; "
    "CREATE TRIGGER bad3d BEFORE DELETE ON bad3 BEGIN DELETE FROM bad2; END; "
    "CREATE TRIGGER bad4i BEFORE INSERT ON bad4 BEGIN INSERT INTO v4 VALUES(1, 2); END; "
    "CREATE TRIGGER bad5i BEFORE INSERT ON bad5 WHEN old.a BEGIN SELECT 1; END; "
    "CREATE TRIGGER bad6i AFTER INSERT ON bad6 BEGIN SELECT 1; END; "
    "CREATE TRIGGER bad6j AFTER INSERT ON bad6 BEGIN SELECT nosuch1; END; "
    "CREATE TRIGGER bad6k AFTER INSERT ON bad6 BEGIN SELECT nosuch2; END; "
    "CREATE TRIGGER dvd INSTEAD OF DELETE ON dupv BEGIN DELETE FROM dup WHERE a=old.a; END; "
    "CREATE TRIGGER v1i INSTEAD OF INSERT ON v1 BEGIN INSERT INTO b2 VALUES(new.a, new.b); END; "
    "CREATE TRIGGER v1u INSTEAD OF UPDATE ON v1 BEGIN UPDATE b2 SET a=new.a, b=new.b WHERE a=old.a AND b=old.b; END; "
    "CREATE TRIGGER v1d INSTEAD OF DELETE ON v1 BEGIN DELETE FROM b2 WHERE a=old.a; END; "
    "CREATE TRIGGER v2i INSTEAD OF INSERT ON v2 WHEN new.k IS NOT NULL BEGIN INSERT INTO a2(id, x) VALUES(new.k, new.l); INSERT INTO b2 VALUES(new.m, 1); END; "
    "CREATE TRIGGER v2u INSTEAD OF UPDATE OF l ON v2 BEGIN UPDATE a2 SET x=new.l WHERE id=old.k; END; "
    "CREATE TRIGGER v3d INSTEAD OF DELETE ON v3 WHEN old.n>1 BEGIN DELETE FROM b3 WHERE a=old.a; END; "
    "CREATE TRIGGER v3u INSTEAD OF UPDATE ON v3 BEGIN SELECT old.n, new.n, new.rowid; END; "
    "CREATE TRIGGER v5i INSTEAD OF INSERT ON v5 BEGIN INSERT INTO v1 SELECT new.a, new.b; END; "
    "CREATE TRIGGER v5d INSTEAD OF DELETE ON v5 BEGIN DELETE FROM v1 WHERE a=old.a AND b=old.b; END; "
    "CREATE TRIGGER \"odd \"\"name\" AFTER INSERT ON b5 BEGIN SELECT 'x "
    "y'; END; ",
    {
      ":|insert into a1 values (1, 2, 3)",
      ":|insert into a1(a) values (1)",
      ":|insert into a1 select * from a5",
      ":|insert into a1 select a, b, 1 from plain where a > 1",
      ":|insert into a1 values (1, 2, 3), (4, 5, 6)",
      ":|insert into a1 default values",
      ":|insert or replace into a1 values (1, 2, 3)",
      ":|insert or ignore into a1 values (1, 2, 3)",
      ":|insert or fail into a1 values (1, 2, 3)",
      ":|insert or abort into a1 values (1, 2, 3)",
      ":|insert or rollback into a1 values (1, 2, 3)",
      ":|delete from a1",
      ":|delete from a1 where a = 1",
      ":|delete from a1 where rowid = 1",
      ":|update a1 set a = 1",
      ":|update a1 set b = 2 where a = 3",
      ":|update a1 set a = b, c = a where rowid = 5",
      ":|update or replace a1 set a = 1",
      ":|update or ignore a1 set a = 1",
      ":|insert into a2 values (1, 'x', 3, 1.5)",
      ":|insert into a2 values (null, 'x', 3, 1.5)",
      ":|insert into a2(x, y) values ('x', 3)",
      ":|insert into a2(x, id) values ('x', 3)",
      ":|insert into a2 select * from a2",
      ":|insert into a2(y, id) select a, b from plain",
      ":|insert into a2 values ('abc', 'x', 3, 1.5)",
      ":|insert or replace into a2 values (1, 'x', 3, 1.5)",
      ":|insert or ignore into a2(x) values (1)",
      ":|insert into a2 values (1, 'x', 3, 1.5) on conflict(x) do update set y = excluded.y + 1",
      ":|insert into a2 values (1, 'x', 3, 1.5) on conflict do nothing",
      ":|insert into a2(id, y) values (1, 3) on conflict(id) do update set x = 'q' where y > 2",
      ":|update a2 set y = y + 1",
      ":|update a2 set y = 4 where id = 2",
      ":|update a2 set x = 'k' where y = 2",
      ":|update a2 set id = id + 1 where y = 2",
      ":|update a2 set id = 7, y = 1, z = 2, x = 'a' where id = 7",
      ":|update or replace a2 set x = 'k'",
      ":|update a2 set z = 5 from plain where plain.a = a2.id",
      ":|update a2 set y = plain.b from plain, cnt where plain.a = a2.id and cnt.n = 1",
      ":|delete from a2",
      ":|delete from a2 where id = 1",
      ":|delete from a2 where y > 1",
      ":|delete from a2 where x = 'a' and exists (select 1 from a1 where a1.a = a2.y)",
      ":|insert into a3 values ('a', 1, 2, 3)",
      ":|insert into a3 select * from a3",
      ":|insert or replace into a3 values ('a', 1, 2, 3)",
      ":|insert into a3(q, p) values (1, 'x')",
      ":|update a3 set r = 1",
      ":|update a3 set r = 1 where p = 'a' and q = 2",
      ":|update a3 set s = 1",
      ":|update a3 set q = q + 1, r = 2 where p = 'a'",
      ":|update a3 set r = plain.a from plain where plain.b = a3.p",
      ":|delete from a3",
      ":|delete from a3 where p = 'a' and q = 1",
      ":|delete from a3 where r = 1",
      ":|insert into a4(a, b, c) values (1, 2, 'x')",
      ":|insert into a4 values (1, 2, 'x')",
      ":|insert into a4(a, b) select a, b from plain",
      ":|update a4 set a = 1",
      ":|update a4 set c = 'x' where b = 1",
      ":|update a4 set b = a + v where w > 1",
      ":|delete from a4",
      ":|delete from a4 where v = 1",
      ":|update a5 set a = 1",
      ":|update a5 set b = 1",
      ":|update a5 set c = 1",
      ":|update a5 set a = 1, b = 2",
      ":|update a5 set A = 1, C = 2 where b = 3",
      ":|update a5 set c = c + 1 where rowid = 1",
      ":|update a5 set rowid = 7",
      ":|delete from a5",
      ":|insert into a5 values (1, 2, 3)",
      ":|insert into a6 values (3, 1)",
      ":|insert or ignore into a6 values (3, 1)",
      ":|insert into a7 values (3, 1)",
      ":|update a7 set a = 2",
      ":|delete from a7",
      ":|update a8 set c0 = 1",
      ":|update a8 set c1 = 1",
      ":|update a8 set c1 = 2, c37 = 4 where c36 = 1",
      ":|update a8 set c39 = c38",
      ":|delete from a8",
      ":|delete from a8 where c39 = 2",
      ":|insert into a9(b) values (1)",
      ":|insert into a9 values (1, 2)",
      ":|insert into a9 select a, b from plain",
      ":|insert into b1 values (1, 2, 3)",
      ":|insert or replace into b1 values (1, 2, 3)",
      ":|insert or ignore into b1 values (1, 2, 3)",
      ":|insert into b1 values (1, 2, 3) on conflict(a) do update set c = 4",
      ":|insert into b1 values (1, 2, 3) on conflict(a) do nothing",
      ":|update b1 set a = 1",
      ":|update b1 set b = 1",
      ":|update or replace b1 set a = 1 where c = 2",
      ":|delete from b1 where a = 1",
      ":|insert into b2 values (1, 2)",
      ":|insert or replace into b2 values (1, 2)",
      ":|insert or ignore into b2 values (1, 2)",
      ":|update b2 set b = 1",
      ":|update or fail b2 set b = 1 where a = 2",
      ":|delete from b2",
      ":|delete from b2 where a = 1",
      ":|insert into b3 values (1, 2)",
      ":|insert or rollback into b3 values (1, 2)",
      ":|insert or ignore into b3 select a, b from plain",
      ":|delete from b3",
      ":|delete from b3 where b = 1",
      ":|insert into b4 values (1, 2)",
      ":|insert into b6 values (1, 2)",
      ":|insert into b7 values (1, 2)",
      ":|insert into b7(b) values (2)",
      ":|insert into b7(b) select a from plain",
      ":|update b7 set b = 3",
      ":|update b7 set a = 3",
      ":|update b7 set a = a + 1, b = c",
      ":|insert into b8 values (1, 2)",
      ":|delete from b8",
      ":|delete from b8 where a = 1 or b = 2",
      ":|insert into b9 values (1, 2)",
      ":|insert into b5 values (1, 2)",
      ":|insert into b5 values (1, 2) on conflict(n) do update set k = k + 1",
      ":|insert into v1 values (1, 2)",
      ":|insert into v1(b) values (2)",
      ":|insert into v1(b, a) values (2, 1)",
      ":|insert into v1 select a, b from plain",
      ":|insert into v1 select * from v1",
      ":|insert into v1 default values",
      ":|insert into v1 values (1, 2), (3, 4)",
      ":|insert or replace into v1 values (1, 2)",
      ":|insert into v1 values (1, 2) on conflict do nothing",
      ":|insert into v1 values (1)",
      ":|insert into v1(q) values (1)",
      ":|insert into v1(rowid) values (1)",
      ":|update v1 set a = 1",
      ":|update v1 set b = b + 1 where a = 2",
      ":|update v1 set a = b, b = a where a in (select a from plain)",
      ":|update or ignore v1 set a = 1",
      ":|update v1 set a = plain.b from plain where plain.a = v1.a",
      ":|update v1 set b = plain.b, a = 1 from plain, cnt where plain.a = v1.a and cnt.n = v1.b",
      ":|update v1 set q = 1",
      ":|update v1 set rowid = 1",
      ":|delete from v1",
      ":|delete from v1 where a = 1",
      ":|delete from v1 where a in (select a from plain) or b > 3",
      ":|delete from v1 where q = 1",
      ":|insert into v2 values (1, 'a', 3)",
      ":|insert into v2(m, k) values (1, 2)",
      ":|update v2 set l = 'x' where k = 1",
      ":|update v2 set m = 'x' where k = 1",
      ":|update v2 set l = plain.a from plain where plain.b = k",
      ":|delete from v2",
      ":|delete from v3",
      ":|delete from v3 where a = 1",
      ":|update v3 set n = 2",
      ":|update v3 set n = n + 1, a = a where n > 1",
      ":|insert into v3 values (1, 2)",
      ":|insert into v4 values (1, 2)",
      ":|delete from v4",
      ":|update v4 set a = 1",
      ":|insert into v5 values (1, 2)",
      ":|delete from v5 where b = 2",
      ":|update v5 set b = 1",
      ":|insert into bad values (1, 2)",
      ":|delete from bad",
      ":|update bad set a = 1",
      ":|insert into bad2 values (1, 2)",
      ":|delete from bad2",
      ":|insert into bad3 values (1, 2)",
      ":|update bad3 set a = 1",
      ":|delete from bad3",
      ":|insert into bad4 values (1, 2)",
      ":|insert into bad5 values (1, 2)",
      ":|insert into a1 values (1, 2)",
      ":|insert into a1(a, zz) values (1, 2)",
      ":|delete from a1 where zz = 1",
      ":|insert into a1 values (1, 2, 3) returning *",
      ":|insert into a2 values (1, 'x', 3, 1.5) returning id, x",
      ":|insert into a2 values (1, 'x', 3, 1.5) on conflict(x) do update set y = 1 returning *",
      ":|insert or replace into b1 values (1, 2, 3) returning a",
      ":|update a2 set y = 1 returning y, z",
      ":|update a5 set b = 1 where a = 2 returning *",
      ":|update a3 set r = 1 returning p",
      ":|delete from a2 where id = 1 returning *",
      ":|delete from a1 returning a",
      ":|insert into a7 values (1, 2) returning b",
      ":|insert into v1 values (1, 2) returning *",
      ":|insert into v1 values (1, 2) returning a, rowid",
      ":|update v1 set a = 1 returning a, b",
      ":|update v1 set a = 1 from plain where plain.a = v1.b returning v1.a",
      ":|delete from v1 returning b",
      ":|insert into v4 values (1, 2) returning *",
      ":|insert into plain values (1, 2) returning *",
      ":|insert into bad values (1, 2) returning *",
      "@:|insert into a1 values (1, 2, 3)",
      "@:|insert into a2 values (1, 'x', 3, 1.5)",
      "@:|insert into a2 values (1, 'x', 3, 1.5) returning *",
      "@:|insert or replace into b1 values (1, 2, 3)",
      "@:|update a2 set y = 1",
      "@:|delete from a2 where id = 1",
      "@:|delete from a1",
      "@:|insert into v1 values (1, 2)",
      "@:|delete from v1",
      "@:|insert into bad values (1, 2)",
      "@:|insert into plain values (1, 2)",
      "@:|insert into b5 values (1, 2)",
      "@:|delete from b5 where k = 1",
      "/:|insert into a6 values (3, 1)",
      "/:|insert into a7 values (3, 1)",
      "/:|insert into a9(b) values (1)",
      "/:|insert or replace into b1 values (1, 2, 3)",
      "/:|insert into b1 values (1, 2, 3)",
      "/:|update or replace b1 set a = 1",
      "/:|update b1 set b = 1 where a = 2",
      "/:|insert or replace into a2 values (1, 'x', 3, 1.5)",
      "/:|insert or replace into a3 values ('a', 1, 2, 3)",
      "/:|update or replace a3 set q = 1",
      "/:|insert or replace into b5 values (1, 2)",
      "/:|insert into b3 values (1, 2)",
      "<:|insert into a1 values (1, 2, 3)",
      "<:|insert into a1 select * from a5",
      "<:|update a2 set y = 1",
      "<:|delete from a2",
      "<:|delete from v1",
      "<:|insert into v1 values (1, 2)",
      "<:|update v1 set a = 1",
      "<:|insert into b5 values (1, 2)",
      "<:|insert into a1 values (1, 2, 3) returning a",
      ":|insert into plain values (1, 2)",
      ":|insert into plain values (1, 2) returning a",
      ":|update plain set a = 1",
      ":|update plain set b = 1",
      ":|delete from plain",
      ":|delete from plain where a = 1",
      ":|insert into b5 values (1, 2)",
      ":|insert into b5 select a, b from plain",
      ":|delete from b5",
      ":|update b5 set n = 2",
      ":|insert into tt values (1, 2)",
      ":|insert into tt select a, b from plain",
      ":|update tt set y = 1 where x = 2",
      ":|update tt set y = plain.b from plain where plain.a = tt.x",
      ":|delete from tt",
      ":|delete from tt where x = 1",
      ":|insert into plain select * from tt",
      ":|insert into tv values (1, 2)",
      ":|delete from tv",
      ":|insert into cnt values (1)",
      ":|delete from dup where a = 1",
      ":|delete from main.dup where a = 1",
      ":|delete from main.dup",
      ":|delete from main.dupv",
      ":|delete from dupv",
      ":|insert into bad6 values (1, 2)",
      ":|insert into v4 values (1, 2)",
      ":|update v4 set b = 1",
      ":|delete from v4",
      ":|insert into v1 values (1, 2)",
      "@:|insert into plain values (1, 2)",
      "@:|insert into b5 values (1, 2)",
      "@:|insert into v4 values (1, 2)",
      "@:|insert into v1 values (1, 2)",
      "@:|insert into tt values (1, 2)",
      "@:|delete from tt",
      "@:|insert into plain values (1, 2) returning b",
      "/:|insert into plain values (1, 2)",
      "/:|delete from tt",
      ",:|insert into a1 values (1, 2, 3)",
      ",:|update a1 set a = 1 where b = 2",
      ",:|delete from a1 where a = 1",
      ",:|insert into a2 values (1, 'x', 3, 1.5)",
      ",:|insert into b2 values (1, 2)",
      ",:|update b2 set b = 1",
      ",:|insert into b6 values (1, 2)",
      ",:|insert into v1 values (1, 2)",
      ",:|insert into v1 select a, b from plain",
      ",:|update v1 set a = 1 where b = 2",
      ",:|update v1 set a = plain.b from plain where plain.a = v1.a",
      ",:|delete from v1 where a = 1",
      ",:|delete from v5 where b = 2",
      ",:|insert into v5 values (1, 2)",
      ",:|delete from v3",
      ",:|delete from v1 where q = 1",
      ",:|insert into plain values (1, 2)",
      ",:|insert into a1 values (1, 2, 3) returning a, b",
      ",:|delete from v1 returning b",
      0
    },
    "CREATE TEMP TABLE tt(x INTEGER PRIMARY KEY, y UNIQUE); "
    "CREATE TEMP VIEW tv AS SELECT a, b FROM main.plain; "
    "CREATE TEMP TRIGGER pi AFTER INSERT ON plain BEGIN INSERT INTO tt VALUES(new.a, new.b); INSERT INTO log(a) VALUES(new.b); END; "
    "CREATE TEMP TRIGGER pu BEFORE UPDATE OF a ON main.plain BEGIN UPDATE tt SET y=new.a WHERE x=old.a; END; "
    "CREATE TEMP TABLE dup(a, b); "
    "CREATE TEMP VIEW dupv AS SELECT 1 AS a, 2 AS b; "
    "CREATE TEMP TRIGGER pd AFTER DELETE ON main.dup BEGIN DELETE FROM cnt WHERE n=old.a; END; "
    "CREATE TEMP TRIGGER t5i BEFORE INSERT ON b5 BEGIN INSERT INTO tt SELECT a, b FROM plain WHERE a=new.k; UPDATE tt SET y=c.n FROM main.cnt AS c, plain WHERE tt.x=c.n; END; "
    "CREATE TRIGGER tti AFTER INSERT ON tt BEGIN INSERT INTO log(a, b) VALUES(new.x, new.y); END; "
    "CREATE TRIGGER temp.ttd BEFORE DELETE ON tt WHEN old.x IS NOT NULL BEGIN DELETE FROM tt WHERE y=old.x; END; "
    "CREATE TEMP TRIGGER tvi INSTEAD OF INSERT ON tv BEGIN INSERT INTO plain VALUES(new.a, new.b); END; "
    "CREATE TEMP TRIGGER v4i INSTEAD OF INSERT ON v4 BEGIN INSERT INTO b4 VALUES(new.a, new.b); END; "
  },
  /* Foreign keys (E18 s2): each kind of key, action and statement, with the flags that change them, and DROP TABLE */
  { "CREATE TABLE p1(id INTEGER PRIMARY KEY, x, y); "
    "CREATE TABLE c1(a, b REFERENCES p1, c REFERENCES p1(id) ON DELETE CASCADE ON UPDATE CASCADE); "
    "CREATE TABLE p2(k TEXT PRIMARY KEY, v UNIQUE, w COLLATE nocase UNIQUE); "
    "CREATE TABLE c2(a INTEGER PRIMARY KEY, k REFERENCES p2 ON DELETE SET NULL ON UPDATE SET NULL, v INT DEFAULT 7 REFERENCES p2(v) ON DELETE SET DEFAULT ON UPDATE SET DEFAULT, w REFERENCES p2(w) ON DELETE RESTRICT ON UPDATE RESTRICT); "
    "CREATE TABLE p3(a, b, c, d, PRIMARY KEY(a, b), UNIQUE(c, d)); "
    "CREATE TABLE c3(x, y, z, t, FOREIGN KEY(x, y) REFERENCES p3 ON DELETE CASCADE ON UPDATE CASCADE, FOREIGN KEY(z, t) REFERENCES p3(d, c) ON UPDATE SET DEFAULT ON DELETE SET DEFAULT DEFERRABLE INITIALLY DEFERRED); "
    "CREATE TABLE p4(k, j, v, PRIMARY KEY(k, j)) WITHOUT ROWID; "
    "CREATE TABLE c4(k, j, n, PRIMARY KEY(n), FOREIGN KEY(j, k) REFERENCES p4(j, k) ON DELETE CASCADE ON UPDATE CASCADE) WITHOUT ROWID; "
    "CREATE TABLE s1(id INTEGER PRIMARY KEY, up REFERENCES s1 ON DELETE CASCADE ON UPDATE CASCADE, n); "
    "CREATE TABLE s2(k TEXT UNIQUE, up TEXT REFERENCES s2(k) ON DELETE SET NULL); "
    "CREATE TABLE s3(id INTEGER PRIMARY KEY, b, c, d, UNIQUE(b, id), FOREIGN KEY(c, d) REFERENCES s3(b, id)); "
    "CREATE TABLE s4(a, b, c, d, PRIMARY KEY(a, b), FOREIGN KEY(c, d) REFERENCES s4 ON UPDATE CASCADE) WITHOUT ROWID; "
    "CREATE TABLE s5(a INTEGER PRIMARY KEY REFERENCES s5(a), b); "
    "CREATE TABLE d1(a PRIMARY KEY, b); "
    "CREATE TABLE d2(a REFERENCES d1 DEFERRABLE INITIALLY DEFERRED, b); "
    "CREATE TABLE d3(a INTEGER PRIMARY KEY REFERENCES p1(id) DEFERRABLE INITIALLY DEFERRED, b REFERENCES d1); "
    "CREATE TABLE g1(a, v AS (a+1) VIRTUAL, k INT UNIQUE, s AS (a*2) STORED, u UNIQUE); "
    "CREATE TABLE g2(a, v AS (a+1) VIRTUAL, k REFERENCES g1(k) ON UPDATE CASCADE, u AS (a+5) STORED REFERENCES g1(u), w AS (a) REFERENCES g1(k), h AS (a||'x') VIRTUAL UNIQUE); "
    "CREATE TABLE g3(a REFERENCES g2(h)); "
    "CREATE TABLE m1(a, b, c); "
    "CREATE UNIQUE INDEX m1a ON m1(a) WHERE b > 0; "
    "CREATE UNIQUE INDEX m1b ON m1(b COLLATE nocase); "
    "CREATE UNIQUE INDEX m1c ON m1(c+1); "
    "CREATE INDEX m1n ON m1(c); "
    "CREATE TABLE e1(x REFERENCES m1(a)); "
    "CREATE TABLE e2(x REFERENCES m1(b)); "
    "CREATE TABLE e3(x REFERENCES m1(c)); "
    "CREATE TABLE e4(x REFERENCES m1); "
    "CREATE TABLE e5(x REFERENCES nosuch, y REFERENCES nosuch2(q) DEFERRABLE INITIALLY DEFERRED); "
    "CREATE TABLE e6(x, y, FOREIGN KEY(x, y) REFERENCES d4); "
    "CREATE TABLE d4(a PRIMARY KEY, b); "
    "CREATE TABLE m2(a, b); "
    "CREATE UNIQUE INDEX m2a ON m2(a); "
    "CREATE UNIQUE INDEX m2b ON m2(b, a); "
    "CREATE UNIQUE INDEX m2c ON m2(a) WHERE b > 0; "
    "CREATE INDEX m2d ON m2(a); "
    "CREATE TABLE e9(x REFERENCES m2(a) ON DELETE CASCADE, y REFERENCES m2(a) ON UPDATE SET NULL); "
    "CREATE TABLE g6(a, u AS (a+5) STORED REFERENCES g5(u) ON DELETE SET DEFAULT); "
    "CREATE TABLE g5(u UNIQUE); "
    "CREATE TABLE \"e \"\"7\"(x REFERENCES vw(a)); "
    "CREATE TABLE e8(x, y, z REFERENCES p1, FOREIGN KEY(x, y) REFERENCES nosuch(a, b)); "
    "CREATE VIEW vw AS SELECT a, b FROM m1; "
    "CREATE TABLE q1(a REAL UNIQUE, b TEXT COLLATE rtrim UNIQUE, c BLOB UNIQUE); "
    "CREATE TABLE q2(a TEXT REFERENCES q1(a) ON UPDATE CASCADE ON DELETE NO ACTION, b INT REFERENCES q1(b) ON DELETE CASCADE, c REFERENCES q1(c)); "
    "CREATE INDEX q2b ON q2(b); "
    "CREATE TABLE big(c0, c1, c2, c3, c4, c5, c6, c7, c8, c9, c10, c11, c12, c13, c14, c15, c16, c17, c18, c19, c20, c21, c22, c23, c24, c25, c26, c27, c28, c29, c30, c31 REFERENCES d1, c32, c33 UNIQUE); "
    "CREATE TABLE big2(c0, c1, c2, c3, c4, c5, c6, c7, c8, c9, c10, c11, c12, c13, c14, c15, c16, c17, c18, c19, c20, c21, c22, c23, c24, c25, c26, c27, c28, c29, c30, c31, c32 REFERENCES big(c33), c33); "
    "CREATE TABLE log(a, b); "
    "CREATE TABLE t1(id INTEGER PRIMARY KEY, r REFERENCES p1 ON DELETE SET NULL, u UNIQUE); "
    "CREATE TABLE t2(r REFERENCES t1 ON DELETE CASCADE ON UPDATE CASCADE); "
    "CREATE TRIGGER t1b BEFORE DELETE ON t1 BEGIN INSERT INTO log VALUES(old.id, old.r); END; "
    "CREATE TRIGGER t1a AFTER UPDATE OF r ON t1 BEGIN INSERT INTO c1(b) VALUES(new.r); END; "
    "CREATE TRIGGER t2d AFTER DELETE ON t2 BEGIN DELETE FROM c1 WHERE c=old.r; UPDATE p1 SET id=id+1 WHERE id=old.r; END; "
    "CREATE TRIGGER t2i AFTER INSERT ON t2 BEGIN INSERT INTO d2 VALUES(new.r, 1); INSERT OR REPLACE INTO p2 VALUES(new.r, 2, 3); END; "
    "CREATE TABLE h1(hidden UNIQUE, secret UNIQUE, badrc UNIQUE, a UNIQUE, UNIQUE(hidden, a), UNIQUE(a, secret)); "
    "CREATE TABLE h2(x REFERENCES h1(hidden), y); "
    "CREATE TABLE h3(x REFERENCES h1(secret)); "
    "CREATE TABLE h4(x REFERENCES h1(badrc)); "
    "CREATE TABLE h5(x, y, FOREIGN KEY(x, y) REFERENCES h1(hidden, a)); "
    "CREATE TABLE w1(a INTEGER PRIMARY KEY, b REFERENCES w2(a) ON DELETE CASCADE); "
    "CREATE TABLE w2(a INTEGER PRIMARY KEY, b REFERENCES w1(a) ON DELETE CASCADE); "
    "CREATE TABLE c5(x REFERENCES t1(u) ON UPDATE CASCADE); "
    "CREATE TABLE g7(a, v AS (a+1) VIRTUAL, r REFERENCES p1 ON DELETE SET DEFAULT, q REFERENCES nosuch DEFERRABLE INITIALLY DEFERRED); "
    "CREATE TABLE r1(a PRIMARY KEY); "
    "CREATE TABLE r2(x REFERENCES r1 ON DELETE RESTRICT ON UPDATE RESTRICT); "
    "CREATE TABLE auto(id INTEGER PRIMARY KEY AUTOINCREMENT, r REFERENCES p1); ",
    {
      ";:|insert into c1 values (1, 2, 3)",
      ";:|insert into c1 values (1, 2, 3), (4, 5, 6)",
      ";:|insert into c1 select x, y, id from p1",
      ";:|insert or replace into c1 values (1, 2, 3)",
      ";:|insert into c1 default values",
      ";:|insert into p1 values (1, 2, 3)",
      ";:|insert into p1 select a, b, c from c1",
      ";:|insert or replace into p1 values (1, 2, 3)",
      ";:|insert or replace into p1 select a, b, c from c1",
      ";:|insert into p1 values (1, 2, 3) on conflict(id) do update set id = id + 1",
      ";:|insert into p1 values (1, 2, 3) on conflict(id) do update set x = excluded.x",
      ";:|insert into p1 values (1, 2, 3) returning id, x",
      ";:|replace into p2 values ('a', 'b', 'c')",
      ";:|insert into c2 values (1, 2, 3, 4)",
      ";:|insert into c2(a) values (1)",
      ";:|insert into c3 values (1, 2, 3, 4)",
      ";:|insert into p3 values (1, 2, 3, 4)",
      ";:|insert into p3 select x, y, z, t from c3",
      ";:|insert or replace into p3 values (1, 2, 3, 4)",
      ";:|insert into c4 values (1, 2, 3)",
      ";:|insert into p4 values (1, 2, 3)",
      ";:|insert or replace into p4 values (1, 2, 3)",
      ";:|insert into s1 values (1, 2, 3)",
      ";:|insert into s1 select a, b, c from c1",
      ";:|insert into s2 values ('a', 'b')",
      ";:|insert into s2 select a, b from log",
      ";:|insert into s3 values (1, 2, 3, 4)",
      ";:|insert into s3 select * from s4",
      ";:|insert into s4 values (1, 2, 3, 4)",
      ";:|insert into s4 select * from s3",
      ";:|insert into s5 values (1, 2)",
      ";:|insert into d2 values (1, 2)",
      ";:|insert into d2 select a, b from log",
      ";:|insert into d1 values (1, 2)",
      ";:|insert into d1 select a, b from log",
      ";:|insert into d3 values (1, 2)",
      ";:|insert into d3 values (1, 2), (3, 4)",
      ";:|insert into g1(a, k, u) values (1, 2, 3)",
      ";:|insert into g2(a, k) values (1, 2)",
      ";:|insert into g2(a, k) select a, b from log",
      ";:|insert into g3 values (1)",
      ";:|insert into e1 values (1)",
      ";:|insert into e2 values (1)",
      ";:|insert into e3 values (1)",
      ";:|insert into e4 values (1)",
      ";:|insert into e5 values (1, 2)",
      ";:|insert into e6 values (1, 2)",
      ";:|insert into \"e \"\"7\" values (1)",
      ";:|insert into e8 values (1, 2, 3)",
      ";:|insert into m1 values (1, 2, 3)",
      ";:|insert into m1 select a, b, 1 from log",
      ";:|insert into q1 values (1, 2, 3)",
      ";:|insert into q2 values (1, 2, 3)",
      ";:|insert into q2 select a, b, a from log",
      ";:|insert into big(c31) values (1)",
      ";:|insert into big2(c32) values (1)",
      ";:|insert into t1 values (1, 2, 3)",
      ";:|insert or replace into t1 values (1, 2, 3)",
      ";:|insert into t2 values (1)",
      ";:|insert into t2 select a from log",
      ";:|insert into w1 values (1, 2)",
      ";:|insert into auto(r) values (1)",
      ";:|insert into log values (1, 2)",
      ";:|insert into c1 select * from c1",
      ";:|delete from p1",
      ";:|delete from p1 where id = 1",
      ";:|delete from p1 where x = 1",
      ";:|delete from p1 where id = 1 returning x, y",
      ";:|delete from c1",
      ";:|delete from c1 where b = 1",
      ";:|delete from p2",
      ";:|delete from p2 where k = 'x'",
      ";:|delete from c2",
      ";:|delete from c2 where a = 1",
      ";:|delete from p3 where a = 1",
      ";:|delete from c3 where x = 1",
      ";:|delete from p4",
      ";:|delete from p4 where k = 1 and j = 2",
      ";:|delete from c4 where n = 1",
      ";:|delete from s1 where id = 1",
      ";:|delete from s1",
      ";:|delete from s2 where k = 'a'",
      ";:|delete from s3 where id = 1",
      ";:|delete from s4 where a = 1 and b = 2",
      ";:|delete from s4",
      ";:|delete from s5 where a = 1",
      ";:|delete from d1 where a = 1",
      ";:|delete from d2",
      ";:|delete from d3 where a = 1",
      ";:|delete from g1 where a = 1",
      ";:|delete from g2 where a = 1",
      ";:|delete from g3",
      ";:|delete from m1",
      ";:|delete from e1",
      ";:|delete from e5",
      ";:|delete from e8 where x = 1",
      ";:|delete from q1 where a = 1",
      ";:|delete from q2 where b = 1",
      ";:|delete from big where c0 = 1",
      ";:|delete from big2 where c0 = 1",
      ";:|delete from t1 where id = 1",
      ";:|delete from t1",
      ";:|delete from t2 where r = 1",
      ";:|delete from w1",
      ";:|delete from w2 where a = 1",
      ";:|delete from g5",
      ";:|delete from m2 where a = 1",
      ";:|update m2 set a = 1",
      ";:|delete from d4",
      ";:|insert into c5 values (1)",
      ";:|delete from c5",
      ";:|update c5 set x = 1",
      ";:|insert into g7(a, r) values (1, 2)",
      ";:|update g7 set r = 1",
      ";:|update d3 set rowid = 5",
      ";:|update s5 set rowid = 5 where b = 1",
      ";:|delete from r1",
      ";:|update r1 set a = 1",
      ";:|insert into d4 values (1, 2), (3, 4)",
      ";:|insert into e9 values (1, 2)",
      ";:|delete from log",
      ";:|update p1 set id = 5 where id = 1",
      ";:|update p1 set id = id + 1",
      ";:|update p1 set x = 5 where id = 1",
      ";:|update p1 set rowid = 5, x = 1",
      ";:|update c1 set b = 5",
      ";:|update c1 set c = 5 where a = 1",
      ";:|update c1 set a = 5",
      ";:|update c1 set rowid = 5",
      ";:|update p2 set k = 'a' where v = 1",
      ";:|update p2 set v = 1",
      ";:|update p2 set w = 'a', v = 2 where k = 'a'",
      ";:|update c2 set k = 'a'",
      ";:|update c2 set a = 1, v = 2, w = 3 where a = 5",
      ";:|update c2 set a = 5",
      ";:|update p3 set a = 1 where b = 1",
      ";:|update p3 set d = 1",
      ";:|update p3 set a = 1, b = 2, c = 3, d = 4 where a = 5",
      ";:|update c3 set x = 1",
      ";:|update c3 set t = 1 where x = 2",
      ";:|update p4 set k = 1",
      ";:|update p4 set j = 1, k = 2 where k = 3 and j = 4",
      ";:|update p4 set v = 1",
      ";:|update c4 set j = 1 where n = 2",
      ";:|update c4 set n = 1",
      ";:|update s1 set up = 1 where id = 2",
      ";:|update s1 set id = 1 where n = 2",
      ";:|update s1 set id = up, up = id",
      ";:|update s2 set k = 'a'",
      ";:|update s2 set up = 'a' where k = 'b'",
      ";:|update s3 set id = 1",
      ";:|update s3 set b = 1 where id = 2",
      ";:|update s3 set c = 1, d = 2 where id = 3",
      ";:|update s4 set a = 1 where b = 1",
      ";:|update s4 set c = 1, d = 2",
      ";:|update s4 set b = 1, c = 1 where a = 1 and b = 2",
      ";:|update s5 set a = 1 where a = 2",
      ";:|update d1 set a = 1",
      ";:|update d1 set b = 1",
      ";:|update d2 set a = 1 where b = 1",
      ";:|update d3 set a = 1 where a = 2",
      ";:|update d3 set b = 1",
      ";:|update g1 set k = 1 where a = 1",
      ";:|update g1 set u = 1",
      ";:|update g1 set a = 1",
      ";:|update g2 set a = 1",
      ";:|update g2 set k = 1 where a = 2",
      ";:|update m1 set a = 1",
      ";:|update m1 set b = 1",
      ";:|update e2 set x = 1",
      ";:|update e5 set x = 1",
      ";:|update q1 set a = 1",
      ";:|update q1 set b = 1, c = 2 where a = 1",
      ";:|update q2 set a = 1, b = 2, c = 3",
      ";:|update big set c33 = 1 where c0 = 1",
      ";:|update big set c31 = 1",
      ";:|update big2 set c32 = 1",
      ";:|update t1 set id = 1 where id = 2",
      ";:|update t1 set r = 1",
      ";:|update t1 set r = 1 where u = 1 returning id, r",
      ";:|update t2 set r = 1",
      ";:|update w1 set a = 1",
      ";:|update w2 set b = 1 where a = 1",
      ";:|update or replace p1 set id = 1 where x = 1",
      ";:|update or ignore c1 set b = 1 where a = 1",
      ";:|update or replace t1 set u = 1",
      ";:|update p1 set id = log.a from log where log.b = p1.x",
      ";:|update c1 set b = log.a from log where log.b = c1.a",
      ";:|insert into tc values (1, 2)",
      ";:|insert into tp values (1, 2)",
      ";:|delete from tp where a = 1",
      ";:|delete from tc",
      ";:|update tp set a = 1",
      ";:|update tc set b = 1 where a = 2",
      ";:|insert into tm values (1)",
      ";):|insert into c1 values (1, 2, 3)",
      ";):|insert into c1 values (1, 2, 3), (4, 5, 6)",
      ";):|insert into p1 values (1, 2, 3)",
      ";):|insert into s1 values (1, 2, 3)",
      ";):|insert into s4 values (1, 2, 3, 4)",
      ";):|insert or replace into p2 values (1, 2, 3)",
      ";):|insert into d2 values (1, 2)",
      ";):|insert into t2 values (1)",
      ";):|delete from p1 where id = 1",
      ";):|delete from p2 where k = 'x'",
      ";):|delete from p3 where a = 1",
      ";):|delete from s1 where id = 1",
      ";):|delete from t1 where id = 1",
      ";):|delete from d1",
      ";):|delete from c1",
      ";):|update p1 set id = 5 where id = 1",
      ";):|update p2 set k = 'a', v = 1, w = 2 where v = 1",
      ";):|update p3 set a = 1, c = 2",
      ";):|update c1 set b = 5",
      ";):|update s1 set id = 1 where n = 2",
      ";):|update s4 set b = 1, c = 1 where a = 1 and b = 2",
      ";):|update p4 set j = 1 where k = 3",
      ";):|update q1 set a = 1, b = 2, c = 3",
      ";(:|insert into c1 values (1, 2, 3)",
      ";(:|insert into c1 values (1, 2, 3), (4, 5, 6)",
      ";(:|insert into p1 values (1, 2, 3)",
      ";(:|insert into s1 values (1, 2, 3)",
      ";(:|insert into s4 values (1, 2, 3, 4)",
      ";(:|insert or replace into p2 values (1, 2, 3)",
      ";(:|insert into d2 values (1, 2)",
      ";(:|insert into t2 values (1)",
      ";(:|delete from p1 where id = 1",
      ";(:|delete from p2 where k = 'x'",
      ";(:|delete from p3 where a = 1",
      ";(:|delete from s1 where id = 1",
      ";(:|delete from t1 where id = 1",
      ";(:|delete from d1",
      ";(:|delete from c1",
      ";(:|update p1 set id = 5 where id = 1",
      ";(:|update p2 set k = 'a', v = 1, w = 2 where v = 1",
      ";(:|update p3 set a = 1, c = 2",
      ";(:|update c1 set b = 5",
      ";(:|update s1 set id = 1 where n = 2",
      ";(:|update s4 set b = 1, c = 1 where a = 1 and b = 2",
      ";(:|update p4 set j = 1 where k = 3",
      ";(:|update q1 set a = 1, b = 2, c = 3",
      ";)(:|delete from p1 where id = 1",
      ";)(:|delete from p2",
      ";)(:|update p2 set w = 1",
      ";/:|delete from p1 where id = 1",
      ";/:|update p1 set id = 5",
      ";/:|delete from t1",
      ";/:|insert into t2 values (1)",
      ";/:|insert into p2 values (1, 2, 3)",
      ";@:|delete from t1 where id = 1",
      ";@:|insert into t2 values (1)",
      ";@:|update t1 set r = 1",
      ";@:|delete from p1",
      ";<:|delete from p1 where id = 1",
      ";<:|insert into c1 values (1, 2, 3)",
      ";<:|insert or replace into p1 values (1, 2, 3)",
      ";,:|insert into c1 values (1, 2, 3)",
      ";,:|insert into c3 values (1, 2, 3, 4)",
      ";,:|insert into c3 select a, b, a, b from log",
      ";,:|insert into h2 values (1, 2)",
      ";,:|insert into h2 select a, b from log",
      ";,:|insert into h3 values (1)",
      ";,:|insert into h4 values (1)",
      ";,:|insert into h5 values (1, 2)",
      ";,:|update h2 set x = 1",
      ";,:|update h5 set y = 1",
      ";,:|delete from h2",
      ";,:|delete from h5 where x = 1",
      ";,:|delete from h1 where a = 1",
      ";,:|delete from p2 where v = 1",
      ";,:|update p1 set id = 5 where id = 1",
      ";,:|delete from t1 where id = 1",
      ";]:|drop table g7",
      ";]:|drop table r1",
      ";]:|drop table p1",
      ";]:|drop table c1",
      ";]:|drop table p2",
      ";]:|drop table c2",
      ";]:|drop table p3",
      ";]:|drop table c3",
      ";]:|drop table p4",
      ";]:|drop table c4",
      ";]:|drop table s1",
      ";]:|drop table s2",
      ";]:|drop table s3",
      ";]:|drop table s4",
      ";]:|drop table s5",
      ";]:|drop table d1",
      ";]:|drop table d2",
      ";]:|drop table d3",
      ";]:|drop table g1",
      ";]:|drop table g2",
      ";]:|drop table g3",
      ";]:|drop table m1",
      ";]:|drop table e1",
      ";]:|drop table e5",
      ";]:|drop table e6",
      ";]:|drop table e8",
      ";]:|drop table q1",
      ";]:|drop table q2",
      ";]:|drop table t1",
      ";]:|drop table t2",
      ";]:|drop table w1",
      ";]:|drop table big",
      ";]:|drop table log",
      ";]:|drop table tp",
      ";]:|drop table tc",
      ";]:|drop table vw",
      ";]:|drop table nosuch",
      ";)]:|drop table p1",
      ";)]:|drop table c1",
      ";)]:|drop table p2",
      ";)]:|drop table c2",
      ";)]:|drop table c3",
      ";)]:|drop table d1",
      ";)]:|drop table d2",
      ";)]:|drop table s1",
      ";)]:|drop table e1",
      ";)]:|drop table e5",
      ";)]:|drop table e8",
      ";)]:|drop table t1",
      ";)]:|drop table log",
      "]:|drop table p1",
      "]:|drop table c3",
      ":|delete from p1",
      ":|delete from p1 where id = 1",
      ":|insert into c1 values (1, 2, 3)",
      0
    },
    "CREATE TEMP TABLE tp(a INTEGER PRIMARY KEY, b); "
    "CREATE TEMP TABLE tc(a, b REFERENCES tp ON DELETE CASCADE ON UPDATE SET NULL); "
    "CREATE TEMP TABLE r2(x); "
    "CREATE TEMP TABLE tm(a REFERENCES p1); "
    "CREATE TEMP TRIGGER p3d AFTER DELETE ON main.p3 BEGIN DELETE FROM tp WHERE a=old.a; END; "
  },
  /* Statements that change the schema (E13), with statistics and temp objects; transactions */
  { "CREATE TABLE t1(a INTEGER PRIMARY KEY, b TEXT, c REAL, d); "
    "CREATE INDEX t1b ON t1(b); "
    "CREATE UNIQUE INDEX t1c ON t1(c DESC, d) WHERE b > 'm'; "
    "CREATE INDEX t1x ON t1(a+c, b COLLATE nocase); "
    "CREATE TABLE t2(k TEXT PRIMARY KEY, v UNIQUE, w COLLATE nocase, UNIQUE(w, v)); "
    "CREATE TABLE w1(x, y, z, PRIMARY KEY(y DESC, x)) WITHOUT ROWID; "
    "CREATE INDEX w1z ON w1(z); "
    "CREATE TABLE w2(x, y UNIQUE, PRIMARY KEY(x DESC)) WITHOUT ROWID; "
    "CREATE UNIQUE INDEX w1u ON w1(z, x); "
    "CREATE TABLE ai(id INTEGER PRIMARY KEY AUTOINCREMENT, v); "
    "CREATE TABLE gen(a, b AS (a*2), c AS (a||'x') STORED, d); "
    "CREATE INDEX genb ON gen(b); "
    "CREATE TABLE \"we ird\"\"t\"(\"a b\", \"c\"\"d\"); "
    "CREATE INDEX \"in \"\"d\" ON \"we ird\"\"t\"(\"a b\"); "
    "CREATE TABLE par(id INTEGER PRIMARY KEY, x); "
    "CREATE TABLE chi(p REFERENCES par, q REFERENCES par ON DELETE CASCADE); "
    "CREATE TABLE def(p REFERENCES par DEFERRABLE INITIALLY DEFERRED); "
    "CREATE TABLE denied(a, b); "
    "CREATE INDEX deni ON t1(d); "
    "CREATE VIEW v1 AS SELECT a, b FROM t1; "
    "CREATE VIEW v2(p, q) AS SELECT k, v FROM t2; "
    "CREATE VIEW vbad AS SELECT * FROM gone; "
    "CREATE TRIGGER tr1 AFTER INSERT ON t1 BEGIN SELECT 1; END; "
    "CREATE TRIGGER tr2 BEFORE DELETE ON t1 WHEN old.a > 1 BEGIN DELETE FROM t2 WHERE k = old.b; END; "
    "CREATE TRIGGER trdup AFTER DELETE ON t2 BEGIN SELECT 3; END; "
    "CREATE TRIGGER vtr INSTEAD OF INSERT ON v1 BEGIN INSERT INTO t1(a, b) VALUES(new.a, new.b); END; "
    "ANALYZE; ",
    {
      "]:|create table n1(a)",
      "]:|create table n1(a, b, c);",
      "]:|CREATE TABLE  n1 ( a , b )  ;",
      "]:|create table main.n1(a integer primary key, b text not null default 'x', c real check (c > 0))",
      "]:|create table n1(a int primary key, b)",
      "]:|create table n1(a integer primary key desc, b)",
      "]:|create table n1(a, b, primary key(b, a), unique(a), unique(a, b))",
      "]:|create table n1(a primary key unique, b unique unique)",
      "]:|create table n1(a unique on conflict replace, b unique, c unique on conflict ignore)",
      "]:|create table n1(a primary key) without rowid",
      "]:|create table n1(a, b, primary key(a, b)) without rowid",
      "]:|create table n1(a integer primary key, b, c) without rowid;",
      "]:|create table n1(a integer primary key desc, b unique) without rowid",
      "]:|create table n1(a, b, c, primary key(a, a, b, a), unique(c), unique(c, a)) without rowid",
      "]:|create table n1(a int, primary key(a desc), b unique) without rowid",
      "]:|create table n1(a, b, c, unique(b), primary key(c desc)) without rowid",
      "]:|create table n1(a integer primary key autoincrement, b)",
      "]:|create table n1(a integer primary key autoincrement) strict",
      "]:|create table n1(a int, b text, c any, d blob, e real, f integer) strict;",
      "]:|create table n1(a int primary key, b text) strict, without rowid",
      "]:|create table n1(a int primary key, b text) without rowid, strict ;",
      "]:|create table n1(a, b as (a+1), c as (b||'z') stored unique)",
      "]:|create table n1(a, b generated always as (a) virtual, check (b > 1), check (a <> b))",
      "]:|create table n1(a constraint foo not null, constraint bar check (a > 1), constraint baz unique (a))",
      "]:|create table n1(a references par, b references par(id) on delete cascade deferrable initially deferred, foreign key (a, b) references t1(b, c))",
      "]:|create table n1(a default (1+2), b default -5, c default current_timestamp, d default null, e default \"x\")",
      "]:|create table n1(a collate nocase primary key, b collate rtrim unique)",
      "]:|create table n1(a primary key collate nocase)",
      "]:|create table \"n \"\"1\"(\"a b\" text, [c d], `e`)",
      "]:|create table 'n''1'(a)",
      "]:|create table if not exists n1(a, b)",
      "]:|create table if not exists t1(a)",
      "]:|create table if not exists main.t1(a)",
      "]:|create table if not exists v1(a)",
      "]:|create table if not exists temp.tt(a)",
      "]:|create table if not exists t1 as select 1",
      "]:|create table t1(a)",
      "]:|create table T1(a)",
      "]:|create table v1(a)",
      "]:|create table t1b(a)",
      "]:|create table sqlite_foo(a)",
      "]:|create table sqlite_stat3(a)",
      "]:|create table tt(a)",
      "]:|create table ttc(a)",
      "]:|create table temp.n1(a, b unique)",
      "]:|create table temp.t1(a)",
      "]:|create temp table n1(a)",
      "]:|create temp table n1(a integer primary key autoincrement, b unique)",
      "]:|create temporary table temp.n1(a)",
      "]:|create temp table main.n1(a)",
      "]:|create temp table tt(a)",
      "]:|create temp table if not exists tt(a)",
      "]:|create table nosuch.n1(a)",
      "]:|create table n1(a, a)",
      "]:|create table n1(a, b, primary key(c))",
      "]:|create table n1(a primary key, b primary key)",
      "]:|create table n1(a text primary key autoincrement)",
      "]:|create table n1(a, b) without rowid",
      "]:|create table n1(a integer primary key autoincrement) without rowid",
      "]:|create table n1(a, b) nosuchopt",
      "]:|create table n1(a foo, b) strict",
      "]:|create table n1(a, b int) strict",
      "]:|create table n1(a as (1))",
      "]:|create table n1(a, b as (nosuch))",
      "]:|create table n1(a, check (nosuch > 1))",
      "]:|create table n1(a, check (a > (select 1)))",
      "]:|create table n1(a, check (a > ?1))",
      "]:|create table n1(a collate nosuch unique)",
      "]:|create table n1(a unique on conflict ignore unique on conflict fail)",
      "]:|create table n1(a unique, unique(a) on conflict replace, unique(a) on conflict replace)",
      "]:|create table n1(a, unique(a+1))",
      "]:|create table n1(a, unique(a) on conflict rollback, primary key(a))",
      "]:|create table n1(a default (b))",
      "]:|create table n1(a, foreign key (zz) references t1)",
      "]:|create table n1(a, foreign key (a, a) references t1(b))",
      "]:|create table n1(a",
      "]:|create table n1 as select 1",
      "]:|create table n1 as select 1 as a, 'x' as b, null as c",
      "]:|create table n1 as select * from t1",
      "]:|create table n1 as select a, b from t1 where c > 1 order by d limit 5",
      "]:|create table n1 as select a+1, b||'x', c*2, count(*) from t1 group by b",
      "]:|create table n1 as select * from t1 join t2 on t1.b = t2.k",
      "]:|create table n1 as select a from t1 union select v from t2",
      "]:|create table n1 as select a from t1 union all select v from t2",
      "]:|create table n1 as values (1, 2), (3, 4), (5, 6)",
      "]:|create table n1 as with q(x) as (select a from t1) select x, x from q",
      "]:|create table n1 as with recursive q(x) as (select 1 union all select x+1 from q where x < 10) select x from q",
      "]:|create table n1 as select x, y as \"se lect\", z as [1abc], x as \"select\", y as \"q\"\"q\" from w1",
      "]:|create table n1 as select id, v, 'a' as a_very_long_column_name, 'b' as another_long_column_name from ai",
      "]:|create table \"group\" as select a as \"order\" from t1",
      "]:|create table \"9lives\" as select a as _u, b as \"9\", c as \"a-b\" from t1",
      "]:|create table n1 as select * from v1",
      "]:|create table n1 as select * from v2;",
      "]:|create table n1 as select * from gen",
      "]:|create table n1 as select * from \"we ird\"\"t\"",
      "]:|create table n1 as select cast(a as text), cast(a as blob), cast(b as int), cast(b as real), cast(b as numeric) from t1",
      "]:|create table n1 as select a as x, b as x from t1",
      "]:|create temp table n1 as select a, b from tt",
      "]:|create table temp.n1 as select a, b from t1",
      "]:|create table n1 as select nosuch from t1",
      "]:|create table n1 as select * from nosuch",
      "]:|create table n1 as select * from vbad",
      "]:|create table n1 as select a from t1 union select k, v from t2",
      "]:|create table n1 as select ?1",
      "]:|create table t1 as select 1",
      "]:|create table n1(a) as select 1",
      "]:|create table aaaaaaaaaaaaaaaaaaa as select 1 as bbbbbbb, 2 as ccccc",
      "]:|create table aaaaaaaaaaaaaaaaaaa as select 1 as bbbbbbb, 2 as cccccc",
      "]:|create table aaaaaaaaaaaaaaaaaaa as select 1 as bbbbbb, 2 as ccccccc",
      "]:|create table aaaaaaaaaaaaaaaaaaaa as select 1 as bbbbbb, 2 as \"cc\"\"cc\"",
      "]:|create table a2345678901234567890 as select 1 as b23456789012345678901",
      "]:|create table a2345678901234567890 as select 1 as b2345678901234567890",
      "]:|create table a2345678901234567890 as select 1 as \"b\"\"34567890123456789012\"",
      "]:|create table a2345678901234567890 as select 1 as \"b\"\"3456789012345678901\"",
      "]:|create table a2345678901234567890 as select 1 as \"b\"\"345678901234567890\"",
      "]:|create table a234567890123456 as select 1 as \"b\"\"6789012345678901\"",
      "]:|create table a234567890123456 as select 1 as \"b\"\"67890123456789012\"",
      "]:|create table a234567890123456 as select 1 as \"b\"\"678901234567890123\"",
      "]:|create table a234567890123456 as select 1 as \"b\"\"6789012345678901234\"",
      "]:|create view n1 as select 1",
      "]:|create view n1 as select * from t1;",
      "]:|create view main.n1(a, b) as select a, b from t1 where a > 1 -- done",
      "]:|create view n1(a, b) as select a from t1",
      "]:|create view n1 as select * from nosuch",
      "]:|create temp view n1 as select a from tt",
      "]:|create view n1 as select a from temp.tt",
      "]:|create view if not exists n1 as select 1 ;",
      "]:|create view if not exists v1 as select 1",
      "]:|create view if not exists t1 as select 1",
      "]:|create view v1 as select 1",
      "]:|create view t1b as select 1",
      "]:|create view tt as select 1",
      "]:|create view temp.n1 as select 1",
      "]:|create temp view temp.n1 as select 1",
      "]:|create temp view main.n1 as select 1",
      "]:|create view n1 as select ?",
      "]:|create view \"n 1\" as with q as (select 1) select * from q",
      "]:|create view sqlite_v as select 1",
      "]:|create index n1 on t1(a)",
      "]:|create index n1 on t1(b, c desc, d)",
      "]:|create unique index n1 on t1(b)",
      "]:|CREATE  UNIQUE  INDEX  n1  ON  t1 ( b , c ) ;",
      "]:|create index main.n1 on t1(b) where c > 1",
      "]:|create index n1 on t1(b collate rtrim, lower(b), a+1);",
      "]:|create unique index n1 on t1(b||c) where b is not null",
      "]:|create index n1 on w1(x)",
      "]:|create index n1 on w1(x, y, z)",
      "]:|create index n1 on w1(z collate nocase, y)",
      "]:|create unique index n1 on w1(z) where x > 1",
      "]:|create index n1 on gen(b, c)",
      "]:|create index n1 on gen(c+b)",
      "]:|create index n1 on t2(w)",
      "]:|create index n1 on t2(w collate binary, k, v)",
      "]:|create index \"n 1\" on \"we ird\"\"t\"(\"c\"\"d\")",
      "]:|create index n1 on tt(a, b)",
      "]:|create index temp.n1 on tt(b)",
      "]:|create index temp.n1 on t1(b)",
      "]:|create index main.n1 on tt(b)",
      "]:|create index nosuch.n1 on t1(b)",
      "]:|create index if not exists n1 on t1(b)",
      "]:|create index if not exists t1b on t1(b)",
      "]:|create index if not exists main.t1b on t1(b)",
      "]:|create index if not exists ttc on tt(c)",
      "]:|create index t1b on t1(b)",
      "]:|create index T1B on t2(k)",
      "]:|create index t2 on t1(b)",
      "]:|create index sqlite_i on t1(b)",
      "]:|create index n1 on nosuch(a)",
      "]:|create index n1 on t1(nosuch)",
      "]:|create index n1 on t1(b collate nosuch)",
      "]:|create index n1 on t1((select 1))",
      "]:|create index n1 on t1(random())",
      "]:|create index n1 on t1(b) where (select 1)",
      "]:|create index n1 on t1(b) where nosuch",
      "]:|create index n1 on t1(b nulls first)",
      "]:|create index n1 on v1(a)",
      "]:|create index n1 on sqlite_master(name)",
      "]:|create index n1 on sqlite_stat1(tbl)",
      "]:|create index n1 on sqlite_sequence(name)",
      "]:|create index n1 on t1(?1)",
      "]:|create index n1 on main.t1(b)",
      "]:|create index n1 on par(x)",
      "]:|drop table t1",
      "]:|drop table T1;",
      "]:|drop table main.t1",
      "]:|drop table t2",
      "]:|drop table w1",
      "]:|drop table ai",
      "]:|drop table gen",
      "]:|drop table par",
      "]:|drop table chi",
      "]:|drop table def",
      "]:|drop table \"we ird\"\"t\"",
      "]:|drop table tt",
      "]:|drop table temp.tt",
      "]:|drop table main.tt",
      "]:|drop table tai",
      "]:|drop table shadowed",
      "]:|drop table nosuch",
      "]:|drop table main.nosuch",
      "]:|drop table nosuch.t1",
      "]:|drop table if exists t1",
      "]:|drop table if exists nosuch",
      "]:|drop table if exists main.nosuch",
      "]:|drop table if exists temp.nosuch",
      "]:|drop table if exists nosuch.t1",
      "]:|drop table if exists v1",
      "]:|drop table v1",
      "]:|drop table tv",
      "]:|drop table sqlite_master",
      "]:|drop table sqlite_temp_master",
      "]:|drop table sqlite_sequence",
      "]:|drop table sqlite_stat1",
      "]:|drop table sqlite_stat4",
      "]:|drop table denied",
      "]:|drop view v1",
      "]:|drop view main.v1",
      "]:|drop view v2",
      "]:|drop view vbad",
      "]:|drop view tv",
      "]:|drop view temp.tv",
      "]:|drop view main.tv",
      "]:|drop view t1",
      "]:|drop view nosuch",
      "]:|drop view if exists nosuch",
      "]:|drop view if exists main.nosuch",
      "]:|drop view if exists t1",
      "]:|drop view if exists v1",
      "]:|drop index t1b",
      "]:|drop index main.t1b",
      "]:|drop index T1C",
      "]:|drop index t1x",
      "]:|drop index w1z",
      "]:|drop index genb",
      "]:|drop index \"in \"\"d\"",
      "]:|drop index ttc",
      "]:|drop index temp.ttc",
      "]:|drop index main.ttc",
      "]:|drop index nosuch",
      "]:|drop index main.nosuch",
      "]:|drop index if exists nosuch",
      "]:|drop index if exists main.nosuch",
      "]:|drop index if exists nosuch.t1b",
      "]:|drop index if exists t1b",
      "]:|drop index sqlite_autoindex_t2_1",
      "]:|drop index sqlite_autoindex_w1_1",
      "]:|drop index if exists sqlite_autoindex_t2_2",
      "]:|drop index t1",
      ";]:|drop table t1",
      ";]:|drop table par",
      ";]:|drop table chi",
      ";]:|drop table def",
      ";]:|drop table tt",
      ";]:|drop table if exists par",
      ";]:|drop view v1",
      ";)]:|drop table par",
      ";)]:|drop table def",
      "]:|create trigger n1 after insert on t1 begin select 1; end",
      "]:|create trigger n1 after insert on t1 begin select 1; end;",
      "]:|CREATE  TRIGGER  main.n1 BEFORE UPDATE OF b, c ON t1 FOR EACH ROW WHEN new.a > 'it''s' BEGIN UPDATE t2 SET v = 'q''q' WHERE k = old.b; INSERT INTO ai(v) VALUES(new.b); END ;",
      "]:|create trigger n1 instead of delete on v1 begin delete from t1 where a = old.a; end",
      "]:|create trigger n1 delete on w1 begin insert into t2 select 1, 2, 3; end",
      "]:|create temp trigger n1 after insert on t1 begin select 1; end",
      "]:|create temp trigger temp.n1 after insert on t1 begin select 1; end",
      "]:|create trigger temp.n1 after insert on t1 begin select 1; end",
      "]:|create trigger temp.n1 after insert on main.t1 begin select 1; end",
      "]:|create trigger n1 after insert on tt begin select 1; end",
      "]:|create trigger main.n1 after insert on tt begin select 1; end",
      "]:|create trigger main.n1 after insert on temp.tt begin select 1; end",
      "]:|create trigger n1 after insert on temp.tt begin select 1; end",
      "]:|create trigger \"n 1\" after insert on \"we ird\"\"t\" begin select \"a b\" from \"we ird\"\"t\"; end",
      "]:|create trigger if not exists n1 after insert on t1 begin select 1; end",
      "]:|create trigger if not exists tr1 after insert on t1 begin select 1; end",
      "]:|create trigger if not exists ttr2 after insert on tt begin select 1; end",
      "]:|create trigger tr1 after insert on t1 begin select 1; end",
      "]:|create trigger TR1 after insert on t1 begin select 1; end",
      "]:|create trigger sqlite_t after insert on t1 begin select 1; end",
      "]:|create trigger n1 after insert on nosuch begin select 1; end",
      "]:|create trigger n1 after insert on sqlite_master begin select 1; end",
      "]:|create trigger n1 after insert on v1 begin select 1; end",
      "]:|create trigger n1 before insert on v1 begin select 1; end",
      "]:|create trigger n1 instead of insert on t1 begin select 1; end",
      "]:|create trigger nosuch.n1 after insert on t1 begin select 1; end",
      "]:|create trigger n1 after insert on t1 begin select ?1; end",
      "]:|create trigger n1 after insert on t1 begin insert into main.t2 values(1, 2, 3); end",
      "]:|create trigger n1 after insert on t1 begin select * from temp.tt; end",
      "]:|create trigger n1 after insert on t1 when (select 1 from temp.tt) begin select 1; end",
      "]:|create trigger n1 after insert on t1 begin insert into nosuch values(1); end",
      "]:|create trigger n1 after insert on t1 begin insert into t2 values(1, 2, 3) returning k; end",
      "]:|drop trigger tr1",
      "]:|drop trigger main.tr2",
      "]:|drop trigger TR1;",
      "]:|drop trigger vtr",
      "]:|drop trigger ttr",
      "]:|drop trigger temp.ttr2",
      "]:|drop trigger main.ttr",
      "]:|drop trigger nosuch",
      "]:|drop trigger main.nosuch",
      "]:|drop trigger if exists nosuch",
      "]:|drop trigger if exists main.nosuch",
      "]:|drop trigger if exists temp.nosuch",
      "]:|drop trigger if exists tr1",
      "]:|drop trigger nosuch.tr1",
      "]:|drop trigger trdup",
      "]:|drop trigger main.trdup",
      "]:|reindex",
      "]:|reindex t1",
      "]:|reindex main.t1",
      "]:|reindex t1c",
      "]:|reindex main.t1x",
      "]:|reindex w1",
      "]:|reindex w1u",
      "]:|reindex w2",
      "]:|reindex t2",
      "]:|reindex sqlite_autoindex_t2_1",
      "]:|reindex tt",
      "]:|reindex temp.ttc",
      "]:|reindex main.ttc",
      "]:|reindex gen",
      "]:|reindex par",
      "]:|reindex \"in \"\"d\"",
      "]:|reindex nocase",
      "]:|reindex NOCASE",
      "]:|reindex binary",
      "]:|reindex rtrim",
      "]:|reindex main.nocase",
      "]:|reindex v1",
      "]:|reindex nosuch",
      "]:|reindex nosuch.t1",
      "]:|reindex nocase.t1",
      "]:|reindex sqlite_master",
      "]:|begin",
      "]:|begin",
      "]:|commit",
      "]:|commit",
      "]:|begin deferred",
      "]:|rollback",
      "]:|rollback",
      "]:|begin transaction",
      "]:|end transaction",
      "]:|savepoint s1",
      "]:|savepoint \"s 2\"",
      "]:|release \"S 2\"",
      "]:|rollback to s1",
      "]:|release savepoint s1",
      "]:|release nosuch",
      "]:|rollback transaction to savepoint nosuch",
      "]:|savepoint \"a\"\"b\"",
      "]:|rollback to savepoint \"a\"\"b\"",
      "]:|release \"a\"\"b\"",
      "]:|begin immediate",
      "]:|begin exclusive transaction",
      "]:|begin immediate transaction",
      "!]:|analyze t1",
      "!]:|analyze main.t1b",
      "!]:|analyze w1",
      "!]:|analyze main",
      "!]:|analyze gen",
      ",]:|create table n1(a integer primary key autoincrement, b unique)",
      ",]:|create temp table n1(a)",
      ",]:|create view n1 as select a from t1",
      ",]:|create temp view n1 as select a from t1",
      ",]:|create index n1 on t1(b)",
      ",]:|create index n1 on tt(b)",
      ",]:|create table n1 as select a, b from t1",
      ",]:|create trigger n1 after insert on t1 begin select 1; end",
      ",]:|create temp trigger n1 after insert on t1 begin select 1; end",
      ",]:|create trigger n1 after insert on tt begin select 1; end",
      ",]:|drop table t1",
      ",]:|drop table tt",
      ",]:|drop view v1",
      ",]:|drop view tv",
      ",]:|drop index t1b",
      ",]:|drop index ttc",
      ",]:|drop trigger tr1",
      ",]:|drop trigger ttr",
      ",]:|drop trigger ttr2",
      ",]:|reindex t1",
      ",]:|begin",
      ",]:|commit",
      ",]:|begin",
      ",]:|rollback",
      ",]:|savepoint denied",
      ",]:|savepoint ok",
      ",]:|release denied",
      ",]:|rollback to denied",
      ",]:|release ok",
      ",]:|create table denied(a)",
      ",]:|create temp table denied(a)",
      ",]:|create view denied as select 1",
      ",]:|create index denied on t1(b)",
      ",]:|create index n1 on denied(a)",
      ",]:|create trigger denied after insert on t1 begin select 1; end",
      ",]:|create trigger n1 after insert on denied begin select 1; end",
      ",]:|drop table denied",
      ",]:|drop trigger ttrd",
      ",]:|reindex denied",
      ",]:|reindex deni",
      "[]:|create table n1(a)",
      "[]:|create temp table n1(a)",
      "[]:|create view n1 as select a from t1",
      "[]:|create index n1 on t1(b)",
      "[]:|create trigger n1 after insert on t1 begin select 1; end",
      "[]:|create temp trigger n1 after insert on t1 begin select 1; end",
      "[]:|drop table t1",
      "[]:|drop table tt",
      "[]:|drop view v1",
      "[]:|drop index t1b",
      "[]:|drop index ttc",
      "[]:|drop trigger tr1",
      "[]:|drop trigger ttr",
      "]:|explain create table n1(a)",
      "]:|explain create temp table n1(a)",
      "]:|explain drop table t1",
      "]:|explain query plan create index n1 on t1(b)",
      "]:|explain begin",
      "]:|explain query plan drop index t1b",
      "]:|explain reindex t1b",
      "]:|insert into v1 values (1, 2)",
      "]:|select * from v1",
      "]:|drop table t2",
      "]:|select * from v2",
      "]:|create table n1(secret, b); select 1",
      0
    },
    "CREATE TEMP TABLE tt(a INTEGER PRIMARY KEY, b UNIQUE, c); "
    "CREATE INDEX temp.ttc ON tt(c); "
    "CREATE TEMP TABLE tai(id INTEGER PRIMARY KEY AUTOINCREMENT, v); "
    "CREATE TEMP TABLE shadowed(a); "
    "CREATE TEMP VIEW tv AS SELECT a FROM t1; "
    "CREATE TEMP TRIGGER ttr AFTER UPDATE ON main.t1 BEGIN SELECT 2; END; "
    "CREATE TEMP TRIGGER ttr2 AFTER UPDATE ON tt BEGIN SELECT 2; END; "
    "CREATE TEMP TRIGGER trdup AFTER UPDATE ON tt BEGIN SELECT 4; END; "
    "CREATE TEMP TRIGGER ttrd AFTER UPDATE ON denied BEGIN SELECT 2; END; "
  },
  /* Statements that change the schema of a database without statistics, with the temp database not yet open */
  { "CREATE TABLE t1(a INTEGER PRIMARY KEY, b); "
    "CREATE INDEX t1b ON t1(b); "
    "CREATE TABLE o(x); ",
    {
      "]:|drop index if exists nosuch",
      "]:|drop trigger if exists nosuch",
      "]:|drop table if exists nosuch",
      "]:|explain create temp table n1(a)",
      "]:|create temp table if not exists n1(a unique)",
      "]:|create temp table n1(a)",
      "]:|create temp view n1 as select 1",
      "]:|create temp trigger n1 after insert on t1 begin select 1; end",
      "]:|drop table t1",
      "]:|drop index if exists nosuch",
      "]:|create table n1(a integer primary key autoincrement)",
      "]:|create temp table n1(a integer primary key autoincrement)",
      "]:|drop table o",
      "]:|begin immediate",
      "]:|reindex",
      "!]:|analyze",
      "!]:|analyze t1",
      "!]:|analyze main.t1b",
      "!]:|analyze main",
      "!$]:|analyze",
      "!%,]:|analyze t1",
      0
    }
  },
  /* ALTER TABLE, ATTACH and DETACH (E13), with temp objects */
  { "CREATE TABLE t1(a INTEGER PRIMARY KEY, b TEXT, c REAL, d, \"e f\" DEFAULT 'x', UNIQUE(c)); "
    "CREATE INDEX t1b ON t1(b); "
    "CREATE TABLE \"T \"\"q\"(\"a \"\"b\", c); "
    "CREATE TABLE w1(x, y, z REAL, r, PRIMARY KEY(y, x)) WITHOUT ROWID; "
    "CREATE TABLE w2(x, y, z, PRIMARY KEY(z)) WITHOUT ROWID; "
    "CREATE TABLE ai(id INTEGER PRIMARY KEY AUTOINCREMENT, v); "
    "CREATE TABLE gen(a, b AS (a*2), c AS (a||'x') STORED, d REAL); "
    "CREATE TABLE vir(a AS (1), b); "
    "CREATE TABLE st(a INT, b TEXT, c INT AS (a+1)) STRICT; "
    "CREATE TABLE chk(a, b CHECK(b > 1), CHECK(a <> b)); "
    "CREATE TABLE one(a); "
    "CREATE TABLE pk(a, b PRIMARY KEY, c); "
    "CREATE TABLE par(id INTEGER PRIMARY KEY, x); "
    "CREATE TABLE chi(p REFERENCES par, q, r); "
    "CREATE TABLE denied(a, b); "
    "CREATE VIEW v1 AS SELECT a, b FROM t1; "
    "CREATE VIEW vbad AS SELECT * FROM gone; "
    "CREATE TRIGGER tr1 AFTER INSERT ON t1 BEGIN SELECT 1; END; ",
    {
      "]:|alter table t1 rename to n1",
      "]:|alter table T1 rename to \"n \"\"1\";",
      "]:|alter table main.t1 rename to 'n''1'",
      "]:|alter table t1 rename to T1",
      "]:|alter table t1 rename to t1b",
      "]:|alter table t1 rename to w1",
      "]:|alter table t1 rename to tt",
      "]:|alter table t1 rename to v1",
      "]:|alter table t1 rename to sqlite_x",
      "]:|alter table \"T \"\"q\" rename to n1",
      "]:|alter table w1 rename to n1",
      "]:|alter table ai rename to n1",
      "]:|alter table gen rename to n1",
      "]:|alter table tt rename to n1",
      "]:|alter table temp.tt rename to t1",
      "]:|alter table main.tt rename to n1",
      "]:|alter table tai rename to n1",
      "]:|alter table v1 rename to n1",
      "]:|alter table vbad rename to n1",
      "]:|alter table tv rename to n1",
      "]:|alter table nosuch rename to n1",
      "]:|alter table nosuch.t1 rename to n1",
      "]:|alter table sqlite_master rename to n1",
      "]:|alter table sqlite_sequence rename to n1",
      "]:|alter table t1b rename to n1",
      "]:|alter table t1 add column n",
      "]:|alter table t1 add n;",
      "]:|alter table main.t1 add column n text  ;",
      "]:|alter table t1 add column \"n \"\"1\" int default 5",
      "]:|alter table t1 add column n default null",
      "]:|alter table t1 add column n not null",
      "]:|alter table t1 add column n not null default 3",
      "]:|alter table t1 add column n not null default null",
      "]:|alter table t1 add column n default (1+2)",
      "]:|alter table t1 add column n default (random())",
      "]:|alter table t1 add column n default current_timestamp",
      "]:|alter table t1 add column n default -5.5",
      "]:|alter table t1 add column n default \"str\"",
      "]:|alter table t1 add column n default x'00ff'",
      "]:|alter table t1 add column n default (cast(5 as text))",
      "]:|alter table t1 add column n collate nocase",
      "]:|alter table t1 add column n primary key",
      "]:|alter table t1 add column n unique",
      "]:|alter table t1 add column n references par",
      "]:|alter table t1 add column n references par default 5",
      "]:|alter table t1 add column n as (a+1)",
      "]:|alter table t1 add column n generated always as (b||'x') virtual",
      "]:|alter table t1 add column n as (a+1) stored",
      "]:|alter table t1 add column n as (nosuch)",
      "]:|alter table t1 add column a",
      "]:|alter table t1 add column B int",
      "]:|alter table t1 add column \"E F\"",
      "]:|alter table t1 add column n int -- comment",
      "]:|alter table t1 add column n int /* c */ ;",
      "]:|alter table w1 add column n",
      "]:|alter table gen add column n",
      "]:|alter table vir add column n as (b)",
      "]:|alter table \"T \"\"q\" add column n",
      "]:|alter table tt add column n",
      "]:|alter table temp.tt add column n not null",
      "]:|alter table v1 add column n",
      "]:|alter table tv add column n",
      "]:|alter table nosuch add column n",
      "]:|alter table sqlite_master add column n",
      "]:|alter table sqlite_sequence add column n",
      "]:|alter table t1 add column n default ?1",
      "]:|alter table t1 add column n default (b)",
      "]:|alter table t1 add column n default (select 1)",
      "]:|alter table t1 add column n int int int constraint foo not null default 1",
      "]:|alter table t1 add constraint",
      "]:|alter table chk add column n",
      "]:|alter table t1 rename column b to n",
      "]:|alter table t1 rename b to n;",
      "]:|alter table main.t1 rename column B to \"n \"\"1\"",
      "]:|alter table t1 rename column \"b\" to 'n''1'",
      "]:|alter table t1 rename column a to [n 1]",
      "]:|alter table t1 rename column \"e f\" to `n`",
      "]:|alter table t1 rename column b to c",
      "]:|alter table t1 rename column nosuch to n",
      "]:|alter table t1 rename column \"no such\" to n",
      "]:|alter table t1 rename column rowid to n",
      "]:|alter table \"T \"\"q\" rename column \"a \"\"b\" to n",
      "]:|alter table w1 rename column x to n",
      "]:|alter table gen rename column b to n",
      "]:|alter table st rename column a to n",
      "]:|alter table tt rename column c to n",
      "]:|alter table temp.tt rename column c to n",
      "]:|alter table v1 rename column a to n",
      "]:|alter table tv rename column a to n",
      "]:|alter table vbad rename column a to n",
      "]:|alter table nosuch rename column a to n",
      "]:|alter table sqlite_master rename column name to n",
      "]:|alter table sqlite_sequence rename column seq to n",
      "]:|alter table t1 drop column b",
      "]:|alter table t1 drop d;",
      "]:|alter table main.t1 drop column D",
      "]:|alter table t1 drop column \"e f\"",
      "]:|alter table t1 drop column a",
      "]:|alter table t1 drop column c",
      "]:|alter table t1 drop column nosuch",
      "]:|alter table t1 drop column rowid",
      "]:|alter table \"T \"\"q\" drop column c",
      "]:|alter table w1 drop column z",
      "]:|alter table w1 drop column r",
      "]:|alter table w1 drop column x",
      "]:|alter table w2 drop column x",
      "]:|alter table w2 drop column y",
      "]:|alter table w2 drop column z",
      "]:|alter table ai drop column v",
      "]:|alter table gen drop column a",
      "]:|alter table gen drop column b",
      "]:|alter table gen drop column c",
      "]:|alter table gen drop column d",
      "]:|alter table vir drop column a",
      "]:|alter table vir drop column b",
      "]:|alter table st drop column b",
      "]:|alter table st drop column c",
      "]:|alter table chk drop column a",
      "]:|alter table one drop column a",
      "]:|alter table pk drop column a",
      "]:|alter table pk drop column b",
      "]:|alter table chi drop column p",
      "]:|alter table tt drop column c",
      "]:|alter table tt drop column b",
      "]:|alter table temp.tt drop column c",
      "]:|alter table v1 drop column a",
      "]:|alter table tv drop column a",
      "]:|alter table nosuch drop column a",
      "]:|alter table nosuch.t1 drop column a",
      "]:|alter table sqlite_master drop column name",
      "]:|alter table sqlite_sequence drop column seq",
      ";]:|alter table t1 add column n references par",
      ";]:|alter table t1 add column n references par default 5",
      ";]:|alter table t1 add column n references par default null",
      ";]:|alter table t1 add column n references par not null default 5",
      ";]:|alter table t1 drop column b",
      ";]:|alter table t1 rename to n1",
      "]:|attach 'x.db' as x",
      "]:|attach database 'x.db' as x;",
      "]:|attach x as y",
      "]:|attach \"x\" as \"y\"",
      "]:|attach 'x'||'y' as 'z'",
      "]:|attach x||y as z",
      "]:|attach nosuch(1) as z",
      "]:|attach lower('X') as z",
      "]:|attach (select 'x') as z",
      "]:|attach ?1 as ?2",
      "]:|attach 'x.db' as x key 'k'",
      "]:|attach 'x.db' as x key x'0011'",
      "]:|attach 'x.db' as x key k",
      "]:|attach 'x.db' as x key a||b",
      "]:|attach 'x.db' as a||b",
      "]:|attach null as null",
      "]:|attach 5 as 6",
      "]:|attach raise(ignore) as z",
      "]:|attach count(*) as z",
      "]:|detach x",
      "]:|detach database x;",
      "]:|detach 'x'",
      "]:|detach \"x\"",
      "]:|detach x||y",
      "]:|detach 'x'||'y'",
      "]:|detach ?1",
      "]:|detach main",
      "]:|detach null",
      "]:|explain attach 'x.db' as x",
      "]:|explain detach x",
      "]:|explain alter table t1 rename to n1",
      "]:|explain alter table t1 add column n",
      ",]:|attach 'x.db' as x",
      ",]:|attach 'x'||'y' as x",
      ",]:|attach denied as x",
      ",]:|attach 5 as x",
      ",]:|attach null as 7",
      ",]:|attach 'denied' as x",
      ",]:|detach x",
      ",]:|detach 'denied'",
      ",]:|detach 'x'||'y'",
      ",]:|alter table t1 rename to n1",
      ",]:|alter table t1 add column n",
      ",]:|alter table t1 rename column b to n",
      ",]:|alter table t1 drop column b",
      ",]:|alter table t1 drop column denied",
      ",]:|alter table tt rename to n1",
      ",]:|alter table tt drop column c",
      ",]:|alter table denied rename to n1",
      ",]:|alter table denied add column n",
      ",]:|alter table denied rename column a to n",
      ",]:|alter table denied drop column a",
      "[]:|alter table t1 rename to n1",
      "[]:|alter table t1 add column n",
      "[]:|alter table t1 rename column b to n",
      "[]:|alter table t1 drop column b",
      "]:|select c from t1",
      "]:|select z from w1",
      0
    },
    "CREATE TEMP TABLE tt(a INTEGER PRIMARY KEY, b UNIQUE, c); "
    "CREATE INDEX temp.ttc ON tt(c); "
    "CREATE TEMP TABLE tai(id INTEGER PRIMARY KEY AUTOINCREMENT, v); "
    "CREATE TEMP VIEW tv AS SELECT a FROM t1; "
    "CREATE TEMP TRIGGER ttr AFTER UPDATE ON main.t1 BEGIN SELECT 2; END; "
  },
  /* ALTER TABLE with the temp database not yet open */
  { "CREATE TABLE t1(a, b); ",
    {
      "]:|explain alter table t1 rename to n1",
      "]:|attach 'x' as y",
      "]:|alter table t1 add column n",
      "]:|alter table t1 rename to n1",
      "]:|alter table t1 drop column b",
      "]:|alter table t1 rename column a to n",
      0
    }
  },
  /* Window functions (E17): their programs, the analysis of expressions that hold them, and the authorizer's calls.
  ** oracle/kat/window.cases runs many more. */
  { "CREATE TABLE t1(a INTEGER PRIMARY KEY, b, c);"
    "INSERT INTO t1 VALUES(1,'x',5),(2,'y',3),(3,'x',NULL),(4,'x',5),(5,'y',1);"
    "CREATE INDEX i1 ON t1(b, c);"
    "CREATE VIEW v1 AS SELECT a, b, sum(c) OVER (PARTITION BY b ORDER BY a) AS s FROM t1;",
    {
      "select a, row_number() over () from t1",
      "select a, sum(c) over (partition by b order by c) from t1",
      "select a, sum(c) over (order by a rows between 1 preceding and 1 following exclude current row) from t1",
      "select a, max(c) over (order by a rows 2 preceding), lead(b,1,'q') over (order by a) from t1",
      "select a, sum(c) over (order by c desc nulls last range between 1 preceding and 2 following) from t1",
      "select a, rank() over (order by c), rank() over (order by b) from t1 order by a",
      "select b, sum(count(*)) over (order by b) from t1 group by b",
      "select * from v1 where b='x' and s>5",
      "@select a, sum(c) over w from t1 window w as (order by a)",
      "?select a+1, sum(c) over (order by b), (select max(a) over () from t1) from t1 where a>1",
      "*select a, sum(c) over (partition by b order by c) from t1",
      "-select a, sum(1+1) over (order by a) from t1",
      "+select sum(a) over (order by b), 1+2 from t1",
      "=select sum(a) over (order by b) from t1",
      ":insert into t1(b) select sum(a) over (order by a) from t1",
      ":update t1 set c=(select max(s) from v1)",
      0
    }
  },
};

/* The rows of a SELECT that sqlite3AnalysisLoad runs on the statistics tables, if zTab exists: a line each,
** zTag then each column's text (sqlite3_column_text; column iBlob's bytes, sqlite3_column_blob), in hex, '!'
** for NULL. The port reads the statistics through these rows until it can run a SELECT (E15). */
static void statRows(sqlite3 *db, const char *zTab, const char *zTag, const char *zSql, int iBlob){
  sqlite3_stmt *pStmt;
  if( sqlite3_table_column_metadata(db, "main", zTab, 0, 0, 0, 0, 0, 0)!=SQLITE_OK ) return;
  if( sqlite3_prepare_v2(db, zSql, -1, &pStmt, 0)!=SQLITE_OK ){
    fprintf(stderr, "ast codegen: %s\n", sqlite3_errmsg(db));
    exit(1);
  }
  while( sqlite3_step(pStmt)==SQLITE_ROW ){
    int i;
    printf("%s", zTag);
    for(i=0; i<sqlite3_column_count(pStmt); i++){
      printf(" ");
      if( sqlite3_column_type(pStmt, i)==SQLITE_NULL ){
        printf("!");
      }else if( i==iBlob ){
        int n = sqlite3_column_bytes(pStmt, i);
        hexBytes((const char*)sqlite3_column_blob(pStmt, i), n);
      }else{
        const char *z = (const char*)sqlite3_column_text(pStmt, i);
        hexBytes(z, sqlite3_column_bytes(pStmt, i));
      }
    }
    printf("\n");
  }
  sqlite3_finalize(pStmt);
}

/* The statistics of the main schema, as sqlite3AnalysisLoad left them, in the order of the hash tables:
**   st <hex name> <nRowLogEst> <szTabRow> <tabFlags & (TF_HasStat1|TF_HasStat4)>      (each table)
**   si <hex name> <hasStat1> <bUnordered> <noSkipScan> <bLowQual> <szIdxRow> <nSample> <nSampleCol> <nRowEst0>
**      <aiRowLogEst[0..nKeyCol], by commas> <aAvgEq[0..nSampleCol), by commas, or ->   (each index)
**   ss <hex record> <anEq> <anLt> <anDLt>                                              (each of its samples) */
static void statDump(sqlite3 *db){
  Schema *pSchema = db->aDb[0].pSchema;
  HashElem *e;
  for(e=sqliteHashFirst(&pSchema->tblHash); e; e=sqliteHashNext(e)){
    Table *pTab = sqliteHashData(e);
    printf("st ");
    hexBytes(pTab->zName, strlen(pTab->zName));
    printf(" %d %d %d\n", pTab->nRowLogEst, pTab->szTabRow, (int)(pTab->tabFlags & (TF_HasStat1|TF_HasStat4)));
  }
  for(e=sqliteHashFirst(&pSchema->idxHash); e; e=sqliteHashNext(e)){
    Index *pIdx = sqliteHashData(e);
    int i, j;
    printf("si ");
    hexBytes(pIdx->zName, strlen(pIdx->zName));
    printf(" %d %d %d %d %d %d %d %llu ", pIdx->hasStat1, pIdx->bUnordered, pIdx->noSkipScan, pIdx->bLowQual,
           pIdx->szIdxRow, pIdx->nSample, pIdx->nSampleCol, (unsigned long long)pIdx->nRowEst0);
    for(i=0; i<=pIdx->nKeyCol; i++) printf("%s%d", i ? "," : "", pIdx->aiRowLogEst[i]);
    printf(" ");
    if( pIdx->aSample==0 || pIdx->nSampleCol==0 ) printf("-");
    for(i=0; pIdx->aSample && i<pIdx->nSampleCol; i++){
      printf("%s%llu", i ? "," : "", (unsigned long long)pIdx->aAvgEq[i]);
    }
    printf("\n");
    for(j=0; j<pIdx->nSample; j++){
      IndexSample *p = &pIdx->aSample[j];
      tRowcnt *aa[3];
      int k;
      aa[0] = p->anEq;
      aa[1] = p->anLt;
      aa[2] = p->anDLt;
      printf("ss ");
      hexBytes((const char*)p->p, p->n);
      for(k=0; k<3; k++){
        printf(" ");
        for(i=0; i<pIdx->nSampleCol; i++) printf("%s%llu", i ? "," : "", (unsigned long long)aa[k][i]);
      }
      printf("\n");
    }
  }
}

/* The number of triggers that the foreign keys of schema iDb hold (FKey.apTrigger). */
static int fkTriggers(sqlite3 *db, int iDb){
  HashElem *k;
  int n = 0;
  for(k=sqliteHashFirst(&db->aDb[iDb].pSchema->tblHash); k; k=sqliteHashNext(k)){
    Table *pTab = sqliteHashData(k);
    FKey *p;
    if( !IsOrdinaryTable(pTab) ) continue;
    for(p=pTab->u.tab.pFKey; p; p=p->pNextFrom) n += (p->apTrigger[0]!=0) + (p->apTrigger[1]!=0);
  }
  return n;
}

static void codegenCase(int n, const ResolveCase *pCase, const char *zFile){
  sqlite3 *db;
  char *zErr = 0;
  int iDb, k, bStat;
  remove(zFile);
  if( sqlite3_open(zFile, &db)!=SQLITE_OK ) exit(1);
  katPass = 1;
  if( sqlite3_exec(db, pCase->zSchema, 0, 0, &zErr)!=SQLITE_OK ){
    fprintf(stderr, "ast codegen: case %d: %s\n", n, zErr);
    exit(1);
  }
  printf("case %d\n", n);
  iDb = 0;
  if( sqlite3_exec(db, "SELECT*FROM\"main\".sqlite_master ORDER BY rowid", schemaRow, &iDb, &zErr)!=SQLITE_OK ){
    fprintf(stderr, "ast codegen: case %d: %s\n", n, zErr);
    exit(1);
  }
  bStat = sqlite3_table_column_metadata(db, "main", "sqlite_stat1", 0, 0, 0, 0, 0, 0)==SQLITE_OK
       || sqlite3_table_column_metadata(db, "main", "sqlite_stat4", 0, 0, 0, 0, 0, 0)==SQLITE_OK;
  statRows(db, "sqlite_stat1", "t1", "SELECT tbl,idx,stat FROM 'main'.sqlite_stat1", -1);
  statRows(db, "sqlite_stat4", "t4c", "SELECT idx,count(*) FROM 'main'.sqlite_stat4 GROUP BY idx COLLATE nocase", -1);
  statRows(db, "sqlite_stat4", "t4", "SELECT idx,neq,nlt,ndlt,sample FROM 'main'.sqlite_stat4", 4);
  katPass = 0;
  sqlite3_close(db);
  /* A new connection, which has not read the schema */
  if( sqlite3_open(zFile, &db)!=SQLITE_OK ) exit(1);
  if( pCase->zTemp ){
    /* What the temp schema holds, whose rows follow those of main's */
    katPass = 1;
    iDb = 1;
    if( sqlite3_exec(db, pCase->zTemp, 0, 0, &zErr)!=SQLITE_OK
     || sqlite3_exec(db, "SELECT*FROM temp.sqlite_master ORDER BY rowid", schemaRow, &iDb, &zErr)!=SQLITE_OK
    ){
      fprintf(stderr, "ast codegen: case %d: %s\n", n, zErr);
      exit(1);
    }
    katPass = 0;
  }
  sqlite3_mutex_enter(db->mutex);
  for(iDb=0; iDb<2; iDb++){
    Btree *pBt = db->aDb[iDb].pBt;
    printf("db %d %s %d", iDb, db->aDb[iDb].zDbSName, pBt!=0);
    if( pBt ){
      u32 m;
      int i;
      sqlite3BtreeEnter(pBt);
      sqlite3BtreeBeginTrans(pBt, 0, 0);
      for(i=1; i<=5; i++){
        sqlite3BtreeGetMeta(pBt, i, &m);
        printf(" %u", m);
      }
      printf(" %u", sqlite3BtreeLastPage(pBt));
      sqlite3BtreeCommit(pBt);
      sqlite3BtreeLeave(pBt);
    }
    printf("\n");
  }
  katCodegen = 1;
  checkCaseSize(pCase);
  for(k=0; pCase->azSql[k]; k++){
    const char *zSql = pCase->azSql[k];
    u32 savedOpt = db->dbOptFlags;
    int mode = 0;
    for(;;){
      if( zSql[0]=='>' ){ mode |= 1; zSql++; continue; }
      if( zSql[0]=='+' ){ mode |= 2; zSql++; continue; }
      if( zSql[0]=='-' ){ mode |= 4; zSql++; continue; }
      if( zSql[0]=='?' ){ mode |= 8; zSql++; continue; }
      if( zSql[0]=='=' ){ mode |= 16; zSql++; continue; }
      if( zSql[0]=='&' ){ mode |= 32; zSql++; continue; }
      if( zSql[0]=='~' ){ mode |= 64; zSql++; continue; }
      if( zSql[0]=='!' ){ mode |= 512; zSql++; continue; }
      if( zSql[0]=='%' ){ mode |= 1024; zSql++; continue; }
      if( zSql[0]=='$' ){ mode |= 2048; zSql++; continue; }
      if( zSql[0]=='|' ){ mode |= 4096; zSql++; continue; }
      if( zSql[0]=='#' ){ mode |= 8192; zSql++; continue; }
      if( zSql[0]=='_' ){ mode |= 16384; zSql++; continue; }
      if( zSql[0]==':' ){ mode |= 32768; zSql++; continue; }
      if( zSql[0]=='<' ){ mode |= 65536; zSql++; continue; }
      if( zSql[0]=='@' ){ mode |= 131072; zSql++; continue; }
      if( zSql[0]=='/' ){ mode |= 262144; zSql++; continue; }
      if( zSql[0]==',' ){ mode |= 524288; zSql++; continue; }
      if( zSql[0]==']' ){ mode |= 1048576; zSql++; continue; }
      if( zSql[0]==';' ){ mode |= 2097152; zSql++; continue; }
      if( zSql[0]==')' ){ mode |= 4194304; zSql++; continue; }
      if( zSql[0]=='(' ){ mode |= 8388608; zSql++; continue; }
      if( zSql[0]=='[' ){ mode |= 16777216; zSql++; continue; }
      if( zSql[0]=='*' || zSql[0]=='^' ){
        char *zEnd;
        mode |= zSql[0]=='*' ? 128 : 256;
        zSql++;
        if( zSql[0]=='{' ){
          katWherePlanFlags = (unsigned)strtoul(zSql+1, &zEnd, 16);
          if( zEnd[0]==',' ) katWherePlanNQ = (int)strtol(zEnd+1, &zEnd, 10);
          zSql = zEnd + 1;
        }
        continue;
      }
      break;
    }
    katCodegenMode = mode;
    if( mode & 4 ) db->dbOptFlags |= SQLITE_FactorOutConst;
    if( mode & 32 ) db->mDbFlags |= DBFLAG_InternalFunc;
    if( mode & 1024 ) db->nAnalysisLimit = 100;
    if( mode & 2048 ) db->dbOptFlags |= SQLITE_Stat4;
    if( mode & 8192 ) db->flags |= SQLITE_FullColNames;
    if( mode & 16384 ) db->flags &= ~(u64)SQLITE_ShortColNames;
    if( mode & 65536 ) db->flags |= SQLITE_CountRows;
    if( mode & 131072 ) db->flags &= ~(u64)SQLITE_EnableTrigger;
    if( mode & 262144 ) db->flags |= SQLITE_RecTriggers;
    if( mode & 2097152 ) db->flags |= SQLITE_ForeignKeys;
    if( mode & 4194304 ) db->flags |= SQLITE_DeferFKs;
    if( mode & 8388608 ) db->flags |= SQLITE_FkNoAction;
    if( mode & (524288|16777216) ){
      katAuthMode = (mode & 16777216) ? 4 : 1;
      sqlite3_set_authorizer(db, katAuth, 0);
    }
    if( mode & (128|256) ){
      printf("stmt %d %x %d\n", mode, katWherePlanFlags, katWherePlanNQ);
    }else{
      printf("stmt %d\n", mode);
    }
    runOne(db, zSql);
    katWherePlanFlags = 0;
    katWherePlanNQ = 0;
    db->dbOptFlags = savedOpt;
    db->mDbFlags &= ~(u32)DBFLAG_InternalFunc;
    db->nAnalysisLimit = 0;
    db->flags &= ~(u64)SQLITE_FullColNames;
    db->flags |= SQLITE_ShortColNames;
    db->flags &= ~(u64)(SQLITE_CountRows|SQLITE_RecTriggers|SQLITE_ForeignKeys|SQLITE_DeferFKs|SQLITE_FkNoAction);
    db->flags |= SQLITE_EnableTrigger;
    if( mode & (524288|16777216) ){
      katAuthMode = 0;
      sqlite3_set_authorizer(db, 0, 0);
    }
  }
  katCodegen = 0;
  katCodegenMode = 0;
  if( bStat ) statDump(db);
  /* The foreign keys of main and temp that hold a trigger for an action, then with main's cache cleared */
  if( fkTriggers(db, 0) ){
    printf("ft %d %d", fkTriggers(db, 0), fkTriggers(db, 1));
    sqlite3FkClearTriggerCache(db, 0);
    printf(" %d %d\n", fkTriggers(db, 0), fkTriggers(db, 1));
  }
  sqlite3_mutex_leave(db->mutex);
  sqlite3_close(db);
  remove(zFile);
}

/* The statfn oracle: ANALYZE of tables with rows, which records each call of stat_init, stat_push and stat_get
** (katStatInit and its kin in ast-hooks.h): with STAT4, with an analysis limit (no samples, and skip-ahead), and
** with STAT4 turned off. The port's tests/statfn_test.lpscr makes the same calls of its own functions. */
static const char zStatfnSchema[] =
  "CREATE TABLE t1(a INT, b TEXT, c INT, d); "
  "CREATE INDEX t1ab ON t1(a, b); "
  "CREATE UNIQUE INDEX t1c ON t1(c); "
  "CREATE INDEX t1d ON t1(d) WHERE d IS NOT NULL; "
  "CREATE TABLE t2(k TEXT, j INT, v, PRIMARY KEY(k, j)) WITHOUT ROWID; "
  "CREATE INDEX t2v ON t2(v); "
  "CREATE TABLE t3(x INT, y INT); "
  "CREATE INDEX t3xy ON t3(x, y); "
  "CREATE TABLE t4(p INT); "
  "CREATE INDEX t4p ON t4(p); "
  "CREATE TABLE t5(q INT); "
  "CREATE INDEX t5q ON t5(q); "
  "CREATE INDEX t5qp ON t5(q) WHERE q>0; "
  "WITH RECURSIVE c(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM c WHERE i<400) "
  "  INSERT INTO t1 SELECT i%37, 'x'||(i%5), i, CASE WHEN i%3=0 THEN i%11 END FROM c; "
  "WITH RECURSIVE c(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM c WHERE i<300) "
  "  INSERT INTO t2 SELECT 'k'||(i%7), i, CASE WHEN i%4=0 THEN NULL ELSE i%13 END FROM c; "
  "WITH RECURSIVE c(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM c WHERE i<700) "
  "  INSERT INTO t3 SELECT CASE WHEN i%2 THEN 1 WHEN i%5=0 THEN 2 ELSE i END, i%9 FROM c; "
  "INSERT INTO t4 VALUES(3),(1),(4),(1),(5); "
  "CREATE TABLE t6(r INT); "
  "CREATE INDEX t6r ON t6(r); "
  "INSERT INTO t6 VALUES(1),(1),(2),(3),(4),(5),(6),(7),(8),(9),(10); "
  "CREATE TABLE t7(a INT, b INT); "
  "CREATE INDEX t7ab ON t7(a, b); "
  "WITH RECURSIVE c(i) AS (SELECT 0 UNION ALL SELECT i+1 FROM c WHERE i<599) "
  "  INSERT INTO t7 SELECT i/6, (i/6)%3 FROM c; "
  "CREATE TABLE t8(a INT, b INT); "
  "CREATE INDEX t8ab ON t8(a, b); "
  "WITH RECURSIVE c(i) AS (SELECT 0 UNION ALL SELECT i+1 FROM c WHERE i<499) "
  "  INSERT INTO t8 SELECT i%40, CASE WHEN i%7=0 THEN i ELSE i%40 END FROM c; ";

static void statfnMain(void){
  sqlite3 *db;
  char *zErr = 0;
  const char *azScenario[] = { "stat4", "limit", "nostat4" };
  int k;
  printf("# Calls of stat_init, stat_push and stat_get made by ANALYZE (oracle/kat/ast.c statfn): per scenario, fi"
         " id nCol nKeyCol nEst nLimit stat4-off, fp id iChng R result, fg id J result\n");
  katPass = 1;
  for(k=0; k<3; k++){
    if( sqlite3_open(":memory:", &db)!=SQLITE_OK ) exit(1);
    if( sqlite3_exec(db, zStatfnSchema, 0, 0, &zErr)!=SQLITE_OK ){
      fprintf(stderr, "ast statfn: %s\n", zErr);
      exit(1);
    }
    if( k==1 ) sqlite3_exec(db, "PRAGMA analysis_limit=50", 0, 0, 0);
    if( k==2 ) sqlite3_test_control(SQLITE_TESTCTRL_OPTIMIZATIONS, db, SQLITE_Stat4);
    printf("scenario %s\n", azScenario[k]);
    katStatNObj = 0;
    katStatLog = 1;
    if( sqlite3_exec(db, "ANALYZE", 0, 0, &zErr)!=SQLITE_OK ){
      fprintf(stderr, "ast statfn: %s\n", zErr);
      exit(1);
    }
    katStatLog = 0;
    sqlite3_close(db);
  }
  katPass = 0;
}

int main(int argc, char **argv){
  sqlite3 *db;
  size_t i;
  if( argc>1 && strcmp(argv[1], "statfn")==0 ){
    statfnMain();
    return 0;
  }
  if( argc>1 && strcmp(argv[1], "codegen")==0 ){
    printf("# SELECTs prepared and coded against a schema (oracle/kat/ast.c codegen): per case, the rows and meta"
           " of the schema, then per statement its mode, q hex sql, r hex record, e outcome, p and o its program,"
           " x its rows\n");
    const char *zFile = argc>2 ? argv[2] : "codegen-case.db";
    for(i=0; i<sizeof(aCodegenCase)/sizeof(aCodegenCase[0]); i++) codegenCase((int)i, &aCodegenCase[i], zFile);
    return 0;
  }
  if( argc>1 && strcmp(argv[1], "resolve")==0 ){
    printf("# SELECTs prepared against a schema (oracle/kat/ast.c resolve): per case, the rows and meta of the"
           " schema, then per statement the authorizer's mode, q hex sql, r hex record, e outcome\n");
    const char *zFile = argc>2 ? argv[2] : "resolve-case.db";
    for(i=0; i<sizeof(aResolveCase)/sizeof(aResolveCase[0]); i++) resolveCase((int)i, &aResolveCase[i], zFile);
    return 0;
  }
  if( argc>1 && strcmp(argv[1], "schema")==0 ){
    printf("# Schemas read back from sqlite_schema (oracle/kat/ast.c schema): per case, the rows and meta, the"
           " outcome of sqlite3Init and the schemas\n");
    const char *zFile = argc>2 ? argv[2] : "schema-case.db";
    for(i=0; i<sizeof(azSchemaCase)/sizeof(azSchemaCase[0]); i++) schemaCase((int)i, azSchemaCase[i], zFile);
    return 0;
  }
  if( sqlite3_open(":memory:", &db)!=SQLITE_OK ) return 1;
  sqlite3_mutex_enter(db->mutex);
  printf("# The trees the grammar's actions build (oracle/kat/ast.c, decision 0006): per statement, q hex sql, "
         "r hex record of the code generators' calls, e rc nErr pParse.nErr tail errByteOffset msg\n");
  for(i=0; i<sizeof(azParseSql)/sizeof(azParseSql[0]); i++) runOne(db, azParseSql[i]);
  for(i=0; i<sizeof(azParseErr)/sizeof(azParseErr[0]); i++) runOne(db, azParseErr[i]);
  for(i=0; i<sizeof(azAstSql)/sizeof(azAstSql[0]); i++) runOne(db, azAstSql[i]);
  /* The limits: a FROM clause of up to SQLITE_MAX_SRCLIST terms, an expression of up to SQLITE_MAX_EXPR_DEPTH
  ** levels, a SET list of up to SQLITE_MAX_COLUMN columns, a compound SELECT of up to
  ** SQLITE_MAX_COMPOUND_SELECT terms (a VALUES list of more rows is not one). The deep expressions end the statement early
  ** ("incomplete input"), so that no tree of them is printed: their record would be megabytes. */
  {
    static char z[40000];
    static const int aFrom[] = { 64, 199, 200, 201 };
    static const int aDepth[] = { 998, 999, 1000, 1001 };
    static const int aSet[] = { 2000, 2001 };
    static const int aCompound[] = { 500, 501 };
    int k, j, n;
    for(k=0; k<(int)(sizeof(aFrom)/sizeof(aFrom[0])); k++){
      n = snprintf(z, sizeof(z), "select * from t0");
      for(j=1; j<aFrom[k]; j++) n += snprintf(&z[n], sizeof(z)-n, j%7==3 ? ", (select %d)" : ", t%d", j);
      runOne(db, z);
      n = snprintf(z, sizeof(z), "select * from t0");
      for(j=1; j<aFrom[k]; j++) n += snprintf(&z[n], sizeof(z)-n, " join t%d using(a)", j);
      runOne(db, z);
    }
    for(k=0; k<(int)(sizeof(aDepth)/sizeof(aDepth[0])); k++){
      n = snprintf(z, sizeof(z), "select ");
      for(j=0; j<aDepth[k]; j++) z[n++] = (j%2) ? '-' : '~';
      n += snprintf(&z[n], sizeof(z)-n, "x from");
      runOne(db, z);
      n = snprintf(z, sizeof(z), "select x");
      for(j=1; j<aDepth[k]; j++) n += snprintf(&z[n], sizeof(z)-n, "+%d", j%10);
      n += snprintf(&z[n], sizeof(z)-n, " from");
      runOne(db, z);
    }
    for(k=0; k<(int)(sizeof(aSet)/sizeof(aSet[0])); k++){
      n = snprintf(z, sizeof(z), "update t set c0=0");
      for(j=1; j<aSet[k]; j++) n += snprintf(&z[n], sizeof(z)-n, ",c%d=%d", j, j%10);
      runOne(db, z);
    }
    for(k=0; k<(int)(sizeof(aCompound)/sizeof(aCompound[0])); k++){
      n = snprintf(z, sizeof(z), "select 0");
      for(j=1; j<aCompound[k]; j++) n += snprintf(&z[n], sizeof(z)-n, j%3 ? " union all select %d" : " union select %d", j%10);
      runOne(db, z);
      n = snprintf(z, sizeof(z), "values(0)");
      for(j=1; j<aCompound[k]; j++) n += snprintf(&z[n], sizeof(z)-n, ",(%d)", j%10);
      runOne(db, z);
    }
  }
  sqlite3_mutex_leave(db->mutex);
  sqlite3_close(db);
  return 0;
}
