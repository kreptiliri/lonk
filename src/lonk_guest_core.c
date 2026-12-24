/* Single-owner 1.4.3 guest unity build. The adapter owns scheduling and memory access. */
#if !defined(LONK_TARGET_GUEST) || !defined(TOTK_GAME_V143)
#error Build with LONK_TARGET_GUEST and TOTK_GAME_V143
#endif
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include <ctype.h>
#include <limits.h>
#include "v143_abi.h"
#define LONK_PLATFORM_IMPLEMENTATION
#include "lonk_guest_core.h"

#undef LONK_DEBUG_PROBES
#define GAME_ADDR(x) GAME_ADDR_##x
#define GAME_ADDR_0x69a18c 0x45ce70
#define GAME_ADDR_0x4663f08 0x3add238
#define GAME_ADDR_0xa5fdf8 0x599670
#define GAME_ADDR_0x46479e0 0x3ad7450
#define GAME_ACTOR_NAME V143_ACTOR_NAME
#define GAME_ACTOR_POS V143_ACTOR_POS
#define GAME_ACTOR_ROT V143_ACTOR_ROT

static int read_mem(uintptr_t addr, void *out, size_t n);
static int ptr_add_checked(uintptr_t base, uintptr_t off, uintptr_t *out) {
    if (!base || off > UINTPTR_MAX - base) return 0;
    *out = base + off;
    return 1;
}
static int read_at(uintptr_t base, uintptr_t off, void *out, size_t n) {
    uintptr_t addr;
    return ptr_add_checked(base, off, &addr) && read_mem(addr, out, n);
}
static int read_ptr_checked(uintptr_t base, uintptr_t off, uintptr_t *out) {
    return read_at(base, off, out, sizeof *out);
}

/* A dead actor is a successful read with no live identity. */
static int guest_live_id(uintptr_t actor, uint32_t *id) {
    uint32_t state;
    if (!read_at(actor, V143_ACTOR_STATE, &state, sizeof state) ||
        !read_at(actor, V143_ACTOR_ID, id, sizeof *id)) return 0;
    if (state != 4 || *id == UINT32_MAX) *id = 0;
    return 1;
}

#if LONK_GUEST_ALLOW_ACTIVE
static int guest_actor_live(uintptr_t actor) {
    uint32_t id;
    return guest_live_id(actor, &id) && id;
}
static int guest_identity(void);
static int guest_equipment_signatures(void);
static size_t guest_text_end;
static int guest_spawn_submitted;

/* Function-local caches must be forgotten even if the allocator reuses
   the same addresses after a load. Register each static once, without a heap. */
struct guest_cache { void *ptr; const void *init; size_t size; struct guest_cache *next; };
static struct guest_cache *guest_caches;
#define GUEST_CACHE_REGISTER(var, initial) do { \
    static struct guest_cache cache; \
    if (!cache.ptr) { \
        cache = (struct guest_cache){&(var), (initial), sizeof(var), guest_caches}; \
        guest_caches = &cache; \
    } \
} while (0)
#define GUEST_CACHE(var) GUEST_CACHE_REGISTER(var, NULL)
#define GUEST_CACHE_VAL(type, var, ...) do { \
    static type const initial_value = __VA_ARGS__; \
    _Static_assert(sizeof initial_value == sizeof(var), "guest cache default size"); \
    GUEST_CACHE_REGISTER(var, &initial_value); \
} while (0)

/* Supply the platform's fallback sequence with world-local state whenever
   the adapter has no RNG. This leaves the header's process seed unused. */
static uint32_t guest_uniform(void *ctx, uint32_t bound) {
    (void)ctx;
    static uint32_t seed = 1;
    GUEST_CACHE_VAL(uint32_t, seed, 1);
    seed = seed * 1664525u + 1013904223u;
    return (uint32_t)(((uint64_t)seed * bound) >> 32);
}

static int guest_clock_rebase;

#include "state.c"
#include "physics.c"
#include "body.c"
#include "animation.c"
#include "gear.c"
#include "combat.c"
#include "step.c"
#include "survey.c"

static spawn_create_fn guest_native_create;
static bool guest_create(void *mgr, const char *const *name, const struct spawn_create_arg *arg,
                         void *watch, uint32_t priority, void *pre, void *file, void *fn,
                         uint64_t flag, uint32_t *result, void **out) {
    /* The manager, transform and logging callbacks ran since reconciliation. */
    if (!guest_identity()) {
        if (is_lonk_name(*name)) guest_spawn_submitted = 0;
        return false;
    }
    return guest_native_create(mgr, name, arg, watch, priority, pre, file, fn, flag, result, out);
}

static int guest_equipment_signatures(void) {
    static const uint32_t user[] = {0xf9411408,0xb4000068,0xf9411900,0xd65f03c0};
    static const uint32_t equip[] = {0xd10383ff,0xa9087bfd,0xa9096ffc,0xa90a67fa,0xa90b5ff8,0xa90c57f6};
    return game_fn(0xcbffa0, user, 4) && game_fn(0x1b6cd78, equip, 6);
}

static int guest_dependencies(void) {
    static const uint32_t done[] = {0x52887508,0x8b080008,0xb9400109,0x7100053f,0x54000500,0xb9400909};
    static const uint32_t valid[] = {0xa9bd7bfd,0xf9000bf5,0xa9024ff4,0x910003fd,0xb9401008};
    static const uint32_t get[] = {0xd10183ff,0xa9017bfd,0xf90013f9,0xa9035ff8,0xa90457f6};
    return game_fn(V143_SIG_MODEL) && game_fn(V143_SIG_BIND) && game_fn(V143_SIG_MASK) &&
           game_fn(0x1b7be9c, done, 6) && game_fn(0x1b2f20, valid, 5) &&
           game_fn(0x1afbe4, get, 5) && guest_equipment_signatures();
}
#else
/* No gameplay modules, native entry pointers or mutation paths in Phase 1. */
enum { SCENE_SLOT = GAME_ADDR(0x4663f08), FORCE_MATRIX = GAME_ADDR(0x69a18c),
       SPAWN_CREATE = GAME_ADDR(0xa5fdf8), ACTOR_POS = GAME_ACTOR_POS };
static uintptr_t survey_main;
static int read_mem(uintptr_t addr, void *out, size_t n) {
    return addr && n <= UINTPTR_MAX - addr && lonk_plat_read(addr, out, n);
}
#endif

static lonk_guest_config config;
static int initialized;
static uint32_t generation;
static char status[160] = "Lonk disabled";
static struct {
    lonk_obs_snapshot sample;
    uint64_t last_chord;
    uintptr_t module, scene, player, resident, clip;
    unsigned advance_streak, transient_misses;
    int sampled;
#if LONK_GUEST_ALLOW_ACTIVE
    uint64_t last_mono_ns;
    uintptr_t world_ptr;
    unsigned attempts, backoff, body_misses;
    int multiple;
    int armed;
#endif
    int chord, stay, summon, preset, apply;
    float clock;
    int have_clock;
    uint32_t player_id, player_link;
} guest;

