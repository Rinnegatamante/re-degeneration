#ifndef REDEGEN_ANDROID_THREADS_H
#define REDEGEN_ANDROID_THREADS_H
#include <stdint.h>
#include <pthread.h>
int redegen_pthread_attr_init(uint32_t *attr);
int redegen_pthread_create(pthread_t *thread, const uint32_t *attr,
                            void *(*entry)(void *), void *arg);
int redegen_pthread_mutex_init(uint32_t *slot, const uint32_t *attr);
int redegen_pthread_mutex_destroy(uint32_t *slot);
int redegen_pthread_mutex_lock(uint32_t *slot);
int redegen_pthread_mutex_unlock(uint32_t *slot);
int redegen_pthread_cond_init(uint32_t *slot, const uint32_t *attr);
int redegen_pthread_cond_signal(uint32_t *slot);
int redegen_pthread_cond_wait(uint32_t *cond, uint32_t *mutex);
int redegen_pthread_key_create(uint32_t *key, void (*destructor)(void *));
int redegen_pthread_key_delete(uint32_t key);
void *redegen_pthread_getspecific(uint32_t key);
int redegen_pthread_setspecific(uint32_t key, const void *value);
#endif
