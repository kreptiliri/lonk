#pragma once

#include <stddef.h>
#include <stdint.h>

#ifndef LONK_MEM_BOUNDS_ONLY
#define LONK_MEM_BOUNDS_ONLY 0
#endif

#ifdef __cplusplus
extern "C" {
#endif

enum {
    LONK_MEM_PERM_R = 1, LONK_MEM_PERM_W = 2, LONK_MEM_PERM_X = 4,
    LONK_MEM_REGIONS = 32
};

typedef struct {
    uintptr_t base;
    size_t size;
    uint32_t state, perm;
} lonk_mem_region;

typedef struct {
    uint64_t reads, writes, svc_calls, cache_hits, cache_misses;
    uint64_t rejected_reads, rejected_writes;
    uintptr_t last_miss_addr;
    size_t last_miss_size;
} lonk_mem_stats;

/* One owner per context. Counters survive invalidation. */
typedef struct {
    lonk_mem_region regions[LONK_MEM_REGIONS];
    size_t next, count;
    int cache_enabled, allow_writes;
    lonk_mem_stats stats;
} lonk_mem_ctx;

#ifdef LONK_SWITCH_MOCK_SVC
/* Return nonzero for a successful query. */
int lonk_mock_query_memory(uintptr_t address, lonk_mem_region *out);
#endif

void lonk_mem_init(lonk_mem_ctx *ctx);
int lonk_mem_add_region(lonk_mem_ctx *ctx, uintptr_t base, size_t size, uint32_t state, uint32_t perm);
void lonk_mem_invalidate(void *ctx);
int lonk_mem_read(void *ctx, uintptr_t address, void *out, size_t size);
int lonk_mem_write(void *ctx, uintptr_t address, const void *in, size_t size);
int lonk_mem_check_writable(void *ctx, uintptr_t address, size_t size);

#ifdef __cplusplus
}
#endif