static void guest_status(void) {
#if LONK_GUEST_ALLOW_ACTIVE
    static const char *const presets[] = {"Buddy", "Fight", "Duel", "Nemesis"};
    const lonk_obs_snapshot *s = &guest.sample;
    int full = config.mode == LONK_GUEST_FULL;
    const char *mode = guest.stay ? "Stay" : presets[guest.preset];
    if (full && !guest.apply)
        mode = !stalk_left ? "stop" : rv.nemesis ? "nemesis" : lonk_brain ? "brain" : lonk_names[lonk_kind];
    snprintf(status, sizeof status, "Lonk %s | world %u %s | %s%s | %s",
             full ? "Full" : config.mode == LONK_GUEST_FOLLOW ? "Follow" : "Observe",
             generation, !s->world_ready ? "loading" : s->paused_or_menu ? "paused" : "ready",
             mode, lonk_twin ? " Twin" : "",
             s->companion_alive ? (guest.multiple ? "multiple" : "alive") : spawn_left ? "spawning" : "absent");
    if (full) {
        size_t used = strlen(status);
        snprintf(status + used, sizeof status - used, " | ff=%s sfx=%s",
                 !melee_ff ? "auto" : melee_ff > 0 ? "on" : "off", sfx.mute ? "off" : "on");
    }
    if (pending_count) strcpy(status, "Lonk held | pending ActorLink release");
#else
    snprintf(status, sizeof status, "Lonk Observe | world %u %s", generation,
             guest.sample.world_ready ? "ready" : "paused/loading");
#endif
}

const char *lonk_guest_status_line(void) { return status; }

void lonk_guest_set_config(const lonk_guest_config *cfg) {
    if (!cfg || (initialized && cfg->mode != config.mode)) return;
    lonk_guest_config next = *cfg;
    if (next.mode != LONK_GUEST_FULL || (unsigned)next.initial_preset > 3) next.initial_preset = 0;
    if (next.mode != LONK_GUEST_FULL) next.enable_chords = 0;
    if (next.initial_preset != config.initial_preset) {
        guest.preset = next.initial_preset;
        guest.apply = 1;
    }
    config = next;
    if (initialized) guest_status();
}

/* This path is also used by observe-only callers. Do not dereference, restore,
   or release any old game object here. Its storage may already be gone. */
#if LONK_GUEST_ALLOW_ACTIVE
static void guest_clear_gameplay(void) {
    forget_pending_refs();
    for (struct guest_cache *c = guest_caches; c; c = c->next) {
        if (c->init) memcpy(c->ptr, c->init, c->size);
        else memset(c->ptr, 0, c->size);
    }
    lonk_dt = lonk_dt_wall = 1 / 60.0f;
    lonk_ticks = 1;
#define CLEAR(x) memset(&(x), 0, sizeof(x))
    CLEAR(spawn_name); CLEAR(spawn_tag); CLEAR(request);
    CLEAR(stalkers); CLEAR(stalker_id); CLEAR(lonk_anchor); CLEAR(trail);
    CLEAR(companion_gate); CLEAR(body_models); CLEAR(edge); CLEAR(plant);
    CLEAR(dress_slots); CLEAR(dressing); CLEAR(checked_gear); CLEAR(twin_items);
    CLEAR(fuse_shown); CLEAR(board_copies); CLEAR(dress_name); CLEAR(drop_request);
    CLEAR(team); CLEAR(pve); CLEAR(duel); CLEAR(coop_plan); CLEAR(ally_health);
    CLEAR(melee); CLEAR(camp_hits); CLEAR(arrow_fuse); CLEAR(nock); CLEAR(volley);
    CLEAR(vfx); CLEAR(element); CLEAR(fx); CLEAR(sfx); CLEAR(sound);
    CLEAR(sfx_ext); sfx_ext.bank_mask = BANK_PLAYER | BANK_MCOL;
    CLEAR(ride); CLEAR(pillion); CLEAR(trip_v1); CLEAR(surf); CLEAR(sail); CLEAR(arc);
    CLEAR(ascent); CLEAR(draw); CLEAR(watching); CLEAR(miss); CLEAR(soul); CLEAR(wl);
    CLEAR(finish); CLEAR(rival_v1); CLEAR(duel_link);
#undef CLEAR
    spawn_pre = spawn_left = stalker_count = stalk_left = lonk_respawn_left = 0;
    spawn_where = NULL;
    guest_spawn_submitted = 0;
    spawn_body = lonk_twin = 1;
    lonk_outfit = lonk_brain = lonk_entered = lonk_phase_left = 0;
    melee_ff = lonk_pose_left = lonk_cling = lonk_recopy = 0;
    lonk_no_buddy = lonk_no_stalk = 0;
    lonk_pose = lonk_mad_force = -1;
    lonk_home = dress_slot = -1;
    lonk_kind = LONK_BUDDY;
    dress_left = dress_watch = pouch_idle_left = pouch_idle_tries = 0;
    sheathe_request = trail_head = trail_count = fuse_turn = fuse_next = 0;
    gear_frame = body_frame_now = fuse_menu_scene = 0;
    duel_watch = duel_requested = duel_info = duel_original = 0;
    duel_node = duel_param = duel_zoom = 0;
    melee_weapon = melee_enemy = melee_weapon_id = enemy_id = 0;
    melee_gait = melee_contacts = coop_active = lonk_enemy_left = lonk_fight_cooldown = 0;
    released_slot = released_frame = shot_frame = 0;
    mirror_armed = false;
    vfx_loaded = lonk_sparring = gift_retry = 0;
    obs_cam_actor = obs_cam_vt = obs_cam_checked_ns = obs_cam_looked_ns = 0;
    ray_last = NULL;
    lonk_body_lost();
    lonk_paused = resume_world = 1;
}
#endif

static void guest_clear(void) {
    memset(&guest, 0, sizeof guest);
    guest.preset = config.initial_preset;
    guest.apply = 1;
#if LONK_GUEST_ALLOW_ACTIVE
    lonk_frame_ns = 0;
    guest_clock_rebase = 0;
    guest_clear_gameplay();
#endif
}

void lonk_guest_reset_world(void) {
    guest_clear();
    if (initialized) {
        if (lonk_ops.mem_invalidate) lonk_ops.mem_invalidate(lonk_ops.ctx);
        guest_status();
    }
}

