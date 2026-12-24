#include <common.hpp>
#include "image_v143.hpp"
#include <cstdio>
#include <cstring>

#if (defined(LONK_PROFILE_CANARY) + defined(LONK_PROFILE_OBSERVE_2DAB68) + defined(LONK_PROFILE_OBSERVE_2DABB8)) != 1
#error Select exactly one verified Lonk profile
#endif
#if defined(LONK_PROFILE_CANARY) && LONK_MEM_BOUNDS_ONLY
#error The canary has no bounds-only observer
#endif
#if LONK_GUEST_ALLOW_ACTIVE
#error Switch probes must use the observe-only core
#endif
#ifndef LONK_PROFILE_CANARY
#include <lib/util/sys/rw_pages.hpp>
#include "pad_v143.h"
#include <atomic>
#include <cmath>
extern "C" void lonk_probe();
extern "C" char lonk_resume[];
#ifdef LONK_SWITCH_MOCK_SVC
extern "C" u64 lonk_mock_thread_id();
#endif
#endif

namespace {
#ifdef LONK_PROFILE_OBSERVE_2DABB8
constexpr auto site = v143::HOOK_PROFILE_2DABB8;
#else
constexpr auto site = v143::HOOK_PROFILE_2DAB68;
#endif
lonk_image_info image;
volatile char ring[8192];
size_t cursor;

void log_bytes(void *, int, const char *msg, size_t n) {
    if (!msg || !n) return;
    char line[768];
    if (n >= sizeof line) n = sizeof line - 1;
    std::memcpy(line, msg, n);
    if (line[n - 1] != '\n') line[n++] = '\n';
    for (size_t i = 0; i < n; ++i) ring[cursor++ % sizeof ring] = line[i];
    svcOutputDebugString(line, n);
}
void report(const char *msg) { log_bytes(nullptr, 0, msg, std::strlen(msg)); }

bool query(uintptr_t address, v143::Mapping &out) {
    MemoryInfo m{};
    u32 page;
    if (svcQueryMemory(&m, &page, address)) return false;
    out = {m.addr, m.size, m.type & 255u, m.perm};
    return true;
}

void segment(const char *name, v143::Mapping m) {
    char line[112];
    std::snprintf(line, sizeof line, "Lonk main candidate %s [%#llx,%#llx)", name,
                  (unsigned long long)m.start, (unsigned long long)(m.start + m.size));
    report(line);
}

#ifndef LONK_PROFILE_CANARY
lonk_mem_ctx memory;
#if LONK_MEM_BOUNDS_ONLY
// discover logs each candidate starting with RX, even if its build ID later fails.
// Publish only the winning candidate and only after all required bounds succeed.
bool discover_bounds() {
    lonk_mem_ctx bounds{};
    bool complete = false;
    auto collect = [&](const char *name, v143::Mapping m) {
        segment(name, m);
        if (m.perm == 5) {
            lonk_mem_init(&bounds);
            complete = true;
        }
        complete = complete && lonk_mem_add_region(&bounds, m.start, m.size, m.type, m.perm);
    };
    if (!v143::discover(query, collect, image)) {
        report("Lonk disabled: main bounds or build ID mismatch");
        return false;
    }
    if (!complete) {
        report("Lonk disabled: main bounds table full");
        return false;
    }
    auto range = [&](u32 id, u32 state) {
        u64 start = 0, size = 0;
        return !svcGetInfo(&start, id, CUR_PROCESS_HANDLE, 0) &&
               !svcGetInfo(&size, id + 1, CUR_PROCESS_HANDLE, 0) &&
               lonk_mem_add_region(&bounds, start, size, state, LONK_MEM_PERM_R | LONK_MEM_PERM_W);
    };
    if (!range(2, 0x02) || !range(4, 0x05) || !range(14, 0x0b)) {
        report("Lonk disabled: svcGetInfo alias, heap or stack bounds unavailable");
        return false;
    }
    auto local = [&](uintptr_t address) {
        v143::Mapping m{};
        return query(address, m) && m.start <= address && address - m.start < m.size &&
               m.perm == (LONK_MEM_PERM_R | LONK_MEM_PERM_W) &&
               lonk_mem_add_region(&bounds, m.start, m.size, m.type, m.perm);
    };
    volatile uintptr_t stack_probe = 0;
    if (!local(reinterpret_cast<uintptr_t>(&memory)) ||
        !local(reinterpret_cast<uintptr_t>(&stack_probe))) {
        report("Lonk disabled: subsdk9 or nnMain stack bounds unavailable");
        return false;
    }
    memory = bounds;
    char line[64];
    std::snprintf(line, sizeof line, "Lonk registered bounds=%zu", memory.count);
    report(line);
    return true;
}
#endif
lonk_pad_edge_state edge;
std::atomic_flag ticking = ATOMIC_FLAG_INIT;
std::atomic<unsigned> dropped{};
using Counter = unsigned long long;
struct {
    Counter frame, tid, changes, ready, held, rejected, scene_changes, worlds;
    Counter previous_start, last_ns, min_ns, max_ns, advances, stalls, rewinds, no_clock;
    Counter ready_to_held, held_to_ready, ready_same_ptr_cycles;
    bool was_valid, was_ready, pending_cycle;
    Counter pad_rejects, edges;
    uintptr_t scene, player;
    uint32_t world;
    float clock;
    bool clock_valid;
} stats;

uint64_t now_ns(void *) {
    const uint64_t ticks = svcGetSystemTick();
    return ticks / 192 * 10000 + ticks % 192 * 10000 / 192;
}

// Measure the player's slot clock independently of callback count/readiness.
bool player_clock(uintptr_t actor, float &value) {
    constexpr unsigned offsets[] = {0x228, 0x40, 0x18, 0x18, 0x20, 0};
    for (auto offset : offsets)
        if (!actor || actor > UINTPTR_MAX - offset ||
            !lonk_mem_read(&memory, actor + offset, &actor, sizeof actor)) return false;
    return actor && actor <= UINTPTR_MAX - 0x1ec &&
           lonk_mem_read(&memory, actor + 0x1ec, &value, sizeof value) &&
           std::isfinite(value) && value >= 0;
}

void sample(u64 tid) {
    auto &s = stats;
    const Counter start = now_ns(nullptr);
    const bool thread_changed = s.frame && s.tid != tid;
    if (s.frame) {
        const Counter dt = start - s.previous_start;
        s.last_ns = dt;
        if (s.frame == 1 || dt < s.min_ns) s.min_ns = dt;
        if (dt > s.max_ns) s.max_ns = dt;
        if (thread_changed) {
            ++s.changes;
            lonk_pad_edge_reset(&edge);
        }
    }
    s.previous_start = start;
    s.tid = tid;
    lonk_mem_invalidate(&memory);
    lonk_obs_snapshot obs{};
    const bool valid = lonk_guest_observe_tick(++s.frame, &obs) && obs.scene && obs.player;
    const bool transition = obs.scene != s.scene || obs.world_gen != s.world || obs.player != s.player;
    if (transition) {
        s.scene_changes += obs.scene != s.scene;
        s.worlds += obs.world_gen != s.world;
        s.world = obs.world_gen;
        s.scene = obs.scene;
        s.player = obs.player;
        s.clock_valid = false;
        lonk_pad_edge_reset(&edge);
        lonk_mem_invalidate(&memory);
    }
    const bool ready = valid && obs.world_ready && !obs.paused_or_menu;
    // Only uninterrupted ready -> held -> ready samples with the same
    // scene, player and generation count as a same-pointer cycle.
    const bool state_changed = valid != s.was_valid || ready != s.was_ready;
    if (!valid || transition) s.pending_cycle = false;
    if (valid && s.was_valid && ready != s.was_ready) {
        if (ready) {
            ++s.held_to_ready;
            s.ready_same_ptr_cycles += s.pending_cycle;
            s.pending_cycle = false;
        } else {
            ++s.ready_to_held;
            s.pending_cycle = !transition;
        }
    }
    s.was_valid = valid;
    s.was_ready = ready;
    if (!valid) ++s.rejected;
    else if (ready) ++s.ready;
    else ++s.held;

    float clock = 0, delta = 0;
    const bool have_clock = valid && player_clock(obs.player, clock);
    const bool comparable = have_clock && s.clock_valid;
    if (comparable) {
        delta = clock - s.clock;
        if (delta > 0) ++s.advances;
        else if (delta == 0) ++s.stalls;
        else ++s.rewinds;
    }
    s.no_clock += !have_clock;
    s.clock = clock;
    s.clock_valid = have_clock;

    lonk_pad_sample pad{};
    const bool pad_ok = lonk_pad_read(&memory, image.base, &pad);
    s.pad_rejects += !pad_ok;
    s.edges += lonk_pad_edge(&edge, ready && pad_ok ? &pad : nullptr, s.world,
                             LONK_BTN_L | LONK_BTN_R | LONK_BTN_DUP);
    if (s.frame == 1 || s.frame % 120 == 0 || transition || state_changed || thread_changed) {
        const auto &m = memory.stats;
        char line[512];
        std::snprintf(line, sizeof line,
            "Lonk @%x frame=%llu tid=%llu thread_changes=%llu min_ns=%llu max_ns=%llu last_ns=%llu "
            "dropped=%u scene=%#llx player=%#llx gen=%u scene_changes=%llu worlds=%llu "
            "ready=%llu held=%llu rejected=%llu",
            unsigned(site.offset), s.frame, s.tid, s.changes, s.min_ns, s.max_ns, s.last_ns, dropped.load(),
            Counter(s.scene), Counter(s.player), s.world, s.scene_changes, s.worlds,
            s.ready, s.held, s.rejected);
        report(line);
        std::snprintf(line, sizeof line,
            "Lonk frame=%llu state=%s ready_to_held=%llu held_to_ready=%llu ready_same_ptr_cycles=%llu",
            s.frame, !valid ? "rejected" : ready ? "ready" : "held",
            s.ready_to_held, s.held_to_ready, s.ready_same_ptr_cycles);
        report(line);
        std::snprintf(line, sizeof line,
            "Lonk frame=%llu delta_valid=%d player_delta=%.6g advance=%llu stall=%llu "
            "rewind=%llu no_clock=%llu pad=%d sead=%x held_mask=%x pad_rejects=%llu edges=%llu "
            "svc_calls=%llu hits=%llu misses=%llu rejected_reads=%llu writes=%llu",
            s.frame, int(comparable), double(delta), s.advances, s.stalls, s.rewinds, s.no_clock,
            int(pad_ok), pad.sead_hold, pad.held, s.pad_rejects, s.edges,
            Counter(m.svc_calls), Counter(m.cache_hits), Counter(m.cache_misses),
            Counter(m.rejected_reads), Counter(m.writes));
        report(line);
    }
}

extern "C" void lonk_probe_tick() {
    if (ticking.test_and_set(std::memory_order_acquire)) {
        ++dropped;
        return;
    }
#if defined(LONK_SWITCH_MOCK_SVC)
    const u64 tid = lonk_mock_thread_id();
#elif defined(__aarch64__)
    uint64_t tid = 0;
    __asm__ volatile("mrs %0, tpidrro_el0" : "=r"(tid));
#else
#error The observer requires AArch64 thread-local storage
#endif
    if (!tid) {
        ++dropped;
        lonk_pad_edge_reset(&edge);
    } else sample(tid);
    ticking.clear(std::memory_order_release);
}

bool install() {
    const uintptr_t pc = image.base + site.offset;
    const uintptr_t entry = reinterpret_cast<uintptr_t>(&lonk_probe);
    const uintptr_t resume = reinterpret_cast<uintptr_t>(lonk_resume);
    uint32_t jump;
    v143::Resume code{};
    if (!v143::branch(pc, entry, jump) || !v143::resume_code(image.base, resume, site, code))
        return false;
    virtmemSetup();
    {
        // RwPages rounds the length independently of the start address.
        const uintptr_t page = resume & ~uintptr_t(4095);
        exl::util::RwPages tail(page, v143::page_up(resume - page + sizeof code));
        std::memcpy(reinterpret_cast<void *>(tail.GetRw() + resume - page), &code, sizeof code);
    } // destructor flushes data, invalidates RX and removes the temporary alias
    exl::util::RwPages target(pc, sizeof jump);
    if (!v143::signature(image.base, site)) return false;
    *reinterpret_cast<volatile uint32_t *>(target.GetRw()) = jump;
    return true;
}
#endif
} // namespace

