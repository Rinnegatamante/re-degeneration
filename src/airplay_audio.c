#include "airplay_audio.h"
#include "jni_registry.h"
#include <psp2/audioout.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <pthread.h>
#include <stdint.h>
#include <string.h>

/* Original backend: 512 stereo output frames at 48 kHz, guest blocks
 * of 256 frames, 16.16 phase accumulator and interpolated mono/stereo
 * sample pairs. No generated audio or silence substitution for a
 * missing guest callback. */
enum { INPUT_FRAMES=256, OUTPUT_FRAMES=512 };
static int channels=2,rate=44100,volume=100;
static int running,thread_created;
static pthread_t worker;
static jobject sound_player;
static jshortArray sound_array;
static void (*generate)(JNIEnv *,jobject,jshortArray,jint);
static int16_t output[2][OUTPUT_FRAMES*2] __attribute__((aligned(64)));

int redegen_sound_init(int stereo,int hz)
{
    /* A callback's array length and resampler rate are fixed for the
       lifetime of its worker. Reconfiguration must stop the old worker. */
    if(thread_created && (channels!=(stereo?2:1)||rate!=(hz>0?hz:44100)))
        redegen_sound_stop();
    channels=stereo?2:1;
    rate=hz>0?hz:44100;
    sceClibPrintf("REDEGEN AUDIO: init %d channels, %d Hz\n",channels,rate);
    return rate;
}
void redegen_sound_volume(int v)
{__atomic_store_n(&volume,v<0?0:v>100?100:v,__ATOMIC_RELAXED);}
typedef struct {
    int16_t block[INPUT_FRAMES*2],prev[2],next[2];
    unsigned index;
    uint32_t phase,step;
    uint32_t max_generate_us;
} resampler;
static void next_frame(resampler *r,int16_t sample[2])
{
    if(r->index==INPUT_FRAMES){
        JNIEnv *env=redegen_jni_env();
        uint64_t before=sceKernelGetProcessTimeWide();
        generate(env,sound_player,sound_array,INPUT_FRAMES);
        (*env)->GetShortArrayRegion(env,sound_array,0,INPUT_FRAMES*channels,r->block);
        uint32_t elapsed=(uint32_t)(sceKernelGetProcessTimeWide()-before);
        if(elapsed>r->max_generate_us)r->max_generate_us=elapsed;
        r->index=0;
    }
    sample[0]=r->block[r->index*channels];
    sample[1]=r->block[r->index*channels+channels-1];
    ++r->index;
}
static void *sound_worker(void *arg)
{
    (void)arg;
    /* Reference worker is created with priority 0x40 (0x8101961e).
       Match this even when libpthread supplies a different default. */
    SceUID tid=sceKernelGetThreadId();
    int prio_result=sceKernelChangeThreadPriority(tid,0x40);
    SceKernelThreadInfo info={0};
    info.size=sizeof(info);
    int info_result=sceKernelGetThreadInfo(tid,&info);
    sceClibPrintf("REDEGEN AUDIO: priority change=%08x actual=%x info=%08x\n",
        prio_result,info.currentPriority,info_result);
    int port=sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN,OUTPUT_FRAMES,48000,SCE_AUDIO_OUT_MODE_STEREO);
    if(port<0){
        sceClibPrintf("REDEGEN AUDIO: open failed %08x\n",port);
        __atomic_store_n(&running,0,__ATOMIC_RELEASE);return NULL;
    }
    resampler r={0};
    r.step=(uint32_t)(((uint64_t)rate<<16)/48000);
    r.index=INPUT_FRAMES;
    next_frame(&r,r.prev);
    next_frame(&r,r.next);
    sceClibPrintf("REDEGEN AUDIO: output started\n");
    unsigned slot=0,blocks=0,late=0,empty=0,max_gap=0,max_render=0;
    uint64_t previous_submit=0;
    while(__atomic_load_n(&running,__ATOMIC_ACQUIRE)){
        uint64_t begin=sceKernelGetProcessTimeWide();
        int v=__atomic_load_n(&volume,__ATOMIC_RELAXED);
        for(unsigned i=0;i<OUTPUT_FRAMES;i++){
            for(unsigned c=0;c<2;c++){
                int sample=r.prev[c]+((int32_t)(r.next[c]-r.prev[c])*(int32_t)(r.phase>>1)>>15);
                sample=sample*v/100;
                output[slot][i*2+c]=(int16_t)(sample>32767?32767:sample< -32768?-32768:sample);
            }
            r.phase+=r.step;
            while(r.phase>=65536){
                r.phase-=65536;
                memcpy(r.prev,r.next,sizeof(r.prev));
                next_frame(&r,r.next);
            }
        }
        uint64_t submit=sceKernelGetProcessTimeWide();
        unsigned render=(unsigned)(submit-begin);
        if(render>max_render)max_render=render;
        if(previous_submit){
            unsigned gap=(unsigned)(submit-previous_submit);
            if(gap>max_gap)max_gap=gap;
            if(gap>16000)late++;
            if(sceAudioOutGetRestSample(port)==0)empty++;
        }
        previous_submit=submit;
        int result=sceAudioOutOutput(port,output[slot]);
        slot^=1;
        if(result<0){sceClibPrintf("REDEGEN AUDIO: output failed %08x\n",result);break;}
        if(++blocks==256){
            sceClibPrintf("REDEGEN AUDIO: timing max_gap=%uus late=%u queue_empty=%u mix=%uus generate=%uus\n",
                max_gap,late,empty,max_render,r.max_generate_us);
            blocks=late=empty=max_gap=max_render=r.max_generate_us=0;
        }
    }
    sceAudioOutReleasePort(port);
    __atomic_store_n(&running,0,__ATOMIC_RELEASE);
    return NULL;
}
int redegen_sound_start(void)
{
    if(thread_created && __atomic_load_n(&running,__ATOMIC_ACQUIRE))return 0;
    if(thread_created)redegen_sound_stop();
    JNIEnv *env=redegen_jni_env();
    generate=redegen_jni_find_native("com/ideaworks3d/airplay/SoundPlayer","generateAudio","([SI)V");
    if(!generate)return -1;
    sound_player=redegen_jni_object("com/ideaworks3d/airplay/SoundPlayer");
    sound_array=(*env)->NewShortArray(env,INPUT_FRAMES*channels);
    if(!sound_player || !sound_array)return -1;
    /* Retain independent refs while the caller may pop its local frame. */
    jobject local_player=sound_player;
    jshortArray local_array=sound_array;
    sound_player=(*env)->NewGlobalRef(env,local_player);
    sound_array=(*env)->NewGlobalRef(env,local_array);
    (*env)->DeleteLocalRef(env,local_player);
    (*env)->DeleteLocalRef(env,local_array);
    if(!sound_player||!sound_array){redegen_sound_stop();return -1;}
    __atomic_store_n(&running,1,__ATOMIC_RELEASE);
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr,0x40000);
    int ret=pthread_create(&worker,&attr,sound_worker,NULL);
    pthread_attr_destroy(&attr);
    if(ret){redegen_sound_stop();return ret;}
    thread_created=1;
    return 0;
}
void redegen_sound_stop(void)
{
    __atomic_store_n(&running,0,__ATOMIC_RELEASE);
    if(thread_created){pthread_join(worker,NULL);thread_created=0;}
    JNIEnv *env=redegen_jni_env();
    if(sound_array)(*env)->DeleteGlobalRef(env,sound_array);
    if(sound_player)(*env)->DeleteGlobalRef(env,sound_player);
    sound_array=NULL;sound_player=NULL;
}
