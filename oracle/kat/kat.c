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

int main(int argc, char **argv){
  if( argc<2 ){ fprintf(stderr, "usage: kat varint|atof|atoi\n"); return 2; }
  /* The port has 64-bit doubles only (decision 0004). Initialize first: it resets the flag. */
  sqlite3_initialize();
  sqlite3_test_control(SQLITE_TESTCTRL_USELONGDOUBLE, 0);
  if( strcmp(argv[1], "varint")==0 ){ katVarint(); return 0; }
  if( strcmp(argv[1], "atof")==0 ){ katAtoF(); return 0; }
  if( strcmp(argv[1], "atoi")==0 ){ katAtoi(); return 0; }
  fprintf(stderr, "kat: unknown subcommand %s\n", argv[1]);
  return 2;
}
