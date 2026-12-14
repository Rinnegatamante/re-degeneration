#ifndef REDEGEN_APK_LOCATOR_H
#define REDEGEN_APK_LOCATOR_H

#include <stddef.h>

struct redegen_apk_ops {
    int (*open_dir)(void *ctx, const char *path);
    int (*next_name)(void *ctx, int dir, char *name, size_t capacity);
    void (*close_dir)(void *ctx, int dir);
    int (*is_game_apk)(void *ctx, const char *path);
};

/* Returns 1 for a matching APK, 0 if no candidate could be opened. */
int redegen_locate_apk(const struct redegen_apk_ops *ops, void *ctx,
                       char *path, size_t capacity);
int redegen_locate_apk_vita(char *path, size_t capacity);

#endif
