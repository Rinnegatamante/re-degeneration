#include "startlevel.h"
#include <string.h>

int rdg_startlevel_read(FILE *f,char level[32],char spawn[48])
{
    level[0]=spawn[0]=0;
    if(!f)return 0;
    int n=fscanf(f,"%31s %47s",level,spawn);
    return n>0?n:0;
}

int rdg_startlevel_patch(unsigned char *image,uint32_t base,uint32_t level,
    uint32_t spawn,uint32_t spawn_key)
{
    static const unsigned char expected[]={
        0x70,0xb5,0x03,0x7e,0x0e,0x1c,0x14,0x1c,0x00,0x2b,0x17,0xd0
    };
    static const unsigned offsets[]={0x718ac,0x718b8,0x718c0};
    static const unsigned targets[]={0x157a94,0x157aab,0x157ab5};
    static const char *const names[]={"vip","leonSpawn","StoryModeStartSpawn"};
    if(!image||!level||memcmp(image+0x7185c,expected,sizeof(expected)))return 0;
    for(unsigned i=0;i<3;i++){
        uint32_t old;
        memcpy(&old,image+offsets[i],sizeof(old));
        if(old!=base+targets[i]||
           memcmp(image+targets[i],names[i],strlen(names[i])+1))return 0;
    }
    if(spawn&&!spawn_key)return 0;
    memcpy(image+offsets[0],&level,sizeof(level));
    if(spawn){
        memcpy(image+offsets[1],&spawn,sizeof(spawn));
        memcpy(image+offsets[2],&spawn_key,sizeof(spawn_key));
    }
    return spawn?3:1;
}
