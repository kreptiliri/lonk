#if defined(TOTK_GAME_V143) || defined(LONK_TEST_HOST)
#ifndef LONK_V143_ABI_H
#include "v143_abi.h"
#endif
#ifndef LONK_SIM_H
#include "lonk_sim.h"
#endif
#endif

#ifndef LONK_PLATFORM_H
#define LONK_PLATFORM_IMPLEMENTATION
#include "lonk_platform.h"
#endif

#ifndef GUEST_CACHE
#define GUEST_CACHE(var) ((void)0)
#endif
#ifndef GUEST_CACHE_VAL
#define GUEST_CACHE_VAL(type, var, ...) ((void)0)
#endif

#ifndef LONK_TARGET_GUEST
/* Hot reload (TOTK_LONK_PLUGIN=<lonk.dylib>): world_survey.c built with -DLONK_PLUGIN as a dylib takes over the survey
   while the game runs. The app's own copy loads it at start and again whenever the file changes or on "survey reload"
   (see the end of survey.c). Lonk's state is marked KEEP and copied over from the running copy, so he carries on. */
#ifdef LONK_PLUGIN
#define runtime_survey_init lonk_plugin_init
#define runtime_survey_command lonk_plugin_command
#define runtime_survey_tick lonk_plugin_tick
#define runtime_survey_cancel_user lonk_plugin_cancel_user
#else
#define runtime_survey_init survey_local_init
#define runtime_survey_command survey_local_command
#define runtime_survey_tick survey_local_tick
#define runtime_survey_cancel_user survey_local_cancel_user
#endif
#define KEEP __attribute__((section("__DATA,__lonk_keep")))
#define KEEP_DESC_MAGIC 0x4b454550u /* "KEEP" */
struct keep_desc { uint32_t magic, flags; const char *name; void *ptr; size_t size; };
_Static_assert(sizeof(struct keep_desc) == 32, "keep_desc must be 32 bytes");
#ifndef LONK_TEST_HOST
#define KEEP_REG(var) KEEP_REG_AS(#var, var)
#define KEEP_REG_AS(label, var) \
    static const struct keep_desc keep_desc_##var \
    __attribute__((used, aligned(8), no_sanitize("address"), section("__DATA,__lonk_keep_desc"))) = \
        { KEEP_DESC_MAGIC, 0u, (label), &(var), sizeof(var) }
#else
#define KEEP_REG(var) _Static_assert(1, "test host")
#define KEEP_REG_AS(label, var) _Static_assert(1, "test host")
#endif

#else
#define KEEP
#define KEEP_REG(var)
#define KEEP_REG_AS(label, var)
#endif

#define LONK_ACTOR "zzLonkActor"
static int __attribute__((unused)) is_lonk_name(const char *s) { return s && !strcmp(s,LONK_ACTOR); }

enum { SCENE_SLOT = GAME_ADDR(0x4663f08), FORCE_MATRIX = GAME_ADDR(0x69a18c), ACTOR_POS = GAME_ACTOR_POS, ACTOR_ROT = GAME_ACTOR_ROT };
static uintptr_t survey_main;
static void (*survey_force)(void *, const float *, uint32_t);
#ifndef LONK_TARGET_GUEST
static _Atomic int survey_enabled;
#endif
/* "survey spawn <tag> <ActorName>": one actor 2 m in front of the player and 1.5 m up, through the game's own
   engine::actor::ActorMgr::requestCreateActorAsync (game_version.h). Test profile only, like the rest of the survey. */
#if defined(GAME_ADDR_0xa5fdf8) && defined(GAME_ADDR_0x46479e0)
/* The unity build uses SURVEY_SPAWN to include the companion modules.
   Only 1.4.3 has their physics, body and gear ABI. Basic spawn also works on 1.0.0. */
#define SURVEY_ACTOR_SPAWN 1
#ifdef TOTK_GAME_V143
#define SURVEY_SPAWN 1
#endif
enum { SPAWN_CREATE = GAME_ADDR(0xa5fdf8), SPAWN_MGR = GAME_ADDR(0x46479e0), SPAWN_WATCH_FRAMES = 300 };
/* engine::actor::BaseProcMgr::CreateArg, 0x98 bytes (layout documented by totk-lotuskit structs/engineActor.hpp; the
   reads of +0x48..+0x88 in requestCreateActorAsync are the same in 1.0.0 and 1.4.3). Strings in this sead are one pointer. */
struct spawn_create_arg {
    float position[3];        /* 0x00 */
    float rotation[9];        /* 0x0c, row-major */
    float scale[3];           /* 0x30 */
    const char *name;         /* 0x40 sead::SafeString, "" */
    uint8_t flags48[8];       /* 0x48 */
    uint8_t flags50[4];       /* 0x50 (+0x50 set: a different heap path) */
    uint32_t pad54;
    void *blackboard_info;    /* 0x58 bb::InitInfo*, may be null */
    void *blackboard_60;      /* 0x60 */
    void *parent, *dependent, *creator, *creator_rtti, *instance_heap;   /* 0x68 .. 0x88 */
    uint8_t transform_flags;  /* 0x90: 1 position, 2 rotation, 4 scale */
    uint8_t pad91[7];
};
_Static_assert(sizeof(struct spawn_create_arg) == 0x98, "CreateArg is 0x98 bytes");
_Static_assert(offsetof(struct spawn_create_arg, blackboard_info) == 0x58 && offsetof(struct spawn_create_arg, instance_heap) == 0x88 &&
               offsetof(struct spawn_create_arg, transform_flags) == 0x90, "CreateArg layout");
/* (ActorMgr*, const SafeString& name, const CreateArg&, CreateWatcherRef*, CreatePriority, PreActor*, ActorFile*,
   sead::Function*, bool, Result*, PreActor** out). The bool is the first stack slot: passed as a full 64-bit word so the
   Apple and AAPCS64 stack layouts agree (bool at [sp], Result* at [sp+8], PreActor** at [sp+0x10] in the game). */
typedef bool (*spawn_create_fn)(void *, const char *const *, const struct spawn_create_arg *, void *, uint32_t, void *,
                                void *, void *, uint64_t, uint32_t *, void **);
