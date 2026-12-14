#include "airplay_video.h"
#include "android_io.h"
#include "apk_reader.h"
#include "graphics.h"
#ifdef REDEGEN_NATIVE_VIDEO
#include "video_software.h"
#endif
#include <psp2/avplayer.h>
#include <psp2/io/fcntl.h>
#include <psp2/audioout.h>
#include <psp2/sysmodule.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/clib.h>
#include <pthread.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Decoder memory is never directly sampled by a GPU command. Video frames
 * are copied into presentation textures owned by the graphics backend. */
static SceAvPlayerHandle player;
static int status,stop_worker,worker_created,remaining,skip_requested;
static pthread_t worker;
static void (*notify)(int);
static char source_path[512];
static int source_owned;
#ifdef REDEGEN_NATIVE_VIDEO
static int software_active;
#endif
static uint64_t started,last_present;
static unsigned decoded;
static int rect[4];

static void *generic_alloc(void *arg,uint32_t alignment,uint32_t bytes)
{(void)arg;return memalign(alignment<16?16:alignment,bytes);}
static void generic_free(void *arg,void *ptr){(void)arg;free(ptr);}
static void *frame_alloc(void *arg,uint32_t alignment,uint32_t bytes)
{
    (void)arg;(void)alignment;
    if(!bytes||bytes>0x4000000)return NULL;
    SceUID id=sceKernelAllocMemBlock("rdg_video",SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW,
        (bytes+0xfffff)&~0xfffff,NULL);
    if(id<0){sceClibPrintf("REDEGEN VIDEO: phycont allocation %u failed %08x\n",bytes,id);return NULL;}
    void *base=NULL;
    if(sceKernelGetMemBlockBase(id,&base)<0){sceKernelFreeMemBlock(id);return NULL;}
    sceClibPrintf("REDEGEN VIDEO: phycont allocation %u at %p\n",bytes,base);
    return base;
}
static void frame_free(void *arg,void *ptr)
{
    (void)arg;
    if(ptr){SceUID id=sceKernelFindMemBlockByAddr(ptr,0);if(id>=0)sceKernelFreeMemBlock(id);}
}
static void close_source(void)
{
    if(source_owned)sceIoRemove(source_path);
    source_owned=0;source_path[0]=0;
}
static int open_source(const char *path)
{
    if(!path)return -1;
    const char *name=strrchr(path,'/');name=name?name+1:path;
    if(strcmp(name,"intro.mp4")){
        char tmp[512];const char *mapped=redegen_io_map(path,tmp,sizeof(tmp));
        if(!mapped||strlen(mapped)>=sizeof(source_path))return -1;
        strcpy(source_path,mapped);return 0;
    }
    /* Optional user-generated AVC file. The original MPEG-4 ASP stream
       was not decoded by AVPlayer even with the complete APK member. */
    const char *converted="ux0:data/redegeneration/intro-rdg-avc.mp4";
    int probe=sceIoOpen(converted,SCE_O_RDONLY,0);
    if(probe>=0){sceIoClose(probe);strcpy(source_path,converted);
        sceClibPrintf("REDEGEN VIDEO: using locally converted AVC movie\n");return 0;}
    /* The guest's extracted intro was truncated on hardware. Always use
       the complete member of the user's validated APK instead. */
    redegen_apk *apk=NULL;unsigned char *data=NULL;size_t size=0;
    if(redegen_apk_open(&apk,redegen_io_apk_path()))return -1;
    int rc=redegen_apk_read(apk,"assets/intro.mp4",16*1024*1024,&data,&size);
    redegen_apk_close(apk);
    if(rc)return -1;
    int fd=-1;
    for(unsigned i=0;i<16;i++){
        snprintf(source_path,sizeof(source_path),"ux0:data/redegeneration/intro-rdg-%08x-%u.mp4",(unsigned)sceKernelGetProcessTimeWide(),i);
        fd=sceIoOpen(source_path,SCE_O_WRONLY|SCE_O_CREAT|SCE_O_EXCL,0666);
        if(fd>=0)break;
    }
    if(fd<0){free(data);source_path[0]=0;return -1;}
    source_owned=1;
    size_t off=0;
    while(off<size){int n=sceIoWrite(fd,data+off,size-off);if(n<=0)break;off+=(size_t)n;}
    int closed=sceIoClose(fd);free(data);
    if(off!=size||closed<0){close_source();return -1;}
    sceClibPrintf("REDEGEN VIDEO: full APK movie %u bytes\n",(unsigned)size);
    return 0;
}
static void *audio_worker(void *arg)
{
    (void)arg;
    int port=-1,rate=0,channels=0,frames=0;
    while(!__atomic_load_n(&stop_worker,__ATOMIC_ACQUIRE)){
        SceAvPlayerFrameInfo frame={0};
        if(!sceAvPlayerGetAudioData(player,&frame)){sceKernelDelayThread(2000);continue;}
        SceAvPlayerAudio *a=&frame.details.audio;
        if(!frame.pData||!a->sampleRate||(a->channelCount!=1&&a->channelCount!=2))continue;
        int n=a->size/(2*a->channelCount);
        if(n<64||n>65472||(n&63))continue;
        if(port<0||rate!=(int)a->sampleRate||channels!=a->channelCount||frames!=n){
            if(port>=0)sceAudioOutReleasePort(port);
            rate=(int)a->sampleRate;channels=a->channelCount;frames=n;
            port=sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM,frames,rate,channels==2?SCE_AUDIO_OUT_MODE_STEREO:SCE_AUDIO_OUT_MODE_MONO);
            sceClibPrintf("REDEGEN VIDEO: audio port=%08x %d Hz %d channels %d frames\n",port,rate,channels,frames);
            if(port<0)break;
        }
        if(sceAudioOutOutput(port,frame.pData)<0)break;
    }
    if(port>=0)sceAudioOutReleasePort(port);
    return NULL;
}
static void close_player(void)
{
#ifdef REDEGEN_NATIVE_VIDEO
    if(software_active){redegen_swvideo_close();software_active=0;}
#endif
    __atomic_store_n(&stop_worker,1,__ATOMIC_RELEASE);
    if(worker_created){pthread_join(worker,NULL);worker_created=0;}
    if(player){sceAvPlayerStop(player);sceAvPlayerClose(player);player=0;}
    status=0;redegen_graphics_video_reset();
}
static int start_player(void)
{
#ifdef REDEGEN_NATIVE_VIDEO
    if(source_owned){
        if(redegen_swvideo_open(source_path)<0)return -1;
        software_active=1;status=1;started=sceKernelGetProcessTimeWide();last_present=0;decoded=0;
        return 0;
    }
#endif
    int module=sceSysmoduleLoadModule(SCE_SYSMODULE_AVPLAYER);
    if(module<0){sceClibPrintf("REDEGEN VIDEO: module error %08x\n",module);return -1;}
    SceAvPlayerInitData init={0};
    init.memoryReplacement.allocate=generic_alloc;init.memoryReplacement.deallocate=generic_free;
    init.memoryReplacement.allocateTexture=frame_alloc;init.memoryReplacement.deallocateTexture=frame_free;
    init.basePriority=0xa0;init.numOutputVideoFrameBuffers=4;init.autoStart=1;
    player=sceAvPlayerInit(&init);
    /* On Vita this handle is pointer-valued (typically 0x82xxxxxx),
       despite the signed typedef in the public header. The reference
       rejects zero and the 0x806a AVPlayer error family. */
    if(!player||((uint32_t)player&0xffff0000u)==0x806a0000u){
        sceClibPrintf("REDEGEN VIDEO: init error %08x\n",player);player=0;return -1;
    }
    int rc=sceAvPlayerAddSource(player,source_path);
    if(rc<0){sceClibPrintf("REDEGEN VIDEO: source error %08x\n",rc);close_player();return -1;}
    status=1;started=sceKernelGetProcessTimeWide();last_present=0;decoded=0;
    __atomic_store_n(&stop_worker,0,__ATOMIC_RELEASE);
    if(!pthread_create(&worker,NULL,audio_worker,NULL))worker_created=1;
    else sceClibPrintf("REDEGEN VIDEO: failed to create audio thread\n");
    return 0;
}
void redegen_video_set_notify(void (*fn)(int)){notify=fn;}
void redegen_video_stop(void){skip_requested=0;close_player();close_source();}
void redegen_video_request_skip(void){if(status)skip_requested=1;}
int redegen_video_play(const char *path,int repeats,int x,int y,int w,int h)
{
    redegen_video_stop();
    sceClibPrintf("REDEGEN VIDEO: play %s repeats=%d rect=%d,%d %dx%d\n",path?path:"(null)",repeats,x,y,w,h);
    if(open_source(path))return -1;
    rect[0]=x;rect[1]=y;rect[2]=w;rect[3]=h;
    remaining=repeats>1?repeats:1;
    if(start_player()){close_source();return -1;}
    return 0;
}
int redegen_video_status(void){return status;}
int redegen_video_position(void){
#ifdef REDEGEN_NATIVE_VIDEO
    if(software_active)return redegen_swvideo_position();
#endif
    return player?(int)sceAvPlayerCurrentTime(player):0;
}
int redegen_video_pause(void){if(status!=1)return -1;
#ifdef REDEGEN_NATIVE_VIDEO
    if(software_active){redegen_swvideo_pause(1);status=2;return 0;}
#endif
    int rc=sceAvPlayerPause(player);if(!rc)status=2;return rc;
}
int redegen_video_resume(void){if(status!=2)return -1;
#ifdef REDEGEN_NATIVE_VIDEO
    if(software_active){redegen_swvideo_pause(0);status=1;return 0;}
#endif
    int rc=sceAvPlayerResume(player);if(!rc)status=1;return rc;
}
void redegen_video_draw(void)
{
    if(!status)return;
    if(skip_requested){
        redegen_video_stop();
        sceClibPrintf("REDEGEN VIDEO: skipped by input\n");
        if(notify)notify(0);
        return;
    }
    uint64_t now=sceKernelGetProcessTimeWide();
#ifdef REDEGEN_NATIVE_VIDEO
    if(software_active){
        int rc=redegen_swvideo_present();
        if(rc<=0){
            close_player();
            if(rc==0&&--remaining>0&&!start_player())return;
            close_source();if(notify)notify(rc==0?0:1);return;
        }
        redegen_graphics_video_draw(rect[0],rect[1],rect[2],rect[3]);last_present=now;return;
    }
#endif
    if(status==1){
        SceAvPlayerFrameInfo frame={0};
        if(sceAvPlayerGetVideoData(player,&frame)&&frame.pData){
            if(!decoded)sceClibPrintf("REDEGEN VIDEO: first decoded frame %ux%u\n",frame.details.video.width,frame.details.video.height);
            ++decoded;
#ifdef REDEGEN_ENABLE_PROBE_INPUT
            if(decoded%15==1)sceClibPrintf("REDEGEN VIDEO: decoded=%u pts=%llu swap=%u\n",decoded,
                (unsigned long long)frame.timeStamp,redegen_graphics_frames());
#endif
            redegen_graphics_video_upload(frame.pData,frame.details.video.width,frame.details.video.height);
        }else if(!sceAvPlayerIsActive(player)&&now-started>(decoded?500000:10000000)){
            sceClibPrintf("REDEGEN VIDEO: complete frames=%u\n",decoded);
            close_player();
            if(--remaining>0&&!start_player())return;
            close_source();if(notify)notify(decoded?0:1);return;
        }
    }
    redegen_graphics_video_draw(rect[0],rect[1],rect[2],rect[3]);
    last_present=now;
}
void redegen_video_yield(void)
{
    if(status&&(skip_requested||(status==1&&sceKernelGetProcessTimeWide()-last_present>33000))){
        redegen_graphics_swap();
    }
}
