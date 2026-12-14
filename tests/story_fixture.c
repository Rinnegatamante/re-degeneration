/* Local, opt-in hardware diagnostics. Not linked in ordinary builds.
 * Set the initial story state once, immediately before the first script query.
 * No replacement story logic, fabricated checkpoint, or victory hook. */
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/clib.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <kubridge.h>
static unsigned char *image_for_fixture;
static unsigned fixture_mission,fixture_sub,fixture_armed;
static void (*original_start)(void *,void *,void *);
static int readable(const void *p,size_t n);
static void fixture_start(void *self,void *level,void *spawn)
{
    original_start(self,level,spawn);
    if(readable(self,0x19)&&((unsigned char *)self)[0x18])fixture_armed=1;
}
static unsigned char *story_state(void)
{
    unsigned char **g=*(unsigned char ***)(image_for_fixture+0x5f114);
    return readable(g,4)&&readable(*g,0x334)?*g:NULL;
}
static int story_get(void *L,unsigned offset)
{
    unsigned char *story=story_state();
    if(!story)return 0;
    if(fixture_armed&&fixture_mission&&story[0x74]==1&&story[0x75]==1){
        story[0x74]=fixture_mission;
        story[0x75]=fixture_sub;
        sceClibPrintf("RDG STORY TEST fixture at first script query %u/%u\n",
            fixture_mission,fixture_sub);
        fixture_mission=0;
    }
    ((void(*)(void *,int))(image_for_fixture+0x1d4cd))(L,(signed char)story[offset]);
    return 1;
}
static int get_mission(void *L){return story_get(L,0x74);}
static int get_sub(void *L){return story_get(L,0x75);}
void rdg_story_test_install(unsigned char *image)
{
    if(image_for_fixture)return;
    FILE *f=fopen("ux0:data/redegeneration/parity_mission.txt","r");
    if(!f)return;
    unsigned m=0,s=0;
    int n=fscanf(f,"%u %u",&m,&s);fclose(f);
    if(n!=2||m<1||m>11||s<1||s>64)return;
    static const unsigned offsets[]={0x7185c,0x5f138,0x5f120};
    static const unsigned char expected[][8]={
        {0x70,0xb5,0x03,0x7e,0x0e,0x1c,0x14,0x1c},
        {0x08,0xb5,0x04,0x4b,0x1b,0x68,0x74,0x33},
        {0x08,0xb5,0x04,0x4b,0x1b,0x68,0x75,0x33}
    };
    for(unsigned i=0;i<3;i++)if(memcmp(image+offsets[i],expected[i],8))return;
    if(memcmp(image+0x1d4cc,"\x83\x68\x03\x22\x19\x60",6))return;
    SceUID block=sceKernelAllocMemBlock("story_fixture",SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,4096,NULL);
    void *tramp=NULL;
    if(block<0)return;
    if(sceKernelGetMemBlockBase(block,&tramp)<0||
       kuKernelMemProtect(tramp,4096,KU_KERNEL_PROT_READ|KU_KERNEL_PROT_WRITE|KU_KERNEL_PROT_EXEC)<0){
        sceKernelFreeMemBlock(block);return;
    }
    memcpy(tramp,image+offsets[0],8);
    uint32_t back[2]={0xf000f8dfu,(uintptr_t)(image+offsets[0]+8)|1u};
    memcpy((unsigned char *)tramp+8,back,8);kuKernelFlushCaches(tramp,16);
    original_start=(void *)((uintptr_t)tramp|1u);
    image_for_fixture=image;fixture_mission=m;fixture_sub=s;
    void *targets[]={fixture_start,get_mission,get_sub};
    for(unsigned i=0;i<3;i++){
        uint32_t jump[2]={0xf000f8dfu,(uintptr_t)targets[i]};
        memcpy(image+offsets[i],jump,8);kuKernelFlushCaches(image+offsets[i],8);
    }
    sceClibPrintf("RDG STORY TEST armed mission fixture %u/%u\n",m,s);
}
static int readable(const void *p,size_t n)
{
    SceKernelMemBlockInfo i={0};i.size=sizeof(i);
    return p&&sceKernelGetMemBlockInfoByRange((void *)p,n,&i)>=0&&
        (i.access&SCE_KERNEL_MEMORY_ACCESS_R);
}
