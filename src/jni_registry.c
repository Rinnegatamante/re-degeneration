#include "jni_registry.h"
#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>

/* Classes and registrations are interned in stable storage. The boot
 * probe implements the inspected JNI surface; unresolved entries are
 * tracked as compatibility gaps, not silently reported as supported. */
enum { CLASS_KIND=1, OBJECT_KIND, STRING_KIND, ARRAY_KIND };
typedef struct {
    uint32_t kind;
    char name[128];
} java_class;
typedef struct {
    java_class *owner;
    const char *name;
    const char *signature;
    void *function;
} java_native;

static java_class classes[64];
static java_native natives[256];
static size_t class_count,native_count;
typedef struct {
    uint32_t kind;
    java_class *type;
    unsigned refs;
    size_t length;
    size_t element_size;
    void *data;
    struct { void *field; jvalue value; unsigned owns_object; } fields[16];
} java_object;
typedef struct {
    java_class *owner;
    char name[64], signature[128];
} java_member;
static java_member methods[256], fields[128];
static size_t method_count,field_count;
static redegen_java_dispatch java_dispatch;
/* JNI local frames are per thread. Keep frame-owned object references
 * separate from global references and the interned class/member tables. */
typedef struct local_ref { struct local_ref *next; java_object *obj; } local_ref;
typedef struct local_frame { struct local_frame *prev; local_ref *refs; } local_frame;
static __thread local_frame *local_top;
static java_object *object(jobject ref);
static void release_object(java_object *o)
{
    if(o && __atomic_sub_fetch(&o->refs,1,__ATOMIC_ACQ_REL)==0){
        for(unsigned i=0;i<16;i++)
            if(o->fields[i].owns_object)release_object(object(o->fields[i].value.l));
        free(o->data);free(o);
    }
}
static int track_local(java_object *o)
{
    if(!local_top || !o)return 0;
    local_ref *r=malloc(sizeof(*r));
    if(!r)return -1;
    r->obj=o;r->next=local_top->refs;local_top->refs=r;
    return 0;
}
static jint push_local_frame(JNIEnv *env,jint capacity)
{
    (void)env;if(capacity<0)return JNI_ERR;
    local_frame *f=calloc(1,sizeof(*f));
    if(!f)return JNI_ERR;
    f->prev=local_top;local_top=f;
    return JNI_OK;
}
static jobject pop_local_frame(JNIEnv *env,jobject result)
{
    (void)env;
    if(!local_top)return result;
    local_frame *f=local_top;
    local_top=f->prev;
    java_object *keep=NULL;
    if(result && *(uint32_t *)result!=CLASS_KIND) {
        keep=(java_object *)result;
        __atomic_add_fetch(&keep->refs,1,__ATOMIC_RELAXED);
    }
    for(local_ref *r=f->refs;r;){
        local_ref *next=r->next;release_object(r->obj);free(r);r=next;
    }
    free(f);
    if(keep && track_local(keep)<0){release_object(keep);return NULL;}
    return result;
}
static jint ensure_local_capacity(JNIEnv *env,jint capacity)
{(void)env;return capacity<0?JNI_ERR:JNI_OK;}

static jclass find_class(JNIEnv *env,const char *name)
{
    (void)env;
    if (!name || strlen(name)>=sizeof(classes[0].name)) return NULL;
    for(size_t i=0;i<class_count;i++)
        if(!strcmp(classes[i].name,name)) return (jclass)&classes[i];
    if(class_count==sizeof(classes)/sizeof(classes[0])) return NULL;
    java_class *c=&classes[class_count++];
    c->kind=CLASS_KIND;
    strcpy(c->name,name);
    return (jclass)c;
}

