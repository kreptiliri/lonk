#include "mem_safe.h"
#include "lonk_config.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static unsigned char page[34][16];
#if LONK_MEM_BOUNDS_ONLY
static void test_bounds(void) {
    lonk_mem_ctx c;
    lonk_mem_init(&c);
    uintptr_t a = (uintptr_t)page;
    unsigned char in[] = {1, 2, 3, 4}, out[4] = {0};
    assert(!lonk_mem_add_region(NULL, a, 16, 5, 3));
    assert(!lonk_mem_add_region(&c, 0, 16, 5, 3));
    assert(!lonk_mem_add_region(&c, a, 0, 5, 3));
    assert(!lonk_mem_add_region(&c, UINTPTR_MAX - 15, 16, 5, 3));
    assert(!c.count && !lonk_mem_read(&c, a, out, 1));
    assert(lonk_mem_add_region(&c, a, 16, 5, 3));
    assert(lonk_mem_add_region(&c, a, 16, 5, 3) && c.count == 1);
    assert(lonk_mem_add_region(&c, a + 16, 16, 0x0b, 3));
    assert(!lonk_mem_write(&c, a + 14, in, 4));
    c.allow_writes = 1;
    c.cache_enabled = 0;
    assert(lonk_mem_write(&c, a + 14, in, 4));
    lonk_mem_invalidate(&c);
    assert(c.count == 2 && lonk_mem_read(&c, a + 14, out, 4) && !memcmp(in, out, 4));
    assert(c.stats.cache_hits == 4 && c.stats.cache_misses == 1);
    assert(!lonk_mem_write(&c, a + 30, in, 4) && !page[1][14]);
    assert(!lonk_mem_read(&c, UINTPTR_MAX - 3, out, 4));

    // A longer RO span and two shorter RW spans overlap the live stack.
    assert(lonk_mem_add_region(&c, a + 32, 16, 0x0b, 1));
    assert(lonk_mem_add_region(&c, a + 32, 2, 0x0b, 3));
    assert(lonk_mem_add_region(&c, a + 32, 8, 0x0b, 3));
    assert(lonk_mem_add_region(&c, a + 32, 1, 0x0b, 3));
    uint64_t hits = c.stats.cache_hits;
    assert(lonk_mem_write(&c, a + 32, in, 4) && c.stats.cache_hits == hits + 1);
    assert(!lonk_mem_write(&c, a + 39, in, 4));
    assert(lonk_mem_read(&c, a + 39, out, 4));
    assert(lonk_mem_add_region(&c, a + 48, 16, 3, 5));
    assert(lonk_mem_add_region(&c, a + 64, 16, 0x14, 1));
    assert(lonk_mem_add_region(&c, a + 80, 16, 4, 3));
    assert(lonk_mem_add_region(&c, a + 96, 16, 2, 7));
    for (size_t i = 48; i <= 96; i += 16) {
        assert(lonk_mem_read(&c, a + i, out, 4));
        assert(!lonk_mem_write(&c, a + i, in, 4));
    }
    assert(lonk_mem_add_region(&c, a + 112, 16, 0xff, 3));
    assert(!lonk_mem_read(&c, a + 112, out, 1) && !lonk_mem_write(&c, a + 112, in, 1));
    while (c.count < LONK_MEM_REGIONS)
        assert(lonk_mem_add_region(&c, a + 128 + c.count, 1, 2, 3));
    assert(!lonk_mem_add_region(&c, a + 256, 1, 2, 3));
    assert(!c.stats.svc_calls && c.count == LONK_MEM_REGIONS && c.regions[0].base == a);
    puts("PASS static bounds, overflow, deduplication, capacity, adjacent and overlapping permissions, zero SVCs");
}
#else
static lonk_mem_region maps[34];
static unsigned queries;
static int failure;

int lonk_mock_query_memory(uintptr_t address, lonk_mem_region *out) {
    ++queries;
    if (failure || address < (uintptr_t)page || address - (uintptr_t)page >= sizeof(page))
        return 0;
    *out = maps[(address - (uintptr_t)page) / 16];
    return 1;
}

