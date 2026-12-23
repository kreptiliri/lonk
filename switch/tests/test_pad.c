#include "pad_v143.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { G = 0x100, T = 0x400, KEYS = 0x500, VALUES = 0x700, P = 0x800, ROOT = 0xc00 };
static unsigned char bytes[0xd00];
static unsigned calls, fail_at, change_at;
static const uintptr_t base = 0x10000000;
static void put32(size_t i, uint32_t n) { memcpy(bytes + i, &n, 4); }
static void ptr(size_t i, uintptr_t n) { memcpy(bytes + i, &n, 8); }
int lonk_mem_read(void *ctx, uintptr_t addr, void *out, size_t size) {
    (void)ctx;
    if (++calls == fail_at) return 0;
    if (calls == change_at) ptr(G + 0x150, 0);
    if (addr == base + 0x3ad8b30) addr = ROOT;
    if (addr >= sizeof bytes || size > sizeof bytes - addr) return 0;
    memcpy(out, bytes + addr, size);
    return 1;
}

static lonk_pad_sample pad;
static int sample(void) {
    calls = 0;
    return lonk_pad_read(NULL, base, &pad);
}

int main(void) {
    const uint32_t masks[] = {1,2,8,16,0x2000,0x4000,4,32,0xc00,0x1200,0x10000,0x20000,0x40000,0x80000};
    const uint32_t btn[] = {LONK_BTN_A,LONK_BTN_B,LONK_BTN_X,LONK_BTN_Y,LONK_BTN_L,LONK_BTN_R,
        LONK_BTN_ZL,LONK_BTN_ZR,LONK_BTN_PLUS,LONK_BTN_MINUS,LONK_BTN_DUP,LONK_BTN_DDOWN,
        LONK_BTN_DLEFT,LONK_BTN_DRIGHT};
    for (unsigned i = 0; i < sizeof masks / sizeof *masks; ++i)
        assert(lonk_pad_convert(masks[i]) == btn[i]);
    assert(!lonk_pad_convert(0x400 | 0x1000) && !lonk_pad_convert(0x800 | 0x200));
    ptr(ROOT, G);
    ptr(G+0xa0, P);
    ptr(P, base + 0x394c210);
    bytes[P+0x178] = 1;
    put32(P+0x114, 0x16000);
    const uint32_t chord = LONK_BTN_L | LONK_BTN_R | LONK_BTN_DUP;
    assert(sample() && pad.controller == P && pad.held == chord && pad.sead_hold == 0x16000);
    for (unsigned i = 1, n = calls; i <= n; ++i) {
        fail_at = i;
        assert(!sample() && !pad.controller);
    }
    fail_at = 0;
    put32(G+0x13c, 1u<<13);
    assert(!sample());
    put32(G+0x13c, 0);
    ptr(G+0x150, T);
    assert(sample()); // n == 0
    put32(T+0x14, 4097);
    assert(!sample());
    put32(T+0x14, 4);
    assert(!sample()); // n > 0 with null keys
    ptr(T, KEYS);
    ptr(T+8, VALUES);
    assert(sample()); // empty bucket
    for (int i = 0; i < 4; ++i) put32(KEYS + i*4, 1);
    assert(sample() && calls < 40); // full, no match
    put32(KEYS, 0x53920242); // start at 2, wrap through 3
    bytes[VALUES] = 63;
    put32(G+0x144, 1u<<31);
    assert(!sample());
    ptr(T+8, 0);
    assert(sample()); // confirmed null value array
    ptr(T+8, VALUES);
    put32(G+0x144, 0);
    assert(sample());
    for (unsigned i = 1, n = calls; i <= n; ++i) {
        fail_at = i;
        assert(!sample() && !pad.held);
    }
    fail_at = 0;
    assert(sample());
    change_at = calls/2 + 1;
    assert(!sample()); // selector changed around hold read
    change_at = 0;
    bytes[P+0x139] = 1;
    assert(!sample());
    bytes[P+0x139] = bytes[P+0x178] = 0;
    assert(!sample());
    bytes[P+0x178] = 1;
    ptr(P, 0);
    assert(!sample());
    ptr(ROOT, UINTPTR_MAX - 3);
    assert(!sample());

    lonk_pad_edge_state edge = {0};
    pad = (lonk_pad_sample){G, P, 0, chord};
#define EDGE(mask, world) (pad.held = (mask), lonk_pad_edge(&edge, &pad, world, chord))
    assert(!EDGE(chord, 1) && !EDGE(0, 1) && !EDGE(LONK_BTN_DUP, 1));
    assert(EDGE(chord, 1) && !EDGE(chord, 1));
    assert(!EDGE(LONK_BTN_L, 1) && !EDGE(chord, 1));
    for (int i = 0; i < 2; ++i) {
        assert(!EDGE(0, 1));
        assert(!EDGE(chord | (i ? LONK_BTN_DDOWN : LONK_BTN_DLEFT), 1));
        assert(!EDGE(chord, 1));
    }
    assert(!EDGE(0, 1) && !EDGE(chord, 2) && !EDGE(0, 2));
    ++pad.controller;
    assert(!EDGE(chord, 2) && !EDGE(0, 2));
    assert(!lonk_pad_edge(&edge, NULL, 2, chord) && !EDGE(chord, 2));
    assert(!EDGE(0, 2) && EDGE(chord, 2));
    puts("PASS pad masks, selector wrap, failures at every read, identity and neutral rearm");
}