static spawn_create_fn survey_spawn_create;
static KEEP uintptr_t spawn_pre;
static KEEP unsigned spawn_left;
static KEEP char spawn_name[64], spawn_tag[64];
KEEP_REG(spawn_pre); KEEP_REG(spawn_left); KEEP_REG(spawn_name); KEEP_REG(spawn_tag);
#endif
#ifdef SURVEY_SPAWN
/* Lonk: every body piece spawned by "survey spawn" is placed each frame at one anchor (so the pieces read as one figure),
   through forceSetMatrix, yaw only. "survey stalk <frames> [m/s [stop m]]" walks it to the player; "survey lonk ..." runs
   the behaviours or the dice brain. Survives your input (you're playing). */
enum { STALK_MAX = 16, TRAIL_MAX = 512 };
enum { LONK_STALK, LONK_BLOCK, LONK_BEHIND, LONK_WANDER, LONK_GIFT, LONK_FLEE, LONK_PARTY, LONK_BUDDY, LONK_FIGHT, LONK_HIDE, LONK_MAD, LONK_RACE, LONK_PHOTO, LONK_SPAR, LONK_STAY, LONK_DUEL, LONK_KINDS };
static const char *const lonk_names[LONK_KINDS] = {"stalk", "block", "behind", "wander", "gift", "flee", "party", "buddy", "fight", "hide", "mad", "race", "photo", "spar", "stay", "duel"};
enum { GROUND_PLAYER, GROUND_PHYSICS, GROUND_TRAIL, GROUND_TERRAIN, GROUND_MODES };
static const char *const ground_names[GROUND_MODES] = {"player", "physics", "trail", "terrain"};
static KEEP int pouch_request, height_request;
static KEEP char peek_request[256];   /* "survey peek <base> <hex off>... <bytes>", read on the next game frame */
static KEEP char pouch_anim_name[64];   /* "survey pouchanim <Name> [slot]" */
static KEEP int pouch_anim_slot;
static KEEP int pouch_place_request, anim_info_request;
static KEEP char drop_request[64];   /* "survey drop <name prefix|all>" */
static KEEP unsigned pouch_idle_left, pouch_idle_tries;   /* a fresh PouchPlayer starts Nml_Wait once its animation chain is up */
static KEEP int dress_slot = -1;   /* "survey equip <slot> <Name|->": one slot; otherwise "survey dress" does head, upper, lower and the arm */
static KEEP char dress_name[64];
static KEEP int lonk_outfit;   /* "survey lonk outfit <set>": an armor set's number (Armor_<n>_Head/Upper/Lower), 0 = his own look */
static KEEP int lonk_twin;   /* "survey lonk twin": he wears what you wear (and changes when you do); "survey lonk naked" undoes it */
static int lonk_watch_cmds;   /* "survey peek watchcmds": log the player's slot commands whenever they change */
static KEEP int dress_dye;   /* "survey equip <slot> <Name> [dye]": the colour variation, -1 = default, 0 = blue */
static KEEP unsigned dress_left, dress_watch;
static KEEP int lonk_gait = -1;   /* the gait last set on PouchPlayer (pouch_gait), -1 = not yet */   /* a fresh PouchPlayer gets dressed 60 frames in; then isAllCreated is logged */
static KEEP struct { uintptr_t actor; char name[64]; } stalkers[STALK_MAX];
/* Parallel to the retained table so existing plugin snapshots remain compatible.
   On the first tick after reload seed IDs only after name and position checks. */
static KEEP uint32_t stalker_id[STALK_MAX];
static KEEP unsigned stalker_count, stalk_left, lonk_phase_left;
static KEEP float stalk_speed = 2.5f, stalk_stop = 1.5f;
static KEEP int lonk_kind, lonk_brain, lonk_entered, lonk_anchored, lonk_gifted, ground_mode = GROUND_TERRAIN, spawn_body = 1;
static KEEP float lonk_anchor[3], lonk_wander[3], lonk_flee[2];
#define LONK_RUN 5.7f      /* m/s, measured off Link: running (holding forward) */
#define LONK_SPRINT 9.0f   /* and sprinting */
#define LONK_WALK 2.0f     /* the speed Link's walk clip plays at rate 0.9 (his tree's frame controller) */
#define LONK_GRAVITY 32.0f   /* m/s/s: Link's standing jump, traced frame by frame, is 0.64 m high and 0.4 s long (3 times real gravity) */
#define LONK_JUMP 6.4f       /* and leaves the ground at 6.4 m/s */
/* Link speeds up and brakes over a few frames (traced from your own runs: standing to 7.5 m/s in about 6 frames, a 9.9 m/s
   sprint to a stop in about 13, half a metre to 0.7 of sliding); he used to go 0 -> 5.7 m/s and back in one frame */
#define LONK_ACCEL 60.0f   /* m/s/s */
#define LONK_BRAKE 45.0f
static KEEP float lonk_v;   /* the speed he moves at (m/s), speeding up and braking like that */
/* How long the frame was, in seconds. The game animates by real time: on the sky island it ran at about 40 frames a
   second, and his clips went 1.5 times as far each frame as at 60. Everything here used to count 1/60 s a frame, so
   there he moved at two thirds of his speed under legs going at full speed, and fell at less than half his gravity.
   Taken from his own body's clip clock (+0x1ec counts the frame's real time in 30ths of a second, whatever rate we set:
   checked by tripling the rate), so his moves and his legs stay in step, and it's steadier than the wall clock between
   two of our frames (23 to 25 ms where the wall clock said 17 to 37); a new clip starts it over: the wall clock then. */
static float lonk_dt = 1 / 60.0f, lonk_dt_wall = 1 / 60.0f;
static inline uint64_t lonk_step_time_ns(void) {
#ifdef LONK_TARGET_GUEST
    return lonk_frame_ns;
#else
    return lonk_plat_time_ns();
#endif
}
static float ease(float per_60th) { return 1 - powf(1 - per_60th, lonk_dt * 60); }   /* a smoothing made for 60 a second, for this frame */
/* His timers (moods, emotes, cooldowns, "lost for 3 s") count 60ths of a second, not frames: at 40 frames a second they
   all lasted 1.5 times as long. This many 60ths went by this frame (0 to 4; the remainder carries over). */
