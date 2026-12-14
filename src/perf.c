#include "perf.h"
#include "s3e_profile.h"
#ifdef RDG_PERF
#include <psp2/kernel/clib.h>
#include <psp2/power.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/cpu.h>
#include <stdio.h>
#include <string.h>
static uint32_t flags,initialized,prev,frames,draws,indices,slow,maximum;
static __thread int game_thread;
static SceUID game_tid;
static int original_affinity,affinity_test;
static uint64_t previous_run;
static unsigned previous_migrations,mem_bytes;
void rdg_perf_thread_enter(void){
    game_thread=1;game_tid=sceKernelGetThreadId();
    original_affinity=sceKernelGetThreadCpuAffinityMask(game_tid);
#ifdef RDG_PERF_AB_EXT
    /* An unconstrained pthread can report zero. Establish a known, explicit
       all-user-core baseline before allowing any affinity A/B. */
    if(original_affinity<=0){
        SceKernelThreadInfo info={0};info.size=sizeof(info);
        if(sceKernelGetThreadInfo(game_tid,&info)>=0)original_affinity=info.currentCpuAffinityMask;
    }
    if(original_affinity<=0)original_affinity=SCE_KERNEL_CPU_MASK_USER_ALL;
    affinity_test=sceKernelChangeThreadCpuAffinityMask(game_tid,original_affinity)>=0;
    sceClibPrintf("RDG PERF: affinity baseline=%x valid=%d\n",original_affinity,affinity_test);
#else
    (void)affinity_test;
#endif
}
void rdg_perf_mem(unsigned n){if(game_thread)mem_bytes+=n;}
static uint32_t total[RDG_PERF_COUNT],counts[RDG_PERF_COUNT],interval_sum,hist[81];
uint32_t rdg_perf_flags(void){return __atomic_load_n(&flags,__ATOMIC_RELAXED);}
void rdg_perf_init(void)
{
    if(initialized)return;
    initialized=1;
#if defined(RDG_S3E_PERF) || defined(RDG_S3E_DIRECT)
    flags=9; /* Fixed HUD and timer settings for the S3E A/B. */
#endif
    FILE *f=fopen("ux0:data/redegeneration/rdg_perf_flags.txt","r");
    if(f){unsigned x=0;if(fscanf(f,"%u",&x)==1)flags=x;fclose(f);}
#ifdef RDG_PERF_AB_EXT
    flags=65;
#elif defined(RDG_PERF_AB)
    flags|=4;
#endif
    sceClibPrintf("RDG PERF: flags=%u arm=%d gpu=%d bus=%d xbar=%d\n",flags,scePowerGetArmClockFrequency(),scePowerGetGpuClockFrequency(),scePowerGetBusClockFrequency(),scePowerGetGpuXbarClockFrequency());
}
void rdg_perf_add(unsigned slot,uint32_t elapsed){if(game_thread){total[slot]+=elapsed;counts[slot]++;}}
void rdg_perf_draw(unsigned n){if(game_thread){draws++;indices+=n;}}
static unsigned percentile(unsigned rank)
{
    unsigned n=0;for(unsigned i=0;i<81;i++){n+=hist[i];if(n>=rank)return i;}return 80;
}
void rdg_perf_frame(void)
{
    if(!game_thread)return;
    uint32_t now=sceKernelGetProcessTimeLow();
    if(prev){uint32_t dt=now-prev;interval_sum+=dt;slow+=dt>17500;maximum=dt>maximum?dt:maximum;unsigned bin=(dt+500)/1000;hist[bin<80?bin:80]++;frames++;}
    prev=now;
    if(frames>=120){
        SceKernelThreadInfo info={0};info.size=sizeof(info);
        uint64_t run=0;unsigned migrations=0;
        if(sceKernelGetThreadInfo(game_tid,&info)>=0){run=info.runClocks-previous_run;previous_run=info.runClocks;migrations=(unsigned)info.changeCpuCount-previous_migrations;previous_migrations=(unsigned)info.changeCpuCount;}
        sceClibPrintf("RDG PERF: ab=%u n=%u us=%u p50ms=%u p95ms=%u max=%u slow=%u draw=%u idx=%u draw_us=%u input_us=%u hud_us=%u overlay_us=%u swap_us=%u clear_us=%u state_us=%u yield_us=%u map_us=%u map_n=%u clock_us=%u clock_n=%u select_us=%u select_n=%u lock_us=%u lock_n=%u sync_us=%u sync_n=%u upload_us=%u upload_n=%u mem_us=%u mem_n=%u mem_bytes=%u run=%llu migrate=%u affinity=%x\n",flags,frames,interval_sum,percentile((frames+1)/2),percentile((frames*95+99)/100),maximum,slow,draws,indices,total[RDG_DRAW],total[RDG_INPUT],total[RDG_HUD],total[RDG_OVERLAY],total[RDG_SWAP],total[RDG_CLEAR],total[RDG_STATE],total[RDG_YIELD],total[RDG_MAPPED],counts[RDG_MAPPED],total[RDG_CLOCK],counts[RDG_CLOCK],total[RDG_SELECT],counts[RDG_SELECT],total[RDG_LOCK],counts[RDG_LOCK],total[RDG_SYNC],counts[RDG_SYNC],total[RDG_UPLOAD],counts[RDG_UPLOAD],total[RDG_MEM],counts[RDG_MEM],mem_bytes,(unsigned long long)run,migrations,info.currentCpuAffinityMask);
#ifdef RDG_PERF_AB_EXT
        static unsigned variant;
        static const unsigned modes[]={65,73,81,97,121};
        unsigned next=modes[++variant%(sizeof(modes)/sizeof(modes[0]))];
        if(!affinity_test)next&=~32;
        if((next^flags)&32){
            int mask=(next&32)?SCE_KERNEL_CPU_MASK_USER_2:original_affinity;
            int rc=mask>0?sceKernelChangeThreadCpuAffinityMask(game_tid,mask):-1;
            if(rc<0){next=(next&~32)|(flags&32);affinity_test=0;sceClibPrintf("RDG PERF: affinity change failed %08x; no valid affinity A/B\n",rc);}
        }
        __atomic_store_n(&flags,next,__ATOMIC_RELAXED);
#else
        if(flags&4)__atomic_store_n(&flags,flags^1,__ATOMIC_RELAXED);
#endif
        rdg_s3e_report();
        mem_bytes=0;
        memset(total,0,sizeof(total));memset(counts,0,sizeof(counts));memset(hist,0,sizeof(hist));frames=draws=indices=slow=maximum=interval_sum=0;
    }
}
#endif