static java_object *object(jobject ref)
{
    if(!ref) return NULL;
    java_object *o=(java_object *)ref;
    return o->kind==OBJECT_KIND || o->kind==STRING_KIND || o->kind==ARRAY_KIND ? o:NULL;
}
static java_object *make_object(java_class *type,uint32_t kind,size_t length,size_t elem)
{
    if(!type || (elem && length>SIZE_MAX/elem)) return NULL;
    java_object *o=calloc(1,sizeof(*o));
    if(!o)return NULL;
    o->kind=kind; o->type=type; o->refs=1; o->length=length; o->element_size=elem;
    if(length && elem) {
        o->data=calloc(length,elem);
        if(!o->data) { free(o);return NULL; }
    }
    if(track_local(o)<0){release_object(o);return NULL;}
    return o;
}
static jobject new_global_ref(JNIEnv *env,jobject ref)
{
    (void)env;
    java_object *o=object(ref);
    if(o)__atomic_add_fetch(&o->refs,1,__ATOMIC_RELAXED);
    return ref;
}
static void delete_global_ref(JNIEnv *env,jobject ref)
{
    (void)env;
    release_object(object(ref));
}
static void delete_ref(JNIEnv *env,jobject ref)
{
    (void)env;
    java_object *o=object(ref);
    if(!o)return;
    for(local_frame *f=local_top;f;f=f->prev)
        for(local_ref **r=&f->refs;*r;r=&(*r)->next)
            if((*r)->obj==o){local_ref *old=*r;*r=old->next;free(old);release_object(o);return;}
    release_object(o);
}
static jobject new_local_ref(JNIEnv *env,jobject ref)
{
    (void)env;
    java_object *o=object(ref);
    if(o){
        __atomic_add_fetch(&o->refs,1,__ATOMIC_RELAXED);
        if(track_local(o)<0){release_object(o);return NULL;}
    }
    return ref;
}
static jboolean is_same_object(JNIEnv *env,jobject a,jobject b)
{ (void)env;return a==b; }
static jclass get_object_class(JNIEnv *env,jobject ref)
{
    if(!ref)return NULL;
    if(*(uint32_t *)ref==CLASS_KIND) return find_class(env,"java/lang/Class");
    java_object *o=object(ref);
    return o?(jclass)o->type:NULL;
}
static jobject alloc_object(JNIEnv *env,jclass type)
{ (void)env;return (jobject)make_object((java_class *)type,OBJECT_KIND,0,0); }
jobject redegen_jni_object(const char *name)
{ return alloc_object(NULL,find_class(NULL,name)); }

