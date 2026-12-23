#include "pad_v143.h"

uint32_t lonk_pad_convert(uint32_t mask) {
    /* Common FullKey, Handheld and JoyDual conversion emits BOTH bits for
       Plus and Minus. A partial pair is insufficient evidence of that button. */
    static const struct { uint32_t source, target; } buttons[] = {
        {0x00001, LONK_BTN_A}, {0x00002, LONK_BTN_B},
        {0x00008, LONK_BTN_X}, {0x00010, LONK_BTN_Y},
        {0x02000, LONK_BTN_L}, {0x04000, LONK_BTN_R},
        {0x00004, LONK_BTN_ZL}, {0x00020, LONK_BTN_ZR},
        {0x00c00, LONK_BTN_PLUS}, {0x01200, LONK_BTN_MINUS},
        {0x10000, LONK_BTN_DUP}, {0x20000, LONK_BTN_DDOWN},
        {0x40000, LONK_BTN_DLEFT}, {0x80000, LONK_BTN_DRIGHT}
    };
    uint32_t held = 0;
    for (size_t i = 0; i < sizeof buttons / sizeof buttons[0]; ++i)
        if ((mask & buttons[i].source) == buttons[i].source) held |= buttons[i].target;
    return held;
}

static int field(lonk_mem_ctx *ctx, uintptr_t base, size_t offset, void *out, size_t size) {
    return base && offset <= UINTPTR_MAX - base && lonk_mem_read(ctx, base + offset, out, size);
}
#define READ(base, off, var) field(ctx, base, off, &(var), sizeof(var))

typedef struct {
    uintptr_t manager, controller, table, keys, values;
    uint32_t count, index;
} selection;

static int default_path(lonk_mem_ctx *ctx, selection *s) {
    const uint32_t hash = 0x53920242u;
    uintptr_t g = s->manager;
    uint32_t flags;
    if (!READ(g, 0x13c, flags) || (flags & (1u << 13)) || !READ(g, 0x150, s->table)) return 0;
    if (!s->table) return 1;
    if (!READ(s->table, 0x14, s->count) || s->count > 4096) return 0;
    if (!s->count) return 1;
    if (!READ(s->table, 0, s->keys) || !s->keys || !READ(s->table, 8, s->values)) return 0;
    uint32_t i = hash % s->count;
    for (uint32_t step = 0; step < s->count; ++step, i = (i + 1) % s->count) {
        uint32_t key;
        if (!READ(s->keys, 4 * i, key)) return 0;
        if (!key) return 1;
        if (key != hash) continue;
        if (!s->values) return 1;
        uint8_t bit;
        if (!READ(s->values, i, bit) || !READ(g, 0x140 + 4 * (bit >> 5), flags)) return 0;
        s->index = 1 + bit;
        return !(flags & (1u << (bit & 31)));
    }
    return 1;
}

static int select_pad(lonk_mem_ctx *ctx, uintptr_t base, selection *s) {
    uintptr_t vptr;
    uint8_t connected, disabled;
    return READ(base, 0x3ad8b30, s->manager) && default_path(ctx, s) &&
           READ(s->manager, 0xa0, s->controller) && READ(s->controller, 0, vptr) &&
           vptr == base + 0x394c210 && READ(s->controller, 0x178, connected) &&
           connected && READ(s->controller, 0x139, disabled) && !(disabled & 1);
}

int lonk_pad_read(lonk_mem_ctx *ctx, uintptr_t base, lonk_pad_sample *out) {
    if (!out) return 0;
    *out = (lonk_pad_sample){0};
    selection a = {0}, b = {0};
    uint32_t held;
    if (!base || base > UINTPTR_MAX - 0x3ad8b30 || !select_pad(ctx, base, &a) ||
        !READ(a.controller, 0x114, held) || !select_pad(ctx, base, &b) ||
        a.manager != b.manager || a.controller != b.controller || a.table != b.table ||
        a.keys != b.keys || a.values != b.values || a.count != b.count || a.index != b.index)
        return 0;
    *out = (lonk_pad_sample){a.manager, a.controller, held, lonk_pad_convert(held)};
    return 1;
}
#undef READ

void lonk_pad_edge_reset(lonk_pad_edge_state *s) {
    *s = (lonk_pad_edge_state){0};
}

int lonk_pad_edge(lonk_pad_edge_state *s, const lonk_pad_sample *pad,
                  uint32_t world, uint32_t chord) {
    const uint32_t dpad = LONK_BTN_DUP | LONK_BTN_DDOWN | LONK_BTN_DLEFT | LONK_BTN_DRIGHT;
    if (!pad || !pad->manager || !pad->controller || !chord) {
        lonk_pad_edge_reset(s);
        return 0;
    }
    if (s->world != world || s->manager != pad->manager || s->controller != pad->controller)
        *s = (lonk_pad_edge_state){pad->manager, pad->controller, world, 0};
    uint32_t directions = pad->held & dpad;
    if (directions & (directions - 1)) s->armed = 0;
    if (!(pad->held & (chord | dpad))) s->armed = 1;
    if (!s->armed || (pad->held & chord) != chord) return 0;
    s->armed = 0;
    return 1;
}
