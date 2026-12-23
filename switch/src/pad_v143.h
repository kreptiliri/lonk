#pragma once
#include "mem_safe.h"
#include "../../src/lonk_guest_core.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uintptr_t manager, controller;
    uint32_t sead_hold, held;
} lonk_pad_sample;

typedef struct {
    uintptr_t manager, controller;
    uint32_t world;
    int armed;
} lonk_pad_edge_state;

uint32_t lonk_pad_convert(uint32_t sead_hold);
int lonk_pad_read(lonk_mem_ctx *memory, uintptr_t main_base, lonk_pad_sample *out);
void lonk_pad_edge_reset(lonk_pad_edge_state *state);
/* Pass NULL on rejected, disconnected, loading or paused samples. */
int lonk_pad_edge(lonk_pad_edge_state *state, const lonk_pad_sample *sample,
                  uint32_t world, uint32_t chord);

#ifdef __cplusplus
}
#endif