static java_member *member(java_member *table,size_t *count,size_t limit,jclass owner,const char *name,const char *signature)
{
    if(!owner || !name || !signature || strlen(name)>=sizeof(table[0].name) ||
       strlen(signature)>=sizeof(table[0].signature))return NULL;
    for(size_t i=0;i<*count;i++)
        if(table[i].owner==(java_class *)owner && !strcmp(table[i].name,name) &&
           !strcmp(table[i].signature,signature))return &table[i];
    if(*count==limit)return NULL;
    java_member *m=&table[(*count)++];
    m->owner=(java_class *)owner;strcpy(m->name,name);strcpy(m->signature,signature);
    return m;
}
static jmethodID get_method_id(JNIEnv *env,jclass owner,const char *name,const char *sig)
{ (void)env;return (jmethodID)member(methods,&method_count,256,owner,name,sig); }
static jfieldID get_field_id(JNIEnv *env,jclass owner,const char *name,const char *sig)
{ (void)env;return (jfieldID)member(fields,&field_count,128,owner,name,sig); }
static jvalue *object_field(jobject ref,jfieldID id,int create)
{
    java_object *o=object(ref);
    if(!o || !id)return NULL;
    for(size_t i=0;i<16;i++) {
        if(o->fields[i].field==id)return &o->fields[i].value;
        if(create && !o->fields[i].field) {
            o->fields[i].field=id;return &o->fields[i].value;
        }
    }
    return NULL;
}
static jobject get_object_field(JNIEnv *env,jobject ref,jfieldID id)
{ jvalue *v=object_field(ref,id,0);return v?new_local_ref(env,v->l):NULL; }
static void set_object_field(JNIEnv *env,jobject ref,jfieldID id,jobject val)
{
    (void)env;
    java_object *o=object(ref);
    jvalue *v=object_field(ref,id,1);
    if(!o || !v)return;
    java_object *next=object(val);
    if(next)__atomic_add_fetch(&next->refs,1,__ATOMIC_RELAXED);
    for(unsigned i=0;i<16;i++)if(&o->fields[i].value==v){
        if(o->fields[i].owns_object)release_object(object(v->l));
        o->fields[i].owns_object=next!=NULL;break;
    }
    v->l=val;
}
static jint get_int_field(JNIEnv *env,jobject ref,jfieldID id)
{ (void)env;jvalue *v=object_field(ref,id,0);return v?v->i:0; }
static void set_int_field(JNIEnv *env,jobject ref,jfieldID id,jint val)
{ (void)env;jvalue *v=object_field(ref,id,1);if(v)v->i=val; }
static jint get_static_int_field(JNIEnv *env,jclass c,jfieldID id)
{
    (void)env;(void)c;
    java_member *m=(java_member *)id;
    if(m && !strcmp(m->owner->name,"android/os/Build$VERSION") && !strcmp(m->name,"SDK_INT"))return 8;
    sceClibPrintf("Unknown static int field %s\n",m?m->name:"(null)");
    return 0;
}
static jobject get_static_object_field(JNIEnv *env,jclass c,jfieldID id)
{
    (void)env;(void)c;
    java_member *m=(java_member *)id;
    sceClibPrintf("Unknown static object field %s\n",m?m->name:"(null)");
    return NULL;
}
static jstring new_string_utf(JNIEnv *env,const char *text)
{
    if(!text)return NULL;
    size_t n=strlen(text);
    java_object *o=make_object((java_class *)find_class(env,"java/lang/String"),STRING_KIND,n+1,1);
    if(!o)return NULL;
    memcpy(o->data,text,n+1);o->length=n;
    return (jstring)o;
}
jstring redegen_jni_string(const char *text) { return new_string_utf(NULL,text); }
const char *redegen_jni_text(jstring str)
{ java_object *o=object((jobject)str);return o&&o->kind==STRING_KIND?o->data:NULL; }
static const char *get_string_utf_chars(JNIEnv *env,jstring str,jboolean *copy)
{ (void)env;if(copy)*copy=JNI_FALSE;return redegen_jni_text(str); }
static void release_string_utf_chars(JNIEnv *env,jstring str,const char *text)
{ (void)env;(void)str;(void)text; }
static jsize get_string_utf_length(JNIEnv *env,jstring str)
{ (void)env;const char *s=redegen_jni_text(str);return s?(jsize)strlen(s):0; }
static jsize get_array_length(JNIEnv *env,jarray arr)
{ (void)env;java_object *o=object((jobject)arr);return o&&o->kind==ARRAY_KIND?(jsize)o->length:0; }
#define ARRAY_FUNCS(T,jt,desc) \
static jt##Array new_##T##_array(JNIEnv *env,jsize n) { \
    if(n<0){return NULL;}return (jt##Array)make_object((java_class *)find_class(env,desc),ARRAY_KIND,(size_t)n,sizeof(jt)); } \
static jt *get_##T##_elements(JNIEnv *env,jt##Array arr,jboolean *copy) { \
    (void)env;if(copy)*copy=JNI_FALSE;java_object *o=object((jobject)arr);return o?(jt *)o->data:NULL; } \
static void release_##T##_elements(JNIEnv *env,jt##Array arr,jt *ptr,jint mode) { (void)env;(void)arr;(void)ptr;(void)mode; } \
static void get_##T##_region(JNIEnv *env,jt##Array arr,jsize start,jsize n,jt *buf) { \
    (void)env;java_object *o=object((jobject)arr);if(o&&start>=0&&n>=0&&(size_t)start<=o->length&&(size_t)n<=o->length-start&&n)memcpy(buf,(jt *)o->data+start,(size_t)n*sizeof(jt)); } \
static void set_##T##_region(JNIEnv *env,jt##Array arr,jsize start,jsize n,const jt *buf) { \
    (void)env;java_object *o=object((jobject)arr);if(o&&start>=0&&n>=0&&(size_t)start<=o->length&&(size_t)n<=o->length-start&&n)memcpy((jt *)o->data+start,buf,(size_t)n*sizeof(jt)); }
ARRAY_FUNCS(byte,jbyte,"[B")
ARRAY_FUNCS(short,jshort,"[S")
ARRAY_FUNCS(int,jint,"[I")
ARRAY_FUNCS(float,jfloat,"[F")
#undef ARRAY_FUNCS

