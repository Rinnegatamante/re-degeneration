#include "native_symbols.h"
#include "android_compat.h"
#include "android_io.h"
#include "android_threads.h"
#include "android_runtime.h"
#include "perf.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <zlib.h>
#include <errno.h>

/* libgcc provides the AAPCS softfp entry points (including multi-register
 * division results). Only their addresses are taken here. */
#define DECLARE(name) extern void name(void)
DECLARE(__aeabi_d2f);
DECLARE(__aeabi_d2iz);
DECLARE(__aeabi_dadd);
DECLARE(__aeabi_dcmpeq);
DECLARE(__aeabi_dcmplt);
DECLARE(__aeabi_ddiv);
DECLARE(__aeabi_dmul);
DECLARE(__aeabi_dsub);
DECLARE(__aeabi_f2iz);
DECLARE(__aeabi_fadd);
DECLARE(__aeabi_fmul);
DECLARE(__aeabi_fsub);
DECLARE(__aeabi_i2d);
DECLARE(__aeabi_i2f);
DECLARE(__aeabi_idiv);
DECLARE(__aeabi_idivmod);
DECLARE(__aeabi_ldivmod);
DECLARE(__aeabi_lmul);
DECLARE(__aeabi_ui2d);
DECLARE(__aeabi_uidiv);
DECLARE(__aeabi_uidivmod);
#undef DECLARE

#ifdef RDG_PERF
#include <psp2/kernel/clib.h>
static void *guest_memcpy(void *dst,const void *src,size_t n)
{
    RDG_BEGIN(mem_begin);
    void *p=(rdg_perf_flags()&16)?sceClibMemcpy(dst,src,n):memcpy(dst,src,n);
    RDG_END(RDG_MEM,mem_begin);rdg_perf_mem(n);return p;
}
static void *guest_memset(void *dst,int val,size_t n)
{
    RDG_BEGIN(mem_begin);
    void *p=(rdg_perf_flags()&16)?sceClibMemset(dst,val,n):memset(dst,val,n);
    RDG_END(RDG_MEM,mem_begin);rdg_perf_mem(n);return p;
}
#endif

