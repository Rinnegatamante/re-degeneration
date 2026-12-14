#include "android_runtime.h"
#include "perf.h"
#include "time_split.h"
#include "native_symbols.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <time.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/clib.h>
#include <psp2/rtc.h>
#include <kubridge.h>
#include <pthread.h>
#include <psp2/kernel/sysmem.h>

static int64_t real_offset;
static rdg_time_parts real_base;
void redegen_clock_init(void)
{
    uint64_t now = sceKernelGetProcessTimeWide();
    SceDateTime date={0};
    time_t epoch = 0;
    if (sceRtcGetCurrentClock(&date,0) >= 0)
        sceRtcGetTime_t(&date,&epoch);
    real_offset = (int64_t)epoch*1000000+date.microsecond-(int64_t)now;
    real_base=rdg_split_us(real_offset);
}
static int64_t realtime(void) { return (int64_t)sceKernelGetProcessTimeWide()+real_offset; }
static rdg_time_parts read_time(int real)
{
    int64_t now=(int64_t)sceKernelGetProcessTimeWide();
#ifdef RDG_PERF
    if(rdg_perf_flags()&8)
        return real?rdg_split_realtime(real_offset,real_base,now):rdg_split_us(now);
#elif defined(RDG_FAST_CLOCK)
    return real?rdg_split_realtime(real_offset,real_base,now):rdg_split_us(now);
#endif
    int64_t us=now+(real?real_offset:0);
    return (rdg_time_parts){us/1000000,(int32_t)(us%1000000)};
}
int redegen_clock_gettime(int id,int32_t result[2])
{
    RDG_BEGIN(clock_begin);
    rdg_time_parts t=read_time(id==0);
    result[0]=(int32_t)t.sec;
    result[1]=t.usec*1000;
    RDG_END(RDG_CLOCK,clock_begin);
    return 0;
}
int redegen_gettimeofday(int32_t result[2],void *timezone)
{
    (void)timezone;
    RDG_BEGIN(clock_begin);
    rdg_time_parts t=read_time(1);
    result[0]=(int32_t)t.sec;
    result[1]=t.usec;
    RDG_END(RDG_CLOCK,clock_begin);
    return 0;
}
int32_t redegen_time(int32_t *result)
{
    int32_t seconds=(int32_t)(realtime()/1000000);
    if(result) *result=seconds;
    return seconds;
}
typedef struct {
    int32_t sec,min,hour,mday,mon,year,wday,yday,isdst,gmtoff;
    const char *zone;
} android_tm;
static void copy_tm(android_tm *out,const struct tm *in,const char *zone)
{
    out->sec=in->tm_sec; out->min=in->tm_min; out->hour=in->tm_hour;
    out->mday=in->tm_mday; out->mon=in->tm_mon; out->year=in->tm_year;
    out->wday=in->tm_wday; out->yday=in->tm_yday; out->isdst=0;
    out->gmtoff=0; out->zone=zone;
}
void *redegen_gmtime_r(const int32_t *t,void *result)
{
    time_t value=*t; struct tm out;
    if (!gmtime_r(&value,&out)) return NULL;
    copy_tm(result,&out,"GMT"); return result;
}
void *redegen_localtime_r(const int32_t *t,void *result)
{
    SceDateTime date;
    SceRtcTick utc,local;
    time_t value=*t;
    struct tm out;
    if (sceRtcSetTime_t(&date,value)>=0 && sceRtcGetTick(&date,&utc)>=0 &&
        sceRtcConvertUtcToLocalTime(&utc,&local)>=0 && sceRtcSetTick(&date,&local)>=0 &&
        sceRtcGetTime_t(&date,&value)>=0 && gmtime_r(&value,&out)) {
        copy_tm(result,&out,"JST"); return result;
    }
    return redegen_gmtime_r(t,result);
}
int32_t redegen_mktime(void *ptr)
{
    android_tm *a=ptr;
    struct tm t={0};
    t.tm_sec=a->sec; t.tm_min=a->min; t.tm_hour=a->hour;
    t.tm_mday=a->mday; t.tm_mon=a->mon; t.tm_year=a->year;
    t.tm_wday=a->wday; t.tm_yday=a->yday; t.tm_isdst=a->isdst;
    time_t result=mktime(&t);
    return (int32_t)result;
}
int redegen_uname(void *result)
{
    const char *names[]={"Linux","localhost","2.6.32","#1 PREEMPT","armv7l"};
    memset(result,0,390);
    for (unsigned i=0;i<5;i++) strcpy((char *)result+i*65,names[i]);
    return 0;
}
int redegen_select(int nfds,void *r,void *w,void *e,const int32_t timeout[2])
{
    (void)nfds; (void)r; (void)w; (void)e;
    RDG_BEGIN(select_begin);
    if (timeout) sceKernelDelayThread((uint32_t)(timeout[0]*1000000u+timeout[1]));
    RDG_END(RDG_SELECT,select_begin);
    return 0;
}
void *redegen_new(size_t size) { return malloc(size?size:1); }
typedef struct executable_allocation {
    struct executable_allocation *next;
    void *base;
    SceUID block;
    size_t size;
} executable_allocation;
static executable_allocation *executable_allocations;
static pthread_mutex_t executable_lock=PTHREAD_MUTEX_INITIALIZER;
void *redegen_find_guest_image(void)
{
    /* Local APK hash is validated at load. This additional signature
       identifies the relocated s3e image, not the Android .so. */
    static const unsigned char signature[]={0x10,0xb5,0xb2,0xf7,0x3e,0xed,0x01,0x28};
    void *result=NULL;
    pthread_mutex_lock(&executable_lock);
    for(executable_allocation *a=executable_allocations;a;a=a->next){
        if(a->size>=0x86000 &&
           !memcmp((const char *)a->base+0x4ef70,signature,sizeof(signature))){
            result=(char *)a->base+0x1000;
            break;
        }
    }
    pthread_mutex_unlock(&executable_lock);
    return result;
}
/* The Airplay scheduler switches SP to some of its valloc allocations.
 * The Vita kernel enforces the owning thread's stack bounds. Reserve
 * the lower part of the game thread's registered stack for these.
 * Reference: 512 KiB arena, 64 KiB guard/padding, allocations <=256 KiB. */
