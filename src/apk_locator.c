#include "apk_locator.h"
#include <stdio.h>
#include <string.h>

/* The order and required archive member are documented by the original port. */
static const char *const roots[] = {
    "ux0:data/redegeneration/",
    "ur0:data/redegeneration/",
    "ux0:data/",
    "ur0:data/",
};

int redegen_locate_apk(const struct redegen_apk_ops *ops, void *ctx,
                       char *path, size_t capacity)
{
    char name[256];
    if (!ops || !path || !capacity)
        return 0;
    path[0] = 0;
    for (size_t i = 0; i < sizeof(roots) / sizeof(roots[0]); ++i) {
        int dir = ops->open_dir(ctx, roots[i]);
        if (dir < 0)
            continue;
        for (;;) {
            memset(name, 0, sizeof(name));
            if (ops->next_name(ctx, dir, name, sizeof(name)) <= 0)
                break;
            name[sizeof(name) - 1] = 0;
            size_t len = strlen(name);
            if (len < 4 || strcmp(name + len - 4, ".apk") != 0 ||
                strchr(name, '/') || strchr(name, '\\'))
                continue;
            int written = snprintf(path, capacity, "%s%s", roots[i], name);
            if (written < 0 || (size_t)written >= capacity)
                continue;
            if (ops->is_game_apk(ctx, path) > 0) {
                ops->close_dir(ctx, dir);
                return 1;
            }
        }
        ops->close_dir(ctx, dir);
    }
    path[0] = 0;
    return 0;
}
