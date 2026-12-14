#include "range_cache.h"
#include <assert.h>
#include <stdio.h>
#define R 4u
#define W 2u
int main(void)
{
    rdg_range_cache c={0};rdg_mem_range r={0x100000,0x10000,R|W};
    assert(!rdg_range_lookup(&c,0x100004,4,R));
    rdg_range_remember(&c,r,0x100004,4,R);
    for(unsigned i=0;i<500;i++)assert(rdg_range_lookup(&c,0x100000+i*32,32,R));
    assert(rdg_range_lookup(&c,0x10ffff,1,R));
    assert(!rdg_range_lookup(&c,0x10ffff,2,R));
    assert(!rdg_range_lookup(&c,0xfffff,1,R));
    assert(!rdg_range_lookup(&c,0x110000,1,R));
    assert(!rdg_range_lookup(&c,0x100004,4,1));
    assert(!rdg_range_lookup(&c,0x100004,0,R));
    assert(!rdg_range_lookup(&c,UINTPTR_MAX-3,8,R));
    rdg_range_remember(&c,(rdg_mem_range){0x300000,0x100,R},0x300000,4,R);
    assert(rdg_range_lookup(&c,0x300000,4,R));assert(!rdg_range_lookup(&c,0x300000,4,W));
    for(unsigned i=0;i<16;i++){uintptr_t base=0x400000+i*0x1000;rdg_range_remember(&c,(rdg_mem_range){base,0x1000,R},base,4,R);assert(rdg_range_lookup(&c,base+8,4,R));}
    assert(c.count==8&&!rdg_range_lookup(&c,0x100004,4,R));
    printf("range-cache: 500 in-range queries, permission, boundary and eviction checks passed\n");
    return 0;
}
