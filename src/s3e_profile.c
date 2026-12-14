#include "s3e_profile.h"
#ifdef RDG_S3E_PERF
#include "s3e_math.h"
#include <stdint.h>
#include <string.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/sysmem.h>
#include <kubridge.h>
/* All candidate prologues are aligned, exactly eight bytes and have no
 * PC-relative addressing or branch. Build private trampolines from the
 * user's mapped code, once, before entering the image. No runtime unhook. */
enum { TRANSFORM,SCALE,ADD,SUB,DOT,CROSS,MUL64,COPY,SET,NORM,LENGTH,FMUL,DMUL,COUNT };
static void *original[COUNT];
static unsigned char *installed;
static unsigned optimize;
static inline unsigned fast_mode(void){return __atomic_load_n(&optimize,__ATOMIC_RELAXED);}
static __thread struct {uint32_t calls,samples,elapsed;} stat[COUNT];
static inline uint32_t begin(unsigned i){unsigned n=++stat[i].calls;return (n&31)==1?sceKernelGetProcessTimeLow():0;}
static inline void end(unsigned i,uint32_t t){if(t){stat[i].samples++;stat[i].elapsed+=sceKernelGetProcessTimeLow()-t;}}
#define WRAP3(name,id,fast) static void *name(int32_t *d,const int32_t *a,const int32_t *b){uint32_t t=begin(id);void *r=fast_mode()?fast(d,a,b):((void *(*)(int32_t*,const int32_t*,const int32_t*))original[id])(d,a,b);end(id,t);return r;}
WRAP3(transform,TRANSFORM,rdg_q12_transform)
WRAP3(add,ADD,rdg_q12_add)
WRAP3(sub,SUB,rdg_q12_sub)
WRAP3(cross,CROSS,rdg_q12_cross)
static void *scale(int32_t *d,const int32_t *a,int32_t b){uint32_t t=begin(SCALE);void *r=fast_mode()?rdg_q12_scale(d,a,b):((void *(*)(int32_t*,const int32_t*,int32_t))original[SCALE])(d,a,b);end(SCALE,t);return r;}
static int32_t dot(const int32_t *a,const int32_t *b){uint32_t t=begin(DOT);int32_t r=fast_mode()?rdg_q12_dot(a,b):((int32_t(*)(const int32_t*,const int32_t*))original[DOT])(a,b);end(DOT,t);return r;}
static uint64_t mul64(uint64_t a,uint64_t b){uint32_t t=begin(MUL64);uint64_t r=fast_mode()?rdg_mul64(a,b):((uint64_t(*)(uint64_t,uint64_t))original[MUL64])(a,b);end(MUL64,t);return r;}
static void *copy(void *d,const void *s,size_t n){uint32_t t=begin(COPY);void *r;uintptr_t a=(uintptr_t)d,b=(uintptr_t)s;
    /* Preserve original forward-copy semantics for destructive overlap. */
    if(fast_mode()&&n<=UINTPTR_MAX-a&&n<=UINTPTR_MAX-b&&(a<=b||a-b>=n))r=memmove(d,s,n);else r=((void *(*)(void*,const void*,size_t))original[COPY])(d,s,n);end(COPY,t);return r;}
static void *set(void *d,int c,size_t n){uint32_t t=begin(SET);void *r=fast_mode()&&n<=UINTPTR_MAX-(uintptr_t)d?memset(d,c,n):((void *(*)(void*,int,size_t))original[SET])(d,c,n);end(SET,t);return r;}
static void norm(int32_t *a){uint32_t t=begin(NORM);((void(*)(int32_t*))original[NORM])(a);end(NORM,t);}
static int32_t length(const int32_t *a){uint32_t t=begin(LENGTH);int32_t r=((int32_t(*)(const int32_t*))original[LENGTH])(a);end(LENGTH,t);return r;}
static float fmul(float a,float b){uint32_t t=begin(FMUL);float r=((float(*)(float,float))original[FMUL])(a,b);end(FMUL,t);return r;}
static double dmul(double a,double b){uint32_t t=begin(DMUL);double r=((double(*)(double,double))original[DMUL])(a,b);end(DMUL,t);return r;}
static const struct {const char *name;uint32_t off,len,hash;unsigned thumb;void *fn;} spec[COUNT]={
 {"transform",0x4648,0x5e,0x504e601f,1,transform}, {"scale",0x4828,0x38,0xc1d4c689,1,scale},
 {"add",0x46c0,0x24,0x75f757ba,1,add}, {"sub",0xd8c,0x24,0x0c54cf1d,1,sub},
 {"dot",0x46e4,0x1c,0x78ac2e44,1,dot}, {"cross",0x4700,0x11c,0x699b26e3,1,cross},
 {"mul64",0xabc6c,0x48,0x791e5945,0,mul64}, {"copy",0xa0194,0x28,0x67df79b7,0,copy},
 {"set",0xa0224,0x20,0xee0a3229,0,set}, {"norm",0xc0a7c,8,0xff725ca4,0,norm},
 {"length",0xc0728,8,0x898230f4,0,length}, {"fmul",0xab730,8,0xc5e09666,0,fmul}, {"dmul",0xaad54,8,0x6a905f5d,0,dmul}};
static uint32_t hash(const unsigned char *p,unsigned n){uint32_t h=2166136261u;while(n--)h=(h^*p++)*16777619u;return h;}
static void jump(void *p,unsigned thumb,uintptr_t target){uint32_t v[2]={thumb?0xf000f8dfu:0xe51ff004u,target};memcpy(p,v,8);}
void rdg_s3e_install(unsigned char *image)
{
    if(installed||!image)return;
    for(unsigned i=0;i<COUNT;i++)if(hash(image+spec[i].off,spec[i].len)!=spec[i].hash){sceClibPrintf("RDG S3E: signature mismatch %s\n",spec[i].name);return;}
    SceUID block=sceKernelAllocMemBlock("rdg_s3e_tramp",SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,4096,NULL);void *mem=NULL;
    if(block<0)return;
    if(sceKernelGetMemBlockBase(block,&mem)<0||kuKernelMemProtect(mem,4096,KU_KERNEL_PROT_READ|KU_KERNEL_PROT_WRITE|KU_KERNEL_PROT_EXEC)<0){sceKernelFreeMemBlock(block);return;}
    for(unsigned i=0;i<COUNT;i++){
        unsigned char *p=image+spec[i].off,*tramp=(unsigned char *)mem+i*16;
        memcpy(tramp,p,8);jump(tramp+8,spec[i].thumb,(uintptr_t)(p+8)|spec[i].thumb);original[i]=(void *)((uintptr_t)tramp|spec[i].thumb);
    }
    kuKernelFlushCaches(mem,COUNT*16);
    for(unsigned i=0;i<COUNT;i++){unsigned char *p=image+spec[i].off;jump(p,spec[i].thumb,(uintptr_t)spec[i].fn);kuKernelFlushCaches(p,8);}
    installed=image;sceClibPrintf("RDG S3E: installed %u guarded hooks at %p\n",COUNT,image);
}
void rdg_s3e_report(void)
{
    if(!installed)return;
    sceClibPrintf("RDG S3E WINDOW: opt=%u\n",fast_mode());
    for(unsigned i=0;i<COUNT;i++)if(stat[i].calls)sceClibPrintf("RDG S3E: opt=%u %s calls=%u samples=%u us=%u\n",optimize,spec[i].name,stat[i].calls,stat[i].samples,stat[i].elapsed);
    memset(stat,0,sizeof(stat));__atomic_store_n(&optimize,fast_mode()^1u,__ATOMIC_RELAXED);
}
#endif
