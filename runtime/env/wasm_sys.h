#ifndef WASMICC_WASM_SYS_H
#define WASMICC_WASM_SYS_H

#include <stdint.h>
#include <wasmicc.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WASM_SYS_ABI_VERSION 1

WASMICC_IMPORT("wasmicc_sys", "sys_abi_version")
int sys_abi_version(void);

WASMICC_IMPORT("wasmicc_sys", "sys_monotonic_ms")
double sys_monotonic_ms(void);

WASMICC_IMPORT("wasmicc_sys", "sys_wall_time_sec")
int64_t sys_wall_time_sec(void);

WASMICC_IMPORT("wasmicc_sys", "sys_wall_time_ms")
double sys_wall_time_ms(void);

/* Fills size bytes (at most 65536) with random bytes from the host; returns 0, or -1 on failure. */
WASMICC_IMPORT("wasmicc_sys", "sys_random")
int sys_random(void *out, int size);

/* Registers a function the host calls once per display frame after main returns; 0 stops. */
WASMICC_IMPORT("wasmicc_sys", "sys_set_frame_cb")
void sys_set_frame_cb(int fn_idx);

/* Calls fn(milliseconds since start) once per display frame; NULL stops. */
static inline void sys_on_frame(void (*fn)(double))
{
    sys_set_frame_cb((int)(intptr_t)fn);
}

WASMICC_IMPORT("wasmicc_sys", "sys_kv_get")
int sys_kv_get(const char *key, int key_len, void *val_out, int val_cap);

WASMICC_IMPORT("wasmicc_sys", "sys_kv_set")
int sys_kv_set(const char *key, int key_len, const void *val, int val_len);

WASMICC_IMPORT("wasmicc_sys", "sys_kv_delete")
int sys_kv_delete(const char *key, int key_len);


#ifdef __cplusplus
}
#endif
#endif /* WASMICC_WASM_SYS_H */
