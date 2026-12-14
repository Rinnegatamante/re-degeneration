#ifndef REDEGEN_PATH_MAP_H
#define REDEGEN_PATH_MAP_H

#include <stddef.h>

/* Returns a pointer to input, apk_path, a static constant, or output.
 * The caller must keep these buffers alive until the returned path is used. */
const char *redegen_map_path(const char *input, const char *apk_path,
                             char *output, size_t output_size);

#endif
