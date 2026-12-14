#include "apk_locator.h"
#include "apk_reader.h"
#include <psp2/io/dirent.h>
#include <string.h>

static int open_dir(void *ctx, const char *path)
{
    (void)ctx;
    return sceIoDopen(path);
}

static int next_name(void *ctx, int dir, char *name, size_t capacity)
{
    (void)ctx;
    SceIoDirent ent;
    memset(&ent, 0, sizeof(ent));
    int result = sceIoDread(dir, &ent);
    if (result <= 0)
        return result;
    size_t n = strnlen(ent.d_name, sizeof(ent.d_name));
    if (n >= capacity || n == sizeof(ent.d_name)) {
        name[0] = 0;
        return 1;
    }
    memcpy(name, ent.d_name, n);
    name[n] = 0;
    return 1;
}

static void close_dir(void *ctx, int dir)
{
    (void)ctx;
    sceIoDclose(dir);
}

static int is_game_apk(void *ctx, const char *path)
{
    (void)ctx;
    redegen_apk *apk = NULL;
    if (redegen_apk_open(&apk, path) != 0)
        return 0;
    int found = redegen_apk_has_member(apk, "assets/biohazard.s3e");
    redegen_apk_close(apk);
    return found;
}

int redegen_locate_apk_vita(char *path, size_t capacity)
{
    const struct redegen_apk_ops ops = {
        open_dir, next_name, close_dir, is_game_apk
    };
    return redegen_locate_apk(&ops, NULL, path, capacity);
}
