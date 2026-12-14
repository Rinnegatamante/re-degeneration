#include "android_threads.h"
#include "perf.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>

/* The Android ABI used by this guest has 24-byte attributes and one-word
 * synchronization handles. Native pthread objects must not overwrite those
 * slots. The reference lazily constructs mutex/condition state and uses a
 * table of 63 thread-specific keys. */
int redegen_pthread_attr_init(uint32_t *a)
{
    memset(a, 0, 24);
    a[2] = 0x100000;
    a[3] = 0x1000;
    return 0;
}

int redegen_pthread_create(pthread_t *thread, const uint32_t *attr,
                           void *(*entry)(void *), void *arg)
{
    pthread_attr_t a;
    int result = pthread_attr_init(&a);
    if (result) return result;
    size_t stack = attr && attr[2] ? attr[2] : 0x100000;
    if (stack < 0x80000) stack = 0x80000;
    result = pthread_attr_setstacksize(&a, stack);
    if (!result) result = pthread_create(thread, &a, entry, arg);
    pthread_attr_destroy(&a);
    return result;
}

typedef struct { pthread_mutex_t value; } native_mutex;
typedef struct { pthread_cond_t value; } native_cond;

static native_mutex *get_mutex(uint32_t *slot)
{
    uint32_t old = __atomic_load_n(slot, __ATOMIC_ACQUIRE);
    if (old >= 0x10000) return (native_mutex *)(uintptr_t)old;
    native_mutex *m = calloc(1,sizeof(*m));
    if (!m) return NULL;
    pthread_mutexattr_t attr;
    int r = pthread_mutexattr_init(&attr);
    if (r) { free(m); return NULL; }
    if (old == 0x4000) r = pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    if (!r) r = pthread_mutex_init(&m->value,&attr);
    pthread_mutexattr_destroy(&attr);
    if (r) { free(m); return NULL; }
    uint32_t desired = (uint32_t)(uintptr_t)m;
    if (!__atomic_compare_exchange_n(slot,&old,desired,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)) {
        pthread_mutex_destroy(&m->value);
        free(m);
        return old >= 0x10000 ? (native_mutex *)(uintptr_t)old : NULL;
    }
    return m;
}

static native_cond *get_cond(uint32_t *slot)
{
    uint32_t old = __atomic_load_n(slot,__ATOMIC_ACQUIRE);
    if (old >= 0x10000) return (native_cond *)(uintptr_t)old;
    native_cond *c = calloc(1,sizeof(*c));
    if (!c) return NULL;
    if (pthread_cond_init(&c->value,NULL)) { free(c); return NULL; }
    uint32_t desired = (uint32_t)(uintptr_t)c;
    if (!__atomic_compare_exchange_n(slot,&old,desired,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)) {
        pthread_cond_destroy(&c->value);
        free(c);
        return old >= 0x10000 ? (native_cond *)(uintptr_t)old : NULL;
    }
    return c;
}

int redegen_pthread_mutex_init(uint32_t *slot,const uint32_t *attr)
{
    *slot = !attr ? 0 : *attr == 1 ? 0x4000 : *attr == 2 ? 0x8000 : 0;
    return get_mutex(slot) ? 0 : ENOMEM;
}
int redegen_pthread_mutex_destroy(uint32_t *slot)
{
    uint32_t old = __atomic_exchange_n(slot,0,__ATOMIC_ACQ_REL);
    if (old >= 0x10000) {
        native_mutex *m = (native_mutex *)(uintptr_t)old;
        int r = pthread_mutex_destroy(&m->value);
        if (r) { __atomic_store_n(slot,old,__ATOMIC_RELEASE); return r; }
        free(m);
    }
    return 0;
}
int redegen_pthread_mutex_lock(uint32_t *slot)
{
    RDG_BEGIN(lock_begin);
    native_mutex *m = get_mutex(slot);
    int r=m ? pthread_mutex_lock(&m->value) : EINVAL;
    RDG_END(RDG_LOCK,lock_begin);
    return r;
}
int redegen_pthread_mutex_unlock(uint32_t *slot)
{
    native_mutex *m = get_mutex(slot);
    return m ? pthread_mutex_unlock(&m->value) : EINVAL;
}
int redegen_pthread_cond_init(uint32_t *slot,const uint32_t *attr)
{
    (void)attr;
    *slot = 0;
    return get_cond(slot) ? 0 : ENOMEM;
}
int redegen_pthread_cond_signal(uint32_t *slot)
{
    native_cond *c = get_cond(slot);
    return c ? pthread_cond_signal(&c->value) : EINVAL;
}
int redegen_pthread_cond_wait(uint32_t *cond,uint32_t *mutex)
{
    native_cond *c = get_cond(cond);
    native_mutex *m = get_mutex(mutex);
    return c && m ? pthread_cond_wait(&c->value,&m->value) : EINVAL;
}

static pthread_key_t keys[64];
static unsigned allocated[64];
int redegen_pthread_key_create(uint32_t *key,void (*destructor)(void *))
{
    /* Reference ignores the destructor argument. */
    (void)destructor;
    for (unsigned i=1;i<64;i++) {
        unsigned expected=0;
        if (!__atomic_compare_exchange_n(&allocated[i],&expected,1,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))
            continue;
        if (pthread_key_create(&keys[i],NULL)) {
            __atomic_store_n(&allocated[i],0,__ATOMIC_RELEASE);
            return EAGAIN;
        }
        __atomic_store_n(&allocated[i],2,__ATOMIC_RELEASE);
        *key=i; return 0;
    }
    return EAGAIN;
}
static int key_valid(uint32_t key)
{ return key>0 && key<64 && __atomic_load_n(&allocated[key],__ATOMIC_ACQUIRE)==2; }
int redegen_pthread_key_delete(uint32_t key)
{
    if (!key_valid(key)) return EINVAL;
    pthread_key_delete(keys[key]);
    __atomic_store_n(&allocated[key],0,__ATOMIC_RELEASE);
    return 0;
}
void *redegen_pthread_getspecific(uint32_t key)
{ return key_valid(key) ? pthread_getspecific(keys[key]) : NULL; }
int redegen_pthread_setspecific(uint32_t key,const void *value)
{ return key_valid(key) ? pthread_setspecific(keys[key],value) : EINVAL; }
