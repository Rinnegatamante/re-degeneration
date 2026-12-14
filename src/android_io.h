#ifndef REDEGEN_ANDROID_IO_H
#define REDEGEN_ANDROID_IO_H
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <dirent.h>

extern unsigned char redegen_android_sF[3 * 84];
int redegen_io_init(const char *apk);
const char *redegen_io_apk_path(void);
const char *redegen_io_map(const char *path,char *buffer,size_t size);
FILE *redegen_fopen(const char *path, const char *mode);
FILE *redegen_tmpfile(void);
int redegen_fclose(FILE *file);
char *redegen_fgets(char *buf, int n, FILE *file);
size_t redegen_fread(void *ptr, size_t size, size_t count, FILE *file);
size_t redegen_fwrite(const void *ptr, size_t size, size_t count, FILE *file);
int redegen_fseek(FILE *file, long offset, int whence);
long redegen_ftell(FILE *file);
int redegen_fprintf(FILE *file, const char *format, ...);
int redegen_printf(const char *format, ...);
int redegen_open(const char *path, int flags, ...);
int redegen_close(int fd);
int redegen_read(int fd, void *ptr, unsigned size);
int redegen_write(int fd, const void *ptr, unsigned size);
int redegen_lseek(int fd, int offset, int whence);
int redegen_ftruncate(int fd, int length);
int redegen_remove(const char *path);
int redegen_rename(const char *from, const char *to);
int redegen_unlink(const char *path);
int redegen_rmdir(const char *path);
int redegen_mkdir(const char *path, unsigned mode);
int redegen_access(const char *path, int mode);
int redegen_stat(const char *path, void *result);
int redegen_statfs(const char *path, void *result);
DIR *redegen_opendir(const char *path);
void *redegen_readdir(DIR *dir);
#endif
