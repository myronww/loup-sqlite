/* Known-answer generator for the port's unit tests.
**
** It includes the amalgamation itself, so SQLite's internal (static) functions
** can be called directly. Each subcommand prints one known-answer file under
** packages/sqlite/tests/data/; gen.sh regenerates them all. The files are
** committed, so tests and CI never need this program.
*/
#include "sqlite3.c"
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <stdlib.h>

/* A fixed 64-bit LCG, so every run prints the same cases. */
static u64 katState = 0x9E3779B97F4A7C15ULL;
static u64 katNext(void){
  katState = katState*6364136223846793005ULL + 1442695040888963407ULL;
  return katState ^ (katState>>29);
}

static void hexOut(const u8 *p, int n){
  int i;
  for(i=0; i<n; i++) printf("%02x", p[i]);
}

/* varint: "e <value> <bytes>" for encoding, "d <9 input bytes> <n> <value> <n32> <value32>" for decoding. */
static void katVarint(void){
  u64 vals[200];
  int nVal = 0, b, i;
  vals[nVal++] = 0;
  for(b=1; b<=64; b++){
    u64 top = (b==64) ? ~(u64)0 : (((u64)1)<<b)-1;
    vals[nVal++] = top;
    if( b<64 ) vals[nVal++] = top+1;
  }
  for(i=0; i<60; i++){
    u64 v = katNext();
    vals[nVal++] = v >> (katNext()%64);
  }
  printf("# varint known answers from SQLite 3.46.0 (oracle/kat). e: value encoding varintLen; "
         "d: input n value n32 value32\n");
  for(i=0; i<nVal; i++){
    u8 buf[10];
    int n = sqlite3PutVarint(buf, vals[i]);
    /* sqlite3VarintLen() is not always n: it says 10 for values of 2^63 and up. */
    printf("e %llu ", (unsigned long long)vals[i]);
    hexOut(buf, n);
    printf(" %d\n", sqlite3VarintLen(vals[i]));
  }
  for(i=0; i<120; i++){
    u8 in[9];
    u64 v; u32 v32; int n, n32, j;
    u64 r = katNext(), r2 = katNext();
    int len = 1 + (int)(r2 % 9);
    for(j=0; j<9; j++){
      u8 x = (u8)(katNext()>>24);
      /* continuation bit set before the chosen length, clear at it */
      if( j<len-1 ) x |= 0x80; else if( j==len-1 && len<9 ) x &= 0x7f;
      in[j] = x;
    }
    (void)r;
    n = sqlite3GetVarint(in, &v);
    n32 = getVarint32(in, v32);
    printf("d "); hexOut(in, 9);
    printf(" %d %llu %d %u\n", n, (unsigned long long)v, n32, v32);
  }
}


/* Number-parsing inputs: hand-picked edge cases, then generated ones. */
static const char *azNumCase[] = {
  "", " ", "0", "-0", "+0", "00", "0.0", "-0.0", ".5", "5.", ".", "-", "+", "e5", "1e", "1e+", "1e-", "1e5x",
  "1.5e", "1.5e+", " 12 ", "12abc", "12 abc", "abc", "1.2.3", "--1", "+-1", "1e-5", "1E5", "1e+5", "1e0",
  "0x10", "0X1f", "0x", "0xg", "0x8000000000000000", "0xffffffffffffffff", "0x1ffffffffffffffff",
  "0x00000000000000000001", "0x7fffffff", "0x80000000", "0xFFFFFFFF",
  "9223372036854775807", "9223372036854775808", "-9223372036854775808", "-9223372036854775809",
  "9223372036854775809", "18446744073709551615", "18446744073709551616", "99999999999999999999",
  "00000000000000000000009223372036854775807", "922337203685477580", "9223372036854775800",
  "2147483647", "2147483648", "-2147483648", "-2147483649", "4294967296", "12345678901", "+42", "-42x",
  "18446744073709551599", "1844674407370955159", "18446744073709551599e5", "1.8446744073709551599",
  "123456789012345678901234567890", "0.000000000000000000000000000001", "1e308", "1.7976931348623157e308",
  "1.7976931348623159e308", "1e309", "1e-307", "2.2250738585072014e-308", "4.9406564584124654e-324",
  "2.4703282292062327e-324", "1e-400", "1e99999", "-1e99999", "1e-99999", "0e99999", "3.141592653589793",
  "0.1", "0.2", "0.3", "1e-300", "1e300", "123456789012345680.0", "1.5e-7", "1e15", "1e16", "1e22", "1e23",
  "9007199254740993", "9007199254740992.5", "\t\n\v\f\r 7", "7\t\n\v\f\r ", "1_000", "1,5", "١",
  0
};

static char azGen[400][64];

static int numCases(const char ***pOut){
  static const char *az[600];
  int n = 0, i;
  for(i=0; azNumCase[i]; i++) az[n++] = azNumCase[i];
  for(i=0; i<300; i++){
    char *z = azGen[i];
    int nd = 1 + (int)(katNext()%22), j, k = 0;
    if( katNext()%4==0 ) z[k++] = '-';
    for(j=0; j<nd; j++) z[k++] = '0' + (char)(katNext()%10);
    if( katNext()%2 ){
      int nf = (int)(katNext()%18);
      z[k++] = '.';
      for(j=0; j<nf; j++) z[k++] = '0' + (char)(katNext()%10);
    }
    if( katNext()%2 ){
      k += sprintf(z+k, "e%d", (int)(katNext()%700) - 350);
    }
    z[k] = 0;
    az[n++] = z;
  }
  *pOut = az;
  return n;
}

static void hexStr(const char *z, int n){ hexOut((const u8*)z, n); if( n==0 ) printf("-"); }

/* "<input hex> <enc> <rc> <double bits>" for UTF-8, UTF-16LE and UTF-16BE copies of each input. */
static void katAtoF(void){
  const char **az;
  int n = numCases(&az), i, enc;
  printf("# sqlite3AtoF known answers (oracle/kat): input-hex(utf8, '-' if empty) enc rc result-bits\n");
  for(i=0; i<n; i++){
    for(enc=1; enc<=3; enc++){
      char buf[200]; int len = (int)strlen(az[i]), j, m = 0;
      double r; u64 bits; int rc;
      if( enc==1 ){ memcpy(buf, az[i], len); m = len; }
      else for(j=0; j<len; j++){
        if( enc==2 ){ buf[m++] = az[i][j]; buf[m++] = 0; } else { buf[m++] = 0; buf[m++] = az[i][j]; }
      }
      rc = sqlite3AtoF(buf, &r, m, (u8)enc);
      memcpy(&bits, &r, 8);
      hexStr(az[i], len);
      printf(" %d %d %016llx\n", enc, rc, (unsigned long long)bits);
    }
  }
}

/* "<input hex> <enc> <rc> <value>" from sqlite3Atoi64, then "x <input hex> <rc> <value>" from
** sqlite3DecOrHexToI64 and "g <input hex> <ok> <value>" from sqlite3GetInt32. */
static void katAtoi(void){
  const char **az;
  int n = numCases(&az), i, enc;
  printf("# sqlite3Atoi64 (a), sqlite3DecOrHexToI64 (x), sqlite3GetInt32 (g) known answers (oracle/kat)\n");
  for(i=0; i<n; i++){
    int len = (int)strlen(az[i]), j, m, rc, v32 = 0;
    i64 v;
    for(enc=1; enc<=3; enc++){
      char buf[200]; m = 0;
      if( enc==1 ){ memcpy(buf, az[i], len); m = len; }
      else for(j=0; j<len; j++){
        if( enc==2 ){ buf[m++] = az[i][j]; buf[m++] = 0; } else { buf[m++] = 0; buf[m++] = az[i][j]; }
      }
      v = 0;
      rc = sqlite3Atoi64(buf, &v, m, (u8)enc);
      printf("a "); hexStr(az[i], len); printf(" %d %d %lld\n", enc, rc, (long long)v);
    }
    v = 0;
    rc = sqlite3DecOrHexToI64(az[i], &v);
    printf("x "); hexStr(az[i], len); printf(" %d %lld\n", rc, (long long)v);
    rc = sqlite3GetInt32(az[i], &v32);
    printf("g "); hexStr(az[i], len); printf(" %d %d\n", rc, v32);
  }
}

/* "<double bits> <iRound> <mxRound> <sign> <isSpecial> <n> <iDP> <digits>" from sqlite3FpDecode. */
static void katFpDecode(void){
  static const double aFixed[] = {
    0.0, 1.0, -1.0, 0.1, 0.5, 0.25, 1.5, 2.5, 9.5, 99.5, 0.05, 0.95, 123.456, 1e15, 1e16, 1e17, 1e18, 1e19,
    1e20, 1e22, 1e23, 1e100, 1e-100, 1e300, 1e-300, 1e308, 1e-307, 1e-323, 5e-324, 2.2250738585072014e-308,
    1.7976931348623157e308, 3.141592653589793, 2.718281828459045, 9.223372036854774784e18,
    9.223372036854775807e18, 18446744073709551616.0, 0.3, 2.0/3.0, 1.0/3.0, 999999999999999.9,
    9999999999999999.0, 0.000123456789, 4.35, 1.005, 2.675, 1234567.0, 9.999999999999999e22
  };
  static const int aRound[][2] = { {0,16}, {0,26}, {1,16}, {2,16}, {5,16}, {15,16}, {16,16}, {17,16},
                                   {17,26}, {20,26}, {-1,16}, {-2,16}, {-5,26}, {-20,26} };
  int i, k, nCase = 0;
  double aVal[700];
  u64 inf = 0x7ff0000000000000ULL, nan = 0x7ff8000000000000ULL, ninf = 0xfff0000000000000ULL;
  for(i=0; i<(int)(sizeof(aFixed)/sizeof(aFixed[0])); i++) aVal[nCase++] = aFixed[i];
  memcpy(&aVal[nCase++], &inf, 8); memcpy(&aVal[nCase++], &nan, 8); memcpy(&aVal[nCase++], &ninf, 8);
  aVal[nCase++] = -0.0;
  for(i=0; i<300; i++){
    u64 b = katNext();
    double r;
    memcpy(&r, &b, 8);
    if( r!=r || r-r!=0.0 ) continue;   /* NaN and infinity are covered above */
    aVal[nCase++] = r;
  }
  for(i=0; i<200; i++){
    double r = (double)(katNext()%100000000) / (double)(1 + katNext()%100000);
    aVal[nCase++] = (i&1) ? r : -r;
  }
  printf("# sqlite3FpDecode known answers (oracle/kat), 64-bit path: bits iRound mxRound sign isSpecial n iDP digits\n");
  for(i=0; i<nCase; i++){
    for(k=0; k<(int)(sizeof(aRound)/sizeof(aRound[0])); k++){
      FpDecode s;
      u64 bits;
      memcpy(&bits, &aVal[i], 8);
      sqlite3FpDecode(&s, aVal[i], aRound[k][0], aRound[k][1]);
      printf("%016llx %d %d %c %d %d %d ", (unsigned long long)bits, aRound[k][0], aRound[k][1],
             s.sign, s.isSpecial, s.n, s.iDP);
      if( s.n>0 ) printf("%.*s\n", s.n, s.z); else printf("-\n");
    }
  }
}

/* "<value> <text>" from sqlite3Int64ToText. */
static void katInt64ToText(void){
  i64 aFixed[] = { 0, 1, -1, 9, 10, -10, 99, 100, 2147483647, -2147483648LL, 4294967296LL,
                   9223372036854775807LL, -9223372036854775807LL-1, -9223372036854775807LL };
  int i;
  printf("# sqlite3Int64ToText known answers (oracle/kat): value text\n");
  for(i=0; i<(int)(sizeof(aFixed)/sizeof(aFixed[0])); i++){
    char z[30]; int n = sqlite3Int64ToText(aFixed[i], z);
    printf("%lld %s %d\n", (long long)aFixed[i], z, n);
  }
  for(i=0; i<100; i++){
    i64 v = (i64)(katNext() >> (katNext()%63));
    char z[30]; int n;
    if( i&1 ) v = -v;
    n = sqlite3Int64ToText(v, z);
    printf("%lld %s %d\n", (long long)v, z, n);
  }
}

/* "<a> <b> <add rc> <add value> <sub rc> <sub value> <mul rc> <mul value>" from sqlite3AddInt64,
** sqlite3SubInt64 and sqlite3MulInt64 (gcc's __builtin_*_overflow, which stores the wrapped result). */
static void katArith(void){
  i64 aV[80];
  int n = 0, i, j;
  i64 fixed[] = { 0, 1, -1, 2, -2, 3, 10, -10, 4294967295LL, 4294967296LL, -4294967296LL,
                  3037000499LL, 3037000500LL, -3037000500LL, 9223372036854775807LL, 9223372036854775806LL,
                  -9223372036854775807LL-1, -9223372036854775807LL, 4611686018427387904LL, -4611686018427387904LL };
  for(i=0; i<(int)(sizeof(fixed)/sizeof(fixed[0])); i++) aV[n++] = fixed[i];
  while( n<40 ){ i64 v = (i64)(katNext() >> (katNext()%63)); aV[n++] = (n&1) ? v : -v; }
  printf("# sqlite3AddInt64/SubInt64/MulInt64 known answers (oracle/kat): a b addrc add subrc sub mulrc mul\n");
  for(i=0; i<n; i++) for(j=0; j<n; j++){
    i64 a1 = aV[i], a2 = aV[i], a3 = aV[i];
    int r1 = sqlite3AddInt64(&a1, aV[j]);
    int r2 = sqlite3SubInt64(&a2, aV[j]);
    int r3 = sqlite3MulInt64(&a3, aV[j]);
    printf("%lld %lld %d %lld %d %lld %d %lld\n", (long long)aV[i], (long long)aV[j],
           r1, (long long)a1, r2, (long long)a2, r3, (long long)a3);
  }
}

/* LogEst known answers: "l <u64> <LogEst>", "a <a> <b> <LogEstAdd>", "t <LogEst> <LogEstToInt>",
** "d <double bits> <LogEstFromDouble>", "b <int> <AbsInt32>". */
static void katLogEst(void){
  int i, j;
  printf("# LogEst known answers (oracle/kat): l x LogEst; a a b LogEstAdd; t x LogEstToInt; "
         "d bits LogEstFromDouble; b x AbsInt32\n");
  for(i=0; i<300; i++){
    u64 x = i<100 ? (u64)i : (i<164 ? ((u64)1)<<(i-100) : katNext() >> (katNext()%64));
    printf("l %llu %d\n", (unsigned long long)x, sqlite3LogEst(x));
    if( i>=164 && i<228 ){ x = (((u64)1)<<(i-164)) - 1; printf("l %llu %d\n", (unsigned long long)x, sqlite3LogEst(x)); }
  }
  for(i=-20; i<=120; i+=3) for(j=-20; j<=120; j+=7){
    printf("a %d %d %d\n", i, j, sqlite3LogEstAdd((LogEst)i, (LogEst)j));
  }
  for(i=0; i<=700; i++){
    printf("t %d %llu\n", i, (unsigned long long)sqlite3LogEstToInt((LogEst)i));
  }
  {
    double ad[] = { -1.0, 0.0, 0.5, 1.0, 1.5, 2.0, 7.9, 8.0, 1000.0, 2000000000.0, 2000000001.0, 1e10,
                    1e18, 1e19, 1e100, 1e300, 1.7976931348623157e308 };
    for(i=0; i<(int)(sizeof(ad)/sizeof(ad[0])); i++){
      u64 b; memcpy(&b, &ad[i], 8);
      printf("d %016llx %d\n", (unsigned long long)b, sqlite3LogEstFromDouble(ad[i]));
    }
    for(i=0; i<60; i++){
      double r = (double)(katNext()%1000000) * (double)(1ULL<<(katNext()%50));
      u64 b; memcpy(&b, &r, 8);
      printf("d %016llx %d\n", (unsigned long long)b, sqlite3LogEstFromDouble(r));
    }
  }
  {
    int ai[] = { 0, 1, -1, 2147483647, -2147483647, (int)0x80000000, 12345, -12345 };
    for(i=0; i<(int)(sizeof(ai)/sizeof(ai[0])); i++) printf("b %d %d\n", ai[i], sqlite3AbsInt32(ai[i]));
  }
}

/* A random byte string that looks like UTF-8 or UTF-16 often enough to reach every branch. No NUL bytes. */
static int katUtfInput(u8 *z, int mode){
  int n = 0, k, len = 1 + (int)(katNext()%12);
  for(k=0; k<len; k++){
    u64 r = katNext();
    if( mode==1 ){
      switch( r%9 ){
        case 0: z[n++] = 1 + (u8)(r>>8)%0x7f; break;                       /* ASCII */
        case 1: { u32 c = 0x80 + (u32)((r>>8)%0x780);                        /* 2-byte */
                  z[n++] = 0xC0 + (c>>6); z[n++] = 0x80 + (c&0x3f); break; }
        case 2: { u32 c = 0x800 + (u32)((r>>8)%0xF800);                      /* 3-byte, surrogates too */
                  z[n++] = 0xE0 + (c>>12); z[n++] = 0x80 + ((c>>6)&0x3f); z[n++] = 0x80 + (c&0x3f); break; }
        case 3: { u32 c = 0x10000 + (u32)((r>>8)%0x100000);                  /* 4-byte */
                  z[n++] = 0xF0 + (c>>18); z[n++] = 0x80 + ((c>>12)&0x3f);
                  z[n++] = 0x80 + ((c>>6)&0x3f); z[n++] = 0x80 + (c&0x3f); break; }
        case 4: z[n++] = 0x80 + (u8)((r>>8)%0x40); break;                      /* stray continuation */
        case 5: { int m = 1 + (int)((r>>8)%7); z[n++] = 0xC0 + (u8)((r>>16)%0x40);   /* long runs */
                  while( m-- ) z[n++] = 0x80 + (u8)((r>>(20+m))%0x40); break; }
        case 6: z[n++] = 0xC0 + (u8)((r>>8)%0x40); break;                      /* truncated lead */
        case 7: z[n++] = 0xEF; z[n++] = 0xBF; z[n++] = 0xBE + (u8)((r>>8)&1); break;   /* U+FFFE/F */
        default: z[n++] = 0xC0 + (u8)((r>>8)&1); z[n++] = 0x80 + (u8)((r>>9)%0x40); break; /* overlong */
      }
    }else{
      u32 u;
      switch( r%5 ){
        case 0: u = 0xD800 + (u32)((r>>8)%0x400); break;   /* high surrogate */
        case 1: u = 0xDC00 + (u32)((r>>8)%0x400); break;   /* low surrogate */
        default: u = 1 + (u32)((r>>8)%0xFFFF); break;
      }
      if( (u&0xff)==0 ) u |= 1;
      if( (u>>8)==0 ) u |= 0x100;
      z[n++] = (u8)(u&0xff); z[n++] = (u8)(u>>8);           /* little-endian */
    }
  }
  return n;
}

/* utf.c known answers:
**   t <from> <to> <in hex> <out hex>     sqlite3VdbeMemTranslate
**   r <in hex> <c>,<consumed> ...        sqlite3Utf8Read over a NUL-terminated input
**   l <in hex> <n> <consumed> <c>        sqlite3Utf8ReadLimited
**   c <in hex> <nByte> <chars>           sqlite3Utf8CharLen
**   b <in hex, UTF-16LE> <nChar> <bytes> sqlite3Utf16ByteLen */
static void katUtf(void){
  int i, j;
  printf("# utf.c known answers (oracle/kat): t from to in out; r in c,consumed...; l in n consumed c; "
         "c in nByte chars; b in16le nChar bytes\n");
  for(i=0; i<400; i++){
    u8 in[120], cpy[120];
    int mode = (i%2) ? 1 : 2, n = katUtfInput(in, mode), from, to;
    for(from=1; from<=3; from++) for(to=1; to<=3; to++){
      Mem m;
      int len = n;
      if( from==to ) continue;
      if( from==1 && mode!=1 ) continue;
      if( from!=1 && mode!=2 ) continue;
      if( from!=1 && (i%7)==0 ) len = n-1;                 /* odd length */
      memcpy(cpy, in, n);
      if( from==3 ) for(j=0; j+1<n; j+=2){ u8 t = cpy[j]; cpy[j] = cpy[j+1]; cpy[j+1] = t; }
      memset(&m, 0, sizeof(m));
      sqlite3VdbeMemSetStr(&m, (const char*)cpy, len, (u8)from, SQLITE_TRANSIENT);
      m.n = len;
      sqlite3VdbeMemTranslate(&m, (u8)to);
      printf("t %d %d ", from, to); hexStr((const char*)cpy, len); printf(" ");
      hexStr(m.z, m.n); printf("\n");
      sqlite3VdbeMemRelease(&m);
    }
    if( mode==1 ){
      const u8 *z = in;
      in[n] = 0;
      printf("r "); hexStr((const char*)in, n);
      while( *z ){
        const u8 *z0 = z;
        u32 c = sqlite3Utf8Read(&z);
        printf(" %u,%d", c, (int)(z-z0));
      }
      printf("\n");
      for(j=1; j<=6 && j<=n; j++){
        u32 c; int k = sqlite3Utf8ReadLimited(in, j, &c);
        printf("l "); hexStr((const char*)in, n); printf(" %d %d %u\n", j, k, c);
      }
      for(j=-1; j<=n; j+=3){
        printf("c "); hexStr((const char*)in, n); printf(" %d %d\n", j, sqlite3Utf8CharLen((const char*)in, j));
      }
    }else{
      in[n] = 0; in[n+1] = 0;
      /* Only nChar values the input holds: sqlite3Utf16ByteLen requires at least nChar characters. */
      for(j=0; j<=n/2; j++){
        int nb = sqlite3Utf16ByteLen(in, j);
        if( nb>n ) break;
        if( j>0 && j<n/2 && (j%3)!=0 ) continue;
        printf("b "); hexStr((const char*)in, n); printf(" %d %d\n", j, nb);
      }
    }
  }
}

/* "s <seed>" sets SQLITE_TESTCTRL_PRNG_SEED (which also resets the generator), then "r <N> <hex>" lines are
** successive sqlite3_randomness(N) outputs, and "z" marks a sqlite3_randomness(0, 0) reset. */
static void katRandom(void){
  static const int aSeed[] = { 1, 2, 12345, -1, 0x7fffffff };
  static const int aN[] = { 1, 2, 3, 5, 8, 13, 21, 34, 55, 64, 65, 100, 7, 128, 1, 63 };
  int i, k;
  printf("# sqlite3_randomness known answers (oracle/kat): s seed; r N bytes; z reset\n");
  for(i=0; i<(int)(sizeof(aSeed)/sizeof(aSeed[0])); i++){
    sqlite3_test_control(SQLITE_TESTCTRL_PRNG_SEED, aSeed[i], (sqlite3*)0);
    printf("s %d\n", aSeed[i]);
    for(k=0; k<(int)(sizeof(aN)/sizeof(aN[0])); k++){
      u8 buf[200];
      if( k==9 ){ sqlite3_randomness(0, 0); printf("z\n"); }
      sqlite3_randomness(aN[k], buf);
      printf("r %d ", aN[k]); hexOut(buf, aN[k]); printf("\n");
    }
  }
}

/* Hash table known answers. "h <key> <strHash>" for strHash; then operations on one table:
** "i <key> <data> <old>" sqlite3HashInsert (data 0 deletes), "f <key> <data>" sqlite3HashFind,
** "o <htsize> <count> <key>:<data> ..." the iteration order (sqliteHashFirst/Next). Data are small integers. */
static void katHash(void){
  static const char *azWord[] = { "main", "temp", "sqlite_master", "sqlite_schema", "t1", "T1", "users",
    "Users", "orders", "idx_orders_date", "x", "y", "z", "a_very_long_table_name_with_many_characters", "", "\xc3\xa9t\xc3\xa9",
    "\xc3\x89T\xc3\x89", "abc", "ABC", "AbC", "sqlite_sequence", "sqlite_stat1", "trig", "view1" };
  int nWord = (int)(sizeof(azWord)/sizeof(azWord[0])), i, k;
  static char azKey[400][24];
  Hash h;
  printf("# hash.c known answers (oracle/kat): h key strHash; i key data old; f key data; o htsize count key:data...\n");
  for(i=0; i<nWord; i++){ printf("h "); hexStr(azWord[i], (int)strlen(azWord[i])); printf(" %u\n", strHash(azWord[i])); }
  for(i=0; i<400; i++){
    if( i<nWord ) strcpy(azKey[i], azWord[i]);
    else sprintf(azKey[i], "%c%x", 'a' + (int)(katNext()%26), (unsigned)(katNext()%5000));
  }
  sqlite3HashInit(&h);
  for(k=0; k<1500; k++){
    u64 r = katNext();
    const char *zKey = azKey[(r>>8) % ((k<600) ? 400 : 60)];
    int op = (int)(r%10);
    if( op<6 ){
      intptr_t d = (op<5) ? (intptr_t)(1 + (r>>32)%1000) : 0;   /* about 1 in 6 inserts deletes */
      void *old = sqlite3HashInsert(&h, zKey, (void*)d);
      printf("i "); hexStr(zKey, (int)strlen(zKey)); printf(" %d %d\n", (int)d, (int)(intptr_t)old);
    }else if( op<9 ){
      void *v = sqlite3HashFind(&h, zKey);
      printf("f "); hexStr(zKey, (int)strlen(zKey)); printf(" %d\n", (int)(intptr_t)v);
    }else{
      HashElem *e;
      printf("o %u %u", h.htsize, h.count);
      for(e=sqliteHashFirst(&h); e; e=sqliteHashNext(e)){
        printf(" "); hexStr(e->pKey, (int)strlen(e->pKey));
        printf(":%d", (int)(intptr_t)sqliteHashData(e));
      }
      printf("\n");
    }
  }
  sqlite3HashClear(&h);
}

/* "n <i> <name>" from sqlite3_keyword_name, then "k <hex> <code>" from sqlite3KeywordCode for each keyword in
** upper, lower and mixed case, its near misses, and generated identifiers. */
static void katKeyword(void){
  int i, j;
  printf("# keyword hash known answers (oracle/kat): n i name; k identifier-hex token-code\n");
  for(i=0; i<sqlite3_keyword_count(); i++){
    const char *z; int n;
    sqlite3_keyword_name(i, &z, &n);
    printf("n %d %.*s\n", i, n, z);
  }
  for(i=0; i<sqlite3_keyword_count(); i++){
    const char *z; int n, v;
    char buf[40];
    sqlite3_keyword_name(i, &z, &n);
    for(v=0; v<6; v++){
      int m = n;
      memcpy(buf, z, n);
      if( v==1 ) for(j=0; j<n; j++) buf[j] = (char)sqlite3Tolower(buf[j]);
      if( v==2 ) for(j=0; j<n; j+=2) buf[j] = (char)sqlite3Tolower(buf[j]);
      if( v==3 ){ buf[m++] = 'S'; }
      if( v==4 ){ if( m>1 ) m--; }
      if( v==5 ){ buf[n-1] ^= 0x01; }
      printf("k "); hexStr(buf, m); printf(" %d\n", sqlite3KeywordCode((const u8*)buf, m));
    }
  }
  for(i=0; i<300; i++){
    char buf[20]; int n = 1 + (int)(katNext()%9);
    for(j=0; j<n; j++){
      u64 r = katNext();
      buf[j] = (r%13==0) ? (char)(0x80 + r%0x80) : (char)('A' + (r>>8)%26 + ((r>>16)%2)*32);
    }
    printf("k "); hexStr(buf, n); printf(" %d\n", sqlite3KeywordCode((const u8*)buf, n));
  }
}

/* Bitvec known answers, one table per "c <sz>": "+ i" sqlite3BitvecSet, "- i" sqlite3BitvecClear, "t i r"
** sqlite3BitvecTest, "x iDivisor nSet" the root's shape, "d count fnv" over Test(1..sz) when sz<=300000 (FNV-1a
** of the set indices as decimal text, each followed by a space). "b sz rc op..." sqlite3BitvecBuiltinTest with
** the PRNG seeded 1. */
static void katBitvecDigest(Bitvec *p, u32 sz){
  u32 i, n = 0;
  u64 h = 0xcbf29ce484222325ULL;
  char buf[16];
  for(i=1; i<=sz; i++){
    if( sqlite3BitvecTest(p, i) ){
      int k, m = snprintf(buf, sizeof(buf), "%u ", i);
      n++;
      for(k=0; k<m; k++){ h ^= (u8)buf[k]; h *= 0x100000001b3ULL; }
    }
  }
  printf("d %u %llu\n", n, (unsigned long long)h);
}
static void katBitvec(void){
  static const u32 aSz[] = { 100, 3968, 3969, 4000, 20000, 300000, 4000000000u };
  static const int aOps[] = { 150, 400, 400, 300, 900, 1200, 900 };
  static const int aProg[][12] = {
    { 400, 1, 400, 1, 1, 0 }, { 4000, 1, 4000, 1, 1, 0 }, { 40000, 1, 40000, 1, 1, 0 },
    { 400, 1, 400, 1, 1, 2, 400, 1, 1, 0 }, { 5000, 3, 20, 4, 0 }, { 40000, 1, 300, 1, 1, 2, 100, 3, 3, 0 },
    { 5000, 5, 100, 1, 1, 3, 200, 0 }, { 4000, 1, 4000, 1, 1, 2, 4000, 1, 1, 0 },
  };
  u8 tmp[BITVEC_SZ];
  int c, k;
  printf("# bitvec.c known answers (oracle/kat): c sz; + i; - i; t i r; x iDivisor nSet; d count fnv; b sz rc op...\n");
  for(c=0; c<(int)(sizeof(aSz)/sizeof(aSz[0])); c++){
    u32 sz = aSz[c];
    sqlite3_int64 base = sqlite3_memory_used();
    Bitvec *p = sqlite3BitvecCreate(sz);
    u32 aSeen[1500]; int nSeen = 0;
    printf("c %u\n", sz);
    for(k=0; k<aOps[c]; k++){
      u64 r = katNext();
      u32 i;
      if( (r%4)==0 && nSeen>0 ) i = aSeen[(r>>8)%nSeen];
      else if( (r%4)==1 ) i = 1 + (u32)((r>>16)%(sz<200 ? sz : 200));
      else i = 1 + (u32)((r>>16)%sz);
      if( ((r>>40)%5)<4 ){
        sqlite3BitvecSet(p, i); printf("+ %u\n", i);
        if( nSeen<1500 ) aSeen[nSeen++] = i;
      }else{
        sqlite3BitvecClear(p, i, tmp); printf("- %u\n", i);
      }
      if( (k%50)==49 ) printf("x %u %u %lld\n", p->iDivisor, p->nSet, sqlite3_memory_used()-base);
    }
    for(k=0; k<nSeen; k+=3){ printf("t %u %d\n", aSeen[k], sqlite3BitvecTest(p, aSeen[k])); }
    for(k=0; k<60; k++){ u32 i = 1 + (u32)(katNext()%sz); printf("t %u %d\n", i, sqlite3BitvecTest(p, i)); }
    printf("t 0 %d\nt %u %d\n", sqlite3BitvecTest(p, 0), sz, sqlite3BitvecTest(p, sz));
    printf("x %u %u %lld\n", p->iDivisor, p->nSet, sqlite3_memory_used()-base);
    if( sz<=300000 ) katBitvecDigest(p, sz);
    sqlite3BitvecDestroy(p);
    printf("m %lld\n", sqlite3_memory_used()-base);
  }
  for(c=0; c<(int)(sizeof(aProg)/sizeof(aProg[0])); c++){
    int aOp[12], n = 0, rc;
    while( aProg[c][1+n]!=0 || n==0 ){ n++; if( 1+n>=12 ) break; }
    memcpy(aOp, &aProg[c][1], sizeof(int)*11);
    aOp[11] = 0;
    sqlite3_test_control(SQLITE_TESTCTRL_PRNG_SEED, 1, (sqlite3*)0);   /* not 0: seed 0 means OS randomness */
    rc = sqlite3BitvecBuiltinTest(aProg[c][0], aOp);
    printf("b %d %d", aProg[c][0], rc);
    for(k=1; k<12 && aProg[c][k]; k++) printf(" %d", aProg[c][k]);
    printf("\n");
  }
  /* Allocations that fail. "> new sz", "> setn n first step" (sets until one fails), "> t v", "> x",
  ** "> heaplimit n" (bytes above the memory in use; 0 for none), "> free"; each answered by a "<" line. */
  {
    static const char *azCmd[] = {
      "heaplimit 100", "new 5000", "heaplimit 0", "x",
      "new 4000000", "setn 62 1 1", "x", "heaplimit 100", "setn 200 63 1", "x", "t 1", "t 62", "t 63", "heaplimit 0",
      "setn 200 63 1", "x", "t 63", "free",
      "new 4000000", "setn 62 1 1", "heaplimit 600", "setn 200 63 1", "x", "t 1", "t 62", "t 63", "heaplimit 0",
      "setn 3 1 1", "x", "t 1", "t 2", "t 4", "free",
      "new 4000000", "setn 62 1 64517", "heaplimit 1100", "setn 200 63 1", "x", "t 1", "t 64518", "t 63",
      "heaplimit 0", "free",
      "new 4000000", "setn 400 1 9973", "x", "heaplimit 100", "setn 400 30 9967", "x", "heaplimit 0", "free",
    };
    Bitvec *p = 0;
    sqlite3_int64 base = sqlite3_memory_used();
    for(c=0; c<(int)(sizeof(azCmd)/sizeof(azCmd[0])); c++){
      int a = 0, b = 0, d = 0;
      char zCmd[32];
      sscanf(azCmd[c], "%31s %d %d %d", zCmd, &a, &b, &d);
      printf("> %s\n", azCmd[c]);
      if( strcmp(zCmd, "new")==0 ){
        p = sqlite3BitvecCreate((u32)a);
        printf("< new %d %lld\n", p!=0, sqlite3_memory_used()-base);
      }else if( strcmp(zCmd, "setn")==0 ){
        int rc = 0;
        for(k=0; k<a && rc==0; k++) rc = sqlite3BitvecSet(p, (u32)(b + k*d));
        printf("< setn %d %d\n", k, rc);
      }else if( strcmp(zCmd, "t")==0 ){
        printf("< t %d\n", sqlite3BitvecTest(p, (u32)a));
      }else if( strcmp(zCmd, "x")==0 ){
        if( p ) printf("< x %u %u %lld\n", p->iDivisor, p->nSet, sqlite3_memory_used()-base);
        else printf("< x none %lld\n", sqlite3_memory_used()-base);
      }else if( strcmp(zCmd, "heaplimit")==0 ){
        sqlite3_hard_heap_limit64(a>0 ? sqlite3_memory_used()+a : 0);
      }else if( strcmp(zCmd, "free")==0 ){
        sqlite3BitvecDestroy(p);
        p = 0;
        printf("< free %lld\n", sqlite3_memory_used()-base);
      }
    }
  }
}

/* RowSet known answers. "n" a new RowSet; "+ v" sqlite3RowSetInsert; "t batch v r" sqlite3RowSetTest;
** "r v" a value from sqlite3RowSetNext, "e" its end. */
static void katRowSet(void){
  sqlite3 *db;
  int c, k;
  sqlite3_open(":memory:", &db);
  printf("# rowset.c known answers (oracle/kat): n; + v; t batch v r; r v; e\n");
  /* insert then read back: sorted runs, reversed, random with duplicates, negative and extreme rowids */
  for(c=0; c<8; c++){
    RowSet *p = sqlite3RowSetInit(db);
    int nIns = (c==0) ? 0 : (c<3 ? 20 : 300);
    int round;
    printf("n\n");
    for(round=0; round<2; round++){
      i64 v;
      for(k=0; k<nIns; k++){
        u64 r = katNext();
        switch( c ){
          case 1: v = k*3; break;
          case 2: v = 100 - k; break;
          case 3: v = (i64)(r%50); break;
          case 4: v = (i64)(r%100000) - 50000; break;
          case 5: v = (k%7==0) ? (i64)(r%2==0 ? LARGEST_INT64 : SMALLEST_INT64) : (i64)r; break;
          case 6: v = (k<150) ? k : 1000 - k; break;
          default: v = (i64)(r%1000); break;
        }
        sqlite3RowSetInsert(p, v);
        printf("+ %lld\n", v);
      }
      while( sqlite3RowSetNext(p, &v) ){ printf("r %lld\n", v); }
      printf("e\n");
    }
    sqlite3RowSetDelete(p);
  }
  /* test and insert, as OP_RowSetTest: batches change, values repeat */
  for(c=0; c<4; c++){
    RowSet *p = sqlite3RowSetInit(db);
    int batch = 0;
    int nOps = (c==0) ? 60 : 700;
    printf("n\n");
    for(k=0; k<nOps; k++){
      u64 r = katNext();
      i64 v = (c==3) ? (i64)(r%5000) : (i64)(r%(c==1 ? 40 : 400));
      if( (r>>32)%(c==2 ? 3 : 25)==0 ) batch++;
      printf("t %d %lld %d\n", batch, v, sqlite3RowSetTest(p, batch, v));
      if( (r>>40)%4!=0 ){ sqlite3RowSetInsert(p, v); printf("+ %lld\n", v); }
    }
    sqlite3RowSetDelete(p);
  }
  sqlite3_close(db);
}

/* sqlite3_complete and the string helpers. "c hex r" sqlite3_complete; "w hex r" sqlite3_complete16 on the
** UTF-16LE of the same text; "q hex out" sqlite3Dequote; "k hex n off" sqlite3DequoteToken (new length and
** offset); "u hex ok v" sqlite3GetUInt32; "x hex blob" sqlite3HexToBlob; "l hex n" sqlite3Strlen30. Hex of an
** empty string is "-". */
static void hexOrDash(const char *z, int n){
  if( n==0 ) printf("-"); else hexStr(z, n);
}
static void katComplete(void){
  static const char *azPiece[] = { ";", " ", "\n", "\t", "\r\f", "--c\n", "--c", "-", "/", "/*x*/", "/*x;*/", "/*x",
    "[a;]", "[a", "'s;'", "'s", "\"d\"", "\"d", "`g;`", "create", "CREATE", "Create", "temp", "TEMPORARY", "trigger",
    "TRIGGER", "end", "END", "explain", "EXPLAIN", "select", "x", "t1", "1", "begin", "tr", "creates", "ende",
    "\xc3\xa9", "_", "(", ")", "*", "on", "for", "each", "row", "insert", "into", "values", "case", "when", "then",
    "e", "c", "t", "create trigger", "CREATE TEMP TRIGGER", "create temporary trigger", "explain create trigger",
    "begin select 1;", "end;", "end", "; end" };
  static const char *azSql[] = {
    "", ";", "select 1", "select 1;", "select 1; ", "select 1;--x", "select 1;--x\n", "select 1 /* ; */",
    "CREATE TRIGGER t AFTER INSERT ON x BEGIN SELECT 1; END;", "CREATE TRIGGER t AFTER INSERT ON x BEGIN SELECT 1; END",
    "CREATE TRIGGER t AFTER INSERT ON x BEGIN SELECT 1;", "create temp trigger t before delete on x begin delete from y; end ;",
    "EXPLAIN CREATE TRIGGER t AFTER INSERT ON x BEGIN SELECT 1; END;", "explain select 1;", "create table t(x);",
    "CREATE TRIGGER t AFTER INSERT ON x BEGIN SELECT CASE WHEN 1 THEN 2 END; END;", "create trigger end;",
    "select 'abc;", "select \"a;\";", "select [a;b];", "select `a;`;", "/* only a comment */", "-- just\n;",
    "create temporary table t(x); create trigger r after update on t begin select 1; end;", ";;;",
    "CREATE TEMP TRIGGER t AFTER INSERT ON x BEGIN SELECT 1;", "create temporary trigger t after insert on x begin select 1;",
    "create temp temp trigger t begin select 1;", "explain create temp trigger t begin select 1;",
    "explain explain select 1;", "create temp table t(x);", "create trigger t begin select 1; end; select 2;",
    "create trigger t begin select 1; end end;", "create trigger t begin select 1; end x;" };
  int nPiece = (int)(sizeof(azPiece)/sizeof(azPiece[0]));
  int i, k;
  printf("# sqlite3_complete and string helper known answers (oracle/kat): c hex r; w hex r; q hex out; "
         "k hex n off; u hex ok v; x hex blob; l hex n\n");
  for(i=0; i<(int)(sizeof(azSql)/sizeof(azSql[0])) + 1500; i++){
    char z[400];
    int n = 0;
    if( i<(int)(sizeof(azSql)/sizeof(azSql[0])) ){
      n = (int)strlen(azSql[i]); memcpy(z, azSql[i], n);
    }else{
      int nP = 1 + (int)(katNext()%12);
      for(k=0; k<nP; k++){
        const char *zP = azPiece[katNext()%nPiece];
        int m = (int)strlen(zP);
        memcpy(&z[n], zP, m); n += m;
        if( katNext()%3==0 ) z[n++] = ' ';
      }
      if( katNext()%2==0 ) z[n++] = ';';   /* about half end in a semicolon */
    }
    z[n] = 0;
    printf("c "); hexOrDash(z, n); printf(" %d\n", sqlite3_complete(z));
    if( i%5==0 ){
      u16 w[800];
      int nw = 0, j = 0;
      while( j<n ){
        u32 c = (u8)z[j++];
        if( c>=0xc0 ){ c = (c==0xc3) ? (0xc0 | ((u8)z[j++] & 0x3f)) : c; }
        w[nw++] = (u16)c;
      }
      w[nw] = 0;
      printf("w "); hexOrDash(z, n); printf(" %d\n", sqlite3_complete16(w));
    }
  }
  {
    static const char *azQ[] = { "abc", "'abc'", "'a''b'", "\"x\"\"y\"", "[a]]b]", "`g``h`", "'unterminated", "''",
      "\"\"", "[]", "'a'b'", "[a''b]", "'it''s'", "\"\"\"\"", "x'41'", "'\xc3\xa9'" };
    for(i=0; i<(int)(sizeof(azQ)/sizeof(azQ[0])); i++){
      char z[40]; Token t;
      strcpy(z, azQ[i]);
      if( i!=6 ){   /* sqlite3Dequote needs the closing quote */
        sqlite3Dequote(z);
        printf("q "); hexOrDash(azQ[i], (int)strlen(azQ[i])); printf(" "); hexOrDash(z, (int)strlen(z)); printf("\n");
      }
      t.z = azQ[i]; t.n = (unsigned)strlen(azQ[i]);
      sqlite3DequoteToken(&t);
      printf("k "); hexOrDash(azQ[i], (int)strlen(azQ[i])); printf(" %u %d\n", t.n, (int)(t.z - azQ[i]));
    }
  }
  {
    static const char *azU[] = { "0", "1", "42", "4294967295", "4294967296", "4294967297", "99999999999", "", "12a",
      "-1", " 1", "007", "18446744073709551616", "4294967296000" };
    for(i=0; i<(int)(sizeof(azU)/sizeof(azU[0])) + 200; i++){
      char z[24]; u32 v = 7; int ok;
      if( i<(int)(sizeof(azU)/sizeof(azU[0])) ) strcpy(z, azU[i]);
      else snprintf(z, sizeof(z), "%llu", (unsigned long long)(katNext() >> (katNext()%64)));
      ok = sqlite3GetUInt32(z, &v);
      printf("u "); hexOrDash(z, (int)strlen(z)); printf(" %d %u\n", ok, v);
    }
  }
  sqlite3 *db;
  sqlite3_open(":memory:", &db);   /* sqlite3HexToBlob allocates from a connection */
  for(i=0; i<100; i++){
    char z[64]; int n = (int)(katNext()%30), j; u8 *b;
    for(j=0; j<n; j++) z[j] = "0123456789abcdefABCDEF"[katNext()%22];
    z[n] = 0;
    b = sqlite3HexToBlob(db, z, n);
    printf("x "); hexOrDash(z, n); printf(" "); hexOrDash((char*)b, n/2); printf("\n");
    sqlite3DbFree(db, b);
  }
  sqlite3_close(db);
  {
    static const char *azL[] = { "", "a", "hello", "\xc3\xa9t\xc3\xa9" };
    for(i=0; i<4; i++){ printf("l "); hexOrDash(azL[i], (int)strlen(azL[i])); printf(" %d\n", sqlite3Strlen30(azL[i])); }
  }
}

/* printf known answers. Arguments are written k:value with k one of i (C int), l (i64), f (double, as its 64-bit
** pattern in hex), s (text, hex, "-" for empty), n (NULL text); for the SQL function, i is an INTEGER, f a REAL,
** s a TEXT and n a NULL. "m fmt args = out" sqlite3_mprintf; "s size fmt args = out" sqlite3_snprintf; "p fmt
** args = out" SELECT printf(fmt, args). fmt and out are hex ("-" for empty); out is "NULL" for a NULL result. */
typedef struct KatArg { char k; long long i; double f; const char *s; } KatArg;
static void katArgOut(const KatArg *a){
  if( a->k=='f' ){ u64 b; memcpy(&b, &a->f, 8); printf(" f:%016llx", (unsigned long long)b); }
  else if( a->k=='s' ){ printf(" s:"); hexOrDash(a->s, (int)strlen(a->s)); }
  else if( a->k=='n' ) printf(" n");
  else printf(" %c:%lld", a->k, a->i);
}
#define KA(a) ((a).k=='f' ? 0 : 0)
/* Calls F(fmt, ...) with the arguments: up to two star ints, then at most one value. */
#define KAT_DISPATCH(CALL) \
  switch( nStar*8 + (nArg>nStar ? (aArg[nStar].k=='i' ? 1 : aArg[nStar].k=='l' ? 2 : aArg[nStar].k=='f' ? 3 : 4) : 0) ){ \
    case 0: CALL(); break; \
    case 1: CALL(, (int)aArg[0].i); break; \
    case 2: CALL(, aArg[0].i); break; \
    case 3: CALL(, aArg[0].f); break; \
    case 4: CALL(, aArg[0].s); break; \
    case 8: CALL(, (int)aArg[0].i); break; \
    case 9: CALL(, (int)aArg[0].i, (int)aArg[1].i); break; \
    case 10: CALL(, (int)aArg[0].i, aArg[1].i); break; \
    case 11: CALL(, (int)aArg[0].i, aArg[1].f); break; \
    case 12: CALL(, (int)aArg[0].i, aArg[1].s); break; \
    case 16: CALL(, (int)aArg[0].i, (int)aArg[1].i); break; \
    case 17: CALL(, (int)aArg[0].i, (int)aArg[1].i, (int)aArg[2].i); break; \
    case 18: CALL(, (int)aArg[0].i, (int)aArg[1].i, aArg[2].i); break; \
    case 19: CALL(, (int)aArg[0].i, (int)aArg[1].i, aArg[2].f); break; \
    case 20: CALL(, (int)aArg[0].i, (int)aArg[1].i, aArg[2].s); break; \
  }
static const char *katStrings[] = { "", "abc", "it's", "a\"b\"c", "h\xc3\xa9llo w\xc3\xb6rld", "\xe2\x82\xac\xf0\x9f\x98\x80x",
  "O'Reilly''s", "0123456789012345678901234567890123456789012345678901234567890123456789extra", "%d", "NUL" };
static double katDouble(void){
  static const double aD[] = { 0.0, -0.0, 1.0, -1.0, 0.1, 0.5, 1.5, 2.5, 123.456, -123.456, 1e-5, 9.9999e-5, 1e100,
    1e-300, 3.141592653589793, 1e15, 1e16, 1e17, 123456789012345678.0, 0.000123456, 99.995, 0.05, 5e-324,
    1.7976931348623157e308, 1e22, 4503599627370496.5, 0.3 };
  u64 r = katNext();
  if( r%8==0 ){ u64 b = katNext(); double d; memcpy(&d, &b, 8); if( d!=d ) d = 1.25; return d; }
  if( r%8==1 ){ return ((double)(i64)katNext()) / (double)(1 + katNext()%100000); }
  if( r%31==2 ){ return (r%2) ? 1.0/0.0 : -1.0/0.0; }
  if( r%37==3 ){ return 0.0/0.0; }
  return aD[(r>>8)%(sizeof(aD)/sizeof(aD[0]))];
}
static void katPrintfCase(int mode, int size, sqlite3 *db){
  static const char *azConv = "dixXoucsqQwfeEgG%r";
  char fmt[80];
  int n = 0, nStar = 0, nArg = 0, k;
  KatArg aArg[3];
  char conv = azConv[katNext()%strlen(azConv)];
  const char *zFlags = "-+ #!0,";
  if( katNext()%3==0 ) fmt[n++] = 'a';
  fmt[n++] = '%';
  for(k=0; k<7; k++) if( katNext()%7==0 ) fmt[n++] = zFlags[k];
  switch( katNext()%6 ){
    case 0: case 1: break;
    case 2: n += sprintf(&fmt[n], "%d", (int)(1 + katNext()%25)); break;
    case 3: n += sprintf(&fmt[n], "%d", (int)(1 + katNext()%9)); break;
    case 4: fmt[n++] = '*'; nStar++; break;
    default: n += sprintf(&fmt[n], "0%d", (int)(katNext()%12)); break;
  }
  switch( katNext()%7 ){
    case 0: case 1: case 2: break;
    case 3: n += sprintf(&fmt[n], ".%d", (int)(katNext()%22)); break;
    case 4: fmt[n++] = '.'; break;
    case 5: fmt[n++] = '.'; fmt[n++] = '*'; nStar++; break;
    default: n += sprintf(&fmt[n], ".%d", (int)(katNext()%4)); break;
  }
  if( strchr("dixXour", conv) && mode!=2 ){
    int r = (int)(katNext()%3);
    if( r==1 ) fmt[n++] = 'l';
    if( r==2 ){ fmt[n++] = 'l'; fmt[n++] = 'l'; }
  }
  fmt[n++] = conv;
  if( katNext()%3==0 ) fmt[n++] = 'z';
  fmt[n] = 0;
  for(k=0; k<nStar; k++){
    u64 r = katNext();
    aArg[nArg].k = 'i';
    aArg[nArg].i = (r%10==0) ? -(long long)(r>>8)%40 : (long long)((r>>8)%30);
    nArg++;
  }
  if( conv!='%' ){
    KatArg *a = &aArg[nArg++];
    u64 r = katNext();
    int isLong = strstr(fmt, "l")!=0;
    if( mode==2 ){
      /* SQL function: any type for any conversion */
      switch( r%9 ){
        case 0: case 1: a->k = 'i'; a->i = (long long)(i64)katNext() >> (katNext()%64); break;
        case 2: case 3: a->k = 'f'; a->f = katDouble();
          if( a->f!=a->f ){ a->k = 'n'; a->s = 0; }   /* sqlite3_bind_double stores NaN as NULL */
          break;
        case 4: a->k = 'n'; a->s = 0; break;
        default: a->k = 's'; a->s = katStrings[katNext()%(sizeof(katStrings)/sizeof(katStrings[0]))];
          if( r%9==8 ){ static const char *az[] = { "12", "-7.5e3", "12abc", " 42 ", "0x1F", "1e400", "" };
                        a->s = az[katNext()%7]; }
          break;
      }
    }else if( strchr("dixXour", conv) ){
      i64 v = (i64)katNext();
      int sh = (int)(katNext()%64);
      v = (r%5==0) ? (i64)(r%3)-1 : (v >> sh);
      if( r%17==1 ) v = SMALLEST_INT64;
      if( isLong ){ a->k = 'l'; a->i = v; }else{ a->k = 'i'; a->i = (int)v; }
    }else if( conv=='c' ){
      static const unsigned aC[] = { 'A', 'z', ' ', 0xe9, 0x20ac, 0x1f600, 0x7ff, 0x800, 0xffff, 0x10000, '\'' };
      a->k = 'i'; a->i = aC[r%(sizeof(aC)/sizeof(aC[0]))];
    }else if( strchr("sqQw", conv) ){
      if( r%7==0 ){ a->k = 'n'; a->s = 0; }else{ a->k = 's'; a->s = katStrings[r%(sizeof(katStrings)/sizeof(katStrings[0]))]; }
    }else{
      a->k = 'f'; a->f = katDouble();
    }
  }
  if( mode==0 ){
    char *z;
#define CALLM(...) z = sqlite3_mprintf(fmt __VA_ARGS__)
    KAT_DISPATCH(CALLM)
    printf("m "); hexOrDash(fmt, n);
    for(k=0; k<nArg; k++) katArgOut(&aArg[k]);
    printf(" = ");
    if( z ){ hexOrDash(z, (int)strlen(z)); }else{ printf("NULL"); }
    printf("\n");
    sqlite3_free(z);
  }else if( mode==1 ){
    char buf[200];
    memset(buf, 0, sizeof(buf));
#define CALLS(...) sqlite3_snprintf(size, buf, fmt __VA_ARGS__)
    KAT_DISPATCH(CALLS)
    printf("s %d ", size); hexOrDash(fmt, n);
    for(k=0; k<nArg; k++) katArgOut(&aArg[k]);
    printf(" = "); hexOrDash(buf, (int)strlen(buf)); printf("\n");
  }else{
    char zSql[80];
    sqlite3_stmt *pStmt;
    int nUse = nArg - (katNext()%11==0 && nArg>0 ? 1 : 0);   /* now and then an argument is missing */
    int m = sprintf(zSql, "SELECT printf(?1");
    for(k=0; k<nUse; k++) m += sprintf(&zSql[m], ", ?%d", k+2);
    sprintf(&zSql[m], ")");
    sqlite3_prepare_v2(db, zSql, -1, &pStmt, 0);
    sqlite3_bind_text(pStmt, 1, fmt, n, SQLITE_STATIC);
    for(k=0; k<nUse; k++){
      KatArg *a = &aArg[k];
      if( a->k=='i' || a->k=='l' ) sqlite3_bind_int64(pStmt, k+2, a->i);
      else if( a->k=='f' ) sqlite3_bind_double(pStmt, k+2, a->f);
      else if( a->k=='s' ) sqlite3_bind_text(pStmt, k+2, a->s, -1, SQLITE_STATIC);
      else sqlite3_bind_null(pStmt, k+2);
    }
    printf("p "); hexOrDash(fmt, n);
    for(k=0; k<nUse; k++) katArgOut(&aArg[k]);
    printf(" = ");
    if( sqlite3_step(pStmt)==SQLITE_ROW && sqlite3_column_type(pStmt, 0)!=SQLITE_NULL ){
      hexOrDash((const char*)sqlite3_column_text(pStmt, 0), sqlite3_column_bytes(pStmt, 0));
    }else{
      printf("NULL");
    }
    printf("\n");
    sqlite3_finalize(pStmt);
  }
}
static void katPrintf(void){
  static const char *azFixed[] = { "", "plain", "%", "a%", "%%", "%5%", "%y", "a%yb", "%5", "%l", "%lld", "%.", "%-5.3c",
    "%5.3c", "%.3c", "%!.3s", "%!5s", "%!-5s|", "%,d", "%,.20d", "%r", "%#x", "%#o", "%#X", "%+.3e", "% g", "%#g", "%!g",
    "%!.20e", "%010.3f", "%-010.3f|", "%,f", "%,.2f", "%.0f", "%#.0f", "%.0e", "%#.0e", "%g", "%G", "%E", "%.999999999d",
    "%2000000000d", "%1100000000f", "%.40d", "%,.40d", "%.40f", "%q", "%Q", "%w", "%.3q", "%!.3q", "%.0Q", "%c", "%5c",
    "%-5c|", "%.5c", "%,lld", "%llx", "%llo", "%lld", "%llu", "%llr", "%li", "%-+8.3d|", "%08.3d", "% 08d", "%+08d" };
  sqlite3 *db;
  int i, k;
  sqlite3_open(":memory:", &db);
  printf("# printf known answers (oracle/kat): m fmt args = out; s size fmt args = out; p fmt args = out. Arguments\n"
         "# i:int l:i64 f:double-bits s:text-hex n:NULL; fmt and texts are hex, - for empty; out NULL for a NULL result\n");
  /* fixed formats with each kind of argument that fits */
  for(i=0; i<(int)(sizeof(azFixed)/sizeof(azFixed[0])); i++){
    const char *f = azFixed[i];
    int n = (int)strlen(f);
    char last = n ? f[n-1] : 0;
    char *z = 0;
    if( last=='|' ) last = f[n-2];
    if( strchr("sqQw", last) && last ){
      for(k=0; k<(int)(sizeof(katStrings)/sizeof(katStrings[0])); k++){
        z = sqlite3_mprintf(f, katStrings[k]);
        printf("m "); hexOrDash(f, n); printf(" s:"); hexOrDash(katStrings[k], (int)strlen(katStrings[k]));
        printf(" = "); if( z ) hexOrDash(z, (int)strlen(z)); else printf("NULL"); printf("\n"); sqlite3_free(z);
      }
      z = sqlite3_mprintf(f, (char*)0);
      printf("m "); hexOrDash(f, n); printf(" n = "); if( z ) hexOrDash(z, (int)strlen(z)); else printf("NULL");
      printf("\n"); sqlite3_free(z);
    }else if( strchr("efgEG", last) && last ){
      static const double aF[] = { 0.0, 1.0, -2.5, 123456.789, 1e-7, 1e300, 0.1, 99.5 };
      for(k=0; k<8; k++){
        u64 b; memcpy(&b, &aF[k], 8);
        z = sqlite3_mprintf(f, aF[k]);
        printf("m "); hexOrDash(f, n); printf(" f:%016llx = ", (unsigned long long)b);
        if( z ) hexOrDash(z, (int)strlen(z)); else printf("NULL"); printf("\n"); sqlite3_free(z);
      }
    }else if( strchr("dixoXurc", last) && last ){
      static const long long aI[] = { 0, 1, -1, 42, 1234567, -1234567, 2147483647, 11, 12, 13, 111, 1000000 };
      int isLong = strstr(f, "l")!=0;
      for(k=0; k<12; k++){
        if( last=='c' && (aI[k]<=0 || aI[k]>0x10ffff) ) continue;
        z = isLong ? sqlite3_mprintf(f, (i64)aI[k]*(k==4 ? 1000000007LL : 1)) : sqlite3_mprintf(f, (int)aI[k]);
        printf("m "); hexOrDash(f, n);
        if( isLong ) printf(" l:%lld = ", aI[k]*(k==4 ? 1000000007LL : 1)); else printf(" i:%d = ", (int)aI[k]);
        if( z ) hexOrDash(z, (int)strlen(z)); else printf("NULL"); printf("\n"); sqlite3_free(z);
      }
    }else{
      z = sqlite3_mprintf(f, 0);
      printf("m "); hexOrDash(f, n); printf(" = "); if( z ) hexOrDash(z, (int)strlen(z)); else printf("NULL");
      printf("\n"); sqlite3_free(z);
    }
  }
  for(i=0; i<2500; i++) katPrintfCase(0, 0, db);
  for(i=0; i<500; i++){ static const int aSz[] = { 1, 2, 3, 5, 8, 13, 30 }; katPrintfCase(1, aSz[i%7], db); }
  for(i=0; i<1500; i++) katPrintfCase(2, 0, db);
  {
    static const char *azSql[] = { "SELECT printf('')", "SELECT printf('%s', '')", "SELECT printf(NULL)",
      "SELECT printf()", "SELECT printf('%d %d', 1)", "SELECT printf('%s', x'414243')", "SELECT printf(5)",
      "SELECT printf('%c', NULL)", "SELECT printf('%5c|', '\xc3\xa9t\xc3\xa9')", "SELECT printf('%!5c|', '\xc3\xa9')" };
    for(i=0; i<(int)(sizeof(azSql)/sizeof(azSql[0])); i++){
      sqlite3_stmt *pStmt;
      sqlite3_prepare_v2(db, azSql[i], -1, &pStmt, 0);
      printf("# sql %s = ", azSql[i]);
      if( sqlite3_step(pStmt)==SQLITE_ROW && sqlite3_column_type(pStmt, 0)!=SQLITE_NULL ){
        hexOrDash((const char*)sqlite3_column_text(pStmt, 0), sqlite3_column_bytes(pStmt, 0));
      }else printf("NULL");
      printf("\n");
      sqlite3_finalize(pStmt);
    }
  }
  sqlite3_close(db);
}

/* malloc.c accounting known answers, relative to the memory in use after sqlite3_initialize() (B):
** "a n" sqlite3_malloc64(n), "f k" sqlite3_free of live allocation k, "r k n" sqlite3_realloc64 of live
** allocation k (n 0 frees it), "s n" sqlite3_soft_heap_limit64(B+n) (n<=0 passed as is), "h n"
** sqlite3_hard_heap_limit64 likewise; each followed by its result (ok/fail, or the prior limit relative to B) and
** "= used highwater count mallocsize nearlyfull", all relative. */
static void katMalloc(void){
  void *aLive[64]; int nLive = 0;
  i64 B, cur, hw, cnt0, x;
  int k, phase;
  sqlite3_initialize();
  sqlite3_status64(SQLITE_STATUS_MEMORY_USED, &B, &hw, 1);
  sqlite3_status64(SQLITE_STATUS_MALLOC_COUNT, &cnt0, &hw, 1);
  sqlite3_status64(SQLITE_STATUS_MALLOC_SIZE, &x, &hw, 1);
  printf("# malloc.c accounting known answers (oracle/kat): a n; f k; r k n; s n; h n; then = used hw count msize nf\n");
#define REL(v) ((v)>0 ? (v)-B : (v))
  for(phase=0; phase<6; phase++){
    i64 lim = 0;
    switch( phase ){
      case 1: lim = 4000; x = sqlite3_soft_heap_limit64(B+lim); printf("s %lld %lld\n", lim, REL(x)); break;
      case 2: lim = 6000; x = sqlite3_hard_heap_limit64(B+lim); printf("h %lld %lld\n", lim, REL(x)); break;
      case 3: x = sqlite3_soft_heap_limit64(B+9000); printf("s 9000 %lld\n", REL(x));
              x = sqlite3_soft_heap_limit64(B+2000); printf("s 2000 %lld\n", REL(x));
              x = sqlite3_soft_heap_limit64(-1); printf("s -1 %lld\n", REL(x)); break;
      case 4: x = sqlite3_soft_heap_limit64(0); printf("s 0 %lld\n", REL(x));
              x = sqlite3_hard_heap_limit64(B+3000); printf("h 3000 %lld\n", REL(x));
              x = sqlite3_hard_heap_limit64(-5); printf("h -5 %lld\n", REL(x)); break;
      case 5: x = sqlite3_hard_heap_limit64(0); printf("h 0 %lld\n", REL(x));
              x = sqlite3_soft_heap_limit64(0); printf("s 0 %lld\n", REL(x)); break;
    }
    for(k=0; k<120; k++){
      u64 r = katNext();
      int op = (int)(r%10);
      static const int aN[] = { 1, 7, 8, 9, 15, 16, 17, 100, 255, 256, 1000, 1500, 2047, 2048, 0, 2147483392 };
      int n = (r>>8)%5==0 ? aN[(r>>16)%16] : (int)(1 + (r>>16)%600);
      if( op<5 || nLive==0 ){
        void *p;
        if( nLive>=64 ){ sqlite3_free(aLive[--nLive]); printf("f %d\n", nLive); }
        p = sqlite3_malloc64((u64)n);
        printf("a %d %s\n", n, p ? "ok" : "fail");
        if( p ) aLive[nLive++] = p;
      }else if( op<8 ){
        int j = (int)((r>>32)%nLive);
        sqlite3_free(aLive[j]);
        aLive[j] = aLive[--nLive];
        printf("f %d\n", j);
      }else{
        int j = (int)((r>>32)%nLive);
        void *p;
        if( (r>>40)%9==0 ) n = 0;
        p = sqlite3_realloc64(aLive[j], (u64)n);
        printf("r %d %d %s\n", j, n, p ? "ok" : "fail");
        if( p ) aLive[j] = p; else if( n==0 ) aLive[j] = aLive[--nLive];
      }
      sqlite3_status64(SQLITE_STATUS_MEMORY_USED, &cur, &hw, 0);
      sqlite3_status64(SQLITE_STATUS_MALLOC_COUNT, &x, &hw, 0);
      {
        i64 c2 = x, hw2, ms, msh;
        sqlite3_status64(SQLITE_STATUS_MEMORY_USED, &cur, &hw2, 0);
        sqlite3_status64(SQLITE_STATUS_MALLOC_SIZE, &ms, &msh, 0);
        printf("= %lld %lld %lld %lld %d\n", cur-B, hw2-B, c2-cnt0, msh, sqlite3HeapNearlyFull());
      }
    }
  }
  while( nLive>0 ){ sqlite3_free(aLive[--nLive]); printf("f %d\n", nLive); }
  /* Exactly at the hard limit: a charge or growth that would reach the limit fails, one below it succeeds. */
  {
    static const int aEdge[][3] = {   /* op (0 malloc, 1 realloc of the last), n, unused */
      { 0, 496, 0 }, { 0, 504, 0 }, { 0, 496, 0 }, { 1, 1000, 0 }, { 1, 504, 0 }, { 1, 8, 0 }, { 1, 512, 0 },
      { 0, 1, 0 }, { 1, 0, 0 }, { 0, 8, 0 } };
    x = sqlite3_hard_heap_limit64(B+1000); printf("h 1000 %lld\n", REL(x));
    for(k=0; k<(int)(sizeof(aEdge)/sizeof(aEdge[0])); k++){
      void *p;
      i64 hw2, ms, msh;
      if( aEdge[k][0]==0 || nLive==0 ){
        p = sqlite3_malloc64((u64)aEdge[k][1]);
        printf("a %d %s\n", aEdge[k][1], p ? "ok" : "fail");
        if( p ) aLive[nLive++] = p;
      }else{
        int j = nLive-1;
        p = sqlite3_realloc64(aLive[j], (u64)aEdge[k][1]);
        printf("r %d %d %s\n", j, aEdge[k][1], p ? "ok" : "fail");
        if( p ) aLive[j] = p; else if( aEdge[k][1]==0 ) nLive--;
      }
      sqlite3_status64(SQLITE_STATUS_MALLOC_COUNT, &x, &hw, 0);
      sqlite3_status64(SQLITE_STATUS_MEMORY_USED, &cur, &hw2, 0);
      sqlite3_status64(SQLITE_STATUS_MALLOC_SIZE, &ms, &msh, 0);
      printf("= %lld %lld %lld %lld %d\n", cur-B, hw2-B, x-cnt0, msh, sqlite3HeapNearlyFull());
    }
    while( nLive>0 ){ sqlite3_free(aLive[--nLive]); printf("f %d\n", nLive); }
    x = sqlite3_hard_heap_limit64(0); printf("h 0 %lld\n", REL(x));
    x = sqlite3_soft_heap_limit64(0); printf("s 0 %lld\n", REL(x));
  }
#undef REL
}

/* pcache.c and pcache1.c known answers. Three caches driven by random operations, logged in full so the port
** replays them: every line is an operation and its arguments, then its results; "=" lines give the state.
** Configuration variant v (argv[2]) is applied before sqlite3_initialize(). */
static u64 aKatPcBuf[3][64];          /* storage for the three PCache objects */
static u64 aKatPageBuf[12*1400/8];    /* SQLITE_CONFIG_PAGECACHE memory */
static int katStress(void *pArg, PgHdr *pPg){
  int m = (int)(katNext()%5);
  printf("x %d %u %d\n", (int)(intptr_t)pArg, pPg->pgno, m);
  if( m==0 ) return SQLITE_BUSY;
  if( m==1 ) return SQLITE_IOERR_WRITE;
  sqlite3PcacheMakeClean(pPg);
  return SQLITE_OK;
}
/* Variant 12's operations: {op, cache, parameter, its modulus (-1: the number of held pages), flag (-1: any)}.
** Two purgeable caches in one group with cache sizes 6 and 3: mxPinned = 6+3+10-20 wraps (unsigned), so with two
** pages pinned, one of them dirty, a third is still created without spilling. */
static const int aKatScript12[][5] = {
  { 19, 0, 6, 12, -1 },   /* z 0 6 */
  { 19, 1, 3, 12, -1 },   /* z 1 3 */
  { 0, 0, 0, 30, 1 },     /* f 0 1 3 */
  { 0, 0, 1, 30, 1 },     /* f 0 2 3 */
  { 10, 0, 1, -1, -1 },   /* m 1 */
  { 6, 0, 1, -1, -1 },    /* u 1: page 2 dirty and unreferenced */
  { 0, 0, 2, 30, 1 },     /* f 0 3 3: created, not refused */
  { 0, 0, 3, 30, 1 },     /* f 0 4 3 */
  { 0, 0, 4, 30, 1 },     /* f 0 5 3 */
  { 0, 0, 5, 30, 1 },     /* f 0 6 3 */
  { 18, 0, 0, 0, -1 },    /* l 0 */
};
/* The smallest r the random loop decodes as operation op on cache c, with parameter a (modulo m) and fetch flag
** b. */
static u64 katScriptR(int op, int c, int a, int m, int b){
  u64 r;
  for(r=(u64)op; ; r+=28){
    if( (int)((r>>8)%3)!=c ) continue;
    if( m>0 && (int)((r>>16)%(u64)m)!=a ) continue;
    if( b>=0 && (((r>>24)%4)!=0)!=b ) continue;
    return r;
  }
}
static void katPcache(int v0){
  /* Variants 6 to 11 are 0 to 5 without page-size changes and reopens: long-lived caches. Variant 12 runs
  ** aKatScript12 in variant 2's configuration. */
  int v = v0==12 ? 2 : v0 % 6, steady = v0 >= 6;
  int nOp = v0==12 ? (int)(sizeof(aKatScript12)/sizeof(aKatScript12[0])) : 2000;
  const int *e;
  static const int aCs[] = { 0, 1, 2, 3, 4, 5, 6, 8, 12, 100, -1, -8 };
  static const int aSp[] = { 0, 1, 2, 4, -1, -3 };
  static const int aSz[] = { 512, 1024, 2048 };
  static const int aEx[] = { 8, 12, 120, 136 };
  PCache *ap[3];
  int aOpen[3];
  struct { int c; PgHdr *p; } aHeld[40];
  int nHeld = 0, k, c, j;
  u32 tagNext = 1;
  int hardSet = 0;
  i64 B, x, hw;
  int rcCfg = SQLITE_OK;
  katState ^= (u64)(v0+1) * 0x2545F4914F6CDD1DULL;
  /* main() has initialized the library: configuration needs it shut down. */
  sqlite3_shutdown();
  if( v==2 || v==5 ) rcCfg |= sqlite3_config(SQLITE_CONFIG_SINGLETHREAD);
  if( v==1 || v==2 ) rcCfg |= sqlite3_config(SQLITE_CONFIG_PAGECACHE, aKatPageBuf, 1400, 12);
  if( v==3 ) rcCfg |= sqlite3_config(SQLITE_CONFIG_PAGECACHE, (void*)0, 0, -3);
  if( v==4 ) rcCfg |= sqlite3_config(SQLITE_CONFIG_PAGECACHE, (void*)0, 0, 0);
  if( v==5 ) rcCfg |= sqlite3_config(SQLITE_CONFIG_PAGECACHE, aKatPageBuf, 1400, 0);
  if( rcCfg!=SQLITE_OK ){ fprintf(stderr, "kat pcache: sqlite3_config failed\n"); exit(1); }
  sqlite3_initialize();
  sqlite3_status64(SQLITE_STATUS_MEMORY_USED, &B, &hw, 1);
  sqlite3_status64(SQLITE_STATUS_PAGECACHE_SIZE, &x, &hw, 1);
  printf("# variant %d: sizeof PgHdr %d, PgHdr1 %d, PCache1 %d, PGroup %d\n", v, (int)sizeof(PgHdr),
         (int)sizeof(PgHdr1), (int)sizeof(PCache1), (int)sizeof(PGroup));
  printf("V %d\n", v0);
  for(c=0; c<3; c++){
    int sz = c==1 ? 512 : 1024, ex = aEx[c], purg = c!=2, rc;
    ap[c] = (PCache*)aKatPcBuf[c];
    rc = sqlite3PcacheOpen(sz, ex, purg, katStress, (void*)(intptr_t)c, ap[c]);
    aOpen[c] = rc==SQLITE_OK;
    printf("O %d %d %d %d %d\n", c, sz, ex, purg, rc);
  }
  for(k=0; k<nOp; k++){
    u64 r;
    if( v0==12 ){
      e = aKatScript12[k];
      r = katScriptR(e[0], e[1], e[2], e[3]<0 ? nHeld : e[3], e[4]);
    }else{
      r = katNext();
    }
    int op = (int)(r%28);
    c = (int)((r>>8)%3);
    if( op>=26 ) op = (int)((r>>56)%6);     /* more fetches */
    if( !aOpen[c] && op!=24 && (r>>60)%4!=0 ) continue;
    if( (op==23 || op==24) && aOpen[c] && (steady || (r>>58)%3!=0) ) continue;
    if( op<=5 ){
      int pg = 1 + (int)((r>>16)%30), flag = (r>>24)%4==0 ? 0 : 3, rc = 0;
      sqlite3_pcache_page *pP;
      if( nHeld>=12 ){ sqlite3PcacheRelease(aHeld[nHeld-1].p); nHeld--; printf("u %d\n", nHeld); }
      printf("f %d %d %d\n", c, pg, flag);
      pP = sqlite3PcacheFetch(ap[c], pg, flag);
      if( pP==0 && flag ) rc = sqlite3PcacheFetchStress(ap[c], pg, &pP);
      if( pP ){
        int isNew = ((PgHdr*)pP->pExtra)->pPage==0;
        PgHdr *h = sqlite3PcacheFetchFinish(ap[c], pg, pP);
        u32 tag;
        if( isNew ){ tag = tagNext++; memcpy(h->pData, &tag, 4); }
        memcpy(&tag, h->pData, 4);
        printf("r %s %u\n", isNew ? "n" : "h", tag);
        aHeld[nHeld].c = c; aHeld[nHeld].p = h; nHeld++;
      }else{
        printf("r - %d\n", rc);
      }
    }else if( op<=7 ){
      if( nHeld==0 ) continue;
      j = (int)((r>>16)%nHeld);
      sqlite3PcacheRelease(aHeld[j].p);
      aHeld[j] = aHeld[--nHeld];
      printf("u %d\n", j);
    }else if( op==8 ){
      if( nHeld==0 || nHeld>=12 ) continue;
      j = (int)((r>>16)%nHeld);
      sqlite3PcacheRef(aHeld[j].p);
      aHeld[nHeld++] = aHeld[j];
      printf("e %d\n", j);
    }else if( op==9 ){
      for(j=0; j<nHeld && aHeld[j].p->nRef!=1; j++){}
      if( j>=nHeld ) continue;
      sqlite3PcacheDrop(aHeld[j].p);
      aHeld[j] = aHeld[--nHeld];
      printf("d %d\n", j);
    }else if( op<=11 ){
      if( nHeld==0 ) continue;
      j = (int)((r>>16)%nHeld);
      sqlite3PcacheMakeDirty(aHeld[j].p);
      printf("m %d\n", j);
    }else if( op==12 ){
      if( nHeld==0 ) continue;
      j = (int)((r>>16)%nHeld);
      if( (aHeld[j].p->flags & PGHDR_DIRTY)==0 ) continue;
      sqlite3PcacheMakeClean(aHeld[j].p);
      printf("k %d\n", j);
    }else if( op==13 ){
      int f;
      if( nHeld==0 ) continue;
      j = (int)((r>>16)%nHeld);
      f = (aHeld[j].p->flags & PGHDR_DIRTY) ? (int[]){PGHDR_NEED_SYNC, PGHDR_WRITEABLE, PGHDR_DONT_WRITE,
            PGHDR_NEED_SYNC|PGHDR_WRITEABLE}[(r>>24)%4] : PGHDR_NEED_SYNC;
      aHeld[j].p->flags |= f;
      printf("g %d %d\n", j, f);
    }else if( op==14 ){
      sqlite3PcacheCleanAll(ap[c]);
      printf("a %d\n", c);
    }else if( op==15 ){
      if( (r>>16)&1 ){ sqlite3PcacheClearWritable(ap[c]); printf("w %d\n", c); }
      else{ sqlite3PcacheClearSyncFlags(ap[c]); printf("y %d\n", c); }
    }else if( op==16 ){
      int pg, i;
      if( nHeld==0 ) continue;
      j = (int)((r>>16)%nHeld);
      pg = 1 + (int)((r>>24)%30);
      if( pg==(int)aHeld[j].p->pgno ) continue;
      for(i=0; i<nHeld && !(aHeld[i].c==aHeld[j].c && (int)aHeld[i].p->pgno==pg); i++){}
      if( i<nHeld ) continue;
      sqlite3PcacheMove(aHeld[j].p, pg);
      printf("v %d %d\n", j, pg);
    }else if( op==17 ){
      int mx = 0, i, t;
      for(i=0; i<nHeld; i++){
        if( aHeld[i].c==c && aHeld[i].p->pgno>1 && (int)aHeld[i].p->pgno>mx ) mx = (int)aHeld[i].p->pgno;
      }
      t = mx + (int)((r>>16)%6);
      sqlite3PcacheTruncate(ap[c], t);
      printf("t %d %d\n", c, t);
    }else if( op==18 ){
      PgHdr *p = sqlite3PcacheDirtyList(ap[c]);
      printf("l %d", c);
      for(; p; p=p->pDirty) printf(" %u", p->pgno);
      printf("\n");
    }else if( op==19 ){
      int n = aCs[(r>>16)%12];
      sqlite3PcacheSetCachesize(ap[c], n);
      printf("z %d %d\n", c, n);
    }else if( op==20 ){
      int n = aSp[(r>>16)%6];
      printf("p %d %d %d\n", c, n, sqlite3PcacheSetSpillsize(ap[c], n));
    }else if( op==21 ){
      sqlite3PcacheShrink(ap[c]);
      printf("h %d\n", c);
    }else if( op==22 ){
      int n = (int)((r>>16)%25000);
      if( (r>>40)%3==0 ) n = 0;
      if( hardSet && (r>>44)%2==0 ){
        x = sqlite3_hard_heap_limit64(0);
        hardSet = 0;
        printf("H 0\n");
      }else if( (r>>48)%6==0 ){
        i64 cur, mx;
        sqlite3_status64(SQLITE_STATUS_MEMORY_USED, &cur, &mx, 0);
        n = (int)(cur - B) + (int)((r>>16)%6000);
        x = sqlite3_hard_heap_limit64(B+n);
        hardSet = 1;
        printf("H %d\n", n);
      }else{
        if( n ){
          i64 cur, mx;
          sqlite3_status64(SQLITE_STATUS_MEMORY_USED, &cur, &mx, 0);
          n = (int)(cur - B) - 3000 + n % 9000;
          if( n<=0 ) n = 1;
        }
        x = sqlite3_soft_heap_limit64(n ? B+n : 0);
        printf("S %d\n", n);
      }
    }else if( op==23 && (r>>52)%2==0 ){
      int sz = aSz[(r>>16)%3], i, rc;
      for(i=nHeld-1; i>=0; i--){
        if( aHeld[i].c==c ){ sqlite3PcacheRelease(aHeld[i].p); aHeld[i] = aHeld[--nHeld]; printf("u %d\n", i); }
      }
      sqlite3PcacheCleanAll(ap[c]);
      rc = sqlite3PcacheSetPageSize(ap[c], sz);
      printf("P %d %d %d\n", c, sz, rc);
    }else if( op==24 || op==23 ){
      int sz = aSz[(r>>16)%3], ex = aEx[(r>>24)%4], purg = (int)((r>>32)%3!=0), i, rc;
      for(i=nHeld-1; i>=0; i--){
        if( aHeld[i].c==c ){ sqlite3PcacheRelease(aHeld[i].p); aHeld[i] = aHeld[--nHeld]; printf("u %d\n", i); }
      }
      if( aOpen[c] ) sqlite3PcacheClose(ap[c]);
      rc = sqlite3PcacheOpen(sz, ex, purg, katStress, (void*)(intptr_t)c, ap[c]);
      aOpen[c] = rc==SQLITE_OK;
      printf("O %d %d %d %d %d\n", c, sz, ex, purg, rc);
      if( aOpen[c] && (r>>36)%2 ){
        /* A small cache from the start: the first fetch sizes the bulk allocation by it. */
        int n = (int)((r>>40)%7);
        sqlite3PcacheSetCachesize(ap[c], n);
        printf("z %d %d\n", c, n);
      }
    }else{
      int n = (int)((r>>16)%7);
      sqlite3PcacheSetCachesize(ap[c], n);
      printf("z %d %d\n", c, n);
    }
    {
      i64 cur, mx, pu, po, ps;
      printf("=");
      for(c=0; c<3; c++){
        if( aOpen[c] ){
          printf(" %d %lld %d", sqlite3PcachePagecount(ap[c]), sqlite3PcacheRefCount(ap[c]),
                 sqlite3PCachePercentDirty(ap[c]));
        }else{
          printf(" - - -");
        }
      }
      sqlite3_status64(SQLITE_STATUS_MEMORY_USED, &cur, &mx, 0);
      sqlite3_status64(SQLITE_STATUS_PAGECACHE_USED, &pu, &mx, 0);
      sqlite3_status64(SQLITE_STATUS_PAGECACHE_OVERFLOW, &po, &mx, 0);
      sqlite3_status64(SQLITE_STATUS_PAGECACHE_SIZE, &x, &ps, 0);
      printf(" %lld %lld %lld %lld %d\n", cur-B, pu, po, ps, sqlite3HeapNearlyFull());
    }
  }
  /* Release everything, then close the caches. */
  while( nHeld>0 ){ sqlite3PcacheRelease(aHeld[--nHeld].p); printf("u %d\n", nHeld); }
  for(c=0; c<3; c++){
    if( aOpen[c] ){ sqlite3PcacheClose(ap[c]); printf("C %d\n", c); }
  }
  {
    i64 cur, mx, pu, po;
    sqlite3_status64(SQLITE_STATUS_MEMORY_USED, &cur, &mx, 0);
    sqlite3_status64(SQLITE_STATUS_PAGECACHE_USED, &pu, &mx, 0);
    sqlite3_status64(SQLITE_STATUS_PAGECACHE_OVERFLOW, &po, &mx, 0);
    printf("E %lld %lld %lld\n", cur-B, pu, po);
  }
}

/* vdbemem.c known answers (E09): six Mem slots driven by random operations, logged in full. Strings come
** from four aligned pools: 0 and 1 hold UTF-8 tokens, 2 UTF-16LE and 3 UTF-16BE ones (some with a byte-order
** mark), each token followed by a zero terminator. Before an operation changes a slot, any other slot whose z
** points into its buffer is made writable (logged as "m", or "n" if that fails), as the VDBE keeps its shallow
** copies valid. Variant 0 has no connection; variant 1 a connection with lookaside off and a changing
** SQLITE_LIMIT_LENGTH. */
#define KM_SLOTS 6
#define KM_POOL 4
#define KM_POOLSZ 104
static u64 aKmPoolStore[KM_POOL][KM_POOLSZ/8];
static int aKmTok[KM_POOL][64];
static int nKmTok[KM_POOL];
static Mem aKm[KM_SLOTS];
static sqlite3 *kmDb;
static sqlite3_int64 kmBase;
static const char *azKmTok[] = {
  "0", "-0", "12", "-12", "+7", "  42  ", "3.5", "-2.25e3", "1e308", "1e999", "-1e999", "4.9e-324", "48.00",
  "48.5", ".5", "5.", "1e", "0x10", "0X1f", "9223372036854775807", "9223372036854775808",
  "-9223372036854775808", "-9223372036854775809", "18446744073709551616", "1.0e+15", "123456789012345678",
  "9.9999999999999999e22", "abc", "12abc", " x", "", "NaN", "inf", "-", "+", "1.", "00012", "2251799813685248",
  "2251799813685247", "-2251799813685249", "9007199254740993", "1e-5", "0.1", "123e-2", "\xc3\xa9t\xc3\xa9",
  "\xe2\x82\xac" "9", "a b ", "x  ", "ABC", "abc ", "Abd", "\xf0\x9f\x98\x80", "\xc0\x80", "\xff\xfe", "7 ",
  "-4.5e-3 ", "1e+2", "3e", "0.000001", "1234567890123456789012"
};
static u8 *kmPool(int k){ return (u8*)aKmPoolStore[k]; }
static int kmPoolOf(const void *z){
  int k;
  for(k=0; k<KM_POOL; k++){
    if( (const u8*)z>=kmPool(k) && (const u8*)z<kmPool(k)+KM_POOLSZ ) return k;
  }
  return -1;
}
static void kmDestructor(void *p){
  int k = kmPoolOf(p);
  printf("x %d %d\n", k, k<0 ? -1 : (int)((u8*)p - kmPool(k)));
}
/* Appends token z to pool k at *pi in the pool's encoding, then its terminator. */
static void kmPoolToken(int k, int *pi, const char *z, int bom){
  u8 *p = kmPool(k);
  int i = *pi, n = (int)strlen(z), j;
  if( k>=2 ){
    if( i&1 ) i++;
    if( bom==1 && i+2<KM_POOLSZ-4 ){ p[i++] = k==2 ? 0xFF : 0xFE; p[i++] = k==2 ? 0xFE : 0xFF; }
    if( bom==2 && i+2<KM_POOLSZ-4 ){ p[i++] = k==2 ? 0xFE : 0xFF; p[i++] = k==2 ? 0xFF : 0xFE; }
  }
  aKmTok[k][nKmTok[k]++] = i;
  for(j=0; j<n && i<KM_POOLSZ-4; ){
    u32 c = (u8)z[j++];
    if( k<2 ){ p[i++] = (u8)c; continue; }
    if( c>=0xC0 ){
      int extra = c>=0xF0 ? 3 : c>=0xE0 ? 2 : 1;
      c &= (0x3F>>extra);
      while( extra-- && j<n ){ c = (c<<6) | ((u8)z[j++] & 0x3F); }
    }
    if( c>=0x10000 ){
      u32 hi = 0xD800 + ((c-0x10000)>>10), lo = 0xDC00 + ((c-0x10000)&0x3FF);
      if( i+4>KM_POOLSZ-4 ) break;
      if( k==2 ){ p[i++]=hi&0xFF; p[i++]=hi>>8; p[i++]=lo&0xFF; p[i++]=lo>>8; }
      else{ p[i++]=hi>>8; p[i++]=hi&0xFF; p[i++]=lo>>8; p[i++]=lo&0xFF; }
    }else{
      if( i+2>KM_POOLSZ-4 ) break;
      if( k==2 ){ p[i++]=c&0xFF; p[i++]=(c>>8)&0xFF; }else{ p[i++]=(c>>8)&0xFF; p[i++]=c&0xFF; }
    }
  }
  if( i<KM_POOLSZ-4 ) p[i++] = 0;
  if( k>=2 && i<KM_POOLSZ-4 ) p[i++] = 0;
  *pi = i;
}
static void kmFillPools(void){
  int k;
  memset(aKmPoolStore, 0, sizeof(aKmPoolStore));
  for(k=0; k<KM_POOL; k++){
    int i = 0;
    nKmTok[k] = 0;
    while( i<KM_POOLSZ-12 && nKmTok[k]<64 ){
      u64 r = katNext();
      if( r%9==0 ){
        /* raw bytes: digits, letters, spaces, high bytes, a lone surrogate */
        u8 *p = kmPool(k);
        int n = 1 + (int)((r>>8)%6), j;
        if( k>=2 && (i&1) ) i++;
        aKmTok[k][nKmTok[k]++] = i;
        for(j=0; j<n && i<KM_POOLSZ-6; j++){
          static const u8 aByte[] = { '1', '9', '.', 'e', '-', ' ', 'a', 'Z', 0x80, 0xC3, 0xD8, 0xDC, 0xFF, 0x00 };
          p[i++] = aByte[(r>>(12+4*j))%sizeof(aByte)];
        }
        p[i++] = 0;
        if( k>=2 ){ p[i++] = 0; }
      }else{
        int bom = k>=2 && r%7==1 ? 1 : (k>=2 && r%11==2 ? 2 : 0);
        kmPoolToken(k, &i, azKmTok[(r>>8)%(sizeof(azKmTok)/sizeof(azKmTok[0]))], bom);
      }
    }
    printf("B %d ", k); hexOut(kmPool(k), KM_POOLSZ); printf("\n");
  }
}
static void kmState(int s){
  Mem *p = &aKm[s];
  printf("= %d %x %d %d", s, p->flags, p->n, p->enc);
  if( p->flags & (MEM_Int|MEM_IntReal) ) printf(" i%lld", p->u.i);
  if( p->flags & MEM_Real ){ u64 b; memcpy(&b, &p->u.r, 8); printf(" r%016llx", (unsigned long long)b); }
  if( p->flags & MEM_Zero ) printf(" z%d", p->u.nZero);
  if( (p->flags & (MEM_Str|MEM_Blob))!=0 && p->z!=0 ){
    printf(" s");
    hexOut((const u8*)p->z, p->n);
    if( p->flags & MEM_Term ){
      printf(" t%02x", (u8)p->z[p->n]);
      if( p->enc!=SQLITE_UTF8 ) printf("%02x", (u8)p->z[p->n+1]);
    }
  }
  printf(" m%d%s\n", p->szMalloc, (p->szMalloc>0 && p->z==p->zMalloc) ? "o" : "");
}
static void kmGlobal(void){
  printf("g %lld %d\n", (long long)(sqlite3_memory_used() - kmBase), kmDb ? kmDb->mallocFailed : 0);
}
/* Before slot s changes: make every other slot whose z points into s's buffer writable. */
static void kmFixDeps(int s){
  Mem *p = &aKm[s];
  int t;
  if( p->szMalloc<=0 ) return;
  for(t=0; t<KM_SLOTS; t++){
    Mem *q = &aKm[t];
    int rc;
    if( t==s || (q->flags & (MEM_Str|MEM_Blob))==0 || q->z==0 ) continue;
    if( q->z<p->zMalloc || q->z>=p->zMalloc+p->szMalloc ) continue;
    printf("m %d\n", t);
    rc = sqlite3VdbeMemMakeWriteable(q);
    printf("r %d\n", rc);
    if( rc ){
      printf("n %d\n", t);
      sqlite3VdbeMemSetNull(q);
    }
    kmState(t);
  }
}
static i64 kmInt(void){
  static const i64 aEdge[] = { 0, 1, -1, 2, 42, -42, 1000, 2251799813685248LL, -2251799813685248LL,
    2251799813685247LL, 9007199254740993LL, LARGEST_INT64, SMALLEST_INT64, LARGEST_INT64-1, SMALLEST_INT64+1,
    4294967296LL, -4294967296LL, 123456789012345678LL };
  u64 r = katNext();
  if( r%3==0 ) return aEdge[(r>>8)%(sizeof(aEdge)/sizeof(aEdge[0]))];
  if( r%3==1 ) return (i64)((r>>8)%2001) - 1000;
  return (i64)katNext();
}
static double kmDouble(void){
  static const double aEdge[] = { 0.0, -0.0, 1.0, -1.0, 0.5, 48.0, 1e15, 1e16, 9.2233720368547758e18,
    -9.2233720368547758e18, 9.223372036854774784e18, -9.223372036854775808e18, 1e308, -1e308, 4.9e-324,
    2251799813685248.0, 2251799813685247.0, -2251799813685249.0, 3.0e-5, 123.456, 1e100, 0.1 };
  u64 r = katNext();
  double d;
  if( r%4==0 ) return aEdge[(r>>8)%(sizeof(aEdge)/sizeof(aEdge[0]))];
  if( r%4==1 ) return (double)((i64)((r>>8)%200001) - 100000) / ((r>>40)%2 ? 1.0 : 8.0);
  if( r%4==2 ){ u64 b = katNext(); memcpy(&d, &b, 8); return d; }   /* any bits, NaN and infinities too */
  return (double)(i64)katNext();
}
static CollSeq aKmColl[6];
static void kmSetReal(int s, double d){
  u64 b; memcpy(&b, &d, 8);
  kmFixDeps(s); printf("r %d %016llx\n", s, (unsigned long long)b); sqlite3VdbeMemSetDouble(&aKm[s], d); kmState(s);
  kmGlobal();
}
static void kmSetInt(int s, i64 x){
  kmFixDeps(s); printf("i %d %lld\n", s, x); sqlite3VdbeMemSetInt64(&aKm[s], x); kmState(s);
  kmGlobal();
}
static void kmCompare(int s, int t){
  int res = sqlite3MemCompare(&aKm[s], &aKm[t], 0);
  printf("c %d %d -1\nr %d\n", s, t, res<0 ? -1 : res>0);
  kmGlobal();
}
/* Cases the random operations reach rarely: integer affinity at the int64 bounds, integer against real at
** 2^63, NaN, and a MEM_Zero blob against SQLITE_LIMIT_LENGTH. */
static void kmDirected(void){
  static const double aR[] = { -9223372036854775808.0, 9223372036854775808.0, -9223372036854774784.0,
                               9223372036854774784.0, -9223372036854777856.0, 1e19, -1e19, 0.5, -0.5 };
  static const i64 aI[] = { LARGEST_INT64, SMALLEST_INT64, LARGEST_INT64-1023, SMALLEST_INT64+1024, 0 };
  u64 nanBits = 0x7ff8000000000001ULL, infBits = 0x7ff0000000000000ULL;
  double d;
  int a, b;
  for(a=0; a<(int)(sizeof(aR)/sizeof(aR[0])); a++){
    kmSetReal(0, aR[a]);
    kmFixDeps(0); printf("F 0\n"); sqlite3VdbeIntegerAffinity(&aKm[0]); kmState(0); kmGlobal();
    kmSetReal(0, aR[a]);
    for(b=0; b<(int)(sizeof(aI)/sizeof(aI[0])); b++){
      kmSetInt(1, aI[b]);
      kmCompare(1, 0);
      kmCompare(0, 1);
      kmFixDeps(1); printf("j %d %lld\n", 1, aI[b]); sqlite3VdbeMemSetNull(&aKm[1]); aKm[1].u.i = aI[b];
      aKm[1].flags = MEM_IntReal; kmState(1); kmGlobal();
      kmCompare(1, 0);
    }
  }
  memcpy(&d, &nanBits, 8); kmSetReal(2, d);
  memcpy(&d, &infBits, 8); kmSetReal(2, d);
  kmSetInt(1, LARGEST_INT64);
  kmCompare(1, 2);
  kmCompare(2, 1);
  if( kmDb ){
    int n;
    printf("l 10\n"); sqlite3_limit(kmDb, SQLITE_LIMIT_LENGTH, 10); kmGlobal();
    for(n=8; n<=12; n+=2){
      kmFixDeps(3); printf("z 3 %d\n", n); sqlite3VdbeMemSetZeroBlob(&aKm[3], n); kmState(3); kmGlobal();
      printf("G 3\nr %d\n", sqlite3VdbeMemTooBig(&aKm[3])); kmGlobal();
    }
    printf("l 1000000000\n"); sqlite3_limit(kmDb, SQLITE_LIMIT_LENGTH, 1000000000); kmGlobal();
  }
}
static void kmMem(int v){
  int k, nOp = 3000;
  katState ^= (u64)(v+1) * 0xD1B54A32D192ED03ULL;
  if( v==1 ){
    if( sqlite3_open(":memory:", &kmDb)!=SQLITE_OK ){ printf("open failed\n"); exit(1); }
    if( sqlite3_db_config(kmDb, SQLITE_DBCONFIG_LOOKASIDE, (void*)0, 0, 0)!=SQLITE_OK ){
      printf("lookaside config failed\n"); exit(1);
    }
  }else{
    kmDb = 0;
  }
  printf("V %d\n", v);
  memset(aKm, 0, sizeof(aKm));
  for(k=0; k<KM_SLOTS; k++) sqlite3VdbeMemInit(&aKm[k], kmDb, MEM_Null);
  /* collations: BINARY in each encoding, NOCASE, RTRIM */
  memset(aKmColl, 0, sizeof(aKmColl));
  for(k=0; k<3; k++){ aKmColl[k].enc = (u8)(k+1); aKmColl[k].xCmp = binCollFunc; }
  aKmColl[3].enc = SQLITE_UTF8; aKmColl[3].xCmp = nocaseCollatingFunc;
  aKmColl[4].enc = SQLITE_UTF8; aKmColl[4].xCmp = rtrimCollFunc;
  aKmColl[5].enc = SQLITE_UTF16LE; aKmColl[5].xCmp = nocaseCollatingFunc;
  kmFillPools();
  kmBase = sqlite3_memory_used();
  for(k=0; k<nOp; k++){
    u64 r = katNext();
    int op = (int)(r%32);
    int s = (int)((r>>8)%KM_SLOTS);
    int t = (int)((r>>12)%KM_SLOTS);
    int enc = 1 + (int)((r>>16)%3);
    Mem *p = &aKm[s];
    int rc;
    if( op==0 ){
      kmFixDeps(s); printf("n %d\n", s); sqlite3VdbeMemSetNull(p); kmState(s);
    }else if( op==1 ){
      i64 x = kmInt();
      kmFixDeps(s); printf("i %d %lld\n", s, x); sqlite3VdbeMemSetInt64(p, x); kmState(s);
    }else if( op==2 ){
      double d = kmDouble(); u64 b; memcpy(&b, &d, 8);
      kmFixDeps(s); printf("r %d %016llx\n", s, (unsigned long long)b); sqlite3VdbeMemSetDouble(p, d); kmState(s);
    }else if( op<=6 ){
      /* setStr */
      int pk = (int)((r>>20)%KM_POOL), off, len, e, xd, nAlloc = 0;
      const u8 *z;
      void (*xDel)(void*) = SQLITE_STATIC;
      char cx;
      e = pk<2 ? SQLITE_UTF8 : pk==2 ? SQLITE_UTF16LE : SQLITE_UTF16BE;
      if( (r>>24)%5==0 ) e = (int)((r>>28)%4);   /* any encoding, 0 a blob */
      if( (r>>32)%4!=0 && nKmTok[pk]>0 ){
        off = aKmTok[pk][(r>>36)%nKmTok[pk]];
        len = -1;
        if( (r>>44)%3==0 ){ int l2 = (int)((r>>48)%12); len = off+l2<=KM_POOLSZ-4 ? l2 : 0; }
      }else{
        off = (int)((r>>36)%(KM_POOLSZ-8));
        len = (int)((r>>44)%(KM_POOLSZ-4-off+1));
        if( (r>>52)%4==0 ) len = -1;
      }
      if( e==0 && len<0 ) len = (int)((r>>56)%8);
      xd = (int)((r>>60)%4);
      cx = "STDF"[xd];
      z = kmPool(pk)+off;
      if( xd==1 ) xDel = SQLITE_TRANSIENT;
      if( xd==3 ) xDel = kmDestructor;
      kmFixDeps(s);
      if( xd==2 ){
        u8 *pNew;
        int nl = len;
        if( nl<0 ){
          if( e==SQLITE_UTF8 ){ nl = (int)strlen((const char*)z); nAlloc = nl+1; }
          else{ for(nl=0; z[nl]|z[nl+1]; nl+=2){} nAlloc = nl+2; }
        }else{
          nAlloc = nl;
        }
        printf("t %d %d %d %d %d %c %d\n", s, pk, off, len, e, cx, nAlloc);
        pNew = nAlloc>0 ? sqlite3DbMallocRaw(kmDb, nAlloc) : 0;
        if( pNew==0 ){ printf("r f\n"); kmGlobal(); continue; }
        memcpy(pNew, z, nAlloc);
        z = pNew;
        xDel = SQLITE_DYNAMIC;
      }else{
        printf("t %d %d %d %d %d %c\n", s, pk, off, len, e, cx);
      }
      rc = sqlite3VdbeMemSetStr(p, (const char*)z, len, (u8)e, xDel);
      printf("r %d\n", rc);
      kmState(s);
    }else if( op==7 ){
      int n = (int)((r>>20)%41) - 3;
      kmFixDeps(s); printf("z %d %d\n", s, n); sqlite3VdbeMemSetZeroBlob(p, n); kmState(s);
    }else if( op==8 ){
      i64 x = kmInt();
      kmFixDeps(s); printf("j %d %lld\n", s, x); sqlite3VdbeMemSetNull(p); p->u.i = x; p->flags = MEM_IntReal;
      kmState(s);
    }else if( op==9 ){
      int force = (int)((r>>20)%2);
      if( (p->flags & (MEM_Int|MEM_Real|MEM_IntReal))==0 || (p->flags & (MEM_Str|MEM_Blob|MEM_Zero))!=0 ) continue;
      kmFixDeps(s); printf("S %d %d %d\n", s, enc, force);
      rc = sqlite3VdbeMemStringify(p, (u8)enc, (u8)force); printf("r %d\n", rc); kmState(s);
    }else if( op==10 ){
      kmFixDeps(s); printf("P %d\n", s); sqlite3VdbeMemNumerify(p); kmState(s);
    }else if( op==11 ){
      kmFixDeps(s); printf("U %d\n", s); sqlite3VdbeMemIntegerify(p); kmState(s);
    }else if( op==12 ){
      kmFixDeps(s); printf("Q %d\n", s); sqlite3VdbeMemRealify(p); kmState(s);
    }else if( op==13 ){
      if( (p->flags & (MEM_Real|MEM_IntReal))==0 ) continue;
      kmFixDeps(s); printf("F %d\n", s); sqlite3VdbeIntegerAffinity(p); kmState(s);
    }else if( op==14 || op==15 ){
      static const u8 aAff[] = { SQLITE_AFF_BLOB, SQLITE_AFF_TEXT, SQLITE_AFF_NUMERIC, SQLITE_AFF_INTEGER,
                                 SQLITE_AFF_REAL };
      u8 aff = aAff[(r>>20)%5];
      kmFixDeps(s); printf("K %d %d %d\n", s, aff, enc);
      rc = sqlite3VdbeMemCast(p, aff, (u8)enc); printf("r %d\n", rc); kmState(s);
    }else if( op==16 || op==17 ){
      u8 aff = (u8)(SQLITE_AFF_NONE + (r>>20)%7);
      kmFixDeps(s); printf("A %d %d %d\n", s, aff, enc); sqlite3ValueApplyAffinity(p, aff, (u8)enc); kmState(s);
    }else if( op==18 ){
      kmFixDeps(s); printf("E %d %d\n", s, enc);
      rc = sqlite3VdbeChangeEncoding(p, enc); printf("r %d\n", rc); kmState(s);
    }else if( op==19 ){
      int w = (int)((r>>20)%4);
      if( w==3 && (p->flags & MEM_Zero)==0 ) w = 0;
      kmFixDeps(s);
      if( w==0 ){ printf("M %d\n", s); rc = sqlite3VdbeMemMakeWriteable(p); }
      else if( w==1 ){ printf("T %d\n", s); rc = sqlite3VdbeMemNulTerminate(p); }
      else if( w==2 ){ printf("Z %d\n", s); sqlite3VdbeMemZeroTerminateIfAble(p); rc = 0; }
      else{ printf("X %d\n", s); rc = sqlite3VdbeMemExpandBlob(p); }
      printf("r %d\n", rc); kmState(s);
    }else if( op==20 ){
      int e2 = enc | ((r>>20)%4==0 ? SQLITE_UTF16_ALIGNED : 0);
      const void *z;
      /* No caller passes SQLITE_UTF16_ALIGNED for a number: valueToText's stringify keeps the bit in enc. */
      if( (p->flags & (MEM_Str|MEM_Blob))==0 ) e2 = enc;
      kmFixDeps(s); printf("V %d %d\n", s, e2);
      z = sqlite3ValueText(p, (u8)e2);
      printf("r %d\n", z==0 ? 0 : (z==(const void*)p->z ? 1 : 2)); kmState(s);
    }else if( op==21 ){
      kmFixDeps(s); printf("W %d %d\n", s, enc); printf("r %d\n", sqlite3ValueBytes(p, (u8)enc)); kmState(s);
    }else if( op==22 ){
      kmFixDeps(s); printf("y %d\n", s); printf("r %d\n", sqlite3_value_numeric_type(p)); kmState(s);
    }else if( op==23 ){
      int w = (int)((r>>20)%4);
      if( w==0 ){ printf("I %d\n", s); printf("r %lld\n", sqlite3VdbeIntValue(p)); }
      else if( w==1 ){ double d = sqlite3VdbeRealValue(p); u64 b; memcpy(&b, &d, 8);
                       printf("R %d\n", s); printf("r %016llx\n", (unsigned long long)b); }
      else if( w==2 ){ int ifNull = (int)((r>>24)%3) - 1;
                       printf("b %d %d\n", s, ifNull); printf("r %d\n", sqlite3VdbeBooleanValue(p, ifNull)); }
      else{ printf("Y %d\n", s); printf("r %d\n", sqlite3_value_type(p)); }
    }else if( op==24 || op==25 ){
      int c = (int)((r>>20)%7) - 1;
      int res = sqlite3MemCompare(&aKm[s], &aKm[t], c<0 ? 0 : &aKmColl[c]);
      printf("c %d %d %d\n", s, t, c);
      printf("r %d\n", res<0 ? -1 : res>0);
    }else if( op==26 ){
      int type = (r>>20)%3==0 ? MEM_Static : MEM_Ephem;
      if( s==t ) continue;
      kmFixDeps(t); printf("h %d %d %d\n", t, s, type); sqlite3VdbeMemShallowCopy(&aKm[t], p, type); kmState(t);
    }else if( op==27 ){
      if( s==t ) continue;
      kmFixDeps(t); printf("k %d %d\n", t, s);
      rc = sqlite3VdbeMemCopy(&aKm[t], p); printf("r %d\n", rc); kmState(t);
    }else if( op==28 ){
      if( s==t ) continue;
      kmFixDeps(t); printf("v %d %d\n", t, s); sqlite3VdbeMemMove(&aKm[t], p); kmState(t); kmState(s);
    }else if( op==29 ){
      if( (r>>20)%2 || VdbeMemDynamic(p) ){ kmFixDeps(s); printf("e %d\n", s); sqlite3VdbeMemRelease(p); }
      else{ kmFixDeps(s); printf("w %d\n", s); sqlite3VdbeMemReleaseMalloc(p); }
      kmState(s);
      /* A released Mem is abandoned or overwritten: its z is gone. */
      printf("n %d\n", s); sqlite3VdbeMemSetNull(p); kmState(s);
    }else if( op==30 ){
      sqlite3_int64 lim = (r>>20)%2 ? 0 : sqlite3_memory_used() + (sqlite3_int64)((r>>24)%400);
      printf("H %lld\n", lim ? (long long)(lim - kmBase) : 0LL);
      sqlite3_hard_heap_limit64(lim);
    }else{
      if( kmDb==0 ) continue;
      if( (r>>20)%3==0 ){
        printf("o\n");
        sqlite3OomClear(kmDb);
      }else if( (r>>20)%3==1 ){
        int lim = (r>>24)%2 ? 1000000000 : (int)((r>>28)%60);
        printf("l %d\n", lim);
        sqlite3_limit(kmDb, SQLITE_LIMIT_LENGTH, lim);
      }else{
        printf("G %d\n", s); printf("r %d\n", sqlite3VdbeMemTooBig(p));
      }
    }
    kmGlobal();
  }
  sqlite3_hard_heap_limit64(0);
  printf("H 0\n");
  kmGlobal();
  kmDirected();
  for(k=0; k<KM_SLOTS; k++){ printf("e %d\n", k); sqlite3VdbeMemRelease(&aKm[k]); }
  kmGlobal();
  if( kmDb ) sqlite3_close(kmDb);
  kmDb = 0;
}

/* Record format known answers (E09 s2): records built from random values by the body of OP_MakeRecord, then
** unpacked (sqlite3VdbeRecordUnpack), compared (sqlite3VdbeRecordCompare and the comparator
** sqlite3VdbeFindCompare picks) and read column by column (the in-memory part of OP_Column). OP_MakeRecord and
** OP_Column are inlined in sqlite3VdbeExec, so their bodies are copied below (sqlite3.c 3.46.0, vdbe.c), with
** the cursor and overflow parts that need a b-tree left out and the error labels turned into return codes. */
static int katMakeRecord(Mem *pData0, int nField, const char *zAffinity, u8 encoding, int minWriteFileFormat,
                         Mem *pOut, sqlite3 *db){
  Mem *pRec; u64 nData; int nHdr; i64 nByte; i64 nZero; int nVarint; u32 serial_type; Mem *pLast;
  u32 len; u8 *zHdr; u8 *zPayload;
  nData = 0; nHdr = 0; nZero = 0;
  pLast = &pData0[nField-1];
  if( zAffinity ){
    pRec = pData0;
    do{
      applyAffinity(pRec, zAffinity[0], encoding);
      if( zAffinity[0]==SQLITE_AFF_REAL && (pRec->flags & MEM_Int) ){
        pRec->flags |= MEM_IntReal;
        pRec->flags &= ~(MEM_Int);
      }
      zAffinity++;
      pRec++;
    }while( zAffinity[0] );
  }
  pRec = pLast;
  do{
    if( pRec->flags & MEM_Null ){
      if( pRec->flags & MEM_Zero ){
        pRec->uTemp = 10;
      }else{
        pRec->uTemp = 0;
      }
      nHdr++;
    }else if( pRec->flags & (MEM_Int|MEM_IntReal) ){
      i64 i = pRec->u.i;
      u64 uu;
      if( i<0 ){ uu = ~i; }else{ uu = i; }
      nHdr++;
      if( uu<=127 ){
        if( (i&1)==i && minWriteFileFormat>=4 ){
          pRec->uTemp = 8+(u32)uu;
        }else{
          nData++;
          pRec->uTemp = 1;
        }
      }else if( uu<=32767 ){
        nData += 2; pRec->uTemp = 2;
      }else if( uu<=8388607 ){
        nData += 3; pRec->uTemp = 3;
      }else if( uu<=2147483647 ){
        nData += 4; pRec->uTemp = 4;
      }else if( uu<=140737488355327LL ){
        nData += 6; pRec->uTemp = 5;
      }else{
        nData += 8;
        if( pRec->flags & MEM_IntReal ){
          pRec->u.r = (double)pRec->u.i;
          pRec->flags &= ~MEM_IntReal;
          pRec->flags |= MEM_Real;
          pRec->uTemp = 7;
        }else{
          pRec->uTemp = 6;
        }
      }
    }else if( pRec->flags & MEM_Real ){
      nHdr++;
      nData += 8;
      pRec->uTemp = 7;
    }else{
      len = (u32)pRec->n;
      serial_type = (len*2) + 12 + ((pRec->flags & MEM_Str)!=0);
      if( pRec->flags & MEM_Zero ){
        serial_type += pRec->u.nZero*2;
        if( nData ){
          if( sqlite3VdbeMemExpandBlob(pRec) ){ sqlite3OomFault(db); return SQLITE_NOMEM; }
          len += pRec->u.nZero;
        }else{
          nZero += pRec->u.nZero;
        }
      }
      nData += len;
      nHdr += sqlite3VarintLen(serial_type);
      pRec->uTemp = serial_type;
    }
    if( pRec==pData0 ) break;
    pRec--;
  }while(1);
  if( nHdr<=126 ){
    nHdr += 1;
  }else{
    nVarint = sqlite3VarintLen(nHdr);
    nHdr += nVarint;
    if( nVarint<sqlite3VarintLen(nHdr) ) nHdr++;
  }
  nByte = nHdr+nData;
  if( nByte+nZero<=pOut->szMalloc ){
    pOut->z = pOut->zMalloc;
  }else{
    if( nByte+nZero>db->aLimit[SQLITE_LIMIT_LENGTH] ){
      return SQLITE_TOOBIG;
    }
    if( sqlite3VdbeMemClearAndResize(pOut, (int)nByte) ){
      sqlite3OomFault(db); return SQLITE_NOMEM;
    }
  }
  pOut->n = (int)nByte;
  pOut->flags = MEM_Blob;
  if( nZero ){
    pOut->u.nZero = nZero;
    pOut->flags |= MEM_Zero;
  }
  zHdr = (u8 *)pOut->z;
  zPayload = zHdr + nHdr;
  if( nHdr<0x80 ){
    *(zHdr++) = nHdr;
  }else{
    zHdr += sqlite3PutVarint(zHdr,nHdr);
  }
  pRec = pData0;
  while( 1 ){
    serial_type = pRec->uTemp;
    if( serial_type<=7 ){
      *(zHdr++) = serial_type;
      if( serial_type==0 ){
      }else{
        u64 v;
        if( serial_type==7 ){
          memcpy(&v, &pRec->u.r, sizeof(v));
        }else{
          v = pRec->u.i;
        }
        len = sqlite3SmallTypeSizes[serial_type];
        switch( len ){
          default: zPayload[7] = (u8)(v&0xff); v >>= 8;
                   zPayload[6] = (u8)(v&0xff); v >>= 8;
                   /* no break */ deliberate_fall_through
          case 6:  zPayload[5] = (u8)(v&0xff); v >>= 8;
                   zPayload[4] = (u8)(v&0xff); v >>= 8;
                   /* no break */ deliberate_fall_through
          case 4:  zPayload[3] = (u8)(v&0xff); v >>= 8;
                   /* no break */ deliberate_fall_through
          case 3:  zPayload[2] = (u8)(v&0xff); v >>= 8;
                   /* no break */ deliberate_fall_through
          case 2:  zPayload[1] = (u8)(v&0xff); v >>= 8;
                   /* no break */ deliberate_fall_through
          case 1:  zPayload[0] = (u8)(v&0xff);
        }
        zPayload += len;
      }
    }else if( serial_type<0x80 ){
      *(zHdr++) = serial_type;
      if( serial_type>=14 && pRec->n>0 ){
        memcpy(zPayload, pRec->z, pRec->n);
        zPayload += pRec->n;
      }
    }else{
      zHdr += sqlite3PutVarint(zHdr, serial_type);
      if( pRec->n ){
        memcpy(zPayload, pRec->z, pRec->n);
        zPayload += pRec->n;
      }
    }
    if( pRec==pLast ) break;
    pRec++;
  }
  return SQLITE_OK;
}

/* The fields of VdbeCursor that OP_Column uses for a record held whole in memory (szRow==payloadSize). */
#define KR_MAXCOL 72
typedef struct KatCsr KatCsr;
struct KatCsr {
  const u8 *aRow;
  u32 szRow, payloadSize;
  int cacheValid;
  u16 nHdrParsed;
  u32 iHdrOffset;
  u32 aType[KR_MAXCOL];
  u32 aOffset[KR_MAXCOL+1];
};
static int katColumn(KatCsr *pC, u32 p2, Mem *pDest, Mem *pDefault, u8 encoding, sqlite3 *db){
  u32 *aOffset = pC->aOffset;
  int len; int i; const u8 *zData; const u8 *zHdr; const u8 *zEndHdr; u64 offset64; u32 t;
  if( !pC->cacheValid ){
    pC->cacheValid = 1;
    if( (aOffset[0] = pC->aRow[0])<0x80 ){
      pC->iHdrOffset = 1;
    }else{
      pC->iHdrOffset = sqlite3GetVarint32(pC->aRow, aOffset);
    }
    pC->nHdrParsed = 0;
    if( pC->szRow<aOffset[0] ){
      /* the header is not all in aRow: with no b-tree behind it, the record is corrupt */
      return SQLITE_CORRUPT;
    }else{
      zData = pC->aRow;
      goto op_column_read_header;
    }
  }
  if( pC->nHdrParsed<=p2 ){
    if( pC->iHdrOffset<aOffset[0] ){
      zData = pC->aRow;
    op_column_read_header:
      i = pC->nHdrParsed;
      offset64 = aOffset[i];
      zHdr = zData + pC->iHdrOffset;
      zEndHdr = zData + aOffset[0];
      do{
        if( (pC->aType[i] = t = zHdr[0])<0x80 ){
          zHdr++;
          offset64 += sqlite3VdbeOneByteSerialTypeLen(t);
        }else{
          zHdr += sqlite3GetVarint32(zHdr, &t);
          pC->aType[i] = t;
          offset64 += sqlite3VdbeSerialTypeLen(t);
        }
        aOffset[++i] = (u32)(offset64 & 0xffffffff);
      }while( (u32)i<=p2 && zHdr<zEndHdr );
      if( (zHdr>=zEndHdr && (zHdr>zEndHdr || offset64!=pC->payloadSize))
       || (offset64 > pC->payloadSize)
      ){
        if( aOffset[0]==0 ){
          i = 0;
          zHdr = zEndHdr;
        }else{
          return SQLITE_CORRUPT;
        }
      }
      pC->nHdrParsed = i;
      pC->iHdrOffset = (u32)(zHdr - zData);
    }else{
      t = 0;
    }
    if( pC->nHdrParsed<=p2 ){
      if( pDefault ){
        sqlite3VdbeMemShallowCopy(pDest, pDefault, MEM_Static);
      }else{
        sqlite3VdbeMemSetNull(pDest);
      }
      return SQLITE_OK;
    }
  }else{
    t = pC->aType[p2];
  }
  if( VdbeMemDynamic(pDest) ){
    sqlite3VdbeMemSetNull(pDest);
  }
  if( pC->szRow>=aOffset[p2+1] ){
    zData = pC->aRow + aOffset[p2];
    if( t<12 ){
      sqlite3VdbeSerialGet(zData, t, pDest);
    }else{
      static const u16 aFlag[] = { MEM_Blob, MEM_Str|MEM_Term };
      pDest->n = len = (t-12)/2;
      pDest->enc = encoding;
      if( pDest->szMalloc < len+2 ){
        if( len>db->aLimit[SQLITE_LIMIT_LENGTH] ) return SQLITE_TOOBIG;
        pDest->flags = MEM_Null;
        if( sqlite3VdbeMemGrow(pDest, len+2, 0) ){ sqlite3OomFault(db); return SQLITE_NOMEM; }
      }else{
        pDest->z = pDest->zMalloc;
      }
      memcpy(pDest->z, zData, len);
      pDest->z[len] = 0;
      pDest->z[len+1] = 0;
      pDest->flags = aFlag[t&1];
    }
  }else{
    /* content past szRow is on overflow pages: unreachable when szRow==payloadSize */
    return SQLITE_INTERNAL;
  }
  return SQLITE_OK;
}

#define KR_RECS 8
#define KR_PAD 160
#define KR_BUFSZ 4096
static u8 aKrBuf[KR_RECS][KR_BUFSZ+KR_PAD];   /* records, zero padded: the fast comparators read ahead */
static int aKrLen[KR_RECS];
static int aKrFields[KR_RECS];
static Mem aKrOut[KR_RECS];                    /* the OP_MakeRecord output registers */
static Mem aKrIn[KR_MAXCOL];
static Mem aKrDest[4];                         /* OP_Column destinations */
static Mem krDefault;
static sqlite3 *krDb;
static sqlite3_int64 krBase;
static void krState(const char *zTag, int s, Mem *p){
  printf("= %s%d %x", zTag, s, p->flags);
  if( p->flags & (MEM_Str|MEM_Blob) ) printf(" n%d", p->n);
  printf(" %d", p->enc);
  if( p->flags & (MEM_Int|MEM_IntReal) ) printf(" i%lld", p->u.i);
  if( p->flags & MEM_Real ){ u64 b; memcpy(&b, &p->u.r, 8); printf(" r%016llx", (unsigned long long)b); }
  if( p->flags & MEM_Zero ) printf(" z%d", p->u.nZero);
  if( (p->flags & (MEM_Str|MEM_Blob))!=0 && p->z!=0 ){
    printf(" s");
    hexOut((const u8*)p->z, p->n);
    if( p->flags & MEM_Term ){
      printf(" t%02x", (u8)p->z[p->n]);
      if( p->enc!=SQLITE_UTF8 ) printf("%02x", (u8)p->z[p->n+1]);
    }
  }
  printf(" m%d\n", p->szMalloc);
}
static void krGlobal(void){
  printf("g %lld %d\n", (long long)(sqlite3_memory_used() - krBase), krDb->mallocFailed);
}
/* Random content for a text or blob value: n bytes (n even for UTF-16 text). */
static int krBytes(u8 *z, int maxN, int utf16){
  static const u8 aByte[] = { 'a', 'b', 'A', 'B', 'z', ' ', '0', '1', 0x00, 0xC3, 0xA9, 0xFF, 0x80 };
  u64 r = katNext();
  int n = (int)(r%4==0 ? (r>>8)%maxN : (r>>8)%12), i;
  if( utf16 ) n &= ~1;
  for(i=0; i<n; i++){
    u64 q = katNext();
    if( utf16 && (i&1)==1 ){ z[i] = (q%5==0) ? (u8)(q>>8) : 0; continue; }   /* mostly ASCII code units */
    z[i] = (q%3==0) ? (u8)(q>>8) : aByte[(q>>8)%sizeof(aByte)];
  }
  return n;
}
static void krValue(int k, u8 enc){
  Mem *p = &aKrIn[k];
  u64 r = katNext();
  int kind = (int)(r%16);
  u8 z[600];
  int n;
  sqlite3VdbeMemSetNull(p);
  if( kind==0 ){
    printf("f %d n\n", k);
  }else if( kind==1 ){
    printf("f %d N\n", k);
    p->flags = MEM_Null|MEM_Zero; p->n = 0; p->u.nZero = 0;
  }else if( kind<=5 ){
    static const i64 aEdge[] = { 0, 1, 2, -1, 127, 128, -128, -129, 32767, 32768, -32768, -32769, 8388607,
      8388608, -8388608, -8388609, 2147483647LL, 2147483648LL, -2147483648LL, -2147483649LL, 140737488355327LL,
      140737488355328LL, -140737488355328LL, -140737488355329LL, LARGEST_INT64, SMALLEST_INT64 };
    i64 x = kind<=3 ? (i64)((u64)aEdge[(r>>8)%(sizeof(aEdge)/sizeof(aEdge[0]))] + (r>>16)%3 - 1)
                    : (i64)katNext() >> ((r>>8)%64);
    if( kind==5 && (r>>20)%2 ){ printf("f %d j %lld\n", k, x); p->u.i = x; p->flags = MEM_IntReal; }
    else{ printf("f %d i %lld\n", k, x); sqlite3VdbeMemSetInt64(p, x); }
  }else if( kind<=7 ){
    double d = kmDouble(); u64 b; memcpy(&b, &d, 8);
    printf("f %d r %016llx\n", k, (unsigned long long)b);
    sqlite3VdbeMemSetDouble(p, d);
  }else if( kind<=11 ){
    /* text in the record's encoding; sometimes a number, for the affinities */
    static const char *azNum[] = { "12", "-7", "3.5", "1e3", " 42 ", "0x10", "9223372036854775808", "abc", "" };
    if( (r>>8)%3==0 ){
      const char *zN = azNum[(r>>12)%(sizeof(azNum)/sizeof(azNum[0]))];
      int j, m = (int)strlen(zN);
      if( enc==SQLITE_UTF8 ){ memcpy(z, zN, m); n = m; }
      else{
        for(j=0; j<m; j++){
          z[2*j+(enc==SQLITE_UTF16LE?0:1)] = (u8)zN[j]; z[2*j+(enc==SQLITE_UTF16LE?1:0)] = 0;
        }
        n = 2*m;
      }
    }else{
      n = krBytes(z, (r>>16)%5==0 ? 300 : 40, enc!=SQLITE_UTF8);
    }
    printf("f %d s ", k); hexStr((const char*)z, n); printf("\n");
    sqlite3VdbeMemSetStr(p, (const char*)z, n, enc, SQLITE_TRANSIENT);
  }else{
    int nz = 0;
    n = krBytes(z, (r>>16)%5==0 ? 300 : 30, 0);
    if( kind>=14 ) nz = (int)((r>>24)%20);
    printf("f %d b ", k); hexStr((const char*)z, n); printf(" %d\n", nz);
    sqlite3VdbeMemSetStr(p, (const char*)z, n, 0, SQLITE_TRANSIENT);
    if( nz ){ p->flags |= MEM_Zero; p->u.nZero = nz; }
  }
  krState("f", k, p);
}
static CollSeq aKrColl[4];
static int krLastN;                            /* fields of the last record made: the registers in use */
/* OP_MakeRecord over registers 0..nField-1 (already logged by "M" and "f" lines) into slot s. */
static void krMakeTail(int s, int nField, const char *zAff, int ff, u8 enc){
  int i, rc;
  rc = katMakeRecord(aKrIn, nField, zAff[0] ? zAff : 0, enc, ff, &aKrOut[s], krDb);
  printf("r %d\n", rc);
  for(i=0; i<nField; i++) krState("f", i, &aKrIn[i]);
  krState("o", s, &aKrOut[s]);
  krLastN = nField;
  if( rc==SQLITE_OK ){
    Mem *pO = &aKrOut[s];
    int n = pO->n + ((pO->flags & MEM_Zero) ? pO->u.nZero : 0);
    if( n<=KR_BUFSZ ){
      memset(aKrBuf[s], 0, sizeof(aKrBuf[s]));
      memcpy(aKrBuf[s], pO->z, pO->n);
      aKrLen[s] = n;
      aKrFields[s] = nField;
      printf("w %d %d\n", s, n);
    }
  }
}
/* Compares record a with the registers 0..nField-1 as an unpacked key (as OP_Found and OP_IdxGT do). */
static void krCompareRegs(int a, int nField, int nKey, int x, const char *zSort, const char *zColl, int dflt){
  KeyInfo *pKI;
  UnpackedRecord r;
  RecordCompare xCmp;
  int i, kind, res1, res2, e1, e2, q1, q2;
  printf("R %d %d %d %d %s %s %d\n", a, nField, nKey, x, zSort, zColl, dflt);
  pKI = sqlite3KeyInfoAlloc(krDb, nKey, x);
  if( pKI==0 ){ printf("r f\n"); return; }
  for(i=0; i<nKey+x; i++){
    pKI->aSortFlags[i] = (u8)(zSort[i]-'0');
    pKI->aColl[i] = (zColl[i]=='-' || zColl[i]=='4') ? 0 : &aKrColl[zColl[i]-'0'];
  }
  memset(&r, 0, sizeof(r));
  r.pKeyInfo = pKI;
  r.aMem = aKrIn;
  r.nField = (u16)nField;
  r.default_rc = (i8)dflt;
  res1 = sqlite3VdbeRecordCompare(aKrLen[a], aKrBuf[a], &r);
  e1 = r.errCode; q1 = r.eqSeen;
  r.errCode = 0; r.eqSeen = 0;
  xCmp = sqlite3VdbeFindCompare(&r);
  kind = xCmp==vdbeRecordCompareInt ? 1 : xCmp==vdbeRecordCompareString ? 2 : 0;
  res2 = xCmp(aKrLen[a], aKrBuf[a], &r);
  e2 = r.errCode; q2 = r.eqSeen;
  printf("r %d %d %d\n", res1<0 ? -1 : res1>0, e1, q1);
  printf("q %d %d %d\n", kind, r.r1, r.r2);
  printf("r %d %d %d\n", res2<0 ? -1 : res2>0, e2, q2);
  sqlite3KeyInfoUnref(pKI);
}
static void krDestructor(void *p){
  int d;
  for(d=0; d<4; d++){ if( aKrDest[d].z==p ) break; }
  printf("x %d\n", d);
  sqlite3_free(p);
}
/* A raw record into slot s. */
static void krRaw(int s, const u8 *z, int n){
  memset(aKrBuf[s], 0, sizeof(aKrBuf[s]));
  memcpy(aKrBuf[s], z, n);
  aKrLen[s] = n;
  aKrFields[s] = 1;
  printf("B %d ", s); hexStr((const char*)z, n); printf("\n");
}
static void krRead(int s, int nCol, int p2, int d, int dk){
  KatCsr csr;
  Mem *pDef = 0;
  int rc;
  memset(&csr, 0, sizeof(csr));
  csr.aRow = aKrBuf[s];
  csr.szRow = csr.payloadSize = (u32)aKrLen[s];
  printf("L %d %d\n", s, nCol);
  if( dk==1 ){ sqlite3VdbeMemSetInt64(&krDefault, 42); pDef = &krDefault; }
  printf("l %d %d %d\n", p2, d, dk);
  rc = katColumn(&csr, (u32)p2, &aKrDest[d], pDef, krDb->enc, krDb);
  printf("r %d\n", rc);
  if( rc ){
    Mem *pD = &aKrDest[d];
    printf("~ d%d %x %d %d m%d\n", d, pD->flags, pD->n, pD->enc, pD->szMalloc);
    printf("n %d\n", d);
    sqlite3VdbeMemSetNull(pD);
  }
  krState("d", d, &aKrDest[d]);
  krGlobal();
}
/* Cases the random operations reach rarely. */
static void krDirected(u8 enc){
  int k, i;
  u8 z[64];
  printf("o\n"); sqlite3OomClear(krDb); krGlobal();
  printf("T 1000000000\n"); sqlite3_limit(krDb, SQLITE_LIMIT_LENGTH, 1000000000); krGlobal();
  /* headers of 127, 128 and 129 bytes before the size varint: 63 two-byte serial types and 0 to 2 NULLs */
  for(k=0; k<3; k++){
    printf("M 0 %d 4 -\n", 63+k);
    memset(z, 'q', sizeof(z));
    for(i=0; i<63; i++){
      sqlite3VdbeMemSetNull(&aKrIn[i]);
      printf("f %d b ", i); hexStr((const char*)z, 58); printf(" 0\n");
      sqlite3VdbeMemSetStr(&aKrIn[i], (const char*)z, 58, 0, SQLITE_TRANSIENT);
      krState("f", i, &aKrIn[i]);
    }
    for(i=63; i<63+k; i++){
      sqlite3VdbeMemSetNull(&aKrIn[i]);
      printf("f %d n\n", i);
      krState("f", i, &aKrIn[i]);
    }
    krMakeTail(0, 63+k, "", 4, enc);
    krGlobal();
    krRead(0, 66, 62+k, 0, 0);
  }
  /* a text column exactly at SQLITE_LIMIT_LENGTH, then one byte over it */
  {
    int n = enc==SQLITE_UTF8 ? 10 : 20;
    for(i=0; i<n; i++) z[i] = enc==SQLITE_UTF8 ? (u8)('a'+i) : (i&1)==(enc==SQLITE_UTF16LE) ? 0 : (u8)('a'+i/2);
    printf("M 1 1 4 -\nf 0 s "); hexStr((const char*)z, n); printf("\n");
    sqlite3VdbeMemSetNull(&aKrIn[0]);
    sqlite3VdbeMemSetStr(&aKrIn[0], (const char*)z, n, enc, SQLITE_TRANSIENT);
    krState("f", 0, &aKrIn[0]);
    krMakeTail(1, 1, "", 4, enc);
    krGlobal();
    for(k=0; k<2; k++){
      printf("T %d\n", n-k); sqlite3_limit(krDb, SQLITE_LIMIT_LENGTH, n-k); krGlobal();
      printf("E 1\n"); sqlite3VdbeMemRelease(&aKrDest[1]); krState("d", 1, &aKrDest[1]); krGlobal();
      krRead(1, 1, 0, 1, 0);
    }
    printf("T 1000000000\n"); sqlite3_limit(krDb, SQLITE_LIMIT_LENGTH, 1000000000); krGlobal();
    /* compare that text record with the text in register 0, BINARY: the string fast path */
    krCompareRegs(1, 1, 1, 1, "00", "--", 0);
    krGlobal();
  }
  /* a record whose header size is 0, read with and without a default */
  {
    static const u8 aZero[] = { 0x00, 0x01, 0x05 };
    krRaw(2, aZero, 3);
    krRead(2, 2, 0, 2, 0);
    krRead(2, 2, 1, 2, 1);
  }
  /* a record with a byte after its last value: corrupt once the whole header is read */
  {
    static const u8 aLong[] = { 0x02, 0x01, 0x05, 0x99 };
    krRaw(6, aLong, 4);
    krRead(6, 2, 0, 3, 0);
  }
  /* a stored NaN: read, unpacked, against a NULL, a real and an integer */
  {
    static const u8 aNaN[] = { 0x02, 0x07, 0x7f, 0xf8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01 };
    krRaw(3, aNaN, 10);
    krRead(3, 1, 0, 2, 0);
    printf("U 3 1 1\n");
    {
      KeyInfo *pKI = sqlite3KeyInfoAlloc(krDb, 1, 1);
      UnpackedRecord *pU = sqlite3VdbeAllocUnpackedRecord(pKI);
      memset(pU->aMem, 0, sizeof(Mem)*pU->nField);
      pU->r1 = pU->r2 = 0; pU->u.i = 0; pU->n = 0; pU->errCode = 0; pU->eqSeen = 0;
      krGlobal();
      sqlite3VdbeRecordUnpack(pKI, aKrLen[3], aKrBuf[3], pU);
      printf("u %d %d\n", pU->nField, pU->default_rc);
      for(i=0; i<pU->nField; i++) krState("u", i, &pU->aMem[i]);
      sqlite3DbFree(krDb, pU);
      sqlite3KeyInfoUnref(pKI);
    }
    krGlobal();
    for(k=0; k<3; k++){
      sqlite3VdbeMemSetNull(&aKrIn[0]);
      if( k==0 ){ printf("M 7 1 4 -\nf 0 n\n"); }
      if( k==1 ){ printf("M 7 1 4 -\nf 0 r 3ff0000000000000\n"); sqlite3VdbeMemSetDouble(&aKrIn[0], 1.0); }
      if( k==2 ){ printf("M 7 1 4 -\nf 0 i 5\n"); sqlite3VdbeMemSetInt64(&aKrIn[0], 5); }
      krState("f", 0, &aKrIn[0]);
      krMakeTail(7, 1, "", 4, enc);
      krGlobal();
      krCompareRegs(3, 1, 1, 1, "00", "--", 0);
      krGlobal();
    }
  }
  /* a first serial type of 2^31 (a 5-byte varint), against a text key: C's int reads it negative */
  {
    static const u8 aBig[] = { 0x06, 0x88, 0x80, 0x80, 0x80, 0x00 };
    static const u8 aU8[] = { 'a', 'b' }, aLe[] = { 'a', 0, 'b', 0 }, aBe[] = { 0, 'a', 0, 'b' };   /* "ab" */
    const u8 *zT = enc==SQLITE_UTF8 ? aU8 : enc==SQLITE_UTF16LE ? aLe : aBe;
    int nT = enc==SQLITE_UTF8 ? 2 : 4;
    printf("M 7 1 4 -\nf 0 s "); hexStr((const char*)zT, nT); printf("\n");
    sqlite3VdbeMemSetNull(&aKrIn[0]);
    sqlite3VdbeMemSetStr(&aKrIn[0], (const char*)zT, nT, enc, SQLITE_TRANSIENT);
    krState("f", 0, &aKrIn[0]);
    krMakeTail(7, 1, "", 4, enc);
    krGlobal();
    krRaw(4, aBig, 6);
    krCompareRegs(4, 1, 1, 1, "00", "--", 0);
    krGlobal();
  }
  /* a zero-blob key (MEM_Zero, no bytes) against blobs of zeros and not */
  {
    static const u8 aZb[] = { 0x02, 0x16, 0, 0, 0, 0, 0 };
    static const u8 aNz[] = { 0x02, 0x16, 0, 0, 1, 0, 0 };
    printf("M 7 1 4 -\nf 0 b - 5\n");
    sqlite3VdbeMemSetNull(&aKrIn[0]);
    sqlite3VdbeMemSetStr(&aKrIn[0], "", 0, 0, SQLITE_TRANSIENT);
    aKrIn[0].flags |= MEM_Zero; aKrIn[0].u.nZero = 5;
    krState("f", 0, &aKrIn[0]);
    krMakeTail(7, 1, "", 4, enc);
    krGlobal();
    for(k=0; k<3; k++){
      if( k<2 ){ krRaw(5, k==0 ? aZb : aNz, 7); }else{ static const u8 aZ3[] = { 0x02, 0x12, 0, 0, 0 }; krRaw(5, aZ3, 5); }
      krCompareRegs(5, 1, 1, 1, "00", "--", 0);
      krGlobal();
    }
  }
  /* a column read into a register holding a MEM_Dyn value: its destructor runs first */
  {
    char *zDyn = sqlite3_mprintf("dyn!");
    printf("D 2\n");
    sqlite3VdbeMemSetStr(&aKrDest[2], zDyn, 4, SQLITE_UTF8, krDestructor);
    krState("d", 2, &aKrDest[2]);
    krGlobal();
    krRead(1, 1, 0, 2, 0);
  }
}
static void krRecord(int v){
  int k, nOp = 2000;
  u8 enc = (u8)(1 + v);
  katState ^= (u64)(v+11) * 0xD1B54A32D192ED03ULL;
  if( sqlite3_open(":memory:", &krDb)!=SQLITE_OK ){ printf("open failed\n"); exit(1); }
  sqlite3_db_config(krDb, SQLITE_DBCONFIG_LOOKASIDE, (void*)0, 0, 0);
  krDb->enc = enc;
  printf("V %d\n", enc);
  memset(aKrOut, 0, sizeof(aKrOut));
  memset(aKrIn, 0, sizeof(aKrIn));
  memset(aKrDest, 0, sizeof(aKrDest));
  memset(aKrBuf, 0, sizeof(aKrBuf));
  for(k=0; k<KR_RECS; k++){ sqlite3VdbeMemInit(&aKrOut[k], krDb, MEM_Null); aKrLen[k] = 0; aKrFields[k] = 0; }
  for(k=0; k<KR_MAXCOL; k++) sqlite3VdbeMemInit(&aKrIn[k], krDb, MEM_Null);
  for(k=0; k<4; k++) sqlite3VdbeMemInit(&aKrDest[k], krDb, MEM_Null);
  memset(&krDefault, 0, sizeof(krDefault));
  sqlite3VdbeMemInit(&krDefault, krDb, MEM_Null);
  memset(aKrColl, 0, sizeof(aKrColl));
  aKrColl[0].enc = enc; aKrColl[0].xCmp = binCollFunc;
  aKrColl[1].enc = SQLITE_UTF8; aKrColl[1].xCmp = nocaseCollatingFunc;
  aKrColl[2].enc = SQLITE_UTF8; aKrColl[2].xCmp = rtrimCollFunc;
  aKrColl[3].enc = SQLITE_UTF8; aKrColl[3].xCmp = binCollFunc;
  krBase = sqlite3_memory_used();
  for(k=0; k<nOp; k++){
    u64 r = katNext();
    int op = (int)(r%16);
    if( op<=4 ){
      /* make a record into slot s */
      int s = (int)((r>>8)%KR_RECS), nField, ff, i, rc;
      char zAff[KR_MAXCOL+1];
      nField = (r>>12)%8==0 ? 1 + (int)((r>>16)%KR_MAXCOL) : 1 + (int)((r>>16)%6);
      ff = (r>>24)%6==0 ? 1 : 4;
      zAff[0] = 0;
      if( (r>>28)%2 ){
        int nAff = 1 + (int)((r>>32)%nField);
        for(i=0; i<nAff; i++) zAff[i] = (char)(SQLITE_AFF_BLOB + katNext()%5);
        zAff[nAff] = 0;
      }
      printf("M %d %d %d %s\n", s, nField, ff, zAff[0] ? zAff : "-");
      for(i=0; i<nField; i++) krValue(i, enc);
      krMakeTail(s, nField, zAff, ff, enc);
      (void)rc;
    }else if( op<=6 ){
      /* corrupt a record: change one byte, or cut it short */
      int s = (int)((r>>8)%KR_RECS);
      if( aKrLen[s]==0 ) continue;
      if( (r>>12)%2 ){
        int at = (int)((r>>16)%aKrLen[s]);
        int b = (int)((r>>32)%256);
        printf("X %d %d %d\n", s, at, b);
        aKrBuf[s][at] = (u8)b;
      }else{
        int n = (int)((r>>16)%(aKrLen[s]+1));
        printf("Y %d %d\n", s, n);
        aKrLen[s] = n;
        memset(&aKrBuf[s][n], 0, KR_BUFSZ+KR_PAD-n);
      }
    }else if( op<=8 ){
      /* unpack a record */
      int s = (int)((r>>8)%KR_RECS), nKey = (int)((r>>16)%(1+KR_MAXCOL)), x = 1 + (int)((r>>24)%3), i;
      KeyInfo *pKI;
      UnpackedRecord *pU;
      if( aKrLen[s]==0 ) continue;
      if( nKey==0 ) nKey = 1;
      printf("U %d %d %d\n", s, nKey, x);
      pKI = sqlite3KeyInfoAlloc(krDb, nKey, x);
      if( pKI==0 ){ printf("r f\n"); krGlobal(); continue; }
      pU = sqlite3VdbeAllocUnpackedRecord(pKI);
      if( pU==0 ){ printf("r f\n"); sqlite3KeyInfoUnref(pKI); krGlobal(); continue; }
      /* the allocation is not zeroed: clear what a caller leaves unset (r1 and r2 when FindCompare picks
      ** the general comparator, the Mems' unused fields) */
      memset(pU->aMem, 0, sizeof(Mem)*pU->nField);
      pU->r1 = pU->r2 = 0; pU->u.i = 0; pU->n = 0; pU->errCode = 0; pU->eqSeen = 0;
      krGlobal();
      sqlite3VdbeRecordUnpack(pKI, aKrLen[s], aKrBuf[s], pU);
      printf("u %d %d\n", pU->nField, pU->default_rc);
      for(i=0; i<pU->nField; i++) krState("u", i, &pU->aMem[i]);
      sqlite3DbFree(krDb, pU);
      sqlite3KeyInfoUnref(pKI);
    }else if( op==11 ){
      /* compare a record with the registers of the last record made */
      int a = (int)((r>>8)%KR_RECS), n = krLastN, i, nF, x;
      char zSort[KR_MAXCOL+4], zColl[KR_MAXCOL+4];
      if( aKrLen[a]==0 || n==0 ) continue;
      for(i=0; i<n; i++){
        if( (aKrIn[i].flags & MEM_Zero) && aKrIn[i].n>0 ) break;   /* never a register key (asserted in C) */
      }
      if( i<n ) continue;
      nF = 1 + (int)((r>>12)%n);
      x = 1 + (int)((r>>20)%3);
      for(i=0; i<n+x; i++){
        u64 q = katNext();
        zSort[i] = (char)('0' + (q%3==0 ? (q>>8)%4 : 0));
        zColl[i] = (char)((q>>16)%3==0 ? '0' + (q>>20)%5 : '-');
      }
      zSort[n+x] = 0; zColl[n+x] = 0;
      krCompareRegs(a, nF, n, x, zSort, zColl, (int)((r>>32)%3) - 1);
    }else if( op<=10 ){
      /* compare record a with record b unpacked */
      int a = (int)((r>>8)%KR_RECS), b = (int)((r>>12)%KR_RECS), nKey, x, i, nF, dflt;
      int kind, res1, res2, e1, e2, q1, q2;
      KeyInfo *pKI;
      UnpackedRecord *pU;
      RecordCompare xCmp;
      char zSort[KR_MAXCOL+4], zColl[KR_MAXCOL+4];
      if( aKrLen[a]==0 || aKrLen[b]==0 ) continue;
      nKey = (r>>16)%3==0 ? 1 + (int)((r>>18)%KR_MAXCOL) : 1 + (int)((r>>18)%(aKrFields[b]>0 ? aKrFields[b] : 1));
      x = 1 + (int)((r>>26)%3);
      for(i=0; i<nKey+x; i++){
        u64 q = katNext();
        zSort[i] = (char)('0' + (q%3==0 ? (q>>8)%4 : 0));
        zColl[i] = (char)((q>>16)%3==0 ? '0' + (q>>20)%5 : '-');
      }
      zSort[nKey+x] = 0; zColl[nKey+x] = 0;
      dflt = (int)((r>>32)%3) - 1;
      printf("C %d %d %d %d %s %s %d\n", a, b, nKey, x, zSort, zColl, dflt);
      pKI = sqlite3KeyInfoAlloc(krDb, nKey, x);
      if( pKI==0 ){ printf("r f\n"); krGlobal(); continue; }
      for(i=0; i<nKey+x; i++){
        pKI->aSortFlags[i] = (u8)(zSort[i]-'0');
        pKI->aColl[i] = zColl[i]=='-' ? 0 : &aKrColl[(zColl[i]-'0')%4];
        if( zColl[i]=='4' ) pKI->aColl[i] = 0;
      }
      pU = sqlite3VdbeAllocUnpackedRecord(pKI);
      if( pU==0 ){ printf("r f\n"); sqlite3KeyInfoUnref(pKI); krGlobal(); continue; }
      /* the allocation is not zeroed: clear what a caller leaves unset (r1 and r2 when FindCompare picks
      ** the general comparator, the Mems' unused fields) */
      memset(pU->aMem, 0, sizeof(Mem)*pU->nField);
      pU->r1 = pU->r2 = 0; pU->u.i = 0; pU->n = 0; pU->errCode = 0; pU->eqSeen = 0;
      sqlite3VdbeRecordUnpack(pKI, aKrLen[b], aKrBuf[b], pU);
      nF = pU->nField;
      if( nF==0 ){ printf("u 0\n"); sqlite3DbFree(krDb, pU); sqlite3KeyInfoUnref(pKI); krGlobal(); continue; }
      if( (r>>40)%3==0 ) nF = 1 + (int)((r>>44)%nF);
      pU->nField = (u16)nF;
      pU->default_rc = (i8)dflt;
      printf("u %d\n", nF);
      pU->errCode = 0; pU->eqSeen = 0;
      res1 = sqlite3VdbeRecordCompare(aKrLen[a], aKrBuf[a], pU);
      e1 = pU->errCode; q1 = pU->eqSeen;
      pU->errCode = 0; pU->eqSeen = 0;
      xCmp = sqlite3VdbeFindCompare(pU);
      kind = xCmp==vdbeRecordCompareInt ? 1 : xCmp==vdbeRecordCompareString ? 2 : 0;
      res2 = xCmp(aKrLen[a], aKrBuf[a], pU);
      e2 = pU->errCode; q2 = pU->eqSeen;
      printf("r %d %d %d\n", res1<0 ? -1 : res1>0, e1, q1);
      printf("q %d %d %d\n", kind, pU->r1, pU->r2);
      printf("r %d %d %d\n", res2<0 ? -1 : res2>0, e2, q2);
      sqlite3DbFree(krDb, pU);
      sqlite3KeyInfoUnref(pKI);
    }else if( op<=13 ){
      /* read columns of a record, in random order, through one cursor */
      int s = (int)((r>>8)%KR_RECS), nCol, j, nRead;
      KatCsr csr;
      if( aKrLen[s]==0 ) continue;
      nCol = 1 + (int)((r>>12)%KR_MAXCOL);
      nRead = 1 + (int)((r>>20)%6);
      printf("L %d %d\n", s, nCol);
      memset(&csr, 0, sizeof(csr));
      csr.aRow = aKrBuf[s];
      csr.szRow = csr.payloadSize = (u32)aKrLen[s];
      for(j=0; j<nRead; j++){
        u64 q = katNext();
        int p2 = (int)(q%nCol), d = (int)((q>>8)%4), dk = (int)((q>>12)%3), rc;
        Mem *pDef = 0;
        if( dk==1 ){ sqlite3VdbeMemSetInt64(&krDefault, 42); pDef = &krDefault; }
        if( dk==2 ){ sqlite3VdbeMemSetStr(&krDefault, "dflt", 4, SQLITE_UTF8, SQLITE_STATIC); pDef = &krDefault; }
        printf("l %d %d %d\n", p2, d, dk);
        rc = katColumn(&csr, (u32)p2, &aKrDest[d], pDef, enc, krDb);
        printf("r %d\n", rc);
        if( rc ){
          /* a failed read leaves the register half set (TOOBIG: the new length on the old buffer); the VDBE's
          ** abort releases it */
          Mem *pD = &aKrDest[d];
          printf("~ d%d %x %d %d m%d\n", d, pD->flags, pD->n, pD->enc, pD->szMalloc);
          printf("n %d\n", d);
          sqlite3VdbeMemSetNull(pD);
          krState("d", d, pD);
          break;
        }
        krState("d", d, &aKrDest[d]);
      }
      /* the destinations may point into the record: make them their own, as the next opcode would */
      for(j=0; j<4; j++){
        if( aKrDest[j].flags & (MEM_Ephem|MEM_Static) ){
          printf("m %d\n", j);
          printf("r %d\n", sqlite3VdbeMemMakeWriteable(&aKrDest[j]));
          krState("d", j, &aKrDest[j]);
        }
      }
    }else if( op==14 ){
      sqlite3_int64 lim = (r>>8)%3 ? 0 : sqlite3_memory_used() + (sqlite3_int64)((r>>12)%600);
      printf("H %lld\n", lim ? (long long)(lim - krBase) : 0LL);
      sqlite3_hard_heap_limit64(lim);
    }else{
      if( (r>>8)%2 ){
        printf("o\n");
        sqlite3OomClear(krDb);
      }else{
        int lim = (r>>12)%3 ? 1000000000 : (int)((r>>16)%200);
        printf("T %d\n", lim);
        sqlite3_limit(krDb, SQLITE_LIMIT_LENGTH, lim);
      }
    }
    krGlobal();
  }
  sqlite3_hard_heap_limit64(0);
  printf("H 0\n");
  krDirected(enc);
  for(k=0; k<KR_RECS; k++) sqlite3VdbeMemRelease(&aKrOut[k]);
  for(k=0; k<KR_MAXCOL; k++) sqlite3VdbeMemRelease(&aKrIn[k]);
  for(k=0; k<4; k++) sqlite3VdbeMemRelease(&aKrDest[k]);
  sqlite3VdbeMemRelease(&krDefault);
  printf("e\n");
  krGlobal();
  sqlite3_close(krDb);
  krDb = 0;
}

/* ---- tokenize.c: sqlite3GetToken, the token loop of sqlite3RunParser, sqlite3Normalize ---- */

/* The token loop of sqlite3RunParser, with the parser replaced by a log of the tokens it would get; the parser
** "fails" (pParse->rc!=SQLITE_OK) after nStop tokens (never when nStop<0). The interrupt check and the error
** message are left out: an unrecognized token logs its offset and length. */
static void ktRun(const char *zSql0, int n0, int mxSqlLen0, int nStop){
  const char *zSql = zSql0;
  int mxSqlLen = mxSqlLen0;
  int n = 0, tokenType, lastTokenParsed = -1, nTok = 0, rc = 0, errOff = 0, errN = 0;
  char aLog[20000]; int nLog = 0;
  aLog[0] = 0;
  while( 1 ){
    n = sqlite3GetToken((u8*)zSql, &tokenType);
    mxSqlLen -= n;
    if( mxSqlLen<0 ){ rc = SQLITE_TOOBIG; break; }
    if( tokenType>=TK_WINDOW ){
      if( tokenType==TK_SPACE ){ zSql += n; continue; }
      if( zSql[0]==0 ){
        if( lastTokenParsed==TK_SEMI ){
          tokenType = 0;
        }else if( lastTokenParsed==0 ){
          break;
        }else{
          tokenType = TK_SEMI;
        }
        n = 0;
      }else if( tokenType==TK_WINDOW ){
        tokenType = analyzeWindowKeyword((const u8*)&zSql[6]);
      }else if( tokenType==TK_OVER ){
        tokenType = analyzeOverKeyword((const u8*)&zSql[4], lastTokenParsed);
      }else if( tokenType==TK_FILTER ){
        tokenType = analyzeFilterKeyword((const u8*)&zSql[6], lastTokenParsed);
      }else if( tokenType!=TK_QNUMBER ){
        rc = SQLITE_ERROR; errOff = (int)(zSql - zSql0); errN = n;
        break;
      }
    }
    nLog += snprintf(&aLog[nLog], sizeof(aLog)-nLog, " %d,%d,%d", tokenType, (int)(zSql - zSql0), n);
    nTok++;
    lastTokenParsed = tokenType;
    zSql += n;
    if( nStop>=0 && nTok>=nStop ) break;
  }
  printf("r "); hexOrDash(zSql0, n0);
  printf(" %d %d %d %d %d %d%s\n", mxSqlLen0, nStop, rc, (int)(zSql - zSql0), errOff, errN, aLog);
}

/* Every token of z[0..n) as sqlite3GetToken splits it: "type,length" pairs, until the NUL. */
static void ktTokens(const char *z, int n){
  int i = 0;
  printf("g "); hexOrDash(z, n);
  while( 1 ){
    int t, m = sqlite3GetToken((const u8*)&z[i], &t);
    printf(" %d,%d", t, m);
    if( m==0 ) break;
    i += m;
  }
  printf("\n");
}

/* sqlite3Normalize of z with the statement's double-quoted strings azDbl (nDbl of them) and the length limit. */
static void ktNormalize(sqlite3 *db, const char *z, int n, const char **azDbl, int nDbl, int mxLen){
  Vdbe v;
  char *zOut;
  int i;
  memset(&v, 0, sizeof(v));
  v.db = db;
  for(i=0; i<nDbl; i++) sqlite3VdbeAddDblquoteStr(db, &v, azDbl[i]);
  sqlite3_limit(db, SQLITE_LIMIT_LENGTH, mxLen);
  zOut = sqlite3Normalize(&v, z);
  printf("n "); hexOrDash(z, n);
  printf(" %d", mxLen);
  if( nDbl==0 ) printf(" -");
  for(i=0; i<nDbl; i++){ printf(i ? "," : " "); hexOrDash(azDbl[i], (int)strlen(azDbl[i])); }
  printf(" "); if( zOut ) hexOrDash(zOut, (int)strlen(zOut)); else printf("!");
  printf("\n");
  sqlite3_free(zOut);
  while( v.pDblStr ){ DblquoteStr *p = v.pDblStr; v.pDblStr = p->pNextStr; sqlite3DbFree(db, p); }
}

static void katToken(void){
  static const char *azPiece[] = {
    /* spaces and comments */
    " ", "\t", "\n", "\r\f", "\v", "--c\n", "--c", "-- x", "/*x*/", "/**/", "/*", "/*x", "/*x*", "/*x**/", "/* a */",
    "\xef\xbb\xbf", "\xef\xbb", "\xef",
    /* operators */
    "-", "->", "->>", "-->", "(", ")", ";", "+", "*", "/", "%", "=", "==", "<", "<=", "<>", "<<", ">", ">=", ">>",
    "!", "!=", "|", "||", ",", "&", "~", ".", "^", "\\", "{", "}",
    /* quotes */
    "'s'", "'it''s'", "'s", "''", "\"d\"", "\"d\"\"e\"", "\"d", "`g`", "`g``h`", "`g", "[a]", "[a", "[]", "[a]]",
    "[x]", "`abc`", "\"select\"", "\"Sel ect\"", "\"x\"", "\"abc\"", "\"window\"", "'sel'", "[Over]", "\"a\"\"b\"",
    /* blobs and x */
    "x'0a'", "X'AbCd'", "x''", "x'abc'", "x'0g'", "x'0a", "x", "X", "xy", "x1",
    /* numbers */
    "1", "123", "1.5", ".5", "1.", "1e5", "1E+5", "1e-3", "1e", "1e+", "1ex", "0x1F", "0X1f", "0x", "0xg", "0x_1",
    "1_000", "1__0", "1_", "0x1_F", "1.2_3", "1e1_0", "12abc", "1.2.3", "007", "1\xc3\xa9", "1$", "0x1fz", "._1",
    /* variables */
    "?", "?12", "?a", ":a", ":", "@b", "@", "$c", "$", "#d", "#", "$a(b c)", "$a(x)", "$a(", "$a()", "$a::b", "$a:b",
    ":a::", "$::", "@1",
    /* identifiers and keywords */
    "select", "SELECT", "SeLeCt", "from", "where", "t1", "_x", "a_b", "a$b", "abc", "selects", "sel", "\xc3\xa9t\xc3\xa9",
    "t\xc3\xa9", "s\xc3\xa9", "\xe2\x82\xac", "\x80", "\xff", "\x01", "\x7f", "rowid", "join", "LEFT", "natural",
    "as", "AS", "window", "WINDOW", "over", "OVER", "filter", "FILTER", "partition", "by", "order", "range",
    "explain", "replace", "abort", "key", "null", "NULL", "is", "not", "in", "IN", "values", "_", "__",
    "sum(x)", "count(*)", "w", "w1",
    /* window phrases */
    "window w as (", "WINDOW w AS (partition by x)", "sum(x) over (", "sum(x) over w", "sum(x) over",
    "count(*) filter (where x)", "count(*) filter", ") over (", ") filter (", ") over w", ") over select",
    "window 'w' as", "window [w] as", "window join as", "window window as", "window over as", "window select as",
    "window w join", "window replace as", ") over replace", ") over 'w'", ") over ;", "over (", "filter (",
  };
  static const char *azSql[] = {
    "", ";", " ", "select 1", "SELECT * FROM t1 WHERE x=1;", "select 'a''b', x'0102', 1.5e3, ?1, :n, @v, $t(x)",
    "SELECT sum(x) OVER (PARTITION BY y) FROM t WINDOW w AS (ORDER BY z)", "select count(*) filter (where x>1) from t",
    "select x over from t", "select over from t", "select filter from t", "create table window(x)",
    "select x as window from t", "select 1 window", "select 1 -- c", "select 1 /* c", "select 1 /*", "x->'a'->>'b'",
    "select 0x7fffffffffffffff, 1_000_000, 0x_1", "select 1_", "select \"a\" from \"t\"", "select [a b] from [t]",
    "select `a` from `t`", "\xef\xbb\xbfselect 1", "select \xc3\xa9", "select !", "select 1 !", "select #", "?", "$",
    "select 'abc", "select \"abc", "select [abc", "select x'abc'", "select x'0g'", "select 12abc", "select 1.2.3",
    "select a from t where b in (1,2,3)", "select a from t where b in (select c from d)",
    "select a from t where b in (1, (2), 3) and c in (4)", "SELECT * FROM t WHERE x IS NULL AND y IS NOT NULL",
    "SELECT * FROM t WHERE x = NULL", "select NOT NULL", "SELECT \"x\" FROM t", "select \"select\" from \"a b\"",
    "select \"abc\" from t", "select \"x\"\"y\"", "select [Mixed] from \"UPPER\"", "insert into t values (1, 'a', x'00')",
    "select ;; select", "select 1;", "select 1; ", "select 1 ;", "select(1)", "select-1", "select a.b.c from x.y",
    "select\ta\nfrom\rt", "SELECT \"\xc3\xa9\" FROM t", "select 1\x01", "select \x80\x81", "select a in (b",
    "select a in (b))", "select ((a in (1,2)))", "select a in ()", "select x from t where a in (1) or b in (2,3,4)",
    "select [x], `abc`, \"y\" from t", "select `x` from [abc]", "select 1 where 2 in (select 3)",
    "select 1 where 2 in (select *)", "select 1 where 2 in (values(1))", "select a in (select 1) in (2, 3)",
  };
  static const char *azDbl[] = { "x", "abc", "select", "a b", "\xc3\xa9", "y" };
  int nPiece = (int)(sizeof(azPiece)/sizeof(azPiece[0]));
  int nSql = (int)(sizeof(azSql)/sizeof(azSql[0]));
  int i, k;
  sqlite3 *db = 0;
  printf("# tokenize.c known answers (oracle/kat): g hex type,len...; "
         "r hex mxLen nStop rc tail errOff errN type,off,len...; n hex mxLen dbl,... out\n");
  sqlite3_open(":memory:", &db);
  for(i=0; i<nSql + nPiece + 2500; i++){
    char z[600];
    int n = 0;
    if( i<nSql ){
      n = (int)strlen(azSql[i]); memcpy(z, azSql[i], n);
    }else if( i<nSql + nPiece ){
      n = (int)strlen(azPiece[i-nSql]); memcpy(z, azPiece[i-nSql], n);
    }else if( i%7==0 ){
      /* random bytes, NUL included */
      int m = 1 + (int)(katNext()%24);
      for(k=0; k<m; k++){
        u64 r = katNext();
        z[n++] = (char)(r%4==0 ? " '\"`[]x0.e_-/*$:(?"[(r>>8)%18] : (r>>16)&0xff);
      }
    }else{
      int nP = 1 + (int)(katNext()%14);
      for(k=0; k<nP; k++){
        const char *zP = azPiece[katNext()%nPiece];
        int m = (int)strlen(zP);
        memcpy(&z[n], zP, m); n += m;
        if( katNext()%3==0 ) z[n++] = ' ';
      }
      if( katNext()%4==0 ) z[n++] = ';';
    }
    z[n] = 0;
    ktTokens(z, n);
    {
      int mx = (katNext()%5==0) ? (int)(katNext()%(n+2)) : 1000000000;
      int nStop = (katNext()%6==0) ? (int)(katNext()%6) : -1;
      ktRun(z, n, mx, nStop);
    }
    if( i<nSql || i%2==0 ){
      const char *az[4];
      int nDbl = (int)(katNext()%3), mxLen = 1000000000;
      for(k=0; k<nDbl; k++) az[k] = azDbl[katNext()%(sizeof(azDbl)/sizeof(azDbl[0]))];
      if( katNext()%8==0 ) mxLen = (int)(katNext()%(n+4));
      ktNormalize(db, z, n, az, nDbl, mxLen);
    }
  }
  sqlite3_close(db);
}

/* ---- parse.c: lemon's driver on the real tables (decision 0006) ----
** kpParser is sqlite3Parser with the grammar's actions removed, as lemon generates it for SQLite's settings
** (YYNOERRORRECOVERY, YYFALLBACK, YYWILDCARD, a growable stack): it calls the amalgamation's own
** yy_find_shift_action and yy_find_reduce_action on its tables, and logs each step. kpRun is the token loop of
** sqlite3RunParser feeding it, with the error messages sqlite3ErrorMsg would record. */
#include "parse_corpus.h"

typedef struct KpEntry { int stateno; int major; } KpEntry;
static KpEntry *kpStack = 0;
static int kpTos, kpEnd;
static char *kpLog = 0; static int nKpLog, nKpLogAlloc;
static int kpRc;                  /* pParse->rc */
static char kpMsg[1200];          /* pParse->zErrMsg */
static int kpHasMsg, kpErrOff;
static int kpNErr;                /* pParse->nErr */

static void kpOut(const char *zFmt, int v){
  if( nKpLog + 24 > nKpLogAlloc ){
    nKpLogAlloc = nKpLogAlloc*2 + 4096;
    kpLog = realloc(kpLog, nKpLogAlloc);
  }
  nKpLog += snprintf(&kpLog[nKpLog], 24, zFmt, v);
}
static void kpGrow(void){
  int oldSize = 1 + kpEnd;
  int newSize = oldSize*2 + 100;
  kpStack = realloc(kpStack, newSize*sizeof(KpEntry));
  kpEnd = newSize - 1;
}
/* sqlite3ErrorMsg with a %T of the token at zSql[off], n bytes long */
static void kpErrorT(const char *zPre, const char *zSql, int off, int n, const char *zPost){
  snprintf(kpMsg, sizeof(kpMsg), "%s%.*s%s", zPre, n, &zSql[off], zPost);
  kpHasMsg = 1;
  kpErrOff = n>0 ? off : -1;
  kpRc = SQLITE_ERROR;
  kpNErr++;
}
static void kpParser(int yymajor, const char *zSql, int off, int n){
  int yyact = kpStack[kpTos].stateno;
  while( 1 ){
    yyact = yy_find_shift_action((YYCODETYPE)yymajor, (YYACTIONTYPE)yyact);
    if( yyact>=YY_MIN_REDUCE ){
      int yyruleno = yyact - YY_MIN_REDUCE, yygoto, yysize;
      kpOut(" R%d", yyruleno);
      if( yyRuleInfoNRhs[yyruleno]==0 ){
        if( kpTos>=kpEnd ) kpGrow();
      }
      /* yy_reduce, without the action */
      yygoto = yyRuleInfoLhs[yyruleno];
      yysize = yyRuleInfoNRhs[yyruleno];
      yyact = yy_find_reduce_action((YYACTIONTYPE)kpStack[kpTos+yysize].stateno, (YYCODETYPE)yygoto);
      kpTos += yysize + 1;
      kpStack[kpTos].stateno = yyact;
      kpStack[kpTos].major = yygoto;
      kpOut(" G%d", yyact);
    }else if( yyact<=YY_MAX_SHIFTREDUCE ){
      /* yy_shift */
      kpTos++;
      if( kpTos>kpEnd ) kpGrow();
      if( yyact>YY_MAX_SHIFT ) yyact += YY_MIN_REDUCE - YY_MIN_SHIFTREDUCE;
      kpStack[kpTos].stateno = yyact;
      kpStack[kpTos].major = yymajor;
      kpOut(" S%d", yyact);
      break;
    }else if( yyact==YY_ACCEPT_ACTION ){
      kpTos--;
      kpOut(" A", 0);
      return;
    }else{
      kpOut(" E%d", yymajor);
      /* yy_syntax_error: parse.y's %syntax_error */
      if( zSql[off] ){
        kpErrorT("near \"", zSql, off, n, "\": syntax error");
      }else{
        snprintf(kpMsg, sizeof(kpMsg), "incomplete input");
        kpHasMsg = 1; kpErrOff = -1; kpRc = SQLITE_ERROR; kpNErr++;
      }
      break;
    }
  }
}
static void kpRun(const char *zSql0, int n0, int mxSqlLen0){
  const char *zSql = zSql0;
  int n = 0, tokenType, lastTokenParsed = -1, mxSqlLen = mxSqlLen0, nErr = 0;
  nKpLog = 0; if( kpLog ) kpLog[0] = 0;
  kpRc = SQLITE_OK; kpHasMsg = 0; kpErrOff = -1; kpMsg[0] = 0; kpNErr = 0;
  /* sqlite3ParserInit */
  kpEnd = YYSTACKDEPTH - 1;
  kpStack = realloc(kpStack, YYSTACKDEPTH*sizeof(KpEntry));
  kpTos = 0; kpStack[0].stateno = 0; kpStack[0].major = 0;
  while( 1 ){
    n = sqlite3GetToken((u8*)zSql, &tokenType);
    mxSqlLen -= n;
    if( mxSqlLen<0 ){ kpRc = SQLITE_TOOBIG; kpNErr++; break; }
    if( tokenType>=TK_WINDOW ){
      if( tokenType==TK_SPACE ){ zSql += n; continue; }
      if( zSql[0]==0 ){
        if( lastTokenParsed==TK_SEMI ){
          tokenType = 0;
        }else if( lastTokenParsed==0 ){
          break;
        }else{
          tokenType = TK_SEMI;
        }
        n = 0;
      }else if( tokenType==TK_WINDOW ){
        tokenType = analyzeWindowKeyword((const u8*)&zSql[6]);
      }else if( tokenType==TK_OVER ){
        tokenType = analyzeOverKeyword((const u8*)&zSql[4], lastTokenParsed);
      }else if( tokenType==TK_FILTER ){
        tokenType = analyzeFilterKeyword((const u8*)&zSql[6], lastTokenParsed);
      }else if( tokenType!=TK_QNUMBER ){
        kpErrorT("unrecognized token: \"", zSql0, (int)(zSql - zSql0), n, "\"");
        break;
      }
    }
    kpParser(tokenType, zSql0, (int)(zSql - zSql0), n);
    lastTokenParsed = tokenType;
    zSql += n;
    if( kpRc!=SQLITE_OK ) break;
  }
  if( kpHasMsg || (kpRc!=SQLITE_OK && kpRc!=SQLITE_DONE) ){
    if( !kpHasMsg ){ snprintf(kpMsg, sizeof(kpMsg), "%s", sqlite3ErrStr(kpRc)); kpHasMsg = 1; }
    nErr++;
  }
  printf("p "); hexOrDash(zSql0, n0);
  printf(" %d %d %d %d %d %d ", mxSqlLen0, kpRc, nErr, kpNErr, (int)(zSql - zSql0), kpErrOff);
  if( kpHasMsg ) hexOrDash(kpMsg, (int)strlen(kpMsg)); else printf("!");
  printf("%s\n", kpLog ? kpLog : "");
}

/* The offsets of the token boundaries of z (after each non-space token), at most mx of them. */
static int kpBounds(const char *z, int *aOff, int mx){
  int i = 0, nB = 0;
  while( z[i] && nB<mx ){
    int t, m = sqlite3GetToken((const u8*)&z[i], &t);
    if( m<=0 ) break;
    i += m;
    if( t!=TK_SPACE ) aOff[nB++] = i;
  }
  return nB;
}

/* ---- func: the built-in function table and the lookup of functions and collations (callback.c) ---- */

/* The user data of a built-in function: an integer, or the name of the object a pointer points at. */
static void katUserData(void *p){
  static const struct { void *p; const char *z; } aPtr[] = {
    { (void*)&sqlite3Config, "config" }, { (void*)&globInfo, "glob" }, { (void*)&likeInfoNorm, "likenorm" },
    { (void*)xCeil, "xCeil" }, { (void*)xFloor, "xFloor" }, { (void*)trunc, "trunc" }, { (void*)exp, "exp" },
    { (void*)pow, "pow" }, { (void*)fmod, "fmod" }, { (void*)acos, "acos" }, { (void*)asin, "asin" },
    { (void*)atan, "atan" }, { (void*)atan2, "atan2" }, { (void*)cos, "cos" }, { (void*)sin, "sin" },
    { (void*)tan, "tan" }, { (void*)cosh, "cosh" }, { (void*)sinh, "sinh" }, { (void*)tanh, "tanh" },
    { (void*)acosh, "acosh" }, { (void*)asinh, "asinh" }, { (void*)atanh, "atanh" }, { (void*)sqrt, "sqrt" },
    { (void*)degToRad, "degToRad" }, { (void*)radToDeg, "radToDeg" },
  };
  int i;
  for(i=0; i<(int)(sizeof(aPtr)/sizeof(aPtr[0])); i++){
    if( p==aPtr[i].p ){ printf("%s", aPtr[i].z); return; }
  }
  if( (sqlite3_uint64)(size_t)p >= 0x10000 ){ printf("?ptr"); return; }
  printf("%d", (int)(size_t)p);
}

static void katFuncDef(const char *zTag, FuncDef *p){
  printf("%s %s %d %x ", zTag, p->zName, p->nArg, p->funcFlags);
  katUserData(p->pUserData);
  printf(" %d%d%d%d\n", p->xSFunc!=0, p->xFinalize!=0, p->xValue!=0, p->xInverse!=0);
}

static void katFunc(void){
  static const char *azName[] = {
    "implies_nonnull_row", "expr_compare", "expr_implies_expr", "affinity", "soundex",
    "sqlite_compileoption_used", "sqlite_compileoption_get", "unlikely", "likelihood", "likely", "ltrim",
    "rtrim", "trim", "min", "max", "typeof", "subtype", "length", "octet_length", "instr", "printf", "format",
    "unicode", "char", "abs", "round", "upper", "lower", "hex", "unhex", "concat", "concat_ws", "ifnull",
    "random", "randomblob", "nullif", "sqlite_version", "sqlite_source_id", "sqlite_log", "quote",
    "last_insert_rowid", "changes", "total_changes", "replace", "zeroblob", "substr", "substring", "sum",
    "total", "avg", "count", "group_concat", "string_agg", "glob", "like", "coalesce", "ceil", "ceiling",
    "floor", "trunc", "ln", "log", "log10", "log2", "exp", "pow", "power", "mod", "acos", "asin", "atan",
    "atan2", "cos", "sin", "tan", "cosh", "sinh", "tanh", "acosh", "asinh", "atanh", "sqrt", "radians",
    "degrees", "pi", "sign", "iif", "sqlite_rename_column", "sqlite_rename_table", "sqlite_rename_test",
    "sqlite_drop_column", "sqlite_rename_quotefix", "row_number", "dense_rank", "rank", "percent_rank",
    "cume_dist", "ntile", "last_value", "nth_value", "first_value", "lead", "lag", "julianday", "unixepoch",
    "date", "time", "datetime", "strftime", "timediff", "current_time", "current_timestamp", "current_date",
    "json", "jsonb", "json_array", "jsonb_array", "json_array_length", "json_error_position", "json_extract",
    "jsonb_extract", "->", "->>", "json_insert", "jsonb_insert", "json_object", "jsonb_object", "json_patch",
    "jsonb_patch", "json_pretty", "json_quote", "json_remove", "jsonb_remove", "json_replace",
    "jsonb_replace", "json_set", "jsonb_set", "json_type", "json_valid", "json_group_array",
    "jsonb_group_array", "json_group_object", "jsonb_group_object",
    /* other spellings, and names that are not built-in functions (not the extensions' functions, such as
    ** FTS3's match(), which come with the connection) */
    "COUNT", "Max", "SuBsTr", "JSON_EXTRACT", "nosuch", "x", "sum2", "coalesc", "glob2", "abss", "load_extension",
    "fpdecode", "datedebug", "json_parse", "regexp",
  };
  static const char *azColl[] = { "BINARY", "binary", "NOCASE", "nocase", "RTRIM", "NoSuch", "" };
  sqlite3 *db = 0;
  FuncDef *p, *q;
  int h, i, nArg, enc, j;
  Parse sParse;

  /* The table: each bucket, each name in it, each definition of the name. */
  for(h=0; h<SQLITE_FUNC_HASH_SZ; h++){
    for(p=sqlite3BuiltinFunctions.a[h]; p; p=p->u.pHash){
      printf("b %d %s\n", h, p->zName);
      for(q=p; q; q=q->pNext) katFuncDef("d", q);
    }
  }

  /* Lookups, as the compiler makes them (createFlag 0) */
  sqlite3_open(":memory:", &db);
  sqlite3_mutex_enter(db->mutex);
  for(i=0; i<(int)(sizeof(azName)/sizeof(azName[0])); i++){
    for(nArg=-2; nArg<=4; nArg++){
      for(enc=1; enc<=3; enc++){
        p = sqlite3FindFunction(db, azName[i], nArg, (u8)enc, 0);
        printf("q %s %d %d ", azName[i], nArg, enc);
        if( p ) katFuncDef("=", p); else printf("= none\n");
      }
    }
  }

  /* Application functions: blank definitions made with createFlag, then found */
  {
    static const struct { const char *z; int nArg; int enc; int create; } aOp[] = {
      { "MyFunc", 2, 1, 1 }, { "myfunc", 2, 1, 0 }, { "myfunc", 2, 1, 1 }, { "MYFUNC", 1, 2, 1 },
      { "myfunc", -1, 3, 1 }, { "myfunc", 1, 2, 1 }, { "MyFunc", 1, 3, 1 }, { "abs", 1, 1, 1 },
      { "abs", 1, 1, 0 }, { "abs", 2, 1, 0 }, { "count", 0, 1, 1 },
      /* the encoding decides between definitions: both UTF-16 scores higher than UTF-8 for UTF-16BE */
      { "encf", 1, 1, 1 }, { "encf", 1, 2, 1 }, { "encf", 1, 3, 0 }, { "encf", 1, 2, 0 }, { "encf", 1, 1, 0 },
      { "encf", -1, 3, 1 }, { "encf", 2, 3, 0 }, { "encf", 2, 1, 0 },
    };
    for(i=0; i<(int)(sizeof(aOp)/sizeof(aOp[0])); i++){
      p = sqlite3FindFunction(db, aOp[i].z, aOp[i].nArg, (u8)aOp[i].enc, (u8)aOp[i].create);
      printf("c %s %d %d %d ", aOp[i].z, aOp[i].nArg, aOp[i].enc, aOp[i].create);
      if( p ){
        /* An application definition has no callbacks yet: give it one, as sqlite3CreateFunc does, so that
        ** createFlag 0 can find it. Mark it by its argument count. */
        katFuncDef("=", p);
        if( aOp[i].create && (p->funcFlags & SQLITE_FUNC_BUILTIN)==0 ) p->xSFunc = noopFunc;
      }else{
        printf("= none\n");
      }
    }
    for(p=sqlite3HashFind(&db->aFunc, "myfunc"); p; p=p->pNext) katFuncDef("a", p);
    for(p=sqlite3HashFind(&db->aFunc, "abs"); p; p=p->pNext) katFuncDef("a", p);
    for(p=sqlite3HashFind(&db->aFunc, "count"); p; p=p->pNext) katFuncDef("a", p);
    for(p=sqlite3HashFind(&db->aFunc, "encf"); p; p=p->pNext) katFuncDef("a", p);
  }

  /* Collations: sqlite3FindCollSeq, then sqlite3LocateCollSeq outside and inside schema loading */
  for(i=0; i<(int)(sizeof(azColl)/sizeof(azColl[0])); i++){
    for(enc=1; enc<=3; enc++){
      CollSeq *pColl = sqlite3FindCollSeq(db, (u8)enc, azColl[i], 0);
      printf("cf %s %d ", azColl[i], enc);
      if( pColl ) printf("%s %d %d\n", pColl->zName, pColl->enc, pColl->xCmp!=0); else printf("none\n");
    }
  }
  for(j=0; j<2; j++){
    db->init.busy = (u8)j;
    for(i=0; i<(int)(sizeof(azColl)/sizeof(azColl[0])); i++){
      CollSeq *pColl;
      sqlite3ParseObjectInit(&sParse, db);
      pColl = sqlite3LocateCollSeq(&sParse, azColl[i]);
      printf("cl %d %s ", j, azColl[i]);
      if( pColl ) printf("%s %d %d", pColl->zName, pColl->enc, pColl->xCmp!=0); else printf("none");
      printf(" %d %d %s\n", sParse.rc, sParse.nErr, sParse.zErrMsg ? sParse.zErrMsg : "-");
      sqlite3ParseObjectReset(&sParse);
    }
  }
  db->init.busy = 0;
  /* sqlite3GetCollSeq: UTF-16 sequences of NOCASE and RTRIM are made from the UTF-8 ones */
  for(i=0; i<(int)(sizeof(azColl)/sizeof(azColl[0])); i++){
    for(enc=1; enc<=3; enc++){
      CollSeq *pColl;
      sqlite3ParseObjectInit(&sParse, db);
      pColl = sqlite3GetCollSeq(&sParse, (u8)enc, 0, azColl[i]);
      printf("cg %s %d ", azColl[i], enc);
      if( pColl ) printf("%s %d %d", pColl->zName, pColl->enc, pColl->xCmp!=0); else printf("none");
      printf(" %d %d %s\n", sParse.rc, sParse.nErr, sParse.zErrMsg ? sParse.zErrMsg : "-");
      sqlite3ParseObjectReset(&sParse);
    }
  }
  sqlite3_mutex_leave(db->mutex);
  sqlite3_close(db);
}

static void katParser(void){
  int nSql = (int)(sizeof(azParseSql)/sizeof(azParseSql[0]));
  int nErr = (int)(sizeof(azParseErr)/sizeof(azParseErr[0]));
  int i, k;
  char z[4000];
  int aOff[400];
  printf("# lemon's driver on parse.c's tables (oracle/kat): p hex mxSqlLen rc nErr pParse.nErr tail errOff msg events "
         "(S shift to state, R reduce by rule, G goto state, A accept, E syntax error on token)\n");
  for(i=0; i<nSql; i++){
    const char *zS = azParseSql[i];
    int nB = kpBounds(zS, aOff, 400);
    kpRun(zS, (int)strlen(zS), 1000000000);
    /* every prefix at a token boundary but the whole */
    for(k=0; k<nB-1; k++){
      memcpy(z, zS, aOff[k]); z[aOff[k]] = 0;
      kpRun(z, aOff[k], 1000000000);
    }
  }
  for(i=0; i<nErr; i++){
    kpRun(azParseErr[i], (int)strlen(azParseErr[i]), 1000000000);
  }
  /* splices: a prefix of one statement, then the rest of another from one of its token boundaries */
  for(i=0; i<1500; i++){
    const char *zA = azParseSql[katNext()%nSql];
    const char *zB = azParseSql[katNext()%nSql];
    int aB[400], nA, nBB, cutA, cutB, n;
    nA = kpBounds(zA, aOff, 400);
    nBB = kpBounds(zB, aB, 400);
    cutA = aOff[katNext()%nA];
    cutB = nBB>1 ? aB[katNext()%(nBB-1)] : 0;
    n = cutA;
    memcpy(z, zA, cutA);
    if( katNext()%2 ) z[n++] = ' ';
    memcpy(&z[n], &zB[cutB], strlen(zB)-cutB); n += (int)strlen(zB) - cutB;
    z[n] = 0;
    kpRun(z, n, (katNext()%10==0) ? (int)(katNext()%(n+1)) : 1000000000);
  }
  /* deep nesting: the stack grows past YYSTACKDEPTH */
  {
    static const int aDepth[] = { 30, 48, 49, 50, 98, 99, 100, 101, 150, 300, 500 };
    for(i=0; i<(int)(sizeof(aDepth)/sizeof(aDepth[0])); i++){
      int d = aDepth[i], n;
      n = snprintf(z, sizeof(z), "select ");
      for(k=0; k<d; k++) z[n++] = '(';
      z[n++] = '1';
      for(k=0; k<d; k++) z[n++] = ')';
      z[n] = 0;
      kpRun(z, n, 1000000000);
      if( d<=150 ){
        n = snprintf(z, sizeof(z), "select ");
        for(k=0; k<d; k++){ memcpy(&z[n], "-~", 2); n += 2; }
        z[n++] = '1';
        z[n] = 0;
        kpRun(z, n, 1000000000);
      }
      if( d<=100 ){
        n = snprintf(z, sizeof(z), "select ");
        for(k=0; k<d; k++){ memcpy(&z[n], "(select ", 8); n += 8; }
        z[n++] = '1';
        for(k=0; k<d; k++) z[n++] = ')';
        z[n] = 0;
        kpRun(z, n, 1000000000);
      }
    }
  }
}

/* ---- vdbe: the program assembler of vdbeaux.c, and the interpreter of vdbe.c ----
**
** Each case is a script of commands; "> command" echoes one, and each "< ..." line after it is a result. The port's
** test (tests/vdbeaux_test.lpscr) runs the same commands through sqlite.vdbe.vdbeaux and sqlite.vdbe.vdbe and
** compares the results.
** Operands: a number, or L<k> for the k-th label made by "label". Text runs to the end of the line; "~" is NULL
** and "^" the empty string. "labels N" makes N labels at once (to resolve one, give its number: the first label
** of a program is -1), and "pst" prints what sqlite3ProgressCheck leaves in the Parse.
**
** The interpreter's cases assemble a program, make it ready and run it: "step" is sqlite3Step (its result code,
** and the result row if there is one), "reg i <value>" sets a register, "regs i n" prints n registers from i (the
** flags of each and what they say it holds), "sreset" is sqlite3_reset, "end 1" ends the case with
** sqlite3_finalize, "progress N stop" installs a progress handler, "heaplimit N" makes larger allocations fail,
** "other" makes a second statement on the connection ("other st", "other end"),
** "csr i" prints a cursor.
** Every program has the OP_Init that sqlite3VdbeCreate puts at address 0, so the first instruction of a case is
** at address 1. A halted statement has no registers: a case prints them at an OP_ResultRow.
*/
#define KV_MAXTOK 64
static sqlite3 *kvDb;
static Parse kvTop, kvSub;
static Parse *kvParse;            /* the Parse being coded into: &kvTop or &kvSub */
static Vdbe *kvV;                 /* its program */
static Vdbe *kvTopV;
static int nKvBindDel;            /* calls of the destructor of "bind N d" */
static void kvBindDel(void *p){ nKvBindDel++; sqlite3_free(p); }
static Parse kvOther;             /* "other": a second statement of the connection */
static Vdbe *kvOtherV;
static int kvInSub;
/* Set by the b-tree harness, whose "v" commands run here on its connection: it echoes the command itself, and the
** schema of its connection is not read again at "end" (its main database is one of the harness's b-trees). */
static int kvNoEcho, kvNoInit;
static int aKvLabel[64], nKvLabel;
static SubProgram *apKvProg[8];
static int nKvProg;
static char *azKvTok[KV_MAXTOK];
static int nKvTok;
static char zKvRest[1000];

static int kvOpcode(const char *z){
  int i;
  for(i=0; i<=OP_Abortable; i++){
    if( strcmp(sqlite3OpcodeName(i), z)==0 ) return i;
  }
  printf("kat: no opcode %s\n", z); exit(1);
}
static int kvNum(const char *z){
  if( z[0]=='L' ) return aKvLabel[atoi(z+1)];
  return atoi(z);
}
/* The text operand starting at token i: the rest of the line. Returns 0 for "~". */
static const char *kvText(int i){
  int k;
  zKvRest[0] = 0;
  for(k=i; k<nKvTok; k++){
    if( k>i ) strcat(zKvRest, " ");
    strcat(zKvRest, azKvTok[k]);
  }
  if( strcmp(zKvRest, "~")==0 ) return 0;
  if( strcmp(zKvRest, "^")==0 ) zKvRest[0] = 0;
  return zKvRest;
}
/* Decodes the \HH escapes of z in place; returns its length. */
static int kvUnescape(char *z){
  int i, j = 0;
  for(i=0; z[i]; i++){
    if( z[i]=='\\' ){
      z[j++] = (char)((sqlite3HexToInt(z[i+1])<<4) | sqlite3HexToInt(z[i+2]));
      i += 2;
    }else{
      z[j++] = z[i];
    }
  }
  z[j] = 0;
  return j;
}
/* Prints n bytes of z, those that are not printable ASCII, and the backslash, as \HH. */
static void kvPrintEscaped(const char *z, int n){
  int i;
  for(i=0; i<n; i++){
    unsigned char c = (unsigned char)z[i];
    if( c<32 || c>126 || c=='\\' ) printf("\\%02x", c); else putchar(c);
  }
}
static CollSeq *kvColl(const char *z){
  if( strcmp(z, "~")==0 || strcmp(z, "-")==0 ) return 0;
  return sqlite3FindCollSeq(kvDb, ENC(kvDb), z, 1);   /* a name that is not defined yet gets an entry */
}
/* A KeyInfo from tokens i..: N X then N+X "flags:coll". */
static KeyInfo *kvKeyInfo(int i){
  int N = atoi(azKvTok[i]), X = atoi(azKvTok[i+1]), j;
  u8 failed = kvDb->mallocFailed;     /* the operand is made even after a failed allocation */
  KeyInfo *p;
  kvDb->mallocFailed = 0;
  p = sqlite3KeyInfoAlloc(kvDb, N, X);
  kvDb->mallocFailed = failed;
  for(j=0; j<N+X; j++){
    char *z = azKvTok[i+2+j];
    char *zColon = strchr(z, ':');
    p->aSortFlags[j] = (u8)atoi(z);
    p->aColl[j] = kvColl(zColon+1);
  }
  return p;
}
static FuncDef *kvFunc(const char *z, int nArg){
  FuncDef *p = sqlite3FindFunction(kvDb, z, nArg, ENC(kvDb), 0);
  if( p==0 ){ printf("kat: no function %s\n", z); exit(1); }
  return p;
}
/* A value from tokens i..: "i <int>", "r <hex bits>", "s <text>", "n", "b <text>", and with \HH escapes
** "t <text>" and "x <blob>". */
static sqlite3_value *kvValue(int i){
  u8 failed = kvDb->mallocFailed;     /* the operand is made even after a failed allocation */
  sqlite3_value *p;
  char c = azKvTok[i][0];
  kvDb->mallocFailed = 0;
  p = sqlite3ValueNew(kvDb);
  if( c=='i' ){
    sqlite3VdbeMemSetInt64(p, strtoll(azKvTok[i+1], 0, 10));
  }else if( c=='r' ){
    u64 b = strtoull(azKvTok[i+1], 0, 16); double r;
    memcpy(&r, &b, 8);
    sqlite3VdbeMemSetDouble(p, r);
  }else if( c=='s' ){
    sqlite3ValueSetStr(p, -1, kvText(i+1), SQLITE_UTF8, SQLITE_TRANSIENT);
  }else if( c=='b' ){
    const char *z = kvText(i+1);
    sqlite3VdbeMemSetStr(p, z, strlen(z), 0, SQLITE_TRANSIENT);
  }else if( c=='t' || c=='x' ){
    char *z = (char*)kvText(i+1);
    int n = z ? kvUnescape(z) : 0;
    sqlite3VdbeMemSetStr(p, z ? z : "", n, c=='t' ? SQLITE_UTF8 : 0, SQLITE_TRANSIENT);
  }
  kvDb->mallocFailed = failed;
  return p;
}
static void kvDumpOps(Op *aOp, int nOp){
  int i;
  for(i=0; i<nOp; i++){
    Op *pOp = &aOp[i];
    char *zP4 = sqlite3VdbeDisplayP4(kvDb, pOp);
    printf("< o %d %s %d %d %d %d %d ", i, sqlite3OpcodeName(pOp->opcode), pOp->p1, pOp->p2, pOp->p3, pOp->p5,
           pOp->p4type);
    if( zP4 ) printf("=%s\n", zP4); else printf("~\n");
    sqlite3_free(zP4);
  }
}
static void kvState(void){
  printf("< st nOp=%d nOpAlloc=%d szOpAlloc=%d nLabel=%d mallocFailed=%d mayAbort=%d nTempReg=%d nRangeReg=%d "
         "addrExplain=%d btreeMask=%d\n",
         kvV->nOp, kvV->nOpAlloc, kvParse->szOpAlloc, kvParse->nLabel, kvDb->mallocFailed, kvTop.mayAbort,
         kvParse->nTempReg, kvParse->nRangeReg, kvParse->addrExplain, (int)kvV->btreeMask);
}
static void kvMemOut(Mem *p){
  if( p->flags & MEM_Null ) printf("~");
  else if( p->flags & MEM_Int ) printf("%lld", p->u.i);
  else if( p->flags & MEM_Str ) printf("%.*s", p->n, p->z);
  else printf("?");
}

/* A register or a result column: its flags and what they say it holds. */
static void kvCell(Mem *p){
  printf("f=%04x", p->flags);
  if( (p->flags & MEM_Dyn)!=0 && p->xDel==sqlite3VdbeFrameMemDel ){
    printf(" frame n=%d", p->n);
    return;
  }
  if( (p->flags & MEM_Dyn)!=0 && p->xDel==sqlite3RowSetDelete ){
    printf(" rowset");
    return;
  }
  if( p->flags & (MEM_Int|MEM_IntReal) ) printf(" i=%lld", (long long)p->u.i);
  if( p->flags & MEM_Real ){
    u64 b; memcpy(&b, &p->u.r, 8);
    printf(" r=%016llx", (unsigned long long)b);
  }
  if( p->flags & (MEM_Str|MEM_Blob) ){
    /* the encoding of a text (a blob's may be what the memory held before: initMemArray leaves it) */
    printf(" n=%d", p->n);
    if( p->flags & MEM_Str ) printf(" enc=%d", p->enc);
    printf(" [");
    kvPrintEscaped(p->z, p->n);
    printf("]");
    if( p->flags & MEM_Zero ) printf(" zero=%d", p->u.nZero);
  }
  if( p->flags & MEM_Subtype ) printf(" sub=%d", p->eSubtype);
  if( p->flags & MEM_Agg ) printf(" n=%d", p->n);
}
/* The progress handler: it says it was called, and interrupts at its kvProgStop-th call. */
static int kvProgN, kvProgStop, kvProgMode;
static int kvProgress(void *p){
  kvProgN++;
  printf("< progress %d\n", kvProgN);
  if( kvProgStop>0 && kvProgN>=kvProgStop ){
    if( kvProgMode==0 ) return 1;
    sqlite3_interrupt(kvDb);
  }
  return 0;
}
/* The state of the statement, and of its connection. */
static void kvVst(void){
  printf("< vst state=%d pc=%d rc=%d errorAction=%d nChange=%lld iStatement=%d expired=%d msg=%s\n",
         kvV->eVdbeState, kvV->pc, kvV->rc, kvV->errorAction, (long long)kvV->nChange, kvV->iStatement,
         kvV->expired, kvV->zErrMsg ? kvV->zErrMsg : "~");
}
static int kvStmtCount(void){
  int n = 0; Vdbe *p;
  for(p=kvDb->pVdbe; p; p=p->pVNext) n++;
  return n;
}
static void kvDbst(void){
  const char *zMsg = kvDb->pErr ? (const char*)sqlite3_value_text(kvDb->pErr) : 0;
  Savepoint *pSp; int nSp = 0;
  for(pSp=kvDb->pSavepoint; pSp; pSp=pSp->pNext) nSp++;
  printf("< dbst active=%d read=%d write=%d autoCommit=%d nStatement=%d nSavepoint=%d savepoints=%d defCons=%lld "
         "defImm=%lld nChange=%lld nTotal=%lld errCode=%d errOff=%d deferFKs=%d corruptRO=%d schemaChange=%d "
         "hasErr=%d stmts=%d msg=%s\n",
         kvDb->nVdbeActive, kvDb->nVdbeRead, kvDb->nVdbeWrite, kvDb->autoCommit, kvDb->nStatement,
         kvDb->nSavepoint, nSp, (long long)kvDb->nDeferredCons, (long long)kvDb->nDeferredImmCons,
         (long long)kvDb->nChange, (long long)kvDb->nTotalChange, kvDb->errCode, kvDb->errByteOffset,
         (kvDb->flags & SQLITE_DeferFKs)!=0, (kvDb->flags & SQLITE_CorruptRdOnly)!=0,
         (kvDb->mDbFlags & DBFLAG_SchemaChange)!=0, kvDb->pErr!=0, kvStmtCount(), zMsg ? zMsg : "~");
}
/* As sqlite3Step starts a statement that is ready. */
static void kvStart(void){
  if( kvV->eVdbeState==VDBE_READY_STATE ){
    kvDb->nVdbeActive++;
    if( kvV->readOnly==0 ) kvDb->nVdbeWrite++;
    if( kvV->bIsReader ) kvDb->nVdbeRead++;
    kvV->pc = 0;
    kvV->eVdbeState = VDBE_RUN_STATE;
  }
}
static int kvCommitHook(void *p){
  printf("< hook commit\n");
  return 0;
}
static void kvRollbackHook(void *p){
  printf("< hook rollback\n");
}
static int kvAuthorizer(void *p, int op, const char *z1, const char *z2, const char *z3, const char *z4){
  return SQLITE_OK;
}
static void kvAuxDel(void *p){
  printf("< auxdel %d\n", (int)SQLITE_PTR_TO_INT(p));
}
/* The SQL functions of the interpreter cases: kt_fn(mode, x) makes the API call that mode names (kt_fns is the
** same, declared SQLITE_RESULT_SUBTYPE); kt_sum(x) is a window aggregate keeping a count and a sum, whose text
** arguments "err", "nomem", "code", "skip" and "zero" make errors; its final says it ran. The port's test registers the same. */
static void ktAuxDel(void *p){
  printf("< ktauxdel %d\n", (int)SQLITE_PTR_TO_INT(p));
}
static void ktFn(sqlite3_context *ctx, int argc, sqlite3_value **argv){
  int mode = sqlite3_value_int(argv[0]);
  sqlite3_value *x = argc>1 ? argv[1] : argv[0];
  switch( mode ){
    case 0: sqlite3_result_value(ctx, x); break;
    case 1: sqlite3_result_int64(ctx, sqlite3_value_int64(x)); break;
    case 2: sqlite3_result_double(ctx, sqlite3_value_double(x)); break;
    case 3: {
      const unsigned char *z = sqlite3_value_text(x);
      sqlite3_result_text(ctx, (const char*)z, sqlite3_value_bytes(x), SQLITE_TRANSIENT);
      break;
    }
    case 4: {
      const void *z = sqlite3_value_blob(x);
      sqlite3_result_blob(ctx, z, sqlite3_value_bytes(x), SQLITE_TRANSIENT);
      break;
    }
    case 5: sqlite3_result_null(ctx); break;
    case 6: sqlite3_result_error(ctx, "kt error", -1); break;
    case 7: sqlite3_result_error_code(ctx, SQLITE_CONSTRAINT); break;
    case 8: sqlite3_result_error_toobig(ctx); break;
    case 9: sqlite3_result_error_nomem(ctx); break;
    case 10: sqlite3_result_zeroblob(ctx, sqlite3_value_int(x)); break;
    case 11: sqlite3_result_int(ctx, 1); sqlite3_result_subtype(ctx, sqlite3_value_int(x)); break;
    case 12: sqlite3_result_int(ctx, sqlite3_value_subtype(x)); break;
    case 13: case 21: {
      int iArg = mode==13 ? 1 : -1;
      void *pAux = sqlite3_get_auxdata(ctx, iArg);
      if( pAux ){
        sqlite3_result_int(ctx, (int)SQLITE_PTR_TO_INT(pAux));
      }else{
        sqlite3_set_auxdata(ctx, iArg, SQLITE_INT_TO_PTR(sqlite3_value_int(x)), ktAuxDel);
        sqlite3_result_int(ctx, -1);
      }
      break;
    }
    case 14: sqlite3_result_int(ctx, (int)SQLITE_PTR_TO_INT(sqlite3_user_data(ctx))); break;
    case 15: sqlite3_result_int(ctx, sqlite3_value_bytes(x)); break;
    case 16: sqlite3_result_int(ctx, sqlite3_value_type(x)); break;
    case 17: sqlite3_result_int(ctx, sqlite3_value_int(x)); break;
    case 18: sqlite3_result_error_code(ctx, 0); break;
    case 19: sqlite3_result_text(ctx, "abc\0def", -1, SQLITE_STATIC); break;
    case 20: sqlite3_result_error(ctx, "partial message", 7); break;
    case 22: sqlite3_result_text64(ctx, "a\0b\0c", 5, SQLITE_TRANSIENT, SQLITE_UTF16LE); break;
    case 23: sqlite3_result_error(ctx, "first", -1); sqlite3_result_error_code(ctx, SQLITE_BUSY); break;
    case 25: sqlite3_result_text(ctx, "ten bytes!", 10, SQLITE_STATIC); break;
    case 26: sqlite3_result_text64(ctx, "a\0b\0", 4, SQLITE_TRANSIENT, SQLITE_UTF16); break;
    case 27: sqlite3_result_text64(ctx, "abcdef", 3, SQLITE_TRANSIENT, SQLITE_UTF8); break;
    case 28:
      sqlite3_set_auxdata(ctx, 1, SQLITE_INT_TO_PTR(sqlite3_value_int(x)), ktAuxDel);
      sqlite3_result_int(ctx, sqlite3_value_int(x));
      break;
    case 29: sqlite3_result_text(ctx, "abc", -1, SQLITE_STATIC); sqlite3_result_error_nomem(ctx); break;
    default: sqlite3_result_int(ctx, argc); break;
  }
}
typedef struct KtSum { sqlite3_int64 n, s; } KtSum;
static void ktSumStep(sqlite3_context *ctx, int argc, sqlite3_value **argv){
  KtSum *p = (KtSum*)sqlite3_aggregate_context(ctx, sizeof(KtSum));
  if( p==0 ) return;
  if( sqlite3_value_type(argv[0])==SQLITE_TEXT ){
    const char *z = (const char*)sqlite3_value_text(argv[0]);
    if( strcmp(z, "err")==0 ){ sqlite3_result_error(ctx, "step error", -1); return; }
    if( strcmp(z, "nomem")==0 ){ sqlite3_result_error_nomem(ctx); return; }
    if( strcmp(z, "code")==0 ){ sqlite3_result_error_code(ctx, SQLITE_ABORT); return; }
    if( strcmp(z, "skip")==0 ){ ctx->isError = -1; ctx->skipFlag = 1; return; }
    if( strcmp(z, "zero")==0 ){ sqlite3_result_error_code(ctx, 0); return; }
  }
  p->n++;
  p->s += sqlite3_value_int64(argv[0]);
}
static void ktSumInverse(sqlite3_context *ctx, int argc, sqlite3_value **argv){
  KtSum *p = (KtSum*)sqlite3_aggregate_context(ctx, sizeof(KtSum));
  if( p==0 ) return;
  p->n--;
  p->s -= sqlite3_value_int64(argv[0]);
}
static void ktSumResult(sqlite3_context *ctx, KtSum *p){
  if( p==0 ){
    sqlite3_result_null(ctx);
  }else if( p->s==666 ){
    sqlite3_result_error(ctx, "final error", -1);
  }else if( p->s==555 ){
    /* no result */
  }else if( p->s==777 ){
    sqlite3_result_text(ctx, "seven", -1, SQLITE_STATIC);
  }else{
    sqlite3_result_int64(ctx, p->s*1000 + p->n);
  }
}
static void ktSumValue(sqlite3_context *ctx){
  ktSumResult(ctx, (KtSum*)sqlite3_aggregate_context(ctx, 0));
}
static void ktSumFinal(sqlite3_context *ctx){
  printf("< ktsumfinal\n");
  ktSumResult(ctx, (KtSum*)sqlite3_aggregate_context(ctx, 0));
}
static void kvCommand(char *zLine){
  char *a[KV_MAXTOK];
  char *z;
  int n = 0, addr, rcEnd, oomEnd;
  const char *zCmd;
  static char zCopy[1000];
  if( !kvNoEcho ) printf("> %s\n", zLine);
  strcpy(zCopy, zLine);
  for(z=strtok(zCopy, " "); z && n<KV_MAXTOK; z=strtok(0, " ")) a[n++] = z;
  memcpy(azKvTok, a, sizeof(a));
  nKvTok = n;
  zCmd = a[0];
  if( strcmp(zCmd, "new")==0 ){
    sqlite3ParseObjectInit(&kvTop, kvDb);
    kvParse = &kvTop;
    kvV = kvTopV = sqlite3VdbeCreate(&kvTop);
    kvInSub = 0; nKvLabel = 0; nKvProg = 0; nKvBindDel = 0;
  }else if( strcmp(zCmd, "newfail")==0 ){
    Vdbe *pNew;
    sqlite3ParseObjectInit(&kvTop, kvDb);
    sqlite3OomFault(kvDb);
    pNew = sqlite3VdbeCreate(&kvTop);
    printf("< %d %d\n", pNew!=0, kvTop.pVdbe!=0);
    sqlite3ParseObjectReset(&kvTop);
    sqlite3OomClear(kvDb);
  }else if( strcmp(zCmd, "set")==0 ){
    int v = atoi(a[2]);
    if( strcmp(a[1], "explain")==0 ) kvParse->explain = (u8)v;
    else if( strcmp(a[1], "nMem")==0 ) kvParse->nMem = v;
    else if( strcmp(a[1], "nTab")==0 ) kvParse->nTab = v;
    else if( strcmp(a[1], "nVar")==0 ) kvParse->nVar = (ynVar)v;
    else if( strcmp(a[1], "nMaxArg")==0 ) kvParse->nMaxArg = v;
    else if( strcmp(a[1], "isMultiWrite")==0 ) kvParse->isMultiWrite = (u8)v;
    else if( strcmp(a[1], "mayAbort")==0 ) kvParse->mayAbort = (u8)v;
    else if( strcmp(a[1], "nTempReg")==0 ) kvParse->nTempReg = (u8)v;
    else if( strcmp(a[1], "nRangeReg")==0 ) kvParse->nRangeReg = v;
    else{ printf("kat: no field %s\n", a[1]); exit(1); }
  }else if( strcmp(zCmd, "op0")==0 ){
    printf("< %d\n", sqlite3VdbeAddOp0(kvV, kvOpcode(a[1])));
  }else if( strcmp(zCmd, "op1")==0 ){
    printf("< %d\n", sqlite3VdbeAddOp1(kvV, kvOpcode(a[1]), kvNum(a[2])));
  }else if( strcmp(zCmd, "op2")==0 ){
    printf("< %d\n", sqlite3VdbeAddOp2(kvV, kvOpcode(a[1]), kvNum(a[2]), kvNum(a[3])));
  }else if( strcmp(zCmd, "op")==0 ){
    printf("< %d\n", sqlite3VdbeAddOp3(kvV, kvOpcode(a[1]), kvNum(a[2]), kvNum(a[3]), kvNum(a[4])));
  }else if( strcmp(zCmd, "op4int")==0 ){
    printf("< %d\n", sqlite3VdbeAddOp4Int(kvV, kvOpcode(a[1]), kvNum(a[2]), kvNum(a[3]), kvNum(a[4]), atoi(a[5])));
  }else if( strcmp(zCmd, "op4")==0 || strcmp(zCmd, "chp4")==0 || strcmp(zCmd, "app4")==0 ){
    /* op4 Name p1 p2 p3 <n|static|dynamic> text;  chp4 addr <n|static|dynamic> text;  app4 <static|dynamic> text */
    int iN = zCmd[0]=='o' ? 5 : (zCmd[0]=='c' ? 2 : 1);
    const char *zT = kvText(iN+1);
    int nT;
    if( strcmp(a[iN], "static")==0 ){
      static char aStatic[8][200]; static int iStatic = 0;
      nT = P4_STATIC;
      if( zT ){ strcpy(aStatic[iStatic&7], zT); zT = aStatic[iStatic&7]; iStatic++; }
    }else if( strcmp(a[iN], "dynamic")==0 ){
      nT = P4_DYNAMIC;
      if( zT ) zT = sqlite3DbStrDup(kvDb, zT);
    }else{
      nT = atoi(a[iN]);
    }
    if( zCmd[0]=='o' ){
      printf("< %d\n", sqlite3VdbeAddOp4(kvV, kvOpcode(a[1]), kvNum(a[2]), kvNum(a[3]), kvNum(a[4]), zT, nT));
    }else if( zCmd[0]=='c' ){
      sqlite3VdbeChangeP4(kvV, atoi(a[1]), zT, nT);
    }else{
      sqlite3VdbeAppendP4(kvV, (void*)zT, nT);
    }
  }else if( strcmp(zCmd, "op4coll")==0 ){
    printf("< %d\n", sqlite3VdbeAddOp4(kvV, kvOpcode(a[1]), kvNum(a[2]), kvNum(a[3]), kvNum(a[4]),
                                       (char*)kvColl(a[5]), P4_COLLSEQ));
  }else if( strcmp(zCmd, "op4key")==0 ){
    printf("< %d\n", sqlite3VdbeAddOp4(kvV, kvOpcode(a[1]), kvNum(a[2]), kvNum(a[3]), kvNum(a[4]),
                                       (char*)kvKeyInfo(5), P4_KEYINFO));
  }else if( strcmp(zCmd, "op4func")==0 ){
    printf("< %d\n", sqlite3VdbeAddOp4(kvV, kvOpcode(a[1]), kvNum(a[2]), kvNum(a[3]), kvNum(a[4]),
                                       (char*)kvFunc(a[5], atoi(a[6])), P4_FUNCDEF));
  }else if( strcmp(zCmd, "op4mem")==0 ){
    printf("< %d\n", sqlite3VdbeAddOp4(kvV, kvOpcode(a[1]), kvNum(a[2]), kvNum(a[3]), kvNum(a[4]),
                                       (char*)kvValue(5), P4_MEM));
  }else if( strcmp(zCmd, "op4tab")==0 ){
    printf("< %d\n", sqlite3VdbeAddOp4(kvV, kvOpcode(a[1]), kvNum(a[2]), kvNum(a[3]), kvNum(a[4]),
                                       (char*)sqlite3FindTable(kvDb, a[5], 0), P4_TABLE));
  }else if( strcmp(zCmd, "op4prog")==0 ){
    printf("< %d\n", sqlite3VdbeAddOp4(kvV, kvOpcode(a[1]), kvNum(a[2]), kvNum(a[3]), kvNum(a[4]),
                                       (char*)apKvProg[atoi(a[5])], P4_SUBPROGRAM));
  }else if( strcmp(zCmd, "op4i64")==0 ){
    i64 v = strtoll(a[5], 0, 10);
    printf("< %d\n", sqlite3VdbeAddOp4Dup8(kvV, kvOpcode(a[1]), kvNum(a[2]), kvNum(a[3]), kvNum(a[4]),
                                           (const u8*)&v, P4_INT64));
  }else if( strcmp(zCmd, "op4real")==0 ){
    u64 b = strtoull(a[5], 0, 16);
    printf("< %d\n", sqlite3VdbeAddOp4Dup8(kvV, kvOpcode(a[1]), kvNum(a[2]), kvNum(a[3]), kvNum(a[4]),
                                           (const u8*)&b, P4_REAL));
  }else if( strcmp(zCmd, "op4arr")==0 ){
    int nA = n-5, k;
    u32 *ai = sqlite3DbMallocRawNN(kvDb, sizeof(u32)*nA);
    for(k=0; k<nA; k++) ai[k] = (u32)strtoul(a[5+k], 0, 10);
    printf("< %d\n", sqlite3VdbeAddOp4(kvV, kvOpcode(a[1]), kvNum(a[2]), kvNum(a[3]), kvNum(a[4]),
                                       (char*)ai, P4_INTARRAY));
  }else if( strcmp(zCmd, "funccall")==0 ){
    printf("< %d\n", sqlite3VdbeAddFunctionCall(kvParse, atoi(a[1]), atoi(a[2]), atoi(a[3]), atoi(a[4]),
                                                kvFunc(a[5], atoi(a[4])), atoi(a[6])));
  }else if( strcmp(zCmd, "goto")==0 ){
    printf("< %d\n", sqlite3VdbeGoto(kvV, kvNum(a[1])));
  }else if( strcmp(zCmd, "loadstr")==0 ){
    static char aLoad[8][200]; static int iLoad = 0;
    strcpy(aLoad[iLoad&7], kvText(2));
    printf("< %d\n", sqlite3VdbeLoadString(kvV, atoi(a[1]), aLoad[(iLoad++)&7]));
  }else if( strcmp(zCmd, "multiload")==0 ){
    /* the argument lists used by the cases */
    static char aMl[4][100];
    int k;
    for(k=3; k<n && k<7; k++) strcpy(aMl[k-3], a[k]);
    if( strcmp(a[2], "sis")==0 ){
      sqlite3VdbeMultiLoad(kvV, atoi(a[1]), "sis", strcmp(a[3],"~")==0 ? (char*)0 : aMl[0], atoi(a[4]),
                           strcmp(a[5],"~")==0 ? (char*)0 : aMl[2]);
    }else if( strcmp(a[2], "ii")==0 ){
      sqlite3VdbeMultiLoad(kvV, atoi(a[1]), "ii", atoi(a[3]), atoi(a[4]));
    }else if( strcmp(a[2], "sX")==0 ){
      sqlite3VdbeMultiLoad(kvV, atoi(a[1]), "sX", aMl[0]);
    }else{ printf("kat: multiload %s\n", a[2]); exit(1); }
  }else if( strcmp(zCmd, "label")==0 ){
    aKvLabel[nKvLabel] = sqlite3VdbeMakeLabel(kvParse);
    printf("< %d\n", aKvLabel[nKvLabel++]);
  }else if( strcmp(zCmd, "resolve")==0 ){
    sqlite3VdbeResolveLabel(kvV, kvNum(a[1]));
  }else if( strcmp(zCmd, "labels")==0 ){
    /* labels N: N more labels, of which none is kept (they are the numbers below the last one) */
    int k;
    for(k=0; k<atoi(a[1]); k++) sqlite3VdbeMakeLabel(kvParse);
  }else if( strcmp(zCmd, "pst")==0 ){
    printf("< pst rc=%d nErr=%d nProgressSteps=%d\n", kvParse->rc, kvParse->nErr, kvParse->nProgressSteps);
  }else if( strcmp(zCmd, "chop")==0 ){
    sqlite3VdbeChangeOpcode(kvV, atoi(a[1]), (u8)kvOpcode(a[2]));
  }else if( strcmp(zCmd, "chp1")==0 ){
    sqlite3VdbeChangeP1(kvV, atoi(a[1]), kvNum(a[2]));
  }else if( strcmp(zCmd, "chp2")==0 ){
    sqlite3VdbeChangeP2(kvV, atoi(a[1]), kvNum(a[2]));
  }else if( strcmp(zCmd, "chp3")==0 ){
    sqlite3VdbeChangeP3(kvV, atoi(a[1]), kvNum(a[2]));
  }else if( strcmp(zCmd, "chp5")==0 ){
    sqlite3VdbeChangeP5(kvV, (u16)atoi(a[1]));
  }else if( strcmp(zCmd, "chp4int")==0 ){
    sqlite3VdbeChangeP4(kvV, atoi(a[1]), SQLITE_INT_TO_PTR(atoi(a[2])), P4_INT32);
  }else if( strcmp(zCmd, "chp4coll")==0 ){
    sqlite3VdbeChangeP4(kvV, atoi(a[1]), (char*)kvColl(a[2]), P4_COLLSEQ);
  }else if( strcmp(zCmd, "chp4key")==0 ){
    sqlite3VdbeChangeP4(kvV, atoi(a[1]), (char*)kvKeyInfo(2), P4_KEYINFO);
  }else if( strcmp(zCmd, "app4key")==0 ){
    sqlite3VdbeAppendP4(kvV, kvKeyInfo(1), P4_KEYINFO);
  }else if( strcmp(zCmd, "app4coll")==0 ){
    sqlite3VdbeAppendP4(kvV, kvColl(a[1]), P4_COLLSEQ);
  }else if( strcmp(zCmd, "app4func")==0 ){
    sqlite3VdbeAppendP4(kvV, kvFunc(a[1], atoi(a[2])), P4_FUNCDEF);
  }else if( strcmp(zCmd, "app4tab")==0 ){
    sqlite3VdbeAppendP4(kvV, sqlite3FindTable(kvDb, a[1], 0), P4_TABLE);
  }else if( strcmp(zCmd, "app4mem")==0 ){
    sqlite3VdbeAppendP4(kvV, kvValue(1), P4_MEM);
  }else if( strcmp(zCmd, "jumphere")==0 ){
    sqlite3VdbeJumpHere(kvV, atoi(a[1]));
  }else if( strcmp(zCmd, "jumppop")==0 ){
    sqlite3VdbeJumpHereOrPopInst(kvV, atoi(a[1]));
  }else if( strcmp(zCmd, "typeof")==0 ){
    sqlite3VdbeTypeofColumn(kvV, atoi(a[1]));
  }else if( strcmp(zCmd, "noop")==0 ){
    printf("< %d\n", sqlite3VdbeChangeToNoop(kvV, atoi(a[1])));
  }else if( strcmp(zCmd, "delprior")==0 ){
    printf("< %d\n", sqlite3VdbeDeletePriorOpcode(kvV, (u8)kvOpcode(a[1])));
  }else if( strcmp(zCmd, "runonce")==0 ){
    sqlite3VdbeRunOnlyOnce(kvV);
  }else if( strcmp(zCmd, "reusable")==0 ){
    sqlite3VdbeReusable(kvV);
  }else if( strcmp(zCmd, "oplist")==0 ){
    VdbeOpList aList[8];
    VdbeOp *pFirst;
    int nL = atoi(a[1]), k;
    for(k=0; k<nL; k++){
      aList[k].opcode = (u8)kvOpcode(a[2+4*k]);
      aList[k].p1 = (signed char)atoi(a[3+4*k]);
      aList[k].p2 = (signed char)atoi(a[4+4*k]);
      aList[k].p3 = (signed char)atoi(a[5+4*k]);
    }
    pFirst = sqlite3VdbeAddOpList(kvV, nL, aList, 0);
    printf("< %d\n", pFirst ? (int)(pFirst - kvV->aOp) : -1);
  }else if( strcmp(zCmd, "explain")==0 ){
    printf("< %d\n", sqlite3VdbeExplain(kvParse, (u8)atoi(a[1]), "%s #%d", kvText(3), atoi(a[2])));
  }else if( strcmp(zCmd, "explainpop")==0 ){
    sqlite3VdbeExplainPop(kvParse);
  }else if( strcmp(zCmd, "explainparent")==0 ){
    printf("< %d\n", sqlite3VdbeExplainParent(kvParse));
  }else if( strcmp(zCmd, "parseschema")==0 ){
    const char *zW = kvText(3);
    sqlite3VdbeAddParseSchemaOp(kvV, atoi(a[1]), zW ? sqlite3DbStrDup(kvDb, zW) : 0, (u16)atoi(a[2]));
  }else if( strcmp(zCmd, "endco")==0 ){
    sqlite3VdbeEndCoroutine(kvV, atoi(a[1]));
  }else if( strcmp(zCmd, "usesbtree")==0 ){
    sqlite3VdbeUsesBtree(kvV, atoi(a[1]));
  }else if( strcmp(zCmd, "numcols")==0 ){
    sqlite3VdbeSetNumCols(kvV, atoi(a[1]));
  }else if( strcmp(zCmd, "colname")==0 ){
    static char aCol[16][100]; static int iCol = 0;
    const char *zT = kvText(4);
    if( zT ){ strcpy(aCol[iCol&15], zT); zT = aCol[(iCol++)&15]; }
    printf("< %d\n", sqlite3VdbeSetColName(kvV, atoi(a[1]), atoi(a[2]), zT,
                                           strcmp(a[3], "static")==0 ? SQLITE_STATIC : SQLITE_TRANSIENT));
  }else if( strcmp(zCmd, "colnames")==0 ){
    int k;
    printf("< n %d %d\n", kvV->nResColumn, kvV->nResAlloc);
    for(k=0; k<kvV->nResAlloc*COLNAME_N; k++){
      printf("< c %d ", k); kvMemOut(&kvV->aColName[k]); printf("\n");
    }
  }else if( strcmp(zCmd, "setsql")==0 ){
    const char *zT = kvText(3);
    sqlite3VdbeSetSql(kvV, zT, atoi(a[2]), (u8)atoi(a[1]));
    printf("< %s %d %u\n", kvV->zSql, kvV->prepFlags, kvV->expmask);
  }else if( strcmp(zCmd, "bind")==0 ){
    /* as sqlite3_bind_*: text is stored in the encoding of the database */
    Mem *pVar = &kvV->aVar[atoi(a[1])-1];
    if( a[2][0]=='z' ){
      sqlite3VdbeMemSetZeroBlob(pVar, atoi(a[3]));
    }else if( a[2][0]=='d' ){
      /* as sqlite3_bind_text with a destructor: "bindst" prints how often it was called */
      sqlite3VdbeMemSetStr(pVar, sqlite3_mprintf("%s", kvText(3)), -1, SQLITE_UTF8, kvBindDel);
    }else{
      sqlite3_value *pNew = kvValue(2);
      sqlite3VdbeMemCopy(pVar, pNew);
      sqlite3ValueFree(pNew);
      if( pVar->flags & MEM_Str ) sqlite3VdbeChangeEncoding(pVar, ENC(kvDb));
    }
  }else if( strcmp(zCmd, "bindst")==0 ){
    printf("< bindst del=%d\n", nKvBindDel);
  }else if( strcmp(zCmd, "lastrowid")==0 ){
    /* lastrowid [N]: sets the connection's last insert rowid if N is given, and prints it */
    if( n>1 ) sqlite3_set_last_insert_rowid(kvDb, strtoll(a[1], 0, 10));
    printf("< lastrowid %lld\n", sqlite3_last_insert_rowid(kvDb));
  }else if( strcmp(zCmd, "cachectr")==0 ){
    printf("< cachectr %u\n", kvTopV->cacheCtr);
  }else if( strcmp(zCmd, "regtext")==0 ){
    /* regtext i: the register is given a text form and keeps its number, as sqlite3_value_text does */
    sqlite3VdbeMemStringify(&kvTopV->aMem[atoi(a[1])], ENC(kvDb), 0);
  }else if( strcmp(zCmd, "enc")==0 ){
    kvDb->enc = (u8)atoi(a[1]);
  }else if( strcmp(zCmd, "nexec")==0 ){
    kvDb->nVdbeExec = atoi(a[1]);
  }else if( strcmp(zCmd, "limitlen")==0 ){
    kvDb->aLimit[SQLITE_LIMIT_LENGTH] = atoi(a[1]);
  }else if( strcmp(zCmd, "threads")==0 ){
    /* threads n: the sorter's worker threads (PRAGMA threads), which run when they are made (katFaultSim) */
    kvDb->aLimit[SQLITE_LIMIT_WORKER_THREADS] = atoi(a[1]);
  }else if( strcmp(zCmd, "cachesize")==0 ){
    /* cachesize n: the main database's cache_size, which sizes the sorter's PMAs (PRAGMA cache_size) */
    kvDb->aDb[0].pSchema->cache_size = atoi(a[1]);
  }else if( strcmp(zCmd, "tempstore")==0 ){
    kvDb->temp_store = (u8)atoi(a[1]);
  }else if( strcmp(zCmd, "expand")==0 ){
    /* sqlite3VdbeExpandSql of a text with \HH escapes */
    char *zIn = (char*)kvText(1);
    char *zOut;
    if( zIn==0 ) zIn = "";
    kvUnescape(zIn);
    zOut = sqlite3VdbeExpandSql(kvV, zIn);
    if( zOut==0 ){
      printf("< xnull\n");
    }else{
      printf("< x ");
      kvPrintEscaped(zOut, (int)strlen(zOut));
      printf("\n");
      sqlite3_free(zOut);
    }
  }else if( strcmp(zCmd, "expmask")==0 ){
    kvV->expmask = (u32)atoi(a[1]);
  }else if( strcmp(zCmd, "getop")==0 ){
    /* after a failed allocation the answer is a static dummy, whose contents are whatever was last written */
    Op *pOp = sqlite3VdbeGetOp(kvV, atoi(a[1]));
    if( pOp==&kvV->aOp[atoi(a[1])] ) printf("< real %d\n", pOp->opcode); else printf("< dummy\n");
  }else if( strcmp(zCmd, "vlist")==0 ){
    kvParse->pVList = sqlite3VListAdd(kvDb, kvParse->pVList, a[1], (int)strlen(a[1]), atoi(a[2]));
  }else if( strcmp(zCmd, "nextop")==0 ){
    /* sqlite3VdbeNextOpcode from the first row to the last: the rows of the bytecode virtual tables */
    Mem sub; int iPc = 0, iAddr = 0, rc; Op *aOp = 0;
    sqlite3VdbeMemInit(&sub, kvDb, MEM_Null);
    while( (rc = sqlite3VdbeNextOpcode(kvV, atoi(a[2]) ? &sub : 0, atoi(a[1]), &iPc, &iAddr, &aOp))==SQLITE_OK ){
      printf("< n %d %d %s %s %d\n", iPc, iAddr, aOp==kvV->aOp ? "m" : "s", sqlite3OpcodeName(aOp[iAddr].opcode),
             aOp[iAddr].p1);
    }
    printf("< nrc %d %d\n", rc, iPc);
    sqlite3VdbeMemRelease(&sub);
  }else if( strcmp(zCmd, "dblquote")==0 ){
    sqlite3VdbeAddDblquoteStr(kvDb, kvV, kvText(1));
  }else if( strcmp(zCmd, "usesdq")==0 ){
    printf("< %d\n", sqlite3VdbeUsesDoubleQuotedString(kvV, kvText(1)));
  }else if( strcmp(zCmd, "cur")==0 ){
    printf("< %d\n", sqlite3VdbeCurrentAddr(kvV));
  }else if( strcmp(zCmd, "sub")==0 ){
    sqlite3ParseObjectInit(&kvSub, kvDb);
    kvSub.pToplevel = &kvTop;
    kvParse = &kvSub;
    kvV = sqlite3VdbeCreate(&kvSub);
    kvInSub = 1;
  }else if( strcmp(zCmd, "endsub")==0 ){
    SubProgram *pProgram = sqlite3DbMallocZero(kvDb, sizeof(SubProgram));
    sqlite3VdbeLinkSubProgram(kvTopV, pProgram);
    pProgram->aOp = sqlite3VdbeTakeOpArray(kvV, &pProgram->nOp, &kvTop.nMaxArg);
    pProgram->nMem = kvSub.nMem;
    pProgram->nCsr = kvSub.nTab;
    printf("< %d %d %d %d\n", nKvProg, pProgram->nOp, kvTop.nMaxArg, kvSub.nLabel);
    kvDumpOps(pProgram->aOp, pProgram->nOp);
    apKvProg[nKvProg++] = pProgram;
    sqlite3VdbeDelete(kvV);
    sqlite3ParseObjectReset(&kvSub);
    kvParse = &kvTop; kvV = kvTopV; kvInSub = 0;
  }else if( strcmp(zCmd, "limit")==0 ){
    sqlite3_limit(kvDb, SQLITE_LIMIT_VDBE_OP, atoi(a[1]));
  }else if( strcmp(zCmd, "st")==0 ){
    kvState();
  }else if( strcmp(zCmd, "dump")==0 ){
    kvDumpOps(kvV->aOp, kvV->nOp);
  }else if( strcmp(zCmd, "ready")==0 ){
    sqlite3VdbeMakeReady(kvV, kvParse);
    printf("< ready nMem=%d nVar=%d nCursor=%d readOnly=%d bIsReader=%d stmtJournal=%d explain=%d nResColumn=%d "
           "state=%d pc=%d errorAction=%d cacheCtr=%d minWriteFileFormat=%d pFree=%d nLabel=%d hasVList=%d parseVList=%d\n",
           kvV->nMem, kvV->nVar, kvV->nCursor, kvV->readOnly, kvV->bIsReader, kvV->usesStmtJournal, kvV->explain,
           kvV->nResColumn, kvV->eVdbeState, kvV->pc, kvV->errorAction, kvV->cacheCtr, kvV->minWriteFileFormat,
           kvV->pFree ? sqlite3DbMallocSize(kvDb, kvV->pFree) : 0, kvParse->nLabel, kvV->pVList!=0,
           kvParse->pVList!=0);
  }else if( strcmp(zCmd, "list")==0 ){
    int rc, k;
    kvStart();
    kvV->pc = 0;
    while( (rc = sqlite3VdbeList(kvV))==SQLITE_ROW ){
      printf("< row ");
      for(k=0; k<kvV->nResColumn; k++){
        if( k ) printf("|");
        kvMemOut(&kvV->pResultRow[k]);
      }
      printf("\n");
    }
    printf("< rc %d %d %d %s\n", rc, kvV->rc, kvV->pc, kvV->zErrMsg ? kvV->zErrMsg : "~");
  }else if( strcmp(zCmd, "start")==0 ){
    kvStart();
  }else if( strcmp(zCmd, "vset")==0 ){
    int v = atoi(a[2]);
    if( strcmp(a[1], "rc")==0 ) kvV->rc = v;
    else if( strcmp(a[1], "errorAction")==0 ) kvV->errorAction = (u8)v;
    else if( strcmp(a[1], "readOnly")==0 ) kvV->readOnly = v;
    else if( strcmp(a[1], "bIsReader")==0 ) kvV->bIsReader = v;
    else if( strcmp(a[1], "usesStmtJournal")==0 ) kvV->usesStmtJournal = v;
    else if( strcmp(a[1], "changeCntOn")==0 ) kvV->changeCntOn = v;
    else if( strcmp(a[1], "nChange")==0 ) kvV->nChange = v;
    else if( strcmp(a[1], "iStatement")==0 ) kvV->iStatement = v;
    else if( strcmp(a[1], "nStmtDefCons")==0 ) kvV->nStmtDefCons = v;
    else if( strcmp(a[1], "nStmtDefImmCons")==0 ) kvV->nStmtDefImmCons = v;
    else if( strcmp(a[1], "nFkConstraint")==0 ) kvV->nFkConstraint = v;
    else if( strcmp(a[1], "pc")==0 ) kvV->pc = v;
    else if( strcmp(a[1], "prepFlags")==0 ) kvV->prepFlags = (u8)v;
    else{ printf("kat: no vset %s\n", a[1]); exit(1); }
  }else if( strcmp(zCmd, "dbset")==0 ){
    int v = atoi(a[2]);
    if( strcmp(a[1], "autoCommit")==0 ) kvDb->autoCommit = (u8)v;
    else if( strcmp(a[1], "nStatement")==0 ) kvDb->nStatement = v;
    else if( strcmp(a[1], "nDeferredCons")==0 ) kvDb->nDeferredCons = v;
    else if( strcmp(a[1], "nDeferredImmCons")==0 ) kvDb->nDeferredImmCons = v;
    else if( strcmp(a[1], "nVdbeActive")==0 ) kvDb->nVdbeActive = v;
    else if( strcmp(a[1], "nVdbeWrite")==0 ) kvDb->nVdbeWrite = v;
    else if( strcmp(a[1], "errByteOffset")==0 ) kvDb->errByteOffset = v;
    else if( strcmp(a[1], "errMask")==0 ) kvDb->errMask = v;
    else if( strcmp(a[1], "initBusy")==0 ) kvDb->init.busy = (u8)v;
    else if( strcmp(a[1], "deferFKs")==0 ){
      if( v ) kvDb->flags |= SQLITE_DeferFKs; else kvDb->flags &= ~(u64)SQLITE_DeferFKs;
    }else if( strcmp(a[1], "corruptRO")==0 ){
      if( v ) kvDb->flags |= SQLITE_CorruptRdOnly; else kvDb->flags &= ~(u64)SQLITE_CorruptRdOnly;
    }else if( strcmp(a[1], "schemaChange")==0 ){
      if( v ) kvDb->mDbFlags |= DBFLAG_SchemaChange; else kvDb->mDbFlags &= ~DBFLAG_SchemaChange;
    }else{ printf("kat: no dbset %s\n", a[1]); exit(1); }
  }else if( strcmp(zCmd, "seterr")==0 ){
    const char *zT = kvText(1);
    if( zT ){
      sqlite3VdbeError(kvV, "%s", zT);
    }else{
      sqlite3DbFree(kvDb, kvV->zErrMsg);
      kvV->zErrMsg = 0;
    }
  }else if( strcmp(zCmd, "oom")==0 ){
    sqlite3OomFault(kvDb);
  }else if( strcmp(zCmd, "halt")==0 ){
    printf("< halt %d\n", sqlite3VdbeHalt(kvV));
  }else if( strcmp(zCmd, "vst")==0 ){
    kvVst();
  }else if( strcmp(zCmd, "dbst")==0 ){
    kvDbst();
  }else if( strcmp(zCmd, "reset")==0 ){
    printf("< reset %d\n", sqlite3VdbeReset(kvV));
  }else if( strcmp(zCmd, "rewind")==0 ){
    sqlite3VdbeRewind(kvV);
  }else if( strcmp(zCmd, "resetstep")==0 ){
    sqlite3VdbeResetStepResult(kvV);
  }else if( strcmp(zCmd, "transfer")==0 ){
    printf("< transfer %d\n", sqlite3VdbeTransferError(kvV));
  }else if( strcmp(zCmd, "checkfk")==0 ){
    printf("< checkfk %d\n", sqlite3VdbeCheckFk(kvV, atoi(a[1])));
  }else if( strcmp(zCmd, "closestmt")==0 ){
    printf("< closestmt %d\n", sqlite3VdbeCloseStatement(kvV, atoi(a[1])));
  }else if( strcmp(zCmd, "hooks")==0 ){
    sqlite3_commit_hook(kvDb, atoi(a[1]) ? kvCommitHook : 0, 0);
    sqlite3_rollback_hook(kvDb, atoi(a[1]) ? kvRollbackHook : 0, 0);
  }else if( strcmp(zCmd, "savepoint")==0 ){
    /* as OP_Savepoint opens one */
    int nName = (int)strlen(a[1]);
    Savepoint *pNew = sqlite3DbMallocRawNN(kvDb, sizeof(Savepoint)+nName+1);
    pNew->zName = (char*)&pNew[1];
    memcpy(pNew->zName, a[1], nName+1);
    kvDb->nSavepoint++;
    pNew->pNext = kvDb->pSavepoint;
    kvDb->pSavepoint = pNew;
    pNew->nDeferredCons = kvDb->nDeferredCons;
    pNew->nDeferredImmCons = kvDb->nDeferredImmCons;
  }else if( strcmp(zCmd, "rollbackall")==0 ){
    sqlite3RollbackAll(kvDb, atoi(a[1]));
  }else if( strcmp(zCmd, "closesavepoints")==0 ){
    sqlite3CloseSavepoints(kvDb);
  }else if( strcmp(zCmd, "expire")==0 ){
    sqlite3ExpirePreparedStatements(kvDb, atoi(a[1]));
  }else if( strcmp(zCmd, "auth")==0 ){
    sqlite3_set_authorizer(kvDb, atoi(a[1]) ? kvAuthorizer : 0, 0);
  }else if( strcmp(zCmd, "setenc")==0 ){
    sqlite3SetTextEncoding(kvDb, (u8)atoi(a[1]));
  }else if( strcmp(zCmd, "other")==0 ){
    /* other: a second statement on the connection; "other st" prints its expired flag, "other end" deletes it */
    if( n>1 && strcmp(a[1], "st")==0 ){
      printf("< other expired=%d stmts=%d\n", kvOtherV->expired, kvStmtCount());
    }else if( n>1 && strcmp(a[1], "end")==0 ){
      sqlite3VdbeDelete(kvOtherV);
      kvOtherV = 0;
      sqlite3ParseObjectReset(&kvOther);
    }else{
      sqlite3ParseObjectInit(&kvOther, kvDb);
      kvOtherV = sqlite3VdbeCreate(&kvOther);
    }
  }else if( strcmp(zCmd, "expired")==0 ){
    printf("< expired %d %d\n", kvTopV->expired, kvV->expired);
  }else if( strcmp(zCmd, "setchanges")==0 ){
    sqlite3VdbeSetChanges(kvDb, atoi(a[1]));
  }else if( strcmp(zCmd, "countchanges")==0 ){
    sqlite3VdbeCountChanges(kvV);
    printf("< %d\n", kvV->changeCntOn);
  }else if( strcmp(zCmd, "varmask")==0 ){
    sqlite3VdbeSetVarmask(kvV, atoi(a[1]));
    printf("< %u\n", kvV->expmask);
  }else if( strcmp(zCmd, "boundvalue")==0 ){
    sqlite3_value *pVal = sqlite3VdbeGetBoundValue(atoi(a[1]) ? kvV : 0, atoi(a[1]) ? atoi(a[1]) : 1, (u8)a[2][0]);
    if( pVal==0 ){
      printf("< bound none\n");
    }else{
      printf("< bound %d ", pVal->flags & MEM_AffMask);
      if( pVal->flags & MEM_Real ){
        char zNum[60];
        sqlite3_snprintf(sizeof(zNum), zNum, "%!.15g", pVal->u.r);
        printf("%s", zNum);
      }else{
        kvMemOut(pVal);
      }
      printf("\n");
      sqlite3ValueFree(pVal);
    }
  }else if( strcmp(zCmd, "aux")==0 || strcmp(zCmd, "aux0")==0 ){
    /* as sqlite3_set_auxdata adds one; aux0 has no destructor */
    AuxData *pAux = sqlite3DbMallocZero(kvDb, sizeof(AuxData));
    pAux->iAuxOp = atoi(a[1]);
    pAux->iAuxArg = atoi(a[2]);
    pAux->pAux = SQLITE_INT_TO_PTR(atoi(a[1])*1000 + atoi(a[2]));
    pAux->xDeleteAux = zCmd[3] ? 0 : kvAuxDel;
    pAux->pNextAux = kvV->pAuxData;
    kvV->pAuxData = pAux;
  }else if( strcmp(zCmd, "delaux")==0 ){
    sqlite3VdbeDeleteAuxData(kvDb, &kvV->pAuxData, atoi(a[1]), atoi(a[2]));
  }else if( strcmp(zCmd, "auxlist")==0 ){
    AuxData *pAux;
    printf("< aux");
    for(pAux=kvV->pAuxData; pAux; pAux=pAux->pNextAux) printf(" %d:%d", pAux->iAuxOp, pAux->iAuxArg);
    printf("\n");
  }else if( strcmp(zCmd, "step")==0 ){
    /* sqlite3Step: the result code, then the row */
    int rc = sqlite3Step(kvV), k;
    printf("< step %d pc=%d\n", rc, kvV->pc);
    for(k=0; rc==SQLITE_ROW && k<kvV->nResColumn; k++){
      printf("< col %d ", k);
      kvCell(&kvV->pResultRow[k]);
      printf("\n");
    }
  }else if( strcmp(zCmd, "sreset")==0 ){
    printf("< sreset %d\n", sqlite3_reset((sqlite3_stmt*)kvV));
  }else if( strcmp(zCmd, "regs")==0 ){
    int k;
    for(k=0; k<atoi(a[2]); k++){
      printf("< reg %d ", atoi(a[1])+k);
      kvCell(&kvV->aMem[atoi(a[1])+k]);
      printf("\n");
    }
  }else if( strcmp(zCmd, "regtype")==0 ){
    /* regtype i n: the flags of registers and the length of a text or blob, for values whose content is not
    ** read (OP_Column for typeof() or length() gives a bogus one) */
    int k;
    for(k=0; k<atoi(a[2]); k++){
      Mem *pM = &kvV->aMem[atoi(a[1])+k];
      printf("< reg %d f=%04x", atoi(a[1])+k, pM->flags);
      if( pM->flags & (MEM_Str|MEM_Blob) ) printf(" n=%d", pM->n);
      printf("\n");
    }
  }else if( strcmp(zCmd, "regsum")==0 ){
    /* regsum i n: as regs, a text or blob given by its length and a hash of its bytes (h*31+b, 32 bits) */
    int k, j;
    for(k=0; k<atoi(a[2]); k++){
      Mem *pM = &kvV->aMem[atoi(a[1])+k];
      printf("< reg %d f=%04x", atoi(a[1])+k, pM->flags);
      if( pM->flags & (MEM_Int|MEM_IntReal) ) printf(" i=%lld", (long long)pM->u.i);
      if( pM->flags & (MEM_Str|MEM_Blob) ){
        unsigned h = 0;
        for(j=0; j<pM->n; j++) h = h*31 + (unsigned char)pM->z[j];
        printf(" n=%d", pM->n);
        if( pM->flags & MEM_Str ) printf(" enc=%d", pM->enc);
        printf(" #%08x", h);
        if( pM->flags & MEM_Zero ) printf(" zero=%d", pM->u.nZero);
      }
      printf("\n");
    }
  }else if( strcmp(zCmd, "reg")==0 ){
    /* reg i kind value: sets a register, text in the encoding of the database */
    Mem *pReg = &kvV->aMem[atoi(a[1])];
    if( a[2][0]=='z' ){
      sqlite3VdbeMemSetZeroBlob(pReg, atoi(a[3]));
    }else{
      sqlite3_value *pNew = kvValue(2);
      sqlite3VdbeMemCopy(pReg, pNew);
      sqlite3ValueFree(pNew);
      if( pReg->flags & MEM_Str ) sqlite3VdbeChangeEncoding(pReg, ENC(kvDb));
    }
  }else if( strcmp(zCmd, "regsub")==0 ){
    Mem *pReg = &kvV->aMem[atoi(a[1])];
    pReg->flags |= MEM_Subtype;
    pReg->eSubtype = (u8)atoi(a[2]);
  }else if( strcmp(zCmd, "progress")==0 ){
    /* progress N stop [1]: every N instructions; its stop-th call interrupts, by its result or (1) by
    ** sqlite3_interrupt */
    kvProgN = 0;
    kvProgStop = atoi(a[2]);
    kvProgMode = n>3 ? atoi(a[3]) : 0;
    sqlite3_progress_handler(kvDb, atoi(a[1]), atoi(a[1])>0 ? kvProgress : 0, 0);
  }else if( strcmp(zCmd, "heaplimit")==0 ){
    /* heaplimit N: no allocation may take the memory in use more than N bytes further; 0 removes the limit */
    sqlite3_hard_heap_limit64(atoi(a[1])>0 ? sqlite3_memory_used()+atoi(a[1]) : 0);
  }else if( strcmp(zCmd, "counter")==0 ){
    printf("< counter %u\n", kvV->aCounter[atoi(a[1])]);
  }else if( strcmp(zCmd, "subtoken")==0 ){
    apKvProg[atoi(a[1])]->token = (void*)(sqlite3_int64)atoi(a[2]);
  }else if( strcmp(zCmd, "triggerdepth")==0 ){
    kvDb->aLimit[SQLITE_LIMIT_TRIGGER_DEPTH] = atoi(a[1]);
  }else if( strcmp(zCmd, "csr")==0 ){
    /* csr i: cursor i of the running program, with what OP_Column last parsed of its row (fields that are not
    ** set before OP_Column has read a row of the cursor) */
    VdbeCursor *pC = kvV->apCsr[atoi(a[1])];
    if( pC==0 ){
      printf("< csr %d ~\n", atoi(a[1]));
    }else{
      int cached = pC->cacheStatus==kvV->cacheCtr;
      printf("< csr %d type=%d nField=%d nullRow=%d seekResult=%d isTable=%d noReuse=%d seq=%lld cached=%d",
             atoi(a[1]), pC->eCurType, pC->nField, pC->nullRow, pC->seekResult, pC->isTable, pC->noReuse,
             (long long)pC->seqCount, cached);
      if( pC->cacheStatus!=CACHE_STALE ){
        printf(" nHdrParsed=%d iHdrOffset=%d szRow=%d", pC->nHdrParsed, pC->iHdrOffset, pC->szRow);
      }
      printf("\n");
    }
  }else if( strcmp(zCmd, "frames")==0 ){
    int nDel = 0; VdbeFrame *pF;
    for(pF=kvV->pDelFrame; pF; pF=pF->pParent) nDel++;
    printf("< frames nFrame=%d hasFrame=%d del=%d nMem=%d nCursor=%d nOp=%d\n", kvV->nFrame, kvV->pFrame!=0, nDel,
           kvV->nMem, kvV->nCursor, kvV->nOp);
  }else if( strcmp(zCmd, "list1")==0 ){
    /* one step of the listing: its row stays in the registers */
    int rc, k;
    kvStart();
    rc = sqlite3VdbeList(kvV);
    printf("< row1 %d ", rc);
    for(k=0; rc==SQLITE_ROW && k<kvV->nResColumn; k++){
      if( k ) printf("|");
      kvMemOut(&kvV->pResultRow[k]);
    }
    printf("\n");
  }else if( strcmp(zCmd, "interrupt")==0 ){
    kvDb->u1.isInterrupted = atoi(a[1]);
  }else if( strcmp(zCmd, "triggereqp")==0 ){
    if( atoi(a[1]) ) kvDb->flags |= SQLITE_TriggerEQP; else kvDb->flags &= ~(u64)SQLITE_TriggerEQP;
  }else if( strcmp(zCmd, "end")==0 ){
    kvDb->u1.isInterrupted = 0;
    kvDb->flags &= ~(u64)SQLITE_TriggerEQP;
    kvDb->enc = SQLITE_UTF8;
    kvDb->nVdbeExec = 0;
    kvDb->aLimit[SQLITE_LIMIT_LENGTH] = SQLITE_MAX_LENGTH;
    /* "end 1" finalizes as the application does */
    rcEnd = n>1 ? sqlite3_finalize((sqlite3_stmt*)kvTopV) : sqlite3VdbeFinalize(kvTopV);
    oomEnd = kvDb->mallocFailed;      /* whether the connection is left with a failed allocation */
    sqlite3ParseObjectReset(&kvTop);
    sqlite3OomClear(kvDb);
    sqlite3_limit(kvDb, SQLITE_LIMIT_VDBE_OP, SQLITE_MAX_VDBE_OP);
    printf("< end %d active=%d read=%d write=%d stmts=%d oom=%d\n", rcEnd, kvDb->nVdbeActive, kvDb->nVdbeRead,
           kvDb->nVdbeWrite, kvStmtCount(), oomEnd);
    /* the connection as a new one for the next case, but for the value of its error message (pErr) */
    sqlite3_commit_hook(kvDb, 0, 0);
    sqlite3_rollback_hook(kvDb, 0, 0);
    sqlite3_set_authorizer(kvDb, 0, 0);
    sqlite3_progress_handler(kvDb, 0, 0, 0);
    sqlite3_hard_heap_limit64(0);
    kvDb->aLimit[SQLITE_LIMIT_TRIGGER_DEPTH] = SQLITE_MAX_TRIGGER_DEPTH;
    sqlite3CloseSavepoints(kvDb);
    kvDb->autoCommit = 1;
    kvDb->nDeferredCons = 0;
    kvDb->nDeferredImmCons = 0;
    kvDb->flags &= ~(u64)(SQLITE_DeferFKs|SQLITE_CorruptRdOnly);
    kvDb->mDbFlags &= ~DBFLAG_SchemaChange;
    kvDb->errMask = 0xff;
    kvDb->nChange = 0;
    kvDb->nTotalChange = 0;
    kvDb->nVdbeActive = kvDb->nVdbeRead = kvDb->nVdbeWrite = 0;
    /* sqlite3RollbackAll after a schema change drops the schema: the tables t1 and t2 are read again */
    if( !kvNoInit && !DbHasProperty(kvDb, 0, DB_SchemaLoaded) ){
      char *zInitErr = 0;
      kvDb->init.busy = 0;
      sqlite3Init(kvDb, &zInitErr);
      sqlite3DbFree(kvDb, zInitErr);
    }
    kvDb->errCode = SQLITE_OK;
    if( kvDb->pErr ) sqlite3ValueSetNull(kvDb->pErr);
    kvDb->errByteOffset = -1;
  }else{
    printf("kat: unknown command %s\n", zCmd); exit(1);
  }
}

static void katVdbe(void){
  static const char *azCase[] = {
    /* the smallest program, and the plain operand setters */
    "new\nst\ndump\nop0 Halt\nop1 Integer 7\nop2 Integer 5 2\nop Add 1 2 3\ncur\nchp1 1 9\nchp2 2 4\nchp3 3 8\n"
    "chp5 513\nchop 1 Noop\ndump\nst\nset nMem 3\nready\ndump\nend",
    /* the life of a statement that reads no database, before the connection has had an error message: started,
    ** halted, reset, rewound and run again; a statement that never ran leaves the connection's error alone */
    "new\nop Integer 1 1 0\nop Halt 0 0 0\nset nMem 1\ndbst\nready\nvst\ndbset errByteOffset 7\nreset\nvst\ndbst\n"
    "start\nvst\ndbst\nhalt\nvst\ndbst\nreset\nvst\ndbst\nrewind\nvst\nstart\ndbst\nvset rc 1\nreset\nvst\n"
    "dbst\nrewind\nvst\nend",
    /* labels: forward and backward jumps, a label resolved before its jump is coded, more than ten labels */
    "new\nlabel\nlabel\nop Goto 0 L0 0\nop Integer 1 1 0\nresolve L1\nop Integer 2 2 0\nop If 1 L1 0\n"
    "resolve L0\nop IfNot 1 L1 7\nop Halt 0 0 0\nst\ndump\nset nMem 2\nready\ndump\nend",
    "new\nlabel\nlabel\nlabel\nlabel\nlabel\nlabel\nlabel\nlabel\nlabel\nlabel\nlabel\nlabel\nop Goto 0 L11 0\n"
    "resolve L0\nop Goto 0 L0 0\nresolve L5\nop Eq 1 L5 2\nop Ne 1 L11 2\nresolve L11\nst\nop Goto 0 L5 0\n"
    "label\nop Lt 3 L12 4\nresolve L12\nop Halt 0 0 0\nst\nset nMem 4\nready\ndump\nend",
    /* jumpHere and jumpHereOrPopInst */
    "new\nop Once 0 0 0\nop Integer 1 1 0\njumphere 1\nop If 1 0 0\njumppop 3\nst\nop If 1 0 0\n"
    "op Integer 2 2 0\njumppop 3\nop Halt 0 0 0\ngoto 2\ndump\nset nMem 2\nready\ndump\nend",
    /* P4 text: transient with a length, with zero (the whole), static, dynamic, NULL, and replaced */
    "new\nop4 String8 0 1 0 0 hello world\nop4 String8 0 2 0 3 hello world\nop4 String8 0 3 0 static a static one\n"
    "op4 String8 0 4 0 dynamic a dynamic one\nop4 String8 0 5 0 0 ~\nop4 String8 0 6 0 static ~\n"
    "op4 String8 0 7 0 dynamic ~\nop4 String8 0 8 0 0 ^\nop4 String8 0 9 0 2 ^\ndump\nchp4 1 0 replaced\n"
    "chp4 2 static again\nchp4 -1 4 lastone\nchp4 3 0 ~\nchp4 5 static ~\nchp4int 6 77\nchp4int 4 -5\n"
    "chp4 4 0 over an int\ndump\nloadstr 3 loaded text\nmultiload 4 sis one 2 three\nmultiload 7 sis ~ -9 ~\n"
    "multiload 10 ii 3 4\nmultiload 12 sX skipped\ndump\nset nMem 14\nready\ndump\nend",
    /* P4 integers, 64-bit integers, reals, integer arrays */
    "new\nop4int OpenRead 0 2 0 3\nop4int Integer 0 1 0 -2147483648\nop4i64 Int64 0 1 0 9223372036854775807\n"
    "op4i64 Int64 0 2 0 -9223372036854775808\nop4i64 Int64 0 3 0 0\nop4real Real 0 1 0 3ff8000000000000\n"
    "op4real Real 0 2 0 3fb999999999999a\nop4real Real 0 3 0 c1e0000000000000\nop4real Real 0 4 0 7fefffffffffffff\n"
    "op4real Real 0 5 0 0000000000000001\nop4real Real 0 6 0 7ff0000000000000\nop4real Real 0 7 0 8000000000000000\n"
    "op4arr Permutation 0 0 0 3 2 0 1\nop4arr Permutation 0 0 0 1 4294967295\nop4arr Permutation 0 0 0 0\n"
    "dump\nset nMem 7\nset nTab 1\nready\ndump\nend",
    /* P4 collations and KeyInfo */
    "new\nop4coll CollSeq 0 0 0 BINARY\nop4coll CollSeq 0 0 0 NOCASE\nop4coll CollSeq 0 0 0 RTRIM\n"
    "op4coll CollSeq 0 0 0 ~\nop4coll CollSeq 0 0 0 a_collation_with_a_long_name\n"
    "op4coll CollSeq 0 0 0 exactly18characters\nop4key OpenRead 0 2 0 2 1 0:BINARY 1:NOCASE 0:-\n"
    "op4key OpenWrite 1 3 0 4 0 3:RTRIM 2:BINARY 0:- 1:-\nop4key SorterOpen 2 0 0 0 1 0:-\n"
    "op Compare 1 2 3\napp4key 3 0 1:NOCASE 2:- 3:BINARY\nop Eq 1 0 2\napp4coll NOCASE\nop Ne 1 0 2\n"
    "chp4coll -1 RTRIM\nop Lt 1 0 2\nchp4coll -1 ~\nop OpenRead 3 4 0\nchp4key 11 1 1 1:BINARY 0:NOCASE\n"
    "dump\nset nMem 3\nset nTab 4\nready\ndump\nend",
    /* P4 functions, function calls, values and tables */
    "new\nop4func AggStep 0 1 2 count 1\nop4func AggFinal 2 1 0 count 1\nop AggStep 0 1 2\napp4func sum 1\n"
    "funccall 0 1 3 2 substr 0\nfunccall 3 4 5 1 abs 46\nfunccall 0 0 6 0 random 4\nfunccall 0 0 6 0 random 65\nst\n"
    "op4mem String8 0 1 0 i 42\nop4mem String8 0 2 0 i -9223372036854775808\nop4mem String8 0 3 0 r 3ff8000000000000\n"
    "op4mem String8 0 4 0 s some text\nop4mem String8 0 5 0 n\nop4mem String8 0 6 0 b blobby\n"
    "op Noop 0 0 0\napp4mem s appended\nop4tab OpenRead 0 2 0 t1\nop OpenRead 1 3 0\napp4tab t2\n"
    "dump\nnoop 1\nnoop 4\nnoop 8\nnoop 14\ndelprior OpenRead\ndelprior OpenRead\ndump\n"
    "set nMem 6\nset nTab 2\nready\ndump\nend",
    /* resolveP2Values: what makes a statement a reader or a writer; the statement journal */
    "new\nop Transaction 0 0 1\nop Halt 0 0 0\nset isMultiWrite 1\nready\nend",
    "new\nop Transaction 0 1 1\nop Halt 0 0 0\nset isMultiWrite 1\nset mayAbort 1\nready\nend",
    "new\nop AutoCommit 1 0 0\nready\nend",
    "new\nop Savepoint 0 0 0\nset mayAbort 1\nready\nend",
    "new\nop Checkpoint 0 0 0\nready\nend",
    "new\nop Vacuum 0 0 0\nready\nend",
    "new\nop JournalMode 0 1 0\nready\nend",
    "new\nop Integer 1 1 0\nop ResultRow 1 1 0\nset nMem 1\nready\nend",
    /* resolveP2Values: the argument count of virtual-table opcodes */
    "new\nop VUpdate 0 5 1\nop Integer 3 2 0\nop Integer 2 3 0\nop Integer 9 4 0\nop VFilter 0 1 3\n"
    "op VUpdate 0 7 1\nset nMaxArg 2\nset nMem 8\nset nTab 1\nready\ndump\nend",
    "new\nop VUpdate 0 5 1\nset nMaxArg 6\nset nMem 60\nready\nend",
    /* ... seen in what is allocated beyond the op array, once the array has only 24 bytes left */
    "new\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop "
    "0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\no"
    "p Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0"
    " 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop"
    " Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 "
    "0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\n""op Integer 9 4 0\nop VFilter 0 1 3\nst\nready\nend",
    "new\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop "
    "0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\no"
    "p Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0"
    " 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop"
    " Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 "
    "0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\n""op Integer 1 4 0\nop VUpdate 0 5 3\nst\nready\nend",
    "new\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop "
    "0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\no"
    "p Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0"
    " 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop"
    " Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 "
    "0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\n""op Integer 1 4 0\nop Halt 0 0 0\nset nMaxArg 4\nst\nready\nend",
    "new\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop "
    "0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\no"
    "p Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0"
    " 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop"
    " Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 "
    "0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\n""op Integer 1 4 0\nop Halt 0 0 0\nset nMaxArg 3\nst\nready\nend",
    /* makeReady: registers, parameters and cursors, in the unused end of the op array or beyond it */
    "new\nready\nend",
    "new\nset nMem 1\nready\nend",
    "new\nset nTab 1\nready\nend",
    "new\nset nMem 17\nset nTab 3\nset nVar 5\nset nMaxArg 4\nready\nend",
    "new\nset nMem 16\nready\nend",
    "new\nset nMem 17\nready\nend",
    "new\nset nMem 18\nset nVar 1\nready\nend",
    "new\nset nMem 5\nset nVar 12\nset nTab 2\nset nMaxArg 3\nready\nend",
    "new\nset nMem 2\nset nVar 20\nset nMaxArg 150\nset nTab 9\nready\nend",
    "new\nset explain 1\nready\nend",
    "new\nset explain 2\nset nMem 30\nready\nend",
    /* the op array grows: 42 slots, then doubling */
    "new\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\n"
    "op Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\n"
    "op Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\n"
    "op Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\n"
    "op Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\n"
    "op Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nst\nop Noop 0 0 0\nst\n"
    "op4int Integer 1 1 0 5\nst\nset nMem 3\nready\nend",
    /* addOpList: jumps are relocated, and the array grows for the whole list */
    "new\noplist 3 Integer 1 1 0 Goto 0 2 0 Halt 0 0 0\noplist 4 If 1 3 0 IfNot 1 0 0 Integer 5 2 9 Goto 0 1 0\n"
    "dump\nst\nset nMem 2\nready\ndump\nend",
    "new\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\n"
    "op Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\n"
    "op Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\n"
    "op Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\n"
    "op Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\n"
    "op Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nst\n"
    "oplist 3 Integer 1 1 0 Goto 0 2 0 Halt 0 0 0\nst\nset nMem 1\nready\nend",
    /* SQLITE_LIMIT_VDBE_OP: the program cannot grow, and what the assembler does after the failure */
    "new\nlimit 50\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\n"
    "op Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\n"
    "op Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\n"
    "op Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\n"
    "op Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\n"
    "op Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Integer 3 1 0\n"
    "st\nop Integer 4 2 0\nst\nop4int Integer 5 3 0 9\nop4 String8 0 1 0 0 lost\nop4 String8 0 1 0 dynamic lost\n"
    "op4coll CollSeq 0 0 0 NOCASE\n"
    "funccall 0 1 3 2 substr 0\nchp1 3 9\nchp2 3 9\nchp3 3 9\nchp5 9\nchop 3 Halt\njumphere 3\n"
    "chp4 3 0 lost\nchp4int 3 9\nnoop 3\ndelprior Integer\ncur\noplist 2 Integer 1 1 0 Halt 0 0 0\nst\ndump\n"
    "op4key OpenRead 0 2 0 1 0 0:NOCASE\nop4mem Variable 0 1 0 s a lost value\napp4mem i 5\napp4key 1 0 0:-\n"
    "chp4key 3 1 0 0:-\nop4func Function 0 1 2 abs 1\ngetop 3\ngetop 0\nst\ndump\nend",
    /* a program given up before it is made ready: its labels and its column names go with it */
    "new\nlabel\nlabel\nop Goto 0 L0 0\nresolve L1\nresolve L0\nnumcols 2\ncolname 0 0 static abc\n"
    "colname 1 0 transient a name that is copied\nst\ndump\nend",
    /* vdbetrace.c, sqlite3VdbeExpandSql: a statement without parameters is copied; in a nested run each line
    ** becomes a comment */
    "new\nop Halt 0 0 0\nset nMem 1\nready\nexpand select 1 from t1 where a='?'\nexpand ^\nnexec 2\n"
    "expand select 1;\\0a\\20\\20select 2\\0alast\nexpand one line\nexpand \\0a\\0a\nexpand a\\0a\nexpand ^\nend",
    /* ... the parameters by number, in order and by name, with every kind of value */
    "new\nset nVar 5\nvlist :abc 3\nvlist $x 4\nvlist @y 5\nop Halt 0 0 0\nset nMem 1\nready\n"
    "expand select ?, ?, :abc, ?2, $x, @y\n"
    "bind 1 i 42\nbind 2 r 3ff8000000000000\nbind 3 s it's a 'quoted' text\nbind 4 x blob\\00\\ff\\5c\nbind 5 z 10\n"
    "expand select ?, ?, :abc, ?2, $x, @y -- ? and :abc in a comment\n"
    "expand select ?3, ? from t1 where a='?' and b=\"?\" /* ?1 */ or c=?1\n"
    "bind 1 i -9223372036854775808\nbind 2 r 3fb999999999999a\nbind 3 t a\\00b\nbind 4 x ^\nbind 5 n\n"
    "expand ?5?4?3?2?1\nexpand ?\nexpand ?4 ?\n"
    "bind 1 r 54b249ad2594c37d\nbind 2 r 7ff0000000000000\nbind 3 s ^\nbind 4 r c00c000000000000\n"
    "bind 5 t caf\\c3\\a9 \\e2\\82\\ac\nexpand select ?1, ?2, ?3, ?4, ?5\n"
    "nexec 2\nexpand select ?\\0a:abc\nnexec 1\nexpand select @y, $x, ?000000001\nexpand ^\n"
    "expand select ?3, ?2, ?\nexpand select ?2, ?, ?1, ?\nbind 1 r 3fd5555555555555\nbind 2 r 4202a05f20000000\n"
    "expand ?1 ?2\nend",
    /* ... text of a UTF-16 database is shown in UTF-8 */
    "new\nset nVar 2\nop Halt 0 0 0\nset nMem 1\nready\nenc 2\nbind 1 s it's text\n"
    "bind 2 t h\\c3\\a9llo \\e2\\82\\ac \\f0\\9f\\98\\80\nexpand select ?, ?\nenc 3\nbind 1 s big endian\n"
    "bind 2 i 7\nexpand select ?, ?\nbind 2 t ^\nexpand ?2\nend",
    /* ... there is no text when it passes SQLITE_LIMIT_LENGTH */
    "new\nset nVar 1\nop Halt 0 0 0\nset nMem 1\nready\nbind 1 s a text of some length\nlimitlen 30\n"
    "expand select ?\nbind 1 i 1\nexpand select 1234567890123456789, ?\nexpand select 12345678901234567890, ?\n"
    "nexec 2\nexpand select 12345678901234567890\nexpand select 123456789012345678901\nend",
    "new\nop Halt 0 0 0\nset nMem 1\nready\nlimitlen 30\nexpand select 1234567890123456789012\n"
    "expand select 12345678901234567890123\nend",
    /* the statement lifecycle: an error and its message go to the connection at reset, with the error mask */
    "new\nop Halt 0 0 0\nset nMem 1\nready\nstart\nvset rc 275\nseterr a CHECK failed\nhalt\nvst\ndbst\nreset\n"
    "vst\ndbst\nrewind\nvst\nstart\nhalt\ndbset errByteOffset 5\nreset\ndbst\nrewind\ndbset errMask -1\nstart\n"
    "vset rc 275\nseterr again\nreset\nvst\ndbst\nresetstep\nvst\ntransfer\ndbst\nseterr third\nvset rc 1\n"
    "transfer\ndbst\nend",
    /* ... an allocation that failed makes the result SQLITE_NOMEM, at halt and at reset */
    "new\nop Halt 0 0 0\nset nMem 1\nready\nstart\noom\nhalt\nvst\ndbst\nreset\ndbst\nend",
    "new\nop Halt 0 0 0\nset nMem 1\nready\nstart\nhalt\noom\nreset\nvst\ndbst\nend",
    /* ... the statements of a connection, and their expiry */
    "new\nexpired\ndbst\nsub\ndbst\nexpire 0\nexpired\nexpire 1\nexpired\nop Halt 0 0 0\nendsub\ndbst\nexpired\n"
    "op Halt 0 0 0\nset nMem 1\nready\nexpired\nexpire 1\nexpired\nexpire -1\nexpired\nauth 1\nexpired\nexpire -1\n"
    "auth 0\nexpired\nexpire -1\nsetenc 2\nexpired\nexpire -1\nsetenc 1\nexpired\nend",
    /* ... the change counters, the parameter mask, and a bound value with an affinity */
    "new\nset nVar 40\nop Halt 0 0 0\nset nMem 1\nready\nsetchanges 5\ndbst\nsetchanges 7\ndbst\ncountchanges\n"
    "varmask 1\nvarmask 3\nvarmask 31\nvarmask 32\nvarmask 40\nboundvalue 1 C\nbind 1 s 12\nbind 2 i 5\n"
    "bind 3 r 3ff8000000000000\nbind 4 s abc\nboundvalue 1 C\nboundvalue 1 D\nboundvalue 1 B\nboundvalue 2 B\n"
    "boundvalue 2 A\nboundvalue 3 D\nboundvalue 4 C\nboundvalue 0 C\nbind 1 n\nboundvalue 1 B\nend",
    /* ... the auxiliary data of functions: all of it, or that of one instruction but for the arguments of a mask */
    "new\nop Halt 0 0 0\nset nMem 1\nready\naux 3 0\naux 3 1\naux0 3 2\naux 5 0\naux 3 40\naux 3 -1\naux 3 31\n"
    "auxlist\ndelaux 4 0\nauxlist\ndelaux 3 3\nauxlist\ndelaux 3 -1\nauxlist\ndelaux 3 0\nauxlist\naux 9 1\n"
    "delaux -1 0\nauxlist\naux 7 0\naux 7 1\nstart\nhalt\nauxlist\nend",
    /* ... main.c's sqlite3RollbackAll and sqlite3CloseSavepoints */
    "new\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\ndbset nDeferredCons 3\ndbset nDeferredImmCons 2\n"
    "dbset deferFKs 1\ndbset corruptRO 1\nrollbackall 0\ndbst\ndbset autoCommit 0\ndbset nDeferredCons 3\n"
    "rollbackall 516\ndbst\nsavepoint one\nsavepoint two\ndbset nStatement 2\ndbst\nclosesavepoints\ndbst\n"
    "hooks 0\nrollbackall 0\ndbst\nexpire 1\ndbset schemaChange 1\ndbset initBusy 1\nrollbackall 0\nexpired\ndbst\n"
    "dbset initBusy 0\nrollbackall 0\nexpired\ndbst\nend",
    /* ... sqlite3VdbeCheckFk and sqlite3VdbeCloseStatement */
    "new\nop Halt 0 0 0\nset nMem 1\nready\ncheckfk 0\ncheckfk 1\nvset nFkConstraint 1\ncheckfk 1\nvset errorAction 3\n"
    "checkfk 0\nvst\n"
    "vset prepFlags 128\nvset rc 0\ncheckfk 0\nvset nFkConstraint 0\ndbset nDeferredImmCons 1\ncheckfk 0\ncheckfk 1\n"
    "dbset nDeferredImmCons 0\ndbset nDeferredCons 1\ncheckfk 1\ndbset nDeferredCons 0\nseterr ~\nvset rc 0\n"
    "closestmt 2\ndbset nStatement 1\nclosestmt 2\ndbst\ndbset nStatement 0\nvset iStatement 1\nclosestmt 1\nvst\n"
    "dbst\ndbset nStatement 1\nvset nStmtDefCons 4\n"
    "vset nStmtDefImmCons 6\nclosestmt 1\nvst\ndbst\ndbset nStatement 1\nvset iStatement 1\nclosestmt 2\nvst\ndbst\nend",
    /* ... sqlite3VdbeHalt for a statement that reads a database: with autocommit and no error, it commits */
    "new\nop Transaction 0 0 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\ndbset nDeferredCons 0\ndbset deferFKs 1\n"
    "dbset schemaChange 1\ndbset nStatement 3\nstart\nvset nChange 4\ndbst\nhalt\nvst\ndbst\nend",
    /* ... deferred foreign key violations stop the commit */
    "new\nop Transaction 0 1 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\ndbset nDeferredCons 2\n"
    "vset nChange 9\nhalt\nvst\ndbst\nend",
    "new\nop Transaction 0 0 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\ndbset nDeferredCons 2\nhalt\nvst\n"
    "dbst\ndbset nDeferredCons 0\nend",
    /* ... immediate violations, and a connection that may not write after corruption */
    "new\nop Transaction 0 1 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\nvset nFkConstraint 1\nhalt\nvst\n"
    "dbst\nend",
    "new\nop Transaction 0 1 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\ndbset corruptRO 1\nvset nChange 4\n"
    "halt\nvst\ndbst\nend",
    /* ... an error with each error action, in autocommit mode */
    "new\nop Transaction 0 1 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\nvset rc 19\nseterr failed\n"
    "vset errorAction 2\nvset nChange 3\ndbset deferFKs 1\nhalt\nvst\ndbst\nend",
    /* ... an immediate violation is looked for after an error that only fails the statement */
    "new\nop Transaction 0 1 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\nvset rc 19\nseterr failed\n"
    "vset errorAction 3\nvset nFkConstraint 1\nhalt\nvst\ndbst\nend",
    "new\nop Transaction 0 1 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\nvset rc 19\nseterr failed\n"
    "vset errorAction 3\nvset nChange 3\nvset changeCntOn 1\nhalt\nvst\ndbst\nend",
    "new\nop Transaction 0 1 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\nvset rc 19\nseterr failed\n"
    "vset errorAction 1\nvset nChange 3\nvset changeCntOn 1\nhalt\nvst\ndbst\nend",
    /* ... SQLITE_SCHEMA while another statement runs leaves the transaction */
    "new\nop Transaction 0 1 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\nvset rc 17\ndbset nVdbeActive 2\n"
    "vset nChange 3\ndbset deferFKs 1\nhalt\nvst\ndbst\ndbset nVdbeActive 0\nend",
    /* ... inside a transaction: the statement is released or rolled back, or the transaction is (a case that
    ** rolls a statement back sets nStmtDefCons and nStmtDefImmCons, which only OP_Transaction initializes) */
    "new\nop Transaction 0 1 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\ndbset autoCommit 0\n"
    "vset changeCntOn 1\nvset nChange 6\ndbset nStatement 1\nvset iStatement 1\nhalt\nvst\ndbst\nend",
    "new\nop Transaction 0 1 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\ndbset autoCommit 0\n"
    "vset changeCntOn 1\nvset nChange 6\ndbset nStatement 1\nvset iStatement 1\nvset nStmtDefCons 8\n"
    "vset nStmtDefImmCons 3\nvset rc 19\n"
    "vset errorAction 2\nhalt\nvst\ndbst\nend",
    "new\nop Transaction 0 1 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\ndbset autoCommit 0\n"
    "vset changeCntOn 1\nvset nChange 6\nvset rc 19\nvset errorAction 3\nhalt\nvst\ndbst\nend",
    "new\nop Transaction 0 1 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\ndbset autoCommit 0\n"
    "savepoint sp\nvset changeCntOn 1\nvset nChange 6\nvset rc 19\nvset errorAction 1\nhalt\nvst\ndbst\nend",
    /* ... another statement is writing: this one does not commit */
    "new\nop Transaction 0 1 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\ndbset nVdbeWrite 2\n"
    "vset nChange 2\nvset changeCntOn 1\ndbset nStatement 1\ndbset deferFKs 1\nhalt\nvst\ndbst\nend",
    /* ... the special errors: interrupted while reading or writing, out of memory and full with and without a
    ** statement journal, an I/O error */
    "new\nop Transaction 0 0 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\ndbset autoCommit 0\nvset rc 9\n"
    "halt\nvst\ndbst\nend",
    "new\nop Transaction 0 1 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\ndbset autoCommit 0\nvset rc 9\n"
    "savepoint a\nvset nChange 2\nhalt\nvst\ndbst\nend",
    "new\nop Transaction 0 1 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\ndbset autoCommit 0\nvset rc 13\n"
    "vset usesStmtJournal 1\ndbset nStatement 1\nvset iStatement 1\nvset nStmtDefCons 5\nvset nStmtDefImmCons 2\n"
    "vset nChange 2\nvset changeCntOn 1\nhalt\nvst\n"
    "dbst\nend",
    "new\nop Transaction 0 1 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\ndbset autoCommit 0\nvset rc 13\n"
    "vset nChange 2\nvset changeCntOn 1\nhalt\nvst\ndbst\nend",
    "new\nop Transaction 0 1 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\ndbset autoCommit 0\nvset rc 7\n"
    "vset usesStmtJournal 1\nhalt\nvst\ndbst\nend",
    "new\nop Transaction 0 1 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\nvset rc 266\nvset usesStmtJournal 1\n"
    "vset errorAction 3\nvset nChange 5\nvset changeCntOn 1\nhalt\nvst\ndbst\nend",
    "new\nop Transaction 0 1 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\ndbset autoCommit 0\nvset rc 266\n"
    "halt\nvst\ndbst\nend",
    "new\nop Transaction 0 1 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\ndbset autoCommit 0\nvset rc 7\n"
    "halt\nvst\ndbst\nend",
    "new\nop Transaction 0 1 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\ndbset autoCommit 0\noom\nhalt\n"
    "vst\ndbst\nend",
    "new\nop Transaction 0 1 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\ndbset autoCommit 0\nvset rc 13\n"
    "vset usesStmtJournal 1\nvset errorAction 1\nhalt\nvst\ndbst\nend",
    /* ... the changes of a statement whose transaction was rolled back are not counted, even when another
    ** statement is writing and the error only fails this one; an interrupted reader commits nothing */
    "new\nop Transaction 0 1 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\ndbset autoCommit 0\nvset rc 9\n"
    "dbset nVdbeWrite 2\nvset errorAction 3\nvset changeCntOn 1\nvset nChange 4\nhalt\nvst\ndbst\nend",
    "new\nop Transaction 0 0 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\nvset rc 9\nvset errorAction 3\n"
    "vset nChange 5\nvset changeCntOn 1\nhalt\nvst\ndbst\nend",
    /* ... a statement that never ran leaves the error of a connection that has had a message alone */
    "new\nop Halt 0 0 0\nset nMem 1\nready\ndbset errByteOffset 7\ndbst\nreset\ndbst\nend",
    /* ... halting in the middle of a listing releases the row */
    "new\nset explain 1\nop4 String8 0 1 0 0 a string that is long enough to be copied\nop Halt 0 0 0\nset nMem 1\n"
    "ready\nlist1\nlist1\nend",
    "new\nop Transaction 0 1 0\nop Halt 0 0 0\nset nMem 1\nready\nhooks 1\nstart\nvset rc 9\nvset errorAction 3\n"
    "halt\nvst\ndbst\nend",
    /* sqlite3VdbeGetOp */
    "new\nop Integer 1 1 0\nop Halt 0 0 0\ngetop 0\ngetop 1\ngetop 2\nend",
    /* the mask of parameters whose binding forces a new prepare is kept only by SQLITE_PREPARE_SAVESQL */
    "new\nexpmask 5\nsetsql 128 8 select 1\nexpmask 6\nsetsql 0 8 select 2\nend",
    /* the names of the parameters move from the Parse to the statement */
    "new\nset nVar 2\nvlist :abc 1\nvlist :d 2\nop Variable 1 1 0\nop Halt 0 0 0\nset nMem 1\nready\nend",
    /* sqlite3VdbeNextOpcode in its three modes, with and without the sub-programs */
    "new\nsub\nop OpenRead 5 2 0\nexplain 0 1 in the trigger\nop OpenWrite 6 3 0\nop Halt 0 0 0\nendsub\n"
    "op OpenRead 0 2 0\nop OpenWrite 1 3 0\nop OpenWrite 2 3 0\nchp5 16\nop ReopenIdx 3 4 0\n"
    "op4 Explain 7 0 0 0 a plan\nop4prog Program 1 0 2 0\nop Init 4 0 0\nop4prog Program 1 0 3 0\nop Halt 0 0 0\n"
    "nextop 0 0\nnextop 0 1\nnextop 1 0\nnextop 1 1\nnextop 2 0\nnextop 2 1\nend",
    /* no program is made for a connection that has failed an allocation */
    "newfail",
    "new\nlimit 41\nst\nop Noop 0 0 0\nst\nend",
    /* the limit is on the slots, not on the opcodes: 84 slots are allowed by a limit of 84, not by 83 */
    "new\nlimit 84\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop "
    "0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\no"
    "p Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0"
    " 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop"
    " Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 "
    "0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop "
    "Noop 0 0 0\nop Noop 0 0 0\n""op Noop 0 0 0\nst\nop Noop 0 0 0\nst\nend",
    "new\nlimit 83\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop "
    "0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\no"
    "p Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0"
    " 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop"
    " Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 "
    "0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop Noop 0 0 0\nop "
    "Noop 0 0 0\nop Noop 0 0 0\n""op Noop 0 0 0\nst\nop Noop 0 0 0\nst\nend",
    /* EXPLAIN: the listing, with every kind of P4 */
    "new\nset explain 1\nlabel\nop Goto 0 L0 0\nop4 String8 0 1 0 0 text\nop4int Integer 1 2 0 -3\n"
    "op4i64 Int64 0 3 0 12345678901234\nop4real Real 0 4 0 400921fb54442d18\nop4coll CollSeq 0 0 0 NOCASE\n"
    "op4key OpenRead 0 2 0 2 1 0:BINARY 3:NOCASE 0:-\nop4func AggStep 0 1 2 count 1\nfunccall 0 1 3 2 substr 0\n"
    "op4mem String8 0 4 0 s mem text\nop4mem String8 0 5 0 n\nop4tab OpenRead 1 2 0 t1\n"
    "op4arr Permutation 0 0 0 2 1 0\nop Halt 0 0 0\nchp5 3\nresolve L0\nop Transaction 0 1 7\n"
    "op4 Halt 1 2 0 static constraint failed\ngoto 1\nset nMem 5\nset nTab 2\nready\nlist\nend",
    "new\nset explain 1\nready\nlist\nlist\nend",
    "new\nset explain 1\nop Noop 0 0 0\nop Halt 0 0 0\nready\ninterrupt 1\nlist\ninterrupt 0\nlist\nend",
    /* EXPLAIN QUERY PLAN: OP_Explain opcodes are made only then, and only they are listed */
    "new\nexplain 0 1 not coded\nexplainparent\nst\ndump\nend",
    "new\nset explain 2\nexplain 1 1 SCAN t1\nexplainparent\nop Rewind 0 0 0\nexplain 1 2 SEARCH t2 USING INDEX i2 (b=?)\n"
    "explainparent\nexplain 0 3 USE TEMP B-TREE FOR ORDER BY\nexplainparent\nexplainpop\nexplainparent\nst\n"
    "explain 0 4 SCALAR SUBQUERY\nexplainpop\nexplainparent\nexplainpop\nexplainparent\nexplain 0 5 at the top\n"
    "op Halt 0 0 0\ndump\nset nTab 1\nready\nlist\nend",
    /* sub-programs: the op array is taken, labels resolved, and EXPLAIN lists each sub-program once */
    "new\nset explain 1\nset nMaxArg 1\nsub\nlabel\nop Integer 1 1 0\nop IfNot 1 L0 0\nop VUpdate 0 4 1\nresolve L0\n"
    "op Halt 0 0 0\nset nMem 3\nset nTab 1\nst\nendsub\nst\nsub\nop Integer 2 1 0\nop Halt 0 0 0\nendsub\n"
    "op4prog Program 1 0 2 0\nop4prog Program 1 0 3 1\nop4prog Program 1 0 4 0\nop Halt 0 0 0\ndump\n"
    "set nMem 4\nready\nlist\nend",
    "new\nset explain 2\nsub\nexplain 0 1 inside the trigger\nop Halt 0 0 0\nendsub\nexplain 0 2 outside\n"
    "op4prog Program 1 0 2 0\nop Halt 0 0 0\nset nMem 4\nready\nlist\nend",
    /* with SQLITE_TriggerEQP, EXPLAIN QUERY PLAN lists the sub-programs too, each after its OP_Init */
    "new\nset explain 2\ntriggereqp 1\nsub\nset explain 2\nexplain 0 1 inside the trigger\nop Halt 0 0 0\nendsub\n"
    "sub\nset explain 2\nop Integer 1 1 0\nexplain 1 2 second trigger\nexplain 0 3 its child\nop Halt 0 0 0\nendsub\n"
    "explain 0 4 outside\nop4prog Program 1 0 2 1\nop4prog Program 1 0 3 0\nop4prog Program 1 0 4 1\n"
    "op Halt 0 0 0\nset nMem 4\nready\nlist\nlist\nend",
    /* appendP4 with text */
    "new\nop Halt 0 0 0\napp4 static some static text\nop Halt 1 0 0\napp4 dynamic some dynamic text\n"
    "op Halt 2 0 0\napp4 dynamic ~\nop Halt 3 0 0\napp4 static ^\ndump\nready\ndump\nend",
    /* co-routines and schema parsing reach the statement being compiled */
    "new\nset nTempReg 3\nset nRangeReg 5\nendco 4\nst\nparseschema 0 0 tbl_name='t1' AND type!='trigger'\nst\n"
    "parseschema 1 1 ~\nusesbtree 3\nst\ndump\nend",
    "new\nsub\nst\nfunccall 0 1 3 1 abs 0\nst\nendsub\nst\nend",
    /* the last opcode: typeofColumn, changeP5, runOnlyOnce and reusable */
    "new\nop Column 0 1 2\ntypeof 2\nop Column 0 1 3\ntypeof 2\nop Column 0 1 4\nchp5 64\ntypeof 4\n"
    "op Integer 0 4 4\ntypeof 4\ndump\nend",
    "new\nrunonce\nop Halt 0 0 0\ndump\nreusable\ndump\nend",
    "new\nop Halt 0 0 0\nop Integer 1 1 0\nrunonce\ndump\nreusable\ndump\nend",
    "new\nop Halt 0 0 0\nreusable\ndump\nend",
    /* result column names */
    "new\nnumcols 2\ncolnames\ncolname 0 0 static first\ncolname 1 0 transient second\ncolname 0 1 static INT\n"
    "colname 1 3 transient t1\ncolname 1 4 static ~\ncolname 0 4 transient ^\ncolnames\nnumcols 3\ncolnames\n"
    "colname 2 2 static main\ncolnames\nend",
    /* the SQL text and double-quoted strings */
    "new\nsetsql 0 9 select 1; select 2\nusesdq abc\ndblquote abc\ndblquote two words\nusesdq abc\nusesdq ab\n"
    "usesdq two words\nusesdq ABC\nend",
    "new\nsetsql 129 400 select \"a\" from t1\nend",
    /* ---- the interpreter: sqlite3Step over programs of opcodes that need no b-tree ----
    ** (written by oracle/kat/vdbe-cases.py: change the cases there) */
    /* constants: Integer, Int64, Real, Null over a range and with MEM_Cleared, SoftNull; then the halt */
    "new\nop Integer 7 1 0\nop4i64 Int64 0 2 0 -9223372036854775808\nop4real Real 0 3 0 400921fb54442d18\n"
    "op Null 0 4 6\nop Null 1 7 0\nop Integer 5 8 0\nop SoftNull 8 0 0\nop BeginSubrtn 0 9 0\n"
    "op Null 1 10 12\nop Null 0 13 9\nop ResultRow 1 0 0\nop Integer 9 1 0\nop Halt 0 0 0\nset nMem 13\n"
    "ready\nreg 4 s was\\20text\nreg 5 i 3\nreg 8 s soft\nreg 2 s overwritten\nvst\ndbst\nstep\nregs 1 13\n"
    "vst\ndbst\ncounter 4\ncounter 6\nstep\nregs 1 13\nvst\ndbst\ncounter 4\nstep\nregs 1 3\ncounter 4\n"
    "sreset\nvst\ndbst\nend",
    /* String8 becomes String; its P3 and P5 make a blob; Blob with and without P4; Variable */
    "new\nop4 String8 0 1 0 0 hello\nop4 String8 0 2 3 0 as blob\nchp5 5\nop4 String8 0 4 3 0 not blob\n"
    "chp5 6\nop4 String8 0 5 0 static ^\nop4 Blob 3 6 0 3 xyz\nop Blob 4 7 0\nop Blob 0 8 0\n"
    "op Variable 1 9 0\nop Variable 2 10 0\nop Variable 3 11 0\nop Variable 4 12 0\n"
    "op4 String 3 13 0 0 abcdef\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 13\nset nVar 4\nready\n"
    "reg 3 i 5\nbind 1 s bound text\nbind 2 i 9\nbind 4 z 5\nreg 9 s old\ndump\nstep\nregs 1 13\ndump\n"
    "sreset\nstep\nregs 1 13\nsreset\nregs 1 2\nend",
    /* a String8, a Variable and a Concat past the length limit */
    "new\nop4 String8 0 1 0 0 hello\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 2\nready\nlimitlen 4\nstep\n"
    "vst\ndbst\ndump\nsreset\nlimitlen 5\nstep\nregs 1 1\ndump\nend",
    /* a Variable past the length limit */
    "new\nop Variable 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 2\nset nVar 1\nready\n"
    "bind 1 s hello\nlimitlen 4\nstep\nvst\ndbst\nsreset\nlimitlen 5\nstep\nregs 1 1\nend",
    /* a Concat past the length limit, with saved SQL: the code is returned */
    "new\nsetsql 129 8 select 1\nop Concat 1 2 3\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 3\nready\n"
    "reg 1 s abc\nreg 2 s de\nlimitlen 4\nstep\nvst\ndbst\nsreset\ndbst\nreg 1 s abc\nreg 2 s d\nstep\n"
    "regs 1 3\nend",
    /* String8 in a UTF-16 database (encoding 2): the instruction takes the converted text */
    "new\nenc 2\nop4 String8 0 1 0 0 h\\c3\\a9llo\nop4 String8 0 2 0 static w\nop Concat 2 1 3\n"
    "op Concat 4 3 3\nop4 String8 0 5 0 0 ^\nop4 Blob 2 6 0 2 xy\nop ResultRow 1 0 0\nop Halt 0 0 0\n"
    "set nMem 6\nready\nreg 4 i 12\ndump\nstep\nregs 1 6\ndump\nsreset\nreg 4 i 12\nstep\nregs 1 6\nsreset\n"
    "end",
    /* String8 in a UTF-16 database (encoding 3): the instruction takes the converted text */
    "new\nenc 3\nop4 String8 0 1 0 0 h\\c3\\a9llo\nop4 String8 0 2 0 static w\nop Concat 2 1 3\n"
    "op Concat 4 3 3\nop4 String8 0 5 0 0 ^\nop4 Blob 2 6 0 2 xy\nop ResultRow 1 0 0\nop Halt 0 0 0\n"
    "set nMem 6\nready\nreg 4 i 12\ndump\nstep\nregs 1 6\ndump\nsreset\nreg 4 i 12\nstep\nregs 1 6\nsreset\n"
    "end",
    /* a String8 too long for the limit once it is UTF-16 */
    "new\nenc 2\nop4 String8 0 1 0 0 abc\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 2\nready\nlimitlen 5\n"
    "step\nvst\ndump\nsreset\nend",
    /* a String8 too long for the limit before it is converted to UTF-16 */
    "new\nenc 2\nop4 String8 0 1 0 0 abc\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 2\nready\nlimitlen 2\n"
    "step\nvst\ndump\nsreset\nend",
    /* a String8 whose conversion to UTF-16 cannot be allocated */
    "new\nenc 2\nop4 String8 0 1 0 0 abcdefgh\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 2\nready\n"
    "heaplimit 1\nstep\nheaplimit 0\nvst\ndbst\ncounter 4\ndump\nsreset\ndbst\nstep\nregs 1 1\ndump\n"
    "counter 4\nend",
    /* Move, Copy, SCopy and IntCopy: what is copied, what is shared and what is left behind */
    "new\nop SCopy 1 3 0\nop Move 3 4 1\nop Copy 1 5 0\nop Copy 1 6 2\nop Move 6 10 3\nop SCopy 2 13 0\n"
    "op IntCopy 2 14 0\nop Copy 15 16 1\nchp5 2\nop Copy 15 18 0\nop SCopy 20 21 0\nop Copy 21 22 0\n"
    "op ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 22\nready\nreg 1 s some text\nreg 2 i 42\nreg 7 x \\00\\01\n"
    "reg 8 n\nreg 14 s was text\nreg 15 s sub\nregsub 15 74\nreg 17 r 3ff8000000000000\nreg 20 z 4\nstep\n"
    "regs 1 22\nend",
    /* Concat: text, numbers made text, NULL, blobs, zero blobs, and in place */
    "new\nop Concat 1 2 10\nop Concat 3 1 11\nop Concat 1 4 12\nop Concat 5 1 13\nop Concat 1 6 14\n"
    "op Concat 6 6 15\nop Concat 7 1 16\nop Concat 1 8 8\nop Concat 9 9 17\nop Concat 3 4 18\n"
    "op Concat 1 19 19\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 19\nready\nreg 1 s abc\nreg 2 s de\n"
    "reg 3 i -7\nreg 4 r 4004000000000000\nreg 5 n\nreg 6 x \\00\\ff\nreg 7 z 3\nreg 8 s in place\n"
    "reg 9 s ^\nreg 19 i 5\nstep\nregs 1 19\nend",
    /* arithmetic: integers, overflow into reals, division by zero, text and blobs as numbers, NULL and NaN */
    "new\nop Add 1 2 20\nop Subtract 1 2 21\nop Multiply 1 2 22\nop Divide 2 1 23\nop Remainder 2 1 24\n"
    "op Add 3 1 25\nop Subtract 1 4 26\nop Multiply 3 3 27\nop Divide 5 4 28\nop Remainder 5 4 29\n"
    "op Divide 6 1 30\nop Remainder 6 1 31\nop Add 7 8 32\nop Add 7 1 33\nop Add 9 1 34\nop Add 1 9 35\n"
    "op Add 10 1 36\nop Divide 10 1 37\nop Remainder 10 1 38\nop Add 11 1 39\nop Subtract 12 12 40\n"
    "op Divide 13 1 41\nop Remainder 13 10 42\nop Remainder 5 10 43\nop Multiply 10 10 44\nop Add 6 14 45\n"
    "op Add 6 15 46\nop Add 6 16 47\nop Add 6 17 48\nop Add 6 18 49\nop Subtract 3 4 50\nop Multiply 4 5 51\n"
    "op Remainder 2 19 52\nop Divide 2 19 53\nop Subtract 10 7 54\nop Multiply 8 8 55\nop Divide 8 7 56\n"
    "op Remainder 8 1 57\nop Add 5 4 58\nop Add 3 5 59\nop Subtract 5 3 60\nop Subtract 4 6 61\n"
    "op Multiply 2 4 62\nop Multiply 6 3 63\nop Remainder 6 10 64\nop Divide 12 1 65\nop Multiply 12 6 66\n"
    "op Add 9 9 67\nop Remainder 1 11 68\nop Divide 1 11 69\nop Divide 5 1 70\nop Divide 2 4 71\n"
    "op Remainder 5 1 72\nop Remainder 2 4 73\nop Divide 5 5 74\nop Remainder 4 4 75\nop Add 1 1 1\n"
    "op ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 76\nready\nreg 1 i 7\nreg 2 i 3\n"
    "reg 3 i 9223372036854775807\nreg 4 i -9223372036854775808\nreg 5 i -1\nreg 6 i 0\nreg 7 s 12\n"
    "reg 8 s 3.5\nreg 9 n\nreg 10 r 4004000000000000\nreg 11 s abc\nreg 12 r 7ff0000000000000\n"
    "reg 13 r 0000000000000000\nreg 14 s 9223372036854775808\nreg 15 b 42\nreg 16 z 3\nreg 17 s 1e3\n"
    "reg 18 s \\2012\\20\nreg 19 i -7\nstep\nregs 1 76\nend",
    /* BitAnd, BitOr, ShiftLeft and ShiftRight: every shift distance and sign */
    "new\nop BitAnd 1 2 20\nop BitOr 1 2 21\nop BitAnd 3 1 22\nop BitOr 3 1 23\nop BitAnd 4 1 24\n"
    "op BitOr 1 4 25\nop ShiftLeft 4 1 26\nop ShiftRight 1 4 27\nop BitAnd 16 17 28\nop BitOr 16 17 29\n"
    "op ShiftLeft 5 1 30\nop ShiftRight 5 1 31\nop ShiftLeft 5 3 32\nop ShiftRight 5 3 33\n"
    "op ShiftLeft 5 15 34\nop ShiftRight 5 15 35\nop ShiftLeft 5 14 36\nop ShiftRight 5 14 37\n"
    "op ShiftLeft 6 1 38\nop ShiftRight 6 1 39\nop ShiftLeft 6 3 40\nop ShiftRight 6 3 41\n"
    "op ShiftLeft 6 15 42\nop ShiftRight 6 15 43\nop ShiftLeft 6 14 44\nop ShiftRight 6 14 45\n"
    "op ShiftLeft 7 1 46\nop ShiftRight 7 1 47\nop ShiftLeft 7 3 48\nop ShiftRight 7 3 49\n"
    "op ShiftLeft 7 15 50\nop ShiftRight 7 15 51\nop ShiftLeft 7 14 52\nop ShiftRight 7 14 53\n"
    "op ShiftLeft 8 1 54\nop ShiftRight 8 1 55\nop ShiftLeft 8 3 56\nop ShiftRight 8 3 57\n"
    "op ShiftLeft 8 15 58\nop ShiftRight 8 15 59\nop ShiftLeft 8 14 60\nop ShiftRight 8 14 61\n"
    "op ShiftLeft 9 1 62\nop ShiftRight 9 1 63\nop ShiftLeft 9 3 64\nop ShiftRight 9 3 65\n"
    "op ShiftLeft 9 15 66\nop ShiftRight 9 15 67\nop ShiftLeft 9 14 68\nop ShiftRight 9 14 69\n"
    "op ShiftLeft 10 1 70\nop ShiftRight 10 1 71\nop ShiftLeft 10 3 72\nop ShiftRight 10 3 73\n"
    "op ShiftLeft 10 15 74\nop ShiftRight 10 15 75\nop ShiftLeft 10 14 76\nop ShiftRight 10 14 77\n"
    "op ShiftLeft 11 1 78\nop ShiftRight 11 1 79\nop ShiftLeft 11 3 80\nop ShiftRight 11 3 81\n"
    "op ShiftLeft 11 15 82\nop ShiftRight 11 15 83\nop ShiftLeft 11 14 84\nop ShiftRight 11 14 85\n"
    "op ShiftLeft 12 1 86\nop ShiftRight 12 1 87\nop ShiftLeft 12 3 88\nop ShiftRight 12 3 89\n"
    "op ShiftLeft 12 15 90\nop ShiftRight 12 15 91\nop ShiftLeft 12 14 92\nop ShiftRight 12 14 93\n"
    "op ShiftLeft 13 1 94\nop ShiftRight 13 1 95\nop ShiftLeft 13 3 96\nop ShiftRight 13 3 97\n"
    "op ShiftLeft 13 15 98\nop ShiftRight 13 15 99\nop ShiftLeft 13 14 100\nop ShiftRight 13 14 101\n"
    "op ShiftLeft 14 1 102\nop ShiftRight 14 1 103\nop ShiftLeft 14 3 104\nop ShiftRight 14 3 105\n"
    "op ShiftLeft 14 15 106\nop ShiftRight 14 15 107\nop ShiftLeft 14 14 108\nop ShiftRight 14 14 109\n"
    "op ShiftLeft 15 1 110\nop ShiftRight 15 1 111\nop ShiftLeft 15 3 112\nop ShiftRight 15 3 113\n"
    "op ShiftLeft 15 15 114\nop ShiftRight 15 15 115\nop ShiftLeft 15 14 116\nop ShiftRight 15 14 117\n"
    "op ShiftLeft 18 1 118\nop ShiftRight 18 1 119\nop ShiftLeft 18 3 120\nop ShiftRight 18 3 121\n"
    "op ShiftLeft 18 15 122\nop ShiftRight 18 15 123\nop ShiftLeft 18 14 124\nop ShiftRight 18 14 125\n"
    "op ShiftLeft 19 1 126\nop ShiftRight 19 1 127\nop ShiftLeft 19 3 128\nop ShiftRight 19 3 129\n"
    "op ShiftLeft 19 15 130\nop ShiftRight 19 15 131\nop ShiftLeft 19 14 132\nop ShiftRight 19 14 133\n"
    "op ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 134\nready\nreg 1 i 12\nreg 2 i 10\nreg 3 i -8\nreg 4 n\n"
    "reg 5 i 0\nreg 6 i 1\nreg 7 i 63\nreg 8 i 64\nreg 9 i 65\nreg 10 i -1\nreg 11 i -63\nreg 12 i -64\n"
    "reg 13 i -65\nreg 14 i -9223372036854775808\nreg 15 i 9223372036854775807\nreg 16 s 6\n"
    "reg 17 r 4004000000000000\nreg 18 i 4\nreg 19 i -4\nstep\nregs 20 114\nend",
    /* AddImm, RealAffinity, CollSeq, MustBeInt that passes or jumps, and the opcodes that do nothing */
    "new\nop AddImm 1 5 0\nop AddImm 2 -3 0\nop AddImm 3 1 0\nop AddImm 4 0 0\nop AddImm 5 2 0\n"
    "op RealAffinity 6 0 0\nop RealAffinity 7 0 0\nop RealAffinity 8 0 0\nop CollSeq 9 0 0\n"
    "op CollSeq 0 0 0\nop MustBeInt 10 14 0\nop MustBeInt 11 14 0\nop Integer 1 20 0\nop MustBeInt 12 16 0\n"
    "op Integer 1 21 0\nop MustBeInt 13 18 0\nop Integer 1 22 0\nop MustBeInt 14 20 0\nop Integer 1 23 0\n"
    "op Noop 0 0 0\nop Explain 0 0 0\nop Abortable 0 0 0\nop ReleaseReg 1 3 0\nop MustBeInt 15 26 0\n"
    "op Integer 1 24 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 24\nready\nreg 1 i 7\nreg 2 s 10\n"
    "reg 3 i 9223372036854775807\nreg 4 r 400c000000000000\nreg 5 n\nreg 6 i 4\nreg 7 s 4\n"
    "reg 8 r 3ff8000000000000\nreg 9 s x\nreg 10 i 3\nreg 11 s 12\nreg 12 s 1.5\nreg 13 r 4008000000000000\n"
    "reg 14 n\nreg 15 s 7\\20\nstep\nregs 1 24\nend",
    /* MustBeInt without a jump address fails with a mismatch (s) */
    "new\nop Integer 3 2 0\nop MustBeInt 1 0 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 2\nready\n"
    "reg 1 s 1.5\nstep\nvst\ndbst\nregs 1 2\nsreset\ndbst\nend",
    /* MustBeInt without a jump address fails with a mismatch (n) */
    "new\nop Integer 3 2 0\nop MustBeInt 1 0 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 2\nready\n"
    "reg 1 n\nstep\nvst\ndbst\nregs 1 2\nsreset\ndbst\nend",
    /* MustBeInt without a jump address fails with a mismatch (x) */
    "new\nop Integer 3 2 0\nop MustBeInt 1 0 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 2\nready\n"
    "reg 1 x \\01\nstep\nvst\ndbst\nregs 1 2\nsreset\ndbst\nend",
    /* Cast to BLOB, TEXT, NUMERIC, INTEGER and REAL */
    "new\nop Cast 1 65 0\nop Cast 2 65 0\nop Cast 3 65 0\nop Cast 4 65 0\nop Cast 5 65 0\nop Cast 6 65 0\n"
    "op Cast 7 65 0\nop Cast 8 65 0\nop Cast 9 65 0\nop Cast 10 66 0\nop Cast 11 66 0\nop Cast 12 66 0\n"
    "op Cast 13 66 0\nop Cast 14 66 0\nop Cast 15 66 0\nop Cast 16 66 0\nop Cast 17 66 0\nop Cast 18 66 0\n"
    "op Cast 19 67 0\nop Cast 20 67 0\nop Cast 21 67 0\nop Cast 22 67 0\nop Cast 23 67 0\nop Cast 24 67 0\n"
    "op Cast 25 67 0\nop Cast 26 67 0\nop Cast 27 67 0\nop Cast 28 68 0\nop Cast 29 68 0\nop Cast 30 68 0\n"
    "op Cast 31 68 0\nop Cast 32 68 0\nop Cast 33 68 0\nop Cast 34 68 0\nop Cast 35 68 0\nop Cast 36 68 0\n"
    "op Cast 37 69 0\nop Cast 38 69 0\nop Cast 39 69 0\nop Cast 40 69 0\nop Cast 41 69 0\nop Cast 42 69 0\n"
    "op Cast 43 69 0\nop Cast 44 69 0\nop Cast 45 69 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 46\n"
    "ready\nreg 1 s 12abc\nreg 2 s 3.0\nreg 3 i -5\nreg 4 r 4004000000000000\nreg 5 x \\31\\32\nreg 6 n\n"
    "reg 7 z 2\nreg 8 s 9223372036854775808\nreg 9 s ^\nreg 10 s 12abc\nreg 11 s 3.0\nreg 12 i -5\n"
    "reg 13 r 4004000000000000\nreg 14 x \\31\\32\nreg 15 n\nreg 16 z 2\nreg 17 s 9223372036854775808\n"
    "reg 18 s ^\nreg 19 s 12abc\nreg 20 s 3.0\nreg 21 i -5\nreg 22 r 4004000000000000\nreg 23 x \\31\\32\n"
    "reg 24 n\nreg 25 z 2\nreg 26 s 9223372036854775808\nreg 27 s ^\nreg 28 s 12abc\nreg 29 s 3.0\n"
    "reg 30 i -5\nreg 31 r 4004000000000000\nreg 32 x \\31\\32\nreg 33 n\nreg 34 z 2\n"
    "reg 35 s 9223372036854775808\nreg 36 s ^\nreg 37 s 12abc\nreg 38 s 3.0\nreg 39 i -5\n"
    "reg 40 r 4004000000000000\nreg 41 x \\31\\32\nreg 42 n\nreg 43 z 2\nreg 44 s 9223372036854775808\n"
    "reg 45 s ^\nstep\nregs 1 45\nend",
    /* Cast to TEXT in a UTF-16 database */
    "new\nenc 2\nop Cast 1 66 0\nop Cast 2 66 0\nop Cast 3 65 0\nop ResultRow 1 0 0\nop Halt 0 0 0\n"
    "set nMem 3\nready\nreg 1 i 12\nreg 2 x \\41\\00\\42\nreg 3 s ab\nstep\nregs 1 3\nend",
    /* comparisons of integers: the six operators over less, equal and greater */
    "new\nop Null 1 5 0\nop Eq 1 4 2\nop Integer 1 18 0\nop ElseEq 0 6 0\nop Integer 1 19 0\nop Ne 1 8 2\n"
    "op Integer 1 20 0\nop ElseEq 0 10 0\nop Integer 1 21 0\nop Lt 1 12 2\nop Integer 1 22 0\n"
    "op ElseEq 0 14 0\nop Integer 1 23 0\nop Le 1 16 2\nop Integer 1 24 0\nop ElseEq 0 18 0\n"
    "op Integer 1 25 0\nop Gt 1 20 2\nop Integer 1 26 0\nop ElseEq 0 22 0\nop Integer 1 27 0\nop Ge 1 24 2\n"
    "op Integer 1 28 0\nop ElseEq 0 26 0\nop Integer 1 29 0\nop Eq 2 28 1\nop Integer 1 30 0\n"
    "op ElseEq 0 30 0\nop Integer 1 31 0\nop Ne 2 32 1\nop Integer 1 32 0\nop ElseEq 0 34 0\n"
    "op Integer 1 33 0\nop Lt 2 36 1\nop Integer 1 34 0\nop ElseEq 0 38 0\nop Integer 1 35 0\nop Le 2 40 1\n"
    "op Integer 1 36 0\nop ElseEq 0 42 0\nop Integer 1 37 0\nop Gt 2 44 1\nop Integer 1 38 0\n"
    "op ElseEq 0 46 0\nop Integer 1 39 0\nop Ge 2 48 1\nop Integer 1 40 0\nop ElseEq 0 50 0\n"
    "op Integer 1 41 0\nop Eq 1 52 3\nop Integer 1 42 0\nop ElseEq 0 54 0\nop Integer 1 43 0\nop Ne 1 56 3\n"
    "op Integer 1 44 0\nop ElseEq 0 58 0\nop Integer 1 45 0\nop Lt 1 60 3\nop Integer 1 46 0\n"
    "op ElseEq 0 62 0\nop Integer 1 47 0\nop Le 1 64 3\nop Integer 1 48 0\nop ElseEq 0 66 0\n"
    "op Integer 1 49 0\nop Gt 1 68 3\nop Integer 1 50 0\nop ElseEq 0 70 0\nop Integer 1 51 0\nop Ge 1 72 3\n"
    "op Integer 1 52 0\nop ElseEq 0 74 0\nop Integer 1 53 0\nop Eq 1 76 1\nop Integer 1 54 0\n"
    "op ElseEq 0 78 0\nop Integer 1 55 0\nop Ne 1 80 1\nop Integer 1 56 0\nop ElseEq 0 82 0\n"
    "op Integer 1 57 0\nop Lt 1 84 1\nop Integer 1 58 0\nop ElseEq 0 86 0\nop Integer 1 59 0\nop Le 1 88 1\n"
    "op Integer 1 60 0\nop ElseEq 0 90 0\nop Integer 1 61 0\nop Gt 1 92 1\nop Integer 1 62 0\n"
    "op ElseEq 0 94 0\nop Integer 1 63 0\nop Ge 1 96 1\nop Integer 1 64 0\nop ElseEq 0 98 0\n"
    "op Integer 1 65 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 65\nready\nreg 1 i 5\nreg 2 i 7\n"
    "reg 3 i 5\nreg 4 n\nreg 6 s 5\nreg 7 s abc\nreg 8 s ABC\nreg 9 r 4014000000000000\n"
    "reg 10 r 4016000000000000\nreg 11 b abc\nreg 12 s 5.0\nreg 13 s abd\nreg 14 s \\207\n"
    "reg 15 i 9007199254740993\nreg 16 r 4340000000000000\nreg 17 s 7x\nstep\nregs 1 65\nend",
    /* comparisons with NULL: SQLITE_NULLEQ, a NULL that is MEM_Cleared, SQLITE_JUMPIFNULL */
    "new\nop Null 1 5 0\nop Eq 4 4 1\nchp5 128\nop Integer 1 18 0\nop ElseEq 0 6 0\nop Integer 1 19 0\n"
    "op Ne 4 8 1\nchp5 128\nop Integer 1 20 0\nop ElseEq 0 10 0\nop Integer 1 21 0\nop Eq 1 12 4\nchp5 128\n"
    "op Integer 1 22 0\nop ElseEq 0 14 0\nop Integer 1 23 0\nop Ne 1 16 4\nchp5 128\nop Integer 1 24 0\n"
    "op ElseEq 0 18 0\nop Integer 1 25 0\nop Eq 4 20 4\nchp5 128\nop Integer 1 26 0\nop ElseEq 0 22 0\n"
    "op Integer 1 27 0\nop Ne 4 24 4\nchp5 128\nop Integer 1 28 0\nop ElseEq 0 26 0\nop Integer 1 29 0\n"
    "op Eq 5 28 4\nchp5 128\nop Integer 1 30 0\nop ElseEq 0 30 0\nop Integer 1 31 0\nop Ne 5 32 4\nchp5 128\n"
    "op Integer 1 32 0\nop ElseEq 0 34 0\nop Integer 1 33 0\nop Eq 4 36 5\nchp5 128\nop Integer 1 34 0\n"
    "op ElseEq 0 38 0\nop Integer 1 35 0\nop Ne 4 40 5\nchp5 128\nop Integer 1 36 0\nop ElseEq 0 42 0\n"
    "op Integer 1 37 0\nop Eq 5 44 5\nchp5 128\nop Integer 1 38 0\nop ElseEq 0 46 0\nop Integer 1 39 0\n"
    "op Ne 5 48 5\nchp5 128\nop Integer 1 40 0\nop ElseEq 0 50 0\nop Integer 1 41 0\nop Lt 4 52 1\nchp5 16\n"
    "op Integer 1 42 0\nop ElseEq 0 54 0\nop Integer 1 43 0\nop Lt 4 56 1\nop Integer 1 44 0\n"
    "op ElseEq 0 58 0\nop Integer 1 45 0\nop Eq 4 60 1\nop Integer 1 46 0\nop ElseEq 0 62 0\n"
    "op Integer 1 47 0\nop Ne 4 64 1\nchp5 16\nop Integer 1 48 0\nop ElseEq 0 66 0\nop Integer 1 49 0\n"
    "op Ge 4 68 1\nchp5 83\nop Integer 1 50 0\nop ElseEq 0 70 0\nop Integer 1 51 0\nop Gt 4 72 1\nchp5 67\n"
    "op Integer 1 52 0\nop ElseEq 0 74 0\nop Integer 1 53 0\nop Lt 1 76 4\nchp5 16\nop Integer 1 54 0\n"
    "op ElseEq 0 78 0\nop Integer 1 55 0\nop Lt 1 80 4\nop Integer 1 56 0\nop ElseEq 0 82 0\n"
    "op Integer 1 57 0\nop Eq 1 84 4\nop Integer 1 58 0\nop ElseEq 0 86 0\nop Integer 1 59 0\nop Ne 1 88 4\n"
    "chp5 16\nop Integer 1 60 0\nop ElseEq 0 90 0\nop Integer 1 61 0\nop Ge 1 92 4\nchp5 83\n"
    "op Integer 1 62 0\nop ElseEq 0 94 0\nop Integer 1 63 0\nop Gt 1 96 4\nchp5 67\nop Integer 1 64 0\n"
    "op ElseEq 0 98 0\nop Integer 1 65 0\nop Lt 4 100 4\nchp5 16\nop Integer 1 66 0\nop ElseEq 0 102 0\n"
    "op Integer 1 67 0\nop Lt 4 104 4\nop Integer 1 68 0\nop ElseEq 0 106 0\nop Integer 1 69 0\n"
    "op Eq 4 108 4\nop Integer 1 70 0\nop ElseEq 0 110 0\nop Integer 1 71 0\nop Ne 4 112 4\nchp5 16\n"
    "op Integer 1 72 0\nop ElseEq 0 114 0\nop Integer 1 73 0\nop Ge 4 116 4\nchp5 83\nop Integer 1 74 0\n"
    "op ElseEq 0 118 0\nop Integer 1 75 0\nop Gt 4 120 4\nchp5 67\nop Integer 1 76 0\nop ElseEq 0 122 0\n"
    "op Integer 1 77 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 77\nready\nreg 1 i 5\nreg 2 i 7\n"
    "reg 3 i 5\nreg 4 n\nreg 6 s 5\nreg 7 s abc\nreg 8 s ABC\nreg 9 r 4014000000000000\n"
    "reg 10 r 4016000000000000\nreg 11 b abc\nreg 12 s 5.0\nreg 13 s abd\nreg 14 s \\207\n"
    "reg 15 i 9007199254740993\nreg 16 r 4340000000000000\nreg 17 s 7x\nstep\nregs 1 77\nend",
    /* comparisons with numeric affinity: text that is a number is compared as one */
    "new\nop Null 1 5 0\nop Eq 6 4 2\nchp5 67\nop Integer 1 18 0\nop ElseEq 0 6 0\nop Integer 1 19 0\n"
    "op Lt 6 8 2\nchp5 67\nop Integer 1 20 0\nop ElseEq 0 10 0\nop Integer 1 21 0\nop Eq 2 12 6\nchp5 67\n"
    "op Integer 1 22 0\nop ElseEq 0 14 0\nop Integer 1 23 0\nop Lt 2 16 6\nchp5 67\nop Integer 1 24 0\n"
    "op ElseEq 0 18 0\nop Integer 1 25 0\nop Eq 6 20 1\nchp5 67\nop Integer 1 26 0\nop ElseEq 0 22 0\n"
    "op Integer 1 27 0\nop Lt 6 24 1\nchp5 67\nop Integer 1 28 0\nop ElseEq 0 26 0\nop Integer 1 29 0\n"
    "op Eq 1 28 6\nchp5 67\nop Integer 1 30 0\nop ElseEq 0 30 0\nop Integer 1 31 0\nop Lt 1 32 6\nchp5 67\n"
    "op Integer 1 32 0\nop ElseEq 0 34 0\nop Integer 1 33 0\nop Eq 6 36 9\nchp5 67\nop Integer 1 34 0\n"
    "op ElseEq 0 38 0\nop Integer 1 35 0\nop Lt 6 40 9\nchp5 67\nop Integer 1 36 0\nop ElseEq 0 42 0\n"
    "op Integer 1 37 0\nop Eq 12 44 1\nchp5 67\nop Integer 1 38 0\nop ElseEq 0 46 0\nop Integer 1 39 0\n"
    "op Lt 12 48 1\nchp5 67\nop Integer 1 40 0\nop ElseEq 0 50 0\nop Integer 1 41 0\nop Eq 7 52 1\nchp5 67\n"
    "op Integer 1 42 0\nop ElseEq 0 54 0\nop Integer 1 43 0\nop Lt 7 56 1\nchp5 67\nop Integer 1 44 0\n"
    "op ElseEq 0 58 0\nop Integer 1 45 0\nop Eq 1 60 7\nchp5 67\nop Integer 1 46 0\nop ElseEq 0 62 0\n"
    "op Integer 1 47 0\nop Lt 1 64 7\nchp5 67\nop Integer 1 48 0\nop ElseEq 0 66 0\nop Integer 1 49 0\n"
    "op Eq 14 68 2\nchp5 67\nop Integer 1 50 0\nop ElseEq 0 70 0\nop Integer 1 51 0\nop Lt 14 72 2\nchp5 67\n"
    "op Integer 1 52 0\nop ElseEq 0 74 0\nop Integer 1 53 0\nop Eq 17 76 2\nchp5 67\nop Integer 1 54 0\n"
    "op ElseEq 0 78 0\nop Integer 1 55 0\nop Lt 17 80 2\nchp5 67\nop Integer 1 56 0\nop ElseEq 0 82 0\n"
    "op Integer 1 57 0\nop Eq 6 84 12\nchp5 67\nop Integer 1 58 0\nop ElseEq 0 86 0\nop Integer 1 59 0\n"
    "op Lt 6 88 12\nchp5 67\nop Integer 1 60 0\nop ElseEq 0 90 0\nop Integer 1 61 0\nop ResultRow 1 0 0\n"
    "op Halt 0 0 0\nset nMem 61\nready\nreg 1 i 5\nreg 2 i 7\nreg 3 i 5\nreg 4 n\nreg 6 s 5\nreg 7 s abc\n"
    "reg 8 s ABC\nreg 9 r 4014000000000000\nreg 10 r 4016000000000000\nreg 11 b abc\nreg 12 s 5.0\n"
    "reg 13 s abd\nreg 14 s \\207\nreg 15 i 9007199254740993\nreg 16 r 4340000000000000\nreg 17 s 7x\nstep\n"
    "regs 1 61\nend",
    /* comparisons with numeric affinity, greater; integer and real affinity */
    "new\nop Null 1 5 0\nop Gt 6 4 2\nchp5 67\nop Integer 1 18 0\nop ElseEq 0 6 0\nop Integer 1 19 0\n"
    "op Gt 2 8 6\nchp5 67\nop Integer 1 20 0\nop ElseEq 0 10 0\nop Integer 1 21 0\nop Gt 6 12 1\nchp5 67\n"
    "op Integer 1 22 0\nop ElseEq 0 14 0\nop Integer 1 23 0\nop Gt 1 16 6\nchp5 67\nop Integer 1 24 0\n"
    "op ElseEq 0 18 0\nop Integer 1 25 0\nop Gt 6 20 9\nchp5 67\nop Integer 1 26 0\nop ElseEq 0 22 0\n"
    "op Integer 1 27 0\nop Gt 12 24 1\nchp5 67\nop Integer 1 28 0\nop ElseEq 0 26 0\nop Integer 1 29 0\n"
    "op Gt 7 28 1\nchp5 67\nop Integer 1 30 0\nop ElseEq 0 30 0\nop Integer 1 31 0\nop Gt 1 32 7\nchp5 67\n"
    "op Integer 1 32 0\nop ElseEq 0 34 0\nop Integer 1 33 0\nop Eq 6 36 1\nchp5 68\nop Integer 1 34 0\n"
    "op ElseEq 0 38 0\nop Integer 1 35 0\nop Lt 6 40 1\nchp5 68\nop Integer 1 36 0\nop ElseEq 0 42 0\n"
    "op Integer 1 37 0\nop Eq 6 44 1\nchp5 69\nop Integer 1 38 0\nop ElseEq 0 46 0\nop Integer 1 39 0\n"
    "op Lt 6 48 1\nchp5 69\nop Integer 1 40 0\nop ElseEq 0 50 0\nop Integer 1 41 0\nop Eq 12 52 9\nchp5 68\n"
    "op Integer 1 42 0\nop ElseEq 0 54 0\nop Integer 1 43 0\nop Lt 12 56 9\nchp5 68\nop Integer 1 44 0\n"
    "op ElseEq 0 58 0\nop Integer 1 45 0\nop Eq 12 60 9\nchp5 69\nop Integer 1 46 0\nop ElseEq 0 62 0\n"
    "op Integer 1 47 0\nop Lt 12 64 9\nchp5 69\nop Integer 1 48 0\nop ElseEq 0 66 0\nop Integer 1 49 0\n"
    "op Eq 1 68 12\nchp5 68\nop Integer 1 50 0\nop ElseEq 0 70 0\nop Integer 1 51 0\nop Lt 1 72 12\nchp5 68\n"
    "op Integer 1 52 0\nop ElseEq 0 74 0\nop Integer 1 53 0\nop Eq 1 76 12\nchp5 69\nop Integer 1 54 0\n"
    "op ElseEq 0 78 0\nop Integer 1 55 0\nop Lt 1 80 12\nchp5 69\nop Integer 1 56 0\nop ElseEq 0 82 0\n"
    "op Integer 1 57 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 57\nready\nreg 1 i 5\nreg 2 i 7\n"
    "reg 3 i 5\nreg 4 n\nreg 6 s 5\nreg 7 s abc\nreg 8 s ABC\nreg 9 r 4014000000000000\n"
    "reg 10 r 4016000000000000\nreg 11 b abc\nreg 12 s 5.0\nreg 13 s abd\nreg 14 s \\207\n"
    "reg 15 i 9007199254740993\nreg 16 r 4340000000000000\nreg 17 s 7x\nstep\nregs 1 57\nend",
    /* comparisons with text affinity: numbers are compared as text */
    "new\nop Null 1 5 0\nop Eq 6 4 1\nchp5 66\nop Integer 1 18 0\nop ElseEq 0 6 0\nop Integer 1 19 0\n"
    "op Lt 6 8 1\nchp5 66\nop Integer 1 20 0\nop ElseEq 0 10 0\nop Integer 1 21 0\nop Gt 6 12 1\nchp5 66\n"
    "op Integer 1 22 0\nop ElseEq 0 14 0\nop Integer 1 23 0\nop Eq 1 16 6\nchp5 66\nop Integer 1 24 0\n"
    "op ElseEq 0 18 0\nop Integer 1 25 0\nop Lt 1 20 6\nchp5 66\nop Integer 1 26 0\nop ElseEq 0 22 0\n"
    "op Integer 1 27 0\nop Gt 1 24 6\nchp5 66\nop Integer 1 28 0\nop ElseEq 0 26 0\nop Integer 1 29 0\n"
    "op Eq 6 28 7\nchp5 66\nop Integer 1 30 0\nop ElseEq 0 30 0\nop Integer 1 31 0\nop Lt 6 32 7\nchp5 66\n"
    "op Integer 1 32 0\nop ElseEq 0 34 0\nop Integer 1 33 0\nop Gt 6 36 7\nchp5 66\nop Integer 1 34 0\n"
    "op ElseEq 0 38 0\nop Integer 1 35 0\nop Eq 9 40 12\nchp5 66\nop Integer 1 36 0\nop ElseEq 0 42 0\n"
    "op Integer 1 37 0\nop Lt 9 44 12\nchp5 66\nop Integer 1 38 0\nop ElseEq 0 46 0\nop Integer 1 39 0\n"
    "op Gt 9 48 12\nchp5 66\nop Integer 1 40 0\nop ElseEq 0 50 0\nop Integer 1 41 0\nop Eq 12 52 9\nchp5 66\n"
    "op Integer 1 42 0\nop ElseEq 0 54 0\nop Integer 1 43 0\nop Lt 12 56 9\nchp5 66\nop Integer 1 44 0\n"
    "op ElseEq 0 58 0\nop Integer 1 45 0\nop Gt 12 60 9\nchp5 66\nop Integer 1 46 0\nop ElseEq 0 62 0\n"
    "op Integer 1 47 0\nop Eq 7 64 2\nchp5 66\nop Integer 1 48 0\nop ElseEq 0 66 0\nop Integer 1 49 0\n"
    "op Lt 7 68 2\nchp5 66\nop Integer 1 50 0\nop ElseEq 0 70 0\nop Integer 1 51 0\nop Gt 7 72 2\nchp5 66\n"
    "op Integer 1 52 0\nop ElseEq 0 74 0\nop Integer 1 53 0\nop Eq 10 76 6\nchp5 66\nop Integer 1 54 0\n"
    "op ElseEq 0 78 0\nop Integer 1 55 0\nop Lt 10 80 6\nchp5 66\nop Integer 1 56 0\nop ElseEq 0 82 0\n"
    "op Integer 1 57 0\nop Gt 10 84 6\nchp5 66\nop Integer 1 58 0\nop ElseEq 0 86 0\nop Integer 1 59 0\n"
    "op Eq 1 88 2\nchp5 66\nop Integer 1 60 0\nop ElseEq 0 90 0\nop Integer 1 61 0\nop Lt 1 92 2\nchp5 66\n"
    "op Integer 1 62 0\nop ElseEq 0 94 0\nop Integer 1 63 0\nop Gt 1 96 2\nchp5 66\nop Integer 1 64 0\n"
    "op ElseEq 0 98 0\nop Integer 1 65 0\nop Eq 11 100 1\nchp5 66\nop Integer 1 66 0\nop ElseEq 0 102 0\n"
    "op Integer 1 67 0\nop Lt 11 104 1\nchp5 66\nop Integer 1 68 0\nop ElseEq 0 106 0\nop Integer 1 69 0\n"
    "op Gt 11 108 1\nchp5 66\nop Integer 1 70 0\nop ElseEq 0 110 0\nop Integer 1 71 0\nop Eq 1 112 11\n"
    "chp5 66\nop Integer 1 72 0\nop ElseEq 0 114 0\nop Integer 1 73 0\nop Lt 1 116 11\nchp5 66\n"
    "op Integer 1 74 0\nop ElseEq 0 118 0\nop Integer 1 75 0\nop Gt 1 120 11\nchp5 66\nop Integer 1 76 0\n"
    "op ElseEq 0 122 0\nop Integer 1 77 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 77\nready\nreg 1 i 5\n"
    "reg 2 i 7\nreg 3 i 5\nreg 4 n\nreg 6 s 5\nreg 7 s abc\nreg 8 s ABC\nreg 9 r 4014000000000000\n"
    "reg 10 r 4016000000000000\nreg 11 b abc\nreg 12 s 5.0\nreg 13 s abd\nreg 14 s \\207\n"
    "reg 15 i 9007199254740993\nreg 16 r 4340000000000000\nreg 17 s 7x\nstep\nregs 1 77\nend",
    /* comparisons without affinity: the classes of values, reals and integers, blobs */
    "new\nop Null 1 5 0\nop Eq 6 4 1\nchp5 65\nop Integer 1 18 0\nop ElseEq 0 6 0\nop Integer 1 19 0\n"
    "op Lt 6 8 1\nchp5 65\nop Integer 1 20 0\nop ElseEq 0 10 0\nop Integer 1 21 0\nop Eq 6 12 1\n"
    "op Integer 1 22 0\nop ElseEq 0 14 0\nop Integer 1 23 0\nop Lt 6 16 1\nop Integer 1 24 0\n"
    "op ElseEq 0 18 0\nop Integer 1 25 0\nop Eq 1 20 6\nchp5 65\nop Integer 1 26 0\nop ElseEq 0 22 0\n"
    "op Integer 1 27 0\nop Lt 1 24 6\nchp5 65\nop Integer 1 28 0\nop ElseEq 0 26 0\nop Integer 1 29 0\n"
    "op Eq 1 28 6\nop Integer 1 30 0\nop ElseEq 0 30 0\nop Integer 1 31 0\nop Lt 1 32 6\nop Integer 1 32 0\n"
    "op ElseEq 0 34 0\nop Integer 1 33 0\nop Eq 9 36 1\nchp5 65\nop Integer 1 34 0\nop ElseEq 0 38 0\n"
    "op Integer 1 35 0\nop Lt 9 40 1\nchp5 65\nop Integer 1 36 0\nop ElseEq 0 42 0\nop Integer 1 37 0\n"
    "op Eq 9 44 1\nop Integer 1 38 0\nop ElseEq 0 46 0\nop Integer 1 39 0\nop Lt 9 48 1\nop Integer 1 40 0\n"
    "op ElseEq 0 50 0\nop Integer 1 41 0\nop Eq 1 52 9\nchp5 65\nop Integer 1 42 0\nop ElseEq 0 54 0\n"
    "op Integer 1 43 0\nop Lt 1 56 9\nchp5 65\nop Integer 1 44 0\nop ElseEq 0 58 0\nop Integer 1 45 0\n"
    "op Eq 1 60 9\nop Integer 1 46 0\nop ElseEq 0 62 0\nop Integer 1 47 0\nop Lt 1 64 9\nop Integer 1 48 0\n"
    "op ElseEq 0 66 0\nop Integer 1 49 0\nop Eq 10 68 1\nchp5 65\nop Integer 1 50 0\nop ElseEq 0 70 0\n"
    "op Integer 1 51 0\nop Lt 10 72 1\nchp5 65\nop Integer 1 52 0\nop ElseEq 0 74 0\nop Integer 1 53 0\n"
    "op Eq 10 76 1\nop Integer 1 54 0\nop ElseEq 0 78 0\nop Integer 1 55 0\nop Lt 10 80 1\n"
    "op Integer 1 56 0\nop ElseEq 0 82 0\nop Integer 1 57 0\nop Eq 1 84 10\nchp5 65\nop Integer 1 58 0\n"
    "op ElseEq 0 86 0\nop Integer 1 59 0\nop Lt 1 88 10\nchp5 65\nop Integer 1 60 0\nop ElseEq 0 90 0\n"
    "op Integer 1 61 0\nop Eq 1 92 10\nop Integer 1 62 0\nop ElseEq 0 94 0\nop Integer 1 63 0\n"
    "op Lt 1 96 10\nop Integer 1 64 0\nop ElseEq 0 98 0\nop Integer 1 65 0\nop Eq 11 100 7\nchp5 65\n"
    "op Integer 1 66 0\nop ElseEq 0 102 0\nop Integer 1 67 0\nop Lt 11 104 7\nchp5 65\nop Integer 1 68 0\n"
    "op ElseEq 0 106 0\nop Integer 1 69 0\nop Eq 11 108 7\nop Integer 1 70 0\nop ElseEq 0 110 0\n"
    "op Integer 1 71 0\nop Lt 11 112 7\nop Integer 1 72 0\nop ElseEq 0 114 0\nop Integer 1 73 0\n"
    "op Eq 7 116 11\nchp5 65\nop Integer 1 74 0\nop ElseEq 0 118 0\nop Integer 1 75 0\nop Lt 7 120 11\n"
    "chp5 65\nop Integer 1 76 0\nop ElseEq 0 122 0\nop Integer 1 77 0\nop Eq 7 124 11\nop Integer 1 78 0\n"
    "op ElseEq 0 126 0\nop Integer 1 79 0\nop Lt 7 128 11\nop Integer 1 80 0\nop ElseEq 0 130 0\n"
    "op Integer 1 81 0\nop Eq 15 132 16\nchp5 65\nop Integer 1 82 0\nop ElseEq 0 134 0\nop Integer 1 83 0\n"
    "op Lt 15 136 16\nchp5 65\nop Integer 1 84 0\nop ElseEq 0 138 0\nop Integer 1 85 0\nop Eq 15 140 16\n"
    "op Integer 1 86 0\nop ElseEq 0 142 0\nop Integer 1 87 0\nop Lt 15 144 16\nop Integer 1 88 0\n"
    "op ElseEq 0 146 0\nop Integer 1 89 0\nop Eq 16 148 15\nchp5 65\nop Integer 1 90 0\nop ElseEq 0 150 0\n"
    "op Integer 1 91 0\nop Lt 16 152 15\nchp5 65\nop Integer 1 92 0\nop ElseEq 0 154 0\nop Integer 1 93 0\n"
    "op Eq 16 156 15\nop Integer 1 94 0\nop ElseEq 0 158 0\nop Integer 1 95 0\nop Lt 16 160 15\n"
    "op Integer 1 96 0\nop ElseEq 0 162 0\nop Integer 1 97 0\nop ResultRow 1 0 0\nop Halt 0 0 0\n"
    "set nMem 97\nready\nreg 1 i 5\nreg 2 i 7\nreg 3 i 5\nreg 4 n\nreg 6 s 5\nreg 7 s abc\nreg 8 s ABC\n"
    "reg 9 r 4014000000000000\nreg 10 r 4016000000000000\nreg 11 b abc\nreg 12 s 5.0\nreg 13 s abd\n"
    "reg 14 s \\207\nreg 15 i 9007199254740993\nreg 16 r 4340000000000000\nreg 17 s 7x\nstep\nregs 1 97\nend",
    /* comparisons of text with a collation, and of a register with itself */
    "new\nop Null 1 5 0\nop Eq 7 4 8\nchp5 66\nop Integer 1 18 0\nop ElseEq 0 6 0\nop Integer 1 19 0\n"
    "op Lt 7 8 8\nchp5 66\nop Integer 1 20 0\nop ElseEq 0 10 0\nop Integer 1 21 0\nop Gt 7 12 8\nchp5 65\n"
    "op Integer 1 22 0\nop ElseEq 0 14 0\nop Integer 1 23 0\nop4coll Eq 7 16 8 NOCASE\nchp5 66\n"
    "op Integer 1 24 0\nop ElseEq 0 18 0\nop Integer 1 25 0\nop4coll Lt 7 20 8 NOCASE\nchp5 66\n"
    "op Integer 1 26 0\nop ElseEq 0 22 0\nop Integer 1 27 0\nop4coll Gt 7 24 8 NOCASE\nchp5 65\n"
    "op Integer 1 28 0\nop ElseEq 0 26 0\nop Integer 1 29 0\nop4coll Eq 7 28 8 BINARY\nchp5 66\n"
    "op Integer 1 30 0\nop ElseEq 0 30 0\nop Integer 1 31 0\nop4coll Lt 7 32 8 BINARY\nchp5 66\n"
    "op Integer 1 32 0\nop ElseEq 0 34 0\nop Integer 1 33 0\nop4coll Gt 7 36 8 BINARY\nchp5 65\n"
    "op Integer 1 34 0\nop ElseEq 0 38 0\nop Integer 1 35 0\nop Eq 8 40 7\nchp5 66\nop Integer 1 36 0\n"
    "op ElseEq 0 42 0\nop Integer 1 37 0\nop Lt 8 44 7\nchp5 66\nop Integer 1 38 0\nop ElseEq 0 46 0\n"
    "op Integer 1 39 0\nop Gt 8 48 7\nchp5 65\nop Integer 1 40 0\nop ElseEq 0 50 0\nop Integer 1 41 0\n"
    "op4coll Eq 8 52 7 NOCASE\nchp5 66\nop Integer 1 42 0\nop ElseEq 0 54 0\nop Integer 1 43 0\n"
    "op4coll Lt 8 56 7 NOCASE\nchp5 66\nop Integer 1 44 0\nop ElseEq 0 58 0\nop Integer 1 45 0\n"
    "op4coll Gt 8 60 7 NOCASE\nchp5 65\nop Integer 1 46 0\nop ElseEq 0 62 0\nop Integer 1 47 0\n"
    "op4coll Eq 8 64 7 BINARY\nchp5 66\nop Integer 1 48 0\nop ElseEq 0 66 0\nop Integer 1 49 0\n"
    "op4coll Lt 8 68 7 BINARY\nchp5 66\nop Integer 1 50 0\nop ElseEq 0 70 0\nop Integer 1 51 0\n"
    "op4coll Gt 8 72 7 BINARY\nchp5 65\nop Integer 1 52 0\nop ElseEq 0 74 0\nop Integer 1 53 0\n"
    "op Eq 7 76 13\nchp5 66\nop Integer 1 54 0\nop ElseEq 0 78 0\nop Integer 1 55 0\nop Lt 7 80 13\nchp5 66\n"
    "op Integer 1 56 0\nop ElseEq 0 82 0\nop Integer 1 57 0\nop Gt 7 84 13\nchp5 65\nop Integer 1 58 0\n"
    "op ElseEq 0 86 0\nop Integer 1 59 0\nop4coll Eq 7 88 13 NOCASE\nchp5 66\nop Integer 1 60 0\n"
    "op ElseEq 0 90 0\nop Integer 1 61 0\nop4coll Lt 7 92 13 NOCASE\nchp5 66\nop Integer 1 62 0\n"
    "op ElseEq 0 94 0\nop Integer 1 63 0\nop4coll Gt 7 96 13 NOCASE\nchp5 65\nop Integer 1 64 0\n"
    "op ElseEq 0 98 0\nop Integer 1 65 0\nop4coll Eq 7 100 13 BINARY\nchp5 66\nop Integer 1 66 0\n"
    "op ElseEq 0 102 0\nop Integer 1 67 0\nop4coll Lt 7 104 13 BINARY\nchp5 66\nop Integer 1 68 0\n"
    "op ElseEq 0 106 0\nop Integer 1 69 0\nop4coll Gt 7 108 13 BINARY\nchp5 65\nop Integer 1 70 0\n"
    "op ElseEq 0 110 0\nop Integer 1 71 0\nop Eq 7 112 7\nchp5 66\nop Integer 1 72 0\nop ElseEq 0 114 0\n"
    "op Integer 1 73 0\nop Lt 7 116 7\nchp5 66\nop Integer 1 74 0\nop ElseEq 0 118 0\nop Integer 1 75 0\n"
    "op Gt 7 120 7\nchp5 65\nop Integer 1 76 0\nop ElseEq 0 122 0\nop Integer 1 77 0\n"
    "op4coll Eq 7 124 7 NOCASE\nchp5 66\nop Integer 1 78 0\nop ElseEq 0 126 0\nop Integer 1 79 0\n"
    "op4coll Lt 7 128 7 NOCASE\nchp5 66\nop Integer 1 80 0\nop ElseEq 0 130 0\nop Integer 1 81 0\n"
    "op4coll Gt 7 132 7 NOCASE\nchp5 65\nop Integer 1 82 0\nop ElseEq 0 134 0\nop Integer 1 83 0\n"
    "op4coll Eq 7 136 7 BINARY\nchp5 66\nop Integer 1 84 0\nop ElseEq 0 138 0\nop Integer 1 85 0\n"
    "op4coll Lt 7 140 7 BINARY\nchp5 66\nop Integer 1 86 0\nop ElseEq 0 142 0\nop Integer 1 87 0\n"
    "op4coll Gt 7 144 7 BINARY\nchp5 65\nop Integer 1 88 0\nop ElseEq 0 146 0\nop Integer 1 89 0\n"
    "op Eq 1 148 1\nchp5 67\nop Integer 1 90 0\nop ElseEq 0 150 0\nop Integer 1 91 0\nop Ne 1 152 1\n"
    "chp5 67\nop Integer 1 92 0\nop ElseEq 0 154 0\nop Integer 1 93 0\nop Le 1 156 1\nchp5 67\n"
    "op Integer 1 94 0\nop ElseEq 0 158 0\nop Integer 1 95 0\nop Eq 6 160 6\nchp5 67\nop Integer 1 96 0\n"
    "op ElseEq 0 162 0\nop Integer 1 97 0\nop Ne 6 164 6\nchp5 67\nop Integer 1 98 0\nop ElseEq 0 166 0\n"
    "op Integer 1 99 0\nop Le 6 168 6\nchp5 67\nop Integer 1 100 0\nop ElseEq 0 170 0\nop Integer 1 101 0\n"
    "op Eq 4 172 4\nchp5 67\nop Integer 1 102 0\nop ElseEq 0 174 0\nop Integer 1 103 0\nop Ne 4 176 4\n"
    "chp5 67\nop Integer 1 104 0\nop ElseEq 0 178 0\nop Integer 1 105 0\nop Le 4 180 4\nchp5 67\n"
    "op Integer 1 106 0\nop ElseEq 0 182 0\nop Integer 1 107 0\nop ResultRow 1 0 0\nop Halt 0 0 0\n"
    "set nMem 107\nready\nreg 1 i 5\nreg 2 i 7\nreg 3 i 5\nreg 4 n\nreg 6 s 5\nreg 7 s abc\nreg 8 s ABC\n"
    "reg 9 r 4014000000000000\nreg 10 r 4016000000000000\nreg 11 b abc\nreg 12 s 5.0\nreg 13 s abd\n"
    "reg 14 s \\207\nreg 15 i 9007199254740993\nreg 16 r 4340000000000000\nreg 17 s 7x\nstep\nregs 1 107\nend",
    /* comparison with text affinity in a UTF-16 database (encoding 2): the number becomes UTF-16 text */
    "new\nenc 2\nop Eq 1 4 2\nchp5 66\nop Integer 1 3 0\nop Lt 2 6 1\nchp5 66\nop Integer 1 4 0\n"
    "op ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 4\nready\nreg 1 i 5\nreg 2 s 5\nstep\nregs 1 4\nend",
    /* comparison with text affinity in a UTF-16 database (encoding 3): the number becomes UTF-16 text */
    "new\nenc 3\nop Eq 1 4 2\nchp5 66\nop Integer 1 3 0\nop Lt 2 6 1\nchp5 66\nop Integer 1 4 0\n"
    "op ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 4\nready\nreg 1 i 5\nreg 2 s 5\nstep\nregs 1 4\nend",
    /* a comparison leaves less, equal or greater for OP_Jump: integers, NULLs with SQLITE_NULLEQ, text */
    "new\nop Eq 1 2 2\nop Jump 7 5 3\nop Integer 3 30 0\nop Goto 0 9 0\nop Integer 2 30 0\nop Goto 0 9 0\n"
    "op Integer 1 30 0\nop Noop 0 0 0\nop Eq 2 10 1\nop Jump 15 13 11\nop Integer 3 31 0\nop Goto 0 17 0\n"
    "op Integer 2 31 0\nop Goto 0 17 0\nop Integer 1 31 0\nop Noop 0 0 0\nop Ne 1 18 3\nop Jump 23 21 19\n"
    "op Integer 3 32 0\nop Goto 0 25 0\nop Integer 2 32 0\nop Goto 0 25 0\nop Integer 1 32 0\nop Noop 0 0 0\n"
    "op Eq 4 26 1\nchp5 128\nop Jump 31 29 27\nop Integer 3 33 0\nop Goto 0 33 0\nop Integer 2 33 0\n"
    "op Goto 0 33 0\nop Integer 1 33 0\nop Noop 0 0 0\nop Eq 1 34 4\nchp5 128\nop Jump 39 37 35\n"
    "op Integer 3 34 0\nop Goto 0 41 0\nop Integer 2 34 0\nop Goto 0 41 0\nop Integer 1 34 0\nop Noop 0 0 0\n"
    "op Ne 4 42 4\nchp5 128\nop Jump 47 45 43\nop Integer 3 35 0\nop Goto 0 49 0\nop Integer 2 35 0\n"
    "op Goto 0 49 0\nop Integer 1 35 0\nop Noop 0 0 0\nop Lt 7 50 13\nop Jump 55 53 51\nop Integer 3 36 0\n"
    "op Goto 0 57 0\nop Integer 2 36 0\nop Goto 0 57 0\nop Integer 1 36 0\nop Noop 0 0 0\nop Gt 13 58 7\n"
    "op Jump 63 61 59\nop Integer 3 37 0\nop Goto 0 65 0\nop Integer 2 37 0\nop Goto 0 65 0\n"
    "op Integer 1 37 0\nop Noop 0 0 0\nop Le 7 66 7\nop Jump 71 69 67\nop Integer 3 38 0\nop Goto 0 73 0\n"
    "op Integer 2 38 0\nop Goto 0 73 0\nop Integer 1 38 0\nop Noop 0 0 0\nop Lt 9 74 10\nop Jump 79 77 75\n"
    "op Integer 3 39 0\nop Goto 0 81 0\nop Integer 2 39 0\nop Goto 0 81 0\nop Integer 1 39 0\nop Noop 0 0 0\n"
    "op Ge 10 82 9\nop Jump 87 85 83\nop Integer 3 40 0\nop Goto 0 89 0\nop Integer 2 40 0\nop Goto 0 89 0\n"
    "op Integer 1 40 0\nop Noop 0 0 0\nop Eq 9 90 1\nop Jump 95 93 91\nop Integer 3 41 0\nop Goto 0 97 0\n"
    "op Integer 2 41 0\nop Goto 0 97 0\nop Integer 1 41 0\nop Noop 0 0 0\nop Eq 6 98 1\nchp5 67\n"
    "op Jump 103 101 99\nop Integer 3 42 0\nop Goto 0 105 0\nop Integer 2 42 0\nop Goto 0 105 0\n"
    "op Integer 1 42 0\nop Noop 0 0 0\nop Lt 2 106 6\nchp5 67\nop Jump 111 109 107\nop Integer 3 43 0\n"
    "op Goto 0 113 0\nop Integer 2 43 0\nop Goto 0 113 0\nop Integer 1 43 0\nop Noop 0 0 0\nop Eq 11 114 7\n"
    "op Jump 119 117 115\nop Integer 3 44 0\nop Goto 0 121 0\nop Integer 2 44 0\nop Goto 0 121 0\n"
    "op Integer 1 44 0\nop Noop 0 0 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 45\nready\nreg 1 i 5\n"
    "reg 2 i 7\nreg 3 i 5\nreg 4 n\nreg 6 s 5\nreg 7 s abc\nreg 8 s ABC\nreg 9 r 4014000000000000\n"
    "reg 10 r 4016000000000000\nreg 11 b abc\nreg 12 s 5.0\nreg 13 s abd\nreg 14 s \\207\n"
    "reg 15 i 9007199254740993\nreg 16 r 4340000000000000\nreg 17 s 7x\nstep\nregs 30 15\nend",
    /* Compare and Jump: rows compared in order, binary */
    "new\nop4key Compare 1 4 3 3 0 0:~ 0:~ 0:~\nop Jump 3 5 7\nop Integer 1 30 0\nop Goto 0 9 0\n"
    "op Integer 2 30 0\nop Goto 0 9 0\nop Integer 3 30 0\nop Noop 0 0 0\n"
    "op4key Compare 4 1 3 3 0 0:~ 0:~ 0:~\nop Jump 11 13 15\nop Integer 1 31 0\nop Goto 0 17 0\n"
    "op Integer 2 31 0\nop Goto 0 17 0\nop Integer 3 31 0\nop Noop 0 0 0\n"
    "op4key Compare 1 7 3 3 0 0:~ 0:~ 0:~\nop Jump 19 21 23\nop Integer 1 32 0\nop Goto 0 25 0\n"
    "op Integer 2 32 0\nop Goto 0 25 0\nop Integer 3 32 0\nop Noop 0 0 0\n"
    "op4key Compare 7 1 3 3 0 0:~ 0:~ 0:~\nop Jump 27 29 31\nop Integer 1 33 0\nop Goto 0 33 0\n"
    "op Integer 2 33 0\nop Goto 0 33 0\nop Integer 3 33 0\nop Noop 0 0 0\n"
    "op4key Compare 1 10 3 3 0 0:~ 0:~ 0:~\nop Jump 35 37 39\nop Integer 1 34 0\nop Goto 0 41 0\n"
    "op Integer 2 34 0\nop Goto 0 41 0\nop Integer 3 34 0\nop Noop 0 0 0\n"
    "op4key Compare 10 1 3 3 0 0:~ 0:~ 0:~\nop Jump 43 45 47\nop Integer 1 35 0\nop Goto 0 49 0\n"
    "op Integer 2 35 0\nop Goto 0 49 0\nop Integer 3 35 0\nop Noop 0 0 0\n"
    "op4key Compare 4 7 3 3 0 0:~ 0:~ 0:~\nop Jump 51 53 55\nop Integer 1 36 0\nop Goto 0 57 0\n"
    "op Integer 2 36 0\nop Goto 0 57 0\nop Integer 3 36 0\nop Noop 0 0 0\n"
    "op4key Compare 1 1 3 3 0 0:~ 0:~ 0:~\nop Jump 59 61 63\nop Integer 1 37 0\nop Goto 0 65 0\n"
    "op Integer 2 37 0\nop Goto 0 65 0\nop Integer 3 37 0\nop Noop 0 0 0\n"
    "op4key Compare 1 13 3 3 0 0:~ 0:~ 0:~\nop Jump 67 69 71\nop Integer 1 38 0\nop Goto 0 73 0\n"
    "op Integer 2 38 0\nop Goto 0 73 0\nop Integer 3 38 0\nop Noop 0 0 0\n"
    "op4key Compare 13 1 3 3 0 0:~ 0:~ 0:~\nop Jump 75 77 79\nop Integer 1 39 0\nop Goto 0 81 0\n"
    "op Integer 2 39 0\nop Goto 0 81 0\nop Integer 3 39 0\nop Noop 0 0 0\n"
    "op4key Compare 10 13 3 3 0 0:~ 0:~ 0:~\nop Jump 83 85 87\nop Integer 1 40 0\nop Goto 0 89 0\n"
    "op Integer 2 40 0\nop Goto 0 89 0\nop Integer 3 40 0\nop Noop 0 0 0\nop ResultRow 1 0 0\nop Halt 0 0 0\n"
    "set nMem 41\nready\nreg 1 i 1\nreg 2 s b\nreg 3 n\nreg 4 i 1\nreg 5 s B\nreg 6 n\nreg 7 i 2\nreg 8 s a\n"
    "reg 9 i 0\nreg 10 i 1\nreg 11 s b\nreg 12 i 9\nreg 13 n\nreg 14 s b\nreg 15 n\nstep\nregs 30 11\nend",
    /* Compare with a collation and descending columns */
    "new\nop4key Compare 1 4 3 3 0 1:~ 0:NOCASE 1:~\nop Jump 3 5 7\nop Integer 1 30 0\nop Goto 0 9 0\n"
    "op Integer 2 30 0\nop Goto 0 9 0\nop Integer 3 30 0\nop Noop 0 0 0\n"
    "op4key Compare 4 1 3 3 0 1:~ 0:NOCASE 1:~\nop Jump 11 13 15\nop Integer 1 31 0\nop Goto 0 17 0\n"
    "op Integer 2 31 0\nop Goto 0 17 0\nop Integer 3 31 0\nop Noop 0 0 0\n"
    "op4key Compare 1 7 3 3 0 1:~ 0:NOCASE 1:~\nop Jump 19 21 23\nop Integer 1 32 0\nop Goto 0 25 0\n"
    "op Integer 2 32 0\nop Goto 0 25 0\nop Integer 3 32 0\nop Noop 0 0 0\n"
    "op4key Compare 7 1 3 3 0 1:~ 0:NOCASE 1:~\nop Jump 27 29 31\nop Integer 1 33 0\nop Goto 0 33 0\n"
    "op Integer 2 33 0\nop Goto 0 33 0\nop Integer 3 33 0\nop Noop 0 0 0\n"
    "op4key Compare 1 10 3 3 0 1:~ 0:NOCASE 1:~\nop Jump 35 37 39\nop Integer 1 34 0\nop Goto 0 41 0\n"
    "op Integer 2 34 0\nop Goto 0 41 0\nop Integer 3 34 0\nop Noop 0 0 0\n"
    "op4key Compare 10 1 3 3 0 1:~ 0:NOCASE 1:~\nop Jump 43 45 47\nop Integer 1 35 0\nop Goto 0 49 0\n"
    "op Integer 2 35 0\nop Goto 0 49 0\nop Integer 3 35 0\nop Noop 0 0 0\n"
    "op4key Compare 4 7 3 3 0 1:~ 0:NOCASE 1:~\nop Jump 51 53 55\nop Integer 1 36 0\nop Goto 0 57 0\n"
    "op Integer 2 36 0\nop Goto 0 57 0\nop Integer 3 36 0\nop Noop 0 0 0\n"
    "op4key Compare 1 1 3 3 0 1:~ 0:NOCASE 1:~\nop Jump 59 61 63\nop Integer 1 37 0\nop Goto 0 65 0\n"
    "op Integer 2 37 0\nop Goto 0 65 0\nop Integer 3 37 0\nop Noop 0 0 0\n"
    "op4key Compare 1 13 3 3 0 1:~ 0:NOCASE 1:~\nop Jump 67 69 71\nop Integer 1 38 0\nop Goto 0 73 0\n"
    "op Integer 2 38 0\nop Goto 0 73 0\nop Integer 3 38 0\nop Noop 0 0 0\n"
    "op4key Compare 13 1 3 3 0 1:~ 0:NOCASE 1:~\nop Jump 75 77 79\nop Integer 1 39 0\nop Goto 0 81 0\n"
    "op Integer 2 39 0\nop Goto 0 81 0\nop Integer 3 39 0\nop Noop 0 0 0\n"
    "op4key Compare 10 13 3 3 0 1:~ 0:NOCASE 1:~\nop Jump 83 85 87\nop Integer 1 40 0\nop Goto 0 89 0\n"
    "op Integer 2 40 0\nop Goto 0 89 0\nop Integer 3 40 0\nop Noop 0 0 0\nop ResultRow 1 0 0\nop Halt 0 0 0\n"
    "set nMem 41\nready\nreg 1 i 1\nreg 2 s b\nreg 3 n\nreg 4 i 1\nreg 5 s B\nreg 6 n\nreg 7 i 2\nreg 8 s a\n"
    "reg 9 i 0\nreg 10 i 1\nreg 11 s b\nreg 12 i 9\nreg 13 n\nreg 14 s b\nreg 15 n\nstep\nregs 30 11\nend",
    /* Compare with NULLs last (KEYINFO_ORDER_BIGNULL), ascending and descending */
    "new\nop4key Compare 1 4 3 3 0 2:~ 0:BINARY 3:~\nop Jump 3 5 7\nop Integer 1 30 0\nop Goto 0 9 0\n"
    "op Integer 2 30 0\nop Goto 0 9 0\nop Integer 3 30 0\nop Noop 0 0 0\n"
    "op4key Compare 4 1 3 3 0 2:~ 0:BINARY 3:~\nop Jump 11 13 15\nop Integer 1 31 0\nop Goto 0 17 0\n"
    "op Integer 2 31 0\nop Goto 0 17 0\nop Integer 3 31 0\nop Noop 0 0 0\n"
    "op4key Compare 1 7 3 3 0 2:~ 0:BINARY 3:~\nop Jump 19 21 23\nop Integer 1 32 0\nop Goto 0 25 0\n"
    "op Integer 2 32 0\nop Goto 0 25 0\nop Integer 3 32 0\nop Noop 0 0 0\n"
    "op4key Compare 7 1 3 3 0 2:~ 0:BINARY 3:~\nop Jump 27 29 31\nop Integer 1 33 0\nop Goto 0 33 0\n"
    "op Integer 2 33 0\nop Goto 0 33 0\nop Integer 3 33 0\nop Noop 0 0 0\n"
    "op4key Compare 1 10 3 3 0 2:~ 0:BINARY 3:~\nop Jump 35 37 39\nop Integer 1 34 0\nop Goto 0 41 0\n"
    "op Integer 2 34 0\nop Goto 0 41 0\nop Integer 3 34 0\nop Noop 0 0 0\n"
    "op4key Compare 10 1 3 3 0 2:~ 0:BINARY 3:~\nop Jump 43 45 47\nop Integer 1 35 0\nop Goto 0 49 0\n"
    "op Integer 2 35 0\nop Goto 0 49 0\nop Integer 3 35 0\nop Noop 0 0 0\n"
    "op4key Compare 4 7 3 3 0 2:~ 0:BINARY 3:~\nop Jump 51 53 55\nop Integer 1 36 0\nop Goto 0 57 0\n"
    "op Integer 2 36 0\nop Goto 0 57 0\nop Integer 3 36 0\nop Noop 0 0 0\n"
    "op4key Compare 1 1 3 3 0 2:~ 0:BINARY 3:~\nop Jump 59 61 63\nop Integer 1 37 0\nop Goto 0 65 0\n"
    "op Integer 2 37 0\nop Goto 0 65 0\nop Integer 3 37 0\nop Noop 0 0 0\n"
    "op4key Compare 1 13 3 3 0 2:~ 0:BINARY 3:~\nop Jump 67 69 71\nop Integer 1 38 0\nop Goto 0 73 0\n"
    "op Integer 2 38 0\nop Goto 0 73 0\nop Integer 3 38 0\nop Noop 0 0 0\n"
    "op4key Compare 13 1 3 3 0 2:~ 0:BINARY 3:~\nop Jump 75 77 79\nop Integer 1 39 0\nop Goto 0 81 0\n"
    "op Integer 2 39 0\nop Goto 0 81 0\nop Integer 3 39 0\nop Noop 0 0 0\n"
    "op4key Compare 10 13 3 3 0 2:~ 0:BINARY 3:~\nop Jump 83 85 87\nop Integer 1 40 0\nop Goto 0 89 0\n"
    "op Integer 2 40 0\nop Goto 0 89 0\nop Integer 3 40 0\nop Noop 0 0 0\nop ResultRow 1 0 0\nop Halt 0 0 0\n"
    "set nMem 41\nready\nreg 1 i 1\nreg 2 s b\nreg 3 n\nreg 4 i 1\nreg 5 s B\nreg 6 n\nreg 7 i 2\nreg 8 s a\n"
    "reg 9 i 0\nreg 10 i 1\nreg 11 s b\nreg 12 i 9\nreg 13 n\nreg 14 s b\nreg 15 n\nstep\nregs 30 11\nend",
    /* Compare under a Permutation: the registers are permuted, the key columns are not */
    "new\nop4arr Permutation 0 0 0 3 1 2 0\nop4key Compare 1 4 3 3 0 0:NOCASE 1:~ 0:~\nchp5 1\n"
    "op Jump 4 6 8\nop Integer 1 30 0\nop Goto 0 10 0\nop Integer 2 30 0\nop Goto 0 10 0\nop Integer 3 30 0\n"
    "op Noop 0 0 0\nop4arr Permutation 0 0 0 3 1 2 0\nop4key Compare 4 1 3 3 0 0:NOCASE 1:~ 0:~\nchp5 1\n"
    "op Jump 13 15 17\nop Integer 1 31 0\nop Goto 0 19 0\nop Integer 2 31 0\nop Goto 0 19 0\n"
    "op Integer 3 31 0\nop Noop 0 0 0\nop4arr Permutation 0 0 0 3 1 2 0\n"
    "op4key Compare 1 7 3 3 0 0:NOCASE 1:~ 0:~\nchp5 1\nop Jump 22 24 26\nop Integer 1 32 0\nop Goto 0 28 0\n"
    "op Integer 2 32 0\nop Goto 0 28 0\nop Integer 3 32 0\nop Noop 0 0 0\nop4arr Permutation 0 0 0 3 1 2 0\n"
    "op4key Compare 7 1 3 3 0 0:NOCASE 1:~ 0:~\nchp5 1\nop Jump 31 33 35\nop Integer 1 33 0\nop Goto 0 37 0\n"
    "op Integer 2 33 0\nop Goto 0 37 0\nop Integer 3 33 0\nop Noop 0 0 0\nop4arr Permutation 0 0 0 3 1 2 0\n"
    "op4key Compare 1 10 3 3 0 0:NOCASE 1:~ 0:~\nchp5 1\nop Jump 40 42 44\nop Integer 1 34 0\n"
    "op Goto 0 46 0\nop Integer 2 34 0\nop Goto 0 46 0\nop Integer 3 34 0\nop Noop 0 0 0\n"
    "op4arr Permutation 0 0 0 3 1 2 0\nop4key Compare 10 1 3 3 0 0:NOCASE 1:~ 0:~\nchp5 1\nop Jump 49 51 53\n"
    "op Integer 1 35 0\nop Goto 0 55 0\nop Integer 2 35 0\nop Goto 0 55 0\nop Integer 3 35 0\nop Noop 0 0 0\n"
    "op4arr Permutation 0 0 0 3 1 2 0\nop4key Compare 4 7 3 3 0 0:NOCASE 1:~ 0:~\nchp5 1\nop Jump 58 60 62\n"
    "op Integer 1 36 0\nop Goto 0 64 0\nop Integer 2 36 0\nop Goto 0 64 0\nop Integer 3 36 0\nop Noop 0 0 0\n"
    "op4arr Permutation 0 0 0 3 1 2 0\nop4key Compare 1 1 3 3 0 0:NOCASE 1:~ 0:~\nchp5 1\nop Jump 67 69 71\n"
    "op Integer 1 37 0\nop Goto 0 73 0\nop Integer 2 37 0\nop Goto 0 73 0\nop Integer 3 37 0\nop Noop 0 0 0\n"
    "op4arr Permutation 0 0 0 3 1 2 0\nop4key Compare 1 13 3 3 0 0:NOCASE 1:~ 0:~\nchp5 1\nop Jump 76 78 80\n"
    "op Integer 1 38 0\nop Goto 0 82 0\nop Integer 2 38 0\nop Goto 0 82 0\nop Integer 3 38 0\nop Noop 0 0 0\n"
    "op4arr Permutation 0 0 0 3 1 2 0\nop4key Compare 13 1 3 3 0 0:NOCASE 1:~ 0:~\nchp5 1\nop Jump 85 87 89\n"
    "op Integer 1 39 0\nop Goto 0 91 0\nop Integer 2 39 0\nop Goto 0 91 0\nop Integer 3 39 0\nop Noop 0 0 0\n"
    "op4arr Permutation 0 0 0 3 1 2 0\nop4key Compare 10 13 3 3 0 0:NOCASE 1:~ 0:~\nchp5 1\n"
    "op Jump 94 96 98\nop Integer 1 40 0\nop Goto 0 100 0\nop Integer 2 40 0\nop Goto 0 100 0\n"
    "op Integer 3 40 0\nop Noop 0 0 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 41\nready\nreg 1 i 1\n"
    "reg 2 s b\nreg 3 n\nreg 4 i 1\nreg 5 s B\nreg 6 n\nreg 7 i 2\nreg 8 s a\nreg 9 i 0\nreg 10 i 1\n"
    "reg 11 s b\nreg 12 i 9\nreg 13 n\nreg 14 s b\nreg 15 n\nstep\nregs 30 11\nend",
    /* Compare of fewer columns than the key has */
    "new\nop4key Compare 1 4 2 3 0 0:~ 1:~ 0:~\nop Jump 3 5 7\nop Integer 1 30 0\nop Goto 0 9 0\n"
    "op Integer 2 30 0\nop Goto 0 9 0\nop Integer 3 30 0\nop Noop 0 0 0\n"
    "op4key Compare 4 1 2 3 0 0:~ 1:~ 0:~\nop Jump 11 13 15\nop Integer 1 31 0\nop Goto 0 17 0\n"
    "op Integer 2 31 0\nop Goto 0 17 0\nop Integer 3 31 0\nop Noop 0 0 0\n"
    "op4key Compare 1 7 2 3 0 0:~ 1:~ 0:~\nop Jump 19 21 23\nop Integer 1 32 0\nop Goto 0 25 0\n"
    "op Integer 2 32 0\nop Goto 0 25 0\nop Integer 3 32 0\nop Noop 0 0 0\n"
    "op4key Compare 7 1 2 3 0 0:~ 1:~ 0:~\nop Jump 27 29 31\nop Integer 1 33 0\nop Goto 0 33 0\n"
    "op Integer 2 33 0\nop Goto 0 33 0\nop Integer 3 33 0\nop Noop 0 0 0\n"
    "op4key Compare 1 10 2 3 0 0:~ 1:~ 0:~\nop Jump 35 37 39\nop Integer 1 34 0\nop Goto 0 41 0\n"
    "op Integer 2 34 0\nop Goto 0 41 0\nop Integer 3 34 0\nop Noop 0 0 0\n"
    "op4key Compare 10 1 2 3 0 0:~ 1:~ 0:~\nop Jump 43 45 47\nop Integer 1 35 0\nop Goto 0 49 0\n"
    "op Integer 2 35 0\nop Goto 0 49 0\nop Integer 3 35 0\nop Noop 0 0 0\nop ResultRow 1 0 0\nop Halt 0 0 0\n"
    "set nMem 36\nready\nreg 1 i 1\nreg 2 s b\nreg 3 n\nreg 4 i 1\nreg 5 s B\nreg 6 n\nreg 7 i 2\nreg 8 s a\n"
    "reg 9 i 0\nreg 10 i 1\nreg 11 s b\nreg 12 i 9\nreg 13 n\nreg 14 s b\nreg 15 n\nstep\nregs 30 6\nend",
    /* And, Or, Not, BitNot and IsTrue: three-valued logic over every kind of value */
    "new\nop And 1 1 20\nop Or 1 1 21\nop And 1 2 22\nop Or 1 2 23\nop And 1 3 24\nop Or 1 3 25\n"
    "op And 2 1 26\nop Or 2 1 27\nop And 2 2 28\nop Or 2 2 29\nop And 2 3 30\nop Or 2 3 31\nop And 3 1 32\n"
    "op Or 3 1 33\nop And 3 2 34\nop Or 3 2 35\nop And 3 3 36\nop Or 3 3 37\nop And 4 2 38\nop Or 1 4 39\n"
    "op And 5 2 40\nop Or 1 5 41\nop And 6 2 42\nop Or 1 6 43\nop And 7 2 44\nop Or 1 7 45\nop And 8 2 46\n"
    "op Or 1 8 47\nop And 9 2 48\nop Or 1 9 49\nop And 10 2 50\nop Or 1 10 51\nop Not 1 52 0\n"
    "op BitNot 1 53 0\nop Not 2 54 0\nop BitNot 2 55 0\nop Not 3 56 0\nop BitNot 3 57 0\nop Not 4 58 0\n"
    "op BitNot 4 59 0\nop Not 5 60 0\nop BitNot 5 61 0\nop Not 6 62 0\nop BitNot 6 63 0\nop Not 7 64 0\n"
    "op BitNot 7 65 0\nop Not 8 66 0\nop BitNot 8 67 0\nop Not 9 68 0\nop BitNot 9 69 0\nop Not 10 70 0\n"
    "op BitNot 10 71 0\nop4int IsTrue 1 72 0 0\nop4int IsTrue 1 73 1 1\nop4int IsTrue 1 74 0 1\n"
    "op4int IsTrue 1 75 1 0\nop4int IsTrue 2 76 0 0\nop4int IsTrue 2 77 1 1\nop4int IsTrue 2 78 0 1\n"
    "op4int IsTrue 2 79 1 0\nop4int IsTrue 3 80 0 0\nop4int IsTrue 3 81 1 1\nop4int IsTrue 3 82 0 1\n"
    "op4int IsTrue 3 83 1 0\nop4int IsTrue 6 84 0 0\nop4int IsTrue 6 85 1 1\nop4int IsTrue 6 86 0 1\n"
    "op4int IsTrue 6 87 1 0\nop4int IsTrue 7 88 0 0\nop4int IsTrue 7 89 1 1\nop4int IsTrue 7 90 0 1\n"
    "op4int IsTrue 7 91 1 0\nop Not 1 1 0\nop BitNot 2 2 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 92\n"
    "ready\nreg 1 i 0\nreg 2 i 1\nreg 3 n\nreg 4 i -3\nreg 5 s 0.0\nreg 6 s abc\nreg 7 r 3fb999999999999a\n"
    "reg 8 s 1e0\nreg 9 x \\31\nreg 10 r 0000000000000000\nstep\nregs 1 2\nregs 20 72\nend",
    /* If, IfNot, IsNull, NotNull and ZeroOrNull */
    "new\nop If 1 3 0\nop Integer 1 20 0\nop If 1 5 1\nop Integer 1 21 0\nop If 2 7 0\nop Integer 1 22 0\n"
    "op If 2 9 1\nop Integer 1 23 0\nop If 3 11 0\nop Integer 1 24 0\nop If 3 13 1\nop Integer 1 25 0\n"
    "op If 5 15 0\nop Integer 1 26 0\nop If 5 17 1\nop Integer 1 27 0\nop If 6 19 0\nop Integer 1 28 0\n"
    "op If 6 21 1\nop Integer 1 29 0\nop If 7 23 0\nop Integer 1 30 0\nop If 7 25 1\nop Integer 1 31 0\n"
    "op IfNot 1 27 0\nop Integer 1 32 0\nop IfNot 1 29 1\nop Integer 1 33 0\nop IfNot 2 31 0\n"
    "op Integer 1 34 0\nop IfNot 2 33 1\nop Integer 1 35 0\nop IfNot 3 35 0\nop Integer 1 36 0\n"
    "op IfNot 3 37 1\nop Integer 1 37 0\nop IfNot 5 39 0\nop Integer 1 38 0\nop IfNot 5 41 1\n"
    "op Integer 1 39 0\nop IfNot 6 43 0\nop Integer 1 40 0\nop IfNot 6 45 1\nop Integer 1 41 0\n"
    "op IfNot 7 47 0\nop Integer 1 42 0\nop IfNot 7 49 1\nop Integer 1 43 0\nop IsNull 1 51 0\n"
    "op Integer 1 44 0\nop IsNull 2 53 0\nop Integer 1 45 0\nop IsNull 3 55 0\nop Integer 1 46 0\n"
    "op IsNull 5 57 0\nop Integer 1 47 0\nop IsNull 6 59 0\nop Integer 1 48 0\nop IsNull 7 61 0\n"
    "op Integer 1 49 0\nop NotNull 1 63 0\nop Integer 1 50 0\nop NotNull 2 65 0\nop Integer 1 51 0\n"
    "op NotNull 3 67 0\nop Integer 1 52 0\nop NotNull 5 69 0\nop Integer 1 53 0\nop NotNull 6 71 0\n"
    "op Integer 1 54 0\nop NotNull 7 73 0\nop Integer 1 55 0\nop ZeroOrNull 1 56 2\nop ZeroOrNull 1 57 3\n"
    "op ZeroOrNull 3 58 1\nop ZeroOrNull 3 59 3\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 60\nready\n"
    "reg 1 i 0\nreg 2 i 1\nreg 3 n\nreg 4 i -3\nreg 5 s 0.0\nreg 6 s abc\nreg 7 r 3fb999999999999a\n"
    "reg 8 s 1e0\nreg 9 x \\31\nreg 10 r 0000000000000000\nstep\nregs 20 40\nend",
    /* a loop: DecrJumpZero, IfPos, IfNotZero, AddImm and Goto */
    "new\nop Integer 3 1 0\nop Integer 0 2 0\nop AddImm 2 10 0\nop DecrJumpZero 1 6 0\nop Goto 0 3 0\n"
    "op Integer 5 3 0\nop AddImm 4 1 0\nop IfPos 3 7 2\nop Integer 2 5 0\nop AddImm 6 1 0\n"
    "op IfNotZero 5 10 0\nop Integer -2 7 0\nop AddImm 8 1 0\nop IfNotZero 7 17 0\nop Integer 1 9 0\n"
    "op Noop 0 0 0\nop DecrJumpZero 10 20 0\nop DecrJumpZero 11 20 0\nop Integer 1 12 0\nop IfPos 13 22 1\n"
    "op Integer 1 14 0\nop IfNotZero 15 24 0\nop Integer 1 16 0\nop ResultRow 1 0 0\nop Halt 0 0 0\n"
    "set nMem 16\nready\nreg 4 i 0\nreg 6 i 0\nreg 8 i 0\nreg 10 i -9223372036854775808\nreg 11 i 1\n"
    "reg 13 i 0\nreg 15 i 0\nstep\nregs 1 16\ncounter 4\nend",
    /* OffsetLimit, and MemMax in the main program */
    "new\nop OffsetLimit 1 2 3\nop OffsetLimit 4 5 6\nop OffsetLimit 7 8 9\nop OffsetLimit 10 11 12\n"
    "op OffsetLimit 13 14 15\nop OffsetLimit 16 17 18\nop OffsetLimit 19 20 21\nop OffsetLimit 22 23 24\n"
    "op MemMax 1 4 0\nop MemMax 4 1 0\nop MemMax 25 26 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 26\n"
    "ready\nreg 1 i 10\nreg 3 i 5\nreg 4 i 10\nreg 6 i 0\nreg 7 i 10\nreg 9 i -3\nreg 10 i 0\nreg 12 i 5\n"
    "reg 13 i -1\nreg 15 i 5\nreg 16 i 9223372036854775807\nreg 18 i 1\nreg 19 i 9223372036854775807\n"
    "reg 21 i 0\nreg 22 i 1\nreg 24 i 1\nreg 25 s 7\nreg 26 r 4022000000000000\nreg 2 s old\nstep\n"
    "regs 1 26\nend",
    /* a subroutine entered in line (BeginSubrtn, a Return with P3 that falls through) and then by Gosub */
    "new\nop Integer 0 2 0\nop BeginSubrtn 0 3 0\nop AddImm 2 100 0\nop Return 3 0 1\nop IfPos 4 7 1\n"
    "op Goto 0 8 0\nop Gosub 3 3 0\nop Return 5 0 0\nop Return 5 0 1\nop ResultRow 1 0 0\nop Halt 0 0 0\n"
    "set nMem 5\nready\nreg 4 i 1\nreg 5 s not an address\nstep\nregs 1 5\nvst\nend",
    /* a subroutine: Gosub jumps to its P2 and Return comes back to the instruction after the Gosub */
    "new\nop Integer 0 2 0\nop Gosub 1 6 0\nop Gosub 1 6 0\nop ResultRow 1 0 0\nop Halt 0 0 0\n"
    "op AddImm 2 1 0\nop Return 1 0 0\nset nMem 2\nready\nstep\nregs 1 2\nvst\nstep\nvst\nend",
    /* a co-routine: InitCoroutine, Yield back and forth, EndCoroutine */
    "new\nnumcols 3\nop InitCoroutine 1 8 2\nop Integer 10 2 0\nop Yield 1 0 0\nop Integer 20 2 0\n"
    "op Yield 1 0 0\nop EndCoroutine 1 0 0\nop Noop 0 0 0\nop Integer 0 3 0\nop Yield 1 13 0\n"
    "op AddImm 3 1 0\nop ResultRow 1 3 0\nop Goto 0 9 0\nop InitCoroutine 4 0 2\nop ResultRow 1 3 0\n"
    "op Yield 1 16 0\nop Halt 0 0 0\nset nMem 4\nready\nstep\nstep\nstep\nregs 1 4\nstep\nstep\nvst\n"
    "counter 4\nend",
    /* Init jumps and counts runs; Once runs once in each run; Trace */
    "new\nchp2 0 6\nop AddImm 1 1 0\nop Once 0 4 0\nop AddImm 2 1 0\nop IfPos 3 1 1\nop Goto 0 8 0\n"
    "op Integer 2 3 0\nop Goto 0 1 0\nop Trace 0 10 0\nop Integer 1 4 0\nop Trace 2147483647 12 0\n"
    "op Integer 1 5 0\nop Once 1 14 0\nop Integer 1 6 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 6\n"
    "ready\ndump\nstep\nregs 1 6\ndump\ncounter 6\nsreset\nstep\nregs 1 6\ndump\ncounter 6\ncounter 4\nend",
    /* an Init whose counter reached the threshold clears every Once and starts again (P1 2147483646) */
    "new\nchp1 0 2147483646\nop Once 5 3 0\nop Integer 1 1 0\nop Once 2147483646 5 0\nop Integer 1 2 0\n"
    "op Once 0 7 0\nop Integer 1 3 0\nop Once 1 9 0\nop Integer 1 4 0\nop ResultRow 1 0 0\nop Halt 0 0 0\n"
    "set nMem 4\nready\ndump\nstep\nregs 1 4\ndump\nsreset\nstep\nregs 1 4\ndump\ncounter 6\nend",
    /* an Init whose counter reached the threshold clears every Once and starts again (P1 2147483645) */
    "new\nchp1 0 2147483645\nop Once 5 3 0\nop Integer 1 1 0\nop Once 2147483646 5 0\nop Integer 1 2 0\n"
    "op Once 0 7 0\nop Integer 1 3 0\nop Once 1 9 0\nop Integer 1 4 0\nop ResultRow 1 0 0\nop Halt 0 0 0\n"
    "set nMem 4\nready\ndump\nstep\nregs 1 4\ndump\nsreset\nstep\nregs 1 4\ndump\ncounter 6\nend",
    /* Halt with an error code, P5 0, a message */
    "new\nop Integer 1 1 0\nop4 Halt 19 2 0 0 a message\nop Halt 0 0 0\nset nMem 1\nready\nstep\nvst\ndbst\n"
    "sreset\nvst\ndbst\nend",
    /* Halt with an error code, P5 0, no message */
    "new\nop Integer 1 1 0\nop Halt 19 2 0\nop Halt 0 0 0\nset nMem 1\nready\nstep\nvst\ndbst\nsreset\nvst\n"
    "dbst\nend",
    /* Halt with an error code, P5 1, a message */
    "new\nop Integer 1 1 0\nop4 Halt 19 2 0 0 t1.a\nchp5 1\nop Halt 0 0 0\nset nMem 1\nready\nstep\nvst\n"
    "dbst\nsreset\nvst\ndbst\nend",
    /* Halt with an error code, P5 2, a message */
    "new\nop Integer 1 1 0\nop4 Halt 19 2 0 static t1.a, t1.b\nchp5 2\nop Halt 0 0 0\nset nMem 1\nready\n"
    "step\nvst\ndbst\nsreset\nvst\ndbst\nend",
    /* Halt with an error code, P5 3, a message */
    "new\nop Integer 1 1 0\nop4 Halt 19 2 0 0 positive\nchp5 3\nop Halt 0 0 0\nset nMem 1\nready\nstep\nvst\n"
    "dbst\nsreset\nvst\ndbst\nend",
    /* Halt with an error code, P5 4, no message */
    "new\nop Integer 1 1 0\nop Halt 19 2 0\nchp5 4\nop Halt 0 0 0\nset nMem 1\nready\nstep\nvst\ndbst\n"
    "sreset\nvst\ndbst\nend",
    /* Halt with an error code, P5 2, no message */
    "new\nop Integer 1 1 0\nop Halt 19 2 0\nchp5 2\nop Halt 0 0 0\nset nMem 1\nready\nstep\nvst\ndbst\n"
    "sreset\nvst\ndbst\nend",
    /* Halt with an error in a statement with saved SQL: the code is returned, and sqlite3_finalize returns it */
    "new\nsetsql 129 8 select 1\nop4 Halt 1811 1 0 0 from halt\nset nMem 1\nready\nstep\nvst\ndbst\nstep\n"
    "vst\nend 1",
    /* HaltIfNull: a NULL halts as Halt does, anything else goes on */
    "new\nop4 HaltIfNull 19 2 1 0 t1.a\nchp5 1\nop Integer 1 3 0\nop4 HaltIfNull 1299 3 2 0 t1.b\nchp5 1\n"
    "op Integer 1 4 0\nop Halt 0 0 0\nset nMem 4\nready\nreg 1 i 0\nreg 2 n\nstep\nvst\ndbst\nregs 1 4\n"
    "sreset\nend",
    /* sqlite3_reset and sqlite3_finalize of a statement that has a row */
    "new\nnumcols 2\nop Integer 4 1 0\nop4 String8 0 2 0 0 row\nop ResultRow 1 2 0\nop Goto 0 3 0\n"
    "set nMem 2\nready\nstep\nvst\ndbst\nstep\nsreset\nvst\ndbst\nstep\nend 1",
    /* sqlite3_step of an EXPLAIN lists the program */
    "new\nset explain 1\nop Integer 4 1 0\nop Halt 0 0 0\nready\nstep\nstep\nstep\nvst\nend",
    /* AutoCommit 0 0 with autoCommit 1 */
    "new\nop AutoCommit 0 0 0\nop Integer 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "dbset autoCommit 1\ndbst\nstep\nvst\ndbst\nstep\nvst\ndbst\ndbset nVdbeWrite 0\nsreset\nvst\ndbst\n"
    "hooks 0\nend",
    /* AutoCommit 1 0 with autoCommit 1 */
    "new\nop AutoCommit 1 0 0\nop Integer 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "dbset autoCommit 1\ndbst\nstep\nvst\ndbst\nstep\nvst\ndbst\ndbset nVdbeWrite 0\nsreset\nvst\ndbst\n"
    "hooks 0\nend",
    /* AutoCommit 1 1 with autoCommit 1 */
    "new\nop AutoCommit 1 1 0\nop Integer 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "dbset autoCommit 1\ndbst\nstep\nvst\ndbst\nstep\nvst\ndbst\ndbset nVdbeWrite 0\nsreset\nvst\ndbst\n"
    "hooks 0\nend",
    /* AutoCommit 0 0 with autoCommit 0 */
    "new\nop AutoCommit 0 0 0\nop Integer 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "dbset autoCommit 0\ndbst\nstep\nvst\ndbst\nstep\nvst\ndbst\ndbset nVdbeWrite 0\nsreset\nvst\ndbst\n"
    "hooks 0\nend",
    /* AutoCommit 1 0 with autoCommit 0 */
    "new\nop AutoCommit 1 0 0\nop Integer 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "dbset autoCommit 0\ndbst\nstep\nvst\ndbst\nstep\nvst\ndbst\ndbset nVdbeWrite 0\nsreset\nvst\ndbst\n"
    "hooks 0\nend",
    /* AutoCommit 1 1 with autoCommit 0 */
    "new\nop AutoCommit 1 1 0\nop Integer 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "dbset autoCommit 0\ndbst\nstep\nvst\ndbst\nstep\nvst\ndbst\ndbset nVdbeWrite 0\nsreset\nvst\ndbst\n"
    "hooks 0\nend",
    /* AutoCommit 1 0 with autoCommit 0, dbset nVdbeWrite 1 */
    "new\nop AutoCommit 1 0 0\nop Integer 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "dbset autoCommit 0\ndbset nVdbeWrite 1\ndbst\nstep\nvst\ndbst\nstep\nvst\ndbst\ndbset nVdbeWrite 0\n"
    "sreset\nvst\ndbst\nhooks 0\nend",
    /* AutoCommit 1 0 with autoCommit 0, dbset nDeferredCons 2 */
    "new\nop AutoCommit 1 0 0\nop Integer 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "dbset autoCommit 0\ndbset nDeferredCons 2\ndbst\nstep\nvst\ndbst\nstep\nvst\ndbst\ndbset nVdbeWrite 0\n"
    "sreset\nvst\ndbst\nhooks 0\nend",
    /* AutoCommit 1 0 with autoCommit 0, dbset nDeferredImmCons 1 */
    "new\nop AutoCommit 1 0 0\nop Integer 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "dbset autoCommit 0\ndbset nDeferredImmCons 1\ndbst\nstep\nvst\ndbst\nstep\nvst\ndbst\n"
    "dbset nVdbeWrite 0\nsreset\nvst\ndbst\nhooks 0\nend",
    /* AutoCommit 1 1 with autoCommit 0, dbset nDeferredCons 2 */
    "new\nop AutoCommit 1 1 0\nop Integer 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "dbset autoCommit 0\ndbset nDeferredCons 2\ndbst\nstep\nvst\ndbst\nstep\nvst\ndbst\ndbset nVdbeWrite 0\n"
    "sreset\nvst\ndbst\nhooks 0\nend",
    /* AutoCommit 1 0 with autoCommit 0, savepoint 2 */
    "new\nop AutoCommit 1 0 0\nop Integer 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "dbset autoCommit 0\nsavepoint 2\ndbst\nstep\nvst\ndbst\nstep\nvst\ndbst\ndbset nVdbeWrite 0\nsreset\n"
    "vst\ndbst\nhooks 0\nend",
    /* AutoCommit 0 0 with autoCommit 0, hooks */
    "new\nop AutoCommit 0 0 0\nop Integer 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "hooks 1\ndbset autoCommit 0\ndbst\nstep\nvst\ndbst\nstep\nvst\ndbst\ndbset nVdbeWrite 0\nsreset\nvst\n"
    "dbst\nhooks 0\nend",
    /* AutoCommit 1 0 with autoCommit 0, hooks */
    "new\nop AutoCommit 1 0 0\nop Integer 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "hooks 1\ndbset autoCommit 0\ndbst\nstep\nvst\ndbst\nstep\nvst\ndbst\ndbset nVdbeWrite 0\nsreset\nvst\n"
    "dbst\nhooks 0\nend",
    /* AutoCommit 1 1 with autoCommit 0, hooks */
    "new\nop AutoCommit 1 1 0\nop Integer 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "hooks 1\ndbset autoCommit 0\ndbst\nstep\nvst\ndbst\nstep\nvst\ndbst\ndbset nVdbeWrite 0\nsreset\nvst\n"
    "dbst\nhooks 0\nend",
    /* AutoCommit 1 0 with autoCommit 0, hooks, dbset nDeferredCons 2 */
    "new\nop AutoCommit 1 0 0\nop Integer 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "hooks 1\ndbset autoCommit 0\ndbset nDeferredCons 2\ndbst\nstep\nvst\ndbst\nstep\nvst\ndbst\n"
    "dbset nVdbeWrite 0\nsreset\nvst\ndbst\nhooks 0\nend",
    /* AutoCommit 1 0 with autoCommit 0, hooks, dbset nDeferredImmCons 1 */
    "new\nop AutoCommit 1 0 0\nop Integer 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "hooks 1\ndbset autoCommit 0\ndbset nDeferredImmCons 1\ndbst\nstep\nvst\ndbst\nstep\nvst\ndbst\n"
    "dbset nVdbeWrite 0\nsreset\nvst\ndbst\nhooks 0\nend",
    /* AutoCommit 1 1 with autoCommit 0, hooks, dbset nDeferredCons 2 */
    "new\nop AutoCommit 1 1 0\nop Integer 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "hooks 1\ndbset autoCommit 0\ndbset nDeferredCons 2\ndbst\nstep\nvst\ndbst\nstep\nvst\ndbst\n"
    "dbset nVdbeWrite 0\nsreset\nvst\ndbst\nhooks 0\nend",
    /* AutoCommit 1 0 with autoCommit 0, hooks, savepoint 2 */
    "new\nop AutoCommit 1 0 0\nop Integer 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "hooks 1\ndbset autoCommit 0\nsavepoint 2\ndbst\nstep\nvst\ndbst\nstep\nvst\ndbst\ndbset nVdbeWrite 0\n"
    "sreset\nvst\ndbst\nhooks 0\nend",
    /* FkCounter and FkIfZero: the statement's counter and the connection's */
    "new\nop FkIfZero 0 3 0\nop Integer 1 1 0\nop FkIfZero 1 5 0\nop Integer 1 2 0\nop FkCounter 0 2 0\n"
    "op FkCounter 1 3 0\nop FkIfZero 0 9 0\nop Integer 1 3 0\nop FkIfZero 1 11 0\nop Integer 1 4 0\n"
    "op FkCounter 0 -2 0\nop FkCounter 1 -3 0\nop FkIfZero 0 15 0\nop Integer 1 5 0\nop FkIfZero 1 17 0\n"
    "op Integer 1 6 0\nop ResultRow 1 0 0\nop FkCounter 0 1 0\nop ResultRow 1 0 0\nop FkCheck 0 0 0\n"
    "op Halt 0 0 0\nset nMem 6\nready\nstep\nregs 1 6\ndbst\nstep\ndbst\nstep\nvst\ndbst\nsreset\ndbst\nend",
    /* FkIfZero when only the statement's counter is not zero */
    "new\nop FkCounter 0 2 0\nop FkIfZero 0 4 0\nop Integer 1 1 0\nop FkIfZero 1 6 0\nop Integer 1 2 0\n"
    "op ResultRow 1 0 0\nop FkCounter 0 -2 0\nop Halt 0 0 0\nset nMem 2\nready\ndbset autoCommit 0\nstep\n"
    "regs 1 2\ndbst\nstep\nvst\ndbst\nend",
    /* FkIfZero when only the connection's counter is not zero */
    "new\nop FkCounter 1 3 0\nop FkIfZero 0 4 0\nop Integer 1 1 0\nop FkIfZero 1 6 0\nop Integer 1 2 0\n"
    "op ResultRow 1 0 0\nop FkCounter 1 -3 0\nop Halt 0 0 0\nset nMem 2\nready\ndbset autoCommit 0\nstep\n"
    "regs 1 2\ndbst\nstep\nvst\ndbst\nend",
    /* FkCounter with deferred foreign keys (SQLITE_DeferFKs), and FkIfZero seeing them */
    "new\nop FkCounter 0 2 0\nop FkCounter 1 3 0\nop FkIfZero 0 5 0\nop Integer 1 1 0\nop FkIfZero 1 7 0\n"
    "op Integer 1 2 0\nop ResultRow 1 0 0\nop FkCheck 0 0 0\nop FkCounter 0 -5 0\nop FkCheck 0 0 0\n"
    "op ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 2\nready\ndbset autoCommit 0\ndbset deferFKs 1\nstep\n"
    "regs 1 2\ndbst\nstep\ndbst\nvst\nstep\nvst\ndbst\nend",
    /* FkCheck that passes; ResetCount */
    "new\nop FkCheck 0 0 0\nop ResetCount 0 0 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "start\nvset nChange 7\ndbst\nstep\nvst\ndbst\nstep\nvst\ndbst\nend",
    /* Expire: this statement, or every statement; a step of an expired statement fails with SQLITE_SCHEMA */
    "new\nop Expire 1 1 0\nop ResultRow 1 0 0\nop Expire 1 0 0\nop ResultRow 1 0 0\nop Expire 0 1 0\n"
    "op ResultRow 1 0 0\nop Expire 0 0 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\nstep\n"
    "expired\nstep\nexpired\nstep\nexpired\nstep\nexpired\nstep\nvst\nstep\nvst\ndbst\nexpired\nend",
    /* Expire 1 0 with a second statement on the connection */
    "new\nother\nop Expire 1 0 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\nother st\nstep\n"
    "expired\nother st\nother end\nend",
    /* Expire 1 1 with a second statement on the connection */
    "new\nother\nop Expire 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\nother st\nstep\n"
    "expired\nother st\nother end\nend",
    /* Expire 0 0 with a second statement on the connection */
    "new\nother\nop Expire 0 0 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\nother st\nstep\n"
    "expired\nother st\nother end\nend",
    /* Expire 0 1 with a second statement on the connection */
    "new\nother\nop Expire 0 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\nother st\nstep\n"
    "expired\nother st\nother end\nend",
    /* a step of an expired statement with saved SQL returns SQLITE_SCHEMA */
    "new\nsetsql 129 8 select 1\nop Expire 0 0 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "step\nexpired\nstep\nvst\ndbst\nstep\nvst\ndbst\nend 1",
    /* TypeCheck of a row of a STRICT table that fits, with conversions */
    "new\nop4tab TypeCheck 1 7 0 t3\nop4tab TypeCheck 11 7 1 t3\nop4tab TypeCheck 21 7 0 t3\n"
    "op ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 28\nready\nreg 1 i 5\nreg 2 r 3ff8000000000000\n"
    "reg 3 s text\nreg 4 x \\00\\01\nreg 5 s any\nreg 6 i 9\nreg 7 i 6\nreg 11 s 5\nreg 12 i 7\nreg 13 i 12\n"
    "reg 14 x \\41\nreg 15 r 4004000000000000\nreg 16 s 44\nreg 17 s not checked\nreg 21 r 4014000000000000\n"
    "reg 22 i 281474976710656\nreg 23 r 3ff8000000000000\nreg 24 z 3\nreg 25 n\nreg 26 r 4022000000000000\n"
    "reg 27 n\nreg 28 s after\nstep\nregs 1 28\nend",
    /* TypeCheck: column 1 cannot hold the value (s) */
    "new\nop4tab TypeCheck 1 7 0 t3\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 7\nready\nreg 1 i 5\n"
    "reg 2 r 3ff8000000000000\nreg 3 s text\nreg 4 x \\00\\01\nreg 5 s any\nreg 6 i 9\nreg 7 i 6\n"
    "reg 1 s five\nstep\nvst\ndbst\nsreset\ndbst\nend",
    /* TypeCheck: column 1 cannot hold the value (r) */
    "new\nop4tab TypeCheck 1 7 0 t3\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 7\nready\nreg 1 i 5\n"
    "reg 2 r 3ff8000000000000\nreg 3 s text\nreg 4 x \\00\\01\nreg 5 s any\nreg 6 i 9\nreg 7 i 6\n"
    "reg 1 r 3ff8000000000000\nstep\nvst\ndbst\nsreset\ndbst\nend",
    /* TypeCheck: column 2 cannot hold the value (s) */
    "new\nop4tab TypeCheck 1 7 0 t3\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 7\nready\nreg 1 i 5\n"
    "reg 2 r 3ff8000000000000\nreg 3 s text\nreg 4 x \\00\\01\nreg 5 s any\nreg 6 i 9\nreg 7 i 6\nreg 2 s x\n"
    "step\nvst\ndbst\nsreset\ndbst\nend",
    /* TypeCheck: column 2 cannot hold the value (x) */
    "new\nop4tab TypeCheck 1 7 0 t3\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 7\nready\nreg 1 i 5\n"
    "reg 2 r 3ff8000000000000\nreg 3 s text\nreg 4 x \\00\\01\nreg 5 s any\nreg 6 i 9\nreg 7 i 6\n"
    "reg 2 x \\31\nstep\nvst\ndbst\nsreset\ndbst\nend",
    /* TypeCheck: column 3 cannot hold the value (x) */
    "new\nop4tab TypeCheck 1 7 0 t3\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 7\nready\nreg 1 i 5\n"
    "reg 2 r 3ff8000000000000\nreg 3 s text\nreg 4 x \\00\\01\nreg 5 s any\nreg 6 i 9\nreg 7 i 6\n"
    "reg 3 x \\41\nstep\nvst\ndbst\nsreset\ndbst\nend",
    /* TypeCheck: column 4 cannot hold the value (s) */
    "new\nop4tab TypeCheck 1 7 0 t3\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 7\nready\nreg 1 i 5\n"
    "reg 2 r 3ff8000000000000\nreg 3 s text\nreg 4 x \\00\\01\nreg 5 s any\nreg 6 i 9\nreg 7 i 6\n"
    "reg 4 s text\nstep\nvst\ndbst\nsreset\ndbst\nend",
    /* TypeCheck: column 4 cannot hold the value (i) */
    "new\nop4tab TypeCheck 1 7 0 t3\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 7\nready\nreg 1 i 5\n"
    "reg 2 r 3ff8000000000000\nreg 3 s text\nreg 4 x \\00\\01\nreg 5 s any\nreg 6 i 9\nreg 7 i 6\nreg 4 i 1\n"
    "step\nvst\ndbst\nsreset\ndbst\nend",
    /* TypeCheck: column 6 cannot hold the value (r) */
    "new\nop4tab TypeCheck 1 7 0 t3\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 7\nready\nreg 1 i 5\n"
    "reg 2 r 3ff8000000000000\nreg 3 s text\nreg 4 x \\00\\01\nreg 5 s any\nreg 6 i 9\nreg 7 i 6\n"
    "reg 6 r 3ff8000000000000\nstep\nvst\ndbst\nsreset\ndbst\nend",
    /* TypeCheck: column 7 cannot hold the value (s) */
    "new\nop4tab TypeCheck 1 7 0 t3\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 7\nready\nreg 1 i 5\n"
    "reg 2 r 3ff8000000000000\nreg 3 s text\nreg 4 x \\00\\01\nreg 5 s any\nreg 6 i 9\nreg 7 i 6\n"
    "reg 7 s gen\nstep\nvst\ndbst\nsreset\ndbst\nend",
    /* TypeCheck: column 1 cannot hold the value (x) */
    "new\nop4tab TypeCheck 1 7 0 t3\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 7\nready\nreg 1 i 5\n"
    "reg 2 r 3ff8000000000000\nreg 3 s text\nreg 4 x \\00\\01\nreg 5 s any\nreg 6 i 9\nreg 7 i 6\n"
    "reg 1 x \\35\nstep\nvst\ndbst\nsreset\ndbst\nend",
    /* TypeCheck that fails, with saved SQL: the constraint code is returned */
    "new\nsetsql 129 8 select 1\nop4tab TypeCheck 1 7 1 t3\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 7\n"
    "ready\nreg 1 i 5\nreg 2 r 3ff8000000000000\nreg 3 s text\nreg 4 x \\00\\01\nreg 5 s any\nreg 6 i 9\n"
    "reg 7 i 6\nreg 7 s skipped\nreg 6 s x\nstep\nvst\ndbst\nend",
    /* TypeCheck that fails when its message cannot be allocated: out of memory, not the constraint */
    "new\nop4tab TypeCheck 1 7 0 t3\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 7\nready\nreg 1 i 5\n"
    "reg 2 r 3ff8000000000000\nreg 3 s text\nreg 4 x \\00\\01\nreg 5 s any\nreg 6 i 9\nreg 7 i 6\n"
    "reg 1 s five\nheaplimit 1\nstep\nheaplimit 0\nvst\ndbst\ncounter 4\nsreset\ndbst\nend",
    /* sqlite3_reset of a failed statement whose message the connection cannot copy */
    "new\nop Integer 1 1 0\n"
    "op4 Halt 19 2 0 0 a message longer than any other: the connection must allocate to take it long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-\n"
    "op Halt 0 0 0\nset nMem 1\nready\nstep\nvst\nheaplimit 1\nsreset\nheaplimit 0\nst\nvst\ndbst\nend",
    /* sqlite3_finalize of a failed statement whose message the connection cannot copy */
    "new\nop Integer 1 1 0\n"
    "op4 Halt 19 2 0 0 a message longer than any other: the connection must allocate to take it long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long-long- again\n"
    "op Halt 0 0 0\nset nMem 1\nready\nstep\nvst\nheaplimit 1\nend 1",
    /* sqlite3_reset after an allocation failed outside of a step: out of memory, and the connection recovers */
    "new\nop Integer 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\nstep\noom\nst\nsreset\nst\n"
    "dbst\nstep\nsreset\nend",
    /* sqlite3_finalize after an allocation failed outside of a step */
    "new\nop Integer 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\nstep\noom\nst\nend 1",
    /* a step that starts after an allocation failed: a mismatch is reported as out of memory */
    "new\nop MustBeInt 1 0 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\nreg 1 s x\noom\nstep\n"
    "st\nvst\ndbst\nsreset\ndbst\nend",
    /* Affinity over a range of registers */
    "new\nop4 Affinity 1 5 0 0 ABCDE\nop4 Affinity 6 5 0 0 EEEEE\nop4 Affinity 11 4 0 0 DCBB\n"
    "op4 Affinity 15 1 0 0 E\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 16\nready\nreg 1 s 12\nreg 2 i 12\n"
    "reg 3 s 12\nreg 4 s 12.0\nreg 5 s 12\nreg 6 i 7\nreg 7 i 281474976710656\nreg 8 s 9\nreg 9 s 1.5\n"
    "reg 10 n\nreg 11 r 4008000000000000\nreg 12 s 0x10\nreg 13 r 3ff8000000000000\nreg 14 x \\31\n"
    "reg 15 i -140737488355329\nreg 16 s 3\nstep\nregs 1 16\nend",
    /* MakeRecord: with affinities, without, and of every kind of value */
    "new\nop4 MakeRecord 1 6 10 0 BDEACA\nop MakeRecord 1 6 11\nop MakeRecord 7 1 12\nop MakeRecord 12 1 13\n"
    "op4 MakeRecord 8 2 14 0 EE\nop MakeRecord 8 2 14\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 14\n"
    "ready\nreg 1 i 300\nreg 2 s 17\nreg 3 i 2\nreg 4 n\nreg 5 s 1.5\nreg 6 z 5\nreg 7 s ^\nreg 8 i 1\n"
    "reg 9 i 0\nreg 10 s x\nreg 11 s x\nreg 12 s x\nreg 13 s x\nreg 14 s x\nstep\nregs 1 14\nend",
    /* MakeRecord in a UTF-16 database, and of a record past the length limit */
    "new\nenc 3\nop4 MakeRecord 1 2 3 0 BB\nop ResultRow 1 0 0\nop MakeRecord 1 2 4\nop ResultRow 1 0 0\n"
    "op Halt 0 0 0\nset nMem 4\nready\nreg 1 i 12\nreg 2 s ab\nreg 3 s x\nstep\nregs 1 3\nlimitlen 6\nstep\n"
    "vst\ndbst\nend",
    /* an interrupt stops the statement at its next step, and at the bottom of a loop */
    "new\nop Integer 4 1 0\nop AddImm 2 1 0\nop ResultRow 1 0 0\nop DecrJumpZero 1 7 0\nop Goto 0 2 0\n"
    "op Noop 0 0 0\nop Halt 0 0 0\nset nMem 2\nready\nreg 2 i 0\ninterrupt 1\nstep\nregs 1 2\ninterrupt 1\n"
    "step\nvst\ndbst\ninterrupt 1\nstep\nvst\ndbst\ncounter 4\nsreset\ndbst\nend",
    /* an interrupt raised while the statement runs is seen at the next jump back */
    "new\nop Integer 9 1 0\nop AddImm 2 1 0\nop DecrJumpZero 1 6 0\nop Goto 0 2 0\nop Halt 0 0 0\n"
    "op ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 2\nready\nreg 2 i 0\nprogress 1 2 1\nstep\nvst\ndbst\n"
    "counter 4\nsreset\ndbst\nend",
    /* the progress handler is called every N instructions, at a jump back or when the step returns */
    "new\nop Integer 4 1 0\nop AddImm 2 1 0\nop ResultRow 1 0 0\nop DecrJumpZero 1 7 0\nop Goto 0 2 0\n"
    "op Noop 0 0 0\nop Halt 0 0 0\nset nMem 2\nready\nreg 2 i 0\nprogress 3 0\nstep\ncounter 4\nstep\n"
    "counter 4\nstep\nstep\ncounter 4\nstep\nvst\ncounter 4\nprogress 0 0\nsreset\nstep\ncounter 4\nend",
    /* the progress handler interrupts: at a jump back */
    "new\nop Integer 9 1 0\nop AddImm 2 1 0\nop DecrJumpZero 1 5 0\nop Goto 0 2 0\nop ResultRow 1 0 0\n"
    "op Halt 0 0 0\nset nMem 2\nready\nreg 2 i 0\nprogress 4 3\nstep\nvst\ndbst\ncounter 4\nsreset\ndbst\nend",
    /* the progress handler interrupts as a step returns a row, and as it returns done */
    "new\nop Integer 9 1 0\nop AddImm 2 1 0\nop ResultRow 1 0 0\nop Integer 9 1 0\nop Halt 0 0 0\n"
    "set nMem 2\nready\nreg 2 i 0\nprogress 2 1\nstep\nvst\ndbst\ncounter 4\nsreset\nprogress 5 1\nstep\n"
    "step\nvst\ndbst\ncounter 4\nsreset\ndbst\nend",
    /* the progress handler with saved SQL, a period of 1, and steps counted from the statement's counter */
    "new\nsetsql 129 8 select 1\nop Integer 4 1 0\nop AddImm 2 1 0\nop ResultRow 1 0 0\n"
    "op DecrJumpZero 1 7 0\nop Goto 0 2 0\nop Noop 0 0 0\nop Halt 0 0 0\nset nMem 2\nready\nreg 2 i 0\nstep\n"
    "counter 4\nprogress 5 0\nstep\ncounter 4\nstep\ncounter 4\nprogress 1 4\nstep\nvst\ndbst\ncounter 4\nend",
    /* a failed allocation seen by ResultRow: the statement fails with SQLITE_NOMEM */
    "new\nop Integer 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\noom\nstep\nvst\ndbst\n"
    "sreset\nvst\ndbst\nstep\nregs 1 1\nend",
    /* a failed allocation with saved SQL: sqlite3_step returns SQLITE_NOMEM */
    "new\nsetsql 129 8 select 1\nop Integer 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "step\noom\nstep\nvst\ndbst\nsreset\ndbst\nend",
    /* a failed allocation while a statement halts with an error */
    "new\nop Integer 1 1 0\nop ResultRow 1 0 0\nop4 Halt 19 2 0 0 a message\nset nMem 1\nready\nstep\noom\n"
    "step\nvst\ndbst\nsreset\ndbst\nend",
    /* a statement whose last result code is SQLITE_NOMEM fails at once */
    "new\nop Integer 1 1 0\nop ResultRow 1 0 0\nop Integer 2 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\n"
    "set nMem 1\nready\nstep\nvset rc 7\nstep\nvst\ndbst\nsreset\ndbst\nend",
    /* Once in a loop of a sub-program runs once in each call of it */
    "new\nsub\nop Integer 3 1 0\nop Integer 0 2 0\nop Once 0 5 0\nop AddImm 2 100 0\nop AddImm 2 1 0\n"
    "op DecrJumpZero 1 8 0\nop Goto 0 3 0\nop MemMax 2 2 0\nop Halt 0 0 0\nset nMem 2\nendsub\n"
    "op4prog Program 1 0 3 0\nop Copy 2 4 0\nop Integer 0 2 0\nop4prog Program 1 0 5 0\nop ResultRow 1 0 0\n"
    "op Halt 0 0 0\nset nMem 5\nready\nreg 2 i 0\nstep\nregs 1 5\nframes\nsreset\nreg 2 i 0\nstep\nregs 1 5\n"
    "end",
    /* a failed allocation in a zero-filled Blob */
    "new\nop Blob 100 2 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 3\nready\nheaplimit 1\nstep\n"
    "heaplimit 0\nvst\ndbst\ncounter 4\nsreset\ndbst\nstep\nregs 1 3\ncounter 4\nend",
    /* a failed allocation in Move of a shared text */
    "new\nop SCopy 1 2 0\nop Move 2 3 1\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 3\nready\n"
    "reg 1 s some text to copy\nheaplimit 1\nstep\nheaplimit 0\nvst\ndbst\ncounter 4\nsreset\ndbst\n"
    "reg 1 s some text to copy\nstep\nregs 1 3\ncounter 4\nend",
    /* a failed allocation in Copy of a text */
    "new\nop Copy 1 2 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 3\nready\nreg 1 s some text to copy\n"
    "heaplimit 1\nstep\nheaplimit 0\nvst\ndbst\ncounter 4\nsreset\ndbst\nreg 1 s some text to copy\nstep\n"
    "regs 1 3\ncounter 4\nend",
    /* a failed allocation in Concat that makes its first operand text */
    "new\nop Concat 1 2 3\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 3\nready\nreg 1 i 12\nreg 2 s ab\n"
    "heaplimit 1\nstep\nheaplimit 0\nvst\ndbst\ncounter 4\nsreset\ndbst\nreg 1 i 12\nreg 2 s ab\nstep\n"
    "regs 1 3\ncounter 4\nend",
    /* a failed allocation in Concat that makes its second operand text */
    "new\nop Concat 2 1 3\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 3\nready\nreg 1 i 12\nreg 2 s ab\n"
    "heaplimit 1\nstep\nheaplimit 0\nvst\ndbst\ncounter 4\nsreset\ndbst\nreg 1 i 12\nreg 2 s ab\nstep\n"
    "regs 1 3\ncounter 4\nend",
    /* a failed allocation in Concat that expands its first operand */
    "new\nop Concat 1 2 3\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 3\nready\nreg 1 z 40\nreg 2 s ab\n"
    "heaplimit 1\nstep\nheaplimit 0\nvst\ndbst\ncounter 4\nsreset\ndbst\nreg 1 z 40\nreg 2 s ab\nstep\n"
    "regs 1 3\ncounter 4\nend",
    /* a failed allocation in Concat that expands its second operand */
    "new\nop Concat 2 1 3\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 3\nready\nreg 1 z 40\nreg 2 s ab\n"
    "heaplimit 1\nstep\nheaplimit 0\nvst\ndbst\ncounter 4\nsreset\ndbst\nreg 1 z 40\nreg 2 s ab\nstep\n"
    "regs 1 3\ncounter 4\nend",
    /* a failed allocation in Concat of two texts */
    "new\nop Concat 1 2 3\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 3\nready\n"
    "reg 1 s abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz\nreg 2 s ab\nheaplimit 1\nstep\n"
    "heaplimit 0\nvst\ndbst\ncounter 4\nsreset\ndbst\n"
    "reg 1 s abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz\nreg 2 s ab\nstep\nregs 1 3\ncounter 4\nend",
    /* a failed allocation in Cast of a zero blob */
    "new\nop Cast 1 66 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 3\nready\nreg 1 z 40\nheaplimit 1\n"
    "step\nheaplimit 0\nvst\ndbst\ncounter 4\nsreset\ndbst\nreg 1 z 40\nstep\nregs 1 3\ncounter 4\nend",
    /* a failed allocation in Cast of an integer to text */
    "new\nop Cast 1 66 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 3\nready\nreg 1 i 12\nheaplimit 1\n"
    "step\nheaplimit 0\nvst\ndbst\ncounter 4\nsreset\ndbst\nreg 1 i 12\nstep\nregs 1 3\ncounter 4\nend",
    /* a failed allocation in MakeRecord */
    "new\nop MakeRecord 1 1 2\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 3\nready\n"
    "reg 1 s abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz\nreg 2 s x\nheaplimit 1\nstep\n"
    "heaplimit 0\nvst\ndbst\ncounter 4\nsreset\ndbst\n"
    "reg 1 s abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz\nreg 2 s x\nstep\nregs 1 3\ncounter 4\nend",
    /* a failed allocation in Cast as it changes the encoding of a blob made text */
    "new\nenc 2\nop Cast 1 66 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "reg 1 b abcdefghijklmnopqrstuvwxyz\nheaplimit 1\nstep\nheaplimit 0\nvst\ndbst\ncounter 4\nsreset\ndbst\n"
    "reg 1 b abcdefghijklmnopqrstuvwxyz\nstep\nregs 1 1\ncounter 4\nend",
    /* a failed allocation as arithmetic expands a zero blob: the blob counts as the integer 0 */
    "new\nop Add 1 2 3\nop IfNot 3 5 0\nop Noop 0 0 0\nop Noop 0 0 0\nop ResultRow 1 0 0\nop Halt 0 0 0\n"
    "set nMem 3\nready\nreg 1 i 77\nreg 1 z 40\nreg 2 i 0\nheaplimit 1\nstep\nheaplimit 0\nvst\ndbst\n"
    "counter 4\nend",
    /* a bound text with a destructor: the register shares it and does not own it */
    "new\nop Variable 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nset nVar 1\nready\n"
    "bind 1 d some text\nstep\nregs 1 1\nbindst\nsreset\nbindst\nbind 1 i 5\nbindst\nstep\nregs 1 1\nend",
    /* each result row moves the statement's cache counter on */
    "new\nop Integer 1 1 0\nop ResultRow 1 0 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "cachectr\nstep\ncachectr\nstep\ncachectr\nstep\ncachectr\nsreset\ncachectr\nend",
    /* a comparison with text affinity of a register that is both a number and its text */
    "new\nop Lt 1 3 2\nchp5 66\nop Integer 1 10 0\nop Lt 2 5 1\nchp5 66\nop Integer 1 11 0\n"
    "op ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 11\nready\nreg 1 i 5\nregtext 1\nreg 2 s 10\nreg 10 i 0\n"
    "reg 11 i 0\nstep\nregs 1 2\nregs 10 2\nend",
    /* Null over registers of which one holds a frame: the frame waits for the reset */
    "new\nsub\nop Integer 1 1 0\nop Halt 0 0 0\nset nMem 1\nendsub\nop4prog Program 1 0 2 0\nop Null 0 1 3\n"
    "op ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 3\nready\nstep\nframes\nregs 1 3\nstep\nframes\nend",
    /* the return of a sub-program restores the connection's change count and last rowid, and the cursor count */
    "new\nsub\nop Integer 1 1 0\nop Halt 0 0 0\nset nMem 1\nendsub\nop4prog Program 1 0 2 0\n"
    "op ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 2\nset nTab 2\nready\nreg 2 s a text the frame replaces\n"
    "setchanges 5\nlastrowid 42\ndbst\nframes\nstep\ndbst\nvst\nframes\nlastrowid\nlastrowid 0\nend",
    /* Program runs a sub-program in a frame: Param, MemMax in the main program, Once, and the return of Halt */
    "new\nsub\nop Param 0 1 0\nop Param 1 2 0\nop Add 1 2 3\nop MemMax 2 3 0\nop Once 0 7 0\n"
    "op AddImm 4 1 0\nop FkCounter 0 1 0\nop Halt 0 0 0\nset nMem 4\nendsub\nop Integer 0 2 0\n"
    "op Integer 5 3 0\nop Integer 7 4 0\nop4prog Program 3 10 5 0\nop AddImm 3 1 0\nop IfPos 6 4 1\n"
    "op ResultRow 1 0 0\nop Halt 0 0 0\nop Noop 0 0 0\nop Integer 99 7 0\nop Halt 0 0 0\nset nMem 7\nready\n"
    "reg 6 i 2\nframes\nstep\nregs 1 7\nframes\nvst\ndbst\ncounter 4\nstep\nvst\ndbst\nframes\nsreset\n"
    "frames\nstep\nregs 1 7\nend",
    /* a row returned from inside a sub-program; the statement is reset while the frame is live */
    "new\nsub\nop Param 0 1 0\nop AddImm 1 1 0\nop ResultRow 1 0 0\nop ResetCount 0 0 0\nop Halt 0 0 0\n"
    "set nMem 2\nset nTab 2\nendsub\nop Integer 40 1 0\nop4prog Program 1 0 2 0\nop ResultRow 1 0 0\n"
    "op Halt 0 0 0\nset nMem 3\nready\nstart\nvset nChange 3\nstep\nframes\nregs 1 2\nvst\ndbst\nstep\n"
    "frames\nregs 1 3\nvst\ndbst\nsreset\nframes\nstep\nframes\nvset nChange 5\nsreset\nframes\nvst\ndbst\n"
    "step\nframes\nstep\nframes\nend",
    /* Halt with OE_Ignore in a sub-program jumps to the P2 of its Program; an error halts the statement */
    "new\nsub\nop Param 0 1 0\nop IfNot 1 4 0\nop Halt 0 4 0\nop4 Halt 19 2 0 0 raised\nchp5 3\nset nMem 1\n"
    "endsub\nop Integer 1 1 0\nop4prog Program 1 5 2 0\nop Integer 1 3 0\nop Goto 0 6 0\nop Integer 2 3 0\n"
    "op ResultRow 1 0 0\nop Integer 0 1 0\nop4prog Program 1 0 2 0\nop Halt 0 0 0\nset nMem 3\nready\nstep\n"
    "regs 1 3\nframes\nstep\nvst\ndbst\nframes\nsreset\nframes\nend",
    /* a sub-program that runs another: two frames, a row from the inner one, and a reset there */
    "new\nsub\nop Param 0 1 0\nop AddImm 1 1 0\nop MemMax 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\n"
    "set nMem 1\nendsub\nsub\nop Param 0 1 0\nop AddImm 1 10 0\nop4prog Program 1 0 2 0\nchp5 1\n"
    "op Once 0 6 0\nop AddImm 3 1 0\nop Halt 0 0 0\nset nMem 3\nendsub\nsubtoken 0 3\nsubtoken 1 4\n"
    "op Integer 5 1 0\nop4prog Program 1 0 2 1\nop4prog Program 1 0 3 1\nop ResultRow 1 0 0\nop Halt 0 0 0\n"
    "set nMem 3\nready\nstep\nframes\nregs 1 1\nstep\nframes\nstep\nframes\nregs 1 3\nsreset\nframes\nstep\n"
    "frames\nsreset\nframes\nstep\nstep\nframes\nend",
    /* a Program whose token is already running is skipped when P5 is set */
    "new\nsub\nop Param 0 1 0\nop AddImm 1 1 0\nop MemMax 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\n"
    "set nMem 1\nendsub\nsub\nop Param 0 1 0\nop AddImm 1 10 0\nop4prog Program 1 0 2 0\nchp5 1\n"
    "op Once 0 6 0\nop AddImm 3 1 0\nop Halt 0 0 0\nset nMem 3\nendsub\nsubtoken 0 3\nsubtoken 1 4\n"
    "subtoken 0 7\nsubtoken 1 7\nop Integer 5 1 0\nop4prog Program 1 0 2 1\nchp5 1\nop ResultRow 1 0 0\n"
    "op Halt 0 0 0\nset nMem 2\nready\nstep\nframes\nregs 1 2\nstep\nend",
    /* too many levels of trigger recursion (limit 1) */
    "new\nsub\nop Param 0 1 0\nop AddImm 1 1 0\nop MemMax 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\n"
    "set nMem 1\nendsub\nsub\nop Param 0 1 0\nop AddImm 1 10 0\nop4prog Program 1 0 2 0\nchp5 1\n"
    "op Once 0 6 0\nop AddImm 3 1 0\nop Halt 0 0 0\nset nMem 3\nendsub\nsubtoken 0 3\nsubtoken 1 4\n"
    "op Integer 5 1 0\nop4prog Program 1 0 2 1\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 2\nready\n"
    "triggerdepth 1\nstep\nframes\nvst\ndbst\nsreset\nframes\ndbst\nend",
    /* too many levels of trigger recursion (limit 0) */
    "new\nsub\nop Param 0 1 0\nop AddImm 1 1 0\nop MemMax 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\n"
    "set nMem 1\nendsub\nsub\nop Param 0 1 0\nop AddImm 1 10 0\nop4prog Program 1 0 2 0\nchp5 1\n"
    "op Once 0 6 0\nop AddImm 3 1 0\nop Halt 0 0 0\nset nMem 3\nendsub\nsubtoken 0 3\nsubtoken 1 4\n"
    "op Integer 5 1 0\nop4prog Program 1 0 2 1\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 2\nready\n"
    "triggerdepth 0\nstep\nframes\nvst\ndbst\nsreset\nframes\ndbst\nend",
    /* too many levels of trigger recursion (limit 2) */
    "new\nsub\nop Param 0 1 0\nop AddImm 1 1 0\nop MemMax 1 1 0\nop ResultRow 1 0 0\nop Halt 0 0 0\n"
    "set nMem 1\nendsub\nsub\nop Param 0 1 0\nop AddImm 1 10 0\nop4prog Program 1 0 2 0\nchp5 1\n"
    "op Once 0 6 0\nop AddImm 3 1 0\nop Halt 0 0 0\nset nMem 3\nendsub\nsubtoken 0 3\nsubtoken 1 4\n"
    "op Integer 5 1 0\nop4prog Program 1 0 2 1\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 2\nready\n"
    "triggerdepth 2\nstep\nframes\nvst\ndbst\nsreset\nframes\ndbst\nend",
    /* a failed allocation of a frame */
    "new\nsub\nop Param 0 1 0\nop Param 1 2 0\nop Add 1 2 3\nop MemMax 2 3 0\nop Once 0 7 0\n"
    "op AddImm 4 1 0\nop FkCounter 0 1 0\nop Halt 0 0 0\nset nMem 4\nendsub\nop Integer 5 3 0\n"
    "op Integer 7 4 0\nop4prog Program 3 0 5 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 6\nready\n"
    "heaplimit 100\nstep\nheaplimit 0\nvst\ndbst\nframes\nsreset\ndbst\nstep\nframes\nregs 3 3\nend",
    /* the progress handler interrupts at a Gosub */
    "new\nop Integer 0 2 0\nop Gosub 1 5 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nop AddImm 2 1 0\n"
    "op Return 1 0 0\nset nMem 2\nready\nprogress 1 1\nstep\nvst\ndbst\ncounter 4\nsreset\nprogress 0 0\n"
    "step\nregs 1 2\ncounter 4\nend",
    /* the progress handler interrupts as a sub-program is entered; its frame is undone */
    "new\nsub\nop Integer 1 1 0\nop Halt 0 0 0\nset nMem 1\nendsub\nop Integer 3 1 0\n"
    "op4prog Program 1 0 2 0\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 2\nready\nprogress 1 1\nstep\nvst\n"
    "dbst\ncounter 4\nframes\nsreset\nprogress 0 0\nstep\nregs 1 2\nframes\ncounter 4\nend",
    /* a progress handler that interrupts at a jump back is not called again as the step returns */
    "new\nop Integer 9 1 0\nop AddImm 2 1 0\nop DecrJumpZero 1 5 0\nop Goto 0 2 0\nop ResultRow 1 0 0\n"
    "op Halt 0 0 0\nset nMem 2\nready\nreg 2 i 0\nprogress 1 1\nstep\nvst\ncounter 4\nend",
    /* a register that holds a frame is overwritten: the frame waits for the reset, and a new one is made */
    "new\nsub\nop Integer 1 1 0\nop Halt 0 0 0\nset nMem 1\nendsub\nop4prog Program 1 0 2 0\n"
    "op Integer 7 2 0\nop IfPos 3 1 1\nop ResultRow 1 0 0\nop Halt 0 0 0\nset nMem 3\nready\nreg 3 i 1\n"
    "step\nframes\nregs 1 3\nstep\nframes\nsreset\nframes\nreg 3 i 0\nstep\nframes\nend",
    /* resolving a label of a large program checks for an interrupt */
    "new\nlabels 250\ninterrupt 1\nresolve -1\npst\nst\ninterrupt 0\nprogress 2 0\nlabels 100\nresolve -300\n"
    "pst\nst\nend",
    /* resolving a label of a large program calls the progress handler, which can interrupt the compilation */
    "new\nprogress 2 2\nlabels 250\nresolve -1\npst\nlabels 100\nresolve -300\npst\nlabels 100\n"
    "resolve -400\npst\nlabels 100\nresolve -500\npst\nlabels 5\nresolve -551\npst\nlabels 100\n"
    "resolve -600\npst\nst\nend",
    /* the label table is checked as it passes each hundred labels, not below a hundred */
    "new\nprogress 1 0\nlabels 50\nresolve -1\npst\nlabels 30\nresolve -70\npst\nlabels 15\nresolve -91\n"
    "pst\nlabels 20\nresolve -110\npst\nlabels 90\nresolve -200\npst\nst\nend",
    /* OpenPseudo and Column: a column of every serial type, read in order, then again after the row was returned */
    "new\nset nTab 1\nop MakeRecord 1 17 18\nop OpenPseudo 0 18 17\nop Column 0 0 19\nop Column 0 1 20\n"
    "op Column 0 2 21\nop Column 0 3 22\nop Column 0 4 23\nop Column 0 5 24\nop Column 0 6 25\n"
    "op Column 0 7 26\nop Column 0 8 27\nop Column 0 9 28\nop Column 0 10 29\nop Column 0 11 30\n"
    "op Column 0 12 31\nop Column 0 13 32\nop Column 0 14 33\nop Column 0 15 34\nop Column 0 16 35\n"
    "op ResultRow 19 17 0\nop Column 0 16 36\nop Column 0 3 37\nop Column 0 12 38\nop Column 0 0 39\n"
    "op ResultRow 36 4 0\nop Halt 0 0 0\nset nMem 39\nready\nreg 1 n\nreg 2 i 0\nreg 3 i 1\nreg 4 i -128\n"
    "reg 5 i 32767\nreg 6 i -8388608\nreg 7 i 2147483647\nreg 8 i -140737488355328\n"
    "reg 9 i 9223372036854775807\nreg 10 r 400921fb54442d18\nreg 11 s text\nreg 12 b blob\n"
    "reg 13 s tttttttttttttttttttttttttttttttttttttttttttttttttttttttttttt\nreg 14 t ~\nreg 15 x ~\n"
    "reg 16 z 5\nreg 17 i 300\nreg 18 x ~\nregs 1 17\nstep\nregs 18 18\ncsr 0\nstep\nregs 36 4\ncsr 0\nstep\n"
    "vst\nend",
    /* a record that ends with a zero blob is short by its zeros in the register: corrupt past its other columns */
    "new\nset nTab 1\nop MakeRecord 1 2 3\nop OpenPseudo 0 3 2\nop Column 0 0 4\nop ResultRow 4 1 0\n"
    "op Column 0 1 5\nop ResultRow 5 1 0\nop Halt 0 0 0\nset nMem 5\nready\nreg 1 i 500\nreg 2 z 5\n"
    "reg 3 x ~\nstep\nregs 3 2\ncsr 0\nstep\nvst\ndbst\nend",
    /* Column in a UTF-16 database: text keeps the bytes of the record */
    "new\nenc 2\nset nTab 1\nop MakeRecord 1 2 3\nop OpenPseudo 0 3 2\nop Column 0 1 4\nop Column 0 0 5\n"
    "op ResultRow 4 2 0\nop Halt 0 0 0\nset nMem 5\nready\nreg 1 s ab\nreg 2 b cd\nreg 3 x ~\nstep\n"
    "regs 3 3\ncsr 0\nend",
    /* Column parses the header as far as it needs: a later column, an earlier one from what is parsed, the rest */
    "new\nset nTab 1\nop MakeRecord 1 5 6\nop OpenPseudo 0 6 5\nop Column 0 1 7\nop4int IsType 0 6 1 0\n"
    "chp5 4\nop Integer 1 12 0\nop4int IsType 0 8 3 2\nchp5 2\nop Integer 1 13 0\nop Column 0 3 8\n"
    "op4int IsType 0 11 3 2\nchp5 2\nop Integer 1 14 0\nop Column 0 0 9\nop Column 0 4 10\nop Column 0 2 11\n"
    "op ResultRow 7 8 0\nop Halt 0 0 0\nset nMem 14\nready\nreg 1 i 300\nreg 2 s two\nreg 3 n\nreg 4 b four\n"
    "reg 5 r 400921fb54442d18\nstep\nregs 7 8\ncsr 0\nend",
    /* Column of a record with fewer columns than the cursor: NULL, or the P4 value, once the header is parsed */
    "new\nset nTab 1\nop MakeRecord 1 3 4\nop OpenPseudo 0 4 6\nop RowSetAdd 9 1 0\nop Column 0 5 5\n"
    "op4mem Column 0 4 6 s dflt\nop Column 0 1 7\nop4mem Column 0 3 8 i 42\nop Column 0 2 9\n"
    "op4mem Column 0 5 10 r 4004000000000000\nop ResultRow 5 6 0\nop Halt 0 0 0\nset nMem 10\nready\n"
    "reg 1 i 1\nreg 2 s two\nreg 3 i 3\nreg 5 s was5\nreg 6 s was6\nreg 8 s was8\nstep\nregs 5 6\ncsr 0\nend",
    /* a record of more than 126 columns: its header size takes two bytes */
    "new\nset nTab 1\nop Null 0 1 129\nop Integer 77 130 0\nop MakeRecord 1 130 131\n"
    "op OpenPseudo 0 131 130\nop Column 0 129 132\nop Column 0 0 133\nop Column 0 128 134\n"
    "op ResultRow 132 3 0\nop Halt 0 0 0\nset nMem 134\nready\nstep\nregs 132 3\ncsr 0\nend",
    /* NullRow makes a cursor of NULLs, or empties an open one; IfNullRow; Close */
    "new\nset nTab 3\nop NullRow 1 0 0\nop4mem Column 1 0 2 s dflt\nop IfNullRow 1 5 3\nop Integer 99 4 0\n"
    "op IfNullRow 2 7 5\nop Integer 1 6 0\nop OpenPseudo 0 7 2\nop Column 0 0 8\nop ResultRow 2 7 0\n"
    "op Column 0 1 9\nop Copy 11 7 0\nop Column 0 1 12\nop NullRow 0 0 0\nop Column 0 1 13\nop Close 1 0 0\n"
    "op Close 2 0 0\nop IfNullRow 1 19 3\nop Integer 5 10 0\nop NullRow 1 0 0\nop NullRow 2 0 0\n"
    "op ResultRow 9 5 0\nop Close 0 0 0\nop Close 1 0 0\nop ResultRow 9 1 0\nop Halt 0 0 0\nset nMem 13\n"
    "ready\nreg 2 s was2\nreg 3 s was3\nreg 5 s was5\nreg 7 x \\03\\01\\09\\2c\nreg 11 x \\03\\08\\01\\37\n"
    "step\nregs 2 7\ncsr 0\ncsr 1\ncsr 2\nstep\nregs 9 5\ncsr 0\ncsr 1\ncsr 2\nstep\ncsr 0\ncsr 1\ncsr 2\n"
    "step\nvst\nend",
    /* Sequence and SequenceTest count on their cursor; opening the cursor again starts from zero */
    "new\nset nTab 2\nop OpenPseudo 0 1 1\nop Sequence 0 2 0\nop Sequence 0 3 0\nop Sequence 0 4 0\n"
    "op SequenceTest 0 7 0\nop Integer 1 5 0\nop OpenPseudo 1 1 1\nop SequenceTest 1 10 0\nop Integer 1 6 0\n"
    "op SequenceTest 1 12 0\nop Integer 1 7 0\nop Sequence 1 8 0\nop ResultRow 2 7 0\nop OpenPseudo 0 1 1\n"
    "op Sequence 0 9 0\nop ResultRow 9 1 0\nop Halt 0 0 0\nset nMem 9\nready\nreg 1 x \\02\\09\n"
    "reg 2 s was2\nstep\nregs 2 7\ncsr 0\ncsr 1\nstep\nregs 9 1\ncsr 0\nend",
    /* a cursor's memory is kept when it is closed, and used again; a larger cursor frees it before it allocates */
    "new\nset nTab 1\nop OpenPseudo 0 1 2\nop ResultRow 1 1 0\nop Close 0 0 0\nop OpenPseudo 0 1 2\n"
    "op OpenPseudo 0 1 1\nop ResultRow 1 1 0\nop OpenPseudo 0 1 6\nop ResultRow 1 1 0\nop OpenPseudo 0 1 40\n"
    "op ResultRow 1 1 0\nop Halt 0 0 0\nset nMem 1\nready\nreg 1 x \\02\\09\nstep\ncsr 0\nheaplimit 1\nstep\n"
    "csr 0\nheaplimit 40\nstep\ncsr 0\nheaplimit 100\nstep\nheaplimit 0\nvst\ndbst\ncounter 4\nend",
    /* a cursor that is as large as it can be within the limit, then one byte more */
    "new\nset nTab 1\nop OpenPseudo 0 1 2\nop ResultRow 1 1 0\nop OpenPseudo 0 1 6\nop ResultRow 1 1 0\n"
    "op Halt 0 0 0\nset nMem 1\nready\nreg 1 x \\02\\09\nstep\nheaplimit 32\nstep\nheaplimit 0\nvst\ndbst\n"
    "sreset\nreg 1 x \\02\\09\nstep\nheaplimit 33\nstep\ncsr 0\nheaplimit 0\nvst\nend",
    /* OpenPseudo that cannot allocate its cursor */
    "new\nset nTab 1\nop OpenPseudo 0 1 2\nop ResultRow 1 1 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "reg 1 x \\02\\09\nheaplimit 1\nstep\nheaplimit 0\nvst\ndbst\ncounter 4\nend",
    /* NullRow that cannot allocate its cursor */
    "new\nset nTab 2\nop Integer 1 1 0\nop NullRow 1 0 0\nop ResultRow 1 1 0\nop Halt 0 0 0\nset nMem 1\n"
    "ready\nheaplimit 1\nstep\nheaplimit 0\nvst\ndbst\ncounter 4\nend",
    /* Column copies text into the register's own buffer if it is large enough, and else allocates one */
    "new\nset nTab 1\nop MakeRecord 5 2 1\nop OpenPseudo 0 1 2\nop ResultRow 6 1 0\nop Column 0 0 2\n"
    "op Column 0 1 3\nop ResultRow 2 2 0\nop Column 0 0 4\nop ResultRow 4 1 0\nop Halt 0 0 0\nset nMem 6\n"
    "ready\nreg 5 s abcdefghijklmnopqrstuvwxyz0123456789ABCD\nreg 6 i 7\n"
    "reg 2 s abcdefghijklmnopqrstuvwxyz0123456789ABCD-and-ten-more\nreg 1 x ~\nstep\nheaplimit 1\nstep\n"
    "regs 2 2\nstep\nheaplimit 0\nvst\ndbst\ncounter 4\nend",
    /* Column of text longer than the limit: copied into a buffer that is large enough, too big for a new one */
    "new\nset nTab 1\nop MakeRecord 5 2 1\nop OpenPseudo 0 1 2\nop ResultRow 6 1 0\nop Column 0 0 2\n"
    "op Column 0 1 3\nop ResultRow 2 2 0\nop Column 0 0 4\nop ResultRow 4 1 0\nop Halt 0 0 0\nset nMem 6\n"
    "ready\nreg 5 s abcdefghijklmnopqrstuvwxyz0123456789ABCD\nreg 6 i 7\n"
    "reg 2 s abcdefghijklmnopqrstuvwxyz0123456789ABCD-and-ten-more\nreg 1 x ~\nstep\nlimitlen 39\nstep\n"
    "regs 2 2\nstep\nvst\ndbst\ncounter 4\nsreset\nlimitlen 44\n"
    "reg 5 s abcdefghijklmnopqrstuvwxyz0123456789ABCD\nreg 6 i 7\nstep\nregs 1 1\ncsr 0\nstep\nregs 1 3\n"
    "csr 0\nstep\nregs 1 4\ncsr 0\nend",
    /* a record whose header is longer than the record is corrupt */
    "new\nset nTab 1\nop OpenPseudo 0 1 3\nop Column 0 2 2\nop ResultRow 2 1 0\nop Halt 0 0 0\nset nMem 2\n"
    "ready\nreg 1 x \\05\\01\nreg 2 s was2\nstep\nvst\ndbst\ncounter 4\nend",
    /* a record whose columns end past the record is corrupt */
    "new\nset nTab 1\nop OpenPseudo 0 1 3\nop Column 0 2 2\nop ResultRow 2 1 0\nop Halt 0 0 0\nset nMem 2\n"
    "ready\nreg 1 x \\02\\01\nreg 2 s was2\nstep\nvst\ndbst\ncounter 4\nend",
    /* a record with bytes left after its last column is corrupt */
    "new\nset nTab 1\nop OpenPseudo 0 1 3\nop Column 0 2 2\nop ResultRow 2 1 0\nop Halt 0 0 0\nset nMem 2\n"
    "ready\nreg 1 x \\02\\00\\ff\nreg 2 s was2\nstep\nvst\ndbst\ncounter 4\nend",
    /* a record whose last type ends past its header is corrupt */
    "new\nset nTab 1\nop OpenPseudo 0 1 3\nop Column 0 2 2\nop ResultRow 2 1 0\nop Halt 0 0 0\nset nMem 2\n"
    "ready\nreg 1 x \\02\\81\\00\nreg 2 s was2\nstep\nvst\ndbst\ncounter 4\nend",
    /* a record with a column past the record after a good one is corrupt at that column */
    "new\nset nTab 1\nop OpenPseudo 0 1 3\nop Column 0 1 2\nop ResultRow 2 1 0\nop Halt 0 0 0\nset nMem 2\n"
    "ready\nreg 1 x \\03\\09\\02\\01\nreg 2 s was2\nstep\nvst\ndbst\ncounter 4\nend",
    /* the good columns of a record are read before the corrupt one is reached */
    "new\nset nTab 1\nop OpenPseudo 0 1 3\nop Column 0 0 2\nop ResultRow 2 1 0\nop Column 0 0 3\n"
    "op Column 0 2 4\nop ResultRow 2 1 0\nop Halt 0 0 0\nset nMem 4\nready\nreg 1 x \\04\\09\\08\\02\\01\n"
    "step\nregs 2 1\ncsr 0\nstep\nvst\ndbst\nend",
    /* a record whose header size is zero has no column: NULL or the P4 value, the second time too */
    "new\nset nTab 1\nop OpenPseudo 0 1 3\nop Column 0 1 2\nop4mem Column 0 0 3 i 5\nop Column 0 2 4\n"
    "op ResultRow 2 3 0\nop Halt 0 0 0\nset nMem 4\nready\nreg 1 x \\00\\09\\09\nreg 2 s was2\nreg 4 s was4\n"
    "step\nregs 2 3\ncsr 0\nend",
    /* a corrupt record (header longer than the record) in a program whose Init has a P3: the program goes on from there */
    "new\nset nTab 1\nchp3 0 4\nop OpenPseudo 0 1 3\nop Column 0 0 2\nop Halt 0 0 0\nop Integer 77 3 0\n"
    "op ResultRow 2 2 0\nop Halt 0 0 0\nset nMem 3\nready\nreg 1 x \\05\\01\nreg 2 s was2\nstep\nregs 2 2\n"
    "csr 0\nvst\nstep\nvst\ndbst\nend",
    /* a corrupt record (column past the record) in a program whose Init has a P3: the program goes on from there */
    "new\nset nTab 1\nchp3 0 4\nop OpenPseudo 0 1 3\nop Column 0 0 2\nop Halt 0 0 0\nop Integer 77 3 0\n"
    "op ResultRow 2 2 0\nop Halt 0 0 0\nset nMem 3\nready\nreg 1 x \\02\\01\nreg 2 s was2\nstep\nregs 2 2\n"
    "csr 0\nvst\nstep\nvst\ndbst\nend",
    /* a corrupt record inside a transaction makes the connection read-only for corruption */
    "new\nset nTab 1\nop OpenPseudo 0 1 3\nop Column 0 0 2\nop ResultRow 2 1 0\nop Halt 0 0 0\nset nMem 2\n"
    "ready\nreg 1 x \\02\\01\ndbset autoCommit 0\nstep\nvst\ndbst\nsreset\ndbst\ndbset corruptRO 0\n"
    "dbset autoCommit 1\nend",
    /* a cursor of two columns takes 136 bytes: one byte short of that, it cannot be opened */
    "new\nset nTab 1\nop OpenPseudo 0 1 2\nop ResultRow 1 1 0\nop Halt 0 0 0\nset nMem 1\nready\n"
    "reg 1 x \\02\\09\nheaplimit 136\nstep\nheaplimit 0\nvst\nsreset\nreg 1 x \\02\\09\nheaplimit 137\nstep\n"
    "heaplimit 0\nvst\ncsr 0\nend",
    /* a sub-program has its own cursors: they are closed when it returns, and its caller's are as they were */
    "new\nset nTab 1\nsub\nop IfNullRow 0 8 2\nop Integer 7 1 0\nop MakeRecord 1 1 2\nop OpenPseudo 0 2 1\n"
    "op Column 0 0 1\nop MemMax 5 1 0\nop Halt 0 0 0\nop Integer 100 1 0\nop MemMax 5 1 0\nop Halt 0 0 0\n"
    "set nMem 2\nset nTab 1\nendsub\nop Integer 3 1 0\nop MakeRecord 1 1 2\nop OpenPseudo 0 2 1\n"
    "op Integer 0 5 0\nop4prog Program 6 0 7 0\nop Column 0 0 3\nop ResultRow 3 3 0\nop IfPos 4 5 1\n"
    "op Halt 0 0 0\nset nMem 8\nready\nreg 4 i 1\nstep\nregs 3 3\nframes\ncsr 0\nstep\nregs 3 3\nframes\n"
    "step\nvst\nend",
    /* a sub-program with two cursors that calls another: an error closes the cursors of every frame */
    "new\nset nTab 2\nsub\nop NullRow 0 0 0\nop NullRow 1 0 0\nop OpenPseudo 2 1 4\nop4 Halt 1 2 0 0 stop\n"
    "set nMem 1\nset nTab 3\nendsub\nsub\nop OpenPseudo 1 1 3\nop NullRow 0 0 0\nop4prog Program 1 0 2 0\n"
    "op Halt 0 0 0\nset nMem 2\nset nTab 2\nendsub\nop NullRow 1 0 0\nop OpenPseudo 0 1 2\n"
    "op ResultRow 1 1 0\nop4prog Program 1 0 2 1\nop ResultRow 1 1 0\nop Halt 0 0 0\nset nMem 2\nready\n"
    "reg 1 x \\02\\09\nstep\nframes\ncsr 0\ncsr 1\nstep\nvst\ndbst\nframes\nsreset\nframes\nend",
    /* IsType of a register: every type against every mask (a register counts the masks that do not match) */
    "new\nop4int IsType -1 3 1 0\nchp5 1\nop AddImm 8 1 0\nop4int IsType -1 5 1 0\nchp5 2\nop AddImm 8 2 0\n"
    "op4int IsType -1 7 1 0\nchp5 4\nop AddImm 8 4 0\nop4int IsType -1 9 1 0\nchp5 8\nop AddImm 8 8 0\n"
    "op4int IsType -1 11 1 0\nchp5 16\nop AddImm 8 16 0\nop4int IsType -1 13 1 0\nchp5 0\nop AddImm 8 32 0\n"
    "op4int IsType -1 15 1 0\nchp5 31\nop AddImm 8 31 0\nop4int IsType -1 17 1 0\nchp5 6\nop AddImm 8 6 0\n"
    "op4int IsType -1 19 2 0\nchp5 1\nop AddImm 9 1 0\nop4int IsType -1 21 2 0\nchp5 2\nop AddImm 9 2 0\n"
    "op4int IsType -1 23 2 0\nchp5 4\nop AddImm 9 4 0\nop4int IsType -1 25 2 0\nchp5 8\nop AddImm 9 8 0\n"
    "op4int IsType -1 27 2 0\nchp5 16\nop AddImm 9 16 0\nop4int IsType -1 29 2 0\nchp5 0\nop AddImm 9 32 0\n"
    "op4int IsType -1 31 2 0\nchp5 31\nop AddImm 9 31 0\nop4int IsType -1 33 2 0\nchp5 6\nop AddImm 9 6 0\n"
    "op4int IsType -1 35 3 0\nchp5 1\nop AddImm 10 1 0\nop4int IsType -1 37 3 0\nchp5 2\nop AddImm 10 2 0\n"
    "op4int IsType -1 39 3 0\nchp5 4\nop AddImm 10 4 0\nop4int IsType -1 41 3 0\nchp5 8\nop AddImm 10 8 0\n"
    "op4int IsType -1 43 3 0\nchp5 16\nop AddImm 10 16 0\nop4int IsType -1 45 3 0\nchp5 0\n"
    "op AddImm 10 32 0\nop4int IsType -1 47 3 0\nchp5 31\nop AddImm 10 31 0\nop4int IsType -1 49 3 0\n"
    "chp5 6\nop AddImm 10 6 0\nop4int IsType -1 51 4 0\nchp5 1\nop AddImm 11 1 0\nop4int IsType -1 53 4 0\n"
    "chp5 2\nop AddImm 11 2 0\nop4int IsType -1 55 4 0\nchp5 4\nop AddImm 11 4 0\nop4int IsType -1 57 4 0\n"
    "chp5 8\nop AddImm 11 8 0\nop4int IsType -1 59 4 0\nchp5 16\nop AddImm 11 16 0\nop4int IsType -1 61 4 0\n"
    "chp5 0\nop AddImm 11 32 0\nop4int IsType -1 63 4 0\nchp5 31\nop AddImm 11 31 0\n"
    "op4int IsType -1 65 4 0\nchp5 6\nop AddImm 11 6 0\nop4int IsType -1 67 5 0\nchp5 1\nop AddImm 12 1 0\n"
    "op4int IsType -1 69 5 0\nchp5 2\nop AddImm 12 2 0\nop4int IsType -1 71 5 0\nchp5 4\nop AddImm 12 4 0\n"
    "op4int IsType -1 73 5 0\nchp5 8\nop AddImm 12 8 0\nop4int IsType -1 75 5 0\nchp5 16\nop AddImm 12 16 0\n"
    "op4int IsType -1 77 5 0\nchp5 0\nop AddImm 12 32 0\nop4int IsType -1 79 5 0\nchp5 31\n"
    "op AddImm 12 31 0\nop4int IsType -1 81 5 0\nchp5 6\nop AddImm 12 6 0\nop4int IsType -1 83 6 0\nchp5 1\n"
    "op AddImm 13 1 0\nop4int IsType -1 85 6 0\nchp5 2\nop AddImm 13 2 0\nop4int IsType -1 87 6 0\nchp5 4\n"
    "op AddImm 13 4 0\nop4int IsType -1 89 6 0\nchp5 8\nop AddImm 13 8 0\nop4int IsType -1 91 6 0\nchp5 16\n"
    "op AddImm 13 16 0\nop4int IsType -1 93 6 0\nchp5 0\nop AddImm 13 32 0\nop4int IsType -1 95 6 0\n"
    "chp5 31\nop AddImm 13 31 0\nop4int IsType -1 97 6 0\nchp5 6\nop AddImm 13 6 0\nop4int IsType -1 99 7 0\n"
    "chp5 1\nop AddImm 14 1 0\nop4int IsType -1 101 7 0\nchp5 2\nop AddImm 14 2 0\nop4int IsType -1 103 7 0\n"
    "chp5 4\nop AddImm 14 4 0\nop4int IsType -1 105 7 0\nchp5 8\nop AddImm 14 8 0\nop4int IsType -1 107 7 0\n"
    "chp5 16\nop AddImm 14 16 0\nop4int IsType -1 109 7 0\nchp5 0\nop AddImm 14 32 0\n"
    "op4int IsType -1 111 7 0\nchp5 31\nop AddImm 14 31 0\nop4int IsType -1 113 7 0\nchp5 6\n"
    "op AddImm 14 6 0\nop ResultRow 8 7 0\nop Halt 0 0 0\nset nMem 14\nready\nreg 1 i 5\n"
    "reg 2 r 400921fb54442d18\nreg 3 s text\nreg 4 b blob\nreg 5 n\nreg 6 z 3\nreg 7 t ~\nreg 8 i 0\n"
    "reg 9 i 0\nreg 10 i 0\nreg 11 i 0\nreg 12 i 0\nreg 13 i 0\nreg 14 i 0\nstep\nregs 8 7\nend",
    /* IsType of a column whose type is parsed: every serial type against every mask */
    "new\nset nTab 2\nop OpenPseudo 0 1 9\nop Column 0 8 2\nop OpenPseudo 1 20 7\nop Column 1 6 21\n"
    "op4int IsType 0 7 0 3\nchp5 1\nop AddImm 3 1 0\nop4int IsType 0 9 0 3\nchp5 2\nop AddImm 3 2 0\n"
    "op4int IsType 0 11 0 3\nchp5 4\nop AddImm 3 4 0\nop4int IsType 0 13 0 3\nchp5 8\nop AddImm 3 8 0\n"
    "op4int IsType 0 15 0 3\nchp5 16\nop AddImm 3 16 0\nop4int IsType 0 17 1 3\nchp5 1\nop AddImm 4 1 0\n"
    "op4int IsType 0 19 1 3\nchp5 2\nop AddImm 4 2 0\nop4int IsType 0 21 1 3\nchp5 4\nop AddImm 4 4 0\n"
    "op4int IsType 0 23 1 3\nchp5 8\nop AddImm 4 8 0\nop4int IsType 0 25 1 3\nchp5 16\nop AddImm 4 16 0\n"
    "op4int IsType 0 27 2 3\nchp5 1\nop AddImm 5 1 0\nop4int IsType 0 29 2 3\nchp5 2\nop AddImm 5 2 0\n"
    "op4int IsType 0 31 2 3\nchp5 4\nop AddImm 5 4 0\nop4int IsType 0 33 2 3\nchp5 8\nop AddImm 5 8 0\n"
    "op4int IsType 0 35 2 3\nchp5 16\nop AddImm 5 16 0\nop4int IsType 0 37 3 3\nchp5 1\nop AddImm 6 1 0\n"
    "op4int IsType 0 39 3 3\nchp5 2\nop AddImm 6 2 0\nop4int IsType 0 41 3 3\nchp5 4\nop AddImm 6 4 0\n"
    "op4int IsType 0 43 3 3\nchp5 8\nop AddImm 6 8 0\nop4int IsType 0 45 3 3\nchp5 16\nop AddImm 6 16 0\n"
    "op4int IsType 0 47 4 3\nchp5 1\nop AddImm 7 1 0\nop4int IsType 0 49 4 3\nchp5 2\nop AddImm 7 2 0\n"
    "op4int IsType 0 51 4 3\nchp5 4\nop AddImm 7 4 0\nop4int IsType 0 53 4 3\nchp5 8\nop AddImm 7 8 0\n"
    "op4int IsType 0 55 4 3\nchp5 16\nop AddImm 7 16 0\nop4int IsType 0 57 5 3\nchp5 1\nop AddImm 8 1 0\n"
    "op4int IsType 0 59 5 3\nchp5 2\nop AddImm 8 2 0\nop4int IsType 0 61 5 3\nchp5 4\nop AddImm 8 4 0\n"
    "op4int IsType 0 63 5 3\nchp5 8\nop AddImm 8 8 0\nop4int IsType 0 65 5 3\nchp5 16\nop AddImm 8 16 0\n"
    "op4int IsType 0 67 6 3\nchp5 1\nop AddImm 9 1 0\nop4int IsType 0 69 6 3\nchp5 2\nop AddImm 9 2 0\n"
    "op4int IsType 0 71 6 3\nchp5 4\nop AddImm 9 4 0\nop4int IsType 0 73 6 3\nchp5 8\nop AddImm 9 8 0\n"
    "op4int IsType 0 75 6 3\nchp5 16\nop AddImm 9 16 0\nop4int IsType 0 77 7 3\nchp5 1\nop AddImm 10 1 0\n"
    "op4int IsType 0 79 7 3\nchp5 2\nop AddImm 10 2 0\nop4int IsType 0 81 7 3\nchp5 4\nop AddImm 10 4 0\n"
    "op4int IsType 0 83 7 3\nchp5 8\nop AddImm 10 8 0\nop4int IsType 0 85 7 3\nchp5 16\nop AddImm 10 16 0\n"
    "op4int IsType 0 87 8 3\nchp5 1\nop AddImm 11 1 0\nop4int IsType 0 89 8 3\nchp5 2\nop AddImm 11 2 0\n"
    "op4int IsType 0 91 8 3\nchp5 4\nop AddImm 11 4 0\nop4int IsType 0 93 8 3\nchp5 8\nop AddImm 11 8 0\n"
    "op4int IsType 0 95 8 3\nchp5 16\nop AddImm 11 16 0\nop4int IsType 1 97 0 3\nchp5 1\nop AddImm 22 1 0\n"
    "op4int IsType 1 99 0 3\nchp5 12\nop AddImm 22 12 0\nop4int IsType 1 101 1 3\nchp5 1\nop AddImm 23 1 0\n"
    "op4int IsType 1 103 1 3\nchp5 12\nop AddImm 23 12 0\nop4int IsType 1 105 2 3\nchp5 1\nop AddImm 24 1 0\n"
    "op4int IsType 1 107 2 3\nchp5 12\nop AddImm 24 12 0\nop4int IsType 1 109 3 3\nchp5 1\nop AddImm 25 1 0\n"
    "op4int IsType 1 111 3 3\nchp5 12\nop AddImm 25 12 0\nop4int IsType 1 113 4 3\nchp5 1\nop AddImm 26 1 0\n"
    "op4int IsType 1 115 4 3\nchp5 12\nop AddImm 26 12 0\nop4int IsType 1 117 5 3\nchp5 1\nop AddImm 27 1 0\n"
    "op4int IsType 1 119 5 3\nchp5 12\nop AddImm 27 12 0\nop4int IsType 1 121 6 3\nchp5 1\nop AddImm 28 1 0\n"
    "op4int IsType 1 123 6 3\nchp5 12\nop AddImm 28 12 0\nop Column 0 8 12\nop Column 0 7 13\n"
    "op ResultRow 2 12 0\nop ResultRow 21 8 0\nop Halt 0 0 0\nset nMem 28\nready\n"
    "reg 1 x \\0a\\00\\01\\08\\09\\07\\0f\\0e\\0a\\0b\\05\\40\\09\\21\\fb\\54\\44\\2d\\18\\61\\62\n"
    "reg 20 x \\08\\02\\03\\04\\05\\06\\0c\\0d\\00\\00\\00\\00\\00\\00\\00\\00\\00\\00\\00\\00\\00\\00\\00\\00\\00\\00\\00\\00\\00\\00\\00\n"
    "reg 3 i 0\nreg 4 i 0\nreg 5 i 0\nreg 6 i 0\nreg 7 i 0\nreg 8 i 0\nreg 9 i 0\nreg 10 i 0\nreg 11 i 0\n"
    "reg 22 i 0\nreg 23 i 0\nreg 24 i 0\nreg 25 i 0\nreg 26 i 0\nreg 27 i 0\nreg 28 i 0\nstep\nregs 2 12\n"
    "csr 0\ncsr 1\nstep\nregs 21 8\nend",
    /* IsType of a column that is not parsed yet takes the type from P4 */
    "new\nset nTab 1\nop OpenPseudo 0 1 9\nop Column 0 1 2\nop4int IsType 0 5 5 1\nchp5 1\nop AddImm 3 1 0\n"
    "op4int IsType 0 7 5 1\nchp5 2\nop AddImm 3 2 0\nop4int IsType 0 9 5 1\nchp5 4\nop AddImm 3 4 0\n"
    "op4int IsType 0 11 5 1\nchp5 8\nop AddImm 3 8 0\nop4int IsType 0 13 5 1\nchp5 16\nop AddImm 3 16 0\n"
    "op4int IsType 0 15 5 2\nchp5 1\nop AddImm 4 1 0\nop4int IsType 0 17 5 2\nchp5 2\nop AddImm 4 2 0\n"
    "op4int IsType 0 19 5 2\nchp5 4\nop AddImm 4 4 0\nop4int IsType 0 21 5 2\nchp5 8\nop AddImm 4 8 0\n"
    "op4int IsType 0 23 5 2\nchp5 16\nop AddImm 4 16 0\nop4int IsType 0 25 5 3\nchp5 1\nop AddImm 5 1 0\n"
    "op4int IsType 0 27 5 3\nchp5 2\nop AddImm 5 2 0\nop4int IsType 0 29 5 3\nchp5 4\nop AddImm 5 4 0\n"
    "op4int IsType 0 31 5 3\nchp5 8\nop AddImm 5 8 0\nop4int IsType 0 33 5 3\nchp5 16\nop AddImm 5 16 0\n"
    "op4int IsType 0 35 5 4\nchp5 1\nop AddImm 6 1 0\nop4int IsType 0 37 5 4\nchp5 2\nop AddImm 6 2 0\n"
    "op4int IsType 0 39 5 4\nchp5 4\nop AddImm 6 4 0\nop4int IsType 0 41 5 4\nchp5 8\nop AddImm 6 8 0\n"
    "op4int IsType 0 43 5 4\nchp5 16\nop AddImm 6 16 0\nop4int IsType 0 45 5 5\nchp5 1\nop AddImm 7 1 0\n"
    "op4int IsType 0 47 5 5\nchp5 2\nop AddImm 7 2 0\nop4int IsType 0 49 5 5\nchp5 4\nop AddImm 7 4 0\n"
    "op4int IsType 0 51 5 5\nchp5 8\nop AddImm 7 8 0\nop4int IsType 0 53 5 5\nchp5 16\nop AddImm 7 16 0\n"
    "op4int IsType 0 55 2 5\nchp5 16\nop AddImm 8 1 0\nop4int IsType 0 57 1 5\nchp5 16\nop AddImm 8 2 0\n"
    "op ResultRow 2 7 0\nop Halt 0 0 0\nset nMem 8\nready\n"
    "reg 1 x \\0a\\00\\01\\08\\09\\07\\0f\\0e\\0a\\0b\\05\\40\\09\\21\\fb\\54\\44\\2d\\18\\61\\62\n"
    "reg 3 i 0\nreg 4 i 0\nreg 5 i 0\nreg 6 i 0\nreg 7 i 0\nreg 8 i 0\nstep\nregs 2 7\ncsr 0\nend",
    /* RowSetAdd and RowSetRead: the values come out once each, smallest first, and the register is then NULL */
    "new\nop RowSetAdd 1 10 0\nop RowSetAdd 1 11 0\nop RowSetAdd 1 12 0\nop RowSetAdd 1 13 0\n"
    "op RowSetAdd 1 14 0\nop RowSetAdd 1 15 0\nop RowSetRead 1 10 2\nop ResultRow 2 1 0\nop Goto 0 7 0\n"
    "op RowSetRead 1 12 2\nop Integer 1 3 0\nop ResultRow 1 3 0\nop RowSetAdd 1 10 0\nop Integer 8 1 0\n"
    "op RowSetAdd 4 11 0\nop ResultRow 1 4 0\nop Halt 0 0 0\nset nMem 15\nready\nreg 10 i 5\nreg 11 i 3\n"
    "reg 12 i 9\nreg 13 i 3\nreg 14 i -1\nreg 15 i 7\nreg 1 s was1\nreg 2 s was2\nreg 3 s was3\nstep\n"
    "regs 1 2\nstep\nregs 2 1\nstep\nregs 2 1\nstep\nregs 2 1\nstep\nregs 2 1\nstep\nregs 1 3\nstep\n"
    "regs 1 4\nstep\nvst\nend",
    /* RowSetTest: a value is found if an earlier set put it in; the last set (-1) adds nothing */
    "new\nop Integer 5 3 0\nop4int RowSetTest 1 4 3 0\nop AddImm 4 1 0\nop Integer 8 3 0\n"
    "op4int RowSetTest 1 7 3 0\nop AddImm 4 2 0\nop Integer 5 3 0\nop4int RowSetTest 1 10 3 1\n"
    "op AddImm 4 4 0\nop Integer 6 3 0\nop4int RowSetTest 1 13 3 1\nop AddImm 4 8 0\nop Integer 6 3 0\n"
    "op4int RowSetTest 1 16 3 1\nop AddImm 4 16 0\nop Integer 6 3 0\nop4int RowSetTest 1 19 3 2\n"
    "op AddImm 4 32 0\nop Integer 8 3 0\nop4int RowSetTest 1 22 3 2\nop AddImm 4 64 0\nop Integer 7 3 0\n"
    "op4int RowSetTest 1 25 3 2\nop AddImm 4 128 0\nop Integer 9 3 0\nop4int RowSetTest 1 28 3 -1\n"
    "op AddImm 4 256 0\nop Integer 9 3 0\nop4int RowSetTest 1 31 3 -1\nop AddImm 4 512 0\nop Integer 5 3 0\n"
    "op4int RowSetTest 1 34 3 -1\nop AddImm 4 1024 0\nop Integer 7 3 0\nop4int RowSetTest 1 37 3 -1\n"
    "op AddImm 4 2048 0\nop Integer 7 3 0\nop4int RowSetTest 1 40 3 3\nop AddImm 4 4096 0\nop Integer 9 3 0\n"
    "op4int RowSetTest 1 43 3 3\nop AddImm 4 8192 0\nop Integer 9 3 0\nop4int RowSetTest 1 46 3 4\n"
    "op AddImm 4 16384 0\nop ResultRow 1 4 0\nop Halt 0 0 0\nset nMem 4\nready\nreg 4 i 0\nreg 1 s was1\n"
    "step\nregs 1 4\nend",
    /* a RowSet of more entries than one chunk holds, added out of order: read back in order */
    "new\nop RowSetAdd 1 3 0\nop AddImm 3 -7 0\nop DecrJumpZero 2 5 0\nop Goto 0 1 0\nop RowSetRead 1 9 4\n"
    "op AddImm 5 1 0\nop Add 4 6 6\nop Goto 0 5 0\nop ResultRow 4 3 0\nop Halt 0 0 0\nset nMem 6\nready\n"
    "reg 2 i 100\nreg 3 i 1000\nreg 5 i 0\nreg 6 i 0\nstep\nregs 1 6\ncounter 4\nend",
    /* RowSetTest over three sets of more entries than one chunk holds */
    "new\nop4int RowSetTest 1 2 3 0\nop AddImm 3 3 0\nop DecrJumpZero 2 5 0\nop Goto 0 1 0\n"
    "op Integer 0 3 0\nop Integer 150 2 0\nop4int RowSetTest 1 9 3 1\nop Goto 0 10 0\nop AddImm 4 1 0\n"
    "op AddImm 3 2 0\nop DecrJumpZero 2 13 0\nop Goto 0 7 0\nop Integer 0 3 0\nop Integer 310 2 0\n"
    "op4int RowSetTest 1 17 3 -1\nop Goto 0 18 0\nop AddImm 5 1 0\nop AddImm 3 1 0\nop DecrJumpZero 2 21 0\n"
    "op Goto 0 15 0\nop ResultRow 4 2 0\nop Halt 0 0 0\nset nMem 5\nready\nreg 2 i 100\nreg 3 i 0\n"
    "reg 4 i 0\nreg 5 i 0\nstep\nregs 1 5\ncounter 4\nend",
    /* a register that holds a RowSet is released when it is written, and when a Column is read into it */
    "new\nset nTab 1\nop RowSetAdd 1 3 0\nop RowSetAdd 2 3 0\nop RowSetAdd 4 3 0\nop ResultRow 1 4 0\n"
    "op Integer 6 1 0\nop OpenPseudo 0 5 1\nop Column 0 0 2\nop Null 0 4 0\nop ResultRow 1 4 0\n"
    "op Halt 0 0 0\nset nMem 5\nready\nreg 3 i 12\nreg 5 x \\02\\09\nstep\nregs 1 4\nheaplimit 1\nstep\n"
    "regs 1 4\nheaplimit 0\nend",
    /* a register that holds a RowSet is moved with it */
    "new\nop RowSetAdd 1 3 0\nop RowSetAdd 1 4 0\nop Move 1 6 1\nop RowSetRead 6 7 7\nop ResultRow 7 1 0\n"
    "op Goto 0 4 0\nop RowSetRead 1 9 7\nop Integer 1 5 0\nop ResultRow 5 3 0\nop Halt 0 0 0\nset nMem 7\n"
    "ready\nreg 3 i 12\nreg 4 i 4\nreg 5 i 0\nstep\nregs 1 1\nregs 6 2\nstep\nregs 6 2\nstep\nregs 5 3\n"
    "regs 1 1\nend",
    /* RowSetRead checks for an interrupt, with a value and without: the progress handler is called, and can stop it */
    "new\nop RowSetAdd 1 3 0\nop RowSetAdd 1 4 0\nop RowSetRead 1 7 2\nop Integer 1 5 0\n"
    "op RowSetRead 1 7 2\nop RowSetRead 1 7 2\nop ResultRow 2 1 0\nop Halt 0 0 0\nset nMem 5\nready\n"
    "reg 3 i 5\nreg 4 i 9\nprogress 1 0\nstep\nregs 1 2\ncounter 4\nsreset\nreg 3 i 5\nreg 4 i 9\n"
    "progress 1 2\nstep\nvst\ndbst\ncounter 4\nend",
    /* RowSetRead of an empty set checks for an interrupt as it jumps: the handler stops it at its seventh step */
    "new\nop RowSetAdd 1 3 0\nop RowSetAdd 1 4 0\nop RowSetRead 1 7 2\nop Integer 1 5 0\n"
    "op RowSetRead 1 7 2\nop RowSetRead 1 7 2\nop ResultRow 2 1 0\nop Halt 0 0 0\nset nMem 5\nready\n"
    "reg 3 i 5\nreg 4 i 9\nprogress 7 1\nstep\nvst\ndbst\ncounter 4\nend",
    /* a register with a buffer of its own gives it back before it holds a RowSet */
    "new\nop RowSetAdd 1 2 0\nop ResultRow 2 1 0\nop Halt 0 0 0\nset nMem 2\nready\n"
    "reg 1 s rrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrr\n"
    "reg 2 i 5\nheaplimit 200\nstep\nheaplimit 0\nvst\nregs 1 2\ncounter 4\nend",
    /* RowSetAdd that cannot allocate its RowSet */
    "new\nop RowSetAdd 1 2 0\nop ResultRow 2 1 0\nop Halt 0 0 0\nset nMem 2\nready\nreg 2 i 5\nheaplimit 1\n"
    "step\nheaplimit 0\nvst\ndbst\ncounter 4\nend",
    /* RowSetAdd that cannot allocate the chunk of its entries: the value is dropped, the next check stops */
    "new\nop RowSetAdd 1 2 0\nop Integer 9 3 0\nop ResultRow 2 1 0\nop Halt 0 0 0\nset nMem 3\nready\n"
    "reg 2 i 5\nheaplimit 100\nstep\nheaplimit 0\nvst\ndbst\ncounter 4\nend",
    /* RowSetTest that cannot allocate its RowSet */
    "new\nop4int RowSetTest 1 3 2 0\nop ResultRow 2 1 0\nop Halt 0 0 0\nset nMem 2\nready\nreg 2 i 5\n"
    "heaplimit 1\nstep\nheaplimit 0\nvst\ndbst\ncounter 4\nend",
    /* RowSetTest that cannot allocate the chunk of its entries: the value is dropped, the next check stops */
    "new\nop4int RowSetTest 1 3 2 0\nop Integer 9 3 0\nop ResultRow 2 1 0\nop Halt 0 0 0\nset nMem 3\nready\n"
    "reg 2 i 5\nheaplimit 100\nstep\nheaplimit 0\nvst\ndbst\ncounter 4\nend",
    /* RowSetTest that cannot allocate the tree of an earlier set does not find its values */
    "new\nop4int RowSetTest 1 2 3 0\nop AddImm 3 1 0\nop DecrJumpZero 2 5 0\nop Goto 0 1 0\n"
    "op ResultRow 3 1 0\nop Integer 5 3 0\nop4int RowSetTest 1 10 3 1\nop ResultRow 3 1 0\nop Halt 0 0 0\n"
    "op ResultRow 3 1 0\nop Halt 0 0 0\nset nMem 3\nready\nreg 2 i 42\nreg 3 i 0\nstep\nregs 2 2\n"
    "heaplimit 100\nstep\nheaplimit 0\nvst\ndbst\nsreset\nreg 2 i 41\nreg 3 i 0\nstep\nheaplimit 100\nstep\n"
    "heaplimit 0\nvst\nregs 3 1\nend",
    /* FilterAdd and Filter: the hash of integers, reals, text, blobs, NULL and several registers; the counters */
    "new\nop Blob 5 1 0\nop Blob 5 2 0\nop Blob 1 18 0\nop4int FilterAdd 1 0 3 1\nop4int FilterAdd 1 0 4 1\n"
    "op4int FilterAdd 1 0 5 1\nop4int FilterAdd 1 0 6 1\nop4int FilterAdd 1 0 7 1\nop4int FilterAdd 1 0 8 1\n"
    "op4int FilterAdd 1 0 9 3\nop4int FilterAdd 1 0 12 2\nop4int FilterAdd 18 0 3 1\n"
    "op4int FilterAdd 18 0 6 1\nop ResultRow 1 2 0\nop4int Filter 1 17 3 1\nop AddImm 19 1 0\n"
    "op4int Filter 1 19 4 1\nop AddImm 19 2 0\nop4int Filter 1 21 5 1\nop AddImm 19 4 0\n"
    "op4int Filter 1 23 6 1\nop AddImm 19 8 0\nop4int Filter 1 25 7 1\nop AddImm 19 16 0\n"
    "op4int Filter 1 27 8 1\nop AddImm 19 32 0\nop4int Filter 1 29 9 3\nop AddImm 19 64 0\n"
    "op4int Filter 1 31 12 2\nop AddImm 19 128 0\nop4int Filter 1 33 14 0\nop AddImm 19 256 0\n"
    "op4int Filter 1 35 13 1\nop AddImm 19 512 0\nop4int Filter 1 37 15 1\nop AddImm 19 1024 0\n"
    "op4int Filter 1 39 16 1\nop AddImm 19 2048 0\nop4int Filter 1 41 17 1\nop AddImm 19 4096 0\n"
    "op4int Filter 2 43 3 1\nop AddImm 20 1 0\nop4int Filter 18 45 6 1\nop AddImm 20 2 0\n"
    "op4int Filter 18 47 4 1\nop AddImm 20 4 0\nop ResultRow 19 2 0\nop Halt 0 0 0\nset nMem 20\nready\n"
    "reg 3 i 5\nreg 4 i -1\nreg 5 r 4034c00000000000\nreg 6 s text\nreg 7 b blob\nreg 8 n\n"
    "reg 9 i 9223372036854775807\nreg 10 i 9223372036854775807\nreg 11 i 9\nreg 12 i 30\nreg 13 i 46\n"
    "reg 14 i 99\nreg 15 i 45\nreg 16 i 6\nreg 17 r c000000000000000\nreg 19 i 0\nreg 20 i 0\nstep\n"
    "regs 1 2\nregs 18 1\ncounter 7\ncounter 8\nstep\nregs 19 2\ncounter 7\ncounter 8\ncounter 4\nsreset\n"
    "counter 7\ncounter 8\nend",
    /* Function: kt_fn's result calls, each into its own register, with the subtype opcodes */
    "new\nop Integer 0 1 0\nop4 String8 0 2 0 0 abc\nfunccall 0 1 20 2 kt_fn 0\nop Integer 1 1 0\n"
    "op4real Real 0 2 0 4004000000000000\nfunccall 0 1 21 2 kt_fn 0\nop Integer 2 1 0\nop Integer 7 2 0\n"
    "funccall 0 1 22 2 kt_fn 0\nop Integer 3 1 0\nop Integer 42 2 0\nfunccall 0 1 23 2 kt_fn 0\n"
    "op Integer 4 1 0\nop4 String8 0 2 0 0 hey\nfunccall 0 1 24 2 kt_fn 0\nop Integer 5 1 0\n"
    "op Integer 1 2 0\nfunccall 0 1 25 2 kt_fn 0\nop Integer 10 1 0\nop Integer 4 2 0\n"
    "funccall 0 1 26 2 kt_fn 0\nop Integer 12 1 0\nop Integer 9 3 0\nop Integer 1 2 0\nop SetSubtype 3 2 0\n"
    "funccall 0 1 27 2 kt_fn 0\nop Integer 14 1 0\nfunccall 0 1 28 2 kt_fn 0\nop Integer 14 1 0\n"
    "funccall 0 1 29 2 kt_fns 0\nop Integer 15 1 0\nop Integer 12345 2 0\nfunccall 0 1 30 2 kt_fn 0\n"
    "op Integer 16 1 0\nop4real Real 0 2 0 4004000000000000\nfunccall 0 1 31 2 kt_fn 0\nop Integer 17 1 0\n"
    "op4i64 Int64 0 2 0 5000000000\nfunccall 0 1 32 2 kt_fn 0\nop Integer 18 1 0\nfunccall 0 1 33 2 kt_fn 0\n"
    "op Integer 19 1 0\nfunccall 0 1 34 2 kt_fn 0\nop Integer 22 1 0\nfunccall 0 1 35 2 kt_fn 0\n"
    "op Integer 25 1 0\nfunccall 0 1 36 2 kt_fn 0\nop Integer 99 1 0\nfunccall 0 1 37 2 kt_fn 0\n"
    "op Integer 11 1 0\nop Integer 300 2 0\nfunccall 0 1 38 2 kt_fns 0\nop Integer 26 1 0\n"
    "funccall 0 1 39 2 kt_fn 0\nop Integer 27 1 0\nfunccall 0 1 40 2 kt_fn 0\nop Integer 0 1 0\n"
    "op Null 0 2 0\nfunccall 0 1 41 2 kt_fn 0\nop Integer 3 1 0\nop Null 0 2 0\nfunccall 0 1 42 2 kt_fn 0\n"
    "op Integer 4 1 0\nop Null 0 2 0\nfunccall 0 1 43 2 kt_fn 0\nop Integer 4 1 0\nop Integer 0 2 0\n"
    "op Blob 0 2 0\nfunccall 0 1 44 2 kt_fn 0\nop Integer 15 1 0\nop Null 0 2 0\nfunccall 0 1 45 2 kt_fn 0\n"
    "op ResultRow 20 26 0\nop GetSubtype 38 46 0\nop GetSubtype 20 47 0\nop Null 0 5 0\n"
    "op SetSubtype 5 38 0\nop GetSubtype 38 48 0\nop Integer 263 5 0\nop SetSubtype 5 38 0\n"
    "op GetSubtype 38 49 0\nop ClrSubtype 38 0 0\nop GetSubtype 38 50 0\nop ResultRow 46 5 0\nop Halt 0 0 0\n"
    "set nMem 50\nready\nstep\nregs 1 3\nregs 20 26\nstep\nregs 46 5\nstep\nvst\ndbst\ndump\nend",
    /* Function in a UTF-16 database: results are in the database's encoding */
    "new\nenc 2\nop Integer 26 1 0\nfunccall 0 1 20 2 kt_fn 0\nop Integer 27 1 0\nfunccall 0 1 21 2 kt_fn 0\n"
    "op Integer 0 1 0\nop4 String8 0 2 0 0 abc\nfunccall 0 1 22 2 kt_fn 0\nop Integer 3 1 0\n"
    "op Integer 42 2 0\nfunccall 0 1 23 2 kt_fn 0\nop Integer 19 1 0\nfunccall 0 1 24 2 kt_fn 0\n"
    "op Integer 22 1 0\nfunccall 0 1 25 2 kt_fn 0\nop Integer 25 1 0\nfunccall 0 1 26 2 kt_fn 0\n"
    "op Integer 15 1 0\nop4 String8 0 2 0 0 abc\nfunccall 0 1 27 2 kt_fn 0\nop Integer 4 1 0\n"
    "op4 String8 0 2 0 0 hey\nfunccall 0 1 28 2 kt_fn 0\nop ResultRow 20 9 0\nop Halt 0 0 0\nset nMem 28\n"
    "ready\nstep\nregs 20 9\nend",
    /* Function fails: sqlite3_result_error */
    "new\nop Integer 6 1 0\nfunccall 0 1 3 2 kt_fn 0\nop ResultRow 3 1 0\nop Halt 0 0 0\nset nMem 3\nready\n"
    "reg 3 s was3\nstep\nregs 3 1\nvst\ndbst\nend",
    /* Function fails: sqlite3_result_error_code with no result */
    "new\nop Integer 7 1 0\nfunccall 0 1 3 2 kt_fn 0\nop ResultRow 3 1 0\nop Halt 0 0 0\nset nMem 3\nready\n"
    "reg 3 s was3\nstep\nregs 3 1\nvst\ndbst\nend",
    /* Function fails: sqlite3_result_error_toobig */
    "new\nop Integer 8 1 0\nfunccall 0 1 3 2 kt_fn 0\nop ResultRow 3 1 0\nop Halt 0 0 0\nset nMem 3\nready\n"
    "reg 3 s was3\nstep\nregs 3 1\nvst\ndbst\nend",
    /* Function fails: sqlite3_result_error_nomem */
    "new\nop Integer 9 1 0\nfunccall 0 1 3 2 kt_fn 0\nop ResultRow 3 1 0\nop Halt 0 0 0\nset nMem 3\nready\n"
    "reg 3 s was3\nstep\nregs 3 1\nvst\ndbst\nend",
    /* Function fails: sqlite3_result_error of seven bytes of a message */
    "new\nop Integer 20 1 0\nfunccall 0 1 3 2 kt_fn 0\nop ResultRow 3 1 0\nop Halt 0 0 0\nset nMem 3\nready\n"
    "reg 3 s was3\nstep\nregs 3 1\nvst\ndbst\nend",
    /* Function fails: sqlite3_result_error, then sqlite3_result_error_code */
    "new\nop Integer 23 1 0\nfunccall 0 1 3 2 kt_fn 0\nop ResultRow 3 1 0\nop Halt 0 0 0\nset nMem 3\nready\n"
    "reg 3 s was3\nstep\nregs 3 1\nvst\ndbst\nend",
    /* Function fails: a result, then sqlite3_result_error_nomem */
    "new\nop Integer 29 1 0\nfunccall 0 1 3 2 kt_fn 0\nop ResultRow 3 1 0\nop Halt 0 0 0\nset nMem 3\nready\n"
    "reg 3 s was3\nstep\nregs 3 1\nvst\ndbst\nend",
    /* Function fails: nothing: sqlite3_result_subtype by a function not declared to */
    "new\nop Integer 11 1 0\nop Integer 5 2 0\nfunccall 0 1 3 2 kt_fn 0\nop ResultRow 3 1 0\nop Halt 0 0 0\n"
    "set nMem 3\nready\nreg 3 s was3\nstep\nregs 3 1\nvst\ndbst\nend",
    /* Function results past the length limit: text, a copied value and a zero blob are too big */
    "new\nop Integer 25 1 0\nfunccall 0 1 3 2 kt_fn 0\nop ResultRow 3 1 0\nop Halt 0 0 0\nset nMem 3\nready\n"
    "limitlen 9\nstep\nregs 3 1\nvst\ndbst\nsreset\nlimitlen 10\nstep\nregs 3 1\nend",
    /* Function result past the length limit (mode 0) */
    "new\nop Integer 0 1 0\nop4 String8 0 2 0 0 0123456789\nop Integer 99 4 0\nlimitlen 9\n"
    "funccall 0 1 3 2 kt_fn 0\nop ResultRow 3 1 0\nop Halt 0 0 0\nset nMem 4\nready\nstep\nregs 3 1\nvst\n"
    "dbst\nend",
    /* Function result past the length limit (mode 10) */
    "new\nop Integer 10 1 0\nop Integer 10 2 0\nop Integer 99 4 0\nlimitlen 9\nfunccall 0 1 3 2 kt_fn 0\n"
    "op ResultRow 3 1 0\nop Halt 0 0 0\nset nMem 4\nready\nstep\nregs 3 1\nvst\ndbst\nend",
    /* Function result past the length limit (mode 3) */
    "new\nop Integer 3 1 0\nop Integer 1234567890 2 0\nop Integer 99 4 0\nlimitlen 9\n"
    "funccall 0 1 3 2 kt_fn 0\nop ResultRow 3 1 0\nop Halt 0 0 0\nset nMem 4\nready\nstep\nregs 3 1\nvst\n"
    "dbst\nend",
    /* PureFunc is called as Function is */
    "new\nop Integer 99 1 0\nop Integer 7 2 0\nfunccall 0 1 3 2 kt_fn 1\nop ResultRow 3 1 0\nop Halt 0 0 0\n"
    "set nMem 3\nready\nstep\nregs 3 1\ndump\nend",
    /* a result too big once it is converted to the database's UTF-16 */
    "new\nenc 2\nop Integer 3 1 0\nop Integer 12345 2 0\nfunccall 0 1 3 2 kt_fn 0\nop ResultRow 3 1 0\n"
    "op Halt 0 0 0\nset nMem 3\nready\nlimitlen 9\nstep\nregs 3 1\nvst\ndbst\nend",
    /* a result that cannot be copied: sqlite3_result_blob out of memory */
    "new\nop Integer 4 1 0\nop4 String8 0 2 0 0 hey\nfunccall 0 1 3 2 kt_fn 0\nop ResultRow 3 1 0\n"
    "op Halt 0 0 0\nset nMem 3\nready\nheaplimit 1\nstep\nheaplimit 0\nregs 3 1\nvst\ndbst\nend",
    /* aux data of argument 1 belongs to its call; of argument -1, to the statement */
    "new\nop Integer 13 1 0\nop Integer 5 2 0\nfunccall 2 1 3 2 kt_fn 0\nop Integer 6 2 0\n"
    "funccall 2 1 4 2 kt_fn 0\nop Integer 21 1 0\nop Integer 7 2 0\nfunccall 0 1 5 2 kt_fn 0\n"
    "op Integer 8 2 0\nfunccall 0 1 6 2 kt_fn 0\nop ResultRow 3 4 0\nop Halt 0 0 0\nset nMem 6\nready\nstep\n"
    "regs 3 4\nauxlist\nstep\nauxlist\nsreset\nauxlist\nend",
    /* sqlite3_set_auxdata over aux data that is there: its destructor runs; another call's is its own */
    "new\nop Integer 2 6 0\nop Integer 28 1 0\nop Integer 5 2 0\nfunccall 2 1 3 2 kt_fn 0\nop Integer 6 2 0\n"
    "funccall 2 1 4 2 kt_fn 0\nop ResultRow 3 2 0\nop DecrJumpZero 6 10 0\nop Goto 0 2 0\nop Halt 0 0 0\n"
    "set nMem 6\nready\nstep\nauxlist\nstep\nauxlist\nstep\nauxlist\nsreset\nauxlist\nend",
    /* aux data of a Function whose constant-argument mask is 0: kept for the next call, or deleted at once */
    "new\nop Integer 3 6 0\nop Integer 13 1 0\nop Integer 5 2 0\nfunccall 0 1 3 2 kt_fn 0\n"
    "op Integer 21 1 0\nop Integer 8 2 0\nfunccall 0 1 4 2 kt_fn 0\nop ResultRow 3 2 0\nop AddImm 2 1 0\n"
    "op DecrJumpZero 6 12 0\nop Goto 0 2 0\nop Halt 0 0 0\nset nMem 6\nready\nstep\nregs 3 2\nauxlist\nstep\n"
    "regs 3 2\nauxlist\nstep\nregs 3 2\nauxlist\nstep\nvst\nauxlist\nsreset\nauxlist\nend",
    /* aux data of a Function whose constant-argument mask is 2: kept for the next call, or deleted at once */
    "new\nop Integer 3 6 0\nop Integer 13 1 0\nop Integer 5 2 0\nfunccall 2 1 3 2 kt_fn 0\n"
    "op Integer 21 1 0\nop Integer 8 2 0\nfunccall 0 1 4 2 kt_fn 0\nop ResultRow 3 2 0\nop AddImm 2 1 0\n"
    "op DecrJumpZero 6 12 0\nop Goto 0 2 0\nop Halt 0 0 0\nset nMem 6\nready\nstep\nregs 3 2\nauxlist\nstep\n"
    "regs 3 2\nauxlist\nstep\nregs 3 2\nauxlist\nstep\nvst\nauxlist\nsreset\nauxlist\nend",
    /* aux data of a Function whose constant-argument mask is 3: kept for the next call, or deleted at once */
    "new\nop Integer 3 6 0\nop Integer 13 1 0\nop Integer 5 2 0\nfunccall 3 1 3 2 kt_fn 0\n"
    "op Integer 21 1 0\nop Integer 8 2 0\nfunccall 0 1 4 2 kt_fn 0\nop ResultRow 3 2 0\nop AddImm 2 1 0\n"
    "op DecrJumpZero 6 12 0\nop Goto 0 2 0\nop Halt 0 0 0\nset nMem 6\nready\nstep\nregs 3 2\nauxlist\nstep\n"
    "regs 3 2\nauxlist\nstep\nregs 3 2\nauxlist\nstep\nvst\nauxlist\nsreset\nauxlist\nend",
    /* aux data that cannot be allocated: its destructor is called at once */
    "new\nop Integer 13 1 0\nop Integer 5 2 0\nfunccall 2 1 3 2 kt_fn 0\nop ResultRow 3 1 0\nop Halt 0 0 0\n"
    "set nMem 3\nready\nheaplimit 1\nstep\nheaplimit 0\nregs 3 1\nvst\ndbst\nauxlist\ncounter 4\nend",
    /* AggStep, AggValue, AggInverse and AggFinal; AggStep becomes AggStep1 when it first runs; a final of no rows */
    "new\nop Null 0 3 0\nop Integer 5 1 0\nop4func AggStep 0 1 3 kt_sum 1\nchp5 1\nop Integer 7 1 0\n"
    "op4func AggStep 0 1 3 kt_sum 1\nchp5 1\nop4func AggValue 3 1 4 kt_sum 1\nop ResultRow 3 2 0\n"
    "op Integer 5 1 0\nop4func AggInverse 1 1 3 kt_sum 1\nchp5 1\nop4func AggValue 3 1 5 kt_sum 1\n"
    "op4func AggFinal 3 1 0 kt_sum 1\nop ResultRow 3 3 0\nop4func AggFinal 6 1 0 kt_sum 1\n"
    "op ResultRow 6 1 0\nop Halt 0 0 0\nset nMem 6\nready\ndump\nstep\nregs 3 2\ndump\nstep\nregs 3 3\nstep\n"
    "regs 6 1\nstep\nvst\nend",
    /* aggregates in a UTF-16 database: a text result is converted */
    "new\nenc 2\nop Null 0 3 0\nop Integer 777 1 0\nop4func AggStep 0 1 3 kt_sum 1\nchp5 1\n"
    "op4func AggValue 0 1 4 kt_sum 1\nop4func AggFinal 3 1 0 kt_sum 1\nop ResultRow 3 2 0\nop Halt 0 0 0\n"
    "set nMem 4\nready\nstep\nregs 3 2\nend",
    /* an aggregate's register released before its final: the final runs then, and the step starts again */
    "new\nop Null 0 3 0\nop Integer 5 1 0\nop4func AggStep 0 1 3 kt_sum 1\nchp5 1\nop ResultRow 3 1 0\n"
    "op Integer 7 1 0\nop Null 0 3 0\nop4func AggStep 0 1 3 kt_sum 1\nchp5 1\n"
    "op4func AggFinal 3 1 0 kt_sum 1\nop ResultRow 3 1 0\nop Integer 7 3 0\nop4func AggStep 0 1 3 kt_sum 1\n"
    "chp5 1\nop ResultRow 3 1 0\nop Halt 0 0 0\nset nMem 3\nready\nstep\nregs 3 1\nstep\nregs 3 1\nstep\n"
    "regs 3 1\nstep\nvst\ncounter 4\nend",
    /* aux data set by an aggregate's step: kept with the step's address */
    "new\nop Null 0 3 0\nop Integer 2 6 0\nop4func AggStep 0 4 3 kt_fn 2\nchp5 2\nop ResultRow 3 1 0\n"
    "op DecrJumpZero 6 7 0\nop Goto 0 3 0\nop Halt 0 0 0\nset nMem 6\nready\nreg 4 i 13\nreg 5 i 9\nstep\n"
    "regs 3 1\nauxlist\nstep\nregs 3 1\nauxlist\nstep\nvst\nend",
    /* an aggregate's step fails, and the statement runs again: the context starts without the error */
    "new\nop Null 0 3 0\nop4func AggStep 0 1 3 kt_sum 1\nchp5 1\nop4func AggFinal 3 1 0 kt_sum 1\n"
    "op ResultRow 3 1 0\nop Halt 0 0 0\nset nMem 3\nready\nreg 1 s err\nstep\nvst\nsreset\nreg 1 i 6\nstep\n"
    "regs 3 1\nvst\nend",
    /* an aggregate's step without a result: sqlite3_result_error_code(0) after a skip leaves the CollSeq's register */
    "new\nop Null 0 3 0\nop Integer 0 6 0\nop4 String8 0 1 0 0 skip\nop4coll CollSeq 6 0 0 BINARY\n"
    "op4func AggStep 0 1 3 kt_sum 1\nchp5 1\nop ResultRow 6 1 0\nop Integer 0 6 0\nop4 String8 0 1 0 0 zero\n"
    "op4coll CollSeq 6 0 0 BINARY\nop4func AggStep 0 1 3 kt_sum 1\nchp5 1\nop Integer 4 1 0\n"
    "op4func AggStep 0 1 3 kt_sum 1\nchp5 1\nop4func AggFinal 3 1 0 kt_sum 1\nop ResultRow 3 4 0\n"
    "op Halt 0 0 0\nset nMem 6\nready\nstep\nregs 6 1\nstep\nregs 3 4\nvst\nend",
    /* a skip, then sqlite3_result_error_code(0) at the same step: the skip is not repeated */
    "new\nop Null 0 3 0\nop4coll CollSeq 6 0 0 BINARY\nop4func AggStep 0 1 3 kt_sum 1\nchp5 1\n"
    "op ResultRow 6 1 0\nop Goto 0 2 0\nset nMem 6\nready\nreg 1 s skip\nstep\nregs 6 1\nreg 1 s zero\nstep\n"
    "regs 6 1\nreg 1 i 5\nstep\nregs 3 1\nend",
    /* AggValue of a register that holds no aggregate: the value function's context sets it NULL */
    "new\nop Integer 5 3 0\nop Integer 9 4 0\nop4func AggValue 3 1 4 kt_sum 1\nop ResultRow 3 2 0\n"
    "op Halt 0 0 0\nset nMem 4\nready\nstep\nregs 3 2\nend",
    /* an aggregate's context in a register that held a long string: the bytes are zeroed */
    "new\nop Null 0 3 0\nop Integer 5 1 0\nop4func AggStep 0 1 3 kt_sum 1\nchp5 1\nop ResultRow 3 1 0\n"
    "op4func AggFinal 3 1 0 kt_sum 1\nop ResultRow 3 1 0\nop Halt 0 0 0\nset nMem 3\nready\n"
    "reg 3 s 0123456789abcdefghijklmnopqrstuvwxyz\nstep\nregs 3 1\nstep\nregs 3 1\nend",
    /* an aggregate whose value and final set no result: NULL */
    "new\nop Null 0 3 0\nop Integer 555 1 0\nop4func AggStep 0 1 3 kt_sum 1\nchp5 1\nop Integer 9 4 0\n"
    "op4func AggValue 3 1 4 kt_sum 1\nop4func AggFinal 3 1 0 kt_sum 1\nop ResultRow 3 2 0\nop Halt 0 0 0\n"
    "set nMem 4\nready\nstep\nregs 3 2\nend",
    /* an aggregate's step fails: sqlite3_result_error */
    "new\nop Null 0 3 0\nop Integer 5 1 0\nop4func AggStep 0 1 3 kt_sum 1\nchp5 1\nop4 String8 0 1 0 0 err\n"
    "op4func AggStep 0 1 3 kt_sum 1\nchp5 1\nop4func AggFinal 3 1 0 kt_sum 1\nop ResultRow 3 1 0\n"
    "op Halt 0 0 0\nset nMem 3\nready\nstep\nregs 3 1\nvst\ndbst\nsreset\nregs 3 1\nend",
    /* an aggregate's step fails: sqlite3_result_error_nomem */
    "new\nop Null 0 3 0\nop Integer 5 1 0\nop4func AggStep 0 1 3 kt_sum 1\nchp5 1\n"
    "op4 String8 0 1 0 0 nomem\nop4func AggStep 0 1 3 kt_sum 1\nchp5 1\nop4func AggFinal 3 1 0 kt_sum 1\n"
    "op ResultRow 3 1 0\nop Halt 0 0 0\nset nMem 3\nready\nstep\nregs 3 1\nvst\ndbst\nsreset\nregs 3 1\nend",
    /* an aggregate's step fails: sqlite3_result_error_code */
    "new\nop Null 0 3 0\nop Integer 5 1 0\nop4func AggStep 0 1 3 kt_sum 1\nchp5 1\nop4 String8 0 1 0 0 code\n"
    "op4func AggStep 0 1 3 kt_sum 1\nchp5 1\nop4func AggFinal 3 1 0 kt_sum 1\nop ResultRow 3 1 0\n"
    "op Halt 0 0 0\nset nMem 3\nready\nstep\nregs 3 1\nvst\ndbst\nsreset\nregs 3 1\nend",
    /* an aggregate's step that skips: the CollSeq before it gets 1 in its register */
    "new\nop Null 0 3 0\nop Integer 0 6 0\nop4 String8 0 1 0 0 skip\nop4coll CollSeq 6 0 0 BINARY\n"
    "op4func AggStep 0 1 3 kt_sum 1\nchp5 1\nop Integer 4 1 0\nop4coll CollSeq 0 0 0 BINARY\n"
    "op4func AggStep 0 1 3 kt_sum 1\nchp5 1\nop4func AggFinal 3 1 0 kt_sum 1\nop ResultRow 3 4 0\n"
    "op Halt 0 0 0\nset nMem 6\nready\nstep\nregs 3 4\nend",
    /* an aggregate's final fails (AggFinal) */
    "new\nop Null 0 3 0\nop Integer 666 1 0\nop4func AggStep 0 1 3 kt_sum 1\nchp5 1\n"
    "op4func AggFinal 3 1 0 kt_sum 1\nop ResultRow 3 2 0\nop Halt 0 0 0\nset nMem 4\nready\nstep\nregs 3 2\n"
    "vst\ndbst\nend",
    /* an aggregate's final fails (AggValue) */
    "new\nop Null 0 3 0\nop Integer 666 1 0\nop4func AggStep 0 1 3 kt_sum 1\nchp5 1\n"
    "op4func AggValue 3 1 4 kt_sum 1\nop ResultRow 3 2 0\nop Halt 0 0 0\nset nMem 4\nready\nstep\nregs 3 2\n"
    "vst\ndbst\nend",
    /* an aggregate's step that cannot allocate its context */
    "new\nop Null 0 3 0\nop Integer 5 1 0\nop4func AggStep 0 1 3 kt_sum 1\nchp5 1\n"
    "op4func AggFinal 3 1 0 kt_sum 1\nop ResultRow 3 1 0\nop Halt 0 0 0\nset nMem 3\nready\nheaplimit 100\n"
    "step\nheaplimit 0\nregs 3 1\nvst\ndbst\ncounter 4\nend",
    /* an aggregate's step that cannot allocate the bytes of its aggregate context */
    "new\nop Null 0 3 0\nop Integer 5 1 0\nop4func AggStep 0 1 3 kt_sum 1\nchp5 1\n"
    "op4func AggFinal 3 1 0 kt_sum 1\nop ResultRow 3 1 0\nop Halt 0 0 0\nset nMem 3\nready\nheaplimit 120\n"
    "step\nheaplimit 0\nregs 3 1\nvst\ndbst\ncounter 4\nend",
    /* the context of an aggregate step of three arguments is charged 128 bytes: heap room of 128 */
    "new\nop Null 0 3 0\nop4func AggStep 0 4 3 kt_fn 3\nchp5 3\nop ResultRow 3 1 0\nop Halt 0 0 0\n"
    "set nMem 6\nready\nreg 4 i 99\nheaplimit 128\nstep\nheaplimit 0\nvst\nregs 3 1\nend",
    /* the context of an aggregate step of three arguments is charged 128 bytes: heap room of 129 */
    "new\nop Null 0 3 0\nop4func AggStep 0 4 3 kt_fn 3\nchp5 3\nop ResultRow 3 1 0\nop Halt 0 0 0\n"
    "set nMem 6\nready\nreg 4 i 99\nheaplimit 129\nstep\nheaplimit 0\nvst\nregs 3 1\nend",
    /* ---- end of the interpreter cases ---- */
  };
  int i;
  if( sqlite3_open(":memory:", &kvDb)!=SQLITE_OK ){ printf("open failed\n"); exit(1); }
  sqlite3_db_config(kvDb, SQLITE_DBCONFIG_LOOKASIDE, (void*)0, 0, 0);
  sqlite3_create_function_v2(kvDb, "kt_fn", -1, SQLITE_UTF8, SQLITE_INT_TO_PTR(77), ktFn, 0, 0, 0);
  sqlite3_create_function_v2(kvDb, "kt_fns", -1, SQLITE_UTF8|SQLITE_RESULT_SUBTYPE, SQLITE_INT_TO_PTR(78), ktFn,
                             0, 0, 0);
  sqlite3_create_window_function(kvDb, "kt_sum", 1, SQLITE_UTF8, 0, ktSumStep, ktSumFinal, ktSumValue,
                                 ktSumInverse, 0);
  sqlite3_exec(kvDb, "create table t1(a,b); create table t2(c,d);"
               "create table t3(i int, r real, t text, b blob, a any, n integer,"
               " g int generated always as (i+1) stored, v int as (i+2) virtual) strict;", 0, 0, 0);
  printf("# the assembler of vdbeaux.c (oracle/kat): \"> command\", then its results as \"< ...\" lines\n");
  for(i=0; i<(int)(sizeof(azCase)/sizeof(azCase[0])); i++){
    static char zScript[8000];
    char *zLine, *zNext;
    printf("case %d\n", i);
    strcpy(zScript, azCase[i]);
    for(zLine=zScript; zLine; zLine=zNext){
      zNext = strchr(zLine, '\n');
      if( zNext ){ *zNext = 0; zNext++; }
      kvCommand(zLine);
    }
  }
  sqlite3_close(kvDb);
}

/* os.c and memdb.c known answers: the memdb VFS driven through the sqlite3Os* wrappers. Each case is a script of
** commands, echoed as "> command" and followed by its results as "< ..." lines; the port's test (os_test.lpscr)
** runs the same commands. Files are numbered 0 to 7; the memory in use is counted from the start of the case. */
#define KF_N 8
static sqlite3_file *apKf[KF_N];        /* the open files */
static int aKfMalloc[KF_N];             /* opened by sqlite3OsOpenMalloc */
static char aKfBuf[KF_N][256];          /* storage of the files opened by sqlite3OsOpen */
static void *apKfFetch[KF_N];           /* the page each file last fetched */
static sqlite3_int64 kfBase;
static const char *azKfCase[] = {
  /* ---- the VFS */
  "vfs\naccess x 0\naccess /x 1\nfullpath 1024 abc\nfullpath 4 abcdef\nfullpath 1 abc",
  /* ---- separate files */
  "open 0 x 6\nsize 0\nread 0 0 8\nwrite 0 0 5 97\nsize 0\nread 0 0 5\nread 0 2 6\nread 0 9 3\nmem\nclose 0\nmem",
  "open 0 - 6\nwrite 0 10 3 65\nsize 0\nread 0 0 13\nwrite 0 2 2 48\nread 0 0 13\ntrunc 0 4\nsize 0\nread 0 0 6\n"
  "trunc 0 9\nsize 0\nclose 0",
  "open 0 x 6\nwrite 0 0 100 1\nmem\nwrite 0 100 100 2\nmem\nwrite 0 300 1 3\nmem\nsize 0\nread 0 198 4\nread 0 296 6\n"
  "close 0\nmem",
  "open 0 x 6\nsync 0 0\nsync 0 2\nsync 0 3\ndevchar 0\nsector 0\nfcntl 0 99\nvfsname 0\nwrite 0 0 7 1\nvfsname 0\n"
  "close 0\nfcntl 0 18\ndevchar 0",
  /* the size limit */
  "open 0 x 6\nlimit 0 -1\nlimit 0 100\nwrite 0 0 50 1\nmem\nwrite 0 50 50 1\nmem\nwrite 0 100 1 1\nsize 0\n"
  "limit 0 10\nlimit 0 -1\nlimit 0 1000\nwrite 0 100 1 1\nsize 0\nmem\nclose 0",
  "maxsize 64\nopen 0 x 6\nlimit 0 -1\nwrite 0 0 32 1\nmem\nwrite 0 32 33 1\nwrite 0 32 32 1\nsize 0\nmem\nclose 0\n"
  "maxsize 1073741824",
  /* fetch */
  "open 0 x 6\nwrite 0 0 16 1\nfetch 0 0 8\nfetch 0 8 16\nclose 0",
  /* locks */
  "open 0 x 6\nlock 0 1\nlock 0 1\nlock 0 2\nlock 0 4\nunlock 0 1\nunlock 0 1\nunlock 0 0\nunlock 0 0\nlock 0 4\n"
  "lock 0 3\nunlock 0 0\nclose 0",
  /* ---- shared files */
  "open 0 /a 6\nmem\nopen 1 /a 6\nmem\nwrite 0 0 4 9\nread 1 0 4\nsize 1\nopen 2 /b 6\nmem\nopen 3 \\a 6\nmem\n"
  "close 0\nmem\nread 1 0 4\nclose 1\nmem\nclose 2\nmem\nclose 3\nmem\nopen 0 /a 6\nsize 0\nclose 0\nmem",
  "open 0 /a 6\nopen 1 /a 6\nlock 0 1\nlock 1 1\nlock 0 2\nlock 1 2\nlock 0 4\nunlock 1 0\nlock 0 4\nlock 1 1\n"
  "unlock 0 1\nlock 1 1\nlock 1 2\nunlock 0 0\nunlock 1 0\nclose 0\nclose 1",
  "open 0 / 6\nopen 1 / 6\nwrite 0 0 2 7\nsize 1\nclose 0\nclose 1",
  /* ---- memory */
  "openm 0 x 6\nmem\nwrite 0 0 1 1\nmem\nclosem 0\nmem",
  "heaplimit 1\nopenm 0 x 6\nheaplimit 0\nmem",
  "heaplimit 100\nopenm 0 x 6\nheaplimit 0\nmem",
  "heaplimit 200\nopenm 0 x 6\nheaplimit 0\nmem\nclosem 0\nmem",
  "heaplimit 1\nopen 0 x 6\nheaplimit 0\nmem",
  "heaplimit 1\nopen 0 /abc 6\nheaplimit 0\nmem",
  "open 0 /a 6\nheaplimit 1\nopen 1 /b 6\nopen 2 /a 6\nheaplimit 0\nmem\nclose 2\nclose 0\nmem",
  "open 0 /a 6\nopen 1 /b 6\nopen 2 /c 6\nmem\nclose 1\nmem\nopen 1 /d 6\nmem\nclose 0\nclose 1\nclose 2\nmem",
  "open 0 x 6\nwrite 0 0 10 1\nheaplimit 1\nwrite 0 10 10 1\nwrite 0 10 5 1\nheaplimit 0\nsize 0\nmem\nclose 0",
  /* ---- what the first cases left untested */
  "open 0 x 6\nwrite 0 0 10 1\ntrunc 0 4\nwrite 0 8 2 50\nread 0 0 10\ndelete x 0\nclose 0",
  "open 0 /a 6\nopen 1 /a 6\nlock 0 1\nlock 0 4\nlock 1 1\nunlock 0 0\nlock 1 1\nunlock 1 0\nlock 0 1\nlock 0 2\n"
  "unlock 0 0\nlock 1 1\nlock 1 2\nunlock 1 1\nlock 0 1\nlock 0 2\nclose 0\nclose 1",
  "heaplimit 85\nopen 0 /a 6\nheaplimit 0\nmem",
  "heaplimit 100\nopen 0 /a 6\nheaplimit 0\nmem\nopen 0 /a 6\nmem\nclose 0\nmem",
  "heaplimit 150\nopenm 0 x 6\nheaplimit 0\nmem",
  /* ---- randomness with a seed (SQLITE_TESTCTRL_PRNG_SEED): the VFS is not asked */
  "rand 8 305419896\nrand 3 305419896\nrand 1 -1\nrand 0 7",
  /* ---- memjournal.c: journals in memory (chunks of 1016 bytes), read in order and out of it */
  "jsize\njmem 0\ninmem 0\nsize 0\nwrite 0 0 500 1\nwrite 0 500 500 2\nwrite 0 1000 500 3\nmem\nsize 0\n"
  "read 0 0 16\nread 0 1010 12\nread 0 1022 6\nread 0 1028 4\nread 0 1012 4\nread 0 1016 8\nread 0 1490 10\n"
  "read 0 1495 10\nread 0 0 4\nread 0 1010 12\ntrunc 0 1400\nread 0 1022 6\nsync 0 2\nsector 0\nclose 0\nmem",
  "jmem 0\nwrite 0 0 508 1\nwrite 0 508 508 2\nread 0 1000 16\nread 0 1008 8\nread 0 1008 8\n"
  "write 0 1016 4 9\nread 0 1016 4\nread 0 1012 8\nclose 0",
  /* truncating, and writing anywhere but the end */
  "jmem 0\nwrite 0 0 300 1\nwrite 0 300 300 1\nwrite 0 600 300 1\nwrite 0 900 300 1\nmem\ntrunc 0 1100\nmem\n"
  "size 0\nread 0 1090 10\nwrite 0 1100 2 3\nread 0 1098 4\ntrunc 0 1016\nmem\nread 0 1008 8\nwrite 0 1016 4 7\n"
  "read 0 1016 4\nmem\nread 0 1010 10\ntrunc 0 2000\nsize 0\n"
  "write 0 500 4 9\nsize 0\nmem\nread 0 496 8\nwrite 0 0 4 200\nsize 0\nread 0 0 6\ntrunc 0 0\nmem\nsize 0\n"
  "write 0 0 3 5\nread 0 0 3\nclose 0\nmem",
  /* spilling to the VFS */
  "jopen 0 64 /j 6\ninmem 0\nwrite 0 0 40 1\nwrite 0 40 24 41\ninmem 0\nmem\nwrite 0 64 6 65\ninmem 0\nsize 0\n"
  "mem\nread 0 0 70\nopen 1 /j 6\nsize 1\nread 1 60 10\nclose 0\nclose 1\nmem",
  "jopen 0 0 x 6\ninmem 0\nwrite 0 0 4 1\nsize 0\nclose 0\nmem\njopen 0 16 - 22\nwrite 0 0 16 1\ninmem 0\n"
  "write 0 16 1 2\ninmem 0\nread 0 0 17\nclose 0\nmem",
  "jopen 0 8 - 22\nwrite 0 0 8 1\nwrite 0 0 4 50\nwrite 0 8 1 9\ninmem 0\nread 0 0 9\nclose 0",
  /* allocations that fail: a chunk, and the spill (left in memory) */
  "jmem 0\nheaplimit 1\nwrite 0 0 4 1\nheaplimit 0\nsize 0\nmem\nwrite 0 0 4 1\nmem\nclose 0\nmem",
  "jopen 0 8 /j 6\nwrite 0 0 8 1\nmem\nheaplimit 1\nwrite 0 8 4 9\nheaplimit 0\ninmem 0\nsize 0\nread 0 0 8\n"
  "mem\nwrite 0 8 4 9\ninmem 0\nsize 0\nread 0 0 12\nclose 0\nmem",
  "jopen 0 8 /j 6\nwrite 0 0 8 1\nheaplimit 129\nwrite 0 8 4 9\nheaplimit 0\ninmem 0\nmem\nread 0 0 8\nclose 0\nmem",
};
static void katVfsCase(char *zLine){
  char *a[16];
  int n = 0, i, rc;
  char *z = zLine;
  sqlite3_vfs *pVfs = sqlite3_vfs_find("memdb");
  printf("> %s\n", zLine);
  while( *z && n<16 ){
    a[n++] = z;
    while( *z && *z!=' ' ) z++;
    if( *z ){ *z = 0; z++; }
  }
#define KF(x) apKf[atoi(a[x])]
  if( strcmp(a[0], "vfs")==0 ){
    printf("< vfs %s %d %d %d %d\n", pVfs->zName, pVfs->iVersion, pVfs->szOsFile, pVfs->mxPathname,
           sqlite3IsMemdb(pVfs));
  }else if( strcmp(a[0], "access")==0 ){
    int res = 99;
    rc = sqlite3OsAccess(pVfs, a[1], atoi(a[2]), &res);
    printf("< access %d %d\n", rc, res);
  }else if( strcmp(a[0], "fullpath")==0 ){
    char zOut[2048];
    rc = sqlite3OsFullPathname(pVfs, a[2], atoi(a[1]), zOut);
    printf("< fullpath %d [%s]\n", rc, zOut);
  }else if( strcmp(a[0], "open")==0 || strcmp(a[0], "openm")==0 ){
    int k = atoi(a[1]);
    int out = 0;
    const char *zName = strcmp(a[2], "-")==0 ? 0 : a[2];
    if( a[0][4]=='m' ){
      sqlite3_file *pF = 0;
      rc = sqlite3OsOpenMalloc(pVfs, zName, &pF, atoi(a[3]), &out);
      apKf[k] = pF;
      aKfMalloc[k] = 1;
    }else{
      memset(aKfBuf[k], 0, sizeof(aKfBuf[k]));
      apKf[k] = (sqlite3_file*)aKfBuf[k];
      aKfMalloc[k] = 0;
      rc = sqlite3OsOpen(pVfs, zName, apKf[k], atoi(a[3]), &out);
    }
    printf("< open %d %d %d\n", rc, out, apKf[k]!=0 && apKf[k]->pMethods!=0);
  }else if( strcmp(a[0], "close")==0 ){
    sqlite3OsClose(KF(1));
    printf("< close\n");
  }else if( strcmp(a[0], "closem")==0 ){
    sqlite3OsCloseFree(KF(1));
    apKf[atoi(a[1])] = 0;
    printf("< closem\n");
  }else if( strcmp(a[0], "write")==0 ){
    unsigned char aBuf[512];
    int nb = atoi(a[3]);
    for(i=0; i<nb; i++) aBuf[i] = (unsigned char)(atoi(a[4])+i);
    rc = sqlite3OsWrite(KF(1), aBuf, nb, atoll(a[2]));
    printf("< write %d\n", rc);
  }else if( strcmp(a[0], "read")==0 ){
    unsigned char aBuf[512];
    int nb = atoi(a[3]);
    memset(aBuf, 0xee, sizeof(aBuf));
    rc = sqlite3OsRead(KF(1), aBuf, nb, atoll(a[2]));
    /* two bytes past what was asked for show that nothing more was written */
    printf("< read %d ", rc);
    for(i=0; i<nb; i++) printf("%02x", aBuf[i]);
    printf(" %02x%02x", aBuf[nb], aBuf[nb+1]);
    printf("\n");
  }else if( strcmp(a[0], "trunc")==0 ){
    printf("< trunc %d\n", sqlite3OsTruncate(KF(1), atoll(a[2])));
  }else if( strcmp(a[0], "sync")==0 ){
    printf("< sync %d\n", sqlite3OsSync(KF(1), atoi(a[2])));
  }else if( strcmp(a[0], "size")==0 ){
    sqlite3_int64 sz = -1;
    rc = sqlite3OsFileSize(KF(1), &sz);
    printf("< size %d %lld\n", rc, sz);
  }else if( strcmp(a[0], "lock")==0 ){
    printf("< lock %d\n", sqlite3OsLock(KF(1), atoi(a[2])));
  }else if( strcmp(a[0], "unlock")==0 ){
    printf("< unlock %d\n", sqlite3OsUnlock(KF(1), atoi(a[2])));
  }else if( strcmp(a[0], "devchar")==0 ){
    printf("< devchar %d\n", sqlite3OsDeviceCharacteristics(KF(1)));
  }else if( strcmp(a[0], "sector")==0 ){
    printf("< sector %d\n", sqlite3OsSectorSize(KF(1)));
  }else if( strcmp(a[0], "fcntl")==0 ){
    int x = 0;
    printf("< fcntl %d\n", sqlite3OsFileControl(KF(1), atoi(a[2]), &x));
  }else if( strcmp(a[0], "limit")==0 ){
    sqlite3_int64 x = atoll(a[2]);
    rc = sqlite3OsFileControl(KF(1), SQLITE_FCNTL_SIZE_LIMIT, &x);
    printf("< limit %d %lld\n", rc, x);
  }else if( strcmp(a[0], "vfsname")==0 ){
    char *zName = 0;
    rc = sqlite3OsFileControl(KF(1), SQLITE_FCNTL_VFSNAME, &zName);
    /* the text names the store by its address: only what follows the comma is printed */
    printf("< vfsname %d %s\n", rc, zName ? strrchr(zName, ',') : "~");
    sqlite3_free(zName);
  }else if( strcmp(a[0], "fetch")==0 ){
    void *pp = (void*)1;
    int nb = atoi(a[3]);
    rc = sqlite3OsFetch(KF(1), atoll(a[2]), nb, &pp);
    apKfFetch[atoi(a[1])] = pp;
    printf("< fetch %d", rc);
    if( pp==0 ){
      printf(" null\n");
    }else{
      printf(" ");
      for(i=0; i<nb; i++) printf("%02x", ((unsigned char*)pp)[i]);
      printf("\n");
    }
  }else if( strcmp(a[0], "unfetch")==0 ){
    printf("< unfetch %d\n", sqlite3OsUnfetch(KF(1), atoll(a[2]), apKfFetch[atoi(a[1])]));
  }else if( strcmp(a[0], "heaplimit")==0 ){
    sqlite3_hard_heap_limit64(atoi(a[1])>0 ? sqlite3_memory_used()+atoi(a[1]) : 0);
  }else if( strcmp(a[0], "maxsize")==0 ){
    sqlite3GlobalConfig.mxMemdbSize = atoll(a[1]);
  }else if( strcmp(a[0], "mem")==0 ){
    printf("< mem %lld\n", sqlite3_memory_used() - kfBase);
  }else if( strcmp(a[0], "jopen")==0 ){
    int k = atoi(a[1]);
    const char *zName = strcmp(a[3], "-")==0 ? 0 : a[3];
    memset(aKfBuf[k], 0, sizeof(aKfBuf[k]));
    apKf[k] = (sqlite3_file*)aKfBuf[k];
    aKfMalloc[k] = 0;
    rc = sqlite3JournalOpen(pVfs, zName, apKf[k], atoi(a[4]), atoi(a[2]));
    printf("< jopen %d %d\n", rc, sqlite3JournalIsInMemory(apKf[k]));
  }else if( strcmp(a[0], "jmem")==0 ){
    int k = atoi(a[1]);
    memset(aKfBuf[k], 0xa5, sizeof(aKfBuf[k]));
    apKf[k] = (sqlite3_file*)aKfBuf[k];
    aKfMalloc[k] = 0;
    sqlite3MemJournalOpen(apKf[k]);
    printf("< jmem %d\n", sqlite3JournalIsInMemory(apKf[k]));
  }else if( strcmp(a[0], "inmem")==0 ){
    printf("< inmem %d\n", sqlite3JournalIsInMemory(KF(1)));
  }else if( strcmp(a[0], "jsize")==0 ){
    printf("< jsize %d\n", sqlite3JournalSize(pVfs));
  }else if( strcmp(a[0], "delete")==0 ){
    printf("< delete %d\n", sqlite3OsDelete(pVfs, a[1], atoi(a[2])));
  }else if( strcmp(a[0], "rand")==0 ){
    unsigned char aBuf[16];
    int nb = atoi(a[1]);
    memset(aBuf, 0xee, sizeof(aBuf));
    sqlite3Config.iPrngSeed = (unsigned)atoll(a[2]);
    rc = sqlite3OsRandomness(pVfs, nb, (char*)aBuf);
    sqlite3Config.iPrngSeed = 0;
    printf("< rand %d ", rc);
    for(i=0; i<8; i++) printf("%02x", aBuf[i]);
    printf("\n");
  }else{
    printf("< unknown command %s\n", a[0]);
  }
#undef KF
}
static void katVfs(void){
  int i;
  sqlite3_initialize();
  printf("# the memdb VFS through os.c's wrappers (oracle/kat): \"> command\", then its results as \"< ...\" lines\n");
  for(i=0; i<(int)(sizeof(azKfCase)/sizeof(azKfCase[0])); i++){
    char *zCase = sqlite3_mprintf("%s", azKfCase[i]);
    char *z = zCase;
    printf("case %d\n", i);
    kfBase = sqlite3_memory_used();
    while( z && *z ){
      char *zEnd = strchr(z, '\n');
      if( zEnd ) *zEnd = 0;
      katVfsCase(z);
      z = zEnd ? zEnd+1 : 0;
    }
    kfBase = 0;
    sqlite3_free(zCase);
  }
}
/* ---- pager.c (decision 0009): pagers on "kv", a VFS of named in-memory files that records every call made to
** it, and that packages/sqlite/tests/kvfs.lphc implements identically. Each command prints its results, then
** the calls the VFS received ("< io ..."), then the state of every open pager and the memory in use. */
typedef struct KvFile KvFile;
struct KvFile {
  char zName[96];
  unsigned char *a;         /* content */
  sqlite3_int64 n;          /* size */
  int nRef;                 /* open handles */
  int nShared;              /* handles holding SHARED or more */
  int iWriter;              /* id of the handle holding RESERVED or more, or 0 */
  int eWriter;              /* its lock */
  int bReadonly;            /* opens as read-only */
  int eMoved;               /* SQLITE_FCNTL_HAS_MOVED: 0 not supported, 1 moved, 2 not moved */
  unsigned char *aShm[16];  /* the pages of its shared memory */
  int nShm;
  int nShmRef;              /* handles that have it mapped */
  int nShmWr;               /* those that may write to it */
  int aShmLock[8];          /* its locks: -1 exclusive, else the number of shared ones */
  KvFile *pNext;
};
typedef struct KvHandle KvHandle;
struct KvHandle {
  sqlite3_file base;
  KvFile *p;
  int eLock;
  int flags;
  int id;
  /* four bytes that were padding: the size of a handle is in the accounts of memory */
  unsigned char eShm;       /* kvShm when it was opened */
  unsigned char bMapped;    /* it has the shared memory mapped */
  unsigned char shared;     /* the shared locks it holds on the shared memory, a bit for each */
  unsigned char excl;       /* and the exclusive ones */
};
static KvFile *kvFiles = 0;
static int kvTempSeq = 0;
static int kvHandleSeq = 0;
static int kvSector = 512;
static int kvDevChar = 0;
static char kvFailOp[16] = "";
static int kvFailN = 0;
static int kvFailRc = 0;
static int kvFailPersist = 0;
static int kvShm = 0;            /* the shared memory of files opened from now on: 0 none, 1 read-write, 2 read-only */
static int kvPersistWal = 0;     /* the answer to SQLITE_FCNTL_PERSIST_WAL, if it is not 0 */
static char kvWhenOp[16] = "";   /* kvWhen is called in the middle of the kvWhenN-th call kvWhenOp */
static int kvWhenN = 0;
static void (*kvWhen)(void) = 0;
static int kvFailFired = 0;      /* a call was made to fail since kvReset */
static char kvLogBuf[1<<18];
static int kvLogN = 0;
/* With kvLogDigest set the calls are not kept: they are counted and hashed (each line without its "< io ", and a
** newline), and printed as one line "< io COUNT HASH". A command of the b-tree harness makes thousands. */
static int kvLogDigest = 0;
static int kvLogCnt = 0;
static unsigned kvLogHash = 0;
static void kvLog(const char *zFmt, ...){
  va_list ap;
  va_start(ap, zFmt);
  if( kvLogDigest ){
    char z[600];
    int i, n = vsnprintf(z, sizeof(z)-2, zFmt, ap);
    va_end(ap);
    z[n++] = '\n';
    for(i=0; i<n; i++) kvLogHash = kvLogHash*31 + (unsigned char)z[i];
    kvLogCnt++;
    return;
  }
  memcpy(&kvLogBuf[kvLogN], "< io ", 5); kvLogN += 5;
  kvLogN += vsnprintf(&kvLogBuf[kvLogN], sizeof(kvLogBuf)-kvLogN-2, zFmt, ap);
  kvLogBuf[kvLogN++] = '\n';
  kvLogBuf[kvLogN] = 0;
  va_end(ap);
}
static void kvLogFlush(void){
  if( kvLogN ) fputs(kvLogBuf, stdout);
  if( kvLogCnt ) printf("< io %d %08x\n", kvLogCnt, kvLogHash);
  kvLogN = 0;
  kvLogBuf[0] = 0;
  kvLogCnt = 0;
  kvLogHash = 0;
}
static void kvLogDrop(void){
  kvLogN = 0;
  kvLogCnt = 0;
  kvLogHash = 0;
}
/* The result a call is made to fail with, or 0: the kvFailN-th call of the kind kvFailOp ("*": any) from now. */
static int kvFault(const char *zOp){
  if( kvWhenN>0 && (kvWhenOp[0]=='*' || strcmp(kvWhenOp, zOp)==0) && --kvWhenN==0 ) kvWhen();
  if( kvFailN>0 && (kvFailOp[0]=='*' || strcmp(kvFailOp, zOp)==0) ){
    if( --kvFailN==0 ){
      if( kvFailPersist ) kvFailN = 1;
      kvFailFired = 1;
      return kvFailRc;
    }
  }
  return 0;
}
static unsigned kvHash(const unsigned char *a, sqlite3_int64 n){
  unsigned h = 0;
  sqlite3_int64 i;
  for(i=0; i<n; i++) h = h*31 + a[i];
  return h;
}
static KvFile *kvFind(const char *zName){
  KvFile *p;
  for(p=kvFiles; p; p=p->pNext){
    if( strcmp(p->zName, zName)==0 ) return p;
  }
  return 0;
}
static KvFile *kvCreate(const char *zName){
  KvFile *p = (KvFile*)calloc(1, sizeof(KvFile));
  KvFile **pp = &kvFiles;
  snprintf(p->zName, sizeof(p->zName), "%s", zName);
  while( *pp ) pp = &(*pp)->pNext;
  *pp = p;
  return p;
}
static void kvShmFree(KvFile *p){
  while( p->nShm>0 ) free(p->aShm[--p->nShm]);
}
static void kvFree(KvFile *p){ kvShmFree(p); free(p->a); free(p); }
/* Removes a file from the directory; its content lives on while handles are open on it. */
static void kvUnlink(KvFile *p){
  KvFile **pp = &kvFiles;
  while( *pp && *pp!=p ) pp = &(*pp)->pNext;
  if( *pp ) *pp = p->pNext;
  p->pNext = 0;
  if( p->nRef==0 ) kvFree(p);
}
static void kvResize(KvFile *p, sqlite3_int64 n){
  p->a = (unsigned char*)realloc(p->a, n>0 ? n : 1);
  if( n>p->n ) memset(&p->a[p->n], 0, n-p->n);
  p->n = n;
}
static void kvDropLock(KvHandle *h, int eLock){
  KvFile *p = h->p;
  if( h->eLock<=eLock ) return;
  if( p->iWriter==h->id ){ p->iWriter = 0; p->eWriter = 0; }
  if( eLock==0 && h->eLock>=1 ) p->nShared--;
  h->eLock = eLock;
}
static int kvClose(sqlite3_file *pFile){
  KvHandle *h = (KvHandle*)pFile;
  KvFile *p = h->p;
  kvLog("close %s", p->zName);
  kvDropLock(h, 0);
  p->nRef--;
  if( (h->flags & SQLITE_OPEN_DELETEONCLOSE) && kvFind(p->zName)==p ){
    kvUnlink(p);
  }else if( p->nRef==0 && kvFind(p->zName)!=p ){
    kvFree(p);
  }
  return SQLITE_OK;
}
static int kvRead(sqlite3_file *pFile, void *zBuf, int iAmt, sqlite3_int64 iOfst){
  KvHandle *h = (KvHandle*)pFile;
  KvFile *p = h->p;
  int rc = kvFault("read");
  if( rc==0 ){
    if( iOfst+iAmt>p->n ){
      memset(zBuf, 0, iAmt);
      if( iOfst<p->n ) memcpy(zBuf, &p->a[iOfst], p->n-iOfst);
      rc = SQLITE_IOERR_SHORT_READ;
    }else{
      memcpy(zBuf, &p->a[iOfst], iAmt);
    }
  }
  kvLog("read %s %d %lld -> %d", p->zName, iAmt, iOfst, rc);
  return rc;
}
static int kvWrite(sqlite3_file *pFile, const void *zBuf, int iAmt, sqlite3_int64 iOfst){
  KvHandle *h = (KvHandle*)pFile;
  KvFile *p = h->p;
  int rc = kvFault("write");
  if( rc==0 && (h->flags & SQLITE_OPEN_READONLY) ) rc = SQLITE_READONLY;
  if( rc==0 ){
    if( iOfst+iAmt>p->n ) kvResize(p, iOfst+iAmt);
    memcpy(&p->a[iOfst], zBuf, iAmt);
  }
  kvLog("write %s %d %lld %08x -> %d", p->zName, iAmt, iOfst, kvHash((const unsigned char*)zBuf, iAmt), rc);
  return rc;
}
static int kvTruncate(sqlite3_file *pFile, sqlite3_int64 size){
  KvHandle *h = (KvHandle*)pFile;
  KvFile *p = h->p;
  int rc = kvFault("trunc");
  if( rc==0 && size<p->n ) kvResize(p, size);
  kvLog("trunc %s %lld -> %d", p->zName, size, rc);
  return rc;
}
static int kvSync(sqlite3_file *pFile, int flags){
  KvHandle *h = (KvHandle*)pFile;
  int rc = kvFault("sync");
  kvLog("sync %s %d -> %d", h->p->zName, flags, rc);
  return rc;
}
static int kvFileSize(sqlite3_file *pFile, sqlite3_int64 *pSize){
  KvHandle *h = (KvHandle*)pFile;
  int rc = kvFault("size");
  if( rc==0 ) *pSize = h->p->n;
  kvLog("size %s -> %d %lld", h->p->zName, rc, rc==0 ? h->p->n : -1);
  return rc;
}
static int kvLock(sqlite3_file *pFile, int eLock){
  KvHandle *h = (KvHandle*)pFile;
  KvFile *p = h->p;
  int rc = kvFault("lock");
  if( rc==0 && h->eLock<eLock ){
    if( eLock==1 ){
      if( p->iWriter && p->eWriter>=3 ){
        rc = SQLITE_BUSY;
      }else{
        p->nShared++;
        h->eLock = 1;
      }
    }else if( eLock==2 ){
      if( p->iWriter ){
        rc = SQLITE_BUSY;
      }else{
        p->iWriter = h->id;
        p->eWriter = 2;
        h->eLock = 2;
      }
    }else if( eLock==4 ){
      if( p->iWriter && p->iWriter!=h->id ){
        rc = SQLITE_BUSY;
      }else{
        p->iWriter = h->id;
        if( p->nShared>1 ){
          /* other readers: the PENDING lock is taken and held, as the unix VFS does */
          p->eWriter = 3;
          h->eLock = 3;
          rc = SQLITE_BUSY;
        }else{
          p->eWriter = 4;
          h->eLock = 4;
        }
      }
    }else{
      rc = SQLITE_MISUSE;
    }
  }
  kvLog("lock %s %d -> %d", p->zName, eLock, rc);
  return rc;
}
static int kvUnlock(sqlite3_file *pFile, int eLock){
  KvHandle *h = (KvHandle*)pFile;
  int rc = kvFault("unlock");
  if( rc==0 ) kvDropLock(h, eLock);
  kvLog("unlock %s %d -> %d", h->p->zName, eLock, rc);
  return rc;
}
static int kvCheckReservedLock(sqlite3_file *pFile, int *pResOut){
  KvHandle *h = (KvHandle*)pFile;
  int rc = kvFault("reserved");
  if( rc==0 ) *pResOut = h->p->iWriter!=0;
  kvLog("reserved %s -> %d %d", h->p->zName, rc, rc==0 ? (h->p->iWriter!=0) : -1);
  return rc;
}
static int kvFileControl(sqlite3_file *pFile, int op, void *pArg){
  KvHandle *h = (KvHandle*)pFile;
  /* only a fault that names fcntl makes a file control fail: "*" leaves them alone */
  if( strcmp(kvFailOp, "fcntl")==0 ){
    int rc = kvFault("fcntl");
    if( rc ){
      kvLog("fcntl %s %d -> %d", h->p->zName, op, rc);
      return rc;
    }
  }
  if( op==SQLITE_FCNTL_HAS_MOVED && h->p->eMoved ){
    *(int*)pArg = h->p->eMoved==1;
    kvLog("fcntl %s %d -> %d", h->p->zName, op, h->p->eMoved==1);
    return SQLITE_OK;
  }
  if( op==SQLITE_FCNTL_PERSIST_WAL && kvPersistWal ) *(int*)pArg = kvPersistWal;
  if( op==SQLITE_FCNTL_SIZE_HINT || op==SQLITE_FCNTL_MMAP_SIZE ){
    kvLog("fcntl %s %d %lld", h->p->zName, op, *(sqlite3_int64*)pArg);
  }else if( op==SQLITE_FCNTL_SYNC ){
    /* the name of the super-journal, if there is one */
    kvLog("fcntl %s %d %s", h->p->zName, op, pArg ? (const char*)pArg : "~");
  }else{
    kvLog("fcntl %s %d", h->p->zName, op);
  }
  return SQLITE_NOTFOUND;
}
static int kvSectorSize(sqlite3_file *pFile){ return kvSector; }
static int kvDeviceCharacteristics(sqlite3_file *pFile){ return kvDevChar; }
static int kvFetch(sqlite3_file *pFile, sqlite3_int64 iOfst, int iAmt, void **pp){ *pp = 0; return SQLITE_OK; }
static int kvUnfetch(sqlite3_file *pFile, sqlite3_int64 iOfst, void *p){ return SQLITE_OK; }
/* Shared memory, for the wal-index, with the rules of the unix VFS: the memory belongs to the file, the handles that map
** it are counted, and it starts empty when the first one does. A handle of mode 2 may only read it: SQLITE_READONLY, or
** SQLITE_READONLY_CANTINIT while no handle that may write has it mapped. */
static int kvShmMap(sqlite3_file *pFile, int iPg, int pgsz, int bExtend, void volatile **pp){
  KvHandle *h = (KvHandle*)pFile;
  KvFile *p = h->p;
  int rc = kvFault("shmmap");
  *pp = 0;
  if( rc==0 && !h->bMapped ){
    if( h->eShm==2 && p->nShmWr==0 ){
      rc = SQLITE_READONLY_CANTINIT;
    }else{
      if( p->nShmRef==0 ) kvShmFree(p);
      p->nShmRef++;
      if( h->eShm==1 ) p->nShmWr++;
      h->bMapped = 1;
    }
  }
  if( rc==0 ){
    if( bExtend && h->eShm==1 ) while( p->nShm<=iPg ) p->aShm[p->nShm++] = calloc(1, pgsz);
    if( iPg<p->nShm ) *pp = p->aShm[iPg];
    if( h->eShm==2 ) rc = SQLITE_READONLY;
  }
  kvLog("shmmap %s %d %d %d -> %d %d", p->zName, iPg, pgsz, bExtend, rc, *pp!=0);
  return rc;
}
/* Lets go of the locks of mask that the handle holds. */
static void kvShmDrop(KvHandle *h, int mask){
  KvFile *p = h->p;
  int i;
  for(i=0; i<8; i++){
    if( (mask & (1<<i))==0 ) continue;
    if( h->excl & (1<<i) ) p->aShmLock[i] = 0;
    else if( h->shared & (1<<i) ) p->aShmLock[i]--;
  }
  h->shared &= ~mask;
  h->excl &= ~mask;
}
static int kvShmLock(sqlite3_file *pFile, int ofst, int n, int flags){
  KvHandle *h = (KvHandle*)pFile;
  KvFile *p = h->p;
  int mask = ((1<<n)-1)<<ofst;
  int rc = 0, i;
  if( flags & SQLITE_SHM_UNLOCK ){
    kvFault("shmunlock");
    kvShmDrop(h, mask);
  }else{
    rc = kvFault("shmlock");
    if( rc==0 && (flags & SQLITE_SHM_SHARED) ){
      if( (h->shared & mask)==0 ){
        if( p->aShmLock[ofst]<0 ) rc = SQLITE_BUSY;
        else{ p->aShmLock[ofst]++; h->shared |= mask; }
      }
    }else if( rc==0 ){
      for(i=ofst; i<ofst+n; i++) if( p->aShmLock[i] ) rc = SQLITE_BUSY;
      if( rc==0 ){
        for(i=ofst; i<ofst+n; i++) p->aShmLock[i] = -1;
        h->excl |= mask;
      }
    }
  }
  kvLog("shmlock %s %d %d %d -> %d", p->zName, ofst, n, flags, rc);
  return rc;
}
static void kvShmBarrier(sqlite3_file *pFile){
  kvFault("shmbarrier");
  kvLog("shmbarrier %s", ((KvHandle*)pFile)->p->zName);
}
static int kvShmUnmap(sqlite3_file *pFile, int deleteFlag){
  KvHandle *h = (KvHandle*)pFile;
  KvFile *p = h->p;
  kvLog("shmunmap %s %d", p->zName, deleteFlag);
  kvShmDrop(h, 255);
  if( h->bMapped ){
    h->bMapped = 0;
    p->nShmRef--;
    if( h->eShm==1 ) p->nShmWr--;
  }
  if( deleteFlag && p->nShmRef==0 ) kvShmFree(p);
  return SQLITE_OK;
}
/* What the shared memory of a file holds: the number of its pages, the header of the wal-index and a hash of what each
** page that holds frames of the WAL says of them, and the locks. Pages after the last frame are left out, as SQLite
** fills some of them with memory it has not set. */
static void kvShmState(KvFile *p){
  int i;
  printf("shm %d %d", p->nShm, p->nShmRef);
  if( p->nShm>0 ){
    unsigned mxFrame;
    memcpy(&mxFrame, &p->aShm[0][16], 4);
    printf(" ");
    for(i=0; i<136; i++) printf("%02x", p->aShm[0][i]);
    for(i=0; i<p->nShm; i++){
      int off = i==0 ? 136 : 0;
      if( mxFrame<=(unsigned)(i==0 ? 0 : 4062 + 4096*(i-1)) ) break;
      printf(" %08x", kvHash(&p->aShm[i][off], 32768-off));
    }
  }
  printf(" locks");
  for(i=0; i<8; i++) printf(" %d", p->aShmLock[i]);
  printf("\n");
}
static const sqlite3_io_methods kvIoMethodsShm = {
  3, kvClose, kvRead, kvWrite, kvTruncate, kvSync, kvFileSize, kvLock, kvUnlock, kvCheckReservedLock,
  kvFileControl, kvSectorSize, kvDeviceCharacteristics, kvShmMap, kvShmLock, kvShmBarrier, kvShmUnmap, kvFetch, kvUnfetch
};
static const sqlite3_io_methods kvIoMethods = {
  3, kvClose, kvRead, kvWrite, kvTruncate, kvSync, kvFileSize, kvLock, kvUnlock, kvCheckReservedLock,
  kvFileControl, kvSectorSize, kvDeviceCharacteristics, 0, 0, 0, 0, kvFetch, kvUnfetch
};
static int kvOpen(sqlite3_vfs *pVfs, const char *zName, sqlite3_file *pFile, int flags, int *pOutFlags){
  KvHandle *h = (KvHandle*)pFile;
  KvFile *p = 0;
  char zTmp[32];
  int rc;
  h->base.pMethods = 0;
  if( zName==0 ){
    snprintf(zTmp, sizeof(zTmp), "tmp%d", ++kvTempSeq);
    zName = zTmp;
  }
  rc = kvFault("open");
  if( rc==0 ){
    p = kvFind(zName);
    if( p==0 ){
      if( (flags & SQLITE_OPEN_CREATE)==0 ){
        rc = SQLITE_CANTOPEN;
      }else{
        p = kvCreate(zName);
      }
    }else if( (flags & SQLITE_OPEN_EXCLUSIVE) && (flags & SQLITE_OPEN_CREATE) ){
      rc = SQLITE_CANTOPEN;
    }
  }
  if( rc==0 ){
    if( p->bReadonly && (flags & SQLITE_OPEN_READWRITE) ){
      flags = (flags & ~(SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE)) | SQLITE_OPEN_READONLY;
    }
    p->nRef++;
    h->p = p;
    h->eLock = 0;
    h->flags = flags;
    h->id = ++kvHandleSeq;
    h->eShm = (unsigned char)kvShm;
    h->bMapped = h->shared = h->excl = 0;
    h->base.pMethods = kvShm ? &kvIoMethodsShm : &kvIoMethods;
    if( pOutFlags ) *pOutFlags = flags;
  }
  kvLog("open %s %x -> %d", zName, flags, rc);
  return rc;
}
static int kvDelete(sqlite3_vfs *pVfs, const char *zName, int syncDir){
  int rc = kvFault("delete");
  if( rc==0 ){
    KvFile *p = kvFind(zName);
    if( p==0 ){
      rc = SQLITE_IOERR_DELETE_NOENT;
    }else{
      kvUnlink(p);
    }
  }
  kvLog("delete %s %d -> %d", zName, syncDir, rc);
  return rc;
}
static int kvAccess(sqlite3_vfs *pVfs, const char *zName, int flags, int *pResOut){
  int rc = kvFault("access");
  if( rc==-1 ){
    /* the result -1: the file is gone by now, as when another connection deleted it */
    KvFile *p = kvFind(zName);
    if( p ) kvUnlink(p);
    rc = 0;
  }
  if( rc==0 ) *pResOut = kvFind(zName)!=0;
  kvLog("access %s %d -> %d %d", zName, flags, rc, rc==0 ? (kvFind(zName)!=0) : -1);
  return rc;
}
static int kvFullPathname(sqlite3_vfs *pVfs, const char *zName, int nOut, char *zOut){
  int n = (int)strlen(zName) + (zName[0]=='/' ? 0 : 1);
  if( n>=nOut ) return SQLITE_CANTOPEN;
  snprintf(zOut, nOut, "%s%s", zName[0]=='/' ? "" : "/", zName);
  /* a name that starts with "/sym" is a symbolic link */
  return strncmp(zOut, "/sym", 4)==0 ? SQLITE_OK_SYMLINK : SQLITE_OK;
}
static int kvRandomness(sqlite3_vfs *pVfs, int nByte, char *zOut){ memset(zOut, 0, nByte); return nByte; }
static double kvNow = 0.0;      /* the clock: a julian day number, which the @time command sets */
static double kvTick = 0.0;     /* how far it goes on each time it is read */
/* Sleeping sets the clock forward. */
static int kvSleep(sqlite3_vfs *pVfs, int microseconds){ kvNow += microseconds/86400000000.0; return 0; }
static int kvCurrentTime(sqlite3_vfs *pVfs, double *pOut){ *pOut = kvNow; kvNow += kvTick; return *pOut<0.0; }
static int kvGetLastError(sqlite3_vfs *pVfs, int n, char *z){ return 0; }
static sqlite3_vfs kvVfs = {
  1, sizeof(KvHandle), 64, 0, "kv", 0,
  kvOpen, kvDelete, kvAccess, kvFullPathname, 0, 0, 0, 0, kvRandomness, kvSleep, kvCurrentTime, kvGetLastError
};
static void kvReset(void){
  while( kvFiles ){
    KvFile *p = kvFiles;
    kvFiles = p->pNext;
    kvFree(p);
  }
  kvTempSeq = 0;
  kvHandleSeq = 0;
  kvSector = 512;
  kvDevChar = 0;
  kvFailN = 0;
  kvFailPersist = 0;
  kvFailFired = 0;
  kvShm = 0;
  kvPersistWal = 0;
  kvWhenN = 0;
  kvLogDrop();
}

#define KP_NPAGER 4
#define KP_NPAGE 16
static Pager *apKp[KP_NPAGER];
static DbPage *apKpPg[KP_NPAGE];
static int aKpBusy[KP_NPAGER];
static int aKpBusyArg[KP_NPAGER] = {0, 1, 2, 3};
static sqlite3_int64 kpBase = 0;
/* A backup attached to each pager, to see when the pager restarts it (sqlite3BackupRestart sets iNext to 1). Its
** iNext is 0 otherwise, so that sqlite3BackupUpdate, which only copies pages below iNext, does nothing: the
** pages the pager hands to a backup are compared when backup.c is ported. */
static sqlite3_backup aKpBackup[KP_NPAGER];
static Btree kpBackupBtree;
static BtShared kpBackupBt;
static int kpBusy(void *pArg){
  int k = *(int*)pArg;
  if( aKpBusy[k]>0 ){
    aKpBusy[k]--;
    kvLog("busy %d 1", k);
    return 1;
  }
  kvLog("busy %d 0", k);
  return 0;
}
static void kpReinit(DbPage *pPg){
  kvLog("reinit %u", pPg->pgno);
}
/* Prints a result, unless the harness is quiet. */
static int kpQuiet = 0;
static void kpPrint(const char *zFmt, ...){
  va_list ap;
  if( kpQuiet ) return;
  va_start(ap, zFmt);
  vprintf(zFmt, ap);
  va_end(ap);
}
/* The state of each open pager and the memory in use, each printed when it differs from what was last printed:
** all of a pager's state the first time, then the fields that changed. */
static char azKpLast[KP_NPAGER][512];
static sqlite3_int64 kpLastMem = -1;
static void kpState(void){
  int k;
  for(k=0; k<KP_NPAGER; k++){
    Pager *p = apKp[k];
    char zSt[512];
    if( p==0 ){ azKpLast[k][0] = 0; continue; }
    snprintf(zSt, sizeof(zSt),
           "e%d l%d sz%u o%u f%u h%u jo%lld jh%lld nr%d sr%u sp%d err%d jm%d cc%d su%d ns%d ps%lld"
           " pc%d rf%lld ck%u dv%u mx%u ss%u x%d ro%d tf%d nl%d md%d mv%d sy%d%d%d%d%d uj%d sj%d rs%d lk%u"
           " hs%d g%d jl%lld st%u.%u.%u.%u j%d s%d",
      p->eState, p->eLock, p->dbSize, p->dbOrigSize, p->dbFileSize, p->dbHintSize,
      (long long)p->journalOff, (long long)p->journalHdr, p->nRec, p->nSubRec, p->nSavepoint, p->errCode,
      p->journalMode, p->changeCountDone, p->setSuper, p->doNotSpill, (long long)p->pageSize,
      sqlite3PcachePagecount(p->pPCache), (long long)sqlite3PcacheRefCount(p->pPCache), p->cksumInit,
      p->iDataVersion, p->mxPgno, p->sectorSize, p->exclusiveMode, p->readOnly, p->tempFile, p->noLock,
      p->memDb, p->memVfs, p->noSync, p->fullSync, p->extraSync, p->syncFlags, p->walSyncFlags,
      p->useJournal, p->subjInMemory, p->nReserve, p->lckPgno, p->hasHeldSharedLock,
      p->xGet==getPageError, (long long)p->journalSizeLimit,
      p->aStat[0], p->aStat[1], p->aStat[2], p->aStat[3],
      p->jfd->pMethods!=0, p->sjfd->pMethods!=0);
    if( strcmp(zSt, azKpLast[k])!=0 ){
      if( azKpLast[k][0]==0 ){
        kpPrint("< st %d %s\n", k, zSt);
      }else{
        /* the fields that changed */
        const char *zNew = zSt;
        const char *zOld = azKpLast[k];
        kpPrint("< st %d", k);
        while( *zNew ){
          int nNew = (int)strcspn(zNew, " ");
          int nOld = (int)strcspn(zOld, " ");
          if( nNew!=nOld || memcmp(zNew, zOld, nNew)!=0 ) kpPrint(" %.*s", nNew, zNew);
          zNew += nNew + (zNew[nNew]==' ');
          zOld += nOld + (zOld[nOld]==' ');
        }
        kpPrint("\n");
      }
      memcpy(azKpLast[k], zSt, sizeof(zSt));
    }
  }
  if( sqlite3_memory_used()-kpBase!=kpLastMem ){
    kpLastMem = sqlite3_memory_used()-kpBase;
    kpPrint("< mem %lld\n", (long long)kpLastMem);
  }
}
/* The filename a command gives: "-" is NULL, "''" the empty string, and "name?k=v&k2=v2" a name with URI
** parameters, laid out as the pager expects (name, 0, key, 0, value, 0, ..., 0). */
static const char *kpName(const char *zArg, char *zBuf, int nBuf){
  int i;
  if( strcmp(zArg, "-")==0 ) return 0;
  memset(zBuf, 0, nBuf);
  if( strcmp(zArg, "''")==0 ) return zBuf;
  for(i=0; zArg[i] && i<nBuf-4; i++){
    char c = zArg[i];
    zBuf[i] = (c=='?' || c=='&' || c=='=') ? 0 : c;
  }
  return zBuf;
}
static void kpPage(const char *zWhat, int rc, DbPage *pPg){
  if( pPg ){
    kpPrint("< %s %d pg%u ref%d fl%x %08x\n", zWhat, rc, pPg->pgno, (int)pPg->nRef, pPg->flags,
           kvHash((unsigned char*)pPg->pData, pPg->pPager ? pPg->pPager->pageSize : 0));
  }else{
    kpPrint("< %s %d null\n", zWhat, rc);
  }
}
/* Whether a command may run. The pager's functions rely on what the b-tree guarantees (a page to write is held
** and the pager is in a write transaction, ...), and a case in which an earlier command failed may no longer
** guarantee it: such a command prints "< skip" and does nothing. The port's test has the same rule. */
static int kpAllowed(char **a){
  static const char zPage[] = " page ref unref1 data fill write dontwrite rekey ";
  static const char zPager[] = " close names pagesize maxpage cachesize spill mmap shrink flags busy header pagecount"
      " shared get lookup begin commit1 commit2 commit rollback sync exlock savepoint sp truncimg move lockmode jmode"
      " okjmode jlimit flush clearcache info openwal ckpt sectorsize backup ";
  const char *c = a[0];
  char zKey[40];
  snprintf(zKey, sizeof(zKey), " %s ", c);
  if( strcmp(c, "open")==0 ) return apKp[atoi(a[1])]==0;
  if( strstr(zPage, zKey) ){
    DbPage *pPg = apKpPg[atoi(a[1])];
    int e;
    if( pPg==0 ) return 0;
    e = pPg->pPager->eState;
    if( strcmp(c, "write")==0 ) return ((e>=2 && e<=4) || e==6) && !pPg->pPager->readOnly;
    if( strcmp(c, "fill")==0 ) return (pPg->flags & PGHDR_WRITEABLE)!=0;
    if( strcmp(c, "unref1")==0 ) return pPg->pgno==1;
    return 1;
  }
  if( strstr(zPager, zKey) ){
    Pager *p = apKp[atoi(a[1])];
    int e;
    if( p==0 ) return 0;
    e = p->eState;
    if( strcmp(c, "maxpage")==0 || strcmp(c, "get")==0 || strcmp(c, "begin")==0 ) return e>=1;
    if( strcmp(c, "pagecount")==0 ) return e>=1 && e!=5;
    if( strcmp(c, "commit1")==0 || strcmp(c, "commit")==0 || strcmp(c, "savepoint")==0 ) return e>=2 && e<=4;
    if( strcmp(c, "commit2")==0 ) return p->errCode==0 && (e==2 || e==5);
    if( strcmp(c, "exlock")==0 ) return p->errCode!=0 || (e>=2 && e<=4);
    if( strcmp(c, "truncimg")==0 ) return e>=3 && e<=4 && p->dbSize>=(Pgno)atoll(a[2]);
    if( strcmp(c, "move")==0 ) return (e==3 || e==4) && apKpPg[atoi(a[2])]!=0;
    if( strcmp(c, "jmode")==0 ) return e<=2;
    if( strcmp(c, "shared")==0 ) return e<=1 && p->errCode==0 && sqlite3PcacheRefCount(p->pPCache)==0;
    if( strcmp(c, "openwal")==0 ) return atoi(a[2])!=0 || e==0;
    return 1;
  }
  return 1;
}
/* The commands about the files of the kv VFS and about the process, which every harness on that VFS has. Returns 0
** if the command is not one of them. */
static int katEnvCmd(char **a){
  int i;
  if( 0 ){
  }else if( strcmp(a[0], "sector")==0 ){
    kvSector = atoi(a[1]);
  }else if( strcmp(a[0], "devchar")==0 ){
    kvDevChar = atoi(a[1]);
  }else if( strcmp(a[0], "fail")==0 ){
    snprintf(kvFailOp, sizeof(kvFailOp), "%s", a[1]);
    kvFailN = atoi(a[2]);
    kvFailRc = atoi(a[3]);
    kvFailPersist = atoi(a[4]);
  }else if( strcmp(a[0], "chmod")==0 ){
    KvFile *p = kvFind(a[1]);
    if( p ) p->bReadonly = atoi(a[2]);
  }else if( strcmp(a[0], "moved")==0 ){
    /* moved name e: what the file answers to SQLITE_FCNTL_HAS_MOVED: 1 moved, 2 not moved, 0 no answer */
    KvFile *p = kvFind(a[1]);
    if( p ) p->eMoved = atoi(a[2]);
  }else if( strcmp(a[0], "put")==0 ){
    /* put name offset n seed: bytes seed, seed+1, ... written into the file, which is created if missing */
    KvFile *p = kvFind(a[1]);
    sqlite3_int64 off = atoll(a[2]);
    int nb = atoi(a[3]);
    if( p==0 ) p = kvCreate(a[1]);
    if( off+nb>p->n ) kvResize(p, off+nb);
    for(i=0; i<nb; i++) p->a[off+i] = (unsigned char)(atoi(a[4])+i);
  }else if( strcmp(a[0], "puts")==0 ){
    /* puts name text: the text and a zero byte appended to the file ("-": the zero byte alone) */
    KvFile *p = kvFind(a[1]);
    int nb = strcmp(a[2], "-")==0 ? 0 : (int)strlen(a[2]);
    sqlite3_int64 off;
    if( p==0 ) p = kvCreate(a[1]);
    off = p->n;
    kvResize(p, off+nb+1);
    memcpy(&p->a[off], a[2], nb);
  }else if( strcmp(a[0], "put4")==0 ){
    /* put4 name offset value: a big-endian 32-bit value */
    KvFile *p = kvFind(a[1]);
    sqlite3_int64 off = atoll(a[2]);
    unsigned v = (unsigned)atoll(a[3]);
    if( p==0 ) p = kvCreate(a[1]);
    if( off+4>p->n ) kvResize(p, off+4);
    p->a[off] = v>>24; p->a[off+1] = v>>16; p->a[off+2] = v>>8; p->a[off+3] = v;
  }else if( strcmp(a[0], "cp")==0 ){
    KvFile *p = kvFind(a[1]);
    KvFile *q = kvFind(a[2]);
    if( p ){
      if( q==0 ) q = kvCreate(a[2]);
      kvResize(q, 0);
      kvResize(q, p->n);
      memcpy(q->a, p->a, p->n);
    }
  }else if( strcmp(a[0], "rm")==0 ){
    KvFile *p = kvFind(a[1]);
    if( p ) kvUnlink(p);
  }else if( strcmp(a[0], "cut")==0 ){
    KvFile *p = kvFind(a[1]);
    if( p ) kvResize(p, atoll(a[2]));
  }else if( strcmp(a[0], "files")==0 ){
    KvFile *p;
    for(p=kvFiles; p; p=p->pNext){
      kpPrint("< file %s %lld %08x %d %d %d\n", p->zName, p->n, kvHash(p->a, p->n), p->nRef, p->nShared, p->eWriter);
    }
  }else if( strcmp(a[0], "cat")==0 ){
    KvFile *p = kvFind(a[1]);
    sqlite3_int64 off = atoll(a[2]);
    int nb = atoi(a[3]);
    kpPrint("< cat ");
    for(i=0; p && i<nb && off+i<p->n; i++) kpPrint("%02x", p->a[off+i]);
    kpPrint(".\n");
  }else if( strcmp(a[0], "seed")==0 ){
    sqlite3_test_control(SQLITE_TESTCTRL_PRNG_SEED, atoi(a[1]), (sqlite3*)0);
  }else if( strcmp(a[0], "heaplimit")==0 ){
    sqlite3_hard_heap_limit64(atoi(a[1])>0 ? sqlite3_memory_used()+atoi(a[1]) : 0);
  }else if( strcmp(a[0], "pending")==0 ){
    sqlite3PendingByte = atoi(a[1]);
  }else if( strcmp(a[0], "stmtspill")==0 ){
    sqlite3Config.nStmtSpill = atoi(a[1]);
  }else{
    return 0;
  }
  return 1;
}
static void katPagerCmd(char *zLine){
  char *a[16];
  char zNameBuf[256];
  int n = 0, i, rc;
  char *z = zLine;
  printf("> %s\n", zLine);
  while( *z && n<16 ){
    a[n++] = z;
    while( *z && *z!=' ' ) z++;
    if( *z ){ *z = 0; z++; }
  }
  for(i=n; i<16; i++) a[i] = (char*)"0";
#define KP(x) apKp[atoi(a[x])]
#define KG(x) apKpPg[atoi(a[x])]
  if( strcmp(a[0], "quiet")==0 ){
    /* quiet 1: the commands that follow print no results, until quiet 0, after which every state is printed whole */
    kpQuiet = atoi(a[1]);
    kvLogN = 0;
    kpLastMem = -1;
    for(i=0; i<KP_NPAGER; i++) azKpLast[i][0] = 0;
    return;
  }
  if( !kpAllowed(a) ){
    kpPrint("< skip\n");
  }else if( katEnvCmd(a) ){
    /* a command about the files or the process */
  }else if( strcmp(a[0], "open")==0 ){
    /* open k name nExtra flags vfsFlags [memdb] */
    int k = atoi(a[1]);
    sqlite3_vfs *pVfs = strcmp(a[6], "memdb")==0 ? sqlite3_vfs_find("memdb") : &kvVfs;
    rc = sqlite3PagerOpen(pVfs, &apKp[k], kpName(a[2], zNameBuf, sizeof(zNameBuf)), atoi(a[3]), atoi(a[4]),
                          atoi(a[5]), kpReinit);
    kpPrint("< open %d %d\n", rc, apKp[k]!=0);
  }else if( strcmp(a[0], "close")==0 ){
    /* the pages of the pager go with it */
    for(i=0; i<KP_NPAGE; i++){
      if( apKpPg[i] && apKpPg[i]->pPager==KP(1) ) apKpPg[i] = 0;
    }
    /* close k [1|2]: 1 with a connection, 2 with one that has SQLITE_NoCkptOnClose */
    if( atoi(a[2]) ){
      static sqlite3 kpDb;
      memset(&kpDb, 0, sizeof(kpDb));
      if( atoi(a[2])==2 ) kpDb.flags = SQLITE_NoCkptOnClose;
      rc = sqlite3PagerClose(KP(1), &kpDb);
    }else{
      rc = sqlite3PagerClose(KP(1), 0);
    }
    KP(1) = 0;
    kpPrint("< close %d\n", rc);
  }else if( strcmp(a[0], "names")==0 ){
    Pager *p = KP(1);
    const char *zF = sqlite3PagerFilename(p, 0);
    const char *zJ = sqlite3PagerJournalname(p);
    kpPrint("< names [%s] [%s] [%s] [%s] %s %d %d\n", zF, sqlite3PagerFilename(p, 1), zJ ? zJ : "~",
           p->zWal ? p->zWal : "~", sqlite3PagerVfs(p)->zName, sqlite3PagerFile(p)->pMethods!=0,
           sqlite3PagerJrnlFile(p)->pMethods!=0);
    /* the URI parameters after the name */
    kpPrint("< uri");
    zF += strlen(zF)+1;
    while( zF[0] ){
      kpPrint(" %s", zF);
      zF += strlen(zF)+1;
    }
    kpPrint(".\n");
  }else if( strcmp(a[0], "pagesize")==0 ){
    u32 sz = (u32)atoi(a[2]);
    rc = sqlite3PagerSetPagesize(KP(1), &sz, atoi(a[3]));
    kpPrint("< pagesize %d %u\n", rc, sz);
  }else if( strcmp(a[0], "maxpage")==0 ){
    kpPrint("< maxpage %u\n", sqlite3PagerMaxPageCount(KP(1), (Pgno)atoll(a[2])));
  }else if( strcmp(a[0], "cachesize")==0 ){
    sqlite3PagerSetCachesize(KP(1), atoi(a[2]));
  }else if( strcmp(a[0], "spill")==0 ){
    kpPrint("< spill %d\n", sqlite3PagerSetSpillsize(KP(1), atoi(a[2])));
  }else if( strcmp(a[0], "mmap")==0 ){
    sqlite3PagerSetMmapLimit(KP(1), 0);
  }else if( strcmp(a[0], "shrink")==0 ){
    sqlite3PagerShrink(KP(1));
  }else if( strcmp(a[0], "flags")==0 ){
    sqlite3PagerSetFlags(KP(1), (unsigned)atoi(a[2]));
  }else if( strcmp(a[0], "busy")==0 ){
    /* busy k n: the busy handler answers 1 the next n times it is called, then 0 */
    int k = atoi(a[1]);
    aKpBusy[k] = atoi(a[2]);
    sqlite3PagerSetBusyHandler(apKp[k], kpBusy, &aKpBusyArg[k]);
  }else if( strcmp(a[0], "header")==0 ){
    unsigned char aBuf[128];
    int nb = atoi(a[2]);
    memset(aBuf, 0xee, sizeof(aBuf));
    rc = sqlite3PagerReadFileheader(KP(1), nb, aBuf);
    kpPrint("< header %d ", rc);
    for(i=0; i<nb+2; i++) kpPrint("%02x", aBuf[i]);
    kpPrint("\n");
  }else if( strcmp(a[0], "pagecount")==0 ){
    int np = -1;
    sqlite3PagerPagecount(KP(1), &np);
    kpPrint("< pagecount %d\n", np);
  }else if( strcmp(a[0], "shared")==0 ){
    kpPrint("< shared %d\n", sqlite3PagerSharedLock(KP(1)));
  }else if( strcmp(a[0], "get")==0 ){
    /* get k slot pgno flags */
    DbPage *pPg = 0;
    rc = sqlite3PagerGet(KP(1), (Pgno)atoll(a[3]), &pPg, atoi(a[4]));
    KG(2) = pPg;
    kpPage("get", rc, pPg);
  }else if( strcmp(a[0], "lookup")==0 ){
    DbPage *pPg = sqlite3PagerLookup(KP(1), (Pgno)atoll(a[3]));
    KG(2) = pPg;
    kpPage("lookup", 0, pPg);
  }else if( strcmp(a[0], "page")==0 ){
    kpPage("page", sqlite3PagerPageRefcount(KG(1)), KG(1));
  }else if( strcmp(a[0], "ref")==0 ){
    sqlite3PagerRef(KG(1));
  }else if( strcmp(a[0], "unref")==0 ){
    sqlite3PagerUnref(KG(1));
    KG(1) = 0;
  }else if( strcmp(a[0], "unref1")==0 ){
    sqlite3PagerUnrefPageOne(KG(1));
    KG(1) = 0;
  }else if( strcmp(a[0], "data")==0 ){
    /* data slot offset n */
    unsigned char *aData = (unsigned char*)sqlite3PagerGetData(KG(1));
    kpPrint("< data ");
    for(i=0; i<atoi(a[3]); i++) kpPrint("%02x", aData[atoi(a[2])+i]);
    kpPrint(".\n");
  }else if( strcmp(a[0], "fill")==0 ){
    /* fill slot offset n seed: changes the content of a page (after "write") */
    unsigned char *aData = (unsigned char*)sqlite3PagerGetData(KG(1));
    for(i=0; i<atoi(a[3]); i++) aData[atoi(a[2])+i] = (unsigned char)(atoi(a[4])+i);
  }else if( strcmp(a[0], "write")==0 ){
    kpPrint("< write %d\n", sqlite3PagerWrite(KG(1)));
  }else if( strcmp(a[0], "dontwrite")==0 ){
    sqlite3PagerDontWrite(KG(1));
  }else if( strcmp(a[0], "begin")==0 ){
    kpPrint("< begin %d\n", sqlite3PagerBegin(KP(1), atoi(a[2]), atoi(a[3])));
  }else if( strcmp(a[0], "commit1")==0 ){
    /* commit1 k super noSync */
    kpPrint("< commit1 %d\n", sqlite3PagerCommitPhaseOne(KP(1), strcmp(a[2], "-")==0 ? 0 : a[2], atoi(a[3])));
  }else if( strcmp(a[0], "commit2")==0 ){
    kpPrint("< commit2 %d\n", sqlite3PagerCommitPhaseTwo(KP(1)));
  }else if( strcmp(a[0], "commit")==0 ){
    rc = sqlite3PagerCommitPhaseOne(KP(1), 0, 0);
    if( rc==SQLITE_OK ) rc = sqlite3PagerCommitPhaseTwo(KP(1));
    kpPrint("< commit %d\n", rc);
  }else if( strcmp(a[0], "rollback")==0 ){
    kpPrint("< rollback %d\n", sqlite3PagerRollback(KP(1)));
  }else if( strcmp(a[0], "sync")==0 ){
    kpPrint("< sync %d\n", sqlite3PagerSync(KP(1), strcmp(a[2], "-")==0 ? 0 : a[2]));
  }else if( strcmp(a[0], "exlock")==0 ){
    kpPrint("< exlock %d\n", sqlite3PagerExclusiveLock(KP(1)));
  }else if( strcmp(a[0], "savepoint")==0 ){
    kpPrint("< savepoint %d\n", sqlite3PagerOpenSavepoint(KP(1), atoi(a[2])));
  }else if( strcmp(a[0], "sp")==0 ){
    /* sp k op iSavepoint */
    kpPrint("< sp %d\n", sqlite3PagerSavepoint(KP(1), atoi(a[2]), atoi(a[3])));
  }else if( strcmp(a[0], "truncimg")==0 ){
    sqlite3PagerTruncateImage(KP(1), (Pgno)atoll(a[2]));
  }else if( strcmp(a[0], "move")==0 ){
    /* move k slot pgno isCommit */
    kpPrint("< move %d\n", sqlite3PagerMovepage(KP(1), KG(2), (Pgno)atoll(a[3]), atoi(a[4])));
  }else if( strcmp(a[0], "rekey")==0 ){
    sqlite3PagerRekey(KG(1), (Pgno)atoll(a[2]), (u16)atoi(a[3]));
  }else if( strcmp(a[0], "lockmode")==0 ){
    kpPrint("< lockmode %d\n", sqlite3PagerLockingMode(KP(1), atoi(a[2])));
  }else if( strcmp(a[0], "jmode")==0 ){
    rc = sqlite3PagerSetJournalMode(KP(1), atoi(a[2]));
    kpPrint("< jmode %d %d\n", rc, sqlite3PagerGetJournalMode(KP(1)));
  }else if( strcmp(a[0], "okjmode")==0 ){
    kpPrint("< okjmode %d\n", sqlite3PagerOkToChangeJournalMode(KP(1)));
  }else if( strcmp(a[0], "jlimit")==0 ){
    kpPrint("< jlimit %lld\n", (long long)sqlite3PagerJournalSizeLimit(KP(1), atoll(a[2])));
  }else if( strcmp(a[0], "flush")==0 ){
    kpPrint("< flush %d\n", sqlite3PagerFlush(KP(1)));
  }else if( strcmp(a[0], "clearcache")==0 ){
    sqlite3PagerClearCache(KP(1));
  }else if( strcmp(a[0], "info")==0 ){
    Pager *p = KP(1);
    u64 v = 100;
    sqlite3PagerCacheStat(p, atoi(a[2]), atoi(a[3]), &v);
    kpPrint("< info %d %d %d %d %llu %u %d %d\n", sqlite3PagerIsreadonly(p), sqlite3PagerIsMemdb(p),
           sqlite3PagerMemUsed(p), sqlite3PagerWalSupported(p), (unsigned long long)v,
           sqlite3PagerDataVersion(p), sqlite3PagerWalCallback(p), sqlite3PagerTempSpace(p)!=0);
  }else if( strcmp(a[0], "openwal")==0 ){
    int bOpen = 0;
    rc = sqlite3PagerOpenWal(KP(1), atoi(a[2]) ? &bOpen : 0);
    kpPrint("< openwal %d %d\n", rc, bOpen);
  }else if( strcmp(a[0], "ckpt")==0 ){
    int nLog = -1, nCkpt = -1;
    rc = sqlite3PagerCheckpoint(KP(1), 0, atoi(a[2]), &nLog, &nCkpt);
    kpPrint("< ckpt %d %d %d\n", rc, nLog, nCkpt);
  }else if( strcmp(a[0], "backup")==0 ){
    /* backup k on: attaches the backup of pager k, or detaches it */
    int k = atoi(a[1]);
    memset(&aKpBackup[k], 0, sizeof(aKpBackup[k]));
    kpBackupBtree.pBt = &kpBackupBt;
    aKpBackup[k].pSrc = &kpBackupBtree;
    *sqlite3PagerBackupPtr(apKp[k]) = atoi(a[2]) ? &aKpBackup[k] : 0;
  }else if( strcmp(a[0], "sectorsize")==0 ){
    kpPrint("< sectorsize %d\n", sqlite3SectorSize(sqlite3PagerFile(KP(1))));
  }else{
    kpPrint("< unknown command %s\n", a[0]);
  }
#undef KP
#undef KG
  for(i=0; i<KP_NPAGER; i++){
    if( aKpBackup[i].iNext ){
      kvLog("backup %d restarted", i);
      aKpBackup[i].iNext = 0;
    }
  }
  if( kpQuiet ) kvLogDrop();
  kvLogFlush();
  kpState();
}
static void katPagerEnd(void){
  int k;
  /* what a case left open is closed, and its settings undone */
  for(k=0; k<KP_NPAGE; k++) apKpPg[k] = 0;
  for(k=0; k<KP_NPAGER; k++){
    if( apKp[k] ){ sqlite3PagerClose(apKp[k], 0); apKp[k] = 0; }
    aKpBusy[k] = 0;
    aKpBackup[k].iNext = 0;
    azKpLast[k][0] = 0;
  }
  kvLogN = 0;
  kpQuiet = 0;
  /* a hard limit lowers the soft limit, which stays when the hard limit goes */
  sqlite3_hard_heap_limit64(0);
  sqlite3_soft_heap_limit64(0);
  sqlite3PendingByte = 0x40000000;
  sqlite3Config.nStmtSpill = 64*1024;
  kpBase = 0;
}
/* Runs one case: its commands, with the line "---" replaced by a command that arms a fault (zArm), or left out. */
static void (*katCaseCmd)(char*) = katPagerCmd;
static void (*katCaseEnd)(void) = katPagerEnd;
static void katPagerCase(int iCase, char **azLine, int nLine, const char *zArm){
  int i;
  printf("case %d\n", iCase);
  kvReset();
  sqlite3_test_control(SQLITE_TESTCTRL_PRNG_SEED, 1000+iCase, (sqlite3*)0);
  kpBase = sqlite3_memory_used();
  kpLastMem = -1;
  /* what comes before the fault is the same in every run of a sweep: its results are not printed */
  if( zArm ){
    char zQuiet[16] = "quiet 1";
    katCaseCmd(zQuiet);
  }
  for(i=0; i<nLine; i++){
    char zCmd[1024];
    if( strcmp(azLine[i], "---")==0 ){
      char zQuiet[16] = "quiet 0";
      if( zArm==0 ) continue;
      katCaseCmd(zQuiet);
      snprintf(zCmd, sizeof(zCmd), "%s", zArm);
    }else{
      snprintf(zCmd, sizeof(zCmd), "%s", azLine[i]);
    }
    katCaseCmd(zCmd);
  }
  katCaseEnd();
}
/* The cases are read from a file (oracle/kat/pager.cases): one command per line, a blank line between cases,
** "#" starting a comment. A case whose first line is a sweep is run many times, each a case of its own:
**   sweep RC PERSIST   at its line "---" the N-th following call to the VFS is made to fail with RC, for N = 1,
**                      2, ... until a run in which no call failed
**   sweepmem STEP MAX  at its line "---" the heap limit is set STEP, 2*STEP, ... MAX bytes above the memory in
**                      use */
static void katCases(const char *zFile, const char *zHeader){
  FILE *f = fopen(zFile, "r");
  static char *azLine[4096];
  char zLine[1024];
  int nLine = 0;
  int iCase = 0;
  int bEof = 0;
  int i;
  if( f==0 ){ fprintf(stderr, "cannot read %s\n", zFile); exit(1); }
  sqlite3_initialize();
  printf("%s", zHeader);
  while( !bEof ){
    int n;
    if( fgets(zLine, sizeof(zLine), f)==0 ){
      bEof = 1;
      n = 0;
    }else{
      n = (int)strlen(zLine);
      while( n>0 && (zLine[n-1]=='\n' || zLine[n-1]=='\r' || zLine[n-1]==' ') ) zLine[--n] = 0;
      if( zLine[0]=='#' ) continue;
    }
    if( n>0 ){
      if( nLine<4096 ) azLine[nLine++] = sqlite3_mprintf("%s", zLine);
      continue;
    }
    if( nLine==0 ) continue;
    if( strncmp(azLine[0], "sweep ", 6)==0 ){
      int rcFail = 0, bPersist = 0, nFail;
      sscanf(azLine[0], "sweep %d %d", &rcFail, &bPersist);
      for(nFail=1; nFail<1000; nFail++){
        char zArm[64];
        int bFired;
        snprintf(zArm, sizeof(zArm), "fail * %d %d %d", nFail, rcFail, bPersist);
        katPagerCase(iCase++, &azLine[1], nLine-1, zArm);
        bFired = kvFailFired;
        if( !bFired ) break;
      }
    }else if( strncmp(azLine[0], "sweepmem ", 9)==0 ){
      int nStep = 0, nMax = 0, nHeap;
      sscanf(azLine[0], "sweepmem %d %d", &nStep, &nMax);
      for(nHeap=nStep; nStep>0 && nHeap<=nMax; nHeap+=nStep){
        char zArm[64];
        snprintf(zArm, sizeof(zArm), "heaplimit %d", nHeap);
        katPagerCase(iCase++, &azLine[1], nLine-1, zArm);
      }
    }else{
      katPagerCase(iCase++, azLine, nLine, 0);
    }
    for(i=0; i<nLine; i++) sqlite3_free(azLine[i]);
    nLine = 0;
  }
  fclose(f);
}
static void katPager(const char *zFile){
  katCases(zFile,
         "# pager.c on the kv and memdb VFSes (oracle/kat): \"> command\", then its results, the VFS calls it\n"
         "# made (\"< io\"), the state of each open pager (\"< st\") and the memory in use (\"< mem\"), the last\n"
         "# two when they changed\n");
}
/*
** The b-tree (btree.c) on the kv VFS: "kat btree FILE" runs the cases of FILE (oracle/kat/btree.cases). A case is a
** list of commands on up to four b-trees and eight cursors of one connection. Each command prints its results,
** then the calls the VFS received as a count and a hash ("< io"), the state of each open b-tree ("< bt") and of
** each open cursor ("< cu") when it changed, and the memory in use when it changed ("< mem").
*/
#define KB_NBTREE 4
#define KB_NCUR 8
static sqlite3 *kbDb = 0;
static Btree *apKb[KB_NBTREE];
static BtCursor *apKbCur[KB_NCUR];
static int aKbCurBt[KB_NCUR];              /* the b-tree of each cursor */
static KeyInfo *apKbKey[3];                /* [n]: an index of n key fields out of 2 */
static int kbBusyN = 0;
static char azKbLast[KB_NBTREE][512];
static char azKbCurLast[KB_NCUR][512];
static u64 kbDbFlags = 0;
static sqlite3_int64 aKbBlobSize[KB_NCUR];  /* the size of the row a cursor was made to write in */
static int aKbFailed[KB_NBTREE];           /* a write of the b-tree failed, and it was not rolled back since */
static int kbProgressK = 0;     /* the call of the progress handler that answers 1; 0: none */
static int kbProgressN = 0;     /* the calls of the progress handler so far */
static int kbProgress(void *pArg){
  int r;
  kbProgressN++;
  r = kbProgressN==kbProgressK;
  kvLog("progress %d %d", kbProgressN, r);
  return r;
}
static int kbBusy(void *pArg, int n){
  if( kbBusyN>0 ){
    kbBusyN--;
    kvLog("busy %d 1", n);
    return 1;
  }
  kvLog("busy %d 0", n);
  return 0;
}
/* Prints the fields of a state that changed since it was last printed (all of them the first time). */
static void kbDiff(const char *zTag, int k, char *zLast, const char *zSt){
  if( strcmp(zSt, zLast)!=0 ){
    if( zLast[0]==0 ){
      kpPrint("< %s %d %s\n", zTag, k, zSt);
    }else{
      const char *zNew = zSt;
      const char *zOld = zLast;
      kpPrint("< %s %d", zTag, k);
      while( *zNew ){
        int nNew = (int)strcspn(zNew, " ");
        int nOld = (int)strcspn(zOld, " ");
        if( nNew!=nOld || memcmp(zNew, zOld, nNew)!=0 ) kpPrint(" %.*s", nNew, zNew);
        zNew += nNew + (zNew[nNew]==' ');
        zOld += nOld + (zOld[nOld]==' ');
      }
      kpPrint("\n");
    }
    snprintf(zLast, 512, "%s", zSt);
  }
}
static void kbState(void){
  int k, i;
  for(k=0; k<KB_NBTREE; k++){
    Btree *p = apKb[k];
    BtShared *pBt;
    Pager *pPager;
    BtCursor *pC;
    int nCur = 0;
    char zSt[512];
    if( p==0 ){ azKbLast[k][0] = 0; continue; }
    pBt = p->pBt;
    pPager = pBt->pPager;
    for(pC=pBt->pCursor; pC; pC=pC->pNext) nCur++;
    snprintf(zSt, sizeof(zSt),
        "it%d nt%d np%u fl%x ps%u us%u av%d iv%d dt%d ml%d mn%d xl%d nl%d m1%d of%x p1%d nc%d hc%d ts%d pf%d"
        " T%d ib%d bk%d dv%u pe%d pl%d ds%u rf%lld",
        pBt->inTransaction, pBt->nTransaction, pBt->nPage, pBt->btsFlags, pBt->pageSize, pBt->usableSize,
        pBt->autoVacuum, pBt->incrVacuum, pBt->bDoTruncate, pBt->maxLocal, pBt->minLocal, pBt->maxLeaf,
        pBt->minLeaf, pBt->max1bytePayload, pBt->openFlags, pBt->pPage1!=0, nCur, pBt->pHasContent!=0,
        pBt->pTmpSpace!=0, pBt->nPreformatSize, p->inTrans, p->hasIncrblobCur, p->nBackup, p->iBDataVersion,
        pPager->eState, pPager->eLock, pPager->dbSize, (long long)sqlite3PcacheRefCount(pPager->pPCache));
    kbDiff("bt", k, azKbLast[k], zSt);
  }
  for(k=0; k<KB_NCUR; k++){
    BtCursor *pC = apKbCur[k];
    char zSt[512];
    int n;
    if( pC==0 ){ azKbCurLast[k][0] = 0; continue; }
    n = snprintf(zSt, sizeof(zSt), "e%d f%x pf%x h%x sk%d ip%d ix%d ik%d r%u nk%lld k%d",
        pC->eState, pC->curFlags, pC->curPagerFlags, pC->hints, pC->skipNext, pC->iPage, pC->ix, pC->curIntKey,
        pC->pgnoRoot, (long long)pC->nKey, pC->pKey!=0);
    if( pC->info.nSize ){
      n += snprintf(&zSt[n], sizeof(zSt)-n, " in%u.%lld.%u.%u", pC->info.nSize, (long long)pC->info.nKey,
                    pC->info.nPayload, pC->info.nLocal);
    }else{
      n += snprintf(&zSt[n], sizeof(zSt)-n, " in0");
    }
    n += snprintf(&zSt[n], sizeof(zSt)-n, " pg");
    for(i=0; i<pC->iPage; i++){
      n += snprintf(&zSt[n], sizeof(zSt)-n, "%u.%u/", pC->apPage[i]->pgno, pC->aiIdx[i]);
    }
    if( pC->iPage>=0 ) n += snprintf(&zSt[n], sizeof(zSt)-n, "%u", pC->pPage->pgno);
    kbDiff("cu", k, azKbCurLast[k], zSt);
  }
  if( sqlite3_memory_used()-kpBase!=kpLastMem ){
    kpLastMem = sqlite3_memory_used()-kpBase;
    kpPrint("< mem %lld\n", (long long)kpLastMem);
  }
}
/* The bytes of a row: byte i of the content of seed s. */
static unsigned char kbByte(int s, int i){
  return (unsigned char)(s*131 + i*7 + (i>>8)*13);
}
static unsigned char *kbData(int n, int seed){
  unsigned char *a = (unsigned char*)malloc(n>0 ? n : 1);
  int i;
  for(i=0; i<n; i++) a[i] = kbByte(seed, i);
  return a;
}
/* An index key: the record of an integer (8 bytes) and a blob of nBlob bytes of a seed. */
static unsigned char *kbRecord(sqlite3_int64 iKey, int nBlob, int seed, int *pnRec){
  unsigned char *a = (unsigned char*)malloc(nBlob+32);
  int n = 0, i, nHdr;
  nHdr = 2 + sqlite3VarintLen(12+2*(u64)nBlob);
  a[n++] = (unsigned char)nHdr;
  a[n++] = 6;
  n += sqlite3PutVarint(&a[n], 12+2*(u64)nBlob);
  for(i=0; i<8; i++) a[n++] = (unsigned char)(((u64)iKey)>>(56-8*i));
  for(i=0; i<nBlob; i++) a[n++] = kbByte(seed, i);
  *pnRec = n;
  return a;
}
/* A hash of the whole payload of the row a cursor is on, or of its error. */
static unsigned kbRowHash(BtCursor *pC){
  u32 n = sqlite3BtreePayloadSize(pC);
  unsigned char *a = (unsigned char*)malloc(n+1);
  int rc = sqlite3BtreePayload(pC, 0, n, a);
  unsigned h = rc ? 0xE0000000u+rc : kvHash(a, n);
  free(a);
  return h;
}
static int kbInsert(BtCursor *pC, sqlite3_int64 iKey, int nData, int seed, int nZero, int flags, int seek){
  BtreePayload x;
  unsigned char *a = kbData(nData, seed);
  int rc;
  memset(&x, 0, sizeof(x));
  x.nKey = iKey;
  x.pData = a;
  x.nData = nData;
  x.nZero = nZero;
  rc = sqlite3BtreeInsert(pC, &x, flags, seek);
  free(a);
  return rc;
}
static int kbIndexInsert(BtCursor *pC, sqlite3_int64 iKey, int nBlob, int seed, int flags, int seek, int bMem){
  BtreePayload x;
  int nRec = 0;
  unsigned char *a = kbRecord(iKey, nBlob, seed, &nRec);
  UnpackedRecord *pR = 0;
  int rc;
  memset(&x, 0, sizeof(x));
  x.pKey = a;
  x.nKey = nRec;
  if( bMem ){
    pR = sqlite3VdbeAllocUnpackedRecord(pC->pKeyInfo);
    if( pR==0 ){ free(a); return SQLITE_NOMEM; }
    sqlite3VdbeRecordUnpack(pC->pKeyInfo, nRec, a, pR);
    x.aMem = pR->aMem;
    x.nMem = pR->nField;
  }
  rc = sqlite3BtreeInsert(pC, &x, flags, seek);
  if( pR ) sqlite3DbFree(kbDb, pR);
  free(a);
  return rc;
}
static int kbIndexSeek(BtCursor *pC, sqlite3_int64 iKey, int nBlob, int seed, int defaultRc, int nField,
                       int *pRes, int *pEq){
  int nRec = 0;
  unsigned char *a = kbRecord(iKey, nBlob, seed, &nRec);
  UnpackedRecord *pR = sqlite3VdbeAllocUnpackedRecord(pC->pKeyInfo);
  int rc;
  if( pR==0 ){ free(a); return SQLITE_NOMEM; }
  sqlite3VdbeRecordUnpack(pC->pKeyInfo, nRec, a, pR);
  pR->default_rc = (i8)defaultRc;
  if( nField>0 ) pR->nField = (u16)nField;
  pR->eqSeen = 0;                  /* as OP_SeekGE does: sqlite3VdbeRecordUnpack leaves it unset */
  rc = sqlite3BtreeIndexMoveto(pC, pR, pRes);
  *pEq = pR->eqSeen;
  sqlite3DbFree(kbDb, pR);
  free(a);
  return rc;
}
static int kbWritable(BtCursor *pC){
  return pC && (pC->curFlags & BTCF_WriteFlag)!=0 && pC->pBt->inTransaction==TRANS_WRITE
      && (pC->pBt->btsFlags & BTS_READ_ONLY)==0;
}
/* Whether a command may run: the b-tree's functions rely on what the VDBE guarantees (a transaction is open, a
** cursor that is read is on a row, ...), and a case in which an earlier command failed may no longer guarantee
** it. Such a command prints "< skip" and does nothing. The port's test has the same rule. */
static int kbAllowed(char **a){
  static const char zBt[] = " close pagesize info cachesize spill mmap flags maxpage secure autovac begin commit1"
      " commit2 commit rollback stmt sp incrvac create drop clear meta setmeta newdb setversion checkpoint"
      " clearcache lastpage tripall dump dumpv check ";
  static const char zWr[] = " commit1 stmt sp incrvac create drop clear setmeta newdb ";
  static const char zRd[] = " meta lastpage dump dumpv check ";
  static const char zCur[] = " closecur first last next prev eof seek iseek insert iinsert delete key size data"
      " datac fetch maxrec offset count rowest pin unpin hints hasmoved restore clearcur putdata incrblob cleartab"
      " scan rscan fill ifill delrange idel idelrange ";
  static const char zValid[] = " key size data fetch offset maxrec ";
  static const char zRange[] = " data datac putdata ";
  static const char zWrCur[] = " insert iinsert delete putdata cleartab fill ifill delrange idel idelrange ";
  static const char zAfterFail[] = " rollback close closecur info ";
  const char *c = a[0];
  char zKey[40];
  snprintf(zKey, sizeof(zKey), " %s ", c);
  if( strcmp(c, "open")==0 ) return apKb[atoi(a[1])]==0;
  /* after a write failed, the VDBE rolls back: nothing else is done with the b-tree or its cursors */
  if( strstr(zAfterFail, zKey)==0 ){
    if( strstr(zBt, zKey) && aKbFailed[atoi(a[1])] ) return 0;
    if( strcmp(c, "cursor")==0 && aKbFailed[atoi(a[2])] ) return 0;
    if( strcmp(c, "transfer")==0 && apKbCur[atoi(a[2])] && aKbFailed[aKbCurBt[atoi(a[2])]] ) return 0;
    if( (strstr(zCur, zKey) || strcmp(c, "transfer")==0) && apKbCur[atoi(a[1])] && aKbFailed[aKbCurBt[atoi(a[1])]] ){
      return 0;
    }
  }
  if( strstr(zBt, zKey) ){
    Btree *p = apKb[atoi(a[1])];
    if( p==0 ) return 0;
    /* a transaction ends with its cursors closed, unless another statement is reading (dbreads 2): then it
    ** becomes a read transaction */
    if( strcmp(c, "commit")==0 || strcmp(c, "commit2")==0 || strcmp(c, "rollback")==0 ){
      BtCursor *pC;
      int nRead = 0, nWrite = 0;       /* cursors that the command leaves usable */
      int bOthers = kbDb->nVdbeRead>1;
      for(pC=p->pBt->pCursor; pC; pC=pC->pNext){
        if( pC->eState==CURSOR_FAULT ) continue;
        if( pC->curFlags & BTCF_WriteFlag ) nWrite++; else nRead++;
      }
      if( strcmp(c, "rollback")==0 ){
        /* a rollback with a trip code trips the write cursors, or every cursor; without one it has no write
        ** cursor */
        if( atoi(a[2])==0 ){
          if( nWrite>0 || (nRead>0 && !bOthers) ) return 0;
        }else if( atoi(a[3])!=0 && nRead>0 && !bOthers ){
          return 0;
        }
      }else if( nRead+nWrite>0 && !bOthers && p->inTrans!=TRANS_NONE ){
        return 0;
      }
    }
    if( strcmp(c, "commit2")==0 && p->inTrans==TRANS_WRITE ){
      /* the second phase of a commit follows a first phase that succeeded */
      int e = p->pBt->pPager->eState;
      return e==PAGER_WRITER_LOCKED || e==PAGER_WRITER_FINISHED;
    }
    if( strstr(zWr, zKey) ) return p->inTrans==TRANS_WRITE && p->pBt->inTransaction==TRANS_WRITE;
    if( strstr(zRd, zKey) ) return p->inTrans!=TRANS_NONE;
    /* the largest page count is asked of a pager that has read the size of its file */
    if( strcmp(c, "maxpage")==0 ) return p->pBt->pPager->eState!=PAGER_OPEN;
    return 1;
  }
  if( strcmp(c, "cursor")==0 ){
    Btree *p = apKb[atoi(a[2])];
    if( p==0 || apKbCur[atoi(a[1])]!=0 || p->inTrans==TRANS_NONE ) return 0;
    if( atoi(a[4]) && (p->inTrans!=TRANS_WRITE || (p->pBt->btsFlags & BTS_READ_ONLY)!=0) ) return 0;
    return 1;
  }
  if( strcmp(c, "transfer")==0 ){
    BtCursor *pD = apKbCur[atoi(a[1])];
    BtCursor *pS = apKbCur[atoi(a[2])];
    return kbWritable(pD) && pS!=0 && pS->eState==CURSOR_VALID && pD->iPage>=0
        && (pD->pKeyInfo==0)==(pS->pKeyInfo==0);
  }
  if( strstr(zCur, zKey) ){
    BtCursor *pC = apKbCur[atoi(a[1])];
    if( pC==0 ) return 0;
    if( strcmp(c, "key")==0 && pC->pKeyInfo!=0 ) return 0;
    /* bytes are read and written inside the row. A cursor that is not on a row is given to the checked read
    ** and to the write when it has no row to go back to, or, the checked read, for no bytes */
    if( strstr(zRange, zKey) ){
      if( pC->pBtree->inTrans==TRANS_NONE ) return 0;
      if( strcmp(c, "putdata")==0 && (!kbWritable(pC) || pC->pKeyInfo!=0 || (pC->curFlags & BTCF_Incrblob)==0) ) return 0;
      if( pC->eState==CURSOR_VALID ) return atoll(a[2])+atoll(a[3])<=(sqlite3_int64)sqlite3BtreePayloadSize(pC);
      if( strcmp(c, "data")==0 ) return 0;
      if( pC->eState==CURSOR_INVALID ) return 1;
      /* a cursor made to write in a row goes back to that row */
      if( pC->curFlags & BTCF_Incrblob ) return atoll(a[2])+atoll(a[3])<=aKbBlobSize[atoi(a[1])];
      return strcmp(c, "datac")==0 && atoll(a[2])==0 && atoll(a[3])==0;
    }
    /* the number of rows is estimated from a leaf */
    if( strcmp(c, "rowest")==0 ) return pC->eState==CURSOR_VALID && pC->pPage->leaf;
    if( strstr(zValid, zKey) ) return pC->eState==CURSOR_VALID;
    if( strcmp(c, "incrblob")==0 ) return pC->eState==CURSOR_VALID && pC->pKeyInfo==0;
    if( strstr(zWrCur, zKey) ){
      if( !kbWritable(pC) ) return 0;
      if( strcmp(c, "insert")==0 && atoi(a[7])!=0 ) return pC->pKeyInfo==0 && pC->iPage>=0;
      if( strcmp(c, "iinsert")==0 && atoi(a[6])!=0 ) return pC->pKeyInfo!=0 && pC->iPage>=0;
      if( strcmp(c, "insert")==0 || strcmp(c, "fill")==0 || strcmp(c, "delrange")==0 ) return pC->pKeyInfo==0;
      if( strcmp(c, "iinsert")==0 || strcmp(c, "ifill")==0 || strcmp(c, "idel")==0 || strcmp(c, "idelrange")==0 ){
        return pC->pKeyInfo!=0;
      }
      return 1;
    }
    if( strcmp(c, "seek")==0 ) return pC->pKeyInfo==0 && pC->pBtree->inTrans!=TRANS_NONE;
    if( strcmp(c, "iseek")==0 ) return pC->pKeyInfo!=0 && pC->pBtree->inTrans!=TRANS_NONE;
    /* a cursor is restored when it is found to have moved */
    if( strcmp(c, "restore")==0 ) return pC->eState!=CURSOR_VALID && pC->pBtree->inTrans!=TRANS_NONE;
    if( strcmp(c, "closecur")!=0 && strcmp(c, "eof")!=0 && strcmp(c, "pin")!=0 && strcmp(c, "unpin")!=0
     && strcmp(c, "hints")!=0 && strcmp(c, "hasmoved")!=0 && strcmp(c, "clearcur")!=0 && strcmp(c, "incrblob")!=0 ){
      /* the cursor moves or reads: its b-tree is in a transaction */
      return pC->pBtree->inTrans!=TRANS_NONE;
    }
    return 1;
  }
  return 1;
}
/* Closes a b-tree, its cursors first. A b-tree opened for one table closes with its last cursor. */
static int kbClose(int k){
  int bSingle = (apKb[k]->pBt->openFlags & BTREE_SINGLE)!=0;
  int nClosed = 0, i, rc = 0;
  for(i=0; i<KB_NCUR; i++){
    if( apKbCur[i] && aKbCurBt[i]==k ){
      sqlite3BtreeCloseCursor(apKbCur[i]);
      sqlite3_free(apKbCur[i]);
      apKbCur[i] = 0;
      nClosed++;
    }
  }
  if( !bSingle || nClosed==0 ) rc = sqlite3BtreeClose(apKb[k]);
  apKb[k] = 0;
  aKbFailed[k] = 0;
  return rc;
}
/* "dbbt": the b-trees of the connection's databases before a case put the harness's in their place */
static Btree *apKbDbBt[2];
static int bKbDbBt;
static void kbDbBtRestore(void){
  if( bKbDbBt ){
    kbDb->aDb[0].pBt = apKbDbBt[0];
    kbDb->aDb[1].pBt = apKbDbBt[1];
    bKbDbBt = 0;
  }
}
static void katBtreeCmd(char *zLine){
  static const char zWrite[] = " insert iinsert delete fill ifill delrange idel idelrange create drop clear cleartab"
      " setmeta incrvac putdata transfer newdb commit1 commit stmt sp setversion ";
  char *a[16];
  char zNameBuf[256];
  char zKey[40];
  int n = 0, i, rc = 0;
  int iBt = -1;                    /* the b-tree of the command */
  char *z = zLine;
  printf("> %s\n", zLine);
  if( zLine[0]=='v' && zLine[1]==' ' ){
    /* v command...: a command of the interpreter's harness (kvCommand), on this connection: a program that runs
    ** on the b-trees that "dbbt" made the connection's databases. kvCommand prints its answers itself: in quiet
    ** mode they go nowhere. */
    int fdOut = -1;
    if( kpQuiet ){
      int fdNull = open("/dev/null", O_WRONLY);
      fflush(stdout);
      fdOut = dup(1);
      dup2(fdNull, 1);
      close(fdNull);
    }
    kvDb = kbDb;
    kvNoEcho = 1;
    kvNoInit = 1;
    kvCommand(zLine + 2);
    kvNoEcho = 0;
    if( fdOut>=0 ){
      fflush(stdout);
      dup2(fdOut, 1);
      close(fdOut);
    }
    if( kpQuiet ) kvLogDrop();
    kvLogFlush();
    kbState();
    return;
  }
  while( *z && n<16 ){
    a[n++] = z;
    while( *z && *z!=' ' ) z++;
    if( *z ){ *z = 0; z++; }
  }
  for(i=n; i<16; i++) a[i] = (char*)"0";
#define KB(x) apKb[atoi(a[x])]
#define KC(x) apKbCur[atoi(a[x])]
  if( strcmp(a[0], "quiet")==0 ){
    /* quiet 1: the commands that follow print no results, until quiet 0, after which every state is printed whole */
    kpQuiet = atoi(a[1]);
    kvLogDrop();
    kpLastMem = -1;
    for(i=0; i<KB_NBTREE; i++) azKbLast[i][0] = 0;
    for(i=0; i<KB_NCUR; i++) azKbCurLast[i][0] = 0;
    return;
  }
  snprintf(zKey, sizeof(zKey), " %s ", a[0]);
  if( !kbAllowed(a) ){
    kpPrint("< skip\n");
    zKey[0] = 0;
  }else if( katEnvCmd(a) ){
    /* a command about the files or the process */
  }else if( strcmp(a[0], "dbflags")==0 ){
    /* dbflags n: the flags of the connection, added to its own */
    kbDb->flags = kbDbFlags | (u64)atoll(a[1]);
  }else if( strcmp(a[0], "dbreads")==0 ){
    /* dbreads n: the number of statements of the connection that are reading */
    kbDb->nVdbeRead = atoi(a[1]);
  }else if( strcmp(a[0], "dbsp")==0 ){
    kbDb->nSavepoint = atoi(a[1]);
  }else if( strcmp(a[0], "dbbt")==0 ){
    /* dbbt i b: database i of the connection (0 main, 1 temp) is b-tree b, or has none (b -1), until the case
    ** ends */
    if( !bKbDbBt ){
      apKbDbBt[0] = kbDb->aDb[0].pBt;
      apKbDbBt[1] = kbDb->aDb[1].pBt;
      bKbDbBt = 1;
    }
    kbDb->aDb[atoi(a[1])].pBt = atoi(a[2])<0 ? 0 : apKb[atoi(a[2])];
  }else if( strcmp(a[0], "progress")==0 ){
    /* progress n k: a progress handler called every n steps, that answers 1 (interrupt) at its k-th call and 0 at
    ** the others (k 0: always 0); n 0 removes it */
    kbProgressK = atoi(a[2]);
    kbProgressN = 0;
    sqlite3_progress_handler(kbDb, atoi(a[1]), atoi(a[1])>0 ? kbProgress : 0, 0);
  }else if( strcmp(a[0], "interrupt")==0 ){
    /* interrupt v: sets (1) or clears (0) the connection's interrupted flag */
    AtomicStore(&kbDb->u1.isInterrupted, atoi(a[1]));
  }else if( strcmp(a[0], "busy")==0 ){
    /* busy n: the busy handler answers 1 the next n times it is called, then 0 */
    kbBusyN = atoi(a[1]);
  }else if( strcmp(a[0], "open")==0 ){
    /* open b name flags vfsFlags */
    int k = atoi(a[1]);
    rc = sqlite3BtreeOpen(&kvVfs, kpName(a[2], zNameBuf, sizeof(zNameBuf)), kbDb, &apKb[k], atoi(a[3]), atoi(a[4]));
    kpPrint("< open %d %d\n", rc, apKb[k]!=0);
    aKbFailed[k] = 0;
  }else if( strcmp(a[0], "close")==0 ){
    int k = atoi(a[1]);
    rc = kbClose(k);
    kpPrint("< close %d\n", rc);
  }else if( strcmp(a[0], "pagesize")==0 ){
    /* pagesize b size reserve fix */
    rc = sqlite3BtreeSetPageSize(KB(1), atoi(a[2]), atoi(a[3]), atoi(a[4]));
    kpPrint("< pagesize %d %d\n", rc, sqlite3BtreeGetPageSize(KB(1)));
  }else if( strcmp(a[0], "info")==0 ){
    Btree *p = KB(1);
    const char *zJ = sqlite3BtreeGetJournalname(p);
    kpPrint("< info %d %d %d %d %d %d %d %d [%s] [%s] %d %d\n", sqlite3BtreeGetPageSize(p),
        sqlite3BtreeGetReserveNoMutex(p), sqlite3BtreeGetRequestedReserve(p), sqlite3BtreeGetAutoVacuum(p),
        sqlite3BtreeIsReadonly(p), sqlite3BtreeTxnState(p), sqlite3BtreeIsInBackup(p), sqlite3BtreeSchemaLocked(p),
        sqlite3BtreeGetFilename(p), zJ ? zJ : "~", sqlite3BtreeSecureDelete(p, -1), sqlite3HeaderSizeBtree());
  }else if( strcmp(a[0], "cachesize")==0 ){
    kpPrint("< cachesize %d\n", sqlite3BtreeSetCacheSize(KB(1), atoi(a[2])));
  }else if( strcmp(a[0], "spill")==0 ){
    kpPrint("< spill %d\n", sqlite3BtreeSetSpillSize(KB(1), atoi(a[2])));
  }else if( strcmp(a[0], "mmap")==0 ){
    kpPrint("< mmap %d\n", sqlite3BtreeSetMmapLimit(KB(1), atoll(a[2])));
  }else if( strcmp(a[0], "flags")==0 ){
    kpPrint("< flags %d\n", sqlite3BtreeSetPagerFlags(KB(1), (unsigned)atoi(a[2])));
  }else if( strcmp(a[0], "maxpage")==0 ){
    kpPrint("< maxpage %u\n", sqlite3BtreeMaxPageCount(KB(1), (Pgno)atoll(a[2])));
  }else if( strcmp(a[0], "secure")==0 ){
    kpPrint("< secure %d\n", sqlite3BtreeSecureDelete(KB(1), atoi(a[2])));
  }else if( strcmp(a[0], "autovac")==0 ){
    kpPrint("< autovac %d\n", sqlite3BtreeSetAutoVacuum(KB(1), atoi(a[2])));
  }else if( strcmp(a[0], "begin")==0 ){
    /* begin b wrflag */
    int iVer = -1;
    rc = sqlite3BtreeBeginTrans(KB(1), atoi(a[2]), &iVer);
    kpPrint("< begin %d %d\n", rc, iVer);
  }else if( strcmp(a[0], "commit1")==0 ){
    rc = sqlite3BtreeCommitPhaseOne(KB(1), strcmp(a[2], "-")==0 || strcmp(a[2], "0")==0 ? 0 : a[2]);
    kpPrint("< commit1 %d\n", rc);
  }else if( strcmp(a[0], "commit2")==0 ){
    kpPrint("< commit2 %d\n", sqlite3BtreeCommitPhaseTwo(KB(1), atoi(a[2])));
  }else if( strcmp(a[0], "commit")==0 ){
    rc = sqlite3BtreeCommit(KB(1));
    kpPrint("< commit %d\n", rc);
  }else if( strcmp(a[0], "rollback")==0 ){
    /* rollback b tripCode writeOnly */
    kpPrint("< rollback %d\n", sqlite3BtreeRollback(KB(1), atoi(a[2]), atoi(a[3])));
    aKbFailed[atoi(a[1])] = 0;
  }else if( strcmp(a[0], "stmt")==0 ){
    rc = sqlite3BtreeBeginStmt(KB(1), atoi(a[2]));
    kpPrint("< stmt %d\n", rc);
  }else if( strcmp(a[0], "sp")==0 ){
    /* sp b op iSavepoint */
    rc = sqlite3BtreeSavepoint(KB(1), atoi(a[2]), atoi(a[3]));
    kpPrint("< sp %d\n", rc);
  }else if( strcmp(a[0], "incrvac")==0 ){
    rc = sqlite3BtreeIncrVacuum(KB(1));
    kpPrint("< incrvac %d\n", rc);
  }else if( strcmp(a[0], "create")==0 ){
    Pgno iRoot = 0;
    rc = sqlite3BtreeCreateTable(KB(1), &iRoot, atoi(a[2]));
    kpPrint("< create %d %u\n", rc, iRoot);
  }else if( strcmp(a[0], "drop")==0 ){
    int iMoved = -1;
    rc = sqlite3BtreeDropTable(KB(1), atoi(a[2]), &iMoved);
    kpPrint("< drop %d %d\n", rc, iMoved);
  }else if( strcmp(a[0], "clear")==0 ){
    /* clear b root wantCount */
    i64 nChange = 0;
    rc = sqlite3BtreeClearTable(KB(1), atoi(a[2]), atoi(a[3]) ? &nChange : 0);
    kpPrint("< clear %d %lld\n", rc, (long long)nChange);
  }else if( strcmp(a[0], "meta")==0 ){
    u32 v = 0;
    sqlite3BtreeGetMeta(KB(1), atoi(a[2]), &v);
    kpPrint("< meta %u\n", v);
  }else if( strcmp(a[0], "setmeta")==0 ){
    rc = sqlite3BtreeUpdateMeta(KB(1), atoi(a[2]), (u32)atoll(a[3]));
    kpPrint("< setmeta %d\n", rc);
  }else if( strcmp(a[0], "newdb")==0 ){
    rc = sqlite3BtreeNewDb(KB(1));
    kpPrint("< newdb %d\n", rc);
  }else if( strcmp(a[0], "setversion")==0 ){
    rc = sqlite3BtreeSetVersion(KB(1), atoi(a[2]));
    kpPrint("< setversion %d\n", rc);
  }else if( strcmp(a[0], "checkpoint")==0 ){
    int nLog = -1, nCkpt = -1;
    rc = sqlite3BtreeCheckpoint(KB(1), atoi(a[2]), &nLog, &nCkpt);
    kpPrint("< checkpoint %d %d %d\n", rc, nLog, nCkpt);
  }else if( strcmp(a[0], "clearcache")==0 ){
    sqlite3BtreeClearCache(KB(1));
  }else if( strcmp(a[0], "lastpage")==0 ){
    kpPrint("< lastpage %u\n", sqlite3BtreeLastPage(KB(1)));
  }else if( strcmp(a[0], "check")==0 ){
    /* check b mxErr nRoot root...: the integrity check of the trees with these roots (a first root 0: of some of
    ** the trees only). Prints the result, the number of errors and the rows counted in each tree, then a line
    ** for each line of the message. */
    Pgno aRoot[12];
    Mem aCnt[12];
    int nRoot = atoi(a[3]), nErr = 0;
    char *zOut = 0;
    memset(aCnt, 0, sizeof(aCnt));
    for(i=0; i<nRoot; i++){
      aRoot[i] = (Pgno)atoi(a[4+i]);
      aCnt[i].flags = MEM_Null;
      aCnt[i].db = kbDb;
    }
    rc = sqlite3BtreeIntegrityCheck(kbDb, KB(1), aRoot, aCnt, nRoot, atoi(a[2]), &nErr, &zOut);
    kpPrint("< check %d %d", rc, nErr);
    for(i=0; i<nRoot; i++) kpPrint(" %lld", (long long)aCnt[i].u.i);
    kpPrint("\n");
    if( zOut ){
      char *zLn = zOut;
      while( *zLn ){
        char *zEnd = strchr(zLn, '\n');
        if( zEnd ) *zEnd = 0;
        kpPrint("< ck %s\n", zLn);
        if( zEnd==0 ) break;
        zLn = zEnd + 1;
      }
      sqlite3_free(zOut);
    }
  }else if( strcmp(a[0], "tripall")==0 ){
    kpPrint("< tripall %d\n", sqlite3BtreeTripAllCursors(KB(1), atoi(a[2]), atoi(a[3])));
  }else if( strcmp(a[0], "dump")==0 || strcmp(a[0], "dumpv")==0 ){
    /* dump b: a hash of every page of the database as the pager has it; dumpv b: one line for each page */
    BtShared *pBt = KB(1)->pBt;
    Pgno pg;
    unsigned h = 0;
    int bV = a[0][4]=='v';
    rc = 0;
    for(pg=1; pg<=pBt->nPage && rc==0; pg++){
      DbPage *pPg = 0;
      unsigned hp;
      if( pg==PENDING_BYTE_PAGE(pBt) ) continue;
      rc = sqlite3PagerGet(pBt->pPager, pg, &pPg, 0);
      if( rc ) break;
      hp = kvHash((unsigned char*)sqlite3PagerGetData(pPg), pBt->pageSize);
      if( bV ) kpPrint("< pg %u %08x\n", pg, hp);
      h = h*31 + hp;
      sqlite3PagerUnref(pPg);
    }
    kpPrint("< dump %d %u %08x\n", rc, pBt->nPage, h);
  }else if( strcmp(a[0], "cursor")==0 ){
    /* cursor c b root wrFlag nKeyField: a table cursor if nKeyField is 0 */
    int k = atoi(a[1]);
    int nKey = atoi(a[5]);
    BtCursor *pC = (BtCursor*)sqlite3_malloc(sqlite3BtreeCursorSize());
    if( pC==0 ){
      kpPrint("< cursor %d\n", SQLITE_NOMEM);
    }else{
      /* sqlite3BtreeCursorZero() leaves the end of the cursor as it finds it */
      memset(pC, 0, sqlite3BtreeCursorSize());
      sqlite3BtreeCursorZero(pC);
      rc = sqlite3BtreeCursor(KB(2), (Pgno)atoll(a[3]), atoi(a[4]), nKey ? apKbKey[nKey] : 0, pC);
      if( rc ){
        /* a cursor that did not open is not on the list of its b-tree */
        sqlite3_free(pC);
      }else{
        apKbCur[k] = pC;
        aKbCurBt[k] = atoi(a[2]);
      }
      kpPrint("< cursor %d\n", rc);
    }
  }else if( strcmp(a[0], "closecur")==0 ){
    /* a b-tree opened for one table closes with its last cursor */
    BtShared *pBt = KC(1)->pBt;
    int bLast = (pBt->openFlags & BTREE_SINGLE)!=0 && pBt->pCursor==KC(1) && KC(1)->pNext==0;
    rc = sqlite3BtreeCloseCursor(KC(1));
    sqlite3_free(KC(1));
    KC(1) = 0;
    if( bLast ) apKb[aKbCurBt[atoi(a[1])]] = 0;
    kpPrint("< closecur %d %d\n", rc, bLast);
  }else if( strcmp(a[0], "first")==0 ){
    int res = -9;
    rc = sqlite3BtreeFirst(KC(1), &res);
    kpPrint("< first %d %d\n", rc, res);
  }else if( strcmp(a[0], "last")==0 ){
    int res = -9;
    rc = sqlite3BtreeLast(KC(1), &res);
    kpPrint("< last %d %d\n", rc, res);
  }else if( strcmp(a[0], "next")==0 ){
    kpPrint("< next %d\n", sqlite3BtreeNext(KC(1), atoi(a[2])));
  }else if( strcmp(a[0], "prev")==0 ){
    kpPrint("< prev %d\n", sqlite3BtreePrevious(KC(1), atoi(a[2])));
  }else if( strcmp(a[0], "eof")==0 ){
    kpPrint("< eof %d\n", sqlite3BtreeEof(KC(1)));
  }else if( strcmp(a[0], "seek")==0 ){
    /* seek c key bias */
    int res = -9;
    rc = sqlite3BtreeTableMoveto(KC(1), atoll(a[2]), atoi(a[3]), &res);
    kpPrint("< seek %d %d\n", rc, res);
  }else if( strcmp(a[0], "iseek")==0 ){
    /* iseek c key nBlob seed defaultRc nField */
    int res = -9, eq = 0;
    rc = kbIndexSeek(KC(1), atoll(a[2]), atoi(a[3]), atoi(a[4]), atoi(a[5]), atoi(a[6]), &res, &eq);
    /* only the sign of res is defined: its size can be memcmp()'s, which differs between builds */
    if( res!=-9 ) res = (res>0) - (res<0);
    kpPrint("< iseek %d %d %d\n", rc, res, eq);
  }else if( strcmp(a[0], "insert")==0 ){
    /* insert c key nData seed nZero flags seekResult */
    rc = kbInsert(KC(1), atoll(a[2]), atoi(a[3]), atoi(a[4]), atoi(a[5]), atoi(a[6]), atoi(a[7]));
    kpPrint("< insert %d\n", rc);
  }else if( strcmp(a[0], "iinsert")==0 ){
    /* iinsert c key nBlob seed flags seekResult useMem */
    rc = kbIndexInsert(KC(1), atoll(a[2]), atoi(a[3]), atoi(a[4]), atoi(a[5]), atoi(a[6]), atoi(a[7]));
    kpPrint("< iinsert %d\n", rc);
  }else if( strcmp(a[0], "delete")==0 ){
    rc = sqlite3BtreeDelete(KC(1), (u8)atoi(a[2]));
    kpPrint("< delete %d\n", rc);
  }else if( strcmp(a[0], "key")==0 ){
    kpPrint("< key %lld\n", (long long)sqlite3BtreeIntegerKey(KC(1)));
  }else if( strcmp(a[0], "size")==0 ){
    kpPrint("< size %u\n", sqlite3BtreePayloadSize(KC(1)));
  }else if( strcmp(a[0], "data")==0 || strcmp(a[0], "datac")==0 ){
    /* data c offset amt: a hash of the bytes read */
    int nb = atoi(a[3]);
    unsigned char *aBuf = (unsigned char*)calloc(nb+1, 1);
    if( a[0][4]=='c' ){
      rc = sqlite3BtreePayloadChecked(KC(1), (u32)atoll(a[2]), (u32)nb, aBuf);
    }else{
      rc = sqlite3BtreePayload(KC(1), (u32)atoll(a[2]), (u32)nb, aBuf);
    }
    kpPrint("< %s %d %08x\n", a[0], rc, kvHash(aBuf, nb));
    free(aBuf);
  }else if( strcmp(a[0], "fetch")==0 ){
    u32 amt = 0;
    const unsigned char *aP = (const unsigned char*)sqlite3BtreePayloadFetch(KC(1), &amt);
    kpPrint("< fetch %u %08x\n", amt, kvHash(aP, amt));
  }else if( strcmp(a[0], "maxrec")==0 ){
    kpPrint("< maxrec %lld\n", (long long)sqlite3BtreeMaxRecordSize(KC(1)));
  }else if( strcmp(a[0], "offset")==0 ){
    kpPrint("< offset %lld\n", (long long)sqlite3BtreeOffset(KC(1)));
  }else if( strcmp(a[0], "count")==0 ){
    i64 nEntry = -1;
    rc = sqlite3BtreeCount(kbDb, KC(1), &nEntry);
    kpPrint("< count %d %lld\n", rc, (long long)nEntry);
  }else if( strcmp(a[0], "rowest")==0 ){
    kpPrint("< rowest %lld\n", (long long)sqlite3BtreeRowCountEst(KC(1)));
  }else if( strcmp(a[0], "pin")==0 ){
    sqlite3BtreeCursorPin(KC(1));
  }else if( strcmp(a[0], "unpin")==0 ){
    sqlite3BtreeCursorUnpin(KC(1));
  }else if( strcmp(a[0], "hints")==0 ){
    sqlite3BtreeCursorHintFlags(KC(1), (unsigned)atoi(a[2]));
    kpPrint("< hints %d\n", sqlite3BtreeCursorHasHint(KC(1), (unsigned)atoi(a[2])));
  }else if( strcmp(a[0], "hasmoved")==0 ){
    kpPrint("< hasmoved %d\n", sqlite3BtreeCursorHasMoved(KC(1)));
  }else if( strcmp(a[0], "restore")==0 ){
    int bDiff = -9;
    rc = sqlite3BtreeCursorRestore(KC(1), &bDiff);
    kpPrint("< restore %d %d\n", rc, bDiff);
  }else if( strcmp(a[0], "clearcur")==0 ){
    sqlite3BtreeClearCursor(KC(1));
  }else if( strcmp(a[0], "putdata")==0 ){
    /* putdata c offset amt seed */
    unsigned char *aBuf = kbData(atoi(a[3]), atoi(a[4]));
    rc = sqlite3BtreePutData(KC(1), (u32)atoll(a[2]), (u32)atoi(a[3]), aBuf);
    free(aBuf);
    kpPrint("< putdata %d\n", rc);
  }else if( strcmp(a[0], "incrblob")==0 ){
    aKbBlobSize[atoi(a[1])] = sqlite3BtreePayloadSize(KC(1));
    sqlite3BtreeIncrblobCursor(KC(1));
  }else if( strcmp(a[0], "transfer")==0 ){
    /* transfer dest src key flags: the row of src made ready in dest's b-tree, then inserted there. A key of
    ** an index is added after the last one, as the VDBE does: the keys come in order */
    int seek = 0;
    rc = 0;
    if( KC(1)->pKeyInfo ){
      int res = 0;
      rc = sqlite3BtreeLast(KC(1), &res);
      seek = -1;
    }
    if( rc==0 ) rc = sqlite3BtreeTransferRow(KC(1), KC(2), atoll(a[3]));
    if( rc==0 ){
      BtreePayload x;
      unsigned char *aKey = 0;
      memset(&x, 0, sizeof(x));
      if( KC(1)->pKeyInfo ){
        /* an index is given the key to seek with */
        u32 nKey = sqlite3BtreePayloadSize(KC(2));
        aKey = (unsigned char*)malloc(nKey+1);
        rc = sqlite3BtreePayload(KC(2), 0, nKey, aKey);
        x.pKey = aKey;
        x.nKey = nKey;
      }else{
        x.nKey = atoll(a[3]);
      }
      if( rc==0 ) rc = sqlite3BtreeInsert(KC(1), &x, BTREE_PREFORMAT | atoi(a[4]), seek);
      free(aKey);
    }
    kpPrint("< transfer %d\n", rc);
  }else if( strcmp(a[0], "cleartab")==0 ){
    rc = sqlite3BtreeClearTableOfCursor(KC(1));
    kpPrint("< cleartab %d\n", rc);
  }else if( strcmp(a[0], "scan")==0 || strcmp(a[0], "rscan")==0 ){
    /* scan c limit: every row from the first on (rscan: from the last back), as a count and a hash of the keys
    ** and the content */
    BtCursor *pC = KC(1);
    int res = 0, nRow = 0, nLimit = atoi(a[2]);
    int bRev = a[0][0]=='r';
    unsigned h = 0;
    rc = bRev ? sqlite3BtreeLast(pC, &res) : sqlite3BtreeFirst(pC, &res);
    while( rc==SQLITE_OK && res==0 && (nLimit==0 || nRow<nLimit) ){
      if( pC->pKeyInfo==0 ) h = h*31 + (unsigned)sqlite3BtreeIntegerKey(pC);
      h = h*31 + sqlite3BtreePayloadSize(pC);
      h = h*31 + kbRowHash(pC);
      nRow++;
      rc = bRev ? sqlite3BtreePrevious(pC, 0) : sqlite3BtreeNext(pC, 0);
    }
    kpPrint("< %s %d %d %08x\n", a[0], rc, nRow, h);
  }else if( strcmp(a[0], "fill")==0 ){
    /* fill c start count step nData nVar seed flags: rows start, start+step, ...; row i has nData + (i*37 mod
    ** nVar) bytes of seed+i */
    sqlite3_int64 iKey = atoll(a[2]);
    int nRow = atoi(a[3]), nVar = atoi(a[6]);
    rc = 0;
    for(i=0; i<nRow && rc==0; i++){
      rc = kbInsert(KC(1), iKey, atoi(a[5]) + (nVar ? (i*37)%nVar : 0), atoi(a[7])+i, 0, atoi(a[8]), 0);
      iKey += atoll(a[4]);
    }
    kpPrint("< fill %d %d\n", rc, i);
  }else if( strcmp(a[0], "ifill")==0 ){
    /* ifill c start count step nBlob nVar seed flags useMem: the same for an index */
    sqlite3_int64 iKey = atoll(a[2]);
    int nRow = atoi(a[3]), nVar = atoi(a[6]);
    rc = 0;
    for(i=0; i<nRow && rc==0; i++){
      rc = kbIndexInsert(KC(1), iKey, atoi(a[5]) + (nVar ? (i*37)%nVar : 0), atoi(a[7])+i, atoi(a[8]), 0, atoi(a[9]));
      iKey += atoll(a[4]);
    }
    kpPrint("< ifill %d %d\n", rc, i);
  }else if( strcmp(a[0], "delrange")==0 ){
    /* delrange c start count step flags: the rows start, start+step, ... that exist are deleted */
    sqlite3_int64 iKey = atoll(a[2]);
    int nRow = atoi(a[3]), nDel = 0;
    rc = 0;
    for(i=0; i<nRow && rc==0; i++){
      int res = 0;
      rc = sqlite3BtreeTableMoveto(KC(1), iKey, 0, &res);
      if( rc==0 && res==0 ){
        rc = sqlite3BtreeDelete(KC(1), (u8)atoi(a[5]));
        nDel++;
      }
      iKey += atoll(a[4]);
    }
    kpPrint("< delrange %d %d\n", rc, nDel);
  }else if( strcmp(a[0], "idel")==0 ){
    /* idel c key nBlob seed flags: the key is deleted if it exists */
    int res = -9, eq = 0;
    rc = kbIndexSeek(KC(1), atoll(a[2]), atoi(a[3]), atoi(a[4]), 0, 0, &res, &eq);
    if( rc==0 && res==0 ) rc = sqlite3BtreeDelete(KC(1), (u8)atoi(a[5]));
    kpPrint("< idel %d %d\n", rc, res);
  }else if( strcmp(a[0], "idelrange")==0 ){
    /* idelrange c start count step nBlob nVar seed flags: the keys ifill made with the same numbers are deleted */
    sqlite3_int64 iKey = atoll(a[2]);
    int nRow = atoi(a[3]), nVar = atoi(a[6]), nDel = 0;
    rc = 0;
    for(i=0; i<nRow && rc==0; i++){
      int res = 0, eq = 0;
      rc = kbIndexSeek(KC(1), iKey, atoi(a[5]) + (nVar ? (i*37)%nVar : 0), atoi(a[7])+i, 0, 0, &res, &eq);
      if( rc==0 && res==0 ){
        rc = sqlite3BtreeDelete(KC(1), (u8)atoi(a[8]));
        nDel++;
      }
      iKey += atoll(a[4]);
    }
    kpPrint("< idelrange %d %d\n", rc, nDel);
  }else{
    kpPrint("< unknown command %s\n", a[0]);
  }
#undef KB
#undef KC
  /* a write that failed (a commit that found the file busy can be tried again) */
  if( rc!=0 && zKey[0] && strstr(zWrite, zKey) ){
    if( strcmp(a[0], "putdata")==0 && rc==SQLITE_ABORT ){
      /* the row of the cursor is gone: the statement ends, the transaction goes on */
    }else if( strstr(" commit1 commit ", zKey)==0 || (rc & 0xff)!=SQLITE_BUSY ){
      if( strstr(" create drop clear setmeta incrvac newdb commit1 commit stmt sp setversion ", zKey) ){
        iBt = atoi(a[1]);
      }else{
        iBt = aKbCurBt[atoi(a[1])];
      }
      aKbFailed[iBt] = 1;
    }
  }
  if( kpQuiet ) kvLogDrop();
  kvLogFlush();
  kbState();
}
static void katBtreeEnd(void){
  int k;
  kbDbBtRestore();
  /* the error value of the connection, which a program's error makes and grows, is made again by the next */
  if( kbDb->pErr ){
    sqlite3ValueFree(kbDb->pErr);
    kbDb->pErr = 0;
  }
  kbDb->errCode = 0;
  /* the sorter's settings */
  kbDb->aLimit[SQLITE_LIMIT_WORKER_THREADS] = SQLITE_DEFAULT_WORKER_THREADS;
  kbDb->temp_store = 0;
  /* and what a program sets of the schemas (OP_SetCookie, OP_Transaction): the next case starts from none */
  for(k=0; k<2; k++){
    Schema *pS = kbDb->aDb[k].pSchema;
    pS->cache_size = 0;
    pS->schema_cookie = 0;
    pS->iGeneration = 0;
    pS->file_format = 0;
    pS->schemaFlags = 0;
  }
  /* what a case left open is closed, and its settings undone */
  for(k=0; k<KB_NBTREE; k++){
    if( apKb[k] ) kbClose(k);
    azKbLast[k][0] = 0;
    aKbFailed[k] = 0;
  }
  for(k=0; k<KB_NCUR; k++) azKbCurLast[k][0] = 0;
  kbBusyN = 0;
  kbDb->flags = kbDbFlags;
  kbDb->nSavepoint = 0;
  kbDb->nVdbeRead = 0;
  kbDb->mallocFailed = 0;
  kbDb->u1.isInterrupted = 0;
  kvLogDrop();
  kpQuiet = 0;
  sqlite3_hard_heap_limit64(0);
  sqlite3_soft_heap_limit64(0);
  sqlite3PendingByte = 0x40000000;
  sqlite3Config.nStmtSpill = 64*1024;
  kpBase = 0;
}
/* The fault simulator of btree mode: sqlite3FaultSim(200) fails, so that the sorter's worker threads run when they
** are made, one after the other (threads.c), as the port's do. */
static int katFaultSim(int iTest){
  return iTest==200 ? SQLITE_ERROR : SQLITE_OK;
}
static void katBtree(const char *zFile){
  int n;
  sqlite3_initialize();
  sqlite3_test_control(SQLITE_TESTCTRL_FAULT_INSTALL, katFaultSim);
  sqlite3_open(":memory:", &kbDb);
  /* no lookaside: every allocation of the connection is counted and can be made to fail */
  sqlite3_db_config(kbDb, SQLITE_DBCONFIG_LOOKASIDE, (void*)0, 0, 0);
  sqlite3_busy_handler(kbDb, kbBusy, 0);
  /* the b-tree's functions are called with the connection's mutex held */
  sqlite3_mutex_enter(kbDb->mutex);
  /* the VFS of the connection (OP_OpenEphemeral's) is kv too, as the port's is that of its main database */
  kbDb->pVfs = &kvVfs;
  kbDbFlags = kbDb->flags;
  for(n=1; n<=2; n++) apKbKey[n] = sqlite3KeyInfoAlloc(kbDb, n, 2-n);
  kvLogDigest = 1;
  katCaseCmd = katBtreeCmd;
  katCaseEnd = katBtreeEnd;
  katCases(zFile,
         "# btree.c on the kv VFS (oracle/kat): \"> command\", then its results, the VFS calls it made as a count\n"
         "# and a hash (\"< io\"), the state of each open b-tree (\"< bt\") and cursor (\"< cu\") and the memory in\n"
         "# use (\"< mem\"), the last three when they changed\n");
}

/* ATTACH and DETACH (attach.c's attachFunc and detachFunc, E13 s2) and sqlite3ParseUri, on the kv VFS.
**
**   u flags hexuri                        sqlite3ParseUri(0, uri), then: rc flags vfs hexname hexerr ("-" empty; "!"
**                                         NULL). The name goes on to the end of its query parameters.
**   file name hexcontent                  a file of the kv VFS, for all the cases
**   case                                  a new connection
**   > command                             then "< rc hexmessage" ("<p" if the statement was not compiled, as the
**                                         schemas could not be read), and the state: a line "s" for each database and one
**                                         "o" for each of its tables, indexes and triggers
*/
static void kaHex(const char *z){
  if( z==0 ){ printf(" !"); return; }
  printf(" ");
  hexStr(z, (int)strlen(z));
}
/* A file name with its URI parameters */
static void kaFilename(const char *z){
  const char *zEnd;
  if( z==0 ){ printf(" !"); return; }
  zEnd = z + strlen(z) + 1;
  while( zEnd[0] ){
    zEnd += strlen(zEnd) + 1;
    zEnd += strlen(zEnd) + 1;
  }
  printf(" ");
  hexStr(z, (int)(zEnd - z));
}
static void kaUri(unsigned flags, const char *zUri){
  sqlite3_vfs *pVfs = 0;
  char *zFile = 0, *zErr = 0;
  int rc;
  printf("u %u", flags);
  kaHex(zUri);
  rc = sqlite3ParseUri(0, zUri, &flags, &pVfs, &zFile, &zErr);
  printf(" %d %u %s", rc, flags, pVfs ? pVfs->zName : "!");
  kaFilename(zFile);
  kaHex(zErr);
  printf("\n");
  sqlite3_free(zErr);
  sqlite3_free_filename(zFile);
}
static void kaMust(sqlite3 *db, const char *zSql){
  char *zErr = 0;
  if( sqlite3_exec(db, zSql, 0, 0, &zErr)!=SQLITE_OK ){ fprintf(stderr, "kat attach: %s: %s\n", zSql, zErr); exit(1); }
}
/* Makes the file zName with the statements zSql, then sets n bytes at iOff to those of a */
static void kaFile(const char *zName, const char *zSql, int iOff, const char *a, int n){
  sqlite3 *db;
  KvFile *p;
  int i;
  sqlite3_open_v2(zName, &db, SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE, "kv");
  kaMust(db, "PRAGMA page_size=512");
  kaMust(db, zSql);
  sqlite3_close(db);
  p = kvFind(zName);
  for(i=0; i<n; i++) p->a[iOff+i] = a[i];
  printf("file %s ", zName);
  hexStr((const char*)p->a, p->n);
  printf("\n");
}
static void kaState(sqlite3 *db){
  int i;
  HashElem *e;
  for(i=0; i<db->nDb; i++){
    Db *pDb = &db->aDb[i];
    Schema *s = pDb->pSchema;
    printf("s %d", i);
    kaHex(pDb->zDbSName);
    if( i>=2 ){
      Pager *p = sqlite3BtreePager(pDb->pBt);
      printf(" %d %d %d %d %d", s->schema_cookie, s->file_format, s->enc, s->cache_size, s->schemaFlags);
      printf(" %d %d %d %d", pDb->safety_level, sqlite3BtreeTxnState(pDb->pBt), sqlite3BtreeSecureDelete(pDb->pBt, -1),
             sqlite3BtreeGetPageSize(pDb->pBt));
      printf(" %d %d %d %d %d %d %d %x %d", p->exclusiveMode, p->noSync, p->fullSync, p->extraSync, p->syncFlags,
             p->walSyncFlags, p->doNotSpill, p->vfsFlags, p->readOnly);
      /* A negative size (in KiB) gives a number of pages that depends on the size of C's structs */
      printf(" %d", s->cache_size<=0 ? 0 : p->pPCache->szCache);
      kaFilename(p->zFilename);
    }
    printf("\n");
    if( s==0 ) continue;
    for(e=sqliteHashFirst(&s->tblHash); e; e=sqliteHashNext(e)){
      Table *t = (Table*)sqliteHashData(e);
      printf("o t"); kaHex(t->zName); printf(" %u %d\n", t->tnum, t->nCol);
    }
    for(e=sqliteHashFirst(&s->idxHash); e; e=sqliteHashNext(e)){
      Index *x = (Index*)sqliteHashData(e);
      printf("o i"); kaHex(x->zName); printf(" %u %d\n", x->tnum, x->nColumn);
    }
    for(e=sqliteHashFirst(&s->trigHash); e; e=sqliteHashNext(e)){
      Trigger *t = (Trigger*)sqliteHashData(e);
      printf("o r"); kaHex(t->zName); printf(" %d\n", sqlite3SchemaToIndex(db, t->pTabSchema));
    }
  }
}
static int kaRow(void *p, int n, char **az, char **azCol){
  int i;
  printf("row");
  for(i=0; i<n; i++) kaHex(az[i]);
  printf("\n");
  return 0;
}
/* Runs an ATTACH or DETACH statement whose arguments are bound */
static void kaRun(sqlite3 *db, const char *zSql, const char *z1, const char *z2){
  sqlite3_stmt *pStmt;
  int rc;
  if( sqlite3_prepare_v2(db, zSql, -1, &pStmt, 0)!=SQLITE_OK ){
    /* Reading the schemas failed, before the function ran */
    printf("<p %d", sqlite3_errcode(db));
    kaHex(sqlite3_errmsg(db));
    printf("\n");
    return;
  }
  if( z1 ) sqlite3_bind_text(pStmt, 1, z1, -1, SQLITE_STATIC);
  if( z2 ) sqlite3_bind_text(pStmt, 2, z2, -1, SQLITE_STATIC);
  sqlite3_step(pStmt);
  rc = sqlite3_finalize(pStmt);
  printf("< %d", rc);
  kaHex(rc ? sqlite3_errmsg(db) : "");
  printf("\n");
}
static void katAttach(void){
  static const char *azUri[] = {
    "", "a.db", "file:a.db", "file", "FILE:a.db", "file:", "file:/a/b", "file:///a/b", "file://localhost/a/b",
    "file://localhostx/a", "file://host/a", "file://", "file:///", "file://localhost", "file:a%20b%2", "file:a%2fb%Aac%zz",
    "file:a%00b?x=1", "file:a?x%00y=1&z=2", "file:a?x=1%00y&z=2", "file:a?%00=1", "file:a#frag?mode=ro", "file:a%00b#c?x=1", "file:a?x%00y#z=1&b=2", "file:a?x=1#mode=ro",
    "file:a?", "file:a?&", "file:a?=v", "file:a?=v&b=c", "file:a?b", "file:a?b&c", "file:a?b=", "file:a?b=c=d&e=f?g",
    "file:a?mode=ro", "file:a?mode=rw", "file:a?mode=rwc", "file:a?mode=memory", "file:a?mode=RO", "file:a?mode=",
    "file:a?mode", "file:a?cache=shared", "file:a?cache=private", "file:a?cache=x", "file:a?vfs=kv", "file:a?vfs=nosuch",
    "file:a?vfs=", "file:a?vfs=kv&vfs=nosuch", "file:a?mode=ro&cache=private&x=y&vfs=kv", "file:a?mode=rw&mode=rwc",
    "file:a?mode=ro&mode=rw", "file:a?mode=ro#", "file:a?&&b=c", "file:%61?%6dode=%72o", "file:a?mode=rw&", "file:a?b=c&=d&e=f",
    "file:a%3Fb?c%3dd=e%26f", "file:?mode=ro", "a.db?mode=ro", "file:a?modex=ro&mod=1&caches=1&vfsx=2", 0
  };
  static const unsigned aFlags[] = { SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE,
    SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE|SQLITE_OPEN_URI, SQLITE_OPEN_READONLY|SQLITE_OPEN_URI,
    SQLITE_OPEN_READWRITE|SQLITE_OPEN_URI|SQLITE_OPEN_SHAREDCACHE };
  /* "=" opens the main database: its flags and file. "a": ATTACH file AS name; "d": DETACH name; "-" is NULL. "t": makes
  ** a temp object. "b", "c": opens a transaction on a database, commits it. "f": makes a call of the VFS fail. "m":
  ** reopens a database as a MemDB. The others are settings. */
  static const char *azCmd[] = {
    "=|6|main.db", "a|one.db|x", "a|one.db|y", "a|two.db|X", "a|two.db|main", "a|two.db|TEMP", "a|two.db|temp", "d|nosuch",
      "d|main", "d|temp", "d|x", "a|two.db|x", "d|Y", "d|y", "a|one.db|z", "d|-", "a|-|-", "d|", "a|one.db|", "d|-",
    "=|6|main.db", "a|new.db|n", "a|:memory:|m1", "a|:memory:|m2", "a||e", "a|empty.db|z", "d|m1", "d|e", "d|n", "d|z",
    "=|6|main.db", "a|one.db|x", "a|junk.db|j", "a|one.db|y", "a|utf16.db|u", "a|fmt.db|f", "a|bad.db|b", "a|root.db|r",
      "a|hdr.db|h", "a|noenc.db|e", "a|old.db|o", "a|type.db|t", "a|one.db|z", "a|cache.db|c", "a|hdr0.db|h0",
    "=|6|utf16.db", "a|one.db|x", "a|utf16.db|y", "a|utf16be.db|z", "a|noenc.db|n", "a|new2.db|w",
    "=|6|main.db", "limit|2", "a|one.db|a1", "a|two.db|a2", "a|one.db|a3", "d|a1", "a|one.db|a3", "limit|0", "a|one.db|a4",
    "=|6|main.db", "lock|1", "a|one.db|x", "lock|0", "a|one.db|y", "secure|1", "a|one.db|z", "secure|2", "a|one.db|w",
      "a|:memory:|m",
    "=|6|main.db", "sync|fullfsync", "a|one.db|x", "sync|checkpoint_fullfsync", "a|one.db|y", "sync|cache_spill",
      "a|one.db|z",
    "=|6|main.db", "a|one.db|x", "a|two.db|y", "b|2", "d|x", "d|y", "c|2", "d|x",
    "=|6|main.db", "a|one.db|x", "a|two.db|y", "t|CREATE TEMP TRIGGER g1 AFTER INSERT ON x.t1 BEGIN SELECT 1; END",
      "t|CREATE TEMP TRIGGER g2 AFTER INSERT ON y.b1 BEGIN SELECT 1; END",
      "t|CREATE TEMP TRIGGER g3 AFTER INSERT ON main.m BEGIN SELECT 1; END", "d|x", "d|y",
    "=|6|main.db", "a|one.db|x", "f|open|1|14", "a|two.db|y", "f|read|1|266", "a|two.db|y", "f|read|2|266", "a|two.db|y",
      "f|read|3|266", "a|two.db|y", "f|lock|1|5", "a|two.db|y", "a|two.db|y", "f|read|1|3082", "a|one.db|z",
    "=|6|main.db", "a|file:one.db|x", "a|nodir/verylongnameverylongnameverylongnameverylongnameverylongname|l",
    "=|66|file:main.db", "a|file:one.db?mode=ro|x", "a|file:nosuch.db?mode=ro|y", "a|file:nosuch.db?mode=rw|y",
      "a|file:mm?mode=memory&cache=private|m", "a|file:one.db?mode=zz|y", "a|file:one.db?vfs=nosuch|y",
      "a|file:one.db?vfs=kv&k=v|y", "a|file://host/x|z", "a|file:%6fne.db|z", "a|ro.db|r",
    "=|65|file:main.db", "a|one.db|x", "a|file:one.db?mode=rw|y", "a|nosuch3.db|z",
    "=|6|main.db", "a|one.db|x", "a|two.db|y", "m|2", "secure|1", "m|3", "a|one.db|z", "d|x",
    0
  };
  sqlite3 *db = 0;
  int i, j;
  sqlite3_initialize();
  sqlite3_vfs_register(&kvVfs, 0);
  kvLogDigest = 1;
  printf("# ATTACH and DETACH, and the parsing of file names (oracle/kat): see katAttach in kat.c\n");
  for(j=0; j<(int)(sizeof(aFlags)/sizeof(aFlags[0])); j++){
    for(i=0; azUri[i]; i++) kaUri(aFlags[j], azUri[i]);
  }
  sqlite3GlobalConfig.bOpenUri = 1;
  printf("uri 1\n");
  for(i=0; azUri[i]; i++) if( i%5==0 ) kaUri(aFlags[0], azUri[i]);
  sqlite3GlobalConfig.bOpenUri = 0;
  printf("uri 0\n");
  kaFile("/main.db", "CREATE TABLE m(a, b UNIQUE); CREATE TABLE m2(x);", 0, 0, 0);
  kaFile("/one.db", "PRAGMA cache_size=100; CREATE TABLE t1(a INTEGER PRIMARY KEY, b, c); CREATE INDEX i1 ON t1(b, c);"
     "CREATE TABLE t2(x PRIMARY KEY, y); CREATE VIEW v AS SELECT * FROM t1; CREATE TRIGGER r1 AFTER INSERT ON t1 BEGIN SELECT 1; END;"
     "CREATE TABLE \"it's a long name, longer than a quarter of the page, so that its row of the schema table overflows onto a page"
     " of its own, which the reader has to follow to the end of it to have the whole of the text of the statement\"(aaaaaaaaaaaaaaaaaaaa,"
     "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb, ccccccccccccccccccccccccccccccccccccccc, ddddddddddddddddddddddddddddddddddddd);", 0, 0, 0);
  kaFile("/two.db", "CREATE TABLE b1(k); CREATE TABLE b2(k); CREATE TABLE b3(k); CREATE TABLE b4(k); CREATE TABLE b5(k);"
     "CREATE TABLE b6(k); CREATE TABLE b7(k); CREATE TABLE b8(k); CREATE TABLE b9(k); CREATE TABLE b10(k);", 0, 0, 0);
  kaFile("/utf16.db", "PRAGMA encoding='UTF-16le'; CREATE TABLE w(a, \"\303\251\"); CREATE INDEX wi ON w(a);", 0, 0, 0);
  kaFile("/utf16be.db", "PRAGMA encoding='UTF-16be'; CREATE TABLE w(a);", 0, 0, 0);
  kaFile("/junk.db", "CREATE TABLE a(a);", 0, "This is not a database", 22);
  kaFile("/fmt.db", "CREATE TABLE a(a);", 44, "\0\0\0\5", 4);
  kaFile("/old.db", "CREATE TABLE a(a);", 44, "\0\0\0\1", 4);
  kaFile("/noenc.db", "CREATE TABLE a(a);", 56, "\0\0\0\0", 4);
  kaFile("/cache.db", "CREATE TABLE a(a);", 48, "\377\377\377\0", 4);
  kaFile("/bad.db", "CREATE TABLE a(a); CREATE TABLE b(b); PRAGMA writable_schema=ON;"
     "UPDATE sqlite_schema SET sql='CREATE TABLE b(b' WHERE name='b';", 0, 0, 0);
  kaFile("/root.db", "CREATE TABLE a(a); CREATE TABLE b(b); PRAGMA writable_schema=ON;"
     "UPDATE sqlite_schema SET rootpage=99 WHERE name='b';", 0, 0, 0);
  kaFile("/type.db", "CREATE TABLE a(a); CREATE TABLE b(b); PRAGMA writable_schema=ON;"
     "UPDATE sqlite_schema SET rootpage=NULL, name=x'6200', type=12 WHERE name='b';", 0, 0, 0);
  kaFile("/empty.db", "SELECT 1", 0, 0, 0);
  kaFile("/ro.db", "CREATE TABLE ro(a);", 0, 0, 0);
  /* The record of the only row begins 2 bytes after its cell: its header's size is made too large, then 0 */
  kaFile("/hdr.db", "CREATE TABLE a(a);", 0, 0, 0);
  {
    KvFile *p = kvFind("/hdr.db");
    int iCell = p->a[108]*256 + p->a[109];
    printf("patch /hdr.db %d 8\n", iCell+2);
    p->a[iCell+2] = 8;
  }
  kaFile("/hdr0.db", "CREATE TABLE a(a);", 0, 0, 0);
  {
    KvFile *p = kvFind("/hdr0.db");
    int iCell = p->a[108]*256 + p->a[109];
    printf("patch /hdr0.db %d 0\n", iCell+2);
    p->a[iCell+2] = 0;
  }
  kvFind("/ro.db")->bReadonly = 1;
  printf("readonly /ro.db\n");
  for(i=0; azCmd[i]; i++){
    char z[300];
    char *a[4] = { 0, 0, 0, 0 };
    int n = 0;
    char *p = z;
    snprintf(z, sizeof(z), "%s", azCmd[i]);
    a[n++] = z;
    while( *p && n<4 ){
      if( *p=='|' && !(z[0]=='t' && n>1) ){ *p = 0; a[n++] = p+1; }
      p++;
    }
    for(j=1; j<n; j++) if( strcmp(a[j], "-")==0 ) a[j] = 0;
    if( z[0]=='=' ){
      if( db ) sqlite3_close(db);
      printf("case %s %s\n", a[1], a[2]);
      sqlite3_open_v2(a[2], &db, atoi(a[1]), "kv");
      kaMust(db, "SELECT * FROM sqlite_schema");
      kaState(db);
      continue;
    }
    printf("> %s\n", azCmd[i]);
    if( strcmp(z, "a")==0 ) kaRun(db, "ATTACH ?1 AS ?2", a[1], a[2]);
    else if( strcmp(z, "d")==0 ) kaRun(db, "DETACH ?1", a[1], 0);
    else if( strcmp(z, "limit")==0 ){ sqlite3_limit(db, SQLITE_LIMIT_ATTACHED, atoi(a[1])); continue; }
    else if( strcmp(z, "lock")==0 ){ db->dfltLockMode = atoi(a[1]); continue; }
    else if( strcmp(z, "secure")==0 ){ sqlite3BtreeSecureDelete(db->aDb[0].pBt, atoi(a[1])); continue; }
    else if( strcmp(z, "sync")==0 ){
      db->flags ^= strcmp(a[1], "fullfsync")==0 ? SQLITE_FullFSync : strcmp(a[1], "cache_spill")==0 ? SQLITE_CacheSpill
                 : SQLITE_CkptFullFSync;
      continue;
    }
    else if( strcmp(z, "b")==0 ){ sqlite3BtreeBeginTrans(db->aDb[atoi(a[1])].pBt, 0, 0); continue; }
    else if( strcmp(z, "c")==0 ){ sqlite3BtreeCommit(db->aDb[atoi(a[1])].pBt); continue; }
    else if( strcmp(z, "f")==0 ){
      snprintf(kvFailOp, sizeof(kvFailOp), "%s", a[1]);
      kvFailN = atoi(a[2]);
      kvFailRc = atoi(a[3]);
      kvFailPersist = 0;
      continue;
    }
    else if( strcmp(z, "t")==0 ){
      kaMust(db, a[1]);
      sqlite3_exec(db, "SELECT * FROM temp.sqlite_schema ORDER BY rowid", kaRow, 0, 0);
    }
    else if( strcmp(z, "m")==0 ){
      sqlite3_stmt *pStmt;
      int rc;
      sqlite3_prepare_v2(db, "ATTACH x AS main", -1, &pStmt, 0);
      db->init.iDb = (u8)atoi(a[1]);
      db->init.reopenMemdb = 1;
      sqlite3_step(pStmt);
      db->init.reopenMemdb = 0;
      rc = sqlite3_finalize(pStmt);
      printf("< %d -\n", rc);
    }
    kaState(db);
  }
  sqlite3_close(db);
}
/* ---- SQL text run from end to end (sqlite3_open, sqlite3_prepare_v2, sqlite3_step, sqlite3_finalize, sqlite3_exec,
** sqlite3_close) on the VFS "kv". The script's lines are printed after "> "; a line that begins with "@" is a command,
** and the lines between two commands are SQL, whose results follow it, up to a line ".":
**   @open N FILE    opens connection N (0 to 9) and makes it the current one
**   @openv N F FILE the same with sqlite3_open_v2 and the flags F
**   @use N          makes connection N the current one, if it is there
**   @close N        closes it
**   @prep K SQL     prepares statement K (0 to 9)      @step K   steps it once     @reset K, @fin K
**   @prepn K N SQL  prepares the first N bytes of SQL     @limit ID N  sqlite3_limit
**   @bind K I V     binds V to parameter I of statement K: n, i:INTEGER, r:QUARTERS, t:TEXT or b:HEX     @clear K
**   @exec SQL       runs the text with sqlite3_exec
**   @flag N 0|1     clears or sets the bits N (in hex) of sqlite3.flags     @opt N: sets dbOptFlags to N
**   @auth 0|1       prints the calls of the authorizer, or stops     @deny OP Z: the authorizer denies OP on Z
**   @schema         prints the schemas in memory     @files: prints the files and a hash of each
**   @put FILE OFF HEX  changes bytes of a file, but not after its end     @ext 0|1  extended result codes
**   @fault OP N RC  makes the N-th call OP of the VFS from here on fail with RC; "@fault OP N RC 1": and all after it
**   @time MS TICK   sets the clock of the VFS to julian day MS/86400000 (it starts at 0); it fails if MS is negative, and
**                   goes on by TICK ms each time it is read
**   @tz 0|1|2       what localtime_r gives: nothing (as at the start), or the time in a made-up zone (ksLocaltime)
**   @enc 1|2|3      the text encoding of a database that is not there yet: UTF-8, UTF-16le or UTF-16be
**   @win F N SQL    the aggregate F over a window of N rows that moves over the rows of SQL (ksWindow)
**   @backup I D:NAME S:NAME  starts backup I, to database NAME of connection D from database NAME of connection S;
**   @bstep I N      copies N pages of it, or all if N is -1 (the result, and the pages remaining and in all);
**   @bfin I         ends it
**   @pending N      puts the pending byte of every file at N; 0 puts it back at 0x40000000
**   @heap N         no more than N bytes over what is in use now may be allocated; 0 removes the limit
**   @mem            prints how many bytes are in use
**   @vtab           gives the connection the modules of testvtab.h
**   @fts3           gives FTS3 the tokenizer of testfts3.h
**   @fts5           gives FTS5 the function and the tokenizer of testfts5.h
**   @rtree          gives R-Tree the callbacks of testrtree.h
**   @ses, @csb, @csa, @csg, @csr  sessions and changesets: see testsession.h
**   @rbu            RBU: see testrbu.h
**   @rec, @exp      the extensions "recover" and "expert": see testrecover.h
**   @vfail M N RC   makes the N-th call of the method M of these modules from here on fail with RC
**   @shm N          the shared memory of the files opened from here on: 0 none, 1 read and write, 2 read only
**   @shmst FILE     prints the shared memory of a file (kvShmState)     @shmput FILE OFF HEX  changes bytes of it
**   @cp FILE FILE2  makes FILE2 a copy of FILE, if there is one      @cut FILE N  makes a file N bytes long
**   @chmod FILE N   whether a file opens as read-only
**   @sector N, @devchar N  what the VFS answers to xSectorSize and xDeviceCharacteristics
**   @persist N      the answer to SQLITE_FCNTL_PERSIST_WAL
**   @when OP N I SQL  runs SQL on connection I (sqlite3_exec) in the middle of the N-th call OP of the VFS from here on
**   @ckpt M NAME    sqlite3_wal_checkpoint_v2 on database NAME ("-": all) in mode M
**   @hook 0|1       sqlite3_wal_hook: prints its calls, or removes it
**   @int I          sqlite3_interrupt on connection I
**   @io 0|1         prints after each command how many calls the VFS received, and a hash of them
**   @reset_db       forgets every file, and the rows of the tables of these modules, and seeds the PRNG anew
** The commands for the rest of the API are in api.h. */
static sqlite3 *ksDb[10];
static sqlite3_stmt *ksStmt[10];
static int ksCur = 0, ksAuthOn = 0, ksDenyOp = 0, ksZone = 0;
static int ksLocaltime(const void*, void*);
static char ksDenyName[64];
static void ksText(const unsigned char *z, int n){
  int i;
  /* The address of a sqlite3_vtab, which EXPLAIN gives: the port has none */
  if( n>5 && memcmp(z, "vtab:", 5)==0 ){ printf("vtab:0"); return; }
  for(i=0; i<n; i++){
    if( z[i]<0x20 || z[i]>=0x7f || z[i]=='\\' || z[i]=='"' ) printf("\\x%02x", z[i]);
    else putchar(z[i]);
  }
}
static int ksAuth(void *p, int op, const char *z1, const char *z2, const char *z3, const char *z4){
  if( ksAuthOn ) printf("auth %d %s %s %s %s\n", op, z1?z1:"-", z2?z2:"-", z3?z3:"-", z4?z4:"-");
  if( op==ksDenyOp && z1 && strcmp(z1, ksDenyName)==0 ) return SQLITE_DENY;
  return SQLITE_OK;
}
static char ksPre[200];       /* what ksErr prints before the error, after what the calls that it makes print */
static void ksErr(sqlite3 *db, int rc){
  int ec = sqlite3_extended_errcode(db);
  const char *z = sqlite3_errmsg(db);
  int off = sqlite3_error_offset(db);
  printf("%serror %d %d ", ksPre, rc, ec);
  ksPre[0] = 0;
  ksText((const unsigned char*)z, (int)strlen(z));
  printf(" at %d\n", off);
}
static void ksValue(sqlite3_value *p){
  int i, n;
  switch( sqlite3_value_type(p) ){
    case SQLITE_NULL: printf(" n"); break;
    case SQLITE_INTEGER: printf(" i:%lld", sqlite3_value_int64(p)); break;
    case SQLITE_FLOAT: {
      double r = sqlite3_value_double(p);
      sqlite3_uint64 u;
      memcpy(&u, &r, 8);
      printf(" r:%016llx", u);
      break;
    }
    case SQLITE_TEXT: {
      const unsigned char *z = sqlite3_value_text(p);
      printf(" t:\"");
      ksText(z, sqlite3_value_bytes(p));
      putchar('"');
      break;
    }
    default: {
      const unsigned char *z = sqlite3_value_blob(p);
      n = sqlite3_value_bytes(p);
      printf(" b:");
      for(i=0; i<n; i++) printf("%02x", z[i]);
    }
  }
}
#include "testvtab.h"
#include "testfts3.h"
#include "testfts5.h"
#include "testrtree.h"
#include "testsession.h"
#include "testrbu.h"
#include "testrecover.h"
static void ksRow(sqlite3_stmt *st){
  int k, nc = sqlite3_column_count(st);
  printf("row");
  for(k=0; k<nc; k++) ksValue(sqlite3_column_value(st, k));
  putchar('\n');
}
/* The aggregate zFunc over a window of nWin rows that moves over the rows of zSql, which are its arguments: xStep of
** each row, xInverse of the one that leaves the window, and xValue; at the end xFinalize, as window functions call
** them. */
static void ksWindow(sqlite3 *db, const char *zFunc, int nWin, const char *zSql){
  sqlite3_stmt *st, *stColl;
  int iColl = 0;
  sqlite3_value *aArg[100][4];
  Mem acc, res;
  FuncDef *pFunc;
  int i, k = 0, rc, nArg;
  if( sqlite3_prepare_v2(db, zSql, -1, &st, 0) ){ ksErr(db, 1); return; }
  nArg = sqlite3_column_count(st);
  pFunc = sqlite3FindFunction(db, zFunc, nArg, ENC(db), 0);
  /* min() and max() take their collation from the instruction before their own: here that of another statement */
  sqlite3_prepare_v2(db, "SELECT max(1,2)", -1, &stColl, 0);
  while( ((Vdbe*)stColl)->aOp[iColl].opcode!=OP_CollSeq ) iColl++;
  sqlite3VdbeMemInit(&acc, db, MEM_Null);
  sqlite3VdbeMemInit(&res, db, MEM_Null);
  while( sqlite3_step(st)==SQLITE_ROW && k<100 ){
    int bInv;
    for(i=0; i<nArg; i++) aArg[k][i] = sqlite3_value_dup(sqlite3_column_value(st, i));
    for(bInv=0; bInv<=(k>=nWin); bInv++){
      sqlite3_context ctx;
      Mem out;
      memset(&ctx, 0, sizeof(ctx));
      sqlite3VdbeMemInit(&out, db, MEM_Null);
      ctx.pOut = &out;
      ctx.pFunc = pFunc;
      ctx.pMem = &acc;
      ctx.enc = ENC(db);
      ctx.pVdbe = (Vdbe*)stColl;
      ctx.iOp = iColl+1;
      if( bInv ) pFunc->xInverse(&ctx, nArg, aArg[k-nWin]); else pFunc->xSFunc(&ctx, nArg, aArg[k]);
      sqlite3VdbeMemRelease(&out);
    }
    rc = sqlite3VdbeMemAggValue(&acc, &res, pFunc);
    printf("value %d", rc);
    ksValue(&res);
    putchar('\n');
    k++;
  }
  rc = sqlite3VdbeMemFinalize(&acc, pFunc);
  printf("final %d", rc);
  ksValue(&acc);
  putchar('\n');
  sqlite3VdbeMemRelease(&acc);
  sqlite3VdbeMemRelease(&res);
  while( k-->0 ) for(i=0; i<nArg; i++) sqlite3_value_free(aArg[k][i]);
  sqlite3_finalize(stColl);
  sqlite3_finalize(st);
}
static void ksDone(sqlite3 *db){
  printf("ok %lld %lld %lld\n", sqlite3_changes64(db), sqlite3_total_changes64(db), sqlite3_last_insert_rowid(db));
}
static void ksSql(sqlite3 *db, const char *z){
  if( db==0 ){ printf("no connection\n"); return; }
  while( *z ){
    sqlite3_stmt *st = 0;
    const char *tail = 0;
    int k, nc, rc = sqlite3_prepare_v2(db, z, -1, &st, &tail);
    if( rc!=SQLITE_OK ){
      ksErr(db, rc);
      /* The next line that follows a line ending in ";" */
      z = strstr(z, ";\n");
      if( z==0 ) return;
      z += 2;
      continue;
    }
    z = tail;
    if( st==0 ) continue;
    nc = sqlite3_column_count(st);
    if( nc ){
      printf("cols");
      for(k=0; k<nc; k++){
        const char *zName = sqlite3_column_name(st, k);
        printf(" \"");
        ksText((const unsigned char*)zName, (int)strlen(zName));
        putchar('"');
      }
      putchar('\n');
    }
    while( (rc = sqlite3_step(st))==SQLITE_ROW ) ksRow(st);
    if( rc!=SQLITE_DONE ) ksErr(db, rc);
    rc = sqlite3_finalize(st);
    if( rc!=SQLITE_OK ) printf("finalize %d\n", rc);
    else ksDone(db);
  }
}
static int ksExecRow(void *p, int n, char **azVal, char **azCol){
  int i;
  printf("exec");
  for(i=0; i<n; i++){
    printf(" %s=", azCol[i]);
    if( azVal==0 || azVal[i]==0 ) printf("-");
    else ksText((const unsigned char*)azVal[i], (int)strlen(azVal[i]));
  }
  putchar('\n');
  return n>0 && azVal && azVal[0] && strcmp(azVal[0], "stop")==0;
}
static void ksSchema(sqlite3 *db){
  int i, j;
  HashElem *e;
  if( !sqlite3SafetyCheckOk(db) ){ printf("sick\n"); return; }
  printf("conn %d %d %x %d %d\n", db->autoCommit, db->nVdbeActive, db->mDbFlags, db->nDeferredCons, db->enc);
  for(i=0; i<db->nDb; i++){
    Schema *p = db->aDb[i].pSchema;
    printf("db %d %s %d %d %d %d %x %d\n", i, db->aDb[i].zDbSName, p->schema_cookie, p->file_format, p->enc,
           p->cache_size, p->schemaFlags, p->pSeqTab!=0);
    for(e=sqliteHashFirst(&p->tblHash); e; e=sqliteHashNext(e)){
      Table *t = sqliteHashData(e);
      printf("tab %s %d %x %d %d %d\n", t->zName, (int)t->tnum, t->tabFlags, t->nCol, t->nTabRef, t->nRowLogEst);
    }
    for(e=sqliteHashFirst(&p->idxHash); e; e=sqliteHashNext(e)){
      Index *x = sqliteHashData(e);
      printf("idx %s %d %d %d", x->zName, (int)x->tnum, x->hasStat1, x->nSample);
      for(j=0; j<=x->nKeyCol; j++) printf(" %d", x->aiRowLogEst[j]);
      putchar('\n');
    }
    for(e=sqliteHashFirst(&p->trigHash); e; e=sqliteHashNext(e)){
      Trigger *t = sqliteHashData(e);
      printf("trig %s %s\n", t->zName, t->table);
    }
  }
}
static sqlite3_backup *ksBackup[4];
static int ksIo = 0, ksWhenDb = 0;
static char ksWhenSql[1<<12];
static void ksWhen(void){
  char *zErr = 0;
  int rc = sqlite3_exec(ksDb[ksWhenDb], ksWhenSql, ksExecRow, 0, &zErr);
  printf("when %d %s\n", rc, zErr ? zErr : "-");
  sqlite3_free(zErr);
}
static int ksWalHook(void *p, sqlite3 *db, const char *zDb, int nFrame){
  printf("hook %s %d\n", zDb, nFrame);
  return SQLITE_OK;
}
#include "api.h"
static void ksCommand(char *zLine){
  char *a[4];
  int n = 0, i;
  sqlite3 *db = ksDb[ksCur];
  if( kzCommand(zLine) || tsCommand(db, zLine) || rbCommand(zLine) || rcCommand(db, zLine) ) return;
  a[n++] = zLine;
  while( n<4 && (zLine = strchr(zLine, ' '))!=0 ){
    *zLine++ = 0;
    a[n++] = zLine;
    if( n==2 && strcmp(a[0], "@exec")==0 ) break;
    if( n==3 && strncmp(a[0], "@prep", 5)==0 ) break;
  }
  while( n<4 ) a[n++] = "";
  i = atoi(a[1]);
  if( strcmp(a[0], "@open")==0 ){
    int rc = sqlite3_open(a[2], &ksDb[i]);
    if( ksDb[i]==0 ){ printf("no connection %d\n", rc); return; }
    ksCur = i;
    if( rc ) ksErr(ksDb[i], rc); else printf("open\n");
    /* The port has no lookaside (decision 0005). It shows where a value is longer than SQLITE_LIMIT_LENGTH: OP_Column
    ** does not look at the limit if the register has room, and a slot has more than was asked for. */
    if( sqlite3_db_config(ksDb[i], SQLITE_DBCONFIG_LOOKASIDE, (void*)0, 0, 0) ){ printf("lookaside is in use\n"); exit(2); }
  }else if( strcmp(a[0], "@openv")==0 ){
    int rc = sqlite3_open_v2(a[3], &ksDb[i], atoi(a[2]), 0);
    if( ksDb[i]==0 ){ printf("no connection %d\n", rc); return; }
    ksCur = i;
    if( rc ) ksErr(ksDb[i], rc); else printf("open\n");
    sqlite3_db_config(ksDb[i], SQLITE_DBCONFIG_LOOKASIDE, (void*)0, 0, 0);
  }else if( strcmp(a[0], "@use")==0 ){ if( ksDb[i] ) ksCur = i;
  }else if( strcmp(a[0], "@close")==0 ){
    int rc = sqlite3_close(ksDb[i]);
    if( rc ) ksErr(ksDb[i], rc); else{ ksDb[i] = 0; printf("closed\n"); }
  }else if( strcmp(a[0], "@prep")==0 ){
    int rc = sqlite3_prepare_v2(db, a[2], -1, &ksStmt[i], 0);
    if( rc ) ksErr(db, rc);
  }else if( strcmp(a[0], "@prep1")==0 ){
    int rc = sqlite3_prepare(db, a[2], -1, &ksStmt[i], 0);
    if( rc ) ksErr(db, rc);
  }else if( strcmp(a[0], "@prepn")==0 ){
    int rc = sqlite3_prepare_v2(db, strchr(a[2], ' ')+1, atoi(a[2]), &ksStmt[i], 0);
    if( rc ) ksErr(db, rc);
  }else if( strcmp(a[0], "@limit")==0 ){ sqlite3_limit(db, i, atoi(a[2]));
  }else if( strcmp(a[0], "@step")==0 ){
    sqlite3 *d = sqlite3_db_handle(ksStmt[i]);
    int rc = sqlite3_step(ksStmt[i]);
    if( rc==SQLITE_ROW ) ksRow(ksStmt[i]);
    else if( rc==SQLITE_DONE ) ksDone(d);
    else ksErr(d, rc);
    printf("st %d %d %d\n", sqlite3_column_count(ksStmt[i]), sqlite3_data_count(ksStmt[i]),
           sqlite3_stmt_status(ksStmt[i], SQLITE_STMTSTATUS_REPREPARE, 0));
  }else if( strcmp(a[0], "@reset")==0 ){ printf("reset %d\n", sqlite3_reset(ksStmt[i]));
  }else if( strcmp(a[0], "@bind")==0 ){
    sqlite3_stmt *st = ksStmt[i];
    int k = atoi(a[2]), rc = 0;
    const char *z = a[3][0] && a[3][1]==':' ? &a[3][2] : "";
    switch( a[3][0] ){
      case 'n': rc = sqlite3_bind_null(st, k); break;
      case 'i': rc = sqlite3_bind_int64(st, k, strtoll(z, 0, 10)); break;
      case 'r': rc = sqlite3_bind_double(st, k, atoi(z)/4.0); break;
      case 't': rc = sqlite3_bind_text(st, k, z, -1, SQLITE_TRANSIENT); break;
      default: {
        sqlite3 *d = sqlite3_db_handle(st);
        char *zBlob = sqlite3HexToBlob(d, z, (int)strlen(z)+1);
        rc = sqlite3_bind_blob(st, k, zBlob, (int)strlen(z)/2, SQLITE_TRANSIENT);
        sqlite3DbFree(d, zBlob);
      }
    }
    printf("bind %d %d %d\n", rc, sqlite3_extended_errcode(sqlite3_db_handle(st)), sqlite3_bind_parameter_count(st));
  }else if( strcmp(a[0], "@clear")==0 ){ printf("clear %d\n", sqlite3_clear_bindings(ksStmt[i]));
  }else if( strcmp(a[0], "@fin")==0 ){ printf("fin %d\n", sqlite3_finalize(ksStmt[i])); ksStmt[i] = 0;
  }else if( strcmp(a[0], "@exec")==0 ){
    char *zErr = 0;
    int rc = sqlite3_exec(db, a[1], ksExecRow, 0, &zErr);
    printf("exec %d %s\n", rc, zErr ? zErr : "-");
    sqlite3_free(zErr);
  }else if( strcmp(a[0], "@win")==0 ){ ksWindow(db, a[1], atoi(a[2]), a[3]);
  }else if( strcmp(a[0], "@flag")==0 ){
    u64 m = (u64)strtoull(a[1], 0, 16);
    if( atoi(a[2]) ) db->flags |= m; else db->flags &= ~m;
  }else if( strcmp(a[0], "@opt")==0 ){ db->dbOptFlags = (u32)strtoull(a[1], 0, 16);
  }else if( strcmp(a[0], "@enc")==0 ){
    /* As PRAGMA encoding does, where it has an effect: before the database is read or written */
    if( (db->mDbFlags & DBFLAG_EncodingFixed)==0 ){ SCHEMA_ENC(db) = (u8)i; sqlite3SetTextEncoding(db, (u8)i); }
  }else if( strcmp(a[0], "@ext")==0 ){ sqlite3_extended_result_codes(db, i);
  }else if( strcmp(a[0], "@auth")==0 ){ ksAuthOn = i; ksDenyOp = 0; sqlite3_set_authorizer(db, i ? ksAuth : 0, 0);
  }else if( strcmp(a[0], "@deny")==0 ){
    ksDenyOp = i;
    snprintf(ksDenyName, sizeof(ksDenyName), "%s", a[2]);
    sqlite3_set_authorizer(db, ksAuth, 0);
  }else if( strcmp(a[0], "@schema")==0 ){ ksSchema(db);
  }else if( strcmp(a[0], "@files")==0 ){
    KvFile *p;
    for(p=kvFiles; p; p=p->pNext) printf("file %s %lld %08x\n", p->zName, p->n, kvHash(p->a, p->n));
  }else if( strcmp(a[0], "@put")==0 ){
    KvFile *p = kvFind(a[1]);
    int off = atoi(a[2]);
    const char *z = a[3];
    for(; p && z[0] && z[1] && off<p->n; z+=2) p->a[off++] = (unsigned char)(sqlite3HexToInt(z[0])*16 + sqlite3HexToInt(z[1]));
  }else if( strcmp(a[0], "@fault")==0 ){
    snprintf(kvFailOp, sizeof(kvFailOp), "%s", a[1]);
    kvFailN = atoi(a[2]);
    kvFailRc = atoi(a[3]);
    kvFailPersist = strchr(a[3], ' ')!=0;
  }else if( strcmp(a[0], "@vtab")==0 ){ tvRegister(db);
  }else if( strcmp(a[0], "@fts3")==0 ){ twRegister(db);
  }else if( strcmp(a[0], "@fts5")==0 ){ tfRegister(db);
  }else if( strcmp(a[0], "@rtree")==0 ){ tgRegister(db);
  }else if( strcmp(a[0], "@vfail")==0 ){
    snprintf(tvFailOp, sizeof(tvFailOp), "%s", a[1]);
    tvFailN = atoi(a[2]);
    tvFailRc = atoi(a[3]);
  }else if( strcmp(a[0], "@time")==0 ){
    kvNow = strtoll(a[1], 0, 10)/86400000.0;
    kvTick = atoi(a[2])/86400000.0;
  }else if( strcmp(a[0], "@tz")==0 ){
    ksZone = i;
    sqlite3_test_control(SQLITE_TESTCTRL_LOCALTIME_FAULT, i ? 2 : 1, ksLocaltime);
  }else if( strcmp(a[0], "@backup")==0 ){
    /* @backup I D:NAME S:NAME: backup I, to database NAME of connection D from database NAME of connection S */
    sqlite3 *pD = ksDb[a[2][0]-'0'], *pS = ksDb[a[3][0]-'0'];
    ksBackup[i] = sqlite3_backup_init(pD, &a[2][2], pS, &a[3][2]);
    if( ksBackup[i] ) printf("backup\n"); else ksErr(pD, sqlite3_errcode(pD));
  }else if( strcmp(a[0], "@bstep")==0 ){
    int rc = sqlite3_backup_step(ksBackup[i], atoi(a[2]));
    printf("bstep %d %d %d\n", rc, sqlite3_backup_remaining(ksBackup[i]), sqlite3_backup_pagecount(ksBackup[i]));
  }else if( strcmp(a[0], "@bfin")==0 ){
    sqlite3 *pD = ksBackup[i]->pDestDb;
    ksErr(pD, sqlite3_backup_finish(ksBackup[i]));
    ksBackup[i] = 0;
  }else if( strcmp(a[0], "@pending")==0 ){
    sqlite3_test_control(SQLITE_TESTCTRL_PENDING_BYTE, atoi(a[1])>0 ? atoi(a[1]) : 0x40000000);
  }else if( strcmp(a[0], "@heap")==0 ){
    sqlite3_hard_heap_limit64(atoi(a[1])>0 ? sqlite3_memory_used()+atoi(a[1]) : 0);
  }else if( strcmp(a[0], "@mem")==0 ){ printf("mem %d\n", (int)sqlite3_memory_used());
  }else if( strcmp(a[0], "@shm")==0 ){ kvShm = i;
  }else if( strcmp(a[0], "@shmst")==0 ){ kvShmState(kvFind(a[1]));
  }else if( strcmp(a[0], "@shmput")==0 ){
    KvFile *p = kvFind(a[1]);
    int off = atoi(a[2]);
    const char *z = a[3];
    for(; z[0] && z[1]; z+=2, off++){
      p->aShm[off>>15][off&32767] = (unsigned char)(sqlite3HexToInt(z[0])*16 + sqlite3HexToInt(z[1]));
    }
  }else if( strcmp(a[0], "@cp")==0 ){
    KvFile *p = kvFind(a[1]), *q = kvFind(a[2]);
    if( p ){
      if( q==0 ) q = kvCreate(a[2]);
      kvResize(q, 0);
      kvResize(q, p->n);
      memcpy(q->a, p->a, p->n);
    }
  }else if( strcmp(a[0], "@cut")==0 ){ kvResize(kvFind(a[1]), atoi(a[2]));
  }else if( strcmp(a[0], "@chmod")==0 ){ kvFind(a[1])->bReadonly = atoi(a[2]);
  }else if( strcmp(a[0], "@sector")==0 ){ kvSector = i;
  }else if( strcmp(a[0], "@devchar")==0 ){ kvDevChar = i;
  }else if( strcmp(a[0], "@persist")==0 ){ kvPersistWal = i;
  }else if( strcmp(a[0], "@when")==0 ){
    snprintf(kvWhenOp, sizeof(kvWhenOp), "%s", a[1]);
    kvWhenN = atoi(a[2]);
    ksWhenDb = a[3][0]-'0';
    snprintf(ksWhenSql, sizeof(ksWhenSql), "%s", &a[3][2]);
    kvWhen = ksWhen;
  }else if( strcmp(a[0], "@ckpt")==0 ){
    int nLog = -9, nCkpt = -9;
    int rc = sqlite3_wal_checkpoint_v2(db, a[2][0]=='-' ? 0 : a[2], i, &nLog, &nCkpt);
    printf("ckpt %d %d %d\n", rc, nLog, nCkpt);
  }else if( strcmp(a[0], "@hook")==0 ){ sqlite3_wal_hook(db, i ? ksWalHook : 0, 0);
  }else if( strcmp(a[0], "@int")==0 ){ sqlite3_interrupt(ksDb[i]);
  }else if( strcmp(a[0], "@io")==0 ){ ksIo = i; kvLogDrop();
  }else if( strcmp(a[0], "@reset_db")==0 ){
    /* The same random numbers for each script, whichever ran before it */
    sqlite3_test_control(SQLITE_TESTCTRL_PRNG_SEED, 1, (sqlite3*)0);
    kvReset();
    kvLogDigest = 1;
    tvFailN = 0;
    while( tvStores ) tvStore(tvStores->zKey, 0, 1);
  }else{ fprintf(stderr, "kat: unknown command %s\n", a[0]); exit(2); }
}
/* A made-up local time: UTC+1, or +2 from April to September; or, for zone 2, UTC-5:30 and -4:30. It is not known at
** t=1000000000. */
static int ksLocaltime(const void *pT, void *pTm){
  time_t t = *(const time_t*)pT;
  struct tm x;
  int bSummer;
  if( t==1000000000 ) return 1;
  gmtime_r(&t, &x);
  bSummer = x.tm_mon>=3 && x.tm_mon<=8;
  t += (ksZone==1 ? 3600 : -19800) + (bSummer ? 3600 : 0);
  gmtime_r(&t, (struct tm*)pTm);
  return 0;
}
static void ksIoLine(void){
  tvGoneLines();
  if( ksIo && kvLogCnt ) printf("io %d %08x\n", kvLogCnt, kvLogHash);
  kvLogDrop();
}
static void kuInstall(void);
static int kuCommand(char*);
static void katSql(const char *zFile, int bUnix){
  FILE *f = strcmp(zFile, "-") ? fopen(zFile, "rb") : stdin;
  static char zLine[1<<16], zSql[1<<18];
  int nSql = 0;
  if( f==0 ){ perror(zFile); exit(2); }
  sqlite3_vfs_register(&kvVfs, !bUnix);
  if( bUnix ){ kuInstall(); umask(022); }
  kvLogDigest = 1;
  sqlite3_test_control(SQLITE_TESTCTRL_PRNG_SEED, 1, (sqlite3*)0);
  sqlite3_test_control(SQLITE_TESTCTRL_LOCALTIME_FAULT, 1);
  printf("# SQL text run from end to end (oracle/kat): see katSql in kat.c. The scripts are *.cases.\n");
  fflush(stdout);
  while( 1 ){
    char *z = fgets(zLine, sizeof(zLine), f);
    if( z && z[0]=='#' ) continue;
    if( z==0 || z[0]=='@' ){
      if( nSql>0 ){
        zSql[nSql] = 0;
        ksSql(ksDb[ksCur], zSql);
        ksIoLine();
        printf(".\n");
        nSql = 0;
      }
      if( z==0 ) break;
      z[strlen(z)-1] = 0;
      printf("> %s\n", z);
      if( !bUnix || !kuCommand(z) ) ksCommand(z);
      ksIoLine();
      printf(".\n");
      fflush(stdout);
      continue;
    }
    if( z[0]=='\n' ) continue;
    printf("> %s", z);
    memcpy(&zSql[nSql], z, strlen(z));
    nSql += (int)strlen(z);
  }
  fclose(f);
}
/* ---- SQL text run on the files of the operating system: the VFSes of os_unix.c.
**
** "kat unix FILE" runs a script as katSql does, with "unix" as the default VFS and "kv" beside it; if FILE is "-", it reads
** the script from standard input and answers each command before it reads the next, so that several processes can work on
** a database in turn. These commands are added:
**   @st FILE            prints the size and the permissions of a file     @hash FILE  prints a hash of its bytes (it opens
**                       and closes the file, which drops the locks of this process on it)
**   @rm FILE, @rmd DIR  delete a file or an empty directory     @mkd DIR  makes a directory
**   @cd DIR             changes the working directory     @ln Z FILE  makes a symbolic link to Z     @mode FILE N  chmod
**   @sys NAME N K E     makes K calls of the system call NAME fail with errno E, the first being the N-th from here on, as
**                       tests do with xSetSystemCall; N=0 ends that     @sysn  prints how many calls of NAME there were
**   @fc OP N NAME       sqlite3_file_control on database NAME of the current connection with an int64 or int argument N,
**                       and prints the argument afterwards; "@fc OP s NAME" for an operation that gives a text
**   @errno              sqlite3_system_errno
**   @lk FILE T OFF N    takes a lock on N bytes of FILE from OFF, r or w, or gives it up, u, as another process would (it
**                       is a lock of the open file, which conflicts with those of the process); prints 0 or an errno
**   @lkq FILE OFF N     prints for each of these bytes the lock that SQLite has on it: r, w or -
**   @fds                prints how many files are open that were not at the start, with those of @lk
**   @cpf FILE FILE2     makes FILE2 a copy of FILE, which SQLite may have open
**   @lkx                closes the files that @lk and @lkq opened
**   @full PATH, @acc FLAGS PATH, @del SYNC PATH  call xFullPathname, xAccess and xDelete of the VFS "unix" */
static char kuName[32];
static int kuAt = 0, kuCnt = 0, kuErrno = 0, kuSeen = 0;
static int kuFail(const char *zName){
  if( kuAt==0 || strcmp(zName, kuName) ) return 0;
  kuSeen++;
  if( kuSeen>=kuAt && kuSeen<kuAt+kuCnt ){ errno = kuErrno; return 1; }
  return 0;
}
static int kuOpen(const char *z, int f, int m){ return kuFail("open") ? -1 : open(z, f, m); }
static int kuClose(int fd){ return kuFail("close") ? -1 : close(fd); }
static int kuAccess(const char *z, int m){ return kuFail("access") ? -1 : access(z, m); }
static char *kuGetcwd(char *z, size_t n){ return kuFail("getcwd") ? 0 : getcwd(z, n); }
static int kuStat(const char *z, struct stat *p){ return kuFail("stat") ? -1 : stat(z, p); }
static int kuFstat(int fd, struct stat *p){ return kuFail("fstat") ? -1 : fstat(fd, p); }
static int kuLstat(const char *z, struct stat *p){ return kuFail("lstat") ? -1 : lstat(z, p); }
static int kuFtruncate(int fd, off_t n){ return kuFail("ftruncate") ? -1 : ftruncate(fd, n); }
static int kuFcntl(int fd, int op, ...){
  void *p; va_list ap;
  va_start(ap, op); p = va_arg(ap, void*); va_end(ap);
  return kuFail("fcntl") ? -1 : fcntl(fd, op, p);
}
static ssize_t kuRead(int fd, void *p, size_t n){ return kuFail("read") ? -1 : read(fd, p, n); }
static ssize_t kuPread(int fd, void *p, size_t n, off_t o){ return kuFail("pread") ? -1 : pread(fd, p, n, o); }
static ssize_t kuPwrite(int fd, const void *p, size_t n, off_t o){ return kuFail("pwrite") ? -1 : pwrite(fd, p, n, o); }
static int kuFchmod(int fd, mode_t m){ return kuFail("fchmod") ? -1 : fchmod(fd, m); }
static int kuFchown(int fd, uid_t u, gid_t g){ return kuFail("fchown") ? -1 : fchown(fd, u, g); }
/* SQLite calls fchown only as root: with this the answers are the same for every user (a user may give a file to itself) */
static uid_t kuGeteuid(void){ return 0; }
static int kuUnlink(const char *z){ return kuFail("unlink") ? -1 : unlink(z); }
static int kuMkdir(const char *z, mode_t m){ return kuFail("mkdir") ? -1 : mkdir(z, m); }
static int kuRmdir(const char *z){ return kuFail("rmdir") ? -1 : rmdir(z); }
static ssize_t kuReadlink(const char *z, char *p, size_t n){ return kuFail("readlink") ? -1 : readlink(z, p, n); }
static void *kuMmap(void *p, size_t n, int a, int b, int fd, off_t o){
  return kuFail("mmap") ? MAP_FAILED : mmap(p, n, a, b, fd, o);
}
static int kuFdCount(void){
  int i, n = 0;
  for(i=0; i<256; i++) n += fcntl(i, F_GETFD)>=0;
  return n;
}
static int kuFdBase = 0;
static int kuSleep(sqlite3_vfs *p, int n){ return n; }
static void kuInstall(void){
  static const struct { const char *z; sqlite3_syscall_ptr x; } a[] = {
#define KU(z,x) { z, (sqlite3_syscall_ptr)x }
    KU("open",kuOpen), KU("close",kuClose), KU("access",kuAccess), KU("getcwd",kuGetcwd), KU("stat",kuStat),
    KU("fstat",kuFstat), KU("lstat",kuLstat), KU("ftruncate",kuFtruncate), KU("fcntl",kuFcntl), KU("read",kuRead),
    KU("pread",kuPread), KU("pwrite",kuPwrite), KU("fchmod",kuFchmod), KU("fchown",kuFchown), KU("unlink",kuUnlink),
    KU("mkdir",kuMkdir), KU("rmdir",kuRmdir), KU("readlink",kuReadlink), KU("mmap",kuMmap), KU("geteuid",kuGeteuid),
#undef KU
  };
  sqlite3_vfs *p = sqlite3_vfs_find("unix");
  /* No VFS sleeps: nobody gives up a lock while SQLite waits for it */
  static const char *azVfs[] = { "unix", "unix-none", "unix-dotfile", "unix-excl" };
  int i;
  kuFdBase = kuFdCount();
  for(i=0; i<4; i++) sqlite3_vfs_find(azVfs[i])->xSleep = kuSleep;
  for(i=0; i<(int)(sizeof(a)/sizeof(a[0])); i++){
    if( p->xSetSystemCall(p, a[i].z, a[i].x) ){ printf("no system call %s\n", a[i].z); exit(2); }
  }
}
/* sscanf on what follows the command: its own space in a format would match no space too, and "@rm" be "@rmd". */
#define KU_ARGS(z, ...) (strncmp(zLine, z, strlen(z)) ? 0 : sscanf(&zLine[strlen(z)], __VA_ARGS__))
/* The descriptor for the locks of @lk and @lkq on a file. It stays open: closing it would drop the locks of SQLite. */
static char kuLkName[8][200];
static int kuLkFd[8], kuLkCnt = 0;
static int kuLkFile(const char *z){
  int i;
  for(i=0; i<kuLkCnt; i++) if( strcmp(z, kuLkName[i])==0 ) return kuLkFd[i];
  if( kuLkCnt==8 ){ printf("too many files\n"); exit(2); }
  strcpy(kuLkName[i], z);
  kuLkFd[i] = open(z, O_RDWR|O_CLOEXEC);
  if( kuLkFd[i]>=0 ) kuLkCnt++;
  return kuLkFd[i];
}
/* It reads by the descriptor of SQLite: to close another one would drop the locks of the process */
static void kuCopy(const char *z, const char *z2){
  char aBuf[4096];
  int n, i, fd = -1, out = open(z2, O_RDWR|O_CREAT|O_TRUNC, 0644);
  sqlite3_int64 o = 0;
  struct stat s, s2;
  if( stat(z, &s) || out<0 ){ printf("no copy\n"); if( out>=0 ) close(out); return; }
  for(i=0; i<256 && fd<0; i++) if( fstat(i, &s2)==0 && s2.st_ino==s.st_ino && s2.st_dev==s.st_dev ) fd = i;
  if( fd<0 ) printf("not open\n");
  else while( (n = pread(fd, aBuf, sizeof(aBuf), o))>0 ){ pwrite(out, aBuf, n, o); o += n; }
  close(out);
}
static int kuCommand(char *zLine){
  sqlite3_vfs *p = sqlite3_vfs_find("unix");
  sqlite3 *db = ksDb[ksCur];
  char z[1024], z2[1024];
  int n, m, k, e;
  if( KU_ARGS("@st ", "%1000s", z)==1 ){
    struct stat s;
    if( stat(z, &s) ) printf("st -\n"); else printf("st %lld %o\n", (long long)s.st_size, (int)(s.st_mode & 0777));
  }else if( KU_ARGS("@hash ", "%1000s", z)==1 ){
    FILE *f = fopen(z, "rb");
    unsigned h = 0;
    if( f==0 ){ printf("hash -\n"); return 1; }
    while( (k = getc(f))!=EOF ) h = h*31 + k;
    fclose(f);
    printf("hash %08x\n", h);
  }else if( KU_ARGS("@rm ", "%1000s", z)==1 ){ unlink(z);
  }else if( KU_ARGS("@rmd ", "%1000s", z)==1 ){ rmdir(z);
  }else if( KU_ARGS("@mkd ", "%1000s", z)==1 ){ mkdir(z, 0777);
  }else if( KU_ARGS("@cd ", "%1000s", z)==1 ){ if( chdir(z) ) printf("cannot change to it\n");
  }else if( KU_ARGS("@ln ", "%1000s %1000s", z, z2)==2 ){ if( symlink(z, z2) ) printf("no link\n");
  }else if( KU_ARGS("@mode ", "%1000s %o", z, &n)==2 ){ chmod(z, n);
  }else if( KU_ARGS("@sys ", "%31s %d %d %d", z, &n, &k, &e)==4 ){
    strcpy(kuName, z); kuAt = n; kuCnt = k; kuErrno = e; kuSeen = 0;
  }else if( strcmp(zLine, "@sysn")==0 ){ printf("sysn %d\n", kuSeen);
  }else if( KU_ARGS("@fc ", "%d s %100s", &n, z)==2 ){
    char *zOut = 0;
    k = sqlite3_file_control(db, z, n, &zOut);
    printf("fc %d %s\n", k, zOut ? zOut : "-");
    sqlite3_free(zOut);
  }else if( KU_ARGS("@fc ", "%d %d %100s", &n, &m, z)==3 ){
    sqlite3_int64 v = m;
    int i = m;
    int bInt = n!=SQLITE_FCNTL_SIZE_HINT && n!=SQLITE_FCNTL_MMAP_SIZE;
    k = sqlite3_file_control(db, z, n, bInt ? (void*)&i : (void*)&v);
    printf("fc %d %lld\n", k, bInt ? (long long)i : (long long)v);
  }else if( strcmp(zLine, "@errno")==0 ){ printf("errno %d\n", sqlite3_system_errno(db));
  }else if( KU_ARGS("@lk ", "%199s %1s %d %d", z, z2, &n, &m)==4 ){
    struct flock f;
    memset(&f, 0, sizeof(f));
    f.l_type = z2[0]=='r' ? F_RDLCK : z2[0]=='w' ? F_WRLCK : F_UNLCK;
    f.l_start = n;
    f.l_len = m;
    k = kuLkFile(z);
    printf("lk %d\n", k<0 ? -1 : fcntl(k, 37 /* F_OFD_SETLK */, &f) ? errno : 0);
  }else if( KU_ARGS("@lkq ", "%199s %d %d", z, &n, &m)==3 ){
    k = kuLkFile(z);
    printf("lkq ");
    for(e=n; e<n+m; e++){
      struct flock f;
      memset(&f, 0, sizeof(f));
      f.l_type = F_WRLCK;
      f.l_start = e;
      f.l_len = 1;
      if( k<0 || fcntl(k, 36 /* F_OFD_GETLK */, &f) ) printf("?");
      else printf("%c", f.l_type==F_UNLCK ? '-' : f.l_type==F_RDLCK ? 'r' : 'w');
    }
    printf("\n");
  }else if( strcmp(zLine, "@fds")==0 ){ printf("fds %d\n", kuFdCount() - kuFdBase);
  }else if( KU_ARGS("@cpf ", "%1000s %1000s", z, z2)==2 ){ kuCopy(z, z2);
  }else if( strcmp(zLine, "@lkx")==0 ){ while( kuLkCnt>0 ) close(kuLkFd[--kuLkCnt]);
  }else if( KU_ARGS("@full ", "%1000s", z)==1 ){
    char zOut[600];
    k = p->xFullPathname(p, z, p->mxPathname+1, zOut);
    printf("full %d %s\n", k, zOut);
  }else if( KU_ARGS("@acc ", "%d %1000s", &n, z)==2 ){
    int r = -1;
    k = p->xAccess(p, z, n, &r);
    printf("acc %d %d\n", k, r);
  }else if( KU_ARGS("@del ", "%d %1000s", &n, z)==2 ){ printf("del %d\n", p->xDelete(p, z, n));
  }else return 0;
  return 1;
}

int main(int argc, char **argv){
  if( argc<2 ){ fprintf(stderr, "usage: kat varint|atof|atoi|fpdecode|int64totext|arith|logest|utf|random|hash|keyword|bitvec|rowset|complete|printf|malloc|pcache v\n"); return 2; }
  /* The port has 64-bit doubles only (decision 0004). Initialize first: it resets the flag. */
  sqlite3_initialize();
  sqlite3_test_control(SQLITE_TESTCTRL_USELONGDOUBLE, 0);
  if( strcmp(argv[1], "attach")==0 ){ katAttach(); return 0; }
  if( strcmp(argv[1], "varint")==0 ){ katVarint(); return 0; }
  if( strcmp(argv[1], "atof")==0 ){ katAtoF(); return 0; }
  if( strcmp(argv[1], "atoi")==0 ){ katAtoi(); return 0; }
  if( strcmp(argv[1], "fpdecode")==0 ){ katFpDecode(); return 0; }
  if( strcmp(argv[1], "int64totext")==0 ){ katInt64ToText(); return 0; }
  if( strcmp(argv[1], "arith")==0 ){ katArith(); return 0; }
  if( strcmp(argv[1], "logest")==0 ){ katLogEst(); return 0; }
  if( strcmp(argv[1], "utf")==0 ){ katUtf(); return 0; }
  if( strcmp(argv[1], "random")==0 ){ katRandom(); return 0; }
  if( strcmp(argv[1], "hash")==0 ){ katHash(); return 0; }
  if( strcmp(argv[1], "keyword")==0 ){ katKeyword(); return 0; }
  if( strcmp(argv[1], "bitvec")==0 ){ katBitvec(); return 0; }
  if( strcmp(argv[1], "rowset")==0 ){ katRowSet(); return 0; }
  if( strcmp(argv[1], "complete")==0 ){ katComplete(); return 0; }
  if( strcmp(argv[1], "printf")==0 ){ katPrintf(); return 0; }
  if( strcmp(argv[1], "malloc")==0 ){ katMalloc(); return 0; }
  if( strcmp(argv[1], "record")==0 ){ krRecord(0); krRecord(1); krRecord(2); return 0; }
  if( strcmp(argv[1], "token")==0 ){ katToken(); return 0; }
  if( strcmp(argv[1], "parser")==0 ){ katParser(); return 0; }
  if( strcmp(argv[1], "func")==0 ){ katFunc(); return 0; }
  if( strcmp(argv[1], "mem")==0 ){ kmMem(0); kmMem(1); return 0; }
  if( strcmp(argv[1], "vdbe")==0 ){ katVdbe(); return 0; }
  if( strcmp(argv[1], "pcache")==0 ){ katPcache(argc>2 ? atoi(argv[2]) : 0); return 0; }
  if( strcmp(argv[1], "vfs")==0 ){ katVfs(); return 0; }
  if( strcmp(argv[1], "pager")==0 && argc>2 ){ katPager(argv[2]); return 0; }
  if( strcmp(argv[1], "sql")==0 && argc>2 ){ katSql(argv[2], 0); return 0; }
  if( strcmp(argv[1], "unix")==0 && argc>2 ){ katSql(argv[2], 1); return 0; }
  if( strcmp(argv[1], "btree")==0 && argc>2 ){ katBtree(argv[2]); return 0; }
  fprintf(stderr, "kat: unknown subcommand %s\n", argv[1]);
  return 2;
}
