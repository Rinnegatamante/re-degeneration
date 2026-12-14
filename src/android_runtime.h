#ifndef REDEGEN_ANDROID_RUNTIME_H
#define REDEGEN_ANDROID_RUNTIME_H
#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>
void redegen_clock_init(void);
int redegen_clock_gettime(int id,int32_t result[2]);
int redegen_gettimeofday(int32_t result[2],void *timezone);
int32_t redegen_time(int32_t *result);
void *redegen_gmtime_r(const int32_t *time,void *result);
void *redegen_localtime_r(const int32_t *time,void *result);
int32_t redegen_mktime(void *tm);
int redegen_uname(void *result);
int redegen_select(int nfds,void *readfds,void *writefds,void *exceptfds,const int32_t timeout[2]);
void *redegen_new(size_t size);
void *redegen_valloc(size_t size);
int redegen_stack_arena_init(void);
void redegen_stack_arena_shutdown(void);
/* Find a version-pinned local code image by its observed signature. */
void *redegen_find_guest_image(void);
void redegen_free(void *p);
int redegen_mprotect(void *ptr,size_t len,int prot);
void redegen_exit(int status);
int redegen_android_log_print(int priority,const char *tag,const char *format,...);
int redegen_android_log_write(int priority,const char *tag,const char *message);
void *redegen_dlopen(const char *name,int flags);
void *redegen_dlsym(void *handle,const char *name);
const char *redegen_dlerror(void);
typedef uintptr_t (*redegen_dynamic_lookup)(const char *name);
void redegen_set_dynamic_lookup(redegen_dynamic_lookup lookup);
#endif
