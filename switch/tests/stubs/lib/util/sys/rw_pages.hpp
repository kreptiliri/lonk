#pragma once
namespace exl::util {
struct RwPages {
    uintptr_t addr;
    RwPages(uintptr_t address, size_t) : addr(address) {}
    uintptr_t GetRw() const { return addr; }
};
}
