#ifndef RSX_SHADER_WARMUP_H
#define RSX_SHADER_WARMUP_H
#include <stdint.h>

/* Ranges refer to the user's ELF. VP recipes use compact vertex pulling.
 * FP recipes use buffered constants and an optional alpha comparison. */
typedef struct {
    uint32_t offset, size;
    uint64_t microcode_hash;
    char stage;
    uint32_t input_mask, alpha_func;
    int use_display_scale;
} rsx_shader_recipe;
typedef struct {
    const char *elf_path, *name;
    const rsx_shader_recipe* recipes;
    unsigned count;
} rsx_shader_warmup;

#ifdef __cplusplus
extern "C" {
#endif
/* The immutable request and its members must live until process exit. */
void rsx_live_request_shader_warmup(const rsx_shader_warmup* request);
#ifdef __cplusplus
}
#endif
#endif