#define SYMBOL(name) {#name, (uintptr_t)(name)}
#define BIND(name, fn) {#name, (uintptr_t)(fn)}
static const so_default_dynlib table[] = {
    SYMBOL(__aeabi_d2f),
    SYMBOL(__aeabi_d2iz),
    SYMBOL(__aeabi_dadd),
    SYMBOL(__aeabi_dcmpeq),
    SYMBOL(__aeabi_dcmplt),
    SYMBOL(__aeabi_ddiv),
    SYMBOL(__aeabi_dmul),
    SYMBOL(__aeabi_dsub),
    SYMBOL(__aeabi_f2iz),
    SYMBOL(__aeabi_fadd),
    SYMBOL(__aeabi_fmul),
    SYMBOL(__aeabi_fsub),
    SYMBOL(__aeabi_i2d),
    SYMBOL(__aeabi_i2f),
    SYMBOL(__aeabi_idiv),
    SYMBOL(__aeabi_idivmod),
    SYMBOL(__aeabi_ldivmod),
    SYMBOL(__aeabi_lmul),
    SYMBOL(__aeabi_ui2d),
    SYMBOL(__aeabi_uidiv),
    SYMBOL(__aeabi_uidivmod),
    SYMBOL(atoi),
    BIND(free, redegen_free),
    SYMBOL(malloc),
#ifdef RDG_PERF
    BIND(memcpy,guest_memcpy),
    BIND(memset,guest_memset),
#else
    SYMBOL(memcpy),
    SYMBOL(memset),
#endif
    SYMBOL(memmove),
    SYMBOL(realloc),
    SYMBOL(snprintf),
    SYMBOL(sprintf),
    SYMBOL(sscanf),
    SYMBOL(strcasecmp),
    SYMBOL(strchr),
    SYMBOL(strcmp),
    SYMBOL(strcpy),
    SYMBOL(strlen),
    SYMBOL(strncasecmp),
    SYMBOL(strncat),
    SYMBOL(strncmp),
    SYMBOL(strncpy),
    SYMBOL(strstr),
    SYMBOL(strtok),
    SYMBOL(inflate),
    SYMBOL(inflateEnd),
    SYMBOL(inflateInit_),
    SYMBOL(inflateInit2_),
    BIND(__errno, __errno),
    BIND(socket, redegen_network_unavailable),
    BIND(accept, redegen_network_unavailable),
    BIND(bind, redegen_network_unavailable),
    BIND(connect, redegen_network_unavailable),
    BIND(listen, redegen_network_unavailable),
    BIND(recv, redegen_network_unavailable),
    BIND(recvfrom, redegen_network_unavailable),
    BIND(send, redegen_network_unavailable),
    BIND(sendto, redegen_network_unavailable),
    BIND(setsockopt, redegen_network_unavailable),
    BIND(getsockopt, redegen_network_unavailable),
    BIND(getpeername, redegen_network_unavailable),
    BIND(getsockname, redegen_network_unavailable),
    BIND(gethostbyname, redegen_gethostbyname),
    BIND(gethostname, redegen_gethostname),
    BIND(inet_aton, redegen_inet_aton),
    BIND(inet_ntoa, redegen_inet_ntoa),
    BIND(getenv, redegen_getenv),
    BIND(atexit, redegen_atexit),
    BIND(fcntl, redegen_fcntl),
    BIND(chmod, redegen_chmod),
    BIND(bsd_signal, redegen_bsd_signal),
    BIND(dlclose, redegen_dlclose),
    BIND(clock_getres, redegen_clock_getres),
    BIND(tzset, redegen_tzset),
    BIND(_Znaj, redegen_new),
    BIND(_Znwj, redegen_new),
    BIND(_ZdaPv, redegen_free),
    BIND(_ZdlPv, redegen_free),
    BIND(__android_log_print, redegen_android_log_print),
    BIND(__android_log_write, redegen_android_log_write),
    BIND(__sF, redegen_android_sF),
    BIND(access, redegen_access),
    BIND(clock_gettime, redegen_clock_gettime),
    BIND(close, redegen_close),
    SYMBOL(closedir),
    BIND(dlerror, redegen_dlerror),
    BIND(dlopen, redegen_dlopen),
    BIND(dlsym, redegen_dlsym),
    BIND(exit, redegen_exit),
    BIND(fclose, redegen_fclose),
    BIND(fgets, redegen_fgets),
    BIND(fopen, redegen_fopen),
    BIND(fprintf, redegen_fprintf),
    BIND(fread, redegen_fread),
    BIND(fseek, redegen_fseek),
    BIND(ftell, redegen_ftell),
    BIND(ftruncate, redegen_ftruncate),
    BIND(fwrite, redegen_fwrite),
    BIND(gettimeofday, redegen_gettimeofday),
    BIND(gmtime_r, redegen_gmtime_r),
    BIND(localtime_r, redegen_localtime_r),
    BIND(lseek, redegen_lseek),
    BIND(mkdir, redegen_mkdir),
    BIND(mktime, redegen_mktime),
    BIND(mprotect, redegen_mprotect),
    BIND(open, redegen_open),
    BIND(opendir, redegen_opendir),
    BIND(printf, redegen_printf),
    BIND(pthread_attr_init, redegen_pthread_attr_init),
    BIND(pthread_cond_init, redegen_pthread_cond_init),
    BIND(pthread_cond_signal, redegen_pthread_cond_signal),
    BIND(pthread_cond_wait, redegen_pthread_cond_wait),
    BIND(pthread_create, redegen_pthread_create),
    SYMBOL(pthread_equal),
    BIND(pthread_getspecific, redegen_pthread_getspecific),
    SYMBOL(pthread_join),
    BIND(pthread_key_create, redegen_pthread_key_create),
    BIND(pthread_key_delete, redegen_pthread_key_delete),
    BIND(pthread_mutex_destroy, redegen_pthread_mutex_destroy),
    BIND(pthread_mutex_init, redegen_pthread_mutex_init),
    BIND(pthread_mutex_lock, redegen_pthread_mutex_lock),
    BIND(pthread_mutex_unlock, redegen_pthread_mutex_unlock),
    SYMBOL(pthread_self),
    BIND(pthread_setspecific, redegen_pthread_setspecific),
    BIND(read, redegen_read),
    BIND(readdir, redegen_readdir),
    BIND(remove, redegen_remove),
    BIND(rename, redegen_rename),
    BIND(rmdir, redegen_rmdir),
    BIND(select, redegen_select),
    BIND(stat, redegen_stat),
    BIND(statfs, redegen_statfs),
    BIND(time, redegen_time),
    BIND(tmpfile, redegen_tmpfile),
    BIND(uname, redegen_uname),
    BIND(unlink, redegen_unlink),
    BIND(valloc, redegen_valloc),
    BIND(write, redegen_write),
};
#undef SYMBOL
#undef BIND

const so_default_dynlib *redegen_native_symbols(size_t *count)
{
    if (count)
        *count = sizeof(table) / sizeof(table[0]);
    return table;
}