int lonk_guest_init(const lonk_image_info *img, const lonk_platform_ops *ops, const lonk_guest_config *cfg) {
    static const uint32_t force[] = {0xa9bc7bfd, 0xa9015ff8, 0xa90257f6, 0xa9034ff4};
    static const uint32_t create[] = {0xa9ba7bfd, 0xa9016ffc, 0x910003fd, 0xa90267fa, 0xa9035ff8,
                                      0xa90457f6, 0xa9054ff4, 0xd10ac3ff, 0xf94037a9, 0x39438408};
#if LONK_GUEST_ALLOW_ACTIVE
    /* Reinit is a lifetime boundary. Even the old adapter context may
       already be invalid. Never retry an old decrement in a new world. */
    guest_native_create = NULL;
    guest_text_end = 0;
    survey_force = NULL;
    survey_spawn_create = NULL;
#endif
    initialized = lonk_active = 0;
    generation = survey_main = 0;
    lonk_ops = (lonk_platform_ops){0};
    config = (lonk_guest_config){0};
    lonk_guest_set_config(cfg);
    guest_clear();
    strcpy(status, "Lonk disabled | active capability unavailable");
    if ((unsigned)config.mode > LONK_GUEST_FULL ||
        (config.mode != LONK_GUEST_OBSERVE && (!LONK_GUEST_ALLOW_ACTIVE || !ops || !ops->write_bytes || !ops->check_writable))) return 0;
    strcpy(status, "Lonk disabled | image validation failed");
    if (!img || !ops || !ops->read_bytes || !img->base || img->text_end < LONK_V143_MAIN_TEXT_END ||
        img->image_end < LONK_V143_MAIN_IMAGE_END || img->text_end > img->image_end ||
        img->base > UINTPTR_MAX - img->image_end) return 0;
    if (img->has_build_id != 1) return 0;
    char hex[41];
    for (unsigned i = 0; i < 20; ++i) snprintf(hex + i*2, 3, "%02x", (unsigned)img->build_id[i]);
    if (strcmp(hex, LONK_V143_MAIN_BUILD_ID_HEX)) return 0;
    uint32_t entry[10];
    if (!ops->read_bytes(ops->ctx, img->base + FORCE_MATRIX, entry, sizeof force) ||
        memcmp(entry, force, sizeof force) ||
        !ops->read_bytes(ops->ctx, img->base + SPAWN_CREATE, entry, sizeof create) ||
        memcmp(entry, create, sizeof create)) return 0;
    lonk_ops = *ops;
    survey_main = img->base;
#if LONK_GUEST_ALLOW_ACTIVE
    guest_text_end = LONK_V143_MAIN_TEXT_END;
    if (config.mode != LONK_GUEST_OBSERVE) {
        if (!guest_dependencies()) {
            lonk_ops = (lonk_platform_ops){0};
            survey_main = guest_text_end = 0;
            strcpy(status, "Lonk disabled | equipment signature mismatch");
            return 0;
        }
        lonk_active = 1;
        if (!lonk_ops.uniform_below) lonk_ops.uniform_below = guest_uniform;
        survey_force = (void (*)(void *, const float *, uint32_t))(survey_main + FORCE_MATRIX);
        guest_native_create = (spawn_create_fn)(survey_main + SPAWN_CREATE);
        survey_spawn_create = guest_create;
    }
#endif
    if (!lonk_active) lonk_ops.write_bytes = NULL;
    initialized = 1;
    guest_status();
    return 1;
}

static int guest_scene(uintptr_t *module, uintptr_t *scene) {
    *scene = 0;
    return read_ptr_checked(survey_main, SCENE_SLOT, module) &&
           (!*module || read_ptr_checked(*module, 0x1e8, scene));
}

struct guest_match {
    uintptr_t actor;
    uint32_t id, link_id;
    int multiple;
};

static int guest_match_actor(uintptr_t actor, const char *wanted, uint32_t link_id, struct guest_match *m) {
    char text[16];
    uintptr_t name;
    size_t size = strlen(wanted) + 1;
    if (size > sizeof text || !read_ptr_checked(actor, GAME_ACTOR_NAME, &name)) return 0;
    if (!name) return 1;
    if (!read_mem(name, text, size)) return 0;
    if (memcmp(text, wanted, size)) return 1;
    uint32_t id;
    if (!guest_live_id(actor, &id)) return 0;
    if (!id) return 1;
    if (!m->actor) *m = (struct guest_match){actor, id, link_id, 0};
    else if (m->actor != actor) m->multiple = 1;
    else if (m->id != id) return 0;
    return 1;
}

/* A successful walk may find no Player. An incomplete walk cannot prove
   absence. Never discard a pending spawn on a single failed read. */
static int guest_resident(uintptr_t scene, const char *wanted, struct guest_match *m, uintptr_t *resident) {
    int count;
    uintptr_t components, links;
    *resident = 0;
    if (!read_at(scene, 0x50, &count, 4) || count > 256 || count < 0) return 0;
    if (count < 14) return 1;
    if (!read_ptr_checked(scene, 0x58, &components)) return 0;
    if (!components) return 1;
    if (!read_ptr_checked(components, 13*8, resident)) return 0;
    if (!*resident) return 1;
    if (!read_at(*resident, 0x20, &count, 4) || count > 64 || count < 0) return 0;
    if (!count) return 1;
    if (!read_ptr_checked(*resident, 0x28, &links) || !links) return 0;
    for (int i = 0; i < count; ++i) {
        uintptr_t link, data, actor;
        uint32_t expected, current;
        if (!ptr_add_checked(links, i*0x70, &link) || !read_ptr_checked(link, 8, &data)) return 0;
        if (!data) continue;
        if (!read_at(link, 0x10, &expected, 4) || !read_at(data, 0x48, &current, 4)) return 0;
        if (expected == UINT32_MAX || expected != current) continue;
        if (!read_ptr_checked(data, 0x40, &actor)) return 0;
        if (actor && !guest_match_actor(actor, wanted, expected, m)) return 0;
        if (m->multiple || (m->actor && !strcmp(wanted, "Player"))) break;
    }
    return 1;
}

#if LONK_GUEST_ALLOW_ACTIVE
static int guest_alive(void) {
    struct guest_match m = {0};
    float pos[3];
    return stalker_count == 1 && is_lonk_name(stalkers[0].name) &&
           guest_match_actor(stalkers[0].actor, LONK_ACTOR, 0, &m) && m.actor && m.id == stalker_id[0] &&
           read_at(m.actor, ACTOR_POS, pos, sizeof pos) && valid_xyz(pos);
}

static int guest_identity(void) {
    uintptr_t module, scene, resident;
    struct guest_match m = {0};
    return guest.player && guest_scene(&module, &scene) && module == guest.module && scene == guest.scene &&
           guest_resident(scene, "Player", &m, &resident) && resident == guest.resident &&
           m.actor == guest.player && m.link_id == guest.player_link && m.id == guest.player_id;
}
#endif

static void guest_pause(void) {
    guest.advance_streak = guest.have_clock = 0;
    guest.chord = guest.summon = 0;
    guest.last_chord = 0;
#if LONK_GUEST_ALLOW_ACTIVE
    guest.last_mono_ns = 0;
    guest.armed = 0;
    companion_gate = (struct world_gate){0};
    lonk_paused = resume_world = 1;
#endif
}

