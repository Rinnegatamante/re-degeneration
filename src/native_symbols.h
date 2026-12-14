#ifndef REDEGEN_NATIVE_SYMBOLS_H
#define REDEGEN_NATIVE_SYMBOLS_H

#include "so_util.h"

/* Direct candidates only: Android-specific structs and state need wrappers. */
const so_default_dynlib *redegen_native_symbols(size_t *count);

#endif
