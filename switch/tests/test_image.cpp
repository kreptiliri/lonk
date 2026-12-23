#include "mappings.hpp"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <string>

using namespace v143;

static uintptr_t destination(uintptr_t pc, uint32_t b) {
    assert((b >> 26) == 5);
    int32_t imm = int32_t(b << 6) >> 6;
    return pc + int64_t(imm) * 4;
}

int main() {
    auto *mem = static_cast<unsigned char *>(std::aligned_alloc(4096, image_end));
    assert(mem);
    std::memset(mem, 0, image_end);
    const auto base = reinterpret_cast<uintptr_t>(mem);
    using fixture::note;
    auto *ro = mem + ro_start;
    auto *last = ro + ro_size - sizeof(note);
    for (auto layout : fixture::layouts) for (bool multi : {false, true}) {
        auto maps = fixture::mappings(base, layout, multi);
        auto query = [&](uintptr_t addr, Mapping &out) {
            return fixture::containing(maps, addr, out);
        };
        Mapping m{};
        assert(query(base + image_end - 1, m) && m.start == maps.back().start);
        lonk_image_info img{};
        std::string logs;
        auto scan = [&] {
            logs.clear();
            return discover(query, [&](const char *name, Mapping) { logs += name; logs += " "; }, img);
        };
        assert(!scan());
        std::memcpy(last, note, sizeof note);
        assert(scan() && img.has_build_id && img.base == base);
        std::string expected = layout.edge == data_start ? "RX R " :
                               layout.split ? "RX R RELRO " : "RX R+RELRO ";
        assert(logs == expected + (multi ? "RW RW RW " : "RW "));
        assert(img.text_end == 0x2bb9c00 && img.image_end == 0x3adf000);
        for (size_t i = 3; i < maps.size(); ++i) {
            auto old = maps[i];
            --maps[i].size;
            assert(!scan() && !img.base);
            maps[i] = old;
            maps[i].perm ^= 1;
            assert(!scan());
            maps[i] = old;
            ++maps[i].start;
            assert(!scan());
            maps[i] = old;
        }
        // Move only the R/RW boundary, retaining an exact image end.
        auto shifted = maps;
        const size_t first_rw = layout.split ? 6 : 5;
        shifted[first_rw - 1].size -= 4096;
        shifted[first_rw].start -= 4096;
        shifted[first_rw].size += 4096;
        maps.swap(shifted);
        assert(!scan());
        maps.swap(shifted);
        const auto tail = maps.back();
        for (size_t size : {size_t(0), tail.size - 4096, tail.size + 4096, SIZE_MAX}) {
            maps.back().size = size;
            assert(!scan());
        }
        maps.back() = tail;
        maps.back().type = 3;
        assert(!scan());
        maps.back() = tail;
        if (multi) {
            maps.insert(maps.end() - 1, {tail.start, 4096, 0, 0});
            maps.back().start += 4096;
            maps.back().size -= 4096;
            assert(!scan());
            maps.erase(maps.end() - 2);
            maps.back() = tail;
        }
        last[35] ^= 1;
        assert(!scan());
        last[35] ^= 1;
        std::memcpy(ro, note, sizeof note);
        assert(!scan());
        std::memset(ro, 0, sizeof note);
        std::memset(last, 0, sizeof note);
    }
    for (const auto &site : {HOOK_PROFILE_2DAB68, HOOK_PROFILE_2DABB8}) {
        std::memcpy(mem + site.offset, site.words, 16);
        assert(signature(base, site));
        for (int i = 0; i < 16; ++i) {
            mem[site.offset + i] ^= 1;
            assert(!signature(base, site));
            mem[site.offset + i] ^= 1;
        }
        Resume out{};
        const auto tail = base + image_end + 0x10000;
        assert(resume_code(base, tail, site, out));
        const auto pc = base + site.offset;
        if (site.offset == 0x2dab68) {
            assert(out.first == 0xf9400268 && destination(tail + 4, out.jump) == pc + 4);
        } else {
            assert(out.first == 0x5800005e && out.link == pc + 4);
            assert(destination(tail + 4, out.jump) == base + 0x2bb7490);
        }
        assert(!resume_code(base, base + 0x10000000, site, out));
    }
    uint32_t b;
    assert(branch(base, base + 0x7fffffc, b) && destination(base,b) == base + 0x7fffffc);
    assert(branch(base, base - 0x8000000, b) && destination(base,b) == base - 0x8000000);
    assert(!branch(base, base + 0x8000000, b) && !branch(base, base - 0x8000004, b));
    assert(!branch(base, base + 2, b));
    std::free(mem);
    std::puts("PASS unprotected, split/merged partial/full RELRO, contiguous RW, bounds, GNU ID, both signatures, direct B and BL relocation");
}
