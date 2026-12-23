#include "mem_safe.h"
#include "lonk_config.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static unsigned char page[34][16];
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
    for (int i = 0; i < 34; ++i)
        maps[i] = (lonk_mem_region){(uintptr_t)page[i], 16, 5, 3};
    test_access();
    test_cache();
    test_config();
}
