#ifndef REDEGEN_GLES_COMPAT_H
#define REDEGEN_GLES_COMPAT_H
#include <stddef.h>
#include <stdint.h>
typedef struct { int16_t x,y; uint8_t icon; } rdg_draw_prompt;
void rdg_guest_color(float rgba[4]);
/* Return the effective GL_COLOR_BUFFER_BIT/GL_DEPTH_BUFFER_BIT mask.
   A partial color mask requires a normal masked color draw instead of
   vitaGL's unmasked optimized clear. */
unsigned rdg_clear_plan(unsigned mask,unsigned rgba_mask,int *partial_color);
/* Packed UI color pair, as stored by the pinned guest's menu widgets. */
int rdg_menu_color_pair(uint32_t *normal,uint32_t *highlight);
/* Reference atlas draw classifier. Caller validates client array bounds. */
size_t rdg_draw_prompts(unsigned mode,const uint16_t *indices,size_t count,
    const void *vertices,size_t vertex_stride,const void *uv,size_t uv_stride,
    rdg_draw_prompt *out,size_t capacity);
#endif