static int guest_clock(uintptr_t actor, uintptr_t *clip, float *clock) {
    static const unsigned offsets[] = {V143_ACTOR_COMP_TBL, 0x40, 0x18, 0x18, 0x20, 0};
    for (unsigned i = 0; i < sizeof offsets / sizeof *offsets; ++i) {
        if (!read_ptr_checked(actor, offsets[i], &actor) || !actor) return 0;
    }
    *clip = actor;
    return read_at(actor, 0x1ec, clock, sizeof *clock) && isfinite(*clock) && *clock >= 0;
}

int lonk_guest_observe_tick(uint64_t frame, lonk_obs_snapshot *out) {
    lonk_obs_snapshot s = {.frame = frame, .paused_or_menu = 1};
    if (!initialized) {
        if (out) *out = s;
        return 0;
    }
    if (guest.sampled && frame == guest.sample.frame) {
        if (out) *out = guest.sample;
        return 1;
    }
    uintptr_t module, resident, module2, scene2, clip;
    struct guest_match player = {0};
    float clock;
    if (!guest_scene(&module, &s.scene)) goto miss;
    if (guest.scene && (guest.scene != s.scene || guest.module != module)) lonk_guest_reset_world();
    if (!s.scene) goto paused;
    if (!guest.scene) ++generation;
    guest.scene = s.scene;
    guest.module = module;
    if (!guest_resident(s.scene, "Player", &player, &resident)) goto miss;
    s.player = player.actor;
    if (!s.player) {
        if (guest.player) lonk_guest_reset_world();
        goto paused;
    }
    if (guest.player && (guest.player != s.player || guest.player_id != player.id ||
                         guest.player_link != player.link_id || guest.resident != resident)) {
        lonk_guest_reset_world();
        ++generation;
        guest.scene = s.scene;
        guest.module = module;
    }
    guest.player = s.player;
    guest.player_id = player.id;
    guest.player_link = player.link_id;
    guest.resident = resident;
    if (!read_at(s.player, ACTOR_POS, s.player_pos, sizeof s.player_pos) ||
        !guest_scene(&module2, &scene2)) goto miss;
    if (module != module2 || s.scene != scene2) {
        lonk_guest_reset_world();
        s.scene = s.player = 0;
        goto paused;
    }
    guest.transient_misses = 0;
    float x = s.player_pos[0], y = s.player_pos[1], z = s.player_pos[2];
    if (!isfinite(x) || !isfinite(y) || !isfinite(z) || fabsf(x) > 5500 || y < -1500 ||
        y > 3500 || fabsf(z) > 5000 || fabsf(x)+fabsf(y)+fabsf(z) < .01f ||
        !guest_clock(s.player, &clip, &clock)) goto paused;
    /* A lower nonnegative clock on the same live slot is a loop wrap. */
    if (!guest.have_clock || frame != guest.sample.frame + 1 || clock == guest.clock ||
        (clock < guest.clock && clip != guest.clip)) {
        guest_pause();
    } else {
        if (guest.advance_streak < 3) ++guest.advance_streak;
        s.paused_or_menu = 0;
        s.world_ready = guest.advance_streak >= 3;
    }
    guest.clip = clip;
    guest.clock = clock;
    guest.have_clock = 1;
    goto done;
miss:
    if (++guest.transient_misses >= 15) lonk_guest_reset_world();
    guest_pause();
    s.player = 0;
    memset(s.player_pos, 0, sizeof s.player_pos);
    goto done;
paused:
    guest.transient_misses = 0;
    guest_pause();
    memset(s.player_pos, 0, sizeof s.player_pos);
done:
#if LONK_GUEST_ALLOW_ACTIVE
    s.companion_alive = guest_alive();
#endif
    s.world_gen = generation;
    guest.sampled = 1;
    guest.sample = s;
    if (out) *out = s;
    guest_status();
    return 1;
}

#if LONK_GUEST_ALLOW_ACTIVE
/* Parse the panel's decimal offsets without pulling scanf or locale state
   into the guest. Reject truncated words and trailing arguments. */
static int guest_offset(const char *p, float *out) {
    int negative = *p == '-', digits = 0;
    if (negative || *p == '+') ++p;
    float value = 0;
    while (*p >= '0' && *p <= '9') {
        value = value * 10 + (*p++ - '0');
        ++digits;
    }
    if (*p == '.') {
        ++p;
        for (float place = .1f; *p >= '0' && *p <= '9'; place *= .1f) {
            value += (*p++ - '0') * place;
            ++digits;
        }
    }
    if (!digits || *p || !isfinite(value) || value > 30) return 0;
    *out = negative ? -value : value;
    return 1;
}

static int guest_prop(int count, char words[][64]) {
    if (count < 4 || strcmp(words[2], "prop")) return 0;
    const char *name = words[3];
    if (!strcmp(name, "Player") || !strcmp(name, "PouchPlayer") || is_lonk_name(name)) {
        lonk_say("[survey] tag=prop status=rejected\n");
        return 0;
    }
    for (const char *p = name; *p; ++p)
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
              (*p >= '0' && *p <= '9') || *p == '_')) return 0;
    float off[] = {2, 0, 1.5f};
    for (int i = 4; i < count; ++i)
        if (!guest_offset(words[i], &off[i-4])) return 0;
    if (request.kind || spawn_left) {
        lonk_say("[survey] tag=prop status=busy\n");
        return 1;
    }
    strcpy(request.name, name);
    strcpy(request.tag, "prop");
    memcpy(request.off, off, sizeof off);
    request.kind = 3;
    return 1;
}

static int guest_mood(const char *word, const char *arg) {
    int start = !strcmp(word, "start");
    if (start) word = *arg ? arg : "brain";
    int mood = !strcmp(word, "brain") ? LONK_KINDS : -1;
    for (int i = 0; i < LONK_KINDS; ++i)
        if (!strcmp(word, lonk_names[i])) mood = i;
    if (mood < 0 || mood == LONK_MAD || mood == LONK_PHOTO) return 0;
    unsigned frames = 216000000;
    if (!start && *arg) {
        frames = 0;
        for (; *arg; ++arg) {
            if (*arg < '0' || *arg > '9') return 0;
            frames = frames * 10 + (*arg - '0');
            if (frames > 216000000) frames = 216000000;
        }
    }
    if (mood == LONK_DUEL && (rv.phase || rv.cooldown || !frames)) {
        lonk_say("[survey] lonk: rival: unavailable %s cooldown=%.1f\n", rv_names[rv.phase], rv.cooldown);
        return 1;
    }
    int present = companion_present();
    if (start && !present) {
        guest.summon = 1;
        guest.backoff = 0;
    }
    if (mood == LONK_DUEL) rival_begin(RV_ACTIVE);
    else rival_end();
    guest.apply = 0;
    guest.stay = mood == LONK_STAY;
    guest.preset = mood == LONK_DUEL ? 2 : mood == LONK_FIGHT ? 1 : 0;
    stalk_left = frames;
    lonk_brain = mood == LONK_KINDS;
    stalk_speed = start && lonk_brain ? LONK_RUN : 2.5f;
    stalk_stop = 1.5f;
    lonk_home = lonk_brain ? -1 : mood;
    if (lonk_brain) lonk_phase_left = 0;
    else lonk_enter(mood, frames);
    if (start) lonk_say("[survey] lonk: %s%s\n", present ? "already here, now: " : "starting: body + ", word);
    else lonk_say("[survey] lonk: %s for %u frames, %u body pieces, ground=%s\n",
                  word, stalk_left, stalker_count, ground_names[ground_mode]);
    return 1;
}

