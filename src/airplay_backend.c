#include "airplay_backend.h"
#include "perf.h"
#include "jni_registry.h"
#include "graphics.h"
#include "android_runtime.h"
#include "airplay_audio.h"
#include "airplay_music.h"
#include "airplay_video.h"
#include "game_compat.h"
#include "airplay_input.h"
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/clib.h>
#include <psp2/power.h>
#include <stdio.h>
#include <string.h>
#include <pthread.h>

#define THREAD "com/ideaworks3d/airplay/AirplayThread"
#define VIEW "com/ideaworks3d/airplay/AirplayView"
static jobject thread_obj,view_obj;
static jintArray pixels;
static char clipboard[256];
static int gl_mode;
static void music_notify(int stopped)
{
    void (*fn)(JNIEnv *,jobject,jboolean)=redegen_jni_find_native(THREAD,"audioStoppedNotify","(Z)V");
    if(fn)fn(redegen_jni_env(),thread_obj,stopped!=0);
}
static void video_notify(int stopped)
{
    void (*fn)(JNIEnv *,jobject,jboolean)=redegen_jni_find_native(VIEW,"videoStoppedNotify","(Z)V");
    if(fn)fn(redegen_jni_env(),view_obj,stopped!=0);
}

static int one_of(const char *name,const char *const *names,size_t count)
{
    for(size_t i=0;i<count;i++)if(!strcmp(name,names[i]))return 1;
    return 0;
}
static int dispatch(const char *owner,const char *name,const char *signature,
                    jobject receiver,const jvalue *args,size_t count,jvalue *result)
{
    (void)signature;(void)receiver;(void)count;
    JNIEnv *env=redegen_jni_env();
#define IS(s) (!strcmp(name,s))
    if(!strcmp(owner,THREAD)){
        /* These aliases share the same constant-return handler in the
           reference. Audio/video and other unimplemented services are NOT
           covered by these lists. */
        static const char *const zero[]={"onDoneResume","fixOrientation","touchSetWait",
            "launchBrowser","contactsGetNumEntries","contactsGetField","contactsSetField",
            "contactsDelete","contactsUpdate","locationStart","locationStop","recordStart",
            "compassStart","compassStop","smsStart","smsStop","createWebView"};
        static const char *const minus_one[]={"contactsGetNumRecords","contactsCreate","contactsGetUID"};
        if(one_of(name,zero,sizeof(zero)/sizeof(*zero)))return 0;
        if(one_of(name,minus_one,sizeof(minus_one)/sizeof(*minus_one))){result->i=-1;return 0;}
        if(IS("deviceYield")){redegen_input_poll();redegen_music_poll();redegen_video_yield();RDG_BEGIN(yield_begin);sceKernelDelayThread(args[0].i>0?(unsigned)args[0].i*1000:100);RDG_END(RDG_YIELD,yield_begin);return 0;}
        if(IS("accelStart")||IS("accelStop")){redegen_input_accel(IS("accelStart"));return 0;}
        if(IS("soundInit")){result->i=redegen_sound_init(args[0].z,args[1].i);return 0;}
        if(IS("soundStart"))return redegen_sound_start();
        if(IS("soundStop")){redegen_sound_stop();return 0;}
        if(IS("soundSetVolume")){redegen_sound_volume(args[0].i);return 0;}
        if(IS("audioPlay")){result->i=redegen_music_play(redegen_jni_text(args[0].l),args[1].i);return 0;}
        if(IS("audioStop")){redegen_music_stop();return 0;}
        if(IS("audioPause")){result->i=redegen_music_pause();return 0;}
        if(IS("audioResume")){result->i=redegen_music_resume();return 0;}
        if(IS("audioGetPosition")){result->i=redegen_music_position();return 0;}
        if(IS("audioGetStatus")){result->i=redegen_music_status();return 0;}
        if(IS("audioIsPlaying")){result->z=redegen_music_status()==1;return 0;}
        if(IS("audioSetVolume")){redegen_music_volume(args[0].i);return 0;}
        if(IS("hasMultitouch")||IS("recordStop")){result->i=1;return 0;}
        if(IS("getBatteryLevel")){result->i=scePowerGetBatteryLifePercent();return 0;}
        if(IS("chargerIsConnected")){result->z=scePowerIsPowerOnline()!=0;return 0;}
        if(IS("getCardRoot"))result->l=redegen_jni_string("/sdcard");
        else if(IS("getDeviceId"))result->l=redegen_jni_string("000000000000000");
        else if(IS("getDeviceModel"))result->l=redegen_jni_string("PS Vita");
        else if(IS("getDeviceIMSI")||IS("getDeviceNumber"))result->l=redegen_jni_string("");
        else if(IS("clipboardGet"))result->l=redegen_jni_string(clipboard);
        else if(IS("clipboardSet")){
            const char *s=redegen_jni_text(args[0].l);
            snprintf(clipboard,sizeof(clipboard),"%s",s?s:"");
        }
        else if(IS("glInit")||IS("glReInit")){
            redegen_graphics_init();
            gl_mode=1;
            jclass c=(*env)->GetObjectClass(env,view_obj);
            jfieldID f=(*env)->GetFieldID(env,c,"m_GL","Ljavax/microedition/khronos/opengles/GL;");
            (*env)->SetObjectField(env,view_obj,f,redegen_jni_object("javax/microedition/khronos/opengles/GL"));
        }
        else if(IS("glTerm")){gl_mode=0;sceClibPrintf("REDEGEN: glTerm\n");}
        else return -1;
        return 0;
    }
    if(!strcmp(owner,VIEW)){
        if(IS("showError")){
            const char *title=redegen_jni_text(args[0].l),*message=redegen_jni_text(args[1].l);
            sceClibPrintf("REDEGEN ERROR: %s / %s (type %d)\n",title?title:"",message?message:"",args[2].i);
            result->i=0;return 0;
        }
        if(IS("getInputString")){
            /* Reference reports an empty answer through the native callback. */
            void (*set_input)(JNIEnv *,jobject,jstring)=redegen_jni_find_native(VIEW,"setInputText","(Ljava/lang/String;)V");
            if(!set_input)return -1;
            jstring answer=redegen_jni_string("");set_input(env,view_obj,answer);
            (*env)->DeleteLocalRef(env,answer);return 0;
        }
        if(IS("stereoStart")){redegen_disable_stereo();return 0;}
        if(IS("stereoStop"))return 0;
        if(IS("vibrateStart")||IS("vibrateStop")||IS("hasKeyboard"))return 0;
        if(IS("videoPlay")){result->i=redegen_video_play(redegen_jni_text(args[0].l),args[1].i,args[2].i,args[3].i,args[4].i,args[5].i);return 0;}
        if(IS("videoStop")){redegen_video_stop();return 0;}
        if(IS("videoGetStatus")){result->i=redegen_video_status();return 0;}
        if(IS("videoGetPosition")){result->i=redegen_video_position();return 0;}
        if(IS("videoPause")){result->i=redegen_video_pause();return 0;}
        if(IS("videoResume")){result->i=redegen_video_resume();return 0;}
        if(IS("getLocale")){result->l=redegen_jni_string("ja_JP");return 0;}
        if(IS("backlightOn")){sceKernelPowerTick(0);return 0;}
        if(IS("glSwapBuffers")){redegen_input_poll();redegen_music_poll();redegen_graphics_swap();return 0;}
        if(IS("doDraw")){
            if(!gl_mode){
                jint *data=(*env)->GetIntArrayElements(env,pixels,NULL);
                if(!data)return -1;
                redegen_graphics_pixels((const uint32_t *)data,960,544);
                (*env)->ReleaseIntArrayElements(env,pixels,data,JNI_ABORT);
            }
            return 0;
        }
    }
#undef IS
    return -1;
}
static void *run_thread(void *arg)
{
    rdg_perf_thread_enter();
    (void)arg;
    JNIEnv *env=redegen_jni_env();
    void (*set_view)(JNIEnv *,jobject,jobject)=redegen_jni_find_native(THREAD,"setViewNative",NULL);
    void (*run)(JNIEnv *,jobject,jstring,jstring)=redegen_jni_find_native(THREAD,"runNative",NULL);
    if(!set_view||!run)return (void *)1;
    int arena_result=redegen_stack_arena_init();
    if(arena_result){
        sceClibPrintf("REDEGEN: game stack arena init failed %08x\n",arena_result);
        return (void *)2;
    }
    set_view(env,thread_obj,view_obj);
    jstring files=redegen_jni_string("/data/data/jp.co.capcom.android.jirobiodg/files");
    jstring apk=redegen_jni_string("/data/app/jp.co.capcom.android.jirobiodg.apk");
    sceClibPrintf("REDEGEN: entering runNative\n");
    run(env,thread_obj,files,apk);
    redegen_video_stop();
    redegen_sound_stop();
    redegen_music_stop();
    redegen_input_shutdown();
    redegen_stack_arena_shutdown();
    sceClibPrintf("REDEGEN: runNative returned, frames=%u\n",redegen_graphics_frames());
    return NULL;
}
int redegen_airplay_run(jobject thread,jobject view)
{
    JNIEnv *env=redegen_jni_env();
    thread_obj=thread;view_obj=view;
    redegen_input_init(thread);
    redegen_music_set_notify(music_notify);
    redegen_video_set_notify(video_notify);
    redegen_jni_set_dispatch(dispatch);
    redegen_set_dynamic_lookup(redegen_graphics_lookup);
    /* Reference initializes vitaGL before runNative, including its initial
       GL resource tables and context. Do not let the guest's early dlsym
       initialization use an uninitialized backend. */
    redegen_graphics_init();
    void (*suspend)(JNIEnv *,jobject)=redegen_jni_find_native(THREAD,"suspendAppThreads",NULL);
    void (*resume)(JNIEnv *,jobject)=redegen_jni_find_native(THREAD,"resumeAppThreads",NULL);
    void (*set_pixels)(JNIEnv *,jobject,jint,jint,jintArray)=redegen_jni_find_native(VIEW,"setPixelsNative",NULL);
    if(!suspend||!resume||!set_pixels)return -1;
    pixels=(*env)->NewIntArray(env,960*544);
    if(!pixels)return -1;
    suspend(env,thread_obj);
    set_pixels(env,view_obj,960,544,pixels);
    resume(env,thread_obj);
    sceClibPrintf("REDEGEN: surfaceChanged 960x544\n");
    pthread_attr_t attr;
    pthread_t tid;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr,0x200000);
    int r=pthread_create(&tid,&attr,run_thread,NULL);
    pthread_attr_destroy(&attr);
    if(r)return r;
    void *ret=NULL;
    r=pthread_join(tid,&ret);
    return r?r:(int)(uintptr_t)ret;
}
