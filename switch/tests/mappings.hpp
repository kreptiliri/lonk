#pragma once
#include "image_v143.hpp"
#include <vector>

namespace fixture {
using v143::Mapping;
struct Layout { size_t edge; bool split; };
constexpr Layout layouts[] = {
    {0x3569000, false}, {0x398b000, true}, {0x398b000, false},
    {0x398d000, true}, {0x398d000, false}
};

inline std::vector<Mapping> mappings(uintptr_t base, Layout layout, bool multi) {
    using namespace v143;
    const auto [edge, split] = layout;
    std::vector<Mapping> maps{
        {0, 4096, 0, 0}, {4096, 8192, 3, 5}, {12288, base - 12288, 0, 0},
        {base, ro_start, 3, 5},
        {base + ro_start, (split ? data_start : edge) - ro_start, 3, 1}
    };
    if (split) maps.push_back({base + data_start, edge - data_start, 4, 1});
    size_t start = edge;
    if (multi) {
        for (size_t next : {edge + 4096, image_end - 8192}) {
            maps.push_back({base + start, next - start, 4, 3});
            start = next;
        }
    }
    maps.push_back({base + start, image_end - start, 4, 3});
    return maps;
}

// svcQueryMemory returns the entire region even for an interior address.
inline bool containing(const std::vector<Mapping> &maps, uintptr_t addr, Mapping &out) {
    for (auto m : maps) {
        if (addr >= m.start && addr - m.start < m.size) {
            out = m;
            return true;
        }
    }
    return false;
}

constexpr unsigned char note[] = {
    4,0,0,0, 20,0,0,0, 3,0,0,0, 'G','N','U',0,
    0x27,0x71,0x78,0xb7,0xdb,0xa1,0xb6,0xd4,0x94,0x9a,
    0x84,0x77,0x8d,0x4a,0xbc,0x58,0xb3,0x1b,0x34,0xf5
};
} // namespace fixture