static int guest_dispatch(const char *line) {
    char words[7][64] = {{0}};
    int count = 0;
    while (*line) {
        if (*line == ' ' || *line == '\t' || *line == '\r' || *line == '\n') { ++line; continue; }
        if (count == 7) return 0;
        int n = 0;
        while (*line && *line != ' ' && *line != '\t' && *line != '\r' && *line != '\n') {
            if (n == 63) return 0;
            words[count][n++] = *line++;
        }
        ++count;
    }
    if (count < 3 || strcmp(words[0], "survey")) return 0;
    if (!strcmp(words[1], "spawn")) return guest_prop(count, words);
    if (strcmp(words[1], "lonk") || count > 5) return 0;
    const char *op = words[2], *arg = words[3];
    if (count == 5) {
        if (strcmp(op, "vfx") || strcmp(arg, "elemental") ||
            (strcmp(words[4], "on") && strcmp(words[4], "off"))) return 0;
        element.enabled = !strcmp(words[4], "on");
        lonk_say("[survey] lonk: elemental=%s\n", words[4]);
        return 1;
    }
    int on = !strcmp(arg, "on"), off = !strcmp(arg, "off"), query = !strcmp(arg, "status");
    if (!strcmp(op, "stop") && !*arg) {
        rival_end();
        rv.cooldown = 0;
        stalk_left = lonk_brain = guest.apply = guest.summon = 0;
        lonk_say("[survey] lonk: stopped\n");
    } else if (!strcmp(op, "nemesis")) {
        if (*arg && !on && !off && !query) return 0;
        if (off || (!*arg && rv.nemesis)) {
            if (rv.nemesis) rival_end();
            guest.preset = lonk_home == LONK_FIGHT;
            guest.stay = lonk_home == LONK_STAY;
        } else if (!query && !rv.phase && !rv.cooldown && stalker_count &&
                   !coop_active && !lonk_enemy_left && !dress_left) {
            rival_begin(RV_HIDE);
            stalk_left = 216000000;
            guest.apply = guest.stay = 0;
            guest.preset = 3;
        }
        lonk_say("[survey] lonk: nemesis: %s phase=%s hp=%d/%d apples=%d cooldown=%.1f ff=%d\n",
                 rv.nemesis ? "on" : "off",rv_names[rv.phase],rv.health.hp,rv.health.max,
                 rv.health.apples,rv.cooldown,melee_friendly());
    } else if (!strcmp(op, "outfit") || (!*arg && (!strcmp(op, "twin") || !strcmp(op, "naked")))) {
        static const struct { const char *name; int n; } sets[] = {{"hylian", 1}, {"wild", 5}, {"zora", 6}, {"desert", 8}, {"snowquill", 9},
            {"flamebreaker", 11}, {"stealth", 12}, {"climbing", 14}, {"radiant", 17}, {"soldier", 20}, {"rubber", 46}, {"barbarian", 48},
            {"royal", 179}, {"glide", 1006}, {"froggy", 1046}, {"miner", 1051}, {"ember", 1061}, {"charged", 1066}, {"frostbite", 1071},
            {"mystic", 1086}, {"zonaite", 1091}, {"awakening", 1096}, {"depths", 1141}, {"yiga", 1300}};
        int outfit = 0, naked = !strcmp(op, "naked");
        if (!strcmp(op, "outfit")) {
            unsigned size = sizeof sets / sizeof *sets;
            if (!strcmp(arg, "random")) arg = sets[lonk_plat_rand_u32(size)].name;
            for (unsigned i = 0; i < size; ++i)
                if (!strcmp(arg, sets[i].name)) outfit = sets[i].n;
            if (!outfit) return 0;
        }
        rival_end();
        if (naked) twin_reset();
        lonk_twin = !naked;
        lonk_outfit = outfit;
        dress_slot = -1;
        dress_left = 1;
        dress_invalidate();
        if (outfit) lonk_say("[survey] lonk: puts on the %s set\n", arg);
        else lonk_say("[survey] lonk: %s\n", naked ? "back in his underwear" : "twins! he dresses like you");
    } else if (!strcmp(op, "recopy") && !*arg) {
        lonk_recopy = 1;
        lonk_say("[survey] lonk: re-copying your weapons at the next check\n");
    } else if (!strcmp(op, "emote")) {
        static const struct { const char *name; int gait; } names[] = {{"eat", GAIT_EAT}, {"meal", GAIT_MEAL}, {"yuck", GAIT_YUCK},
            {"jump", GAIT_JUMP}, {"sulk", GAIT_SULK}, {"look", GAIT_LOOK}, {"lookup", GAIT_LOOKUP}, {"surprise", GAIT_SURPRISE}};
        for (unsigned i = 0; i < sizeof names / sizeof *names; ++i) {
            if (strcmp(arg, names[i].name)) continue;
            if (!lonk_air) {
                lonk_emote_start(names[i].gait);
                if (names[i].gait == GAIT_JUMP) lonk_jump = LONK_JUMP;
            }
            return 1;
        }
        return 0;
    } else if (!strcmp(op, "hit")) {
        int m = -1;
        for (int i = 0; i < MAD_KINDS; ++i) if (!strcmp(arg, mad_names[i])) m = i;
        if (*arg && m < 0) return 0;
        rival_end();
        lonk_mad_force = m;
        lonk_enter(LONK_MAD, 600);
        lonk_emote_start(GAIT_SURPRISE);
    } else if (!strcmp(op, "pose")) {
        static const struct { const char *name; int gait, cling; } poses[] = {
            {"swim", GAIT_SWIM, 0}, {"tread", GAIT_TREAD, 0}, {"climb", GAIT_CLIMB, 0}, {"cling", GAIT_CLIMB, 1}, {"climbdown", GAIT_CLIMB, 2}, {"climbleft", GAIT_CLIMB, 3}, {"climbright", GAIT_CLIMB, 4}, {"glide", GAIT_GLIDE, 0}, {"swing", GAIT_SWING, 0}, {"fastswim", GAIT_SWIMDASH, 0},
            {"bowidle", GAIT_BOW_CARRY, 0}, {"bowwalk", GAIT_BOW_AIM, 0}, {"bowair", GAIT_BOW_AIR_AIM, 0}, {"off", -1, 0}};
        for (unsigned i = 0; i < sizeof poses / sizeof *poses; ++i) {
            if (strcmp(arg, poses[i].name)) continue;
            lonk_pose = poses[i].gait;
            lonk_cling = poses[i].cling;
            lonk_pose_left = 300;
            lonk_say("[survey] lonk: pose %s\n", arg);
            return 1;
        }
        return 0;
    } else if (!strcmp(op, "surf")) {
        if (!strcmp(arg, "run")) surf.request = 1;
        else if (off) surf.request = -1;
        else if (!query) return 0;
        lonk_say("[survey] surf pose=%d speed=%.2f up=%.3f gap=%.3f samples=%u socket=%u buffers=%u child=%u ik=%u\n",
                 surf.pose,hypotf(surf.v[0],surf.v[2]),surf.up[1],surf.gap,surf.samples,surf.socket,surf.buffers,surf.children,surf.pose?fik_writes-surf.writes:0);
    } else if (!strcmp(op, "ff")) {
        if (on || off || !strcmp(arg, "auto")) melee_ff = on - off;
        else if (*arg && !query) return 0;
        lonk_say("[survey] lonk: friendly fire %s (%s)\n", melee_friendly() ? "on" : "off",
                 melee_ff ? "manual" : "auto in duel");
    } else if (!strcmp(op, "sfx")) {
        if (on || off) sfx.mute = off;
        else if (!query) return 0;
        unsigned active=0;
        for (unsigned i=0;i<S_COUNT;i++) active+=!!sfx.slots[i].left;
        lonk_say("[survey] lonk: sfx %s active=%u starts=%u positions=%u stops=%u ended=%u id=%u calls=%u bank_mask=%u\n",
                 sfx.mute ? "off" : "on",active,sfx.starts,sfx.positions,sfx.stops,sfx.ended,
                 sfx_ext.active,sfx_ext.calls,sfx_ext.bank_mask);
        if (query) for (unsigned i = 0; i < S_END-S_JUST; ++i) {
            SoundStats *st = &sfx_ext.stats[i];
            lonk_say("[survey] sfx: id=%u req=%u starts=%u stops=%u busy=%u bank=%u\n",
                     sound_specs[i].id, st->req, st->starts, st->stops, st->busy, st->bank);
        }
    } else if (!strcmp(op, "vfx") && !*arg) {
        lonk_say("[survey] lonk: vfx active=%u gait=%d clock=%.1f fired=%d\n",
                 vfx.active, vfx.gait, vfx.clock, vfx.fired);
        lonk_say("[survey] lonk: elemental=%s key=%s status=%s native=%d owned=%d\n",
                 element.enabled?"on":"off",element_key[element.kind],element_status,element.native,element.owned);
    } else if (!*arg && (!strcmp(op, "nobuddy") || !strcmp(op, "buddyok"))) {
        lonk_no_buddy = op[0] == 'n';
        if (lonk_no_buddy && lonk_kind == LONK_BUDDY && lonk_brain) lonk_phase_left = 0;
        lonk_say("[survey] lonk: buddy mode %s\n", lonk_no_buddy ? "off (whistle still calls him)" : "back on");
    } else if (!*arg && (!strcmp(op, "nostalk") || !strcmp(op, "stalkok"))) {
        lonk_no_stalk = op[0] == 'n';
        if (lonk_no_stalk && lonk_kind == LONK_STALK && lonk_brain) lonk_phase_left = 0;
        lonk_say("[survey] lonk: stalk mode %s\n", lonk_no_stalk ? "off" : "back on");
    } else return guest_mood(op, arg);
    return 1;
}
#endif

