#ifndef REDEGEN_ANDROID_COMPAT_H
#define REDEGEN_ANDROID_COMPAT_H

#include <stddef.h>
#include <stdint.h>

/* These return values and policies are observed in the reference import table. */
int redegen_network_unavailable(void);
void *redegen_gethostbyname(const char *name);
int redegen_gethostname(char *name, size_t size);
int redegen_inet_aton(const char *text, uint32_t *address);
char *redegen_inet_ntoa(uint32_t address);
char *redegen_getenv(const char *name);
int redegen_atexit(void (*callback)(void));
int redegen_fcntl(int fd, int command, ...);
int redegen_chmod(const char *path, unsigned mode);
void (*redegen_bsd_signal(int signum, void (*handler)(int)))(int);
int redegen_dlclose(void *handle);
int redegen_clock_getres(int clock_id, int32_t *result);
void redegen_tzset(void);

#endif
