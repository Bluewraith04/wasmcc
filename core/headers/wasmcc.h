#ifndef WASMCC_H
#define WASMCC_H

#if defined(__clang__) || defined(WASMCC)
#define WASMCC_IMPORT(module, name) \
    __attribute__((import_module(module), import_name(name)))
#define WASMCC_EXPORT(name) \
    __attribute__((export_name(name)))
#else
#define WASMCC_IMPORT(module, name)
#define WASMCC_EXPORT(name)
#endif

#endif /* WASMCC_H */
