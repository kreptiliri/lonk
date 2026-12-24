// Run the actual adapter against synthetic mapped memory. The branch is
// inspected as data. Never execute the emulated game or the AArch64 probe.
#include <cassert>
#include <cstdlib>
#include <string>
#include "../src/hook_v143.cpp"
#include "mappings.hpp"
#include "mem_safe.h"

alignas(4096) static unsigned char module[v143::image_end];
static const auto base = reinterpret_cast<uintptr_t>(module);
static std::string output;
static unsigned setups;

static auto maps = fixture::mappings(base, fixture::layouts[0], false);

#if LONK_MEM_BOUNDS_ONLY
static unsigned queries, info_calls, fail_info, fail_local;
static bool expect_stack;
static uintptr_t live_stack;
static constexpr u64 alias_base = 0x1000000, heap_base = 0x2000000, stack_base = 0x3000000;
static constexpr u64 range_size = 0x10000;
Result svcGetInfo(u64 *out, u32 id, Handle handle, u64 sub) {
    ++info_calls;
    assert(handle == CUR_PROCESS_HANDLE && !sub);
    if (id == fail_info) return 1;
    switch (id) {
        case 2: *out = alias_base; break;
        case 4: *out = heap_base; break;
        case 14: *out = stack_base; break;
        case 3: case 5: case 15: *out = range_size; break;
        default: assert(false);
    }
    if (fail_info == 16 && id == 4) *out = 0;
    if (fail_info == 17 && id == 5) *out = 0;
    if (fail_info == 18 && id == 14) *out = UINT64_MAX;
    return 0;
}
#endif

