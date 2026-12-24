#include "mem_safe.h"
#include <string.h>
#if !LONK_MEM_BOUNDS_ONLY && !defined(LONK_SWITCH_MOCK_SVC)
#include <lib/nx/kernel/svc.h>
#endif

void lonk_mem_init(lonk_mem_ctx *ctx) {
    *ctx = (lonk_mem_ctx){.cache_enabled = 1};
}

int lonk_mem_add_region(lonk_mem_ctx *ctx, uintptr_t base, size_t size, uint32_t state, uint32_t perm) {
    if (!ctx || !base || !size || size > UINTPTR_MAX - base || ctx->count >= LONK_MEM_REGIONS)
        return 0;
    for (size_t i = 0; i < ctx->count; ++i) {
        const lonk_mem_region *r = &ctx->regions[i];
        if (r->base == base && r->size == size && r->state == state && r->perm == perm)
            return 1;
    }
    ctx->regions[ctx->count++] = (lonk_mem_region){base, size, state, perm};
    ctx->next = ctx->count % LONK_MEM_REGIONS;
    return 1;
}

#if LONK_MEM_BOUNDS_ONLY
void lonk_mem_invalidate(void *opaque) {
    (void)opaque; /* DT_INIT owns the permanent bounds. */
}
#else
void lonk_mem_invalidate(void *opaque) {
    lonk_mem_ctx *ctx = opaque;
    if (!ctx) return;
    memset(ctx->regions, 0, sizeof(ctx->regions));
    ctx->count = ctx->next = 0;
}

static int query(uintptr_t address, lonk_mem_region *out) {
#ifdef LONK_SWITCH_MOCK_SVC
    return lonk_mock_query_memory(address, out);
#else
    MemoryInfo info;
    u32 page;
    if (svcQueryMemory(&info, &page, address) != 0) return 0;
    *out = (lonk_mem_region){info.addr, info.size, info.type, info.perm};
    return 1;
#endif
}

#endif

static int permitted(const lonk_mem_region *r, int write) {
    const uint32_t need = LONK_MEM_PERM_R | (write ? LONK_MEM_PERM_W : 0);
    if ((r->perm & need) != need || (write && (r->perm & LONK_MEM_PERM_X))) return 0;
    /* MemoryState flags occupy the upper bits. Only admit known Horizon types. */
    switch (r->state & 0xff) {
        case 0x02: /* normal */
        case 0x05: /* heap */
        case 0x0b: /* stack */
            return 1;
        case 0x03: case 0x04: /* static and mutable code, including module data */
        case 0x08: case 0x09: /* dynamically loaded code */
        case 0x14: /* read-only code */
            return !write;
        default:
            return 0;
    }
}

static int contains(const lonk_mem_region *r, uintptr_t address) {
    return r->base <= address && address - r->base < r->size &&
           r->size <= UINTPTR_MAX - r->base;
}

static int extent(lonk_mem_ctx *ctx, uintptr_t address, size_t size, int write) {
    if (!address || !size || size > UINTPTR_MAX - address) return 0;
    const uintptr_t end = address + size;
    while (address < end) {
#if LONK_MEM_BOUNDS_ONLY
        uintptr_t next = address;
        for (size_t i = 0; i < ctx->count; ++i) {
            const lonk_mem_region *r = &ctx->regions[i];
            if (contains(r, address) && permitted(r, write) && r->base + r->size > next)
                next = r->base + r->size;
        }
        if (next == address) {
            ++ctx->stats.cache_misses;
            return 0;
        }
        ++ctx->stats.cache_hits;
        address = next;
#else
        const lonk_mem_region *r = NULL;
        lonk_mem_region fresh = {0};
        if (ctx->cache_enabled) {
            for (size_t i = 0; i < ctx->count; ++i) {
                if (contains(&ctx->regions[i], address)) {
                    r = &ctx->regions[i];
                    ++ctx->stats.cache_hits;
                    break;
                }
            }
        }
        if (!r) {
            ++ctx->stats.cache_misses;
            ++ctx->stats.svc_calls;
            if (!query(address, &fresh) || !contains(&fresh, address) ||
                !permitted(&fresh, write)) return 0;
            r = &fresh;
            if (ctx->cache_enabled) {
                ctx->regions[ctx->next] = fresh;
                ctx->next = (ctx->next + 1) % LONK_MEM_REGIONS;
                if (ctx->count < LONK_MEM_REGIONS) ++ctx->count;
            }
        } else if (!permitted(r, write)) return 0;
        address = r->base + r->size;
#endif
    }
    return 1;
}

int lonk_mem_read(void *opaque, uintptr_t address, void *out, size_t size) {
    lonk_mem_ctx *ctx = opaque;
    if (!ctx) return 0;
    ++ctx->stats.reads;
    if (!out || !extent(ctx, address, size, 0)) {
        ++ctx->stats.rejected_reads;
        ctx->stats.last_miss_addr = address;
        ctx->stats.last_miss_size = size;
        return 0;
    }
    memmove(out, (const void *)address, size);
    return 1;
}

int lonk_mem_write(void *opaque, uintptr_t address, const void *in, size_t size) {
    lonk_mem_ctx *ctx = opaque;
    if (!ctx) return 0;
    ++ctx->stats.writes;
    lonk_mem_invalidate(ctx);
    int ok = ctx->allow_writes && in && extent(ctx, address, size, 1);
    if (ok) memmove((void *)address, in, size);
    else ++ctx->stats.rejected_writes;
    lonk_mem_invalidate(ctx);
    return ok;
}

int lonk_mem_check_writable(void *opaque, uintptr_t address, size_t size) {
    lonk_mem_ctx *ctx = opaque;
    return ctx && ctx->allow_writes && extent(ctx, address, size, 1);
}
