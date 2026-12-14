#ifndef RDG_PERF_H
#define RDG_PERF_H
#include <stdint.h>
enum rdg_perf_slot { RDG_DRAW, RDG_INPUT, RDG_HUD, RDG_OVERLAY, RDG_SWAP, RDG_CLEAR, RDG_STATE, RDG_YIELD, RDG_MAPPED, RDG_CLOCK, RDG_SELECT, RDG_LOCK, RDG_SYNC, RDG_UPLOAD, RDG_MEM, RDG_PERF_COUNT };
#ifdef RDG_PERF
#include <psp2/kernel/processmgr.h>
uint32_t rdg_perf_flags(void);
void rdg_perf_init(void);
void rdg_perf_frame(void);
void rdg_perf_thread_enter(void);
void rdg_perf_add(unsigned slot,uint32_t elapsed);
void rdg_perf_draw(unsigned indices);
void rdg_perf_mem(unsigned bytes);
#define RDG_BEGIN(name) uint32_t name=sceKernelGetProcessTimeLow()
#define RDG_END(slot,name) rdg_perf_add(slot,sceKernelGetProcessTimeLow()-name)
#else
#define rdg_perf_init() ((void)0)
#define rdg_perf_frame() ((void)0)
#define rdg_perf_thread_enter() ((void)0)
#define rdg_perf_draw(n) ((void)0)
#define RDG_BEGIN(name) ((void)0)
#define RDG_END(slot,name) ((void)0)
#endif
#endif