static unsigned lonk_ticks = 1;
static unsigned tick_down(unsigned x) { return x > lonk_ticks ? x - lonk_ticks : 0; }
static KEEP float lonk_goto[2], lonk_goto_speed = LONK_RUN;   /* "survey lonk goto <right> <forward> [m/s]": the next wander goes to this spot (metres from the player) */
static KEEP int lonk_goto_set;
static int lonk_sneak;
static float step_age, sneak_release, sneak_fit;
static uint64_t sneak_fit_frame;
static unsigned test_impact;
static unsigned test_sneak, test_step, test_lock, test_combo;
static int test_dodge, test_guard_sword, test_blunt, test_jump_cut, test_charge;
static float lonk_test_land;   /* one vertical test hop, consumed on the game thread */
static KEEP int lonk_emote, lonk_emoted;   /* a one-off emote (its gait: GAIT_LOOK, GAIT_EAT...) he's doing instead of moving, once per mood */
static KEEP unsigned lonk_emote_left, lonk_emote_late;   /* frames left; frames it's waited to start (those don't count, up to a second) */
static KEEP int lonk_air;   /* in the air */
static int lonk_sparring;   /* fighting beside you: at the enemy, swinging */
static unsigned lonk_you_swung;   /* frames since your last swing */
static int lonk_you_camera, lonk_photo_there;   /* your camera is up (1, 2 = a selfie); he's in your shot */
static int lonk_climb, lonk_you_climb;   /* he's climbing a wall (you were, above him); your body plays a climb */
static int lonk_climb_dir;   /* on the wall: 1 up, -1 down, 0 waiting below you (his climb clip forwards, backwards, still) */
static float lonk_climb_gap = 0.6f;   /* "survey lonk climbgap <m>": how far off the wall he climbs at his chest and hands (0.45 put his hands and feet in it, seen) */
enum { CLIMB_STILL, CLIMB_UP, CLIMB_DOWN, CLIMB_LEFT, CLIMB_RIGHT };
static int lonk_climb_clip = CLIMB_UP;   /* which of Link's climbs he plays (the mod's: up, down, left, right, hanging still) */
static float lonk_climb_speed;   /* (and how fast he goes that way, m/s) */
static int lonk_climb_flip;   /* "survey lonk climbflip": left and right the other way round (a test) */
static int lonk_climb_upright;   /* "survey lonk climbupright": his climbs through the root's bone blender, with the standing hips (the old way, a test) */
static float climb_vy, climb_from;   /* (on the wall: how fast up, m/s; where he started) */
static int climb_side;   /* (which side of you he climbs on: 1 or -1, 0 not picked yet) */
static float climb_side_v;   /* (how fast he slides sideways, m/s: his climb plays then too) */
static int climb_side_dir;   /* (and which way: 1 along the wall's left, as he faces it, -1 right) */
static float climb_tilt;   /* (how far the wall leans back over him, radians: he leans in with it) */
static float climb_fit_d, climb_fit_t;   /* (on the wall: how much nearer than lonk_climb_gap, and how far he leans in, both from his hands and toes) */
static float climb_c_hand = NAN, climb_c_foot = NAN;   /* (this frame: his nearest hand's and toe's gap to the wall, - = in it; NAN unknown) */
static float climb_c_part[4] = {NAN, NAN, NAN, NAN}, climb_c_lat[4];   /* (and each one's: hand L, hand R, toe L, toe R; how far to his left along the wall) */
static float climb_yaw;   /* (on the wall: how far he's turned off square to it, radians, so his hands and toes on both sides touch it) */
static int lonk_you_climbjump;   /* (your body plays a climb jump) */
static unsigned lonk_fake_climbjump;   /* "survey lonk testjump": as if you climb-jumped (frames) */
static float climb_jump_t = -1, climb_jump_y0;   /* (his climb jump: how far into it, s, -1 none; where it started) */
static unsigned climb_fit_age = 999;   /* (frames since his hands or toes were last seen: off screen they aren't) */
static int lonk_climb_test;   /* "survey lonk testclimb <up m> <sideways m>|off": on the wall nearest him, with no one climbing: a test */
static float climb_test_up, climb_test_side, climb_test_at[3];
static unsigned lonk_fake_climb, lonk_fake_glide, lonk_fake_enemy, lonk_fake_run;   /* "survey peek fakeclimb|fakeglide|fakeenemy|fakerun": tests, 10 s */
static float lonk_fake_at[3];   /* (fakeenemy: where the "enemy" is: 6 m east of you, or "fakeenemy x y z") */
static float climb_n[2];   /* the wall's way out (horizontal) */
static unsigned climb_left;   /* 15 s at most up one wall */
static int grabbing, grab_samples;
static float grab_time, regrab_delay, swim_burst;
static unsigned shore_samples, dry_samples;
static float dry_weight = 1;
static uint64_t fit_frame;
static int lonk_swim;   /* in deep water: he swims (or treads water) with the surface at his chest */
static float lonk_swim_lift = 1.5f;   /* "survey lonk swim <lift> <tread lift> <pitch> <push>": swimming, how much higher */
static float lonk_tread_lift = 0;   /* treading water, how much higher (both: his own root bones put him low in the water) */
static float lonk_swim_pitch = 0;      /* swimming, degrees head up (20 put his arms and face up out of the water, seen) */
static int lonk_dive;   /* he's diving into water, head first (a high fall: lonkmod40's "Burning" under his fall) */
/* Water entry: carry the dive below the surface before changing pose. The clock
   is in seconds, not frames. Depth is measured from the surface to his anchor. */
