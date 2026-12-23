// Run the actual adapter against synthetic mapped memory. The branch is
// inspected as data. Never execute the emulated game or the AArch64 probe.
#include <cassert>
#include <string>
#include "../src/hook_v143.cpp"
#include "mappings.hpp"
#include "mem_safe.h"

alignas(4096) static unsigned char module[v143::image_end];
static const auto base = reinterpret_cast<uintptr_t>(module);
static std::string output;
static unsigned setups;

static auto maps = fixture::mappings(base, fixture::layouts[0], false);

int svcQueryMemory(MemoryInfo *m, u32 *, uintptr_t addr) {
    v143::Mapping region{};
    if (!fixture::containing(maps, addr, region)) return 1;
    *m = {region.start, region.size, region.type, region.perm};
    return 0;
}
extern "C" int lonk_mock_query_memory(uintptr_t addr, lonk_mem_region *out) {
    MemoryInfo m{};
    if (svcQueryMemory(&m, nullptr, addr)) return 0;
    *out = {m.addr, m.size, m.type, m.perm};
    return 1;
}
void svcOutputDebugString(const char *msg, size_t len) { output.append(msg, len); }
void virtmemSetup() { ++setups; }
#ifndef LONK_PROFILE_CANARY
extern "C" {
void lonk_probe() {}
alignas(4096) char lonk_resume[4096];
}
static bool reject;
static u64 ticks, thread = 1;
u64 svcGetSystemTick() { return ticks += 320000; }
int svcGetThreadId(u64 *id, u32 handle) {
    assert(handle == CUR_THREAD_HANDLE);
    *id = thread;
    return !thread;
}
extern "C" int lonk_guest_init(const lonk_image_info *img, const lonk_platform_ops *ops,
                                const lonk_guest_config *cfg) {
    assert(img->base == base && !ops->write_bytes && ops->read_bytes == lonk_mem_read);
    assert(!memory.allow_writes && cfg->mode == LONK_GUEST_OBSERVE && !cfg->enable_chords);
    return !reject;
}
extern "C" int lonk_guest_observe_tick(uint64_t frame, lonk_obs_snapshot *obs) {
    if (frame == 1) lonk_probe_tick(); // nested callback must drop
    if (frame == 3) return 0;
    obs->scene = base + (frame < 4 ? 1 : 2);
    obs->world_gen = frame < 4 ? 1 : 2;
    obs->player = base + 0x1000;
    obs->world_ready = frame > 1;
    obs->paused_or_menu = (frame == 30 || frame == 31 || frame == 50);
    if (frame >= 51) ++obs->scene;
    return 1;
}
static void store_ptr(size_t off, uintptr_t addr) { std::memcpy(module + off, &addr, sizeof addr); }
#else
// Feed the canary's validated image directly to the real observe-only core.
// The production canary itself still has no guest, pad or hook dependencies.
static void check_guest() {
    constexpr uint32_t force[] = {0xa9bc7bfd, 0xa9015ff8, 0xa90257f6, 0xa9034ff4};
    constexpr uint32_t create[] = {0xa9ba7bfd, 0xa9016ffc, 0x910003fd, 0xa90267fa, 0xa9035ff8,
                                   0xa90457f6, 0xa9054ff4, 0xd10ac3ff, 0xf94037a9, 0x39438408};
    std::memcpy(module + 0x45ce70, force, sizeof force);
    std::memcpy(module + 0x599670, create, sizeof create);
    lonk_mem_ctx ctx{};
    lonk_mem_init(&ctx);
    lonk_platform_ops ops{};
    ops.read_bytes = lonk_mem_read;
    ops.ctx = &ctx;
    lonk_guest_config config{};
    config.mode = LONK_GUEST_OBSERVE;
    assert(lonk_guest_init(&image, &ops, &config) == 1 && !ctx.stats.writes);
    for (auto off : {0x45ce70, 0x599670}) {
        module[off] ^= 1;
        assert(!lonk_guest_init(&image, &ops, &config));
        module[off] ^= 1;
    }
}
#endif

