#include "airplay_input.h"
#include "perf.h"
#include "jni_registry.h"
#include "graphics.h"
#include "game_compat.h"
#include "controller_core.h"
#include "optional_input.h"
#include "airplay_video.h"
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/clib.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <psp2/io/stat.h>

#define THREAD "com/ideaworks3d/airplay/AirplayThread"
static jobject owner;
static void (*motion)(JNIEnv *,jobject,jint,jint,jint,jint);
static void (*accel)(JNIEnv *,jobject,jfloat,jfloat,jfloat);
static jboolean (*key_native)(JNIEnv *,jobject,jint,jint,jint);
static void (*keypad_event)(int,int);
static void (*keypad_lock)(void);
static void (*keypad_unlock)(int);
static const volatile uint32_t *keypad_ready;
static int keypad_mode=-1;
static uint32_t keypad_previous;
static rdg_script script;
static int sensor_requested,ready,shake_frames;
static uint64_t last_poll,last_accel,hud_refresh_at;
static rdg_controller controller;
static redegen_hud_button hud_cache[64];
static size_t hud_count;
static int hud_ready;
typedef struct { int active,id,x,y; } finger;
static finger fingers[4];

/* The reference consumes touch-down during a movie as a skip request. */
static void emit_motion(void *opaque,int id,int action,int x,int y)
{
    if(redegen_video_status()){
        if(action==4)redegen_video_request_skip();
        return;
    }
    if(motion)motion(opaque,owner,id,action,x,y);
}
static void emit_focus(void *opaque,int x,int y,int w,int h)
{
    (void)opaque;
    redegen_graphics_set_focus(x,y,w,h);
}
int redegen_keypad_enabled(void)
{
    if(keypad_mode<0){
        SceIoStat st;
        keypad_mode=sceIoGetstat("ux0:data/redegeneration/keypad",&st)>=0;
    }
    return keypad_mode;
}
static void emit_key(void *opaque,int code,int down)
{
    if(redegen_video_status()){
        if(down)redegen_video_request_skip();
        return;
    }
    if(key_native)key_native(opaque,owner,code,0,down);
}
static void emit_keypad(void *opaque,int code,int down)
{
    (void)opaque;
    if(keypad_ready&&*keypad_ready){
        keypad_lock();keypad_event(code,down);keypad_unlock(0);
        sceClibPrintf("REDEGEN INPUT: keypad %d %s\n",code,down?"down":"up");
    }
}
static void bind_keypad(void)
{
    /* The reference bypasses Android key translation in keypad mode.
       These offsets are relative to libjirobiodg.so, NOT the S3E image. */
    if(!key_native){keypad_mode=0;return;}
    uintptr_t base=(uintptr_t)key_native-0x236a1u;
    if(memcmp((const void *)(base+0x3e9b0),"\xf0\xb5\x47\x46\x80\xb4\x04\x1c",8)||
       memcmp((const void *)(base+0x335ec),"\x70\xb5\x09\x4c\xc4\x26\xa0\x59",8)||
       memcmp((const void *)(base+0x335c8),"\x08\xb5\x07\x4a\xc4\x23\xd3\x58",8)){
        sceClibPrintf("REDEGEN INPUT: keypad signature mismatch; touch controls retained\n");
        keypad_mode=0;return;
    }
    keypad_event=(void *)(base+0x3e9b1);
    keypad_lock=(void *)(base+0x335ed);
    keypad_unlock=(void *)(base+0x335c9);
    keypad_ready=(const volatile uint32_t *)(base+0x717ac);
}
/* Probe-only replay: frames, native action and screen coordinates.
 * The file is optional and is never part of a VPK. */
