#ifndef WASMCC_HOST_ABI_H
#define WASMCC_HOST_ABI_H

#include <stdint.h>

#define WASMCC_HOST_ABI_VERSION 1

#define WASMCC_EVT_NONE         0
#define WASMCC_EVT_KEY_DOWN     1
#define WASMCC_EVT_KEY_UP       2
#define WASMCC_EVT_POINTER_MOVE 3
#define WASMCC_EVT_POINTER_DOWN 4
#define WASMCC_EVT_POINTER_UP   5

typedef struct wasmcc_input_event {
    int32_t type;
    int32_t code;
    int32_t value;
    int32_t reserved;
} wasmcc_input_event;

#define WASMCC_AUDIO_DEFAULT_RATE 44100
#define WASMCC_AUDIO_FMT_F32      1

#endif /* WASMCC_HOST_ABI_H */
