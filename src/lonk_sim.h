#ifndef LONK_SIM_H
#define LONK_SIM_H
#include <stdint.h>

/* Type 11 v1: count raw-deflated, little-endian sim_frame values. Join to
   frames by (layout, frame). Reserve a new record type for incompatible changes. */
enum { OBS_REC_SIM = 11, LONK_SIM_MAX_ENEMIES = 8, LONK_SIM_MAX_ARROWS = 6 };
enum { LONK_SIM_VERSION = 1, SIM_BOSS = 1, SIM_ARMED = 2, SIM_INTENT = 4, SIM_SENSOR = 8 };
enum { SIM_UNARMED, SIM_SWORD, SIM_HEAVY, SIM_SPEAR };
enum { SIM_PLAYER, SIM_TWIN, SIM_ENEMY };
struct sim_enemy {
    uint32_t id, atk_id;
    float pos[3], face[2], vel[3], atk_power;
    float weapon_pos[3], weapon_rot[9];
    int32_t hp, max_hp;  /* -1 for unknown maximum */
    uint8_t kind, flags;
    char anim[32];
    uint8_t reserved[2];
};
struct sim_arrow {
    uint32_t id;
    float pos[3], prev[3];
    uint8_t state, owner_kind, fused, reserved;
};
struct sim_frame {
    uint64_t frame;
    float dt;
    uint8_t ground_mode, p_weapon_kind, p_bow_out, p_shield_out, p_riding;
    uint8_t enemy_count, arrow_count, reserved;
    float him_floor, him_up, you_floor, you_up; /* absolute heights, up = 0 for a miss */
    struct sim_enemy enemies[LONK_SIM_MAX_ENEMIES];
    struct sim_arrow arrows[LONK_SIM_MAX_ARROWS];
    uint32_t reserved_tail;
};
_Static_assert(sizeof(struct sim_enemy) == 136 && sizeof(struct sim_arrow) == 32 &&
               sizeof(struct sim_frame) == 1320, "sim v1 wire layout");

typedef struct {
    uint64_t frame;
    float dt, p_pos[3], p_face[2], p_vel[3];
    int32_t p_life;
    uint8_t p_weapon_kind, p_bow_out, p_shield_out, p_riding;
    const char *p_cmds;
    float a_pos[3], a_yaw, loop, clock;
    uint8_t ground_mode, enemy_count, arrow_count;
    const struct sim_enemy *enemies;
    const struct sim_arrow *arrows;
    int (*ray_floor)(void *ctx, float x, float z, float top, float bot, float *h, float *up);
    int (*ray_cast)(void *ctx, const float a[3], const float b[3], float hit[3], float n[3]);
    void *ray_ctx;
} LonkWorldFrame;

typedef struct {
    float next_anchor[3], next_yaw, speed;
    int gait, emote, mood;
    uint8_t want_melee, want_guard, want_parry, want_bow_fire;
    int sfx_cue, vfx_cue;
    uint32_t target_enemy_id;
} LonkStepOut;
#endif
