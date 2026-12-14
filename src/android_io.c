#include "android_io.h"
#include "path_map.h"
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>

unsigned char redegen_android_sF[3 * 84] __attribute__((aligned(8)));
static char apk_path[512];
static unsigned tmp_index;
const char *redegen_io_apk_path(void){return apk_path;}
const char *redegen_io_map(const char *path,char *buffer,size_t size)
{return redegen_map_path(path,apk_path,buffer,size);}

static const char *mapped(const char *path, char buf[320])
{
    const char *p = redegen_map_path(path, apk_path, buf, 320);
    if (!p) errno = ENAMETOOLONG;
    return p;
}

static int write_text(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    size_t size = strlen(text);
    int ok = fwrite(text, 1, size, f) == size;
    return fclose(f) == 0 && ok ? 0 : -1;
}

int redegen_io_init(const char *apk)
{
    if (!apk || strlen(apk) >= sizeof(apk_path)) return -1;
    strcpy(apk_path, apk);
    const char *dirs[] = {"ux0:data/redegeneration", "ux0:data/redegeneration/data",
        "ux0:data/redegeneration/data/files", "ux0:data/redegeneration/sdcard",
        "ux0:data/redegeneration/root"};
    for (size_t i = 0; i < sizeof(dirs)/sizeof(dirs[0]); ++i)
        sceIoMkdir(dirs[i], 0777);
    if (write_text("ux0:data/redegeneration/proc_cpuinfo.txt",
        "Processor\t: ARMv7 Processor rev 10 (v7l)\nCPU architecture: 7\nHardware\t: PS Vita\n") != 0)
        return -1;
    return write_text("ux0:data/redegeneration/proc_meminfo.txt",
        "MemTotal:         524288 kB\nMemFree:          262144 kB\n");
}

