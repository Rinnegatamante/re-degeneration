#include "airplay_music.h"
#include "android_io.h"
#include <psp2/audioout.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/clib.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DR_MP3_IMPLEMENTATION
#define DR_WAV_IMPLEMENTATION
#include "../third_party/dr_libs/dr_mp3.h"
#include "../third_party/dr_libs/dr_wav.h"

/* Reference status: 0 stopped, 1 playing, 2 paused, 3 failure/ended.
 * Decoding and blocking audio output run outside the game thread. */
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_t worker;
static int created,stop_requested,status,volume=100;
static uint32_t position_ms;
static int channels,rate,repeats_left,kind;
static drmp3 mp3;
static drwav wav;
static int16_t block[256*2];
static unsigned block_count,block_index;
static uint64_t consumed;
static void (*notify)(int);
static int pending_notification=-1;
void redegen_music_set_notify(void (*fn)(int)){notify=fn;}
/* Defer completion to the game thread, rather than calling guest code while
 * the playback worker can be joined by a recursive audio API call. */
void redegen_music_poll(void)
{
    int value=__atomic_exchange_n(&pending_notification,-1,__ATOMIC_ACQ_REL);
    if(value>=0&&notify)notify(value);
}
static void close_decoder(void)
{
    if(kind==1)drmp3_uninit(&mp3);
    if(kind==2)drwav_uninit(&wav);
    kind=0;
}
static int seek_start(void)
{
    if(kind==1)return drmp3_seek_to_pcm_frame(&mp3,0);
    if(kind==2)return drwav_seek_to_pcm_frame(&wav,0);
    return 0;
}
static unsigned decode(void)
{
    return (unsigned)(kind==1?drmp3_read_pcm_frames_s16(&mp3,256,block):
        drwav_read_pcm_frames_s16(&wav,256,block));
}
static int read_frame(int16_t sample[2])
{
    if(block_index>=block_count){
        block_count=decode();block_index=0;
        if(!block_count){
            if(repeats_left==0 || !seek_start())return 0;
            if(repeats_left>0)--repeats_left;
            consumed=0;block_count=decode();
            if(!block_count)return 0;
        }
    }
    sample[0]=block[block_index*channels];
    sample[1]=block[block_index*channels+channels-1];
    ++block_index;++consumed;
    __atomic_store_n(&position_ms,(uint32_t)(consumed*1000/(unsigned)rate),__ATOMIC_RELAXED);
    return 1;
}
static void *music_worker(void *arg)
{
    (void)arg;
    int port=sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM,512,48000,SCE_AUDIO_OUT_MODE_STEREO);
    if(port<0){
        __atomic_store_n(&status,3,__ATOMIC_RELEASE);
        sceClibPrintf("REDEGEN MUSIC: port error %08x\n",port);
        return NULL;
    }
    int16_t previous[2]={0},next[2]={0},out[1024] __attribute__((aligned(64)));
    uint32_t step=(uint32_t)(((uint64_t)rate<<16)/48000),phase=0;
    int more=read_frame(previous)&&read_frame(next);
    while(more&&!__atomic_load_n(&stop_requested,__ATOMIC_ACQUIRE)){
        if(__atomic_load_n(&status,__ATOMIC_ACQUIRE)==2){sceKernelDelayThread(10000);continue;}
        int v=__atomic_load_n(&volume,__ATOMIC_RELAXED);
        memset(out,0,sizeof(out));
        for(unsigned i=0;i<512&&more;i++){
            for(unsigned c=0;c<2;c++){
                int s=previous[c]+((int32_t)(next[c]-previous[c])*(int32_t)(phase>>1)>>15);
                s=s*v/100;out[i*2+c]=(int16_t)(s>32767?32767:s< -32768?-32768:s);
            }
            phase+=step;
            while(phase>=65536&&more){
                phase-=65536;memcpy(previous,next,sizeof(previous));more=read_frame(next);
            }
        }
        if(sceAudioOutOutput(port,out)<0)break;
    }
    sceAudioOutReleasePort(port);
    if(!__atomic_load_n(&stop_requested,__ATOMIC_ACQUIRE)){
        __atomic_store_n(&status,3,__ATOMIC_RELEASE);
        __atomic_store_n(&pending_notification,0,__ATOMIC_RELEASE);
    }
    return NULL;
}
void redegen_music_stop(void)
{
    pthread_mutex_lock(&lock);
    int active=__atomic_load_n(&status,__ATOMIC_ACQUIRE);
    __atomic_store_n(&stop_requested,1,__ATOMIC_RELEASE);
    if(created){pthread_join(worker,NULL);created=0;}
    close_decoder();
    __atomic_store_n(&status,0,__ATOMIC_RELEASE);
    pthread_mutex_unlock(&lock);
    if(active==1||active==2)__atomic_store_n(&pending_notification,1,__ATOMIC_RELEASE);
}
int redegen_music_play(const char *path,int repeats)
{
    redegen_music_stop();
    char tmp[512];
    const char *file=redegen_io_map(path,tmp,sizeof(tmp));
    if(!file)return -1;
    FILE *f=fopen(file,"rb");
    if(!f)return -1;
    char magic[4]={0};size_t n=fread(magic,1,4,f);fclose(f);
    if(n!=4)return -1;
    pthread_mutex_lock(&lock);
    if(!memcmp(magic,"RIFF",4)){
        if(drwav_init_file(&wav,file,NULL)){kind=2;rate=wav.sampleRate;channels=wav.channels;}
    }else if(drmp3_init_file(&mp3,file,NULL)){
        kind=1;rate=mp3.sampleRate;channels=mp3.channels;
    }
    if(!kind || (channels!=1&&channels!=2) || rate<=0){
        close_decoder();__atomic_store_n(&status,3,__ATOMIC_RELEASE);
        pthread_mutex_unlock(&lock);return -2;
    }
    repeats_left=repeats;block_count=block_index=0;consumed=0;
    __atomic_store_n(&position_ms,0,__ATOMIC_RELAXED);
    __atomic_store_n(&stop_requested,0,__ATOMIC_RELEASE);
    __atomic_store_n(&status,1,__ATOMIC_RELEASE);
    pthread_attr_t attr;pthread_attr_init(&attr);pthread_attr_setstacksize(&attr,0x20000);
    int result=pthread_create(&worker,&attr,music_worker,NULL);pthread_attr_destroy(&attr);
    if(result){close_decoder();__atomic_store_n(&status,3,__ATOMIC_RELEASE);}
    else created=1;
    pthread_mutex_unlock(&lock);
    sceClibPrintf("REDEGEN MUSIC: %s (%d Hz, %d channels, repeats=%d), start=%d\n",file,rate,channels,repeats,result);
    return result?-1:0;
}
int redegen_music_pause(void)
{int old=1;return __atomic_compare_exchange_n(&status,&old,2,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)?0:-1;}
int redegen_music_resume(void)
{int old=2;return __atomic_compare_exchange_n(&status,&old,1,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)?0:-1;}
int redegen_music_status(void){return __atomic_load_n(&status,__ATOMIC_ACQUIRE);}
int redegen_music_position(void){return redegen_music_status()==3?0:(int)__atomic_load_n(&position_ms,__ATOMIC_RELAXED);}
void redegen_music_volume(int v){__atomic_store_n(&volume,v<0?0:v>100?100:v,__ATOMIC_RELAXED);}
