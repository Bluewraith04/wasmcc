#ifndef WASMCC_CPP_UNSUPPORTED_H
#define WASMCC_CPP_UNSUPPORTED_H

#include "cpp_headers.h"
#include "source/arena.h"

/* The message for a header that was not found, with a likely fix or NULL. */
const char *wasmcc_cpp_missing_header(wasmcc_arena *arena, const char *name, const char **out_fix);

#endif