int lonk_guest_command(const char *line) {
#if LONK_GUEST_ALLOW_ACTIVE
    if (!line || !lonk_active || config.mode != LONK_GUEST_FULL || !guest_dispatch(line)) return 0;
    guest_status();
    return 1;
#else
    (void)line;
    return 0;
#endif
}

#if LONK_GUEST_ALLOW_ACTIVE
static void guest_chords(uint64_t frame, uint32_t held, uint32_t pressed) {
    if (held & LONK_BTN_INVALID) {
        guest.armed = 0;
        return;
    }
    const uint32_t shoulders = LONK_BTN_L | LONK_BTN_R;
    const uint32_t pad = LONK_BTN_DUP | LONK_BTN_DDOWN | LONK_BTN_DLEFT | LONK_BTN_DRIGHT;
    uint32_t edge = pressed & pad, directions = (held | pressed) & pad;
    if (config.mode != LONK_GUEST_FULL || !config.enable_chords || (directions & (directions - 1))) {
        guest.armed = 0;
        return;
    }
    if (!(held & shoulders) && !directions) guest.armed = 1;
    if (!guest.armed || (held & shoulders) != shoulders || !edge) return;
    guest.armed = 0;
    if (guest.chord && frame - guest.last_chord < 12) return;
    guest.last_chord = frame;
    guest.chord = 1;
    if (!stalk_left) guest.apply = 1;
    if (edge == LONK_BTN_DUP) {
        guest.preset = (guest.preset + 1) % 4;
        guest.apply = 1;
    } else if (edge == LONK_BTN_DDOWN) {
        guest.stay = !guest.stay;
        guest.apply = 1;
    } else if (edge == LONK_BTN_DLEFT) {
        lonk_twin = !lonk_twin;
        if (!lonk_twin) twin_reset();
        lonk_outfit = 0;
        dress_slot = -1;
        dress_left = 1;
        dress_invalidate();
    } else guest.summon = 1;
}

static void guest_apply_preset(void) {
    rival_end();
    stalk_left = 216000000;
    stalk_stop = 1.5f;
    stalk_speed = 2.5f;
    lonk_brain = 0;
    int full = config.mode == LONK_GUEST_FULL;
    if (!full) {
        lonk_reset_motion();
        twin_reset();
        surf = (struct surf_state){0};
        pillion = (struct pillion_state){0};
        sail = (struct flight){0};
        coop_active = lonk_enemy_left = lonk_emote_left = 0;
    }
    /* A rivalry saves Buddy as the return mood. rival_begin enters Duel
       immediately or starts the Nemesis hide/ambush sequence. */
    int preset = full && !guest.stay ? guest.preset : 0;
    lonk_home = guest.stay ? LONK_STAY : preset == 1 ? LONK_FIGHT : LONK_BUDDY;
    lonk_enter(lonk_home, stalk_left);
    if (preset == 2) rival_begin(RV_ACTIVE);
    if (preset == 3) rival_begin(RV_HIDE);
    guest.apply = 0;
}

/* Use the shared clock, floor queries, animation and placement in M1. Keep
   all encounter, traversal and independent action selection in Full. */
