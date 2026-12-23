#ifndef LONK_PLATFORM_H
#define LONK_PLATFORM_H
#include <stddef.h>
#include <stdint.h>

typedef struct lonk_image_info {
    uintptr_t base;
    size_t text_end;
    size_t image_end;
    uint8_t build_id[20];
    int has_build_id;
} lonk_image_info;

typedef struct lonk_platform_ops {
    int (*read_bytes)(void *ctx, uintptr_t addr, void *out, size_t size);
    int (*write_bytes)(void *ctx, uintptr_t addr, const void *in, size_t size); /* NULL = deny */
    uint64_t (*monotonic_ns)(void *ctx);
    uint32_t (*uniform_below)(void *ctx, uint32_t bound);
    void (*log_bytes)(void *ctx, int level, const char *msg, size_t len);
    void (*mem_invalidate)(void *ctx); /* optional: invalidate per-tick region cache on scene/mutation */
    void *ctx;
    /* Active adapters must provide directly addressable game memory. Raw
       atomics also require explicit approval for the entire aligned range. */
    int (*check_writable)(void *ctx, uintptr_t addr, size_t size);
} lonk_platform_ops;

/* Keep the public ABI usable by C++ adapters without pulling in host headers.
   Only the owning unity translation unit needs the implementation. */
#ifdef LONK_PLATFORM_IMPLEMENTATION
#ifdef LONK_TARGET_GUEST
static lonk_platform_ops lonk_ops;
static uint64_t lonk_frame_ns;
static int lonk_active;
static inline int lonk_plat_can_write(uintptr_t addr, size_t size) {
    return LONK_GUEST_ALLOW_ACTIVE && lonk_active && lonk_ops.write_bytes &&
           addr && size && size <= UINTPTR_MAX - addr;
}
static inline int lonk_plat_read(uintptr_t addr, void *out, size_t size) {
    return lonk_ops.read_bytes && lonk_ops.read_bytes(lonk_ops.ctx, addr, out, size);
}
static inline int lonk_plat_write(uintptr_t addr, const void *in, size_t size) {
    return lonk_plat_can_write(addr, size) &&
           lonk_ops.write_bytes(lonk_ops.ctx, addr, in, size);
}
static inline uint64_t lonk_plat_time_ns(void) {
    return lonk_ops.monotonic_ns ? lonk_ops.monotonic_ns(lonk_ops.ctx) : lonk_frame_ns;
}
static inline uint32_t lonk_plat_rand_u32(uint32_t bound) {
    if (bound <= 1) return 0;
    if (lonk_ops.uniform_below) return lonk_ops.uniform_below(lonk_ops.ctx, bound) % bound;
    static uint32_t seed = 1;
    seed = seed * 1664525u + 1013904223u;
    return (uint32_t)(((uint64_t)seed * bound) >> 32);
}
static void lonk_plat_log(const char *fmt, ...) __attribute__((unused, format(printf, 1, 2)));
static void lonk_plat_log(const char *fmt, ...) {
    if (!lonk_ops.log_bytes) return;
    char buf[400];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n > 0) lonk_ops.log_bytes(lonk_ops.ctx, 0, buf, (size_t)n < sizeof buf ? (size_t)n : sizeof buf - 1);
}
static inline int lonk_plat_atomic_ok(uintptr_t addr, size_t width) {
    return lonk_plat_can_write(addr, width) && !(addr & (width - 1)) &&
           lonk_ops.check_writable && lonk_ops.check_writable(lonk_ops.ctx, addr, width);
}
static inline void lonk_plat_invalidate(void) {
    if (lonk_ops.mem_invalidate) lonk_ops.mem_invalidate(lonk_ops.ctx);
}
#else
static inline int lonk_plat_atomic_ok(uintptr_t addr, size_t width) {
    (void)addr; (void)width;
    return 1;
}
static inline void lonk_plat_invalidate(void) {}
static inline int lonk_plat_read(uintptr_t addr, void *out, size_t size) {
    mach_vm_size_t got = 0;
    return mach_vm_read_overwrite(mach_task_self(), addr, size, (uintptr_t)out, &got) == KERN_SUCCESS && got == size;
}
static inline int lonk_plat_write(uintptr_t addr, const void *in, size_t size) {
    return addr && mach_vm_write(mach_task_self(), addr, (vm_offset_t)in, (mach_msg_type_number_t)size) == KERN_SUCCESS;
}
static inline uint64_t lonk_plat_time_ns(void) { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW); }
static inline uint32_t lonk_plat_rand_u32(uint32_t bound) { return bound <= 1 ? 0 : arc4random_uniform(bound); }
#define lonk_plat_log(...) fprintf(stderr, __VA_ARGS__)
#endif

static inline int lonk_plat_atomic_store_ptr(uintptr_t addr, uintptr_t value) {
    if (!lonk_plat_atomic_ok(addr, sizeof value)) return 0;
    __atomic_store_n((uintptr_t *)addr, value, __ATOMIC_RELEASE);
    lonk_plat_invalidate();
    return 1;
}
static inline int lonk_plat_atomic_store_u32(uintptr_t addr, uint32_t value) {
    if (!lonk_plat_atomic_ok(addr, sizeof value)) return 0;
    __atomic_store_n((uint32_t *)addr, value, __ATOMIC_RELEASE);
    lonk_plat_invalidate();
    return 1;
}
static inline int lonk_plat_atomic_release_ref(uintptr_t addr) {
    if (!lonk_plat_atomic_ok(addr, sizeof(int32_t))) return 0;
    __atomic_fetch_sub((int32_t *)addr, 1, __ATOMIC_SEQ_CST);
    lonk_plat_invalidate();
    return 1;
}
#endif
#endif
