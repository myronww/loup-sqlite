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

int main(int argc, char **argv){
  if( argc<2 ){ fprintf(stderr, "usage: kat varint\n"); return 2; }
  if( strcmp(argv[1], "varint")==0 ){ katVarint(); return 0; }
  fprintf(stderr, "kat: unknown subcommand %s\n", argv[1]);
  return 2;
}
