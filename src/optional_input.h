#ifndef REDEGEN_OPTIONAL_INPUT_H
#define REDEGEN_OPTIONAL_INPUT_H
#include "controller_core.h"
#include <stdio.h>

typedef void (*rdg_key_fn)(void *,int,int);
enum rdg_script_kind { RDG_SCRIPT_TAP, RDG_SCRIPT_KEY, RDG_SCRIPT_BUTTON, RDG_SCRIPT_STICK };
typedef struct {
    uint32_t at,duration;
    int kind,x,y;
} rdg_script_event;
typedef struct {
    uint32_t end;
    int kind,x,y;
} rdg_script_hold;
typedef struct {
    uint64_t epoch;
    unsigned count,next;
    int contact_active;
    rdg_script_hold contact,holds[8];
    rdg_script_event events[256];
} rdg_script;

void rdg_script_init(rdg_script *s,uint64_t epoch);
unsigned rdg_script_load(rdg_script *s,FILE *f);
void rdg_script_tick(rdg_script *s,rdg_pad *pad,uint64_t now,
    rdg_motion_fn motion,rdg_key_fn key,void *opaque);
void rdg_keypad_tick(uint32_t *previous,const rdg_pad *pad,rdg_key_fn key,void *opaque);
/* Pure signature-checked patch; caller performs cache maintenance. */
unsigned rdg_keypad_patch(unsigned char *image);
#endif
