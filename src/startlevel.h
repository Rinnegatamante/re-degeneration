#ifndef REDEGEN_STARTLEVEL_H
#define REDEGEN_STARTLEVEL_H
#include <stdint.h>
#include <stdio.h>

/* Original development marker, read once after the pinned S3E is relocated. */
int rdg_startlevel_read(FILE *f,char level[32],char spawn[48]);
int rdg_startlevel_patch(unsigned char *image,uint32_t base,uint32_t level,
    uint32_t spawn,uint32_t spawn_key);
#endif
