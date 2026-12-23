#pragma once
#include "../../src/lonk_guest_core.h"
#include <cstring>

namespace v143 {
constexpr size_t text_end = 0x2bb9c00, ro_start = 0x2bba000, ro_size = 0x9ae454;
constexpr size_t data_start = 0x3569000, partial_relro_end = 0x398b000;
constexpr size_t relro_end = 0x398d000, image_end = 0x3adf000;
constexpr size_t page_up(size_t n) { return (n + 4095) & ~size_t(4095); }
static_assert(page_up(text_end) == ro_start && page_up(ro_start + ro_size) == data_start);
static_assert(data_start + 0x4bcd60 + 0xb92a0 == image_end);
static_assert(text_end == LONK_V143_MAIN_TEXT_END);
static_assert(image_end == LONK_V143_MAIN_IMAGE_END);

struct Site { size_t offset; uint32_t words[4]; };
constexpr Site HOOK_PROFILE_2DAB68{0x2dab68, {0xf9400268, 0xaa1303e0, 0xf9407508, 0xd63f0100}};
constexpr Site HOOK_PROFILE_2DABB8{0x2dabb8, {0x94a37236, 0x39476a68, 0x52800069, 0x6a28013f}};

inline bool signature(uintptr_t base, const Site &site) {
    return base && base <= UINTPTR_MAX - image_end && site.offset <= text_end - sizeof(site.words) &&
        !std::memcmp(reinterpret_cast<const void *>(base + site.offset), site.words, sizeof(site.words));
}

struct Mapping { uintptr_t start; size_t size; uint32_t type, perm; };

inline bool build_id(uintptr_t base, lonk_image_info &img) {
    // NSO headers aren't mapped. Require the unique GNU note at stock .rodata's end.
    constexpr uint32_t note[] = {4, 20, 3, 0x00554e47};
    constexpr char expected[] = LONK_V143_MAIN_BUILD_ID_HEX;
    constexpr char hex[] = "0123456789abcdef";
    static_assert(sizeof(expected) == 2 * sizeof(img.build_id) + 1);
    const auto *ro = reinterpret_cast<const uint8_t *>(base + ro_start);
    constexpr size_t last = ro_size - sizeof(note) - sizeof(img.build_id);
    if (std::memcmp(ro + last, note, sizeof(note))) return false;
    const auto *id = ro + last + sizeof(note);
    for (size_t j = 0; j < sizeof(img.build_id); ++j)
        if (hex[id[j] >> 4] != expected[2*j] || hex[id[j] & 15] != expected[2*j+1])
            return false;
    for (size_t i = 0; i < last; i += 4)
        if (ro[i] == 4 && !std::memcmp(ro + i, note, sizeof(note))) return false;
    img = {base, text_end, image_end, {}, 1};
    std::memcpy(img.build_id, id, sizeof(img.build_id));
    return true;
}

// Query by address, never by module ordinal or MOD0 name. Only read the note
// after proving the complete mapped extent, including RELRO and final BSS.
template<class Query, class Log>
bool discover(Query query, Log log, lonk_image_info &img) {
    img = {};
    uintptr_t cursor = 0;
    for (unsigned count = 0; count < 65536; ++count) {
        Mapping rx{};
        if (!query(cursor, rx) || rx.start != cursor || !rx.size ||
            rx.size > UINTPTR_MAX - cursor) break;
        const auto base = cursor;
        cursor += rx.size;
        if (!base || (base & 4095) || base > UINTPTR_MAX - image_end ||
            rx.type != 3 || rx.perm != 5 || rx.size != ro_start) continue;
        auto read_only = [](const Mapping &m) {
            return m.perm == 1 && (m.type == 3 || m.type == 4 || m.type == 0x14);
        };
        // INIT can run before, during or after main's RELRO protection.
        Mapping ro{}, next{};
        if (!query(base + ro_start, ro) || ro.start != base + ro_start ||
            !read_only(ro) || ro.size > relro_end - ro_start) continue;
        size_t edge = ro_start + ro.size;
        if (edge != data_start && edge != partial_relro_end && edge != relro_end) continue;
        log("RX", rx);
        log(edge == data_start ? "R" : "R+RELRO", ro);
        while (edge < image_end) {
            if (!query(base + edge, next) || next.start != base + edge ||
                !next.size || (next.size & 4095) || next.size > image_end - edge) break;
            if (edge == data_start && read_only(next)) {
                if (next.size != partial_relro_end - edge && next.size != relro_end - edge) break;
                log("RELRO", next);
            } else {
                if (next.type != 4 || next.perm != 3) break;
                log("RW", next);
            }
            edge += next.size;
        }
        if (edge == image_end && build_id(base, img)) return true;
    }
    return false;
}

// Only a single direct B is allowed. No far veneers, scratch register or
// overwrite of a second instruction. Also check every return branch.
inline bool branch(uintptr_t pc, uintptr_t target, uint32_t &word) {
    if ((pc | target) & 3) return false;
    if (target >= pc ? target - pc >= 0x8000000 : pc - target > 0x8000000) return false;
    word = 0x14000000u | (uint32_t((target - pc) >> 2) & 0x03ffffff);
    return true;
}

inline bool relocate_call(uintptr_t pc, uintptr_t exit_pc, uint32_t &word) {
    constexpr auto bl = HOOK_PROFILE_2DABB8.words[0];
    static_assert((bl >> 26) == 0x25 && !(bl & (1u << 25)));
    constexpr auto offset = (bl & 0x03ffffff) * 4;
    static_assert(HOOK_PROFILE_2DABB8.offset + offset < text_end);
    return pc <= UINTPTR_MAX - offset && branch(exit_pc, pc + offset, word);
}
struct Resume {
    uint32_t first, jump;
    uint64_t link;
};
static_assert(sizeof(Resume) == 16);

inline bool resume_code(uintptr_t base, uintptr_t exit_pc, const Site &site, Resume &out) {
    if (base > UINTPTR_MAX - image_end || exit_pc > UINTPTR_MAX - 4 || (exit_pc & 7)) return false;
    const uintptr_t pc = base + site.offset;
    if (site.offset == HOOK_PROFILE_2DAB68.offset) {
        out = {HOOK_PROFILE_2DAB68.words[0], 0, 0}; // ldr x8, [x19]
        return branch(exit_pc + 4, pc + 4, out.jump);
    }
    if (site.offset != HOOK_PROFILE_2DABB8.offset) return false;
    // Reproduce BL exactly: load LR from the literal at +8, then B to the
    // original callee. Its RET goes directly to the original caller's PC+4.
    out = {0x5800005e, 0, pc + 4};
    return relocate_call(pc, exit_pc + 4, out.jump);
}
} // namespace v143
