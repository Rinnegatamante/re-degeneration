#include "path_map.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    static const char apk[] = "ur0:data/redegeneration/game.apk";
    static const struct { const char *in, *out; } cases[] = {
        {"/data/data/jp.co.capcom.android.jirobiodg", "ux0:data/redegeneration/data"},
        {"/data/data/jp.co.capcom.android.jirobiodg/files/save", "ux0:data/redegeneration/data/files/save"},
        {"/data/data/jp.co.capcom.android.jirobiodg2", "ux0:data/redegeneration/root/data/data/jp.co.capcom.android.jirobiodg2"},
        {"/data/app/jp.co.capcom.android.jirobiodg.apk", apk},
        {"/data/app/another.apk.backup", apk},
        {"/data/app/foo", "ux0:data/redegeneration/root/data/app/foo"},
        {"/sdcard", "ux0:data/redegeneration/sdcard"},
        {"/sdcard/foo", "ux0:data/redegeneration/sdcard/foo"},
        {"/sdcard2/foo", "ux0:data/redegeneration/root/sdcard2/foo"},
        {"/proc/cpuinfo", "ux0:data/redegeneration/proc_cpuinfo.txt"},
        {"/proc/meminfo", "ux0:data/redegeneration/proc_meminfo.txt"},
        {"/proc/cpuinfo2", "ux0:data/redegeneration/root/proc/cpuinfo2"},
        {"files/save", "ux0:data/redegeneration/root/files/save"},
        {"ux0:data/example", "ux0:data/example"},
        {"", "ux0:data/redegeneration/root/"},
        {"/a:b", "ux0:data/redegeneration/root/a:b"},
    };
    char out[256];
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        const char *r = redegen_map_path(cases[i].in, apk, out, sizeof(out));
        assert(r && strcmp(r, cases[i].out) == 0);
    }
    assert(!redegen_map_path(NULL, apk, out, sizeof(out)));
    assert(!redegen_map_path("files/save", apk, out, 4));
    printf("Path mapper: %u reference-derived cases and 2 error cases passed\n",
           (unsigned)(sizeof(cases) / sizeof(cases[0])));
    return 0;
}
