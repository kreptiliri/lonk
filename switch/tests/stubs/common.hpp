#pragma once
#include <cstddef>
#include <cstdint>
using u32 = uint32_t;
using u64 = uint64_t;
#define CUR_THREAD_HANDLE 0xffff8000
#define NORETURN [[noreturn]]
struct MemoryInfo { uintptr_t addr, size; u32 type, perm; };
int svcQueryMemory(MemoryInfo *, u32 *, uintptr_t);
void svcOutputDebugString(const char *, size_t);
u64 svcGetSystemTick();
int svcGetThreadId(u64 *, u32);
void virtmemSetup();