#ifdef REDEGEN_ENABLE_PROBE_INPUT
typedef struct { unsigned frame; int action,x,y; } probe_event;
static probe_event replay[128];
static unsigned replay_count,replay_index,replay_reload_frame;
static SceCtrlData replay_pad;
static int replay_pad_active;
static unsigned hud_log_frame,hud_hash;
static void probe_hud(void)
{
    unsigned f=redegen_graphics_frames();
    if(f-hud_log_frame<120)return;
    hud_log_frame=f;
    redegen_hud_button buttons[64];
    size_t n=redegen_game_hud(buttons,64);
    unsigned hash=(unsigned)n;
    for(size_t i=0;i<n;i++){
        const redegen_hud_button *b=&buttons[i];
        hash=hash*16777619u^(unsigned)b->kind;hash=hash*16777619u^(unsigned)b->key;
        hash=hash*16777619u^(unsigned)b->x;hash=hash*16777619u^(unsigned)b->y;
        hash=hash*16777619u^(unsigned)b->w;hash=hash*16777619u^(unsigned)b->h;
    }
    if(hash==hud_hash)return;
    hud_hash=hash;
    sceClibPrintf("REDEGEN HUD: frame=%u visible=%u\n",f,(unsigned)n);
    for(size_t i=0;i<n;i++){
        const redegen_hud_button *b=&buttons[i];
        sceClibPrintf("REDEGEN HUD: kind=%d key=%d rect=%d,%d %dx%d\n",b->kind,b->key,b->x,b->y,b->w,b->h);
    }
}
static void load_replay(void)
{
    probe_event staged[128];unsigned count=0;
    FILE *f=fopen("ux0:data/redegeneration/probe_input.txt","r");
    if(!f)return;
    probe_event e;
    while(count<128&&fscanf(f,"%u %d %d %d",&e.frame,&e.action,&e.x,&e.y)==4){
        int valid=(e.action>=4&&e.action<=6&&e.x>=0&&e.x<=959&&e.y>=0&&e.y<=543)||
            (e.action==7&&e.x>=0&&e.x<=255&&e.y>=0&&e.y<=255)||
            (e.action==8&&e.x>=0&&e.x<=65535&&e.y==0);
        if(!valid||
           (count&&e.frame<staged[count-1].frame)){count=0;break;}
        staged[count++]=e;
    }
    fclose(f);
    /* Only accept append-only changes; consumed events must not replay. */
    if(count<replay_count||memcmp(staged,replay,replay_count*sizeof(*replay)))return;
    if(count!=replay_count){
        memcpy(replay,staged,count*sizeof(*replay));replay_count=count;
        sceClibPrintf("REDEGEN PROBE: %u replay touch events\n",replay_count);
    }
}
static void poll_replay(JNIEnv *env)
{
    unsigned frame=redegen_graphics_frames();
    if(!motion)return;
    if(frame-replay_reload_frame>=120){replay_reload_frame=frame;load_replay();}
    if(replay_index<replay_count&&replay[replay_index].frame<=frame){
        probe_event e=replay[replay_index++];
        sceClibPrintf("REDEGEN PROBE: replay frame=%u action=%d x=%d y=%d\n",frame,e.action,e.x,e.y);
        if(e.action==7){replay_pad_active=1;replay_pad.lx=e.x;replay_pad.ly=e.y;}
        else if(e.action==8){replay_pad_active=1;replay_pad.buttons=(uint32_t)e.x;}
        else emit_motion(env,3,e.action,e.x,e.y);
    }
}
#endif
void redegen_input_init(jobject thread)
{
    owner=thread;
    motion=redegen_jni_find_native(THREAD,"onMotionEvent","(IIII)V");
    accel=redegen_jni_find_native(THREAD,"onAccelNative","(FFF)V");
    key_native=redegen_jni_find_native(THREAD,"onKeyEventNative","(III)Z");
    keypad_previous=0;keypad_ready=NULL;
    if(redegen_keypad_enabled())bind_keypad();
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT,SCE_TOUCH_SAMPLING_STATE_START);
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
    memset(fingers,0,sizeof(fingers));
    rdg_controller_init(&controller,sceKernelGetProcessTimeWide());
    rdg_script_init(&script,sceKernelGetProcessTimeWide());
    FILE *autotap=fopen("ux0:data/redegeneration/autotap.txt","r");
    if(autotap){
        unsigned n=rdg_script_load(&script,autotap);fclose(autotap);
        sceClibPrintf("REDEGEN INPUT: %u scripted events\n",n);
    }
    if(redegen_keypad_enabled())sceClibPrintf("REDEGEN INPUT: keypad mode\n");
    hud_count=0;hud_ready=0;hud_refresh_at=0;
    redegen_graphics_set_focus(0,0,0,0);
    last_poll=last_accel=0;shake_frames=sensor_requested=ready=0;
#ifdef REDEGEN_ENABLE_PROBE_INPUT
    replay_count=replay_index=replay_reload_frame=0;load_replay();
    memset(&replay_pad,0,sizeof(replay_pad));replay_pad.lx=replay_pad.ly=replay_pad.rx=replay_pad.ry=128;
    replay_pad_active=0;
