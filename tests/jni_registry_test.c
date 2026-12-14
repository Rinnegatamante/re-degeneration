#include "jni_registry.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    redegen_jni_reset();
    JNIEnv *env=redegen_jni_env();
    JavaVM *vm=redegen_jvm();
    JNIEnv *other=NULL;
    assert((*vm)->GetEnv(vm,(void **)&other,JNI_VERSION_1_2)==JNI_OK);
    assert(other==env);
    assert((*env)->PushLocalFrame(env,10)==JNI_OK);
    jstring s=(*env)->NewStringUTF(env,"retained");
    jstring global=(*env)->NewGlobalRef(env,s);
    assert((*env)->PushLocalFrame(env,2)==JNI_OK);
    jstring child=(*env)->NewStringUTF(env,"child");
    child=(*env)->PopLocalFrame(env,child);
    assert(strcmp(redegen_jni_text(child),"child")==0);
    (*env)->DeleteLocalRef(env,child);
    (*env)->PopLocalFrame(env,NULL);
    assert(strcmp(redegen_jni_text(global),"retained")==0);
    (*env)->DeleteGlobalRef(env,global);
    jobject obj=redegen_jni_object("test/Owner");
    jclass owner=(*env)->GetObjectClass(env,obj);
    jfieldID id=(*env)->GetFieldID(env,owner,"text","Ljava/lang/String;");
    assert((*env)->PushLocalFrame(env,1)==JNI_OK);
    s=(*env)->NewStringUTF(env,"field");
    (*env)->SetObjectField(env,obj,id,s);
    (*env)->PopLocalFrame(env,NULL);
    s=(*env)->GetObjectField(env,obj,id);
    assert(strcmp(redegen_jni_text(s),"field")==0);
    (*env)->DeleteLocalRef(env,s);
    (*env)->DeleteLocalRef(env,obj);
    assert((*env)->PushLocalFrame(env,1)==JNI_OK);
    jshortArray arr=(*env)->NewShortArray(env,4);
    const jshort input[]={-32768,0,123,32767};
    jshort output[4]={0};
    (*env)->SetShortArrayRegion(env,arr,0,4,input);
    (*env)->GetShortArrayRegion(env,arr,0,4,output);
    assert(memcmp(input,output,sizeof(input))==0);
    (*env)->PopLocalFrame(env,NULL);
    puts("JNI registry local frames, global refs, fields, arrays: passed");
    return 0;
}
