#include "guest_loader.h"
#include "game_compat.h"
#include <kubridge.h>
#include <psp2/kernel/clib.h>
#include <string.h>

/* The Android runtime uses ARM Linux __ARM_NR_cacheflush (0x0f0002)
 * directly. The observed local wrapper takes (start, length), converts
 * the length to an end address, then issues SVC. Vita uses a different
 * syscall ABI; use the SDK bridge's equivalent cache maintenance. */
static int guest_cacheflush(void *start, size_t length)
{
    sceClibPrintf("REDEGEN: cacheflush(%p,%u)\n",start,(unsigned)length);
    if (length) kuKernelFlushCaches(start, length);
    /* Apply version-guarded platform adjustments once the actual
       dynamic image exists, before it first executes. */
    if(length>=0x100000)redegen_game_apply_compat();
    return 0;
}

int redegen_guest_patch_platform(so_module *module)
{
    static const unsigned char expected[] = {
        0x90,0xb5,0x03,0x1c,0x42,0x18,0x03,0x4c,
        0x18,0x1c,0x11,0x1c,0x27,0x1c,0x00,0x22,
        0x00,0xdf,0x90,0xbd,0x02,0x00,0x0f,0x00
    };
    const uintptr_t offset = 0x1c83c;
    if (!module || module->text_size < offset + sizeof(expected)) return -1;
    uintptr_t addr = module->load_addr + offset;
    if (memcmp((const void *)addr, expected, sizeof(expected))) {
        sceClibPrintf("REDEGEN: cacheflush wrapper signature mismatch\n");
        return -2;
    }
    hook_addr(addr | 1, (uintptr_t)guest_cacheflush);
    so_flush_caches(module);
    sceClibPrintf("REDEGEN: installed Android cacheflush compatibility hook\n");
    return 0;
}
