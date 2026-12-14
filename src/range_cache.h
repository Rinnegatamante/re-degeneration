#ifndef RDG_RANGE_CACHE_H
#define RDG_RANGE_CACHE_H
#include <stddef.h>
#include <stdint.h>
/* A short-lived cache for one synchronous read-only traversal. It must not
 * survive a guest callback or an allocation/protection change. */
enum { RDG_RANGE_CAPACITY=8 };
typedef struct { uintptr_t base; size_t length; unsigned access; } rdg_mem_range;
typedef struct { rdg_mem_range ranges[RDG_RANGE_CAPACITY]; unsigned next,count; } rdg_range_cache;
static inline int rdg_range_contains(rdg_mem_range r,uintptr_t p,size_t n,unsigned access)
{
    return p && n && n<=UINTPTR_MAX-p && r.base && r.length<=UINTPTR_MAX-r.base &&
        p>=r.base && p-r.base<r.length && n<=r.length-(p-r.base) && (r.access&access)==access;
}
static inline int rdg_range_lookup(const rdg_range_cache *c,uintptr_t p,size_t n,unsigned access)
{
    for(unsigned i=0;i<c->count;i++)if(rdg_range_contains(c->ranges[i],p,n,access))return 1;
    return 0;
}
static inline void rdg_range_remember(rdg_range_cache *c,rdg_mem_range r,uintptr_t p,size_t n,unsigned access)
{
    if(!rdg_range_contains(r,p,n,access))return;
    c->ranges[c->next]=r;c->next=(c->next+1)%RDG_RANGE_CAPACITY;
    if(c->count<RDG_RANGE_CAPACITY)c->count++;
}
#endif