static float plunge_time, plunge_depth, plunge_start;
#define PLUNGE_DOWN 0.26f
#define PLUNGE_END 0.72f
static float plunge_y(float t, float start, float depth) {
    if (t < PLUNGE_DOWN) {
        float left = 1 - t / PLUNGE_DOWN;
        return (start + depth)*left*left - depth;
    }
    float u = fminf(1, (t - PLUNGE_DOWN)/(PLUNGE_END - PLUNGE_DOWN));
    return -depth + (depth - 1.4f)*u*u*(3 - 2*u);
}
static KEEP float lonk_dive_height = 5.5f;   /* "survey lonk diveheight <m>": from this high over the water he dives (Link: 5.1 no, 6.1 yes) */
static float lonk_swim_sink;   /* (the swim's height in use: his actor is that much over where a standing Link would be) */
static KEEP int lonk_pop_frames = 2;   /* "survey lonk popframes <n>" (-1 = off): onto or off a wall, frames till the new clip shows (measured: 2) */
static float lonk_pop[3];   /* (drawn only: his body is placed this far from his actor's place, eased out; see "clip cuts" below) */
static KEEP float lonk_push_speed = 8.0f;   /* (m/s: how fast he steps out of your way; survey lonk pushspeed <m/s>) */
static KEEP int lonk_out_frames = 2;   /* "survey lonk outframes <n>": out of the water, frames till the run clip shows (2: measured, see below) */
static unsigned lonk_swim_delay = 1;   /* "survey lonk swimdelay <frames>": the game shows a new clip that many frames after the switch */
static float lonk_swim_push = 0.35f;   /* swimming, how much his speed surges with each stroke (yours does, his was smooth) */
static int lonk_swim_gait = -1;   /* (GAIT_TREAD, GAIT_SWIM or GAIT_SWIMDASH: which of them he's in; -1 not yet) */
#define LONK_SWIM 2.5f   /* m/s in the water (a guess: Link's swim is slow) */
/* The walk, run and dash clips carry Link forward by themselves (their Root bone, about 3 m a loop). The mod takes his
   Skl_Root and Root from a standing clip (a bone blender over all of PauseMenuWait), so his body stays where he's placed:
   undoing the drift in here never quite matched the game's blend, and he snapped at every stop. */
static KEEP float lonk_rate;   /* the clip rate last set on his body */
/* His run's bounce went with the drift (both are the Root bone, which the mod takes from a standing clip): he ran level,
   "pressed", I said. So it's put back here, twice a stride (each step) on his loop: metres up and down, and where
   in the loop he's lowest. "survey lonk bob <metres> <phase>" while playing. The sprint keeps its own (in other bones).
   Weapons out, a quarter more: the weapon's run clip has less bounce of its own than the run (tested: lower). */
static KEEP float lonk_bob[2] = {0.04f, 0.0f};   /* 4 cm: by eye ("PERFECT") */
static KEEP uintptr_t lonk_body;   /* his body's animation slot (the one playing PauseMenuWait), found by pouch_gait */
static KEEP int lonk_trace;   /* "survey lonk trace": his and the player's positions every 3 frames */
static unsigned lonk_you_moved;   /* frames since you teleported (lonk_step: he pops next to you) */
static unsigned lonk_teleports;   /* (how many times he's been put somewhere over a metre away in one go, by us: the recorder tells a teleport from a snap) */
static KEEP unsigned lonk_respawn_left;   /* his body vanished (you died, a loading zone) while the brain runs: he's back after this */
static KEEP float trail[TRAIL_MAX][3];   /* the player's recent footsteps: ground heights Lonk can stand on */
static KEEP unsigned trail_count, trail_head;

KEEP_REG(pouch_request); KEEP_REG(height_request); KEEP_REG(peek_request);
KEEP_REG(pouch_anim_name); KEEP_REG(pouch_anim_slot); KEEP_REG(pouch_place_request);
KEEP_REG(anim_info_request); KEEP_REG(drop_request); KEEP_REG(pouch_idle_left); KEEP_REG(pouch_idle_tries);
KEEP_REG(dress_slot); KEEP_REG(dress_name); KEEP_REG(lonk_outfit); KEEP_REG(lonk_twin);
KEEP_REG(dress_dye); KEEP_REG(dress_left); KEEP_REG(dress_watch); KEEP_REG(lonk_gait);
KEEP_REG(stalkers); KEEP_REG(stalker_id); KEEP_REG(stalker_count); KEEP_REG(stalk_left);
KEEP_REG(lonk_phase_left); KEEP_REG(stalk_speed); KEEP_REG(stalk_stop);
KEEP_REG(lonk_kind); KEEP_REG(lonk_brain); KEEP_REG(lonk_entered); KEEP_REG(lonk_anchored);
KEEP_REG(lonk_gifted); KEEP_REG(ground_mode); KEEP_REG(spawn_body);
KEEP_REG(lonk_anchor); KEEP_REG(lonk_wander); KEEP_REG(lonk_flee); KEEP_REG(lonk_v);
KEEP_REG(lonk_goto); KEEP_REG(lonk_goto_speed); KEEP_REG(lonk_goto_set);
KEEP_REG(lonk_emote); KEEP_REG(lonk_emoted); KEEP_REG(lonk_emote_left); KEEP_REG(lonk_emote_late);
KEEP_REG(lonk_air); KEEP_REG(lonk_dive_height); KEEP_REG(lonk_pop_frames);
KEEP_REG(lonk_push_speed); KEEP_REG(lonk_out_frames); KEEP_REG(lonk_rate);
KEEP_REG(lonk_bob); KEEP_REG(lonk_body); KEEP_REG(lonk_trace); KEEP_REG(lonk_respawn_left);
KEEP_REG(trail); KEEP_REG(trail_count); KEEP_REG(trail_head);
#endif
#ifndef LONK_TARGET_GUEST
#ifndef LONK_PLUGIN   /* the app's: the plugin uses these through it */
_Atomic int runtime_survey_pending;
#endif
/* The frame-end sync, read by hle_nvn.c (built once for all versions): *(sys+[0]), then +[1] through one more pointer if
   [1] >= 0. 1.4.3's frame controller (main+0x2db94c) first waits on *(*(sys+0x150)+0x78), found with TOTK_SURVEY_DEBUG. */
