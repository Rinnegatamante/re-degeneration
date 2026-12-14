#ifndef REDEGEN_APK_READER_H
#define REDEGEN_APK_READER_H

#include <stddef.h>
#include <stdint.h>

typedef struct redegen_apk redegen_apk;

enum redegen_apk_result {
    REDEGEN_APK_OK = 0,
    REDEGEN_APK_OPEN = -1,
    REDEGEN_APK_MISSING = -2,
    REDEGEN_APK_SIZE = -3,
    REDEGEN_APK_READ = -4,
    REDEGEN_APK_MEMORY = -5,
    REDEGEN_APK_VERSION = -6
};

int redegen_apk_open(redegen_apk **out, const char *path);
void redegen_apk_close(redegen_apk *apk);
int redegen_apk_has_member(redegen_apk *apk, const char *name);
/* On success the caller owns *data; on failure it is NULL and *size is zero. */
int redegen_apk_read(redegen_apk *apk, const char *name, size_t max_size,
                     unsigned char **data, size_t *size);
/* The supported guest binary is pinned independently of APK signatures. */
int redegen_apk_read_game_so(redegen_apk *apk, unsigned char **data, size_t *size);
int redegen_apk_check_game_data(redegen_apk *apk);

#endif