static void guest_follow(uint64_t frame, uintptr_t player, int summon) {
    struct step_ctx ctx = {.frame = frame, .player = player, .ground_src = "follow"};
    if (!step_clock_and_player(&ctx)) return;
    float *a = lonk_anchor, *p = ctx.p;
    if (!lonk_anchored && (!read_at(stalkers[0].actor, ACTOR_POS, a, sizeof lonk_anchor) || !valid_xyz(a))) return;
    lonk_anchored = 1;
    float dx = p[0] - a[0], dz = p[2] - a[2], d = hypotf(dx, dz);
    float hx = d > .01f ? dx/d : ctx.fx, hz = d > .01f ? dz/d : ctx.fz;
    lonk_speed = 0;
    if (summon || (!guest.stay && (d > 18 || fabsf(p[1] - a[1]) > 8))) {
        float near[2], h;
        spot_near(p, ctx.fx, ctx.fz, near);
        if ((near[0] == p[0] && near[1] == p[2]) ||
            !ray_height(near[0], near[1], p[1]+1, p[1]-1, &h)) return;
        lonk_reset_motion();
        a[0] = near[0]; a[1] = h; a[2] = near[1];
    } else if (!guest.stay && d > stalk_stop) {
        float speed = fminf(lonk_v + LONK_ACCEL * lonk_dt, d > 6 ? LONK_SPRINT : LONK_RUN);
        float step = fminf(d - stalk_stop, lonk_dt * speed), h;
        float x = a[0] + hx*step, z = a[2] + hz*step;
        float up;
        if (!ray_blocked(a, hx, hz, step) && ray_floor(x, z, a[1]+.7f, a[1]-1, &h, &up) && up > .6f) {
            a[0] = x; a[1] = h; a[2] = z;
            lonk_speed = step / lonk_dt;
        }
    }
    lonk_v = lonk_speed;
    ctx.hx = hx; ctx.hz = hz; ctx.ground = a[1];
    pouch_gait(lonk_v > 6 ? GAIT_DASH : lonk_v > 2.5f ? GAIT_RUN :
               lonk_v > .1f ? GAIT_WALK : GAIT_IDLE, lonk_v, frame);
    step_pose_and_transform(&ctx);
}

static void guest_full_effects(uintptr_t player, uint64_t frame) {
    if (sheathe_request) { sheathe_request = 0; lonk_sheathe(); }
    if (surf.pose && (!stalk_left || !lonk_twin)) surf = (struct surf_state){.restore = 1};
    melee_update(player, frame);
    vfx_update(player, frame);
    duel_target(player, frame);
    duel_camera(player, !rival_quiet() && lonk_kind == LONK_DUEL ? duel_link.actor : 0, frame);
    if (!stalk_left) {
        if (surf.restore && stalker_count) board_place(player, stalkers[0].actor, frame);
        mirror_armed = false;
        arrow_cancel(frame, 0);
        if (rival_quiet() || !melee_friendly()) rival_arrow(player, frame, 0);
        sound_update(player, frame);
        rv.cleanup = 0;
        return;
    }
    arrow_update(player, frame);
    if (nock.frame != frame && (nock.arrow || arrow_fuse.watcher)) arrow_cancel(frame, 1);
    sound_update(player, frame);
    rv.cleanup = 0;
    uintptr_t model = (uintptr_t)game_fn(V143_SIG_MODEL);
    if (model && stalker_count) {
        body_track(player, model, frame);
        foot_ik(stalkers[0].actor, frame, lonk_pose >= 0);
        board_place(player, stalkers[0].actor, frame);
    }
}

static int guest_is_inline_ascii(uintptr_t word) {
    if (!(word >> 48)) return 0;
    unsigned printable = 0;
    for (unsigned i = 0; i < 8; ++i, word >>= 8) {
        unsigned c = word & 0xff;
        if (!c) continue;
        if (c < 0x20 || c > 0x7e) return 0;
        ++printable;
    }
    return printable >= 2;
}

/* The resident list covers persistent actors. Dynamically spawned bodies
   can instead be in the creation tree rooted above the Player. A failed
   or truncated traversal cannot authorize another creation. */
static int guest_find_body(struct guest_match *body) {
    uintptr_t resident;
    if (!guest_resident(guest.scene, LONK_ACTOR, body, &resident) || resident != guest.resident) return 0;
    if (body->multiple) return 1;
    uintptr_t node, stack[128];
    if (!ptr_add_checked(guest.player, 0x390, &node)) return 0;
    unsigned depth = 0;
    for (;;) {
        uintptr_t parent;
        if (++depth > 64 || !read_ptr_checked(node, 16, &parent)) return 0;
        parent &= ~(uintptr_t)7;
        if (!parent) break;
        node = parent;
    }
    unsigned sp = 0, seen = 0;
    stack[sp++] = node;
    while (sp) {
        node = stack[--sp];
        uintptr_t children[2];
        if (node < 0x390 || ++seen > 30000 || !read_mem(node, children, sizeof children)) return 0;
        for (unsigned i = 0; i < 2; ++i) if (children[i]) {
            if ((children[i] & 7) || sp == sizeof stack / sizeof *stack) return 0;
            stack[sp++] = children[i];
        }
        uintptr_t actor = node - 0x390, name = 0;
        if (actor == guest.player) continue;
        if (!read_ptr_checked(actor, GAME_ACTOR_NAME, &name)) return 0;
        char probe[16];
        if (!name || !read_mem(name, probe, sizeof LONK_ACTOR)) {
            if (guest_is_inline_ascii(name)) continue;
            return 0;
        }
        if (memcmp(probe, LONK_ACTOR, sizeof LONK_ACTOR)) continue;
        if (!guest_match_actor(actor, LONK_ACTOR, 0, body)) return 0;
        if (body->multiple) break;
    }
    return 1;
}

