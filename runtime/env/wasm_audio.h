#ifndef WASMCC_WASM_AUDIO_H
#define WASMCC_WASM_AUDIO_H

#include <stdint.h>
#include <wasmcc.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WASM_AUDIO_SAMPLE_RATE     44100
#define WASM_AUDIO_FORMAT_F32      1
#define WASM_AUDIO_CHANNELS_MONO   1
#define WASM_AUDIO_CHANNELS_STEREO 2

WASMCC_IMPORT("wasmcc_audio", "audio_init")
int audio_init(int sample_rate, int channels, int buffer_frames);

WASMCC_IMPORT("wasmcc_audio", "audio_submit_pcm")
int audio_submit_pcm(const float *pcm, int frames);

WASMCC_IMPORT("wasmcc_audio", "audio_sample_rate")
int audio_sample_rate(void);

WASMCC_IMPORT("wasmcc_audio", "audio_queued_frames")
int audio_queued_frames(void);


#ifdef __cplusplus
}
#endif
#endif /* WASMCC_WASM_AUDIO_H */
