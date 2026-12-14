#ifndef REDEGEN_JNI_REGISTRY_H
#define REDEGEN_JNI_REGISTRY_H
#include <jni.h>
#include <stddef.h>
#include <stdint.h>

JavaVM *redegen_jvm(void);
JNIEnv *redegen_jni_env(void);
size_t redegen_jni_native_count(void);
void *redegen_jni_find_native(const char *class_name,const char *name,const char *signature);
void redegen_jni_dump(void);
void redegen_jni_reset(void);
/* Minimal Java object runtime for Airplay. */
jobject redegen_jni_object(const char *class_name);
jstring redegen_jni_string(const char *text);
const char *redegen_jni_text(jstring string);
size_t redegen_jni_method_count(void);
typedef int (*redegen_java_dispatch)(const char *owner,const char *name,
    const char *signature,jobject receiver,const jvalue *args,size_t count,jvalue *result);
void redegen_jni_set_dispatch(redegen_java_dispatch dispatch);
void redegen_jni_dump_methods(void);

#endif