#endif
}
void redegen_input_accel(int enabled)
{
    sensor_requested=enabled;
    if(enabled)ready=1;
    else shake_frames=0;
    sceClibPrintf("REDEGEN INPUT: accelerometer %s (reference synthetic input)\n",enabled?"on":"off");
}
void redegen_input_poll(void)
{
    if(!ready||!owner)return;
    uint64_t now=sceKernelGetProcessTimeWide();
    if(now-last_poll<8000)return;
    last_poll=now;
    RDG_BEGIN(input_begin);
    JNIEnv *env=redegen_jni_env();
#ifdef REDEGEN_ENABLE_PROBE_INPUT
    poll_replay(env);probe_hud();
#endif
    SceCtrlData pad={0};
    pad.lx=pad.ly=pad.rx=pad.ry=128;
    if(sceCtrlPeekBufferPositive(0,&pad,1)<=0){
        pad.buttons=0;pad.lx=pad.ly=pad.rx=pad.ry=128;
    }
    {
#ifdef REDEGEN_ENABLE_PROBE_INPUT
        if(replay_pad_active)pad=replay_pad;
#endif
        rdg_pad p={pad.buttons,pad.lx,pad.ly,pad.rx,pad.ry};
        unsigned previous_event=script.next;
        rdg_script_tick(&script,&p,now,emit_motion,emit_key,env);
        static const char *const names[]={"tap","key","btn","stick"};
        for(unsigned i=previous_event;i<script.next;i++){
            const rdg_script_event *event=script.events+i;
            sceClibPrintf("REDEGEN INPUT: scripted %s %d %d at %u ms\n",
                names[event->kind],event->x,event->y,(unsigned)((now-script.epoch)/1000));
        }
        uint32_t changed=p.buttons^controller.previous;
        if((changed&p.buttons&SCE_CTRL_SQUARE)&&sensor_requested&&!keypad_mode)shake_frames=3;
        if(keypad_mode){
            rdg_keypad_tick(&keypad_previous,&p,emit_keypad,env);
            controller.previous=p.buttons;
        }else{
            if(changed||now>=hud_refresh_at){
                RDG_BEGIN(hud_begin);
                hud_count=redegen_game_hud_snapshot(hud_cache,64,&hud_ready);
                hud_refresh_at=now+33000;
                RDG_END(RDG_HUD,hud_begin);
            }
            rdg_draw_prompt drawn[24];
            size_t count=hud_ready?0:redegen_graphics_prompts(drawn,24);
            rdg_controller_tick(&controller,&p,hud_ready,hud_cache,hud_count,drawn,count,now,emit_motion,emit_focus,env);
        }
    }
    /* The reference keypad branch returns before polling physical touch.
       Scripted taps still pass through the normal motion callback above. */
    if(!keypad_mode){
        SceTouchData touch={0};
        if(sceTouchPeek(SCE_TOUCH_PORT_FRONT,&touch,1)<0)touch.reportNum=0;
        unsigned seen=0;
        for(unsigned i=0;i<touch.reportNum&&i<SCE_TOUCH_MAX_REPORT;i++){
            SceTouchReport *t=&touch.report[i];
            int x=t->x/2,y=t->y/2,slot=-1;
            for(int j=0;j<4;j++)if(fingers[j].active&&fingers[j].id==t->id){slot=j;break;}
            if(slot<0)for(int j=0;j<4;j++)if(!fingers[j].active){slot=j;break;}
            if(slot<0)continue;
            finger *f=&fingers[slot];
            if(!f->active)emit_motion(env,slot,4,x,y);
            else if(f->x!=x||f->y!=y)emit_motion(env,slot,6,x,y);
            *f=(finger){1,t->id,x,y};seen|=1u<<slot;
        }
        for(int j=0;j<4;j++)if(fingers[j].active&&!(seen&(1u<<j))){
            emit_motion(env,j,5,fingers[j].x,fingers[j].y);fingers[j].active=0;
        }
    }
    /* 0x81007242: 16 ms interval; Square synthesizes three shake samples. */
    if(sensor_requested&&accel&&now-last_accel>=16000){
        last_accel=now;
        accel(env,owner,0.0f,shake_frames?25.0f:0.0f,9.81f);
        if(shake_frames)shake_frames--;
    }
    RDG_END(RDG_INPUT,input_begin);
}
void redegen_input_shutdown(void)
{
    ready=0;redegen_input_accel(0);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT,SCE_TOUCH_SAMPLING_STATE_STOP);
}
