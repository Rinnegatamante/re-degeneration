#include "guest_loader.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int redegen_guest_load(so_module *module, redegen_apk *apk, uintptr_t base)
{
    if (!module || !apk || (base & 0xffff))
        return -1;
    unsigned char *data = NULL;
    size_t size = 0;
    int result = redegen_apk_read_game_so(apk, &data, &size);
    if (result != 0)
        return result;

    result = so_mem_load(module, data, size, base);
    free(data);
    if (result < 0)
        return result;
    return so_relocate(module);
}

static uintptr_t lookup(const so_default_dynlib *table, size_t count,
                         const char *name)
{
    for (size_t i = 0; i < count; ++i) {
        if (table[i].symbol && strcmp(table[i].symbol, name) == 0)
            return table[i].func;
    }
    return 0;
}

int redegen_guest_bind(so_module *module, const so_default_dynlib *symbols,
                        size_t symbol_count, size_t *missing_count)
{
    if (missing_count)
        *missing_count = 0;
    if (!module || !module->dynsym || !module->dynstr ||
        (!symbols && symbol_count))
        return -1;

    size_t total = (size_t)module->num_reldyn + module->num_relplt;
    size_t missing = 0;
    /* Audit first, then apply: no partial binding, no fallback success stub. */
    for (size_t i = 0; i < total; ++i) {
        const Elf32_Rel *rel = i < module->num_reldyn ?
            &module->reldyn[i] : &module->relplt[i - module->num_reldyn];
        unsigned type = ELF32_R_TYPE(rel->r_info);
        unsigned index = ELF32_R_SYM(rel->r_info);
        if (index >= module->num_dynsym)
            return -1;
        const Elf32_Sym *sym = &module->dynsym[index];
        if (sym->st_shndx != SHN_UNDEF || index == 0)
            continue;
        if (type != R_ARM_ABS32 && type != R_ARM_GLOB_DAT &&
            type != R_ARM_JUMP_SLOT)
            return -1;
        const char *name = module->dynstr + sym->st_name;
        if (!lookup(symbols, symbol_count, name)) {
            printf("Unresolved Android import: %s\n", name);
            ++missing;
        }
    }
    if (missing_count)
        *missing_count = missing;
    if (missing)
        return -2;

    for (size_t i = 0; i < total; ++i) {
        const Elf32_Rel *rel = i < module->num_reldyn ?
            &module->reldyn[i] : &module->relplt[i - module->num_reldyn];
        unsigned index = ELF32_R_SYM(rel->r_info);
        const Elf32_Sym *sym = &module->dynsym[index];
        if (sym->st_shndx != SHN_UNDEF || index == 0)
            continue;
        uintptr_t address = lookup(symbols, symbol_count, module->dynstr + sym->st_name);
        uint32_t *target = (uint32_t *)(module->load_addr + rel->r_offset);
        if (ELF32_R_TYPE(rel->r_info) == R_ARM_ABS32)
            *target += (uint32_t)address;
        else
            *target = (uint32_t)address;
    }
    so_flush_caches(module);
    return 0;
}
