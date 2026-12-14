#include "android_compat.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

static void not_called(void) { assert(0); }

int main(void)
{
    errno = 0;
    assert(redegen_network_unavailable() == -1 && errno == 115);
    assert(redegen_gethostbyname("localhost") == NULL);
    char name[16];
    assert(redegen_gethostname(name, sizeof(name)) == 0 && !strcmp(name, "psvita"));
    assert(redegen_gethostname(name, 3) == 0 && !strcmp(name, "ps"));
    uint32_t address = 0;
    assert(redegen_inet_aton("192.168.1.2", &address) == 1 && address == 0x0201a8c0);
    assert(!strcmp(redegen_inet_ntoa(address), "192.168.1.2"));
    assert(redegen_inet_aton("invalid", &address) == 0);
    assert(!strcmp(redegen_getenv("EXTERNAL_STORAGE"), "/sdcard"));
    assert(redegen_getenv("HOME") == NULL && redegen_getenv(NULL) == NULL);
    assert(redegen_atexit(not_called) == 0);
    assert(redegen_fcntl(3, 0) == 0);
    assert(redegen_chmod("/unused", 0) == 0);
    assert(redegen_bsd_signal(1, NULL) == NULL);
    assert(redegen_dlclose(NULL) == 0);
    int32_t resolution[2] = {-1,-1};
    assert(redegen_clock_getres(0, resolution) == 0);
    assert(resolution[0] == 0 && resolution[1] == 1);
    assert(redegen_clock_getres(0, NULL) == 0);
    redegen_tzset();
    puts("Android compatibility: reference-derived network, environment, clock and policy tests passed");
    return 0;
}
