#ifndef REDEGEN_GAME_COMPAT_H
#define REDEGEN_GAME_COMPAT_H
#include <stddef.h>
#include <stdint.h>
typedef struct {
    uintptr_t identity;
    int x,y,w,h,kind,key;
} redegen_hud_button;
/* Live visible control rectangles, from the pinned game's UI manager. */
size_t redegen_game_hud(redegen_hud_button *out,size_t capacity);
size_t redegen_game_hud_snapshot(redegen_hud_button *out,size_t capacity,int *ready);
/* True when the guest HUD manager is valid, including an empty frame. */
int redegen_game_hud_ready(void);
void redegen_game_refresh_menu_colors(void);
void redegen_disable_stereo(void);
void redegen_game_apply_compat(void);
/* -1 before the game owns a valid options object; otherwise 0..4. */
int redegen_game_prompt_language(void);
#endif
