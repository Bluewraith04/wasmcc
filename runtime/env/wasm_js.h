#ifndef WASMCC_WASM_JS_H
#define WASMCC_WASM_JS_H

#include <stddef.h>
#include <stdint.h>
#include <wasmcc.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WASM_JS_IMPORT(ret_type, name, params) \
    WASMCC_IMPORT("wasmcc_js", #name) extern ret_type name params

#define WASM_JS_EXPORT(name) WASMCC_EXPORT(#name)

static inline size_t wasm_js_str_len(const char *s)
{
    size_t n = 0u;
    if (s == NULL) {
        return 0u;
    }
    while (s[n] != '\0') {
        n++;
    }
    return n;
}


#ifdef __cplusplus
}
#endif
#endif /* WASMCC_WASM_JS_H */
