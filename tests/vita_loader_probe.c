/* Development probe: register JNI, initialize Airplay and enter the guest.
 * Unimplemented services stop the probe instead of simulating success. */
#include "apk_locator.h"
#include "apk_reader.h"
#include "data_prepare.h"
#include "guest_loader.h"
#include "native_symbols.h"
#include "android_io.h"
#include "android_runtime.h"
#include "jni_registry.h"
#include "airplay_backend.h"
#include "airplay_video.h"
#include "graphics.h"
#include <psp2/kernel/threadmgr.h>

#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/apputil.h>
#include <errno.h>
#include <stdio.h>
#include <zip.h>

static so_module module;

int main(void)
{
    char path[512];
    sceClibPrintf("REDEGEN PROBE: begin (Airplay boot)\n");
    /* Reference boot at 0x810007a4 initializes AppUtil before querying
       the system language for native prompt textures. */
    SceAppUtilInitParam app_init={0};
    SceAppUtilBootParam app_boot={0};
    int app_rc=sceAppUtilInit(&app_init,&app_boot);
    if(app_rc<0)sceClibPrintf("REDEGEN PROBE: AppUtil init=%08x\n",(unsigned)app_rc);
    if (!redegen_locate_apk_vita(path, sizeof(path))) {
        sceClibPrintf("REDEGEN PROBE: no matching APK\n");
        const char *test_path = "ux0:data/redegeneration/game.apk";
        int fd = sceIoOpen(test_path, SCE_O_RDONLY, 0);
        sceClibPrintf("REDEGEN PROBE: direct sceIoOpen=%08x\n", (unsigned)fd);
        if (fd >= 0) sceIoClose(fd);
        FILE *file = fopen(test_path, "rb");
        sceClibPrintf("REDEGEN PROBE: fopen=%p errno=%d\n", file, errno);
        if (file) fclose(file);
        SceUID dir = sceIoDopen("ux0:data/redegeneration/");
        sceClibPrintf("REDEGEN PROBE: dopen=%08x\n", (unsigned)dir);
        if (dir >= 0) {
            SceIoDirent ent;
            int r;
            while ((r = sceIoDread(dir, &ent)) > 0)
                sceClibPrintf("REDEGEN PROBE: entry=%s\n", ent.d_name);
            sceClibPrintf("REDEGEN PROBE: dread=%08x\n", (unsigned)r);
            sceIoDclose(dir);
        }
        int zip_error = 0;
        zip_t *zip = zip_open(test_path, ZIP_RDONLY, &zip_error);
        sceClibPrintf("REDEGEN PROBE: zip_open=%p error=%d\n", zip, zip_error);
        if (zip) {
            sceClibPrintf("REDEGEN PROBE: zip entry=%lld\n",
                (long long)zip_name_locate(zip, "assets/biohazard.s3e", 0));
            zip_discard(zip);
        }
        return 1;
    }
    sceClibPrintf("REDEGEN PROBE: APK %s\n", path);
    redegen_clock_init();
    if (redegen_io_init(path) != 0) {
        sceClibPrintf("REDEGEN PROBE: IO initialization failed\n");
        return 2;
    }
    redegen_apk *apk = NULL;
    int result = redegen_apk_open(&apk, path);
    if (result != 0) {
        sceClibPrintf("REDEGEN PROBE: open failed %d\n", result);
        return 2;
    }
    result = redegen_apk_check_game_data(apk);
#ifdef REDEGEN_ENABLE_VIDEO_PROBE
    if(result==0){
        redegen_apk_close(apk);
        redegen_graphics_init();
        #ifdef REDEGEN_ENABLE_AVC_PROBE
        result=redegen_video_play("ux0:data/redegeneration/intro-rdg-avc.mp4",1,0,0,960,544);
#else
        result=redegen_video_play("intro.mp4",1,0,0,960,544);
#endif
        sceClibPrintf("REDEGEN VIDEO PROBE: play result=%d\n",result);
        uint64_t deadline=sceKernelGetProcessTimeWide()+40000000;
        while(redegen_video_status()&&sceKernelGetProcessTimeWide()<deadline){
            redegen_graphics_swap();sceKernelDelayThread(10000);
        }
        redegen_video_stop();sceKernelExitProcess(0);return 0;
    }
#endif
    if(result==0)redegen_prepare_data(apk);
#ifdef RDG_EXTRACT_TEST
    redegen_apk_close(apk);sceKernelExitProcess(0);return 0;
#endif
    if (result == 0) {
        /* Conventional so_util base, not yet proven identical to the port. */
        result = redegen_guest_load(&module, apk, 0x98000000u);
    }
    redegen_apk_close(apk);
    if (result != 0) {
        sceClibPrintf("REDEGEN PROBE: validation/load failed %d\n", result);
        return 3;
    }
    sceClibPrintf("REDEGEN PROBE: mapped text=%08x relocations=%u/%u JNI_OnLoad=%08x\n",
        (unsigned)module.text_base, module.num_reldyn, module.num_relplt,
        (unsigned)so_symbol(&module, "JNI_OnLoad"));
    size_t count = 0, missing = 0;
    const so_default_dynlib *table = redegen_native_symbols(&count);
    result = redegen_guest_bind(&module, table, count, &missing);
    sceClibPrintf("REDEGEN PROBE: native candidates=%u missing relocations=%u status=%d\n",
        (unsigned)count, (unsigned)missing, result);
    if (result != 0) return 4;
    if (redegen_guest_patch_platform(&module) != 0) return 8;
    jint (*on_load)(JavaVM *,void *)=(void *)so_symbol(&module,"JNI_OnLoad");
    if (!on_load) return 5;
    redegen_jni_reset();
    sceClibPrintf("REDEGEN PROBE: calling JNI_OnLoad\n");
    jint jni_version=on_load(redegen_jvm(),NULL);
    sceClibPrintf("\nREDEGEN PROBE: JNI_OnLoad version=%08x registered=%u\n",
        (unsigned)jni_version,(unsigned)redegen_jni_native_count());
    redegen_jni_dump();
    const char *thread_class="com/ideaworks3d/airplay/AirplayThread";
    void *run=redegen_jni_find_native(thread_class,"runNative",NULL);
    void (*init)(JNIEnv *,jobject)=(void *)redegen_jni_find_native(thread_class,"initNative","()V");
    void (*set_view)(JNIEnv *,jobject,jobject)=(void *)redegen_jni_find_native(thread_class,"setViewNative",
        "(Lcom/ideaworks3d/airplay/AirplayView;)V");
    if(jni_version!=JNI_VERSION_1_2 || redegen_jni_native_count()!=24 ||
       !run || !init || !set_view) return 6;
    jobject thread=redegen_jni_object(thread_class);
    jobject view=redegen_jni_object("com/ideaworks3d/airplay/AirplayView");
    if(!thread || !view) return 7;
    sceClibPrintf("REDEGEN PROBE: calling initNative\n");
    init(redegen_jni_env(),thread);
    sceClibPrintf("REDEGEN PROBE: initNative returned; calling setViewNative\n");
    set_view(redegen_jni_env(),thread,view);
    sceClibPrintf("REDEGEN PROBE: setViewNative returned; methods=%u\n",(unsigned)redegen_jni_method_count());
    redegen_jni_dump_methods();
    sceClibPrintf("REDEGEN PROBE: runNative=%p; entering Airplay boot\n",run);
    result=redegen_airplay_run(thread,view);
    sceClibPrintf("REDEGEN PROBE: Airplay returned %d\n",result);
    sceKernelExitProcess(0);
    return 0;
}
