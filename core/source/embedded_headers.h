#ifndef WASMCC_EMBEDDED_HEADERS_H
#define WASMCC_EMBEDDED_HEADERS_H

#include <stddef.h>

const char *wasmcc_embedded_header_lookup(const char *name, size_t *out_len);
size_t wasmcc_embedded_header_count(void);

#endif /* WASMCC_EMBEDDED_HEADERS_H */
