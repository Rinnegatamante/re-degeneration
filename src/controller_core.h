#ifndef REDEGEN_CONTROLLER_CORE_H
#define REDEGEN_CONTROLLER_CORE_H
#include "game_compat.h"
#include "gles_compat.h"

/* Numeric button values follow the pinned Vita controller ABI. */
typedef struct {
    uint32_t buttons;
    uint8_t lx,ly,rx,ry;
} rdg_pad;
typedef void (*rdg_motion_fn)(void *,int,int,int,int);
typedef void (*rdg_focus_fn)(void *,int,int,int,int);
typedef struct {
    int state,x,y;
    uint64_t due;
} rdg_tap;
typedef struct {
    int active,x,y;
    unsigned aux;
} rdg_contact;
typedef struct {
    uint32_t previous;
    uint64_t last_us;
    rdg_tap taps[8];
    rdg_contact fallback[3];
    int aim,fire,fire_x,fire_y,aim_exit;
    uint64_t aim_started,aim_due;
    int focus_active,focus_x,focus_y,focus_direction;
    uint32_t focus_hash;
    uint64_t focus_repeat,focus_changed;
    int stick_active,stick_x,stick_y,gesture,down_held;
    float stick_fx,stick_fy;
    uint64_t last_down;
} rdg_controller;
void rdg_controller_init(rdg_controller *s,uint64_t now);
float rdg_stick_direction(int x,int y,float *dx,float *dy);
void rdg_controller_tick(rdg_controller *s,const rdg_pad *pad,
    int hud_ready,const redegen_hud_button *hud,size_t count,
    const rdg_draw_prompt *drawn,size_t drawn_count,uint64_t now,
    rdg_motion_fn emit,rdg_focus_fn focus,void *opaque);
#endif