static FILE *native_file(FILE *file)
{
    if ((void *)file == redegen_android_sF) return stdin;
    if ((void *)file == redegen_android_sF + 84) return stdout;
    if ((void *)file == redegen_android_sF + 168) return stderr;
    return file;
}
static int console_file(FILE *file)
{
    return (void *)file == redegen_android_sF + 84 ||
           (void *)file == redegen_android_sF + 168;
}
static void console_write(const void *ptr, size_t n)
{
    const char *p = ptr;
    while (n) {
        int chunk = n > 1023 ? 1023 : (int)n;
        sceClibPrintf("%.*s", chunk, p);
        p += chunk; n -= (size_t)chunk;
    }
}
static int console_format(const char *format, va_list args)
{
    char buf[1024];
    int n = vsnprintf(buf, sizeof(buf), format, args);
    if (n > 0) console_write(buf, (size_t)n < sizeof(buf) ? (size_t)n : sizeof(buf)-1);
    return n;
}
FILE *redegen_fopen(const char *path, const char *mode)
{
    char buf[320]; const char *p = mapped(path, buf);
    return p ? fopen(p, mode) : NULL;
}
FILE *redegen_tmpfile(void)
{
    char buf[320];
    unsigned n = __atomic_add_fetch(&tmp_index, 1, __ATOMIC_RELAXED);
    snprintf(buf, sizeof(buf), "ux0:data/redegeneration/tmp%u.bin", n);
    return fopen(buf, "w+b");
}
int redegen_fclose(FILE *file)
{
    if ((void *)file == redegen_android_sF || console_file(file)) return 0;
    return fclose(file);
}
char *redegen_fgets(char *buf, int n, FILE *file) { return fgets(buf, n, native_file(file)); }
size_t redegen_fread(void *ptr, size_t size, size_t count, FILE *file)
{ return fread(ptr, size, count, native_file(file)); }
size_t redegen_fwrite(const void *ptr, size_t size, size_t count, FILE *file)
{
    if (console_file(file)) { console_write(ptr, size * count); return count; }
    return fwrite(ptr, size, count, native_file(file));
}
int redegen_fseek(FILE *file, long offset, int whence) { return fseek(native_file(file), offset, whence); }
long redegen_ftell(FILE *file) { return ftell(native_file(file)); }
int redegen_fprintf(FILE *file, const char *format, ...)
{
    va_list ap; va_start(ap, format);
    int n = console_file(file) ? console_format(format, ap) : vfprintf(native_file(file), format, ap);
    va_end(ap); return n;
}
int redegen_printf(const char *format, ...)
{
    va_list ap; va_start(ap, format);
    int n = console_format(format, ap);
    va_end(ap); return n;
}
int redegen_open(const char *path, int flags, ...)
{
    int f = flags & 3, mode = 0666;
    if (flags & 0x40) {
        f |= O_CREAT;
        va_list ap; va_start(ap, flags); mode = va_arg(ap, int); va_end(ap);
    }
    if (flags & 0x80) f |= O_EXCL;
    if (flags & 0x200) f |= O_TRUNC;
    if (flags & 0x400) f |= O_APPEND;
    char buf[320]; const char *p = mapped(path, buf);
    return p ? open(p, f, mode) : -1;
}
int redegen_close(int fd) { return close(fd); }
int redegen_read(int fd, void *ptr, unsigned size) { return read(fd, ptr, size); }
int redegen_write(int fd, const void *ptr, unsigned size)
{
    if (fd == 1 || fd == 2) { console_write(ptr, size); return (int)size; }
    return write(fd, ptr, size);
}
int redegen_lseek(int fd, int offset, int whence) { return (int)lseek(fd, offset, whence); }
int redegen_ftruncate(int fd, int length) { return ftruncate(fd, length); }
#define PATH_ONE(fn) int redegen_##fn(const char *path) { char buf[320]; const char *p = mapped(path, buf); return p ? fn(p) : -1; }
PATH_ONE(remove)
PATH_ONE(unlink)
PATH_ONE(rmdir)
#undef PATH_ONE
int redegen_rename(const char *from, const char *to)
{
    char a[320],b[320]; const char *p = mapped(from,a), *q = mapped(to,b);
    return p && q ? rename(p,q) : -1;
}
int redegen_mkdir(const char *path, unsigned mode)
{
    (void)mode;
    char buf[320]; const char *p = mapped(path,buf);
    if (!p) return -1;
    int r = sceIoMkdir(p,0777);
    if (r >= 0) return 0;
    errno = (uint32_t)r == 0x80010011u ? EEXIST : ENOENT;
    return -1;
}
int redegen_access(const char *path, int mode)
{
    (void)mode;
    struct stat s;
    char buf[320]; const char *p = mapped(path,buf);
    if (p && stat(p,&s) == 0) return 0;
    errno = ENOENT; return -1;
}
static void put32(void *buf, size_t off, uint32_t val) { memcpy((char *)buf+off,&val,4); }
static void put64(void *buf, size_t off, uint64_t val) { memcpy((char *)buf+off,&val,8); }
int redegen_stat(const char *path, void *result)
{
    struct stat s;
    char buf[320]; const char *p = mapped(path,buf);
    if (!p || stat(p,&s) < 0) return -1;
    memset(result,0,104);
    put32(result,0x10,S_ISDIR(s.st_mode)?0x41ff:0x81b6);
    put32(result,0x14,1);
    put64(result,0x30,(int64_t)s.st_size);
    put32(result,0x38,4096);
    put64(result,0x40,((int64_t)s.st_size+511)/512);
    put32(result,0x48,(uint32_t)s.st_mtime);
    put32(result,0x50,(uint32_t)s.st_mtime);
    put32(result,0x58,(uint32_t)s.st_mtime);
    return 0;
}
int redegen_statfs(const char *path, void *result)
{
    (void)path;
    memset(result,0,64);
    put32(result,0,0x4d44); put32(result,4,0x1000);
    put32(result,8,0x100000); put32(result,12,0x80000);
    put32(result,16,0x80000); put32(result,20,0x10000);
    put32(result,24,0x8000); put32(result,36,255);
    put32(result,40,4096);
    return 0;
}
DIR *redegen_opendir(const char *path)
{
    char buf[320]; const char *p = mapped(path,buf);
    return p ? opendir(p) : NULL;
}
void *redegen_readdir(DIR *dir)
{
    static unsigned char result[280] __attribute__((aligned(8)));
    struct dirent *entry = readdir(dir);
    if (!entry) return NULL;
    memset(result,0,sizeof(result));
    uint16_t reclen = sizeof(result);
    memcpy(result+16,&reclen,2);
    result[18] = (entry->d_stat.st_mode & 0xf000) == 0x1000 ? 4 : 8;
    snprintf((char *)result+19,256,"%s",entry->d_name);
    return result;
}
