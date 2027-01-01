#ifndef WASMCC_PP_TOKEN_H
#define WASMCC_PP_TOKEN_H

#include "source/source.h"

#include <stddef.h>
#include <stdint.h>

typedef enum wasmcc_tok_kind {
    WASMCC_TOK_EOF = 0,
    WASMCC_TOK_IDENT,
    WASMCC_TOK_KEYWORD,
    WASMCC_TOK_INT_LIT,
    WASMCC_TOK_FLOAT_LIT,
    WASMCC_TOK_CHAR_LIT,
    WASMCC_TOK_STR_LIT,
    WASMCC_TOK_PUNCT,
    WASMCC_TOK_HEADER_NAME,
    WASMCC_TOK_INVALID
} wasmcc_tok_kind;

enum {
    WASMCC_TOK_BOL = 1u,
    WASMCC_TOK_SPACE = 2u,
    WASMCC_TOK_FROM_MACRO = 4u,
    WASMCC_TOK_NOEXPAND = 8u   /* identifier named a macro being expanded: never expand it again */
};

typedef struct wasmcc_tok {
    wasmcc_tok_kind kind;
    uint16_t subkind;
    uint8_t flags;
    uint8_t pack; /* the largest member alignment that #pragma pack allows here, or 0 */
    wasmcc_span span;
    wasmcc_span macro_def_span;
    const char *text;
    uint32_t text_len;
} wasmcc_tok;

typedef struct wasmcc_kw_entry {
    const char *text;
    uint16_t id;
} wasmcc_kw_entry;

typedef struct wasmcc_punct_entry {
    const char *text;
    uint16_t id;
} wasmcc_punct_entry;

typedef struct wasmcc_lex_tables {
    const wasmcc_kw_entry *keywords;
    size_t keyword_count;
    const wasmcc_punct_entry *punctuators;
    size_t punctuator_count;
    int allow_raw_strings;
} wasmcc_lex_tables;

#endif /* WASMCC_PP_TOKEN_H */
