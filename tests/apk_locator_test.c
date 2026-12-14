#include "apk_locator.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char *const expected_roots[] = {
    "ux0:data/redegeneration/", "ur0:data/redegeneration/",
    "ux0:data/", "ur0:data/"
};
static const char *const entries[][4] = {
    {"notes.txt", "other.apk", NULL, NULL},
    {"../invalid.apk", "game.apk", "later.apk", NULL},
    {"fallback.apk", NULL, NULL, NULL},
    {NULL, NULL, NULL, NULL}
};
struct fixture {
    int opens, closes, index, mode, checks;
};

static int open_dir(void *opaque, const char *path)
{
    struct fixture *f = opaque;
    assert(f->opens < 4);
    assert(strcmp(expected_roots[f->opens], path) == 0);
    f->index = 0;
    return f->opens++;
}

static int next_name(void *opaque, int dir, char *name, size_t cap)
{
    struct fixture *f = opaque;
    const char *entry = entries[dir][f->index++];
    if (!entry)
        return 0;
    assert(strlen(entry) < cap);
    strcpy(name, entry);
    return 1;
}

static void close_dir(void *opaque, int dir)
{
    struct fixture *f = opaque;
    assert(dir == f->closes++);
}

static int is_game_apk(void *opaque, const char *path)
{
    struct fixture *f = opaque;
    ++f->checks;
    assert(strstr(path, "notes.txt") == NULL);
    assert(strstr(path, "invalid.apk") == NULL);
    if (f->mode == 0)
        return strstr(path, "game.apk") != NULL || strstr(path, "later.apk") != NULL;
    if (f->mode == 1)
        return strstr(path, "fallback.apk") != NULL;
    return 0;
}

int main(void)
{
    const struct redegen_apk_ops ops = {open_dir, next_name, close_dir, is_game_apk};
    char path[128];
    struct fixture a = {0};
    assert(redegen_locate_apk(&ops, &a, path, sizeof(path)) == 1);
    assert(strcmp(path, "ur0:data/redegeneration/game.apk") == 0);
    assert(a.opens == 2 && a.closes == 2 && a.checks == 2);
    struct fixture b = {.mode = 1};
    assert(redegen_locate_apk(&ops, &b, path, sizeof(path)) == 1);
    assert(strcmp(path, "ux0:data/fallback.apk") == 0);
    assert(b.opens == 3 && b.closes == 3);
    struct fixture c = {.mode = 2};
    assert(redegen_locate_apk(&ops, &c, path, sizeof(path)) == 0);
    assert(path[0] == 0 && c.opens == 4 && c.closes == 4);
    struct fixture d = {0};
    assert(redegen_locate_apk(&ops, &d, path, 4) == 0);
    assert(path[0] == 0 && d.checks == 0);
    puts("APK locator: 4 fixture cases passed");
    return 0;
}