static size_t signature_args(const char *sig,char types[16])
{
    if(!sig || *sig!='(')return 0;
    size_t n=0;
    for(const char *p=sig+1;*p && *p!=')' && n<16;p++) {
        if(*p=='[') {
            types[n++]='L';while(p[1]=='[')p++;
            p++;if(*p=='L')while(*p && *p!=';')p++;
        }else if(*p=='L'){
            types[n++]='L';while(*p && *p!=';')p++;
        }else types[n++]=*p;
    }
    return n;
}
static jvalue invoke_a(jobject receiver,jmethodID id,const jvalue *args)
{
    jvalue result={0};
    java_member *m=(java_member *)id;
    if(!m)return result;
    char types[16];size_t n=signature_args(m->signature,types);
    if(java_dispatch && java_dispatch(m->owner->name,m->name,m->signature,receiver,args,n,&result)==0)return result;
    sceClibPrintf("Unimplemented Java method %s.%s%s\n",m->owner->name,m->name,m->signature);
    /* No successful dummy returns for unimplemented behavior. */
    sceKernelExitProcess(1);
    return result;
}
static jvalue invoke_v(jobject receiver,jmethodID id,va_list args)
{
    java_member *m=(java_member *)id;
    char types[16];jvalue values[16]={{0}};
    size_t n=m?signature_args(m->signature,types):0;
    for(size_t i=0;i<n;i++)switch(types[i]) {
        case 'L':values[i].l=va_arg(args,jobject);break;
        case 'J':values[i].j=va_arg(args,jlong);break;
        case 'D':values[i].d=va_arg(args,jdouble);break;
        case 'F':values[i].f=(jfloat)va_arg(args,double);break;
        default:values[i].i=va_arg(args,jint);break;
    }
    return invoke_a(receiver,id,values);
}
#define CALL_FUNCS(T,jt,field) \
static jt call_##T##_a(JNIEnv *env,jobject obj,jmethodID id,const jvalue *a){(void)env;return invoke_a(obj,id,a).field;} \
static jt call_##T##_v(JNIEnv *env,jobject obj,jmethodID id,va_list a){(void)env;return invoke_v(obj,id,a).field;} \
static jt call_##T(JNIEnv *env,jobject obj,jmethodID id,...){va_list a;va_start(a,id);jt r=call_##T##_v(env,obj,id,a);va_end(a);return r;}
CALL_FUNCS(object,jobject,l)
CALL_FUNCS(boolean,jboolean,z)
CALL_FUNCS(int,jint,i)
CALL_FUNCS(long,jlong,j)
CALL_FUNCS(float,jfloat,f)
CALL_FUNCS(double,jdouble,d)
#undef CALL_FUNCS
static void call_void_a(JNIEnv *e,jobject o,jmethodID id,const jvalue *a){(void)e;(void)invoke_a(o,id,a);}
static void call_void_v(JNIEnv *e,jobject o,jmethodID id,va_list a){(void)e;(void)invoke_v(o,id,a);}
static void call_void(JNIEnv *e,jobject o,jmethodID id,...){va_list a;va_start(a,id);call_void_v(e,o,id,a);va_end(a);}
static jboolean exception_check(JNIEnv *e){(void)e;return JNI_FALSE;}
static jthrowable exception_occurred(JNIEnv *e){(void)e;return NULL;}
static void exception_clear(JNIEnv *e){(void)e;}
static jint get_version(JNIEnv *e){(void)e;return JNI_VERSION_1_2;}

static jint register_natives(JNIEnv *env,jclass owner,const JNINativeMethod *methods,jint count)
{
    (void)env;
    java_class *c=NULL;
    for(size_t i=0;i<class_count;i++)
        if((jclass)&classes[i]==owner) { c=&classes[i]; break; }
    if(!c || count<0 || (size_t)count>sizeof(natives)/sizeof(natives[0])-native_count)
        return JNI_ERR;
    for(jint i=0;i<count;i++)
        if(!methods[i].name || !methods[i].signature || !methods[i].fnPtr) return JNI_ERR;
    for(jint i=0;i<count;i++) {
        natives[native_count++]=(java_native){c,methods[i].name,methods[i].signature,methods[i].fnPtr};
    }
    sceClibPrintf("JNI register: %d methods for %s\n",(int)count,c->name);
    return JNI_OK;
}