static struct {
    SceUID owner;
    uintptr_t begin,end,cursor,last;
} stack_arena;
int redegen_stack_arena_init(void)
{
    SceKernelThreadInfo info={0};
    info.size=sizeof(info);
    SceUID tid=sceKernelGetThreadId();
    int rc=sceKernelGetThreadInfo(tid,&info);
    uintptr_t bottom=(uintptr_t)info.stack;
    uintptr_t sp=(uintptr_t)&info;
    if(rc<0||info.stackSize<0x190000||sp<=bottom||
       sp-bottom>(size_t)info.stackSize)return -1;
    uintptr_t begin=(bottom+0x10fffu)&~(uintptr_t)4095u;
    uintptr_t end=begin+0x80000;
    if(end+0x100000>sp)return -2;
    rc=kuKernelMemProtect((void *)begin,end-begin,
        KU_KERNEL_PROT_READ|KU_KERNEL_PROT_WRITE|KU_KERNEL_PROT_EXEC);
    if(rc<0)return rc;
    stack_arena.owner=tid;
    stack_arena.begin=stack_arena.cursor=begin;
    stack_arena.end=end;stack_arena.last=0;
    sceClibPrintf("REDEGEN: game stack arena %p-%p, registered stack %p + %x\n",
        (void *)begin,(void *)end,info.stack,(unsigned)info.stackSize);
    return 0;
}
void redegen_stack_arena_shutdown(void)
{
    pthread_mutex_lock(&executable_lock);
    memset(&stack_arena,0,sizeof(stack_arena));
    pthread_mutex_unlock(&executable_lock);
}
void *redegen_valloc(size_t size)
{
    /* Airplay allocates native executable modules using valloc. Use a
     * dedicated page-aligned memblock rather than change the protection
     * of unrelated newlib heap objects. The reference uses an RWX arena. */
    if(!size || size>UINT32_MAX-4095u)return NULL;
    if(size<=0x40000 && stack_arena.owner==sceKernelGetThreadId()){
        size_t bytes=(size+4095u)&~(size_t)4095u;
        if(stack_arena.cursor<=stack_arena.end && bytes<=stack_arena.end-stack_arena.cursor){
            void *p=(void *)stack_arena.cursor;
            stack_arena.last=stack_arena.cursor;
            stack_arena.cursor+=bytes;
            memset(p,0,size);
            sceClibPrintf("REDEGEN: guest stack allocation %p size=%u\n",p,(unsigned)size);
            return p;
        }
        sceClibPrintf("REDEGEN: game stack arena exhausted, valloc(%u)\n",(unsigned)size);
    }
    /* A whole memblock is protected once. Rounding to 64 KiB avoids
     * splitting large MMU pages at the tail of a code allocation. */
    if(size>UINT32_MAX-65535u)return NULL;
    size_t rounded=(size+65535u)&~(size_t)65535u;
    executable_allocation *a=malloc(sizeof(*a));
    if(!a)return NULL;
    a->block=sceKernelAllocMemBlock("airplay_guest_pages",SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,rounded,NULL);
    if(a->block<0){free(a);return NULL;}
    if(sceKernelGetMemBlockBase(a->block,&a->base)<0 ||
       kuKernelMemProtect(a->base,rounded,KU_KERNEL_PROT_READ|KU_KERNEL_PROT_WRITE|KU_KERNEL_PROT_EXEC)<0){
        sceKernelFreeMemBlock(a->block);free(a);return NULL;
    }
    a->size=rounded;
    memset(a->base,0,rounded);
    pthread_mutex_lock(&executable_lock);
    a->next=executable_allocations;executable_allocations=a;
    pthread_mutex_unlock(&executable_lock);
    sceClibPrintf("REDEGEN: guest executable allocation %p size=%u\n",a->base,(unsigned)rounded);
    return a->base;
}
void redegen_free(void *p)
{
    if(!p)return;
    if((uintptr_t)p>=stack_arena.begin&&(uintptr_t)p<stack_arena.end){
        if(stack_arena.owner==sceKernelGetThreadId()&&(uintptr_t)p==stack_arena.last)
            stack_arena.cursor=(uintptr_t)p;
        return;
    }
    pthread_mutex_lock(&executable_lock);
    executable_allocation **link=&executable_allocations;
    while(*link && (*link)->base!=p)link=&(*link)->next;
    executable_allocation *a=*link;
    if(a)*link=a->next;
    pthread_mutex_unlock(&executable_lock);
    if(a){sceKernelFreeMemBlock(a->block);free(a);}else free(p);
}
int redegen_mprotect(void *ptr,size_t len,int prot)
{
    if (prot&4) {
        int owned=(uintptr_t)ptr>=stack_arena.begin&&(uintptr_t)ptr<stack_arena.end&&
            len<=stack_arena.end-(uintptr_t)ptr;
        pthread_mutex_lock(&executable_lock);
        for(executable_allocation *a=executable_allocations;a;a=a->next){
            uintptr_t offset=(uintptr_t)ptr-(uintptr_t)a->base;
            if(offset<a->size && len<=a->size-offset){owned=1;break;}
        }
        pthread_mutex_unlock(&executable_lock);
        /* These blocks already have RWX permissions, as in the
         * reference's heap. Reprotecting partial ranges can split
         * MMU mappings and is unnecessary for this guest. */
        if(owned){
            kuKernelFlushCaches(ptr,len);
            sceClibPrintf("REDEGEN: mprotect(%p,%u,%x) owned RWX\n",ptr,(unsigned)len,prot);
            return 0;
        }
        /* Executable guest memory is needed by the original ARM runtime.
         * Preserve page alignment and flush the CPU's instruction cache. */
        uintptr_t start=(uintptr_t)ptr&~(uintptr_t)4095;
        size_t bytes=((uintptr_t)ptr-start+len+4095)&~(size_t)4095;
        int r=kuKernelMemProtect((void *)start,bytes,KU_KERNEL_PROT_READ|KU_KERNEL_PROT_WRITE|KU_KERNEL_PROT_EXEC);
        sceClibPrintf("REDEGEN: mprotect(%p,%u,%x)=%08x\n",ptr,(unsigned)len,prot,(unsigned)r);
        if (r<0) return -1;
        kuKernelFlushCaches(ptr,len);
    }
    return 0;
}
void redegen_exit(int status)
{
    sceClibPrintf("guest exit(%d)\n",status);
    sceKernelExitProcess(0);
}
int redegen_android_log_write(int priority,const char *tag,const char *message)
{
    sceClibPrintf("[%d %s] %s",priority,tag?tag:"",message?message:"");
    return 0;
}
int redegen_android_log_print(int priority,const char *tag,const char *format,...)
{
    char buf[1024]; va_list ap; va_start(ap,format);
    vsnprintf(buf,sizeof(buf),format,ap); va_end(ap);
    return redegen_android_log_write(priority,tag,buf);
}
static const char *last_error;
static redegen_dynamic_lookup dynamic_lookup;
void redegen_set_dynamic_lookup(redegen_dynamic_lookup lookup) { dynamic_lookup=lookup; }
void *redegen_dlopen(const char *name,int flags)
{
    (void)flags;
    uintptr_t handle=0;
    if (!name) handle=0x1003;
    else if(strstr(name,"libGLESv1_CM")) handle=0x1001;
    else if(strstr(name,"libEGL")) handle=0x1002;
    last_error=handle?NULL:"library not found";
    return (void *)handle;
}
void *redegen_dlsym(void *handle,const char *name)
{
    if(dynamic_lookup) {
        uintptr_t result=dynamic_lookup(name);
        if(result) return (void *)result;
    }
    if ((uintptr_t)handle==0x1003 || (uintptr_t)handle>=0xfffffffeu) {
        size_t count;
        const so_default_dynlib *table=redegen_native_symbols(&count);
        for(size_t i=0;i<count;i++)
            if(!strcmp(name,table[i].symbol)) return (void *)table[i].func;
    }
    sceClibPrintf("dlsym(%p, %s) -> missing\n",handle,name);
    last_error="symbol not found"; return NULL;
}
const char *redegen_dlerror(void)
{
    const char *p=last_error; last_error=NULL; return p;
}