extern "C" void exl_main(void *, void *) {
#if defined(LONK_PROFILE_CANARY)
    static constexpr char profile[] = "LONK_PROFILE=canary";
#elif LONK_MEM_BOUNDS_ONLY && defined(LONK_PROFILE_OBSERVE_2DABB8)
    static constexpr char profile[] = "LONK_PROFILE=observe-2dabb8-recomp";
#elif LONK_MEM_BOUNDS_ONLY
    static constexpr char profile[] = "LONK_PROFILE=observe-recomp";
#elif defined(LONK_PROFILE_OBSERVE_2DABB8)
    static constexpr char profile[] = "LONK_PROFILE=observe-2dabb8";
#else
    static constexpr char profile[] = "LONK_PROFILE=observe";
#endif
    // Keep the NUL-terminated profile marker in .rodata for packaging.
    svcOutputDebugString(profile, sizeof profile - 1);
    svcOutputDebugString("\n", 1);
#if LONK_MEM_BOUNDS_ONLY
    if (!discover_bounds()) return;
#else
    if (!v143::discover(query, segment, image)) {
        report("Lonk disabled: main bounds or build ID mismatch");
        return;
    }
#endif
    if (!v143::signature(image.base, site)) {
        report("Lonk disabled: site signature mismatch");
        return;
    }
#ifdef LONK_PROFILE_CANARY
    report("LONK_CANARY_OK");
#else
#if !LONK_MEM_BOUNDS_ONLY
    lonk_mem_init(&memory);
#endif
    memory.allow_writes = 0;
    lonk_guest_config guest{};
    guest.mode = LONK_GUEST_OBSERVE;
    lonk_platform_ops ops{};
    ops.read_bytes = lonk_mem_read;
    ops.write_bytes = nullptr;
    ops.monotonic_ns = now_ns;
    ops.log_bytes = log_bytes;
    ops.mem_invalidate = lonk_mem_invalidate;
    ops.ctx = &memory;
    if (lonk_guest_init(&image, &ops, &guest) != 1) {
        report("Lonk disabled: guest initialization refused");
        return;
    }
    report(install() ? "LONK_OBSERVE_OK" : "Lonk disabled: branch range or site conflict");
#endif
}

extern "C" NORETURN void exl_exception_entry() {
    __builtin_trap();
}