static const struct JNINativeInterface env_table={
    .GetVersion=get_version,
    .FindClass=find_class,
    .RegisterNatives=register_natives,
    .NewGlobalRef=new_global_ref,.DeleteGlobalRef=delete_global_ref,.DeleteLocalRef=delete_ref,
    .NewLocalRef=new_local_ref,.IsSameObject=is_same_object,
    .PushLocalFrame=push_local_frame,.PopLocalFrame=pop_local_frame,.EnsureLocalCapacity=ensure_local_capacity,
    .AllocObject=alloc_object,.GetObjectClass=get_object_class,
    .GetMethodID=get_method_id,.GetStaticMethodID=get_method_id,
    .GetFieldID=get_field_id,.GetStaticFieldID=get_field_id,
    .GetObjectField=get_object_field,.SetObjectField=set_object_field,
    .GetIntField=get_int_field,.SetIntField=set_int_field,
    .GetStaticIntField=get_static_int_field,.GetStaticObjectField=get_static_object_field,
    .NewStringUTF=new_string_utf,.GetStringUTFChars=get_string_utf_chars,
    .ReleaseStringUTFChars=release_string_utf_chars,.GetStringUTFLength=get_string_utf_length,
    .GetArrayLength=get_array_length,
#define ARRAY_FIELDS(T,t) .New##T##Array=new_##t##_array,.Get##T##ArrayElements=get_##t##_elements, \
    .Release##T##ArrayElements=release_##t##_elements,.Get##T##ArrayRegion=get_##t##_region,.Set##T##ArrayRegion=set_##t##_region
    ARRAY_FIELDS(Byte,byte),ARRAY_FIELDS(Short,short),ARRAY_FIELDS(Int,int),ARRAY_FIELDS(Float,float),
#undef ARRAY_FIELDS
#define CALL_FIELDS(T,t) .Call##T##Method=call_##t,.Call##T##MethodV=call_##t##_v,.Call##T##MethodA=call_##t##_a, \
    .CallStatic##T##Method=call_##t,.CallStatic##T##MethodV=call_##t##_v,.CallStatic##T##MethodA=call_##t##_a
    CALL_FIELDS(Object,object),CALL_FIELDS(Boolean,boolean),CALL_FIELDS(Int,int),
    CALL_FIELDS(Long,long),CALL_FIELDS(Float,float),CALL_FIELDS(Double,double),CALL_FIELDS(Void,void),
#undef CALL_FIELDS
    .ExceptionCheck=exception_check,.ExceptionOccurred=exception_occurred,.ExceptionClear=exception_clear,
};
static JNIEnv env=&env_table;

static jint get_env(JavaVM *vm,void **result,jint version)
{
    (void)vm;
    if(!result) return JNI_ERR;
    if(version!=JNI_VERSION_1_1 && version!=JNI_VERSION_1_2 &&
       version!=JNI_VERSION_1_4 && version!=JNI_VERSION_1_6) {
        *result=NULL; return JNI_EVERSION;
    }
    *result=&env;
    return JNI_OK;
}
static jint attach_thread(JavaVM *v,JNIEnv **out,void *args){(void)args;return get_env(v,(void **)out,JNI_VERSION_1_2);}
static jint detach_thread(JavaVM *v){(void)v;return JNI_OK;}
static const struct JNIInvokeInterface vm_table={.GetEnv=get_env,.AttachCurrentThread=attach_thread,.DetachCurrentThread=detach_thread};
static JavaVM vm=&vm_table;

JavaVM *redegen_jvm(void) { return &vm; }
JNIEnv *redegen_jni_env(void) { return &env; }
size_t redegen_jni_native_count(void) { return native_count; }
void redegen_jni_reset(void) { class_count=native_count=method_count=field_count=0; }
size_t redegen_jni_method_count(void) { return method_count; }
void redegen_jni_set_dispatch(redegen_java_dispatch dispatch) { java_dispatch=dispatch; }
void redegen_jni_dump_methods(void)
{
    for(size_t i=0;i<method_count;i++)
        sceClibPrintf("JNI method %s.%s%s\n",methods[i].owner->name,methods[i].name,methods[i].signature);
}
void *redegen_jni_find_native(const char *owner,const char *name,const char *signature)
{
    if(!owner || !name) return NULL;
    for(size_t i=0;i<native_count;i++)
        if(!strcmp(owner,natives[i].owner->name) && !strcmp(name,natives[i].name) &&
           (!signature || !strcmp(signature,natives[i].signature)))
            return natives[i].function;
    return NULL;
}
void redegen_jni_dump(void)
{
    for(size_t i=0;i<native_count;i++)
        sceClibPrintf("JNI native %s.%s%s = %p\n",natives[i].owner->name,natives[i].name,natives[i].signature,natives[i].function);
}
