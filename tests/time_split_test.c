#include "time_split.h"
#include <assert.h>
#include <stdio.h>
static void check(int64_t x)
{
    rdg_time_parts t=rdg_split_us(x);
    assert(t.sec==x/1000000&&t.usec==x%1000000);
}
static void real(int64_t off,int64_t elapsed)
{
    int64_t x=off+elapsed;rdg_time_parts t=rdg_split_realtime(off,rdg_split_us(off),elapsed);
    assert(t.sec==x/1000000&&t.usec==x%1000000);
}
int main(void)
{
    uint64_t rng=0x5393848934ull;
    for(int i=0;i<1000000;i++){
        rng=rng*6364136223846793005ull+1;
        uint32_t x=(uint32_t)(rng>>32);check(x);check(-(int64_t)x);check((int64_t)(rng>>1));
        real(1796750000123456ll,x);real(-23456,x);real(1796750000123456ll,(int64_t)x+UINT32_MAX);
    }
    for(int i=-4;i<=4;i++){check((int64_t)UINT32_MAX+i);check(1000000+i);check(-1000000+i);real(1999999,i+4);}
    puts("time split: 6000036 exact cases");return 0;
}
