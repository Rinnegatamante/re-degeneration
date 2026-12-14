#include "guest_loader.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int flushes;
void so_flush_caches(const so_module *module)
{
    assert(module != NULL);
    ++flushes;
}

/* Loader syscalls are never executed in this host resolver test. */
int so_mem_load(so_module *m, const void *b, size_t n, uintptr_t base)
{
    (void)m; (void)b; (void)n; (void)base;
    assert(0);
    return -1;
}
int so_relocate(const so_module *m)
{
    (void)m;
    assert(0);
    return -1;
}
int redegen_apk_read_game_so(redegen_apk *a, unsigned char **d, size_t *n)
{
    (void)a; (void)d; (void)n;
    assert(0);
    return -1;
}

int main(void)
{
    static char names[] = "\0object\0function\0internal\0";
    Elf32_Sym syms[4] = {0};
    syms[1].st_name = 1;
    syms[2].st_name = 8;
    syms[3].st_name = 17;
    syms[3].st_shndx = 1;
    Elf32_Rel rel[4] = {
        {0, ELF32_R_INFO(0, R_ARM_RELATIVE)},
        {4, ELF32_R_INFO(1, R_ARM_ABS32)},
        {8, ELF32_R_INFO(2, R_ARM_JUMP_SLOT)},
        {12, ELF32_R_INFO(3, R_ARM_ABS32)}
    };
    uint32_t mem[] = {0x11223344, 8, 0x55, 0xabcdef};
    const uint32_t original[] = {0x11223344, 8, 0x55, 0xabcdef};
    so_module module = {0};
    module.load_addr = (uintptr_t)mem;
    module.dynsym = syms;
    module.dynstr = names;
    module.num_dynsym = 4;
    module.reldyn = rel;
    module.num_reldyn = 3;
    module.relplt = rel + 3;
    module.num_relplt = 1;
    const so_default_dynlib table[] = {
        {"object", 0x10000000},
        {"function", 0x20000001}
    };
    size_t missing = 0;
    assert(redegen_guest_bind(&module, table, 1, &missing) == -2);
    assert(missing == 1 && flushes == 0);
    assert(memcmp(mem, original, sizeof(mem)) == 0);
    assert(redegen_guest_bind(&module, table, 2, &missing) == 0);
    assert(missing == 0 && flushes == 1);
    assert(mem[0] == original[0] && mem[3] == original[3]);
    assert(mem[1] == 0x10000008 && mem[2] == 0x20000001);
    rel[2].r_info = ELF32_R_INFO(99, R_ARM_JUMP_SLOT);
    assert(redegen_guest_bind(&module, table, 2, &missing) == -1);
    assert(flushes == 1);
    puts("Guest resolver: missing symbol, atomicity, ABS32 addend, Thumb pointer, bounds passed");
    return 0;
}
