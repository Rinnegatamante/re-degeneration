#include "path_map.h"
#include <stdio.h>
#include <string.h>

static int prefix_component(const char *path, const char *prefix)
{
    size_t n = strlen(prefix);
    return strncmp(path, prefix, n) == 0 &&
           (path[n] == 0 || path[n] == '/');
}

static const char *join(char *out, size_t size, const char *base, const char *tail)
{
    if (!out || !size)
        return NULL;
    int n = snprintf(out, size, "%s%s", base, tail);
    return n >= 0 && (size_t)n < size ? out : NULL;
}

const char *redegen_map_path(const char *input, const char *apk_path,
                             char *output, size_t output_size)
{
    static const char package[] = "/data/data/jp.co.capcom.android.jirobiodg";
    static const char sdcard[] = "/sdcard";
    if (!input)
        return NULL;
    if (prefix_component(input, package))
        return join(output, output_size, "ux0:data/redegeneration/data",
                    input + sizeof(package) - 1);
    if (strncmp(input, "/data/app/", 10) == 0 && strstr(input, ".apk"))
        return apk_path;
    if (prefix_component(input, sdcard))
        return join(output, output_size, "ux0:data/redegeneration/sdcard",
                    input + sizeof(sdcard) - 1);
    if (strcmp(input, "/proc/cpuinfo") == 0)
        return "ux0:data/redegeneration/proc_cpuinfo.txt";
    if (strcmp(input, "/proc/meminfo") == 0)
        return "ux0:data/redegeneration/proc_meminfo.txt";
    if (*input == '/')
        return join(output, output_size, "ux0:data/redegeneration/root", input);
    if (strchr(input, ':'))
        return input;
    return join(output, output_size, "ux0:data/redegeneration/root/", input);
}
