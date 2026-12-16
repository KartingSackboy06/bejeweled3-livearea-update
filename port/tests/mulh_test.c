/* Portable mulhd/mulhdu (port/patches/apply_vita_mulh.py) vs __int128 on a 64-bit host. */
#include <stdint.h>
#include <stdio.h>
static uint64_t s=0x9E3779B97F4A7C15ull;
static uint64_t rnd(void){s^=s<<13;s^=s>>7;s^=s<<17;return s;}
static uint64_t hu(uint64_t a_, uint64_t b_){
  const uint64_t p0_=(a_&0xFFFFFFFFu)*(b_&0xFFFFFFFFu),p1_=(a_&0xFFFFFFFFu)*(b_>>32),p2_=(a_>>32)*(b_&0xFFFFFFFFu),p3_=(a_>>32)*(b_>>32);
  const uint64_t m_=(p0_>>32)+(p1_&0xFFFFFFFFu)+(p2_&0xFFFFFFFFu);
  return p3_+(p1_>>32)+(p2_>>32)+(m_>>32);}
static uint64_t hs(uint64_t a_, uint64_t b_){return hu(a_,b_)-((int64_t)a_<0?b_:0)-((int64_t)b_<0?a_:0);}
int main(void){
  static const uint64_t sp[]={0,1,2,3,0x7FFFFFFFull,0x80000000ull,0xFFFFFFFFull,0x100000000ull,0x7FFFFFFFFFFFFFFFull,
    0x8000000000000000ull,0x8000000000000001ull,0xFFFFFFFFFFFFFFFFull,0xFFFFFFFFFFFFFFFEull,0xFFFFFFFF00000000ull,0x00000000FFFFFFFFull};
  long n=0,bad=0; int k=sizeof sp/sizeof *sp;
  for(long i=0;i<k*k+50000000L;i++){
    uint64_t a,b; if(i<k*k){a=sp[i/k];b=sp[i%k];} else {a=rnd();b=rnd(); if(i&1) a>>=(rnd()&63); if(i&2) b=~b>>(rnd()&63);}
    uint64_t ru=(uint64_t)(((unsigned __int128)a*b)>>64);
    uint64_t rs=(uint64_t)(int64_t)(((__int128)(int64_t)a*(__int128)(int64_t)b)>>64);
    if(hu(a,b)!=ru||hs(a,b)!=rs){ if(bad<5) printf("BAD %016llx %016llx\n",(unsigned long long)a,(unsigned long long)b); bad++; }
    n++;}
  printf("%ld cases, %ld failures\n",n,bad); return bad!=0;}