#if defined(LONK_PLUGIN)
#elif defined(TOTK_GAME_V143)
const int32_t runtime_survey_sync[2] = {0x150, 0x78};
#else
const int32_t runtime_survey_sync[2] = {0x1d8, -1};
#endif
static pthread_mutex_t survey_lock = PTHREAD_MUTEX_INITIALIZER;
#endif
static KEEP struct { int kind; char tag[64]; float xyz[3]; unsigned hold; char name[64]; float off[3]; } request;
static KEEP unsigned hold_left;
static KEEP float hold_xyz[3];
static KEEP char hold_tag[64];
KEEP_REG(request); KEEP_REG(hold_left); KEEP_REG(hold_xyz); KEEP_REG(hold_tag);
#ifdef LONK_TARGET_GUEST
#define lonk_say lonk_plat_log
#else
static _Thread_local int in_tick;
static uint64_t tick_ns_sum, tick_ns_max;   /* time spent in the survey's frame tick, since the last stats line */
static unsigned tick_n;
#ifdef SURVEY_SPAWN
static uint64_t part_ns[7];   /* of it: step, stalkers check, twin_draw, dress_keep, combat, body+ik, rec */
#define PART(i, x) do { uint64_t t_ = lonk_plat_time_ns(); x; part_ns[i] += lonk_plat_time_ns() - t_; } while (0)

/* his decisions ("[survey] lonk: ..." lines): printed, and kept for the flight recorder's next frame, so a mark shows
   what he decided on the frame he decided it (they were only in the game log, with no frame to line them up by) */
/* Leaf lock: callers may already hold survey_lock. */
static pthread_mutex_t said_lock = PTHREAD_MUTEX_INITIALIZER;
static char lonk_said[200];
static void lonk_say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void lonk_say(const char *fmt, ...) {
    char buf[400];
    va_list ap;
    va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    fprintf(stderr, "%s", buf);
    const char *t = strncmp(buf, "[survey] lonk: ", 15) ? buf : buf + 15;
    size_t m = strcspn(t, "\n");
    pthread_mutex_lock(&said_lock);
    size_t n = strlen(lonk_said);
    if (n + 3 + m < sizeof lonk_said) { if (n) { memcpy(lonk_said + n, " ; ", 3); n += 3; } memcpy(lonk_said + n, t, m); lonk_said[n + m] = 0; }
    pthread_mutex_unlock(&said_lock);
}
static void __attribute__((unused)) lonk_said_take(char *dst, size_t cap) {
    pthread_mutex_lock(&said_lock);
    if (cap) {
        size_t n = strnlen(lonk_said, cap - 1);
        memcpy(dst, lonk_said, n);
        dst[n] = 0;
    }
    lonk_said[0] = 0;
    pthread_mutex_unlock(&said_lock);
}
#endif

#endif

#ifndef LONK_TEST_HOST
static int read_mem(uintptr_t address, void *out, size_t size) {
    if (!address || address > UINTPTR_MAX - size) return 0;
    return lonk_plat_read(address, out, size);
}
static uintptr_t read_ptr(uintptr_t address) { uintptr_t p = 0; return read_mem(address, &p, sizeof p) ? p : 0; }
#endif
static int valid_xyz(const float xyz[3]) {
    return isfinite(xyz[0]) && isfinite(xyz[1]) && isfinite(xyz[2]) &&
           fabsf(xyz[0]) <= 5500 && xyz[1] >= -1500 && xyz[1] <= 3500 && fabsf(xyz[2]) <= 5000;
}
#ifndef LONK_TARGET_GUEST
static void survey_debug_layout(uintptr_t module, uintptr_t scene) {
    static unsigned reports;
    if (!getenv("TOTK_SURVEY_DEBUG") || reports++ >= 3) return;
    fprintf(stderr, "[survey-layout] module=%#llx scene=%#llx\n", (unsigned long long)module, (unsigned long long)scene);
    int count = 0; read_mem(scene + 0x50, &count, 4);
    uintptr_t components = read_ptr(scene + 0x58);
    fprintf(stderr, "[survey-layout] components=%#llx count=%d\n", (unsigned long long)components, count);
    if (count < 1 || count > 256) return;
    for (int i = 0; i < count; ++i) {
        uintptr_t c = read_ptr(components + i * 8), ref = read_ptr(c + 8);
        char name[200] = {0}; read_mem(ref, name, sizeof name - 1);
        int n = 0; read_mem(c + 0x20, &n, 4); uintptr_t links = read_ptr(c + 0x28);
        fprintf(stderr, "[survey-layout] component=%d ptr=%#llx ref=%.199s count=%d links=%#llx\n", i, (unsigned long long)c, name, n, (unsigned long long)links);
        if (i != 13 || n < 1 || n > 64) continue;
        for (int j = 0; j < n; ++j) {
            uintptr_t data = read_ptr(links + j * 0x70 + 8), actor = read_ptr(data + 0x40), actor_name = read_ptr(actor + GAME_ACTOR_NAME);
            char text[64] = {0}; read_mem(actor_name, text, sizeof text - 1);
            fprintf(stderr, "[survey-layout] link=%d data=%#llx actor=%#llx name=%.63s\n", j, (unsigned long long)data, (unsigned long long)actor, text);
        }
    }
}
static uintptr_t player_scene(void) {
    uintptr_t module = read_ptr(survey_main + SCENE_SLOT);
    uintptr_t scene = module ? read_ptr(module + 0x1e8) : 0;
    survey_debug_layout(module, scene);
    return scene;
}
static uintptr_t scene_player(uintptr_t scene) {
    int count = 0;
    if (!scene || !read_mem(scene + 0x50, &count, 4) || count < 14 || count > 256) return 0;
    uintptr_t components = read_ptr(scene + 0x58);
    uintptr_t resident = components ? read_ptr(components + 13 * 8) : 0;
    if (!resident || !read_mem(resident + 0x20, &count, 4) || count < 1 || count > 64) return 0;
    uintptr_t links = read_ptr(resident + 0x28);
    if (!links) return 0;
    for (int i = 0; i < count; ++i) {
        uintptr_t data = read_ptr(links + (uintptr_t)i * 0x70 + 8);
        uintptr_t actor = data ? read_ptr(data + 0x40) : 0;
        uintptr_t name = actor ? read_ptr(actor + GAME_ACTOR_NAME) : 0;
        char text[7];
        if (name && read_mem(name, text, sizeof text) && !memcmp(text, "Player", 7)) {
            float xyz[3];
            if (read_mem(actor + ACTOR_POS, xyz, sizeof xyz) && valid_xyz(xyz)) return actor;
        }
    }
    return 0;
}
static uintptr_t player_actor(void) { return scene_player(player_scene()); }
#if defined(SURVEY_SPAWN) && defined(TOTK_GAME_V143)
/* Spawned shop props (Mannequin_001_*) crash 0.5 s after the player comes near. The player's interaction search
   (main+0x5e3294) finds the mannequin's type-0x17 entry and main+0x21368b4 -> +0x2136620 looks up the actor's outgoing
   "ForSale" link (main+0x2136510) in the actor link graph ([main+0x3ad74b8]+0x240, node = actor+0x370). In a shop the
   mannequin is linked to its sale item; a spawned one has no link, the lookup returns null, and the incoming-link count
   at main+0x2b05778 (node+0xf4 = head of the incoming list) reads null+0xf4. Ten more callers of that count use the same
   "ForSale" pattern. The count's first eight instructions are reordered so a null node counts 0 incoming links: the
   same words for every real node, and no veneer. Only with TOTK_SURVEY=1 (test profile), Mac only. */
