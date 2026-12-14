#include "s3e_profile.h"
#if defined(RDG_S3E_DIRECT) && !defined(RDG_S3E_PERF)
#include "s3e_math.h"
#include "perf.h"
#include <stdint.h>
#include <string.h>
#include <psp2/kernel/clib.h>
#include <kubridge.h>
static void *forward_copy(void *dst,const void *src,size_t n)
{
    uintptr_t d=(uintptr_t)dst,s=(uintptr_t)src;
    if(!n||n>UINTPTR_MAX-d)return dst;
    if(d<=s||d-s>=n)return memmove(dst,src,n);
    volatile unsigned char *p=dst;const volatile unsigned char *q=src;
    for(size_t i=0;i<n;i++)p[i]=q[i];
    return dst;
}
static void *forward_set(void *dst,int c,size_t n)
{return !n||n>UINTPTR_MAX-(uintptr_t)dst?dst:memset(dst,c,n);}
static const struct {const char *name;uint32_t offset,size,hash;unsigned thumb;void *fn;} patches[]={
 {"transform",0x4648,0x5e,0x504e601f,1,rdg_q12_transform},
 {"scale",0x4828,0x38,0xc1d4c689,1,rdg_q12_scale},
 {"add",0x46c0,0x24,0x75f757ba,1,rdg_q12_add},
 {"sub",0xd8c,0x24,0x0c54cf1d,1,rdg_q12_sub},
 {"dot",0x46e4,0x1c,0x78ac2e44,1,rdg_q12_dot},
 {"cross",0x4700,0x11c,0x699b26e3,1,rdg_q12_cross},
 {"mul64",0xabc6c,0x48,0x791e5945,0,rdg_mul64},
 {"copy",0xa0194,0x28,0x67df79b7,0,forward_copy},
 {"set",0xa0224,0x20,0xee0a3229,0,forward_set},
 {"quat_mul",0x160e8,0x104,0x5b862b47,1,rdg_q30_quat_mul},
 {"rotate",0x161ec,0x29a,0xb06ffb9b,1,rdg_q30_rotate}
};
void rdg_s3e_install(unsigned char *image)
{
    static int installed;
    if(installed||!image)return;
#ifdef RDG_PERF
    if(!(rdg_perf_flags()&128u)){sceClibPrintf("RDG S3E DIRECT: disabled\n");installed=1;return;}
#endif
    for(unsigned i=0;i<sizeof(patches)/sizeof(*patches);i++){
        uint32_t h=2166136261u;for(unsigned j=0;j<patches[i].size;j++)h=(h^image[patches[i].offset+j])*16777619u;
        if(h!=patches[i].hash){sceClibPrintf("RDG S3E DIRECT: signature mismatch %s\n",patches[i].name);return;}
    }
    for(unsigned i=0;i<sizeof(patches)/sizeof(*patches);i++){
        uint32_t jump[2]={patches[i].thumb?0xf000f8dfu:0xe51ff004u,(uintptr_t)patches[i].fn};
        void *p=image+patches[i].offset;memcpy(p,jump,8);kuKernelFlushCaches(p,8);
    }
    installed=1;sceClibPrintf("RDG S3E DIRECT: installed %u replacements\n",(unsigned)(sizeof(patches)/sizeof(*patches)));
}
#endif
