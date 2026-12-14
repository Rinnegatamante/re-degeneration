#include "game_compat.h"
#include "perf.h"
#include "s3e_profile.h"
#include "range_cache.h"
#include "gles_compat.h"
#include "android_runtime.h"
#include "airplay_input.h"
#include "optional_input.h"
#include "startlevel.h"
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/clib.h>
#include <stdint.h>
#include <string.h>
#include <kubridge.h>

static void apply_startlevel(unsigned char *image)
{
    static int attempted;
    static char level[32],spawn[48];
    static const char spawn_key[]="VitaTestStartSpawn";
    if(attempted)return;
    attempted=1;
    FILE *f=fopen("ux0:data/redegeneration/startlevel.txt","r");
    if(!f)return;
    int n=rdg_startlevel_read(f,level,spawn);
    fclose(f);
    if(!n)return;
    int patched=rdg_startlevel_patch(image,(uintptr_t)image,(uintptr_t)level,
        n==2?(uintptr_t)spawn:0,n==2?(uintptr_t)spawn_key:0);
    if(patched){
        kuKernelFlushCaches(image+0x718ac,0x18);
        sceClibPrintf("REDEGEN: NEW GAME starts in %s at %s (startlevel.txt)\n",
            level,n==2?spawn:"leonSpawn");
    }else{
        sceClibPrintf("REDEGEN: startlevel signature mismatch; NEW GAME unchanged\n");
    }
}

void redegen_game_apply_compat(void)
{
    unsigned char *image=redegen_find_guest_image();
    if(!image)return;
    rdg_s3e_install(image);
    /* The pinned game's defaults write Japanese to the second language
       field while the first is already English. Preserve the existing
       register value for both fields before loading the next constant.
       Do not alter language choices in existing saves. */
    static const unsigned char expected[]={0x17,0x4a,0x17,0x20,0xa1,0x54,0x01,0x32,0x04,0x21,0xa5,0x54};
    static const unsigned char replacement[]={0xa1,0x54,0x04,0x21};
    unsigned char *p=image+0x84ca8;
    if(!memcmp(p,expected,sizeof(expected))){
        memcpy(p+8,replacement,sizeof(replacement));
        kuKernelFlushCaches(p+8,sizeof(replacement));
        sceClibPrintf("REDEGEN: default language compatibility applied\n");
    }
    apply_startlevel(image);
#ifdef RDG_STORY_TEST
    {
        extern void rdg_story_test_install(unsigned char *);
        rdg_story_test_install(image);
    }
#endif
    if(redegen_keypad_enabled()){
        unsigned count=rdg_keypad_patch(image);
        if(count){
            kuKernelFlushCaches(image+0x8b37e,2);
            kuKernelFlushCaches(image+0x548be,2);
            kuKernelFlushCaches(image+0x548a6,2);
            sceClibPrintf("REDEGEN: keypad HUD fix applied (%u/3 sites)\n",count);
        }
    }
}

/* The mobile game supports a stereoscopic display mode. Vita's
 * display is monoscopic. The reference clears three mode fields in
 * the pinned 1.00.03 image on stereoStart. Only touch mapped objects
 * reached through the verified image's pointer table. */