static void survey_patch_null_link_count(Module *m) {
#if TARGET_OS_IPHONE
    (void)m;
#else
    enum { SITE = 0x2b05778 };
    static const uint32_t original[8] = {0xaa0003e8,   /* mov x8, x0 */
                                         0xb940f42b,   /* ldr w11, [x1, #0xf4]: faults when the node is null */
                                         0x2a1f03e0,   /* mov w0, wzr */
                                         0xb9402109,   /* ldr w9, [x8, #0x20] */
                                         0x12b0000a,   /* mov w10, #0x7fffffff */
                                         0xf9401508,   /* ldr x8, [x8, #0x28] */
                                         0x6b0a017f,   /* cmp w11, w10 (the loop's branch target, kept at +0x18) */
                                         0x54000140};  /* b.eq +0x2b057bc (ret) */
    static const uint32_t patched[8] = {0xb9402009,    /* ldr w9, [x0, #0x20] */
                                        0xf9401408,    /* ldr x8, [x0, #0x28] */
                                        0x2a1f03e0,    /* mov w0, wzr */
                                        0xb40001c1,    /* cbz x1, +0x2b057bc: no node, 0 links */
                                        0xb940f42b,    /* ldr w11, [x1, #0xf4] */
                                        0x12b0000a,    /* mov w10, #0x7fffffff */
                                        0x6b0a017f,    /* cmp w11, w10 */
                                        0x54000140};   /* b.eq +0x2b057bc */
    if (SITE + sizeof patched <= m->text_end && !memcmp(m->base + SITE, patched, sizeof patched)) return;   /* already on (a reload) */
    if (SITE + sizeof original > m->text_end || memcmp(m->base + SITE, original, sizeof original)) {
        fprintf(stderr, "[survey] link-count guard off: main+%#x does not match\n", (unsigned)SITE);
        return;
    }
    memcpy(m->base + SITE, patched, sizeof patched);
    fprintf(stderr, "[survey] link-count guard: main+%#x counts 0 links for a null node (spawned mannequins have no ForSale link)\n", (unsigned)SITE);
#endif
}
#endif
void runtime_survey_init(Module *m) {
    const char *enabled = getenv("TOTK_SURVEY");
    if (!enabled || strcmp(enabled, "1")) return;
    const char *owner = getenv("TOTK_SLOT_OWNER"), *profile = getenv("TOTK_PROFILE_DIR");
    char target[PATH_MAX], user[PATH_MAX];
    if (!owner || !strcmp(owner, "user") || !profile || !realpath(profile, target) ||
        (realpath("analysis/phase6-profile", user) && !strcmp(target, user)))
        runtime_fail("TOTK_SURVEY requires an agent-owned session and a separate test profile");
#if defined(TOTK_GAME_V143)
    const uint32_t expected[] = {0xa9bc7bfd, 0xa9015ff8, 0xa90257f6, 0xa9034ff4};   // 1.4.3 inlines the physics call: larger frame
#else
    const uint32_t expected[] = {0xa9bd7bfd, 0xf9000bf5, 0x910003fd, 0xa9024ff4};
#endif
    if (strcmp(m->name, "main") || SCENE_SLOT + 8u > m->size || FORCE_MATRIX + sizeof expected > m->text_end ||
        memcmp(m->base + FORCE_MATRIX, expected, sizeof expected))
        runtime_fail("survey requires verified game-version forceSetMatrix entry");
    survey_main = (uintptr_t)m->base;
    survey_force = (void (*)(void *, const float *, uint32_t))(m->base + FORCE_MATRIX);
#ifdef SURVEY_ACTOR_SPAWN
    /* requestCreateActorAsync's entry: the six register saves are the same in 1.0.0 and 1.4.3, the frame differs */
#if defined(TOTK_GAME_V143)
    const uint32_t spawn_entry[] = {0xa9ba7bfd, 0xa9016ffc, 0x910003fd, 0xa90267fa, 0xa9035ff8, 0xa90457f6, 0xa9054ff4, 0xd10ac3ff, 0xf94037a9, 0x39438408};
#else
    const uint32_t spawn_entry[] = {0xa9ba7bfd, 0xa9016ffc, 0x910003fd, 0xa90267fa, 0xa9035ff8, 0xa90457f6, 0xa9054ff4, 0xd112c3ff, 0xf94037a9, 0x39432408};
#endif
    if (SPAWN_CREATE + sizeof spawn_entry <= m->text_end && SPAWN_MGR + 8u <= m->size &&
        !memcmp(m->base + SPAWN_CREATE, spawn_entry, sizeof spawn_entry))
        survey_spawn_create = (spawn_create_fn)(void *)(m->base + SPAWN_CREATE);
    else fprintf(stderr, "[survey] spawn off: requestCreateActorAsync entry at main+%#x does not match\n", (unsigned)SPAWN_CREATE);
#if defined(TOTK_GAME_V143)
    survey_patch_null_link_count(m);
#endif
#endif
    survey_enabled = 1;
    fprintf(stderr, "[survey] enabled: test profile, game frame-end commands, original forceSetMatrix\n");
}
#endif
static void report(const char *tag, const char *status, uint64_t frame, uintptr_t actor) {
    float xyz[3];
    if (actor && read_mem(actor + ACTOR_POS, xyz, sizeof xyz) && valid_xyz(xyz))
        lonk_plat_log("[survey] tag=%s status=%s frame=%llu actor=%#llx xyz=%.6f,%.6f,%.6f\n",
                tag, status, (unsigned long long)frame, (unsigned long long)actor, xyz[0], xyz[1], xyz[2]);
    else lonk_plat_log("[survey] tag=%s status=%s frame=%llu actor=0\n", tag, status, (unsigned long long)frame);
}
#ifdef SURVEY_ACTOR_SPAWN
#ifdef SURVEY_SPAWN
/* The created actor, once the PreActor holds it: a pointer in the PreActor's first 0x100 bytes whose actor name is the
   requested one (1.2.1 keeps it at +0x20; found by name here so a moved field shows in the log instead of misreading). */
