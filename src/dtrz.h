#ifndef REDEGEN_DTRZ_H
#define REDEGEN_DTRZ_H
#include <stddef.h>
#include <stdint.h>
#define RDG_DTRZ_COUNT 47
#define RDG_DTRZ_SIZE 14552804u
typedef struct { char path[128]; uint32_t offset, packed, unpacked; } rdg_dtrz_entry;
/* This parser supports the pinned DTRZ variant: one LZMA stream per file. */
int rdg_dtrz_parse(const uint8_t *data,size_t size,rdg_dtrz_entry out[RDG_DTRZ_COUNT]);
#endif
