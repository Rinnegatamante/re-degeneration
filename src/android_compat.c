#include "android_compat.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>

/* All 13 socket-related imports point at the same routine (0x81001b28).
 * The reference writes the literal newlib errno value 115, then returns -1. */
int redegen_network_unavailable(void)
{
    errno = 115;
    return -1;
}

void *redegen_gethostbyname(const char *name)
{
    (void)name;
    return NULL;
}

int redegen_gethostname(char *name, size_t size)
{
    if (size)
        snprintf(name, size, "%s", "psvita");
    return 0;
}

int redegen_inet_aton(const char *text, uint32_t *address)
{
    unsigned a,b,c,d;
    if (sscanf(text, "%u.%u.%u.%u", &a, &b, &c, &d) != 4)
        return 0;
    *address = (uint32_t)a | ((uint32_t)b << 8) |
               ((uint32_t)c << 16) | ((uint32_t)d << 24);
    return 1;
}

char *redegen_inet_ntoa(uint32_t address)
{
    static char buf[16];
    snprintf(buf, sizeof(buf), "%u.%u.%u.%u",
             (unsigned)(address & 255), (unsigned)((address >> 8) & 255),
             (unsigned)((address >> 16) & 255), (unsigned)(address >> 24));
    return buf;
}

char *redegen_getenv(const char *name)
{
    static char external_storage[] = "/sdcard";
    return name && strcmp(name, "EXTERNAL_STORAGE") == 0 ? external_storage : NULL;
}

/* The following reference handlers explicitly accept and ignore these requests. */
int redegen_atexit(void (*callback)(void))
{
    (void)callback;
    return 0;
}

int redegen_fcntl(int fd, int command, ...)
{
    (void)fd; (void)command;
    return 0;
}

int redegen_chmod(const char *path, unsigned mode)
{
    (void)path; (void)mode;
    return 0;
}

void (*redegen_bsd_signal(int signum, void (*handler)(int)))(int)
{
    (void)signum; (void)handler;
    return NULL;
}

int redegen_dlclose(void *handle)
{
    (void)handle;
    return 0;
}

int redegen_clock_getres(int clock_id, int32_t *result)
{
    (void)clock_id;
    if (result) {
        result[0] = 0;
        result[1] = 1;
    }
    return 0;
}

void redegen_tzset(void) {}