static void guest_reconcile(uint64_t frame, uintptr_t player_model) {
    struct guest_match match = {0};
    /* In 1.4.3 the PreActor's actor pointer is at +0x20. Poll it through
       the retry delay too. A failed read cannot authorize another spawn. */
    if (spawn_pre) {
        uintptr_t candidate;
        if (!read_ptr_checked(spawn_pre, 0x20, &candidate)) return;
        if (candidate && !guest_match_actor(candidate, LONK_ACTOR, 0, &match)) return;
        if (!match.actor && spawn_left && --spawn_left) return;
    }
    if (!match.actor) {
        if (guest.backoff && !guest.summon) { --guest.backoff; return; }
        if (!guest.summon && !config.auto_spawn && !spawn_pre) return;
        guest.backoff = 30;
    }
    if (!guest_find_body(&match)) return;
    if (match.actor) {
        uintptr_t actor = match.actor, world;
        uint32_t id;
        float pos[3];
        uintptr_t (*model)(uintptr_t) = game_fn(V143_SIG_MODEL);
        if (!model || !read_at(actor, ACTOR_POS, pos, sizeof pos) || !valid_xyz(pos) ||
            !guest_live_id(actor, &id) || id != match.id || !guest_identity()) return;
        uintptr_t body = model(actor);
        if (!body || body == player_model || !read_ptr_checked(body, 0x60, &world) ||
            world != guest.world_ptr) return;
        stalkers[0].actor = actor;
        stalker_id[0] = id;
        strcpy(stalkers[0].name, LONK_ACTOR);
        stalker_count = 1;
        spawn_pre = spawn_left = lonk_respawn_left = 0;
        lonk_gait = dress_slot = -1;
        pouch_idle_left = 30;
        pouch_idle_tries = 10;
        dress_left = 60;
        dress_begin(actor, id, frame);
        guest.multiple = match.multiple;
        guest_spawn_submitted = 1;
        guest.summon = 0;
        return;
    }
    /* Keep looking for a late body after the last automatic attempt. */
    if (!guest.summon && (!config.auto_spawn || guest.attempts >= 3)) { guest.backoff = 120; return; }
    if (!guest_identity()) return;
    guest.summon = 0;
    spawn_body = 1;
    lonk_anchored = 0;
    guest_spawn_submitted = 0;
    spawn_request("lonk", LONK_ACTOR, (float[]){4, 0, 0}, frame, guest.player);
    if (guest_spawn_submitted) {
        ++guest.attempts;
        guest.backoff = 120;
        lonk_plat_invalidate();
    }
}

/* Sample once per admitted tick. Keep the synthetic epoch across pauses,
   but never charge paused time to gameplay. Preserve hitches for the step
   discontinuity check, which caps movement separately from wall time. */
static void guest_frame_clock(uint64_t frame) {
    const uint64_t nominal = UINT64_C(16666667);
    uint64_t now = lonk_ops.monotonic_ns ? lonk_ops.monotonic_ns(lonk_ops.ctx) : 0;
    if (!now) {
        if (guest.last_mono_ns) guest_clock_rebase = 1;
        lonk_frame_ns = frame * nominal;
    } else {
        uint64_t delta = nominal;
        if (guest.last_mono_ns) {
            delta = now > guest.last_mono_ns ? now - guest.last_mono_ns : UINT64_C(8333333);
            if (delta > UINT64_C(250000000)) delta = UINT64_C(250000000);
        }
        lonk_frame_ns += delta;
    }
    guest.last_mono_ns = now;
}
#endif

void lonk_guest_tick(uint64_t frame, uint32_t btn_held, uint32_t btn_pressed) {
#if !LONK_GUEST_ALLOW_ACTIVE
    (void)btn_held; (void)btn_pressed;
    lonk_guest_observe_tick(frame, NULL);
#else
    lonk_obs_snapshot s;
    /* An observation may be replayed to readers, never to a mutating tick. */
    if ((guest.sampled && frame == guest.sample.frame) ||
        !lonk_guest_observe_tick(frame, &s) || !s.world_ready || s.paused_or_menu ||
        !lonk_active || !lonk_ops.write_bytes || config.mode == LONK_GUEST_OBSERVE) return;
    guest_frame_clock(frame);
    uintptr_t player = s.player;
    uintptr_t (*model)(uintptr_t) = game_fn(V143_SIG_MODEL);
    if (!model || !guest_dependencies() || !guest_identity()) goto held;
    /* The render world requires a validated native getter. Observation
       never calls it. Check it before touching a cached body or PreActor. */
    uintptr_t pm = model(player), world;
    if (!pm || !read_ptr_checked(pm, 0x60, &world)) goto held;
    if (!world || (guest.world_ptr && world != guest.world_ptr)) {
        lonk_guest_reset_world();
        return;
    }
    guest.world_ptr = world;
    if (!release_pending_refs()) goto held;
    guest_chords(frame, btn_held, btn_pressed);
    gear_frame = frame;
    if (stalker_count) {
        if (s.companion_alive && guest_alive()) stalkers_check();
        else if (++guest.body_misses < 3) goto held;
        if (!stalker_count || guest.body_misses >= 3) {
            /* Forget body caches, but only a new world gets a fresh budget. */
            guest_clear_gameplay();
            guest.body_misses = guest.multiple = guest.backoff = 0;
            guest.apply = 1;
            lonk_plat_invalidate();
            goto held;
        }
        guest.body_misses = 0;
    }
    if (spawn_left && !spawn_body) {
        if (!spawn_pre || spawn_pre > UINTPTR_MAX - 0x100) goto held;
        spawn_watch(frame);
        if (!spawn_left) spawn_pre = 0;
    }
    if (!companion_present()) {
        if (spawn_body || !spawn_left) guest_reconcile(frame, pm);
        if (stalker_count && guest_identity()) dress_gate(player, frame, 0);
        goto done;
    }
    if (!guest_identity()) goto held;
    int running = companion_permission(player), resumed = resume_world;
    if (dress_gate(player, frame, running) || !running || pending_count) goto done;
    if (guest.apply) guest_apply_preset();
    int full = config.mode == LONK_GUEST_FULL;
    if (full && !spawn_left && request.kind == 3) {
        spawn_body = 0;
        float at[3];
        if (!survey_spawn_create || !read_ptr(survey_main + SPAWN_MGR) ||
            !spawn_prop_at(player, request.off, at)) {
            report(request.tag, "spawn_unavailable", frame, 0);
        } else {
            spawn_where = at;
            spawn_request(request.tag, request.name, request.off, frame, player);
            spawn_where = NULL;
        }
        request.kind = 0;
    }
    if (full && !stalk_left) {
        // Release duel targets, hitboxes and looping effects even while AI is stopped.
        if (rv.phase) rival_end();
        guest_full_effects(player, frame);
        goto done;
    }
    if (full && !guest.summon) {
        if (!nock.arrow && (arrow_fuse.watcher || arrow_fuse.arrow)) arrow_cancel(frame, 0);
        rival_validate(player);
        lonk_step(frame, player);
        if (stalk_left && !--stalk_left) lonk_say("[survey] lonk: done\n");
    } else guest_follow(frame, player, guest.summon);
    guest.summon = 0;
    if (pouch_idle_left && !--pouch_idle_left && !pouch_anim("PauseMenuWait", 1) && --pouch_idle_tries)
        pouch_idle_left = 30;
    if (dress_left && !--dress_left) dress_run(player);
    if (full && stalker_count) guest_full_effects(player, frame);
    if (lonk_twin && stalker_count) {
        twin_watch(player, resumed);
        if (full) twin_draw(player);
    }
    if (stalker_count) dress_keep(player);
    goto done;
held:
    guest_pause();
    guest.sample.world_ready = 0;
    guest.sample.paused_or_menu = 1;
done:
    guest.sample.companion_alive = guest_alive();
    guest_status();
#endif
}
