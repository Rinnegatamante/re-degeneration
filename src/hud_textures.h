#ifndef REDEGEN_HUD_TEXTURES_H
#define REDEGEN_HUD_TEXTURES_H
#include <stddef.h>
#include <stdint.h>
enum { RDG_HUD_WIDTH=512, RDG_HUD_HEIGHT=256, RDG_HUD_BYTES=512*256*4 };
enum rdg_hud_texture { RDG_HUD_OTHER, RDG_HUD_ATLAS, RDG_HUD_CLEAR, RDG_HUD_GLOW };
uint32_t redegen_texture_hash(const void *pixels,size_t bytes);
enum rdg_hud_texture redegen_texture_kind(int w,int h,int channels,uint32_t hash);
void redegen_hud_atlas(uint8_t *out,const uint8_t *original,int language);
void redegen_hud_glow(uint8_t *out,int width,int height);
void redegen_prepare_progress(unsigned done,unsigned total,int lang);
#endif