int main() {
    using fixture::note;
    std::memcpy(module + v143::ro_start + v143::ro_size - sizeof note, note, sizeof note);
    exl_main(nullptr, nullptr);
    assert(!setups && output.find("site signature mismatch") != std::string::npos);
    std::memcpy(module + site.offset, site.words, sizeof site.words);
    for (auto layout : fixture::layouts) for (bool multi : {false, true}) {
        maps = fixture::mappings(base, layout, multi);
        const auto original = maps.back();
        auto refuse = [&] {
            output.clear();
            exl_main(nullptr, nullptr);
            assert(!setups && !image.base && v143::signature(base, site));
            assert(output.find("bounds or build ID mismatch") != std::string::npos);
        };
        const size_t first_rw = layout.split ? 6 : 5;
        maps[first_rw - 1].size -= 4096;
        maps[first_rw].start -= 4096;
        maps[first_rw].size += 4096;
        refuse();
        maps = fixture::mappings(base, layout, multi);
        maps.back().size += 4096;
        refuse();
        maps.back().size -= 8192;
        refuse();
        maps.back() = original;
        maps.back().start += 4096;
        maps.back().size -= 4096;
        refuse();
        maps.back() = original;
        maps.back().perm = 1;
        refuse();
        maps.back() = original;
        module[v143::ro_start + v143::ro_size - 1] ^= 1;
        refuse();
        module[v143::ro_start + v143::ro_size - 1] ^= 1;
#ifndef LONK_PROFILE_CANARY
        reject = true;
        exl_main(nullptr, nullptr);
        assert(!setups && v143::signature(base, site));
        reject = false;
#endif
        output.clear();
        exl_main(nullptr, nullptr);
        assert((output.find("RELRO") != std::string::npos) == (layout.edge != v143::data_start));
        assert((output.find(" R+RELRO ") != std::string::npos) ==
               (!layout.split && layout.edge != v143::data_start));
#ifdef LONK_PROFILE_CANARY
        assert(!setups && v143::signature(base, site) && output.find("LONK_CANARY_OK") != std::string::npos);
        check_guest();
#else
        assert(setups == 1 && output.find("LONK_OBSERVE_OK") != std::string::npos);
        assert(!v143::signature(base, site));
        assert(!std::memcmp(module + site.offset + 4, site.words + 1, 12));
        std::memcpy(module + site.offset, site.words, sizeof site.words);
        setups = 0;
#endif
    }
#ifdef LONK_PROFILE_CANARY
    std::puts("PASS canary -> real lonk_guest_init, 10 mapping layouts, refusal paths and zero hooks");
#else
    exl_main(nullptr, nullptr);
    assert(!v143::signature(base, site));
    assert(!std::memcmp(module + site.offset + 4, site.words + 1, 12));
    store_ptr(0x1228, base + 0x2000);
    store_ptr(0x2040, base + 0x3000);
    store_ptr(0x3018, base + 0x4000);
    store_ptr(0x4018, base + 0x5000);
    store_ptr(0x5020, base + 0x6000);
    store_ptr(0x6000, base + 0x7000);
    store_ptr(0x3ad8b30, base + 0x8000);
    store_ptr(0x80a0, base + 0x9000);
    store_ptr(0x9000, base + 0x394c210);
    module[0x9178] = 1;
    for (int i = 1; i <= 120; ++i) {
        if (i == 10) {
            assert(edge.armed);
            thread = 2;
        }
        float value = float(i);
        std::memcpy(module + 0x71ec, &value, sizeof value);
        if (i == 10 || i == 15) store_ptr(0x9114, 0x16000);
        if (i == 14) store_ptr(0x9114, 0);
        lonk_probe_tick();
        if (i == 10) assert(!edge.armed && !stats.edges);
        if (i == 30) assert(output.find("frame=30 state=held ready_to_held=1") != std::string::npos);
        if (i == 32) assert(output.find("frame=32 state=ready ready_to_held=1 held_to_ready=2 "
                                        "ready_same_ptr_cycles=1") != std::string::npos);
    }
    assert(stats.frame == 120 && stats.changes == 1 && dropped == 1);
    assert(stats.ready == 115 && stats.held == 4 && stats.rejected == 1);
    assert(stats.advances == 116 && stats.no_clock == 1 && stats.edges == 1);
    assert(stats.min_ns == 16666666 && stats.max_ns == 16666667);
    assert(stats.ready_to_held == 2 && stats.held_to_ready == 3 && stats.ready_same_ptr_cycles == 1);
    assert(stats.last_ns == 16666667);
    assert(output.find("thread_changes=1 min_ns=16666666 max_ns=16666667 last_ns=16666667") != std::string::npos);
    assert(!memory.stats.writes && memory.stats.cache_hits && memory.stats.cache_misses);
    assert(output.find("player_delta=1 ") != std::string::npos && output.find("edges=1") != std::string::npos);
    thread = 0;
    lonk_probe_tick();
    assert(dropped == 2 && !edge.armed);
    std::printf("PASS @%x conflict refusal, one-word installation, thread reset, timing and same-pointer transitions\n",
                unsigned(site.offset));
#endif
}
