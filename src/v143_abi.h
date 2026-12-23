#ifndef LONK_V143_ABI_H
#define LONK_V143_ABI_H
#include <stdint.h>

/* TotK 1.4.3 only. Function and vtable addresses are relative to main.
   Verify both the vtable and owner before following a component. */
enum {
    V143_ACTOR_ID = 0x10, V143_ACTOR_STATE = 0x24, V143_ACTOR_NAME = 0x218,
    V143_ACTOR_COMP_TBL = 0x228, V143_ACTOR_POS = 0x2b4, V143_ACTOR_ROT = 0x2c0,
    V143_COMP_OWNER = 0x18, V143_COMP_EU = 0x230, V143_COMP_SENSOR_HIT = 0x428,
    V143_COMP_SHOOTER = 0x448, V143_COMP_WEAPON = 0x508,
    V143_VT_SENSOR_HIT = 0x367c398, V143_VT_WEAPON = 0x367f250,
    V143_SH_ATK_PTR = 0x68, V143_ATK_POWER = 0x130, V143_ATK_FLAGS = 0x140, V143_ATK_ID = 0x178
};
#if defined(TOTK_GAME_V143) && defined(GAME_ACTOR_POS)
_Static_assert(GAME_ACTOR_POS == V143_ACTOR_POS && GAME_ACTOR_ROT == V143_ACTOR_ROT, "actor ABI drift");
#endif

/* Complete game_fn argument lists. Keep signature verification at the call site. */
#define V143_SIG_MODEL 0xba8854, (const uint32_t[]){0xf9411408,0xb4000168,0xf9400500,0xb4000100,0xf9400008}, 5
#define V143_SIG_BIND  0x585d58, (const uint32_t[]){0xaa0003e8,0xf9403000,0xf100001f,0xfa411004,0x54000081}, 5
#define V143_SIG_MASK  0x50138c, (const uint32_t[]){0x79449008,0xb9401009,0x6b08013f,0x1a883128,0x34000168}, 5
#define V143_SIG_DRAWN 0x3e322c, (const uint32_t[]){0xd101c3ff,0xa9017bfd,0xf90013fb,0xa90367fa,0xa9045ff8,0xa90557f6}, 6
#endif
