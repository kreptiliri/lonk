#ifndef LONK_GUEST_CORE_H
#define LONK_GUEST_CORE_H
/* Active gameplay must be compiled in AND explicitly selected at init.
   Changing mode requires teardown and a fresh initialization. */
#ifndef LONK_GUEST_ALLOW_ACTIVE
#define LONK_GUEST_ALLOW_ACTIVE 0
#endif
#if LONK_GUEST_ALLOW_ACTIVE != 0 && LONK_GUEST_ALLOW_ACTIVE != 1
#error LONK_GUEST_ALLOW_ACTIVE must be 0 or 1
#endif
#include "lonk_platform.h"

typedef enum lonk_guest_mode {
    LONK_GUEST_OBSERVE = 0,  /* Phase 1: strictly read-only, zero game calls/writes */
    LONK_GUEST_FOLLOW  = 1,  /* Phase 2 (M1): opt-in auto-spawn + dress + follow + safe unload */
    LONK_GUEST_FULL    = 2   /* Phase 3: full Lonk 3.0 companion/combat/surf/horse */
} lonk_guest_mode;

typedef struct lonk_guest_config {
    lonk_guest_mode mode;
    int auto_spawn;       /* 1 = auto-spawn Twin Buddy with bounded retries */
    int initial_preset;   /* 0=buddy, 1=fight, 2=duel, 3=nemesis */
    int enable_chords;    /* 0 in M1, 1 in M2/Full */
} lonk_guest_config;

typedef struct lonk_obs_snapshot {
    uint64_t frame;
    uintptr_t scene;
    uintptr_t player;
    float player_pos[3];
    int world_ready;
    int paused_or_menu;
    uint32_t world_gen;
    int companion_alive;
} lonk_obs_snapshot;

enum {
    LONK_BTN_A      = 1u << 0,
    LONK_BTN_B      = 1u << 1,
    LONK_BTN_X      = 1u << 2,
    LONK_BTN_Y      = 1u << 3,
    LONK_BTN_L      = 1u << 6,
    LONK_BTN_R      = 1u << 7,
    LONK_BTN_ZL     = 1u << 8,
    LONK_BTN_ZR     = 1u << 9,
    LONK_BTN_PLUS   = 1u << 10,
    LONK_BTN_MINUS  = 1u << 11,
    LONK_BTN_DLEFT  = 1u << 12,
    LONK_BTN_DUP    = 1u << 13,
    LONK_BTN_DRIGHT = 1u << 14,
    LONK_BTN_DDOWN  = 1u << 15,
    LONK_BTN_INVALID = 1u << 31
};

/* Exclusive section ends, relative to main. A matching build ID is mandatory. */
#define LONK_V143_MAIN_TEXT_END  0x2bb9c00u
#define LONK_V143_MAIN_IMAGE_END 0x3adf000u
#define LONK_V143_MAIN_BUILD_ID_HEX "277178b7dba1b6d4949a84778d4abc58b31b34f5"

#ifdef __cplusplus
extern "C" {
#endif
int  lonk_guest_init(const lonk_image_info *img, const lonk_platform_ops *ops, const lonk_guest_config *cfg);
void lonk_guest_set_config(const lonk_guest_config *cfg);
void lonk_guest_reset_world(void);
int  lonk_guest_observe_tick(uint64_t frame, lonk_obs_snapshot *out);
int  lonk_guest_command(const char *line);
void lonk_guest_tick(uint64_t frame, uint32_t btn_held, uint32_t btn_pressed);
const char *lonk_guest_status_line(void);
#ifdef __cplusplus
}
#endif
#endif
