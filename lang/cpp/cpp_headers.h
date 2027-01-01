#ifndef WASMCC_CPP_HEADERS_H
#define WASMCC_CPP_HEADERS_H

#include <stddef.h>

const char *wasmcc_cpp_header_lookup(const char *name, size_t *out_len);
size_t wasmcc_cpp_header_count(void);

#endif /* WASMCC_CPP_HEADERS_H */
