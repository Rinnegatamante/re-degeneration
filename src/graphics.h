#ifndef REDEGEN_GRAPHICS_H
#define REDEGEN_GRAPHICS_H
#include <stdint.h>
#include "gles_compat.h"
void redegen_graphics_init(void);
uintptr_t redegen_graphics_lookup(const char *name);
void redegen_graphics_swap(void);
void redegen_graphics_pixels(const uint32_t *pixels,int width,int height);
unsigned redegen_graphics_frames(void);
void redegen_graphics_video_upload(const uint8_t *pixels,unsigned width,unsigned height);
void redegen_graphics_video_draw(int x,int y,int width,int height);
void redegen_graphics_video_reset(void);
void redegen_graphics_set_focus(int x,int y,int width,int height);
size_t redegen_graphics_prompts(rdg_draw_prompt *out,size_t capacity);
#endif