static void test_access(void) {
    lonk_mem_ctx c;
    lonk_mem_init(&c);
    uintptr_t a = (uintptr_t)page;
    unsigned char out[4] = {0}, in[] = {1, 2, 3, 4};
    assert(!lonk_mem_read(&c, 0, out, 4));
    assert(!lonk_mem_read(&c, a, out, 0));
    assert(!lonk_mem_read(&c, UINTPTR_MAX - 3, out, 4));
    assert(!lonk_mem_read(&c, a, NULL, 4));
    assert(!lonk_mem_write(&c, a, in, 4));
    assert(!queries && c.stats.rejected_reads == 4 && c.stats.rejected_writes == 1);
    c.allow_writes = 1;
    assert(!lonk_mem_write(&c, 0, in, 1));
    assert(!lonk_mem_write(&c, UINTPTR_MAX, in, 1));
    assert(!lonk_mem_write(&c, a, in, 0));
    assert(!lonk_mem_write(&c, a, NULL, 1));
    assert(lonk_mem_write(&c, a + 14, in, 4));
    assert(c.count == 0 && queries == 2);
    assert(lonk_mem_read(&c, a + 14, out, 4) && !memcmp(out, in, 4));
    assert(queries == 4);
    maps[1].state = 0;
    lonk_mem_invalidate(&c);
    memset(out, 9, sizeof(out));
    assert(!lonk_mem_read(&c, a + 14, out, 4) && out[0] == 9);
    assert(!lonk_mem_write(&c, a + 14, out, 4) && page[0][14] == 1);
    maps[1].state = 5;
    maps[1].perm = 1;
    assert(lonk_mem_read(&c, a + 16, out, 4));
    assert(!lonk_mem_write(&c, a + 14, in, 4));
    maps[1].perm = 3;
    const unsigned denied[] = {0, 1, 6, 0x10, 0x13, 0x15, 0xff};
    for (size_t i = 0; i < sizeof(denied) / sizeof(*denied); ++i) {
        maps[0].state = denied[i];
        assert(!lonk_mem_read(&c, a, out, 1));
        assert(!lonk_mem_write(&c, a, in, 1));
    }
    maps[0].state = 3;
    assert(lonk_mem_read(&c, a, out, 1));
    assert(!lonk_mem_write(&c, a, in, 1));
    maps[0].state = 0x10005;
    for (unsigned p = 0; p <= 2; p += 2) {
        maps[0].perm = p;
        assert(!lonk_mem_read(&c, a, out, 1));
        assert(!lonk_mem_write(&c, a, in, 1));
    }
    maps[0].perm = 7;
    assert(!lonk_mem_write(&c, a, in, 1));
    maps[0].perm = 3;
    failure = 1;
    assert(!lonk_mem_read(&c, a, out, 1));
    failure = 0;
    maps[0].size = 0;
    assert(!lonk_mem_read(&c, a, out, 1));
    maps[0].size = SIZE_MAX;
    assert(!lonk_mem_read(&c, a, out, 1));
    maps[0].size = 16;
    assert(c.stats.reads + c.stats.writes ==
           c.stats.rejected_reads + c.stats.rejected_writes + 4);
    assert(c.stats.svc_calls == queries);
    puts("PASS full extents, permissions, denied states and atomic rejection");
}

static void test_cache(void) {
    lonk_mem_ctx c;
    unsigned char x;
    lonk_mem_init(&c);
    queries = 0;
    assert(c.cache_enabled && !c.allow_writes);
    for (int i = 0; i < 32; ++i)
        assert(lonk_mem_read(&c, (uintptr_t)page[i], &x, 1));
    for (int i = 0; i < 32; ++i)
        assert(lonk_mem_read(&c, (uintptr_t)page[i] + 7, &x, 1));
    assert(c.stats.cache_hits == 32 && c.stats.cache_misses == 32 && queries == 32);
    assert(lonk_mem_read(&c, (uintptr_t)page[32], &x, 1));
    assert(lonk_mem_read(&c, (uintptr_t)page[0], &x, 1));
    assert(c.stats.svc_calls == 34 && queries == 34 && c.count == 32);
    lonk_mem_invalidate(&c);
    const lonk_mem_region empty[32] = {0};
    assert(c.count == 0 && !memcmp(c.regions, empty, sizeof(empty)));
    maps[0].perm = 0;
    assert(!lonk_mem_read(&c, (uintptr_t)page[0], &x, 1) && queries == 35);
    maps[0].perm = 3;
    for (int enabled = 0; enabled < 2; ++enabled) {
        lonk_mem_init(&c);
        c.cache_enabled = enabled;
        queries = 0;
        for (int i = 0; i < 100; ++i)
            assert(lonk_mem_read(&c, (uintptr_t)page[0], &x, 1));
        assert(queries == (enabled ? 1u : 100u) && c.stats.svc_calls == queries);
        assert(c.stats.cache_misses == queries && c.stats.cache_hits == 100 - queries);
    }
    puts("PASS 32-region eviction, invalidation and SVC counts (100 uncached, 1 cached)");
}

#endif
#define PARSE(s) lonk_config_parse(s, sizeof(s) - 1)
static void defaults(lonk_switch_config c) {
    assert(!c.mode && c.auto_spawn && !c.preset && !c.enable_chords);
    assert(c.mem_cache && c.log_to_sd && c.max_log_kb == 256);
}

static void test_config(void) {
    defaults(lonk_config_parse(NULL, 0));
    defaults(PARSE("mode=observe\npreset=buddy"));
    defaults(PARSE("mode=full\nmode=bad\npreset=x\nauto_spawn=00\nenable_chords=-1\n"
                   "max_log_kb=999999999999999\nmem_cache=2\nlog_to_sd=0x0"));
    defaults(PARSE("mode=full\0\nenable_chords=1"));
    lonk_switch_config c = PARSE(" ; mode=observe\n# ignored\r\n mode = follow # test\n"
        "auto_spawn=0\npreset = nemesis ; x\n\tenable_chords=1\nmem_cache=0\n"
        "bad\nunused=xyz\nlog_to_sd=0\nmax_log_kb=4096");
    assert(c.mode == 1 && !c.auto_spawn && c.preset == 3 && c.enable_chords);
    assert(!c.mem_cache && !c.log_to_sd && c.max_log_kb == 4096);
    assert(PARSE("mode=full").mode == 2 && PARSE("preset=duel").preset == 2);
    assert(PARSE("preset=fight").preset == 1);
    char big[LONK_INI_MAX + 1];
    memset(big, ' ', sizeof(big));
    memcpy(big, "mode=full", 9);
    memcpy(big + 320, "\nmem_cache=0", 12);
    c = lonk_config_parse(big, 332);
    assert(!c.mode && !c.mem_cache);
    defaults(lonk_config_parse(big, sizeof(big)));
    puts("PASS bounded INI, defaults, modes, presets and invalid input");
}

int main(void) {
#if LONK_MEM_BOUNDS_ONLY
    test_bounds();
#else
    for (int i = 0; i < 34; ++i)
        maps[i] = (lonk_mem_region){(uintptr_t)page[i], 16, 5, 3};
    test_access();
    test_cache();
#endif
    test_config();
}
