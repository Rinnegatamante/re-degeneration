#ifndef REDEGEN_GUEST_LOADER_H
#define REDEGEN_GUEST_LOADER_H

#include "apk_reader.h"
#include "so_util.h"

/* Prepare and relocate a single, version-pinned ARM module.  No guest
 * constructor or JNI call is executed by either preparation function. */
int redegen_guest_load(so_module *module, redegen_apk *apk, uintptr_t base);
int redegen_guest_bind(so_module *module, const so_default_dynlib *symbols,
                        size_t symbol_count, size_t *missing_count);
/* Version-pinned ARM platform compatibility fixups; call before JNI_OnLoad. */
int redegen_guest_patch_platform(so_module *module);

#endif
