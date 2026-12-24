#pragma once
#include <cstddef>
#include <cstdint>
using u32 = uint32_t;
using u64 = uint64_t;
using Handle = u32;
using Result = u32;
#define CUR_PROCESS_HANDLE 0xFFFF8001
#define NORETURN [[noreturn]]
struct MemoryInfo { uintptr_t addr, size; u32 type, perm; };
int svcQueryMemory(MemoryInfo *, u32 *, uintptr_t);
void svcOutputDebugString(const char *, size_t);
u64 svcGetSystemTick();
Result svcGetInfo(u64* out, u32 id0, Handle handle, u64 id1);
void virtmemSetup();