static int companion_present(void) {
    for (unsigned i = 0; i < stalker_count; ++i)
        if (is_lonk_name(stalkers[i].name)) return 1;
    return 0;
}
static int stalker_live(unsigned i) {
    uintptr_t actor = stalkers[i].actor;
    char text[64] = {0};
    float pos[3];
    uint32_t id;
    if (!actor || !read_mem(actor + 0x10, &id, sizeof id) || !id ||
        (stalker_id[i] && stalker_id[i] != id) ||
        !read_mem(read_ptr(actor + GAME_ACTOR_NAME), text, sizeof text - 1) ||
        strcmp(text, stalkers[i].name) ||
        !read_mem(actor + ACTOR_POS, pos, sizeof pos) || !valid_xyz(pos)) return 0;
    stalker_id[i] = id;
    return 1;
}
#endif
static uintptr_t spawn_find_actor(unsigned *at) {
    for (unsigned off = 0; off < 0x100; off += 8) {
        uintptr_t actor = read_ptr(spawn_pre + off), name = actor ? read_ptr(actor + GAME_ACTOR_NAME) : 0;
        char text[64] = {0};
        if (name && read_mem(name, text, sizeof text - 1) && !strcmp(text, spawn_name)) { *at = off; return actor; }
    }
    return 0;
}
static void spawn_offset_xz(const float pos[3], const float rot[9], const float off[3], float *x, float *z) {
    /* the player's facing: the rotation's local Z axis (third column), flattened */
    float fx = rot[2], fz = rot[8], len = sqrtf(fx * fx + fz * fz);
    if (!isfinite(len) || len < 0.1f) { fx = 0; fz = 1; len = 1; }
    *x = pos[0] + (off[0] * fx - off[1] * fz) / len;
    *z = pos[2] + (off[0] * fz + off[1] * fx) / len;
}
static const float *spawn_where;   /* set: the next spawn goes exactly there instead of relative to the player */
static void spawn_request(const char *tag, const char *name, const float *off, uint64_t frame, uintptr_t player) {
    if (spawn_left) return;
#ifdef SURVEY_SPAWN
    if (spawn_body && is_lonk_name(name)) {
        if (companion_present()) { lonk_respawn_left = 0; return; }
        /* Keep retry armed across unavailable managers and rejected requests.
           The shared watch prevents submission while creation is in flight. */
        lonk_respawn_left = 120;
        if (stalker_count >= STALK_MAX) return;
    }
#endif
    float pos[3], rot[9];
    void *mgr = (void *)read_ptr(survey_main + SPAWN_MGR);
    if (!survey_spawn_create || !mgr) { lonk_plat_log("[survey] tag=%s status=spawn_unavailable fn=%d mgr=%p\n", tag, survey_spawn_create != 0, mgr); return; }
    if (!read_mem(player + ACTOR_POS, pos, sizeof pos) || !read_mem(player + ACTOR_ROT, rot, sizeof rot)) { report(tag, "no_player", frame, 0); return; }
    struct spawn_create_arg arg;
    memset(&arg, 0, sizeof arg);
    /* off = {forward m, sideways m, up m}; default 2, 0, 1.5 */
    spawn_offset_xz(pos, rot, off, &arg.position[0], &arg.position[2]);
    arg.position[1] = pos[1] + off[2];
    if (spawn_where) memcpy(arg.position, spawn_where, sizeof arg.position);
    arg.rotation[0] = arg.rotation[4] = arg.rotation[8] = 1.0f;
    arg.scale[0] = arg.scale[1] = arg.scale[2] = 1.0f;
    arg.name = "";
    arg.transform_flags = 0x7;
    static const char *create_name;   /* the SafeString the game reads the name through */
    static uint32_t result;
    static void *pre;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(create_name);
    GUEST_CACHE(result);
    GUEST_CACHE(pre);
#endif
    create_name = spawn_name; result = 0xffffffffu; pre = NULL;
    snprintf(spawn_name, sizeof spawn_name, "%s", name);
    snprintf(spawn_tag, sizeof spawn_tag, "%s", tag);
    lonk_plat_log("[survey] tag=%s status=spawn_call frame=%llu name=%s player=%.3f,%.3f,%.3f at=%.3f,%.3f,%.3f mgr=%p\n", tag,
            (unsigned long long)frame, spawn_name, pos[0], pos[1], pos[2], arg.position[0], arg.position[1], arg.position[2], mgr);
#ifdef LONK_TARGET_GUEST
    /* The guest counts only requests that reach the native manager. */
    if (is_lonk_name(name)) guest_spawn_submitted = 1;
#endif
    bool ok = survey_spawn_create(mgr, &create_name, &arg, NULL, 1 /* CreatePriority::High */, NULL, NULL, NULL, 0, &result, &pre);
    lonk_plat_log("[survey] tag=%s status=spawn_requested frame=%llu ok=%d result=%u preactor=%p\n", tag, (unsigned long long)frame, ok, result, pre);
    if (ok && pre) { spawn_pre = (uintptr_t)pre; spawn_left = SPAWN_WATCH_FRAMES; }
}
#if defined(TOTK_GAME_V143)
static void dress_begin(uintptr_t owner, uint32_t id, uint64_t frame);
#endif
static void spawn_watch(uint64_t frame) {
    unsigned at = 0;
    uintptr_t actor = spawn_find_actor(&at);
    float xyz[3];
#ifdef SURVEY_SPAWN
    int companion = spawn_body && is_lonk_name(spawn_name);
#endif
    uint32_t id;
    if (actor && read_mem(actor + ACTOR_POS, xyz, sizeof xyz) && valid_xyz(xyz) &&
#ifdef LONK_TARGET_GUEST
        (!companion || guest_actor_live(actor)) &&
#endif
        read_mem(actor + 0x10, &id, sizeof id) && id) {
        lonk_plat_log("[survey] tag=%s status=spawned frame=%llu preactor=%#llx actor=%#llx (preactor+%#x) name=%s xyz=%.3f,%.3f,%.3f\n", spawn_tag,
                (unsigned long long)frame, (unsigned long long)spawn_pre, (unsigned long long)actor, at, spawn_name, xyz[0], xyz[1], xyz[2]);
        spawn_left = 0;
#ifdef SURVEY_SPAWN
        if (companion) {
            lonk_respawn_left = 0;
            if (companion_present()) return;
        }
        if (spawn_body && stalker_count < STALK_MAX) {
            stalker_id[stalker_count] = id;
            stalkers[stalker_count].actor = actor;
            strcpy(stalkers[stalker_count++].name, spawn_name);
#if defined(TOTK_GAME_V143)
            if (companion) {
                pouch_idle_left=30; pouch_idle_tries=10; dress_slot=-1; dress_left=60; lonk_gait=-1;
                if (lonk_twin || lonk_outfit) dress_begin(actor,id,frame);
            }
#endif
        }
#endif
    } else if (!--spawn_left) {
#ifdef SURVEY_SPAWN
        /* Keep polling the same preactor throughout backoff. A late body
           registered here cancels the retry before another can be submitted. */
        if (companion && lonk_respawn_left > 1) {
            spawn_left = lonk_respawn_left;
            lonk_respawn_left = 1;
            return;
        }
        if (companion) lonk_respawn_left = 1;
#endif
        uint64_t head[8] = {0}; read_mem(spawn_pre, head, sizeof head);
        lonk_plat_log("[survey] tag=%s status=spawn_no_actor frame=%llu preactor=%#llx head=%llx %llx %llx %llx %llx %llx %llx %llx\n", spawn_tag,
                (unsigned long long)frame, (unsigned long long)spawn_pre, (unsigned long long)head[0], (unsigned long long)head[1], (unsigned long long)head[2],
                (unsigned long long)head[3], (unsigned long long)head[4], (unsigned long long)head[5], (unsigned long long)head[6], (unsigned long long)head[7]);
    }
}
#endif
#ifdef SURVEY_SPAWN
static float frand(float lo, float hi) { return lo + (hi - lo) * (float)lonk_plat_rand_u32(1u << 24) / (float)(1u << 24); }
static void lonk_enter(int kind, unsigned frames) {
    lonk_kind = kind; lonk_entered = 0; lonk_gifted = 0; lonk_phase_left = frames; lonk_emoted = 0;
    lonk_say("[survey] lonk: -> %s (%u frames)\n", lonk_names[kind], frames);
}
/* The dice: mostly stalking, sometimes in the way, a gift, a wander or right behind you. */
static KEEP int lonk_no_buddy, lonk_no_stalk;
static KEEP int lonk_home = -1;   /* the mood you set with the brain off: a reaction (fleeing your sword, your whistle) comes back to it */
KEEP_REG(lonk_no_buddy); KEEP_REG(lonk_no_stalk); KEEP_REG(lonk_home);
static float lonk_pace;   /* the player's speed over the last few seconds (m/s), and how long they've stood still */
static unsigned lonk_still;
static int lonk_climate;   /* the player is freezing or too hot (the menu's flags): he'd like to bring a pepper or a melon */
static void lonk_roll(void) {
    unsigned weight[LONK_KINDS] = {25, 15, 15, 15, 15, 0, 0, 15, 0, 10};   /* fights start when he sees an enemy */
    /* what you're doing changes the dice: on the move he sticks with you, standing about he plays, cold or hot he brings
       you something */
    if (lonk_pace > 3) { weight[LONK_BUDDY] = 35; weight[LONK_STALK] = 30; weight[LONK_WANDER] = 3; weight[LONK_HIDE] = 0; weight[LONK_GIFT] = 8; }
    if (lonk_pace > 5) weight[LONK_RACE] = 12;   /* you're running about: he challenges you to a race */
    else if (lonk_still > 600) { weight[LONK_WANDER] = 22; weight[LONK_HIDE] = 18; weight[LONK_GIFT] = 20; weight[LONK_BEHIND] = 20; weight[LONK_BUDDY] = 8; }
    if (lonk_climate) weight[LONK_GIFT] += 25;
    if (lonk_no_buddy) weight[LONK_BUDDY] = 0;   /* "survey lonk nobuddy": he never picks buddy himself (your whistle still works) */
    if (lonk_no_stalk) weight[LONK_STALK] = 0;   /* "survey lonk nostalk": nor stalking */
    static int last_kind = -1;
    GUEST_CACHE_VAL(int, last_kind, -1);
    if (last_kind == LONK_GIFT) weight[LONK_GIFT] = 0;   /* no two gifts in a row */
    if (last_kind == LONK_RACE) weight[LONK_RACE] = 0;
    unsigned total = 0, pick;
    for (int k = 0; k < LONK_KINDS; k++) total += weight[k];
    pick = lonk_plat_rand_u32(total);
    int kind = 0;
    while (pick >= weight[kind]) pick -= weight[kind++];
    last_kind = kind;
    lonk_enter(kind, kind == LONK_BEHIND ? 240 + lonk_plat_rand_u32(120) : kind == LONK_HIDE ? 1500 : 360 + lonk_plat_rand_u32(360));
}
/* Ground height near (x, z): the nearest of the player's recent footsteps within 25 m, else the player's own height. */
static float trail_height(float x, float z, float fallback) {
    float best = 25 * 25, y = fallback;
    for (unsigned i = 0; i < trail_count; i++) {
        float dx = trail[i][0] - x, dz = trail[i][2] - z, d = dx * dx + dz * dz;
        if (d < best) { best = d; y = trail[i][1]; }
    }
    return y;
}
#endif