int svcQueryMemory(MemoryInfo *m, u32 *, uintptr_t addr) {
#if LONK_MEM_BOUNDS_ONLY
    ++queries;
    if (addr == reinterpret_cast<uintptr_t>(&memory)) {
        *m = {addr, sizeof memory, 4, 3};
        expect_stack = fail_local != 1;
        return fail_local == 1;
    }
    if (expect_stack) {
        expect_stack = false;
        live_stack = addr & ~uintptr_t(4095);
        *m = {live_stack, 4096, 0x0b, 3};
        return fail_local == 2;
    }
#endif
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
#if LONK_GUEST_ALLOW_ACTIVE
static unsigned mounts, opens, closes, commands;
static std::string history = "stale\n";
static bool missing;
namespace nn::fs {
Result MountSdCard(const char *) { ++mounts; return 0; }
Result OpenFile(FileHandle *, const char *, int) {
    ++opens;
    if (opens == 1) return missing ? 0x202 : 0x402;
    return 0;
}
Result GetFileSize(long *size, FileHandle) {
    *size = !missing && opens == 3 ? -1 : long(history.size());
    return !missing && opens == 2;
}
Result ReadFile(FileHandle, long offset, void *out, unsigned long n) {
    assert(offset >= 0 && offset + n <= history.size());
    std::memcpy(out, history.data() + offset, n);
    return 0;
}
void CloseFile(FileHandle) { ++closes; }
}
extern "C" int lonk_guest_command(const char *line) {
    assert(!std::strcmp(line, "fresh"));
    ++commands;
    return 1;
}
extern "C" const char *lonk_guest_status_line() { return "mock"; }
extern "C" void lonk_guest_tick(uint64_t frame, uint32_t held, uint32_t pressed) {
    if (frame == 10 || frame == 18) assert(held == LONK_BTN_INVALID && !pressed);
    if (frame == 11 || frame == 19)
        assert(held == (LONK_BTN_L | LONK_BTN_R | LONK_BTN_DUP) && !pressed);
    if (frame == 15) assert(pressed == held && pressed);
}
#endif
static bool reject;
static u64 ticks, thread = 1;
u64 svcGetSystemTick() { return ticks += 320000; }
extern "C" u64 lonk_mock_thread_id() { return thread; }
extern "C" int lonk_guest_init(const lonk_image_info *img, const lonk_platform_ops *ops,
                                const lonk_guest_config *cfg) {
#if LONK_GUEST_ALLOW_ACTIVE
    assert(img->base == base && ops->write_bytes && memory.allow_writes);
    assert(cfg->mode == LONK_GUEST_FULL && cfg->enable_chords);
#else
    assert(img->base == base && !ops->write_bytes && ops->read_bytes == lonk_mem_read);
    assert(!memory.allow_writes && cfg->mode == LONK_GUEST_OBSERVE && !cfg->enable_chords);
#endif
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
#ifdef LONK_PROFILE_CANARY
    assert(output.starts_with("LONK_PROFILE=canary\n"));
#else
#if LONK_GUEST_ALLOW_ACTIVE
    missing = std::getenv("LONK_TEST_MISSING") != nullptr;
    if (missing) history.clear();
    std::string marker = "LONK_PROFILE=full-recomp";
#else
    std::string marker = "LONK_PROFILE=observe";
    if (site.offset == 0x2dabb8) marker += "-2dabb8";
    if (LONK_MEM_BOUNDS_ONLY) marker += "-recomp";
#endif
    assert(output.starts_with(marker + "\n"));
#endif
    std::memcpy(module + site.offset, site.words, sizeof site.words);
#if LONK_MEM_BOUNDS_ONLY
    memory = {};
    auto refuse_bounds = [](const char *reason) {
        output.clear();
        exl_main(nullptr, nullptr);
        assert(!setups && v143::signature(base, site));
        assert(output.find(reason) != std::string::npos && !memory.count);
    };
    for (auto id : {2, 3, 4, 5, 14, 15, 16, 17, 18}) {
        fail_info = id;
        refuse_bounds("svcGetInfo");
    }
    fail_info = 0;
    for (auto local : {1, 2}) {
        fail_local = local;
        refuse_bounds("subsdk9 or nnMain");
    }
    fail_local = 0;
    // Split RW into more than 32 valid mappings.
    for (unsigned i = 0; i < LONK_MEM_REGIONS; ++i) {
        auto &tail = maps.back();
        auto rest = tail;
        tail.size = 4096;
        rest.start += 4096;
        rest.size -= 4096;
        maps.push_back(rest);
    }
    refuse_bounds("main bounds table full");
#endif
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
#if LONK_MEM_BOUNDS_ONLY
        // Earlier RX and R look valid, but the next region is unmapped.
        maps[1].size = v143::ro_start;
        maps[2] = {4096 + v143::ro_start, v143::data_start - v143::ro_start, 3, 1};
        maps.insert(maps.begin() + 3, {4096 + v143::data_start, base - 4096 - v143::data_start, 0, 0});
#endif
        exl_main(nullptr, nullptr);
        assert((output.find("RELRO") != std::string::npos) == (layout.edge != v143::data_start));
        assert((output.find(" R+RELRO ") != std::string::npos) ==
               (!layout.split && layout.edge != v143::data_start));
#ifdef LONK_PROFILE_CANARY
        assert(!setups && v143::signature(base, site) && output.find("LONK_CANARY_OK") != std::string::npos);
        check_guest();
#else
        assert(setups == 1 && output.find(LONK_GUEST_ALLOW_ACTIVE ? "LONK_ACTIVE_OK" : "LONK_OBSERVE_OK") != std::string::npos);
#if LONK_MEM_BOUNDS_ONLY
        assert(output.find("Lonk registered bounds=" + std::to_string(memory.count)) != std::string::npos);
        size_t index = 0;
        auto expect = [&](v143::Mapping m) {
            assert(index < memory.count);
            const auto &r = memory.regions[index++];
            assert(r.base == m.start && r.size == m.size && r.state == m.type && r.perm == m.perm);
        };
        for (const auto &m : maps) if (m.start >= base) expect(m);
        expect({alias_base, range_size, 2, 3});
        expect({heap_base, range_size, 5, 3});
        expect({stack_base, range_size, 0x0b, 3});
        expect({reinterpret_cast<uintptr_t>(&memory), sizeof memory, 4, 3});
        expect({live_stack, 4096, 0x0b, 3});
        assert(index == memory.count);
#endif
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
#if LONK_MEM_BOUNDS_ONLY
    queries = info_calls = 0;
    const auto registered = memory.count;
#endif
    for (int i = 1; i <= 120; ++i) {
        if (i == 10) {
            assert(edge.armed);
            thread = 2;
        }
#if LONK_GUEST_ALLOW_ACTIVE
        if (i == (missing ? 8 : 45)) history += "fresh\n";
#endif
        float value = float(i);
        std::memcpy(module + 0x71ec, &value, sizeof value);
        if (i == 10 || i == 15) store_ptr(0x9114, 0x16000);
        if (i == 14) store_ptr(0x9114, 0);
        if (i == 18 || i == 19) module[0x9178] = i == 19;
        lonk_probe_tick();
        if (i == 10) assert(!edge.armed && !stats.edges && !stats.pad_valid);
        if (i == 18 || i == 19) {
            assert(stats.pad_valid == (i == 19));
            assert(stats.prev_held == (LONK_BTN_L | LONK_BTN_R | LONK_BTN_DUP));
            assert(stats.edges == 1);
        }
        if (i == 30) assert(output.find("frame=30 state=held ready_to_held=1") != std::string::npos);
        if (i == 32) assert(output.find("frame=32 state=ready ready_to_held=1 held_to_ready=2 "
                                        "ready_same_ptr_cycles=1") != std::string::npos);
    }
#if LONK_GUEST_ALLOW_ACTIVE
    assert(mounts == 1 && opens > 4 && closes == opens - 1 && commands == 1);
    std::puts("PASS SD attachment, command cursor and interrupted pad samples");
#endif
    assert(stats.frame == 120 && stats.changes == 1 && dropped == 1);
    assert(stats.ready == 115 && stats.held == 4 && stats.rejected == 1);
    assert(stats.advances == 116 && stats.no_clock == 1 && stats.edges == 1);
    assert(stats.min_ns == 16666666 && stats.max_ns == 16666667);
    assert(stats.ready_to_held == 2 && stats.held_to_ready == 3 && stats.ready_same_ptr_cycles == 1);
    assert(stats.last_ns == 16666667);
    assert(output.find("thread_changes=1 min_ns=16666666 max_ns=16666667 last_ns=16666667") != std::string::npos);
    assert(!memory.stats.writes && memory.stats.cache_hits);
#if LONK_MEM_BOUNDS_ONLY
    assert(!queries && !info_calls && !memory.stats.svc_calls && memory.count == registered);
    std::puts("PASS recomp DT_INIT bounds, required ranges, failed queries and zero probe queries");
#else
    assert(memory.stats.cache_misses && memory.stats.svc_calls);
#endif
    assert(output.find("player_delta=1 ") != std::string::npos && output.find("edges=1") != std::string::npos);
    thread = 0;
    lonk_probe_tick();
    assert(dropped == 2 && !edge.armed && !stats.pad_valid);
    std::printf("PASS @%x conflict refusal, one-word installation, thread reset, timing and same-pointer transitions\n",
                unsigned(site.offset));
#endif
}
