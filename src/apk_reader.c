#include "apk_reader.h"

#include <openssl/sha.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zip.h>

struct redegen_apk {
    zip_t *archive;
};

int redegen_apk_open(redegen_apk **out, const char *path)
{
    if (!out)
        return REDEGEN_APK_OPEN;
    *out = NULL;
    if (!path)
        return REDEGEN_APK_OPEN;
    FILE *file = fopen(path, "rb");
    if (!file)
        return REDEGEN_APK_OPEN;
    zip_error_t error;
    zip_error_init(&error);
    zip_source_t *source = zip_source_filep_create(file, 0, -1, &error);
    if (!source) {
        fclose(file);
        zip_error_fini(&error);
        return REDEGEN_APK_OPEN;
    }
    zip_t *archive = zip_open_from_source(source, ZIP_RDONLY, &error);
    if (!archive) {
        zip_source_free(source);
        zip_error_fini(&error);
        return REDEGEN_APK_OPEN;
    }
    zip_error_fini(&error);
    redegen_apk *apk = malloc(sizeof(*apk));
    if (!apk) {
        zip_discard(archive);
        return REDEGEN_APK_MEMORY;
    }
    apk->archive = archive;
    *out = apk;
    return REDEGEN_APK_OK;
}

int redegen_apk_has_member(redegen_apk *apk, const char *name)
{
    return apk && name && zip_name_locate(apk->archive, name, 0) >= 0;
}

void redegen_apk_close(redegen_apk *apk)
{
    if (apk) {
        zip_discard(apk->archive);
        free(apk);
    }
}

int redegen_apk_read(redegen_apk *apk, const char *name, size_t max_size,
                     unsigned char **data, size_t *size)
{
    if (!data || !size)
        return REDEGEN_APK_READ;
    *data = NULL;
    *size = 0;
    if (!apk || !name)
        return REDEGEN_APK_READ;
    zip_stat_t stat;
    zip_stat_init(&stat);
    if (zip_stat(apk->archive, name, 0, &stat) < 0)
        return REDEGEN_APK_MISSING;
    if (!(stat.valid & ZIP_STAT_SIZE) || stat.size > max_size ||
        stat.size > SIZE_MAX)
        return REDEGEN_APK_SIZE;

    size_t n = (size_t)stat.size;
    unsigned char *buf = malloc(n ? n : 1);
    if (!buf)
        return REDEGEN_APK_MEMORY;
    zip_file_t *file = zip_fopen(apk->archive, name, 0);
    if (!file) {
        free(buf);
        return REDEGEN_APK_READ;
    }

    size_t pos = 0;
    int result = REDEGEN_APK_OK;
    while (pos < n) {
        size_t chunk = n - pos;
        if (chunk > 64 * 1024)
            chunk = 64 * 1024;
        zip_int64_t got = zip_fread(file, buf + pos, chunk);
        if (got <= 0 || (zip_uint64_t)got > chunk) {
            result = REDEGEN_APK_READ;
            break;
        }
        pos += (size_t)got;
    }
    /* Read to EOF so archive CRC and truncation failures are not hidden. */
    unsigned char extra;
    if (result == REDEGEN_APK_OK && zip_fread(file, &extra, 1) != 0)
        result = REDEGEN_APK_READ;
    if (zip_fclose(file) != 0)
        result = REDEGEN_APK_READ;
    if (result != REDEGEN_APK_OK) {
        free(buf);
        return result;
    }
    *data = buf;
    *size = n;
    return REDEGEN_APK_OK;
}

static int read_pinned(redegen_apk *apk, const char *name, size_t expected,
                       const unsigned char digest[SHA256_DIGEST_LENGTH],
                       unsigned char **data, size_t *size)
{
    int result = redegen_apk_read(apk, name, expected, data, size);
    if (result != REDEGEN_APK_OK)
        return result;
    unsigned char actual[SHA256_DIGEST_LENGTH];
    if (*size != expected || !SHA256(*data, *size, actual) ||
        memcmp(actual, digest, sizeof(actual)) != 0) {
        free(*data);
        *data = NULL;
        *size = 0;
        return REDEGEN_APK_VERSION;
    }
    return REDEGEN_APK_OK;
}

int redegen_apk_read_game_so(redegen_apk *apk, unsigned char **data, size_t *size)
{
    static const unsigned char digest[SHA256_DIGEST_LENGTH] = {
        0xce, 0x6c, 0x9f, 0x6f, 0x73, 0x39, 0xf2, 0x26,
        0xc1, 0xf0, 0x60, 0x74, 0x4d, 0xdb, 0x89, 0xd7,
        0xb1, 0x87, 0xd0, 0x1a, 0x8b, 0x20, 0x57, 0x1c,
        0xd4, 0x17, 0x89, 0x6b, 0xf4, 0xc4, 0xfc, 0xf0
    };
    return read_pinned(apk, "lib/armeabi/libjirobiodg.so", 431528,
                       digest, data, size);
}

int redegen_apk_check_game_data(redegen_apk *apk)
{
    static const unsigned char digest[SHA256_DIGEST_LENGTH] = {
        0x3b, 0x67, 0x3d, 0x9e, 0x88, 0x07, 0x1a, 0xd6,
        0xa8, 0x3f, 0xf8, 0x92, 0xee, 0xf3, 0x94, 0x44,
        0x7c, 0xf4, 0xcb, 0x81, 0xe5, 0x40, 0xa1, 0x1a,
        0xe3, 0x1f, 0x92, 0x65, 0xa1, 0x81, 0xc2, 0x71
    };
    unsigned char *data = NULL;
    size_t size = 0;
    int result = read_pinned(apk, "assets/biohazard.s3e", 673661,
                             digest, &data, &size);
    free(data);
    return result;
}
