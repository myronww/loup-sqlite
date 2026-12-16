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
** Built with -DSQLITE_DEBUG, for sqlite3TreeView. Usage: ast > packages/sqlite/tests/data/ast.kat */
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
  sqlite3ParseObjectReset(&sParse);
}

int main(void){
  sqlite3 *db;
  size_t i;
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
