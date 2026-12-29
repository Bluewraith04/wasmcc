#ifndef WASMICC_CPP_UNSUPPORTED_H
#define WASMICC_CPP_UNSUPPORTED_H

#include "cpp_headers.h"
#include "source/arena.h"

/* The message for a header that was not found, with a likely fix or NULL. */
const char *wasmicc_cpp_missing_header(wasmicc_arena *arena, const char *name, const char **out_fix);

#endif