static int mapped_checked(rdg_range_cache *cache,uintptr_t p,size_t n,unsigned access)
{
    if(!p||!n||n>UINT32_MAX-p)return 0;
    if(cache&&rdg_range_lookup(cache,p,n,access))return 1;
    SceKernelMemBlockInfo info={0};
    info.size=sizeof(info);
    RDG_BEGIN(map_begin);
    int rc=sceKernelGetMemBlockInfoByRange((void *)p,n,&info);
    RDG_END(RDG_MAPPED,map_begin);
    if(rc<0)return 0;
    if(cache)rdg_range_remember(cache,(rdg_mem_range){(uintptr_t)info.mappedBase,info.mappedSize,info.access},p,n,access);
    return (info.access&access)==access;
}
static int mapped(uintptr_t p,size_t n,unsigned access){return mapped_checked(NULL,p,n,access);}
static uintptr_t read_cached(rdg_range_cache *cache,uintptr_t p)
{
    uintptr_t result=0;
    if(mapped_checked(cache,p,sizeof(result),SCE_KERNEL_MEMORY_ACCESS_R))memcpy(&result,(void *)p,sizeof(result));
    return result;
}
static uintptr_t read_pointer(uintptr_t p)
{
    uintptr_t result=0;
    if(mapped(p,sizeof(result),SCE_KERNEL_MEMORY_ACCESS_R))
        memcpy(&result,(void *)p,sizeof(result));
    return result;
}
static uintptr_t hud_global(uintptr_t image)
{
    return image?read_pointer(image+0x2b198):0;
}
int redegen_game_hud_ready(void)
{
    uintptr_t image=(uintptr_t)redegen_find_guest_image();
    uintptr_t global=hud_global(image),manager=read_pointer(global);
    return manager&&!(manager&3)&&mapped(manager,12,SCE_KERNEL_MEMORY_ACCESS_R);
}
void redegen_game_refresh_menu_colors(void)
{
    uintptr_t image=(uintptr_t)redegen_find_guest_image();
    uintptr_t global=hud_global(image);
    if(!global||global>UINT32_MAX-0x480)return;
    /* Reference 0x810088e8..0x810089e8 follows the UI hierarchy and
       changes only the two known packed colors of the expected objects.
       Derive the secondary global from the relocated HUD global. */
    uintptr_t root=read_pointer(global+0x480);
    if((root&3)||!mapped(root,16,SCE_KERNEL_MEMORY_ACCESS_R))return;
    uintptr_t children=read_pointer(root+8);
    uint32_t count=0;memcpy(&count,(void *)(root+12),4);
    if(count<=5||!mapped(children,24,SCE_KERNEL_MEMORY_ACCESS_R))return;
    uintptr_t branch=read_pointer(children+20);
    if((branch&3)||!mapped(branch,32,SCE_KERNEL_MEMORY_ACCESS_R))return;
    uintptr_t group=read_pointer(branch+0x1c);
    if((group&3)||!mapped(group,0xa8,SCE_KERNEL_MEMORY_ACCESS_R)||
       read_pointer(group)!=image+0x14e998)return;
    uintptr_t items=read_pointer(group+0xa0);
    memcpy(&count,(void *)(group+0xa4),4);
    if(!count||count>32||(items&3)||!mapped(items,count*4,SCE_KERNEL_MEMORY_ACCESS_R))return;
    for(unsigned i=0;i<count;i++){
        uintptr_t item=read_pointer(items+i*4);
        if((item&3)||!mapped(item,0x60,SCE_KERNEL_MEMORY_ACCESS_R|SCE_KERNEL_MEMORY_ACCESS_W)||
           read_pointer(item)!=image+0x14c980)continue;
        uint32_t normal=0,highlight=0;
        memcpy(&normal,(void *)(item+0x58),4);
        memcpy(&highlight,(void *)(item+0x5c),4);
        if(rdg_menu_color_pair(&normal,&highlight)){
            memcpy((void *)(item+0x58),&normal,4);
            memcpy((void *)(item+0x5c),&highlight,4);
        }
    }
}
int redegen_game_prompt_language(void)
{
    uintptr_t image=(uintptr_t)redegen_find_guest_image();
    if(!image)return -1;
    uintptr_t global=read_pointer(image+0x4dfc0);
    uintptr_t options=read_pointer(global);
    if(!options||options>UINT32_MAX-0x216||!mapped(options+0x216,1,SCE_KERNEL_MEMORY_ACCESS_R))return -1;
    /* The reference's options-to-prompt language conversion, 0x81007566. */
    static const uint8_t languages[]={0,1,4,3,2,0};
    unsigned lang=*(const uint8_t *)(options+0x216);
    return lang<sizeof(languages)?languages[lang]:0;
}
size_t redegen_game_hud_snapshot(redegen_hud_button *out,size_t capacity,int *ready)
{
    if(ready)*ready=0;
    uintptr_t image=(uintptr_t)redegen_find_guest_image();
    rdg_range_cache ranges={0};
    rdg_range_cache *cache=NULL;
#if defined(RDG_PERF)
    if(rdg_perf_flags()&1)cache=&ranges;
#elif defined(RDG_FAST_HUD)
    cache=&ranges;
#else
    (void)ranges;
#endif
    if(!image||!out||!capacity)return 0;
    /* Reference 0x810088a2 and 0x8100882e follow the relocated
       global slot and then dereference its manager pointer. */
    uintptr_t global=read_cached(cache,image+0x2b198);
    uintptr_t manager=read_cached(cache,global);
    if(!mapped_checked(cache,manager,12,SCE_KERNEL_MEMORY_ACCESS_R))return 0;
    if(ready)*ready=!(manager&3);
    uintptr_t items=0;memcpy(&items,(void *)(manager+4),4);
    uint32_t count=0;memcpy(&count,(void *)(manager+8),4);
    if(!count||count>500||!mapped_checked(cache,items,count*4,SCE_KERNEL_MEMORY_ACCESS_R))return 0;
    size_t n=0;
    for(unsigned i=0;i<count&&n<capacity;i++){
        uintptr_t obj=0;memcpy(&obj,(void *)(items+i*4),4);
        if(!mapped_checked(cache,obj,0xd0,SCE_KERNEL_MEMORY_ACCESS_R))continue;
        const unsigned char *p=(const unsigned char *)obj;
        uintptr_t vtable=0;memcpy(&vtable,p,4);
        if(vtable!=image+0x142f68||!p[0x75])continue;
        int16_t rect[4];memcpy(rect,p+0x60,sizeof(rect));
        if(rect[2]<=0||rect[3]<=0||rect[0]+rect[2]<=0||rect[1]+rect[3]<=0||rect[0]>=960||rect[1]>=544)continue;
        uintptr_t callbacks=0,keys=0;uint32_t callback_count=0,key_count=0;
        memcpy(&callbacks,p+0x88,4);memcpy(&callback_count,p+0x8c,4);
        memcpy(&keys,p+0xa8,4);memcpy(&key_count,p+0xac,4);
        uintptr_t fn=0;
        if(callback_count&&callback_count<=63)fn=read_cached(cache,callbacks);
        int kind=0;
        switch(fn-image){
        case 0x8b09d:kind=1;break; /* Player action */
        case 0x8b0ed:kind=2;break; /* GUI action */
        case 0x8b035:kind=3;break; /* Selection */
        case 0x8b069:kind=4;break; /* Menu focus */
        default:break;
        }
        int keycode=-1;
        if(key_count&&key_count<=63&&mapped_checked(cache,keys,4,SCE_KERNEL_MEMORY_ACCESS_R))memcpy(&keycode,(void *)keys,4);
        if(keycode< -128||keycode>127)keycode=-1;
        out[n++]=(redegen_hud_button){obj,rect[0],rect[1],rect[2],rect[3],kind,keycode};
    }
    return n;
}
size_t redegen_game_hud(redegen_hud_button *out,size_t capacity)
{return redegen_game_hud_snapshot(out,capacity,NULL);}
void redegen_disable_stereo(void)
{
    uintptr_t image=(uintptr_t)redegen_find_guest_image();
    if(!image){
        sceClibPrintf("REDEGEN: stereoStart, s3e image not identified\n");
        return;
    }
    static const size_t field[]={0x21c,0x14,0x19d};
    unsigned cleared=0;
    for(unsigned i=0;i<3;i++){
        uintptr_t global=read_pointer(image+0x4dfc0+4*i);
        uintptr_t object=read_pointer(global);
        if(object && object<=UINT32_MAX-field[i] &&
           mapped(object+field[i],1,SCE_KERNEL_MEMORY_ACCESS_R|SCE_KERNEL_MEMORY_ACCESS_W)){
            *(unsigned char *)(object+field[i])=0;
            ++cleared;
        }
    }
    sceClibPrintf("REDEGEN: mono display selected, %u/3 stereo flags cleared\n",cleared);
}
