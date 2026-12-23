#if defined(TOTK_GAME_V143)
/* The flight recorder: what both Links did, every frame, kept for the last REC_KEEP_S seconds while he's here ("survey
   lonk rec off|on"). A mark writes it out: "survey lonk mark [note]" (the panel's "that was weird"), and each alarm
   (below), 3 s after it goes off so what came after is in it too (one a minute at most, 12 a session). It goes next to
   the log, lonk_mark_<date>_<time>.txt: a line a frame (him: mood, gait, climb, clip clock, speeds, his gear; you: your
   animation commands; both: where, facing) and every 2nd frame each one's body, the body log's parts with their wall,
   floor and water, worked out as it's written, 2 ms of a frame at a time so the game doesn't hitch (plain text:
   readable as it is). */
#define REC_FRAMES 1024   /* (15 s at 60 a second) */
#define REC_KEEP_S 15
struct rec_frame {
    uint64_t frame, ns;
    float you[3], him[3], yface[2], hface[2], anchor[3];   /* (anchor: where we put him; him: where the game has him) */
    float loop, clock, rate, v, climb_vy, side_v, gap, tilt, wall_n[2], yaw;
    float gear[3][3];   /* (his weapon, bow and shield: where they are; NAN none) */
    float bone[2][BODY_PARTS][3];
    uint16_t has[2], fresh[2];   /* (which parts it had, a bit each; of those, the ones drawn this very frame) */
    uint8_t from[2][BODY_PARTS];
    int8_t gait, kind, climb, clip, you_climb, air, swim, paused, emote, armed, gear_out[3], bodies;
    uint32_t alarms, lost, teleports;   /* (the alarms that went off this frame, a bit each; his "lost" count and our teleports, to tell a teleport) */
    uintptr_t him_actor;
    char you_cmds[48];
    char said[200];   /* (his decisions this frame, lonk_say) */
    /* the scene around him (every 2nd frame): how far the rays from him reach in 16 ways (world headings 0, 22.5.. 337.5 deg,
       0 = +z, 90 = +x) at knee, chest and head height (0.6, 1.3, 1.75 m), up to SCENE_R (NAN: nothing there); the top of
       whatever is over him (from 12 m up down to 1.9 m over his feet, his feet = 0), and the floor under his feet (and its
       slope), for both of you; and where his floor came from this frame */
    int8_t buried;   /* (rays toward his chest from outside that hit rock first, of 6: 5+ = he's inside something whole) */
    uint8_t has_scene;
    float scene[3][16], over[2], under[2], under_deg[2];
    float water[2];   /* (scene frames: the water's surface over (+) or under (-) each Link's actor, NaN none within 3 m up / 40 down) */
    int8_t dive;      /* (his high dive is on) */
    char src[12];
    /* (the observatory: every bone of both, by the skeleton's names (obs_skel_names), in mm from that Link's actor
       position, INT16_MIN none; and where each came from: model 0-4 (+8: drawn this very frame), 0xff none) */
    int16_t skel[2][128][3];
    uint8_t skel_from[2][128];
    /* (the observatory, your side: keys you hold (a bit per Mac key code), keys the input file holds, mouse buttons
       (bits), the mouse look (input.c's smoothed mouse speed before its clamp: about 1 = full stick), the controller buttons and sticks all that makes for the game (as
       input.c builds them, sticks -32767..32767, mouse look not in), a game controller's own; the camera (position,
       look-at, up); from the camera to each head: how far to the first thing hit (NAN nothing), and how far the head
       is; your weapon, bow and shield: where, drawn) */
    uint8_t in_user[16], in_synth[16], in_mouse, in_pad_on;
    float in_look[2];
    uint64_t in_buttons, in_pad_buttons;
    int16_t in_stick[4], in_pad[4];
    float cam[9], cam_hit[2], cam_head[2];
    float ygear[3][3];
    int8_t ygear_out[3];
    /* (a check on what's "drawn": per Link and model, frames since body_track saw its palette change (its test: the first
       two matrices) and frames since ANY matrix of either buffer changed; 254 = longer, 255 = no such model) */
    uint8_t mdl_age[2][5], mdl_full[2][5];
    /* (in rock, exactly: for each of the 15 parts, one column straight through it (tops down, undersides up, from 8 m
       over it): how many rocks it is inside (0 air; 0xff not looked at this frame: him on even frames, you on odd), and
       how far under the nearest surface above it, cm) */
    uint8_t rock_in[2][BODY_PARTS];
    int16_t rock_top[2][BODY_PARTS];
    uint8_t rock_count[2][BODY_PARTS];
    uint16_t rock_skip;   /* (actor hits the rock tests passed through this frame: gear, his fused rocks...) */
    float gear_rot[2][3][9];   /* (each one's weapon, bow, shield: the actor's rotation, 3x3 as the game keeps it at ACTOR_ROT; NAN none) */   /* (rock_in is the rule below: 1 inside, 0 air, 0xff not looked; rock_top = how deep, cm, across
                                            the nearest face (the gap to it x its steepness); rock_count the old count, tops - undersides above) */
    int32_t player_life, enemy_life;
    uint32_t melee_contacts;
    uint8_t melee_active, friendly_fire;
};
#define SCENE_R 3.0f
static struct rec_frame rec_ring[REC_FRAMES];
static unsigned rec_head, rec_count;
static int rec_off;
static int mark_wanted;   /* (the command's: a mark now, with this note) */
static char mark_note[128], mark_why[200];
static uint64_t mark_due_ns, mark_alarm_ns;   /* (an alarm's mark: when it's due; when the last one was) */
static unsigned mark_alarm_files;
static struct rec_frame *mark_buf;
static unsigned mark_n, mark_at;
static FILE *mark_file;
static char mark_path[512];
static uint64_t mark_spent_ns;
/* The glitch alarms ("survey lonk alarms off|on"), checked on each recorded frame: an "[alarm]" line (each kind once in
   5 s at most), and a mark. Yours too, on the same tests, only counted: the game's own Link is how touchy a test is.
   All from where the game draws the parts (his actor isn't what's seen: tread water to swim lifts it 1.5 m, and the
   swim clip sits as much lower). inside: a part of him in a wall or the floor (the ray from his chest to it hits 5 cm or
   more before it), 3 frames on. sunk: a toe or ankle 5 cm under the floor, 3 frames. floating: standing (idle or
   walking), both feet 15 cm or more over the floor, 10 frames. sliding: a toe on the floor (under 4 cm) going 1.5 m/s or
   more along it, 4 frames (a foot that should be planted). bone-snap: a part jumping from where it was on his body (from
   his waist, as he faces) more than 0.25 m + 6 m/s in a frame, drawn both frames (a clip switch with no blend: tread
   water to swim, his hand 0.75 m). body-snap: his waist jumping 0.25 m further than twice its speed in a frame.
   clip-stuck: the clip's clock still for 20 frames while it should play (walking, swimming, climbing that way).
   pose-stuck: his parts still on his body (under 5 mm a frame) for 20 drawn frames while he goes. two-of-him: two
   PouchPlayers. gear-in-hand: his weapon, bow or shield within 0.2 m of a hand while his gear says it's put away, 5
   frames (the bow stuck in his hand after a swim). in-place: a clip that goes somewhere (walk, run, sprint; climbing up,
   down, left or right) while he hasn't moved 5 cm in 0.5 s (climbing left on the spot, seen). spin: his facing turning
   over 45 degrees in 0.25 s on a wall, or 60 in one frame anywhere. Both look back in the recording itself, and not
   across a gap, a new body or a teleport (a history of their own went stale over the quiet frames: 176 false spins). */
enum { AL_INSIDE, AL_SUNK, AL_FLOAT, AL_SLIDE, AL_BONE_SNAP, AL_BODY_SNAP, AL_CLOCK, AL_POSE, AL_TWO, AL_GEAR, AL_IN_PLACE, AL_SPIN, AL_KINDS };
static const char *const alarm_names[AL_KINDS] = {"inside", "sunk", "floating", "sliding", "bone-snap", "body-snap", "clip-stuck", "pose-stuck", "two-of-him", "gear-in-hand",
                                                  "in-place", "spin"};
static int alarms_off;
static unsigned alarm_n[2][AL_KINDS];   /* (since the last minute's line: him, and you on the same tests) */
static uint64_t alarm_said_ns[AL_KINDS], alarm_stats_ns, rec_spent_ns;
static unsigned alarm_hushed[AL_KINDS], rec_spent_n;
static float feet_sum[2], gear_d[3][2] = {{NAN, NAN}, {NAN, NAN}, {NAN, NAN}};   /* (standing: how high his lowest foot part is, summed; each gear's nearest to a hand, out and away) */
static unsigned feet_n[2];
/* Foot parts on the ground, by the floor's slope (bands 0-10, 10-20, 20-35, 35+ degrees), for you and him, toes and ankles:
   a histogram of the gap at right angles to the floor (1 cm bins, -0.50..+0.30 m), for the whole session. Your Link fits its
   feet to slopes (foot IK), so yours says what normal is; if his are worse on the same slopes, that's his feet, not the test.
   "survey lonk feetstats [reset]" prints it (it's also printed with the minute line). */
#define FS_BINS 80
static unsigned fs_hist[2][4][2][FS_BINS], fs_vert_sunk[2][4][2], fs_in_floor[2], fs_in_other[2];
static unsigned al_in_part[2][BODY_PARTS][3], al_slide_by[2][4][2];   /* (inside: per part, wall/floor/ceiling; sliding: per body speed band, flat/sloped) */
static int fs_band(float up) { return up > 0.985f ? 0 : up > 0.940f ? 1 : up > 0.819f ? 2 : 3; }
static float fs_pct(const unsigned *h, float pct) {
    unsigned n = 0, at = 0;
    for (int i = 0; i < FS_BINS; i++) n += h[i];
    if (!n) return NAN;
    for (int i = 0; i < FS_BINS; i++) if ((at += h[i]) >= pct * n) return -0.50f + (i + 0.5f) * 0.01f;
    return 0.30f;
}
static void fs_print(void) {
    static const char *const bands[4] = {"0-10", "10-20", "20-35", "35+"};
    char line[1600];
    int len = snprintf(line, sizeof line, "[alarm] feet by slope (gap at right angles to the floor, m: n p1/p5/p50, then how many were 5 cm+ under it straight down):");
    for (int b = 0; b < 4; b++) {
        len += snprintf(line + len, sizeof line - len, " | %s deg", bands[b]);
        for (int w = 0; w < 2; w++) for (int t = 0; t < 2; t++) {
            unsigned n = 0;
            for (int i = 0; i < FS_BINS; i++) n += fs_hist[w][b][t][i];
            if (!n) continue;
            len += snprintf(line + len, sizeof line - len, " %s %s %u %.2f/%.2f/%.2f v%u", w ? "him" : "you", t ? "ankle" : "toe", n,
                            fs_pct(fs_hist[w][b][t], 0.01f), fs_pct(fs_hist[w][b][t], 0.05f), fs_pct(fs_hist[w][b][t], 0.5f), fs_vert_sunk[w][b][t]);
        }
    }
    snprintf(line + len, sizeof line - len, " | inside hits on feet, floor/other: him %u/%u you %u/%u", fs_in_floor[1], fs_in_other[1], fs_in_floor[0], fs_in_other[0]);
    fprintf(stderr, "%s\n", line);
}
static void al_details(void) {   /* "[alarm] details": which parts were inside what, and how fast the body went when a toe slid */
    static const char *const where[3] = {"wall", "floor", "ceiling"}, *const pace[4] = {"still", "walk", "run", "sprint"};
    char line[1600];
    int len = snprintf(line, sizeof line, "[alarm] details (session):");
    for (int w = 1; w >= 0; w--) {
        len += snprintf(line + len, sizeof line - len, " | %s inside:", w ? "him" : "you");
        for (int p = 0; p < BODY_PARTS; p++) for (int c = 0; c < 3; c++) if (al_in_part[w][p][c]) len += snprintf(line + len, sizeof line - len, " %s/%s %u", body_names[p], where[c], al_in_part[w][p][c]);
        len += snprintf(line + len, sizeof line - len, "; sliding at body pace (flat/slope):");
        for (int v = 0; v < 4; v++) len += snprintf(line + len, sizeof line - len, " %s %u/%u", pace[v], al_slide_by[w][v][0], al_slide_by[w][v][1]);
    }
    fprintf(stderr, "%s\n", line);
}
static const char *const gear_names[3] = {"weapon", "bow", "shield"};
static void obs_mark(const char *why, const char *note);
static void mark_start(const char *why, const char *note) {
    obs_mark(why, note);
    if (mark_file) { fprintf(stderr, "[mark] still writing %s: this is in it\n", mark_path); return; }
    if (!rec_count) { fprintf(stderr, "[mark] nothing recorded (is he here? \"survey lonk rec on\")\n"); return; }
    if (!mark_buf) mark_buf = malloc(sizeof rec_ring);
    if (!mark_buf) return;
    const struct rec_frame *last = &rec_ring[(rec_head + REC_FRAMES - 1) % REC_FRAMES];
    mark_n = 0;
    for (unsigned k = rec_count; k > 0; k--) {   /* (oldest first, the last REC_KEEP_S seconds) */
        const struct rec_frame *r = &rec_ring[(rec_head + REC_FRAMES - k) % REC_FRAMES];
        if (last->ns - r->ns <= REC_KEEP_S * 1000000000ull) mark_buf[mark_n++] = *r;
    }
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    char stamp[32], when[32];
    strftime(stamp, sizeof stamp, "%Y%m%d_%H%M%S", &tm);
    strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", &tm);
    snprintf(mark_path, sizeof mark_path, "%s/Library/Logs/MacNativeGames/lonk_mark_%s.txt", getenv("HOME") ? getenv("HOME") : "/tmp", stamp);
    mark_file = fopen(mark_path, "w");
    if (!mark_file) { fprintf(stderr, "[mark] can't write %s\n", mark_path); return; }
    mark_at = 0; mark_spent_ns = 0;
    fprintf(mark_file, "# lonk mark %s: %s%s%s\n", when, why, note && *note ? ", note: " : "", note ? note : "");
    fprintf(mark_file, "# %u frames over %.1f s (frames %llu to %llu); t: seconds before the last one\n", mark_n, (last->ns - mark_buf[0].ns) / 1e9,
            (unsigned long long)mark_buf[0].frame, (unsigned long long)last->frame);
    fprintf(mark_file,
            "# A line a frame: f=frame t=s | him <mood> <gait> [climb <1 on the wall, 2 over the top, 3 dropping> <clip> vy (m/s up) side\n"
            "#   (m/s, + his left) gap (m off the wall at his chest) lean (deg)] v (m/s) [air swim paused emote armed] rate (his clip's)\n"
            "#   loop (0..1 through it) clock (its frames) gear w|b|s=<1 out, 0 away>(nearest hand, m) at x,y,z face (deg, 0 = +z)\n"
            "#   [(we put him at x,z: m off): where our code wants him, when the game has him 3 cm or more away from it]\n"
            "#   | you <your animation commands> [climbing] at x,y,z face | apart (m) | drawn you|him <parts drawn this frame>/<parts known>\n"
            "#   | TELEPORTED (by us: over 1 m in one go) | NEW BODY (he came back) | ALARM <kinds> | SAID <his decisions, ; between>\n"
            "# Every 2nd frame (and each alarm's), \"  [body] him|you\" and the parts as in the body log: r right, u up, f forward from\n"
            "#   the feet as each one faces; wall: gap to the wall ahead (his climbing wall's while he climbs; - is in it); floor:\n"
            "#   height over it; water; IN: a ray from the chest hits something on the way; (b|h|u|l|a): from the body, head,\n"
            "#   upper or lower armor or arm model. \"old pose\": not drawn this frame, so the last pose it had.\n");
    fprintf(stderr, "[mark] writing %s (%s%s%s)\n", mark_path, why, note && *note ? ": " : "", note ? note : "");
}
static void mark_continue(void) {
    if (!mark_file) return;
    uint64_t t0 = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    const struct rec_frame *last = &mark_buf[mark_n - 1];
    static const char *const ways[] = {"still", "up", "down", "left", "right"};
    while (mark_at < mark_n && clock_gettime_nsec_np(CLOCK_UPTIME_RAW) - t0 < 2000000) {
        struct rec_frame *r = &mark_buf[mark_at];
        char line[3000];
        int len = snprintf(line, sizeof line, "f=%llu t=%.3f |", (unsigned long long)r->frame, -(double)(last->ns - r->ns) / 1e9);
        if (isfinite(r->him[0])) {
            len += snprintf(line + len, sizeof line - len, " him %s %s", r->kind >= 0 && r->kind < LONK_KINDS ? lonk_names[r->kind] : "?",
                            r->gait >= 0 && r->gait < GAITS ? gait_names[r->gait] : "-");
            if (r->climb) len += snprintf(line + len, sizeof line - len, " climb %d %s vy=%.2f side=%.2f gap=%.2f lean=%.0f turn=%.0f wall=%.0f", r->climb, ways[r->clip >= 0 && r->clip < 5 ? r->clip : 0],
                                          r->climb_vy, r->side_v, r->gap, r->tilt * 57.3f, r->yaw * 57.3f, atan2f(-r->wall_n[0], -r->wall_n[1]) * 57.3f);
            len += snprintf(line + len, sizeof line - len, " v=%.2f%s%s%s%s%s rate=%.2f loop=%.3f clock=%.1f gear", r->v, r->air ? " air" : "", r->swim ? " swim" : "",
                            r->paused ? " paused" : "", r->emote ? " emote" : "", r->armed ? " armed" : "", r->rate, r->loop, r->clock);
            for (int k = 0; k < 3; k++) {
                float d = NAN;
                static const int hands[4] = {0, 1, 3, 4};
                for (int h = 0; h < 4 && isfinite(r->gear[k][0]); h++)
                    if (r->has[1] >> hands[h] & 1) {
                        const float *b = r->bone[1][hands[h]];
                        float e = hypotf(hypotf(b[0] - r->gear[k][0], b[1] - r->gear[k][1]), b[2] - r->gear[k][2]);
                        if (!(e >= d)) d = e;
                    }
                char dist[16] = "-";
                if (isfinite(d)) snprintf(dist, sizeof dist, "%.2f", d);
                len += snprintf(line + len, sizeof line - len, " %c=%d(%s)", "wbs"[k], r->gear_out[k], isfinite(r->gear[k][0]) ? dist : "none");
            }
            len += snprintf(line + len, sizeof line - len, " at %.2f,%.2f,%.2f face %.0f", r->him[0], r->him[1], r->him[2], atan2f(r->hface[0], r->hface[1]) * 57.3f);
            float off = hypotf(r->anchor[0] - r->him[0], r->anchor[2] - r->him[2]);
            if (off > 0.03f) len += snprintf(line + len, sizeof line - len, " (we put him at %.2f,%.2f: %.2f m off)", r->anchor[0], r->anchor[2], off);
        } else len += snprintf(line + len, sizeof line - len, " him not here");
        len += snprintf(line + len, sizeof line - len, " | you %s%s at %.2f,%.2f,%.2f face %.0f", r->you_cmds[0] ? r->you_cmds : "-", r->you_climb ? " climbing" : "",
                        r->you[0], r->you[1], r->you[2], atan2f(r->yface[0], r->yface[1]) * 57.3f);
        if (isfinite(r->him[0])) len += snprintf(line + len, sizeof line - len, " | apart %.2f", hypotf(hypotf(r->him[0] - r->you[0], r->him[1] - r->you[1]), r->him[2] - r->you[2]));
        len += snprintf(line + len, sizeof line - len, " | drawn you %d/%d him %d/%d", __builtin_popcount(r->fresh[0]), __builtin_popcount(r->has[0]),
                        __builtin_popcount(r->fresh[1]), __builtin_popcount(r->has[1]));
        if (mark_at && r->teleports != r[-1].teleports) len += snprintf(line + len, sizeof line - len, " | TELEPORTED (by us)");
        if (mark_at && r->him_actor != r[-1].him_actor) len += snprintf(line + len, sizeof line - len, " | NEW BODY");
        if (r->alarms) {
            len += snprintf(line + len, sizeof line - len, " | ALARM");
            for (int k = 0; k < AL_KINDS; k++) if (r->alarms >> k & 1) len += snprintf(line + len, sizeof line - len, " %s", alarm_names[k]);
        }
        if (r->buried >= 3) len += snprintf(line + len, sizeof line - len, " | BURIED %d/6", r->buried);
        if (r->said[0]) len += snprintf(line + len, sizeof line - len, " | SAID %s", r->said);
        fprintf(mark_file, "%s\n", line);
        if (mark_at % 2 == 0 || r->alarms) {
            for (int w = 0; w < 2; w++) {
                if (!r->has[w]) continue;
                float in[2] = {-r->wall_n[0], -r->wall_n[1]};
                len = snprintf(line, sizeof line, "  [body] %s f=%llu%s:", w ? "him" : "you", (unsigned long long)r->frame, r->fresh[w] ? "" : " old pose");
                body_text(line, len, sizeof line, w ? r->him : r->you, w ? r->hface : r->yface, w && r->climb ? in : NULL, r->bone[w], r->has[w], r->from[w]);
                fprintf(mark_file, "%s\n", line);
            }
        }
        if (r->has_scene) {
            static const char *const hn[3] = {"knee", "chest", "head"};
            len = snprintf(line, sizeof line, "  [scene] f=%llu: floor from %s | over him %+.2f, under %+.2f (%.0f deg) | over you %+.2f, under %+.2f (%.0f deg) | rays every 22.5 deg from 0 (+z) toward 90 (+x):",
                           (unsigned long long)r->frame, r->src[0] ? r->src : "-", r->over[1], r->under[1], r->under_deg[1], r->over[0], r->under[0], r->under_deg[0]);
            for (int k = 0; k < 3; k++) {
                len += snprintf(line + len, sizeof line - len, " %s", hn[k]);
                for (int d = 0; d < 16; d++) len += isfinite(r->scene[k][d]) ? snprintf(line + len, sizeof line - len, " %.2f", r->scene[k][d]) : snprintf(line + len, sizeof line - len, " -");
            }
            fprintf(mark_file, "%s\n", line);
        }
        mark_at++;
    }
    mark_spent_ns += clock_gettime_nsec_np(CLOCK_UPTIME_RAW) - t0;
    if (mark_at >= mark_n) {
        fclose(mark_file); mark_file = NULL;
        fprintf(stderr, "[mark] wrote %s: %u frames, %.1f s (%.0f ms of work)\n", mark_path, mark_n, (last->ns - mark_buf[0].ns) / 1e9, mark_spent_ns / 1e6);
    }
}
static void alarm_fire(struct rec_frame *r, int w, int kind, const char *what) {
    static uint64_t you_said_ns[AL_KINDS];
    static unsigned kind_marks[AL_KINDS];
    alarm_n[w][kind]++;
    if (w == 0) { you_said_ns[kind] = r->ns; return; }   /* (yours: only counted, and remembered: see the mark below) */
    r->alarms |= 1u << kind;
    if (alarm_said_ns[kind] && r->ns - alarm_said_ns[kind] < 5000000000ull) { alarm_hushed[kind]++; return; }
    if (alarm_hushed[kind]) fprintf(stderr, "[alarm] f=%llu %s: %s (and %u more since the last)\n", (unsigned long long)r->frame, alarm_names[kind], what, alarm_hushed[kind]);
    else fprintf(stderr, "[alarm] f=%llu %s: %s\n", (unsigned long long)r->frame, alarm_names[kind], what);
    alarm_said_ns[kind] = r->ns; alarm_hushed[kind] = 0;
    /* a mark 3 s later: at most 1 a minute, 12 a session and 2 per kind (one bug that keeps going can't use them all up),
       and not when your Link set off the same test in the last 5 s (then it's the place, not him) */
    int you_too = you_said_ns[kind] && r->ns - you_said_ns[kind] < 5000000000ull;
    if (!mark_file && !mark_due_ns && mark_alarm_files < 12 && kind_marks[kind] < 2 && !you_too && (!mark_alarm_ns || r->ns - mark_alarm_ns > 15000000000ull)) {
        kind_marks[kind]++;
        mark_due_ns = r->ns + 3000000000ull;
        snprintf(mark_why, sizeof mark_why, "alarm %s: %s", alarm_names[kind], what);
    }
}
static void body_rel(const struct rec_frame *r, int w, int p, float out[3]) {   /* (a part from his waist, where it's drawn: right, up, forward as he faces) */
    const float *face = w ? r->hface : r->yface, *b = r->bone[w][p], *waist = r->bone[w][12];
    float ox = b[0] - waist[0], oz = b[2] - waist[2];
    out[0] = -ox * face[1] + oz * face[0]; out[1] = b[1] - waist[1]; out[2] = ox * face[0] + oz * face[1];
}
/* The recorded frame at least that long before the newest, if every frame between is there with the same body of his and
   no teleport of ours (else NULL) */
static const struct rec_frame *rec_ago(float seconds) {
    const struct rec_frame *now = &rec_ring[(rec_head + REC_FRAMES - 1) % REC_FRAMES], *x = now;
    for (unsigned k = 1; k < rec_count && k < 240; k++) {
        const struct rec_frame *y = &rec_ring[(rec_head + REC_FRAMES - 1 - k) % REC_FRAMES];
        if (y->frame + 1 != x->frame || y->him_actor != now->him_actor || y->teleports != now->teleports || !isfinite(y->him[0])) return NULL;
        if (now->ns - y->ns >= (uint64_t)(seconds * 1e9f)) return y;
        x = y;
    }
    return NULL;
}
static void alarm_check(struct rec_frame *r, const struct rec_frame *q) {
    unsigned inside_now = 0;
    lonk_parts_inside = 0;
    lonk_parts_frame = r->frame;
    static unsigned in_run[2][BODY_PARTS], sunk_run[2][4], slide_run[2][2], float_run, clock_run, pose_run, gear_run[3], here_frames;
    /* (quiet for 2 s after he's come, or come back in a new body, and 0.3 s after we've teleported him: his bones settle) */
    if (!isfinite(r->him[0]) || !q || r->him_actor != q->him_actor) { here_frames = 0; return; }
    if (r->teleports != q->teleports && here_frames > 50) here_frames = 50;
    if (r->paused || ++here_frames < 60 || r->frame != q->frame + 1) return;
    float dt = (r->ns - q->ns) / 1e9f;
    if (!(dt > 0.002f && dt < 0.2f)) return;
    char what[160];
    static const int feet[4] = {6, 7, 8, 9};   /* (toe L, toe R, ankle L, ankle R) */
    for (int w = 0; w < 2; w++) {
        const float *pos = w ? r->him : r->you;
        unsigned fresh = r->fresh[w];
        if (!isfinite(pos[0]) || !fresh) continue;
        const char *who = w ? "his" : "your";
        /* inside */
        for (int p = 0; p < BODY_PARTS - 1; p++) {
            float hit[3], n[3] = {0};
            const float *b = r->bone[w][p], *c = r->bone[w][BODY_CHEST];
            if (!(fresh >> p & 1) || !(fresh >> BODY_CHEST & 1)) continue;
            float depth = ray_cast(c, b, hit, n) ? hypotf(hypotf(b[0] - hit[0], b[1] - hit[1]), b[2] - hit[2]) : 0;
            if (depth < 0.05f) { in_run[w][p] = 0; continue; }
            if (w) inside_now++;
            if (p >= 6 && p <= 9) {   /* (a foot part in the ground, even steep ground, is the sunk test's: not a wall) */
                fs_in_floor[w] += n[1] >= 0.3f, fs_in_other[w] += n[1] < 0.3f;
                if (n[1] >= 0.3f) { in_run[w][p] = 0; continue; }
            }
            if (++in_run[w][p] == 3) {
                al_in_part[w][p][fabsf(n[1]) < 0.7f ? 0 : n[1] > 0 ? 1 : 2]++;
                snprintf(what, sizeof what, "%s %s is %.2f m inside %s", who, body_names[p], depth, fabsf(n[1]) < 0.7f ? "a wall" : n[1] > 0 ? "the floor" : "a ceiling");
                alarm_fire(r, w, AL_INSIDE, what);
            }
        }
        if (w) lonk_parts_inside = inside_now;
        /* sunk, and sliding (toes), and his lowest foot part (floating) */
        int on_ground = w ? !r->climb && !r->swim && !r->air : !r->you_climb;
        float lowest = INFINITY, gap[4] = {NAN, NAN, NAN, NAN};
        for (int k = 0; k < 4; k++) {
            const float *b = r->bone[w][feet[k]];
            float h, up = 1;
            if (!(fresh >> feet[k] & 1) || !ray_floor(b[0], b[2], b[1] + 0.6f, b[1] - 3, &h, &up)) { sunk_run[w][k] = 0; continue; }
            /* the gap at right angles to the floor: straight down, a flat foot's toe on a 30 deg slope is "under" it */
            gap[k] = (b[1] - h) * up;
            if (on_ground) {
                int band = fs_band(up), t = k >= 2, bin = (int)floorf((gap[k] + 0.50f) * 100);
                fs_hist[w][band][t][bin < 0 ? 0 : bin >= FS_BINS ? FS_BINS - 1 : bin]++;
                fs_vert_sunk[w][band][t] += b[1] - h < -0.05f;
            }
            if (gap[k] < lowest) lowest = gap[k];
            if (gap[k] > (k < 2 ? -0.12f : -0.05f) || !on_ground) { sunk_run[w][k] = 0; continue; }   /* (your Link, foot IK and all: toes down to -0.08, ankles never under +0.01) */
            if (++sunk_run[w][k] == 3) { snprintf(what, sizeof what, "%s %s is %.2f m under the floor", who, body_names[feet[k]], -gap[k]); alarm_fire(r, w, AL_SUNK, what); }
        }
        for (int k = 0; k < 2; k++) {
            const float *b = r->bone[w][feet[k]], *a = q->bone[w][feet[k]];
            float speed = q->fresh[w] >> feet[k] & 1 ? hypotf(b[0] - a[0], b[2] - a[2]) / dt : NAN;
            if (!on_ground || !(gap[k] < 0.03f) || !(gap[k] > -0.12f) || !(speed > 1.5f)) { slide_run[w][k] = 0; continue; }   /* (deeper is sunk's) */
            if (slide_run[w][k] + 1 == 4) {
                const float *o = w ? q->him : q->you;
                float bs = isfinite(o[0]) ? hypotf(pos[0] - o[0], pos[2] - o[2]) / dt : 0, fh, fu = 1;
                ray_floor(b[0], b[2], b[1] + 0.6f, b[1] - 3, &fh, &fu);
                al_slide_by[w][bs < 0.5f ? 0 : bs < 3 ? 1 : bs < 6.5f ? 2 : 3][fu < 0.94f]++;
            }
            if (++slide_run[w][k] == 4) { snprintf(what, sizeof what, "%s %s slides along the floor at %.1f m/s", who, body_names[feet[k]], speed); alarm_fire(r, w, AL_SLIDE, what); }
        }
        /* landings (a log line, no alarm): over 1.5 m down with both feet 30 cm+ off the floor on the way, then for 0.6 s
           after a foot is back on it: how deep the deepest foot part goes, and how far the toes slide while down */
        {
            static float peak[2], deep[2], slid[2], since[2], fell[2];
            static int airborne[2], landing[2], deep_k[2];
            float wy = r->bone[w][12][1];
            if (isfinite(lowest) && lowest > 0.3f && (fresh >> 12 & 1)) {
                if (!airborne[w]) { airborne[w] = 1; peak[w] = wy; }
                if (wy > peak[w]) peak[w] = wy;
            } else if (airborne[w] && isfinite(lowest) && lowest < 0.08f) {
                airborne[w] = 0;
                if (peak[w] - wy > 1.5f) { landing[w] = 1; fell[w] = peak[w] - wy; deep[w] = 1; deep_k[w] = 0; slid[w] = 0; since[w] = 0; }
            }
            if (landing[w]) {
                for (int k = 0; k < 4; k++) if (isfinite(gap[k]) && gap[k] < deep[w]) { deep[w] = gap[k]; deep_k[w] = feet[k]; }
                for (int k = 0; k < 2; k++) {
                    const float *b = r->bone[w][feet[k]], *a = q->bone[w][feet[k]];
                    if (isfinite(gap[k]) && gap[k] < 0.05f && (q->fresh[w] >> feet[k] & 1)) slid[w] += hypotf(b[0] - a[0], b[2] - a[2]) / 2;
                }
                if ((since[w] += dt) >= 0.6f) {
                    landing[w] = 0;
                    fprintf(stderr, "[landing] %s fell %.1f m (%s): deepest %s %+.2f m off the floor, toes slid %.2f m in 0.6 s\n", w ? "him" : "you", fell[w],
                            w ? gait_names[r->gait >= 0 && r->gait < GAITS ? r->gait : 0] : r->you_cmds, body_names[deep_k[w]], deep[w], slid[w]);
                }
            }
        }
        int standing = w ? on_ground && !r->emote && (r->gait == GAIT_IDLE || r->gait == GAIT_WALK) : on_ground && strstr(r->you_cmds, "Wait") != NULL;
        if (standing && isfinite(lowest)) { feet_sum[w] += lowest; feet_n[w]++; }
        if (w) {
            if (standing && isfinite(lowest) && lowest > 0.15f) {
                if (++float_run == 10) { snprintf(what, sizeof what, "both his feet %.2f m over the floor (%s)", lowest, gait_names[r->gait]); alarm_fire(r, w, AL_FLOAT, what); }
            } else float_run = 0;
        }
        /* bone-snap: a part jumping from where it was on his body (from his waist, as drawn) */
        float most = 0;
        int which = -1;
        for (int p = 0; p < BODY_PARTS && (fresh >> 12 & 1) && (q->fresh[w] >> 12 & 1); p++) {
            if (p == 12 || !(fresh >> p & 1) || !(q->fresh[w] >> p & 1)) continue;
            float u[3], v[3];
            body_rel(r, w, p, u); body_rel(q, w, p, v);
            float d = hypotf(hypotf(u[0] - v[0], u[1] - v[1]), u[2] - v[2]);
            if (d > most) { most = d; which = p; }
        }
        if (which >= 0 && most > 0.25f + 6 * dt && !(w && r->gait == GAIT_SWING)) {
            snprintf(what, sizeof what, "%s %s jumped %.2f m on %s in a frame (%s)", who, body_names[which], most, w ? "him" : "you",
                     w ? (r->gait != q->gait ? "as his gait changed" : r->clip != q->clip ? "as his climb clip changed" : "same gait") : r->you_cmds);
            alarm_fire(r, w, AL_BONE_SNAP, what);
        }
        if (!w) continue;
        /* pose-stuck (and the bone-snap's measure, the most a part moved on him) */
        int going = (on_ground && r->v > 0.5f && (r->gait == GAIT_WALK || r->gait == GAIT_RUN || r->gait == GAIT_DASH)) ||
                    (r->climb == 1 && (fabsf(r->climb_vy) > 0.25f || fabsf(r->side_v) > 0.25f)) || (r->swim && r->v > 0.5f);
        if (which >= 0) {
            if (going && most < 0.005f) {
                if (++pose_run == 20) {
                    snprintf(what, sizeof what, "his body hasn't moved in 20 frames while he goes (%s%s, %.1f m/s)", gait_names[r->gait >= 0 && r->gait < GAITS ? r->gait : 0],
                             r->climb ? " on a wall" : "", r->climb ? hypotf(r->climb_vy, r->side_v) : r->v);
                    alarm_fire(r, w, AL_POSE, what);
                }
            } else pose_run = 0;
        }
    }
    /* body-snap: his waist, where it's drawn, jumping further in a frame than it's been going (0.25 m more, twice as far):
       his actor alone jumping isn't seen (a clip lower on its root, lifted as much: tread water to swim, 1.5 m) */
    static float waist_v;   /* (how fast his waist has been going, m/s, smoothed) */
    if ((r->fresh[1] >> 12 & 1) && (q->fresh[1] >> 12 & 1)) {
        const float *b = r->bone[1][12], *a = q->bone[1][12];
        float jump = hypotf(hypotf(b[0] - a[0], b[1] - a[1]), b[2] - a[2]);
        if (jump > 0.25f + 2 * waist_v * dt && r->lost == q->lost) {
            snprintf(what, sizeof what, "his waist jumped %.2f m in a frame, going %.1f m/s (%s%s)", jump, waist_v, gait_names[r->gait >= 0 && r->gait < GAITS ? r->gait : 0],
                     r->climb ? " on a wall" : "");
            alarm_fire(r, 1, AL_BODY_SNAP, what);
        } else waist_v += (fminf(jump / dt, 15) - waist_v) * 0.3f;
    }
    /* clip-stuck */
    int should_play = (!r->emote && r->v > 0.3f && !r->climb && (r->gait == GAIT_WALK || r->gait == GAIT_RUN || r->gait == GAIT_DASH)) ||
                      r->gait == GAIT_SWIM || r->gait == GAIT_SWIMDASH || (r->climb == 1 && r->clip != CLIMB_STILL);
    if (should_play && r->rate > 0.05f && isfinite(r->loop) && r->loop == q->loop && r->clock == q->clock) {
        if (++clock_run == 20) {
            snprintf(what, sizeof what, "his clip's clock hasn't moved in 20 frames (%s, rate %.2f, at %.3f)", gait_names[r->gait >= 0 && r->gait < GAITS ? r->gait : 0], r->rate, r->loop);
            alarm_fire(r, 1, AL_CLOCK, what);
        }
    } else clock_run = 0;
    if (r->bodies > 1) { snprintf(what, sizeof what, "%d Lonk actors", r->bodies); alarm_fire(r, 1, AL_TWO, what); }
    /* in-place and spin: against the recorded frames 0.5 s and 0.25 s back (none if there's a gap, a new body or a teleport between) */
    static unsigned in_place_run;
    const struct rec_frame *half = rec_ago(0.5f), *quarter = rec_ago(0.25f);
    int stepping = (!r->emote && !r->air && !r->swim && !r->climb && (r->gait == GAIT_WALK || r->gait == GAIT_RUN || r->gait == GAIT_DASH)) ||
                   (r->climb == 1 && r->clip != CLIMB_STILL);
    /* only after a full 0.5 s of stepping (26 of 30 alarms were his first frame off from standing still, measured
       against where he stood), and not while the world stands still (the other 4: you, him and your clip all frozen to
       the bit for 0.5 s+, a menu pausing the game while we kept ticking) */
    static float stepping_t;
    stepping_t = stepping ? stepping_t + dt : 0;
    int frozen = half && !memcmp(r->you, half->you, sizeof r->you) && !memcmp(r->him, half->him, sizeof r->him);
    if (half && stepping && stepping_t > 0.55f && !frozen && (half->climb == 1) == (r->climb == 1)) {
        float moved = hypotf(hypotf(r->him[0] - half->him[0], r->him[1] - half->him[1]), r->him[2] - half->him[2]);
        if (moved < 0.05f) {
            if (++in_place_run == 1) {
                static const char *const ways[] = {"still", "up", "down", "left", "right"};
                if (r->climb) snprintf(what, sizeof what, "his climb %s plays but he's moved %.2f m in 0.5 s (meant %.2f up, %.2f sideways)", ways[r->clip >= 0 && r->clip < 5 ? r->clip : 0],
                                       moved, r->climb_vy, r->side_v);
                else snprintf(what, sizeof what, "he %ss on the spot: %.2f m in 0.5 s (meant %.1f m/s)", gait_names[r->gait], moved, r->v);
                alarm_fire(r, 1, AL_IN_PLACE, what);
            }
        } else in_place_run = 0;
    } else in_place_run = 0;
    float one = acosf(fminf(fmaxf(r->hface[0] * q->hface[0] + r->hface[1] * q->hface[1], -1), 1)) * 57.3f;
    float some = quarter ? acosf(fminf(fmaxf(r->hface[0] * quarter->hface[0] + r->hface[1] * quarter->hface[1], -1), 1)) * 57.3f : 0;
    if (one > 60 || (r->climb == 1 && quarter && quarter->climb == 1 && some > 45)) {
        if (one > 60) snprintf(what, sizeof what, "he turned %.0f degrees in a frame (%s%s)", one, gait_names[r->gait >= 0 && r->gait < GAITS ? r->gait : 0], r->climb ? " on a wall" : "");
        else snprintf(what, sizeof what, "he turned %.0f degrees in 0.25 s on a wall", some);
        alarm_fire(r, 1, AL_SPIN, what);
    }
    /* gear-in-hand */
    for (int k = 0; k < 3; k++) {
        float d = NAN;
        static const int hands[4] = {0, 1, 3, 4};
        for (int h = 0; h < 4 && isfinite(r->gear[k][0]); h++)
            if (r->fresh[1] >> hands[h] & 1) {
                const float *b = r->bone[1][hands[h]];
                float e = hypotf(hypotf(b[0] - r->gear[k][0], b[1] - r->gear[k][1]), b[2] - r->gear[k][2]);
                if (!(e >= d)) d = e;
            }
        if (!isfinite(d) || r->gear_out[k] < 0) { gear_run[k] = 0; continue; }
        float *best = &gear_d[k][r->gear_out[k] ? 1 : 0];
        if (!(*best <= d)) *best = d;
        if (r->gear_out[k] || d > 0.2f) { gear_run[k] = 0; continue; }
        if (++gear_run[k] == 5) { snprintf(what, sizeof what, "his %s is %.2f m from his hand but put away", gear_names[k], d); alarm_fire(r, 1, AL_GEAR, what); }
    }
}
/* ===== OBSERVATORY: every bone =====
   The 127 bones of Link's body skeleton (the names as the body model has them: both Links have the same), each from the
   first of the five models (body, head, upper, lower armor, Zonai arm) that was drawn lately and has it skinned (joint =
   palette matrix x rest place) or rigid (palette translation), like body_bone does for the 15 parts. Per model a name ->
   slot map with the rest places, made again only when the model or its palette changes; each frame one read of each
   drawn model's palette. */
#define OBS_BONES 128
static char obs_skel_names[OBS_BONES][32];
static unsigned obs_skel_n, obs_skel_seq;   /* (how many names; bumped when the list is made) */
struct obs_skel_map { uintptr_t model, palette; int16_t sk[OBS_BONES], rg[OBS_BONES]; float rest[OBS_BONES][3]; int top; };
static struct obs_skel_map obs_maps[2][5];
static int obs_bone_name(const struct body_model *m, unsigned b, char out[32], int16_t ix[4]) {
    uintptr_t e = m->bones + b * 0x58, np = read_ptr(e);
    uint16_t len = 0;
    out[0] = 0;
    if (!np || !read_mem(np, &len, 2) || !len || len > 31 || !read_mem(np + 2, out, len) || !read_mem(e + 0x20, ix, 4 * sizeof *ix)) return 0;
    out[len] = 0;
    return 1;
}
static void obs_palette_ages(struct rec_frame *r, uint64_t frame) {
    static uintptr_t seen[2][5]; static uint64_t hash[2][5][2], changed[2][5];
    static float buf[512 * 12];
    for (int w = 0; w < 2; w++) for (int k = 0; k < 5; k++) {
        const struct body_model *m = &body_models[w][k];
        r->mdl_age[w][k] = r->mdl_full[w][k] = 0xff;
        if (!m->model) { seen[w][k] = 0; continue; }
        r->mdl_age[w][k] = (uint8_t)(frame - m->changed > 254 ? 254 : frame - m->changed);
        int top = obs_maps[w][k].model == m->model && obs_maps[w][k].top >= 0 ? obs_maps[w][k].top : 96;
        int any = 0;
        for (int c = 0; c < 2; c++) {
            if (c && !m->copy) continue;
            uint64_t h = 1469598103934665603ull;
            if (!read_mem(m->palette + (c ? m->copy : 0), buf, (size_t)(top + 1) * 0x30)) continue;
            const uint32_t *u = (const uint32_t *)buf;
            for (int q = 0; q < (top + 1) * 12; q++) h = (h ^ u[q]) * 1099511628211ull;
            if (h != hash[w][k][c]) any = 1;
            hash[w][k][c] = h;
        }
        if (seen[w][k] != m->model) { seen[w][k] = m->model; changed[w][k] = frame; }
        if (any) changed[w][k] = frame;
        r->mdl_full[w][k] = (uint8_t)(frame - changed[w][k] > 254 ? 254 : frame - changed[w][k]);
    }
}
static void obs_skel_take(struct rec_frame *r, uint64_t frame) {
    obs_palette_ages(r, frame);
    for (int w = 0; w < 2; w++) for (int b = 0; b < OBS_BONES; b++) { r->skel[w][b][0] = r->skel[w][b][1] = r->skel[w][b][2] = INT16_MIN; r->skel_from[w][b] = 0xff; }
    if (!obs_skel_n) {   /* the names: the body skeleton of whichever Link has one */
        const struct body_model *m = body_models[0][0].model ? &body_models[0][0] : &body_models[1][0];
        if (!m->model || m->count < 2) return;
        unsigned n = 0;
        for (unsigned b = 0; b < m->count && n < OBS_BONES; b++) { int16_t ix[4]; if (obs_bone_name(m, b, obs_skel_names[n], ix)) n++; }
        obs_skel_n = n; obs_skel_seq++;
    }
    for (int w = 0; w < 2; w++) {
        const float *pos = w ? r->him : r->you;
        if (!isfinite(pos[0])) continue;
        float cell[3];
        for (int c = 0; c < 3; c++) cell[c] = 10 * floorf(pos[c] / 10);
        for (int k = 0; k < 5; k++) {
            const struct body_model *m = &body_models[w][k];
            struct obs_skel_map *mp = &obs_maps[w][k];
            if (!m->model || frame - m->changed > 6) continue;
            if (mp->model != m->model || mp->palette != m->palette) {   /* (a new model: its bones by name) */
                mp->model = m->model; mp->palette = m->palette; mp->top = -1;
                for (int b = 0; b < OBS_BONES; b++) mp->sk[b] = mp->rg[b] = -1;
                for (unsigned b = 0; b < m->count && b < 400; b++) {
                    char name[32]; int16_t ix[4];
                    if (!obs_bone_name(m, b, name, ix)) continue;
                    for (unsigned c = 0; c < obs_skel_n; c++) if (!strcmp(name, obs_skel_names[c])) {
                        if (ix[2] >= 0 && ix[2] < 512) {
                            float ib[12];
                            if (!read_mem(m->inv_bind + (uintptr_t)ix[2] * 0x30, ib, sizeof ib)) break;
                            for (int q = 0; q < 3; q++) mp->rest[c][q] = -(ib[q] * ib[3] + ib[4 + q] * ib[7] + ib[8 + q] * ib[11]);
                            mp->sk[c] = ix[2]; if (ix[2] > mp->top) mp->top = ix[2];
                        } else if (ix[3] >= 0 && ix[3] < 512) { mp->rg[c] = ix[3]; if (ix[3] > mp->top) mp->top = ix[3]; }
                        break;
                    }
                }
            }
            if (mp->top < 0) continue;
            static float pal[512 * 12];
            uintptr_t at = m->palette + (m->cur ? m->copy : 0);
            if (!read_mem(at, pal, (size_t)(mp->top + 1) * 0x30)) continue;
            uint8_t from = (uint8_t)(k | (m->changed == frame ? 8 : 0));
            for (unsigned c = 0; c < obs_skel_n; c++) {
                if (r->skel_from[w][c] != 0xff || (mp->sk[c] < 0 && mp->rg[c] < 0)) continue;
                const float *pm = pal + (mp->sk[c] >= 0 ? mp->sk[c] : mp->rg[c]) * 12;
                float o[3];
                for (int q = 0; q < 3; q++)
                    o[q] = (mp->sk[c] >= 0 ? pm[q * 4] * mp->rest[c][0] + pm[q * 4 + 1] * mp->rest[c][1] + pm[q * 4 + 2] * mp->rest[c][2] : 0) + pm[q * 4 + 3] + cell[q] - pos[q];
                if (!(fabsf(o[0]) < 32 && fabsf(o[1]) < 32 && fabsf(o[2]) < 32)) continue;
                for (int q = 0; q < 3; q++) r->skel[w][c][q] = (int16_t)lrintf(o[q] * 1000);
                r->skel_from[w][c] = from;
            }
        }
    }
}
/* ===== OBSERVATORY: your side (input, camera, gear) =====
   Input: the host's own statics read in place (obs_in, by symbol name; never a call into input.c or gamepad.m).
   Camera: sead's LookAtCamera at [[PlayerCamera actor + 0x578] + 0x200] (+0x38 position, +0x44 look-at, +0x50 up),
   the actor found by name in the actor tree once (21 ms) and checked by name each second. */
static uint64_t obs_synth_button(unsigned code) {   /* (the input file's keys, as input.c's default table maps them) */
    switch (code) { case 38: return 1; case 40: case 49: return 2; case 34: return 4; case 32: return 8; case 6: return 16; case 8: return 32;
                    case 12: return 64; case 14: return 128; case 58: return 256; case 56: return 512; case 36: return 1024; case 48: case 53: return 2048;
                    case 3: return 4096; case 17: return 8192; case 4: return 16384; case 5: return 32768; default: return 0; }
}
static uintptr_t obs_cam_actor, obs_cam_vt;
static uint64_t obs_cam_checked_ns, obs_cam_looked_ns;
static void obs_cam_find(uintptr_t player) {
    uintptr_t root = fuse_root(player + 0x390), stack[256]; unsigned sp = 0, seen = 0;
    if (root) stack[sp++] = root;
    while (sp && seen < 30000) {
        uintptr_t nd = stack[--sp]; seen++;
        uintptr_t c0 = fuse_node_ok(read_ptr(nd)), c1 = fuse_node_ok(read_ptr(nd + 8));
        if (c0 && sp < 255) stack[sp++] = c0;
        if (c1 && sp < 255) stack[sp++] = c1;
        char nm[64];
        if (actor_name_at(nd - 0x390, nm) && !strcmp(nm, "PlayerCamera")) { obs_cam_actor = nd - 0x390; obs_cam_vt = 0; fprintf(stderr, "[obs] camera: PlayerCamera %#llx\n", (unsigned long long)obs_cam_actor); return; }
    }
}
static int lonk_read_camera(uintptr_t player, uint64_t now, float c[9]) {
    if (obs_cam_actor && now - obs_cam_checked_ns > 1000000000ull) {
        char nm[64]; obs_cam_checked_ns = now;
        if (!actor_name_at(obs_cam_actor, nm) || strcmp(nm, "PlayerCamera")) obs_cam_actor = obs_cam_vt = 0;
    }
    if (!obs_cam_actor && now - obs_cam_looked_ns > 5000000000ull) { obs_cam_looked_ns = now; obs_cam_find(player); }
    uintptr_t owner = obs_cam_actor ? read_ptr(obs_cam_actor + 0x578) : 0;
    uintptr_t cam = owner ? read_ptr(owner + 0x200) : 0;
    uintptr_t vt = cam ? read_ptr(cam) : 0;
    if (!vt || (obs_cam_vt && vt != obs_cam_vt)) {
        obs_cam_actor = obs_cam_vt = 0;
        return 0;
    }
    if (!read_mem(cam + 0x38, c, 9 * sizeof *c) || !valid_xyz(c) || !valid_xyz(c + 3)) return 0;
    obs_cam_vt = vt;
    return 1;
}
static void obs_side_take(struct rec_frame *r, uintptr_t player, uintptr_t him) {
    obs_in_look();
    if (obs_in.user_keys) for (int k = 0; k < 128; k++) if (obs_in.user_keys[k]) {
        r->in_user[k >> 3] |= (uint8_t)(1 << (k & 7));
        if (obs_in.key_button) r->in_buttons |= obs_in.key_button[k];
    }
    if (obs_in.keys) for (int k = 0; k < 128; k++) if (obs_in.keys[k]) { r->in_synth[k >> 3] |= (uint8_t)(1 << (k & 7)); r->in_buttons |= obs_synth_button((unsigned)k); }
    if (obs_in.mouse_down) for (int k = 0; k < 5; k++) if (obs_in.mouse_down[k]) { r->in_mouse |= (uint8_t)(1 << k); if (obs_in.mouse_button) r->in_buttons |= obs_in.mouse_button[k]; }
    if (obs_in.pending) r->in_buttons |= *obs_in.pending;
    if (obs_in.mouse_rx && obs_in.mouse_ry) { r->in_look[0] = *obs_in.mouse_rx; r->in_look[1] = *obs_in.mouse_ry; }
    {   /* sticks from keys: input.c's synthetic keys 0/2/13/1 (left stick) 123/124/125/126 (right), and the user's keys by keyAxis */
        int ax[9] = {0};
        if (obs_in.user_keys && obs_in.key_axis) for (int k = 0; k < 128; k++) if (obs_in.user_keys[k] && obs_in.key_axis[k] < 9) ax[obs_in.key_axis[k]] = 1;
        if (obs_in.mouse_down && obs_in.mouse_axis) for (int k = 0; k < 5; k++) if (obs_in.mouse_down[k] && obs_in.mouse_axis[k] < 9) ax[obs_in.mouse_axis[k]] = 1;
        const uint8_t *K = obs_in.keys; static const uint8_t zero[128]; if (!K) K = zero;
        r->in_stick[0] = (int16_t)(32767 * ((K[2] | ax[2]) - (K[0] | ax[1]))); r->in_stick[1] = (int16_t)(32767 * ((K[13] | ax[3]) - (K[1] | ax[4])));
        r->in_stick[2] = (int16_t)(32767 * ((K[124] | ax[6]) - (K[123] | ax[5]))); r->in_stick[3] = (int16_t)(32767 * ((K[126] | ax[7]) - (K[125] | ax[8])));
    }
    if (obs_in.pad) { r->in_pad_buttons = obs_in.pad->buttons; r->in_pad[0] = (int16_t)obs_in.pad->lx; r->in_pad[1] = (int16_t)obs_in.pad->ly; r->in_pad[2] = (int16_t)obs_in.pad->rx; r->in_pad[3] = (int16_t)obs_in.pad->ry; r->in_pad_on = (uint8_t)(obs_in.pad->connected != 0); }
    /* the camera */
    for (int k = 0; k < 9; k++) r->cam[k] = NAN;
    r->cam_hit[0] = r->cam_hit[1] = r->cam_head[0] = r->cam_head[1] = NAN;
    uint64_t now = r->ns;
    float c[9];
    if (lonk_read_camera(player, now, c)) {
        memcpy(r->cam, c, sizeof c);
        for (int w = 0; w < 2; w++) {   /* camera -> head */
            int hi = -1; for (unsigned b = 0; b < obs_skel_n; b++) if (!strcmp(obs_skel_names[b], "Head")) hi = (int)b;
            const float *pos = w ? r->him : r->you;
            if (hi < 0 || r->skel_from[w][hi] == 0xff || !isfinite(pos[0])) continue;
            float head[3], hit[3], nn[3];
            for (int q = 0; q < 3; q++) head[q] = pos[q] + r->skel[w][hi][q] / 1000.0f;
            r->cam_head[w] = sqrtf((head[0] - c[0]) * (head[0] - c[0]) + (head[1] - c[1]) * (head[1] - c[1]) + (head[2] - c[2]) * (head[2] - c[2]));
            if (obs_ray(c, head, hit, nn, NULL, NULL)) r->cam_hit[w] = sqrtf((hit[0] - c[0]) * (hit[0] - c[0]) + (hit[1] - c[1]) * (hit[1] - c[1]) + (hit[2] - c[2]) * (hit[2] - c[2]));
        }
    }
    /* your gear (his is in gear[] / gear_out[] already) */
    bool (*drawn)(uintptr_t, uint32_t) = (bool (*)(uintptr_t, uint32_t))game_fn(V143_SIG_DRAWN);
    uintptr_t eu = player ? pouch_eu(player) : 0;
    for (int k = 0; k < 3; k++) {
        static const unsigned links[3] = {0, 3, 4};
        uintptr_t g = eu ? eu_link_actor(eu, links[k]) : 0;
        r->ygear[k][0] = r->ygear[k][1] = r->ygear[k][2] = NAN;
        if (g && (!read_mem(g + ACTOR_POS, r->ygear[k], sizeof r->ygear[k]) || !valid_xyz(r->ygear[k]))) r->ygear[k][0] = r->ygear[k][1] = r->ygear[k][2] = NAN;
        r->ygear_out[k] = (int8_t)(g && drawn ? drawn(eu, links[k]) : -1);
    }
    for (int w = 0; w < 2; w++) {   /* (gear rotations: the user saw his sword on his back at another angle than theirs, and nothing recorded it) */
        uintptr_t e2 = (w ? him : player) ? pouch_eu(w ? him : player) : 0;
        for (int k = 0; k < 3; k++) {
            static const unsigned links[3] = {0, 3, 4};
            uintptr_t g = e2 ? eu_link_actor(e2, links[k]) : 0;
            for (int q = 0; q < 9; q++) r->gear_rot[w][k][q] = NAN;
            if (g && !read_mem(g + ACTOR_ROT, r->gear_rot[w][k], sizeof r->gear_rot[w][k])) for (int q = 0; q < 9; q++) r->gear_rot[w][k][q] = NAN;
        }
    }
}
static void obs_event_push(uint16_t type, uint64_t frame, const char *text);
static void obs_side_events(uintptr_t player, uintptr_t him, uint64_t frame, const char *cmds) {   /* (names that change now and then: as events, not per frame) */
    static char last_gear[300], last_cmds[400];
    if (strcmp(cmds, last_cmds)) { snprintf(last_cmds, sizeof last_cmds, "%s", cmds); obs_event_push(7, frame, cmds); }
    if (frame % 15) return;
    char g[300]; size_t n = 0;
    for (int w = 0; w < 2 && n < sizeof g; w++) {
        uintptr_t eu = (w ? him : player) ? pouch_eu(w ? him : player) : 0;
        n = log_append(g, sizeof g, n, "%s%s", w ? " | him" : "you", eu ? "" : " -");
        static const unsigned links[6] = {0, 3, 4, 8, 9, 10};
        static const char *const what[6] = {"w", "b", "s", "head", "upper", "lower"};
        for (int k = 0; eu && k < 6 && n < sizeof g; k++) {
            char nm[64];
            eu_link_name(eu, links[k], nm);
            n = log_append(g, sizeof g, n, " %s=%s", what[k], nm[0] ? nm : "-");
        }
    }
    if (strcmp(g, last_gear)) { snprintf(last_gear, sizeof last_gear, "%s", g); obs_event_push(6, frame, g); }
}
/* (rule v3, 2026-11-07: + an edge (top and underside within 3 cm) is skipped, near-wall faces (|n_y| < 0.25) don't
   count up/down, and the depth is the least of up/down and sideways (8 rays out, faces turned away = the way out)) */
/* In rock, exactly, per part: the grid scan's 0.25 m columns miss steep faces (it said his chest was out when a column
   straight through it said in: 2026-11-07), so each part gets its own column through it. Inside = the nearest surface
   above it is a top (a face turned up), or the nearest below it is an underside: what counting tops minus undersides
   got wrong where two rock pieces share a face (the 2 mm step past a hit skips the copy: the user's chest came out "in"
   under the slab's overhang). How deep: the gap to that nearest face x |its normal's y| (~ straight across the face).
   Casts: down from 8 m over it to it (tops), up from it (undersides), and down from it for the nearest below, both kinds. */
static void obs_rock_parts(struct rec_frame *r) {
    int w = (int)(r->frame & 1) ? 0 : 1;
    unsigned skipped0 = obs_skipped;
    for (int p = 0; p < BODY_PARTS; p++) {
        if (!(r->has[w] >> p & 1)) continue;
        int in, count; float deep;
        obs_rock_point(r->bone[w][p], &in, &deep, &count);
        r->rock_in[w][p] = (uint8_t)in;
        r->rock_count[w][p] = (uint8_t)(count < 0 ? 0 : count > 200 ? 200 : count);
        r->rock_top[w][p] = (int16_t)lrintf(fminf(deep, 300) * 100);
    }
    r->rock_skip = (uint16_t)(obs_skipped - skipped0 > 65535 ? 65535 : obs_skipped - skipped0);
    static uint64_t said_ns;
    if (r->rock_skip && r->ns - said_ns > 1000000000ull) { said_ns = r->ns; char t[96]; snprintf(t, sizeof t, "rock test passed through %s (%s's parts)", obs_skipped_name, w ? "his" : "your"); obs_event_push(4, r->frame, t); }
}
/* The 3D rock scanner: a grid of columns (OBS_SCAN_N a side, OBS_SCAN_STEP apart) round one of you, each cast down
   seeing only faces turned up (tops) and up seeing only faces turned down (undersides), each again past every hit
   (ray query +0x84 = 1: see obs_ray above). Going down a column, a top = into rock, an underside = out of it, so the
   surfaces say where the solid is (an overhang, a slab leaning over him, him inside it). A few columns a frame (at most
   ~0.6 ms), a whole scan in ~10 frames; round him and round you in turn every half second, round both at each
   bookmark, "survey lonk scan" now. Record 8: {u64 frame, ns; f32 x y z (the centre), step, top, bottom (from y);
   u16 n; u8 who, why} then per column (x outer, z inner, from -half to +half) u8 count + count x {i16 cm*2 + 1 if an
   underside, u8 layer}, highest first. */
#define OBS_SCAN_N 33
#define OBS_SCAN_STEP 0.25f
#define OBS_SCAN_MAX 12
#define OBS_SCAN_BYTES (64 + OBS_SCAN_N * OBS_SCAN_N * (1 + 2 * OBS_SCAN_MAX * 3))
struct obs_scan { uint64_t frame, ns; float c[3]; int who, why, next; size_t len; uint8_t data[OBS_SCAN_BYTES]; };
static struct obs_scan obs_scan_now;   /* (the one being made) */
static int obs_scan_busy;
static struct obs_scan obs_scan_out[3];   /* (made, for the writer) */
static _Atomic unsigned obs_scan_w, obs_scan_r;
static int obs_scan_want[4][2], obs_scan_wants;   /* (asked for: who, why) */
static unsigned obs_scans_done, obs_scans_lost;
static uint64_t obs_scan_last_ns;
static int obs_scan_turn;
static KEEP char obs_path[256];
static KEEP unsigned obs_layout_seq;
static KEEP _Atomic int obs_off = -1;   /* (-1 = not decided yet: TOTK_LONK_OBS=1 turns it on) */
static KEEP int obs_lite;
KEEP_REG(obs_lite);
static KEEP int obs_sim_on;
KEEP_REG(obs_sim_on);
static void __attribute__((unused)) obs_set_lite(int on) { obs_lite = !!on; }
static void obs_scan_ask(int who, int why) { if (obs_scan_wants < 4) { obs_scan_want[obs_scan_wants][0] = who; obs_scan_want[obs_scan_wants][1] = why; obs_scan_wants++; } }
static void obs_scan_step(const struct rec_frame *r) {
    struct obs_scan *sc = &obs_scan_now;
    if (obs_lite) {
        if (obs_scan_busy && !sc->why) obs_scan_busy = 0;   /* discard a partial automatic scan */
        if (!obs_scan_busy && !obs_scan_wants) return;
    }
    uint64_t t0 = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    if (!obs_scan_busy) {
        int who = -1, why = 0;
        if (obs_scan_wants) { who = obs_scan_want[0][0]; why = obs_scan_want[0][1]; obs_scan_wants--; memmove(obs_scan_want[0], obs_scan_want[1], sizeof obs_scan_want[0] * (size_t)obs_scan_wants); }
        else if (t0 - obs_scan_last_ns > 500000000ull) { who = obs_scan_turn ^= 1; why = 0; }
        if (who < 0) return;
        const float *pos = who ? r->him : r->you;
        if (!isfinite(pos[0]) || r->paused) return;
        obs_scan_last_ns = t0;
        sc->frame = r->frame; sc->ns = t0; sc->who = who; sc->why = why; sc->next = 0;
        for (int q = 0; q < 3; q++) sc->c[q] = pos[q];
        sc->c[0] = roundf(pos[0] / OBS_SCAN_STEP) * OBS_SCAN_STEP; sc->c[2] = roundf(pos[2] / OBS_SCAN_STEP) * OBS_SCAN_STEP;   /* (every scan on one world grid: their columns line up) */
        float head[6] = {sc->c[0], sc->c[1], sc->c[2], OBS_SCAN_STEP, 12.0f, -6.0f};
        uint16_t n = OBS_SCAN_N; uint8_t wb[2] = {(uint8_t)who, (uint8_t)why};
        memcpy(sc->data, &sc->frame, 8); memcpy(sc->data + 8, &sc->ns, 8); memcpy(sc->data + 16, head, sizeof head); memcpy(sc->data + 40, &n, 2); memcpy(sc->data + 42, wb, 2);
        sc->len = 44;
        obs_scan_busy = 1;
    }
    const float half = (OBS_SCAN_N - 1) / 2.0f * OBS_SCAN_STEP, top = sc->c[1] + 12.0f, bottom = sc->c[1] - 6.0f;
    while (sc->next < OBS_SCAN_N * OBS_SCAN_N && clock_gettime_nsec_np(CLOCK_UPTIME_RAW) - t0 < 600000) {
        int ix = sc->next / OBS_SCAN_N, iz = sc->next % OBS_SCAN_N;
        float x = sc->c[0] - half + ix * OBS_SCAN_STEP, z = sc->c[2] - half + iz * OBS_SCAN_STEP;
        float hs[2 * OBS_SCAN_MAX]; uint8_t un[2 * OBS_SCAN_MAX], ly[2 * OBS_SCAN_MAX]; int cnt = 0;
        for (int dir = 0; dir < 2; dir++) {
            float y = dir ? bottom : top;
            obs_faces = 1;
            for (int k = 0; k < OBS_SCAN_MAX && (dir ? y < top : y > bottom); k++) {
                float s0[3] = {x, y, z}, e0[3] = {x, dir ? top : bottom, z}, hit[3], nn[3]; uint32_t layer;
                if (!obs_ray_static(s0, e0, hit, nn)) break;
                memcpy(&layer, obs_q + 0x48, 4);
                hs[cnt] = hit[1]; un[cnt] = (uint8_t)dir; ly[cnt] = (uint8_t)layer; cnt++;
                y = hit[1] + (dir ? 0.002f : -0.002f);
            }
            obs_faces = 0;
        }
        for (int a = 1; a < cnt; a++) for (int b = a; b > 0 && hs[b] > hs[b - 1]; b--) {   /* (highest first) */
            float th = hs[b]; hs[b] = hs[b - 1]; hs[b - 1] = th; uint8_t tu = un[b]; un[b] = un[b - 1]; un[b - 1] = tu; tu = ly[b]; ly[b] = ly[b - 1]; ly[b - 1] = tu;
        }
        sc->data[sc->len++] = (uint8_t)cnt;
        for (int k = 0; k < cnt; k++) {
            int16_t v = (int16_t)(lrintf(fmaxf(-16000, fminf(16000, (hs[k] - sc->c[1]) * 100))) * 2 + un[k]);
            memcpy(sc->data + sc->len, &v, 2); sc->data[sc->len + 2] = ly[k]; sc->len += 3;
        }
        sc->next++;
    }
    if (sc->next < OBS_SCAN_N * OBS_SCAN_N) return;
    obs_scan_busy = 0;
    unsigned w = atomic_load(&obs_scan_w);
    if (w - atomic_load(&obs_scan_r) >= 3) { obs_scans_lost++; return; }
    struct obs_scan *o = &obs_scan_out[w % 3];
    o->len = sc->len; memcpy(o->data, sc->data, sc->len);
    atomic_store(&obs_scan_w, w + 1);
    obs_scans_done++;
}
/* ===== OBSERVATORY: the session recording =====
   Every recorded frame (the flight recorder's rec_frame, as it is) goes to one file for the whole game session,
   ~/Library/Logs/MacNativeGames/lonk_session_<date>_<time>.obs, not just the last 15 s: marks, the panel's button and
   alarms are bookmarks in it, and his decisions (lonk_say) are kept as text with their frame. The game thread only
   copies a frame into a ring; a thread of ours packs 256 frames at a time (raw deflate, libcompression) and appends.
   Records: {u32 'LOBS', u16 type, u16 layout, u32 bytes, u32 count} + bytes. Types: 1 layout (text: the frame's fields
   by name, type, count, offset; and the name tables), 2 frames (deflated, count frames of the layout's size), 3 mark
   (u64 frame, u64 ns, text "why\tnote"), 4 said (u64 frame, u64 ns, text). A new build of the plugin goes on in the
   same file (the path is KEEP) with its own layout record; the old build's thread drains its ring and stops once its
   build isn't the live one. tools/observatory/lens.py reads it. Off unless TOTK_LONK_OBS=1 (it costs ~1 ms a frame and
   ~120-240 MB an hour); "survey lonk obs" = status, "survey lonk obs off|on". */
enum { OBS_REC_LAYOUT = 1, OBS_REC_FRAMES = 2, OBS_REC_MARK = 3, OBS_REC_SAID = 4, OBS_REC_SKEL = 5, OBS_REC_GEAR = 6, OBS_REC_CMDS = 7, OBS_REC_SCAN = 8, OBS_REC_SCAN_Z = 9, OBS_REC_NEAR = 10 };   /* (9: a scan, raw deflate) */   /* (5: the bone names, "|"-separated, for skel[]; 6: both Links' gear names on a change; 7: your animation commands on a change) */
#define OBS_RING 2048
#define OBS_BLOCK 256
/* Publish both snapshots with the same obs_w store. Only the producer
   reads live state, including the toggle. Blocks can span toggle edges. */
struct obs_slot { struct rec_frame rec; struct sim_frame sim; int has_sim; };
static struct obs_slot *obs_ring;   /* (mapped on first use; an old build's writer unmaps it once it has stopped: old builds stay loaded) */
static _Atomic unsigned obs_w, obs_r;
struct obs_event { uint64_t frame, ns; uint16_t type; char text[238]; };
#define OBS_EVENTS 512
static struct obs_event obs_ev[OBS_EVENTS];
static _Atomic unsigned obs_ev_w, obs_ev_r;
static int obs_is_off(void) {
    if (obs_off < 0) {
        const char *e = getenv("TOTK_LONK_OBS");
        obs_off = !(e && !strcmp(e, "1"));
        obs_sim_on = !obs_off;
    }
    return obs_off;
}
static void obs_set_sim(int on) {
    (void)obs_is_off();   /* resolve the environment before an explicit override */
    obs_sim_on = !!on;
    if (on) obs_off = 0;
}
static unsigned obs_layout;   /* (this build's layout number) */
static _Atomic int obs_thread_on;
static int obs_tries;
static _Atomic unsigned long long obs_bytes, obs_frames_out, obs_dropped;
static uint64_t obs_frame_now;
static void obs_event_push(uint16_t type, uint64_t frame, const char *text) {
    unsigned w = atomic_load(&obs_ev_w);
    if (w - atomic_load(&obs_ev_r) >= OBS_EVENTS) { atomic_fetch_add(&obs_dropped, 1); return; }
    struct obs_event *e = &obs_ev[w % OBS_EVENTS];
    e->frame = frame; e->ns = clock_gettime_nsec_np(CLOCK_UPTIME_RAW); e->type = type;
    snprintf(e->text, sizeof e->text, "%s", text);
    atomic_store(&obs_ev_w, w + 1);
}
static void obs_mark(const char *why, const char *note) {
    if (obs_is_off() || !obs_path[0]) return;
    char t[238]; snprintf(t, sizeof t, "%s\t%s", why ? why : "", note ? note : "");
    obs_scan_ask(1, 1); obs_scan_ask(0, 1);
    obs_event_push(OBS_REC_MARK, obs_frame_now, t);
}
static int obs_write_rec(int fd, uint16_t type, const void *data, uint32_t len, uint32_t count) {
    static uint8_t out[16 + OBS_BLOCK * sizeof(struct rec_frame) + 4096 + OBS_SCAN_BYTES];
    if (len > sizeof out - 16) return 0;
    uint32_t head[4] = {0x53424f4c, (uint32_t)type | (uint32_t)obs_layout << 16, len, count};
    memcpy(out, head, 16); memcpy(out + 16, data, len);
    ssize_t put = write(fd, out, 16 + len);
    if (put > 0) atomic_fetch_add(&obs_bytes, (unsigned long long)put);
    return put == (ssize_t)(16 + len);
}
static int obs_layout_text(char *t, size_t size) {
    struct timespec wall; clock_gettime(CLOCK_REALTIME, &wall);
    int n = snprintf(t, size, "version 1\nframe_size %zu\nbody_parts %d\nclock %lld.%09ld %llu\n", sizeof(struct rec_frame), BODY_PARTS,
                     (long long)wall.tv_sec, wall.tv_nsec, (unsigned long long)clock_gettime_nsec_np(CLOCK_UPTIME_RAW));
#define OBS_F(name, ty, cnt) n += snprintf(t + n, size - n, "field %s %s %d %zu\n", #name, ty, (int)(cnt), offsetof(struct rec_frame, name));
    OBS_F(frame, "Q", 1) OBS_F(ns, "Q", 1) OBS_F(you, "f", 3) OBS_F(him, "f", 3) OBS_F(yface, "f", 2) OBS_F(hface, "f", 2) OBS_F(anchor, "f", 3)
    OBS_F(loop, "f", 1) OBS_F(clock, "f", 1) OBS_F(rate, "f", 1) OBS_F(v, "f", 1) OBS_F(climb_vy, "f", 1) OBS_F(side_v, "f", 1) OBS_F(gap, "f", 1)
    OBS_F(tilt, "f", 1) OBS_F(wall_n, "f", 2) OBS_F(yaw, "f", 1) OBS_F(gear, "f", 9) OBS_F(bone, "f", 2 * BODY_PARTS * 3) OBS_F(has, "H", 2)
    OBS_F(fresh, "H", 2) OBS_F(from, "B", 2 * BODY_PARTS) OBS_F(gait, "b", 1) OBS_F(kind, "b", 1) OBS_F(climb, "b", 1) OBS_F(clip, "b", 1)
    OBS_F(you_climb, "b", 1) OBS_F(air, "b", 1) OBS_F(swim, "b", 1) OBS_F(paused, "b", 1) OBS_F(emote, "b", 1) OBS_F(armed, "b", 1)
    OBS_F(gear_out, "b", 3) OBS_F(bodies, "b", 1) OBS_F(alarms, "I", 1) OBS_F(lost, "I", 1) OBS_F(teleports, "I", 1) OBS_F(him_actor, "Q", 1)
    OBS_F(you_cmds, "s", 48) OBS_F(buried, "b", 1) OBS_F(has_scene, "B", 1) OBS_F(scene, "f", 48) OBS_F(over, "f", 2) OBS_F(under, "f", 2)
    OBS_F(under_deg, "f", 2) OBS_F(water, "f", 2) OBS_F(dive, "b", 1) OBS_F(src, "s", 12) OBS_F(skel, "h", 2 * 128 * 3) OBS_F(skel_from, "B", 2 * 128)
    OBS_F(in_user, "B", 16) OBS_F(in_synth, "B", 16) OBS_F(in_mouse, "B", 1) OBS_F(in_pad_on, "B", 1) OBS_F(in_look, "f", 2) OBS_F(in_buttons, "Q", 1)
    OBS_F(in_pad_buttons, "Q", 1) OBS_F(in_stick, "h", 4) OBS_F(in_pad, "h", 4) OBS_F(cam, "f", 9) OBS_F(cam_hit, "f", 2) OBS_F(cam_head, "f", 2)
    OBS_F(ygear, "f", 9) OBS_F(ygear_out, "b", 3) OBS_F(mdl_age, "B", 10) OBS_F(mdl_full, "B", 10) OBS_F(rock_in, "B", 2 * BODY_PARTS) OBS_F(rock_top, "h", 2 * BODY_PARTS) OBS_F(rock_count, "B", 2 * BODY_PARTS) OBS_F(rock_skip, "H", 1) OBS_F(gear_rot, "f", 54)
    OBS_F(player_life, "i", 1) OBS_F(enemy_life, "i", 1) OBS_F(melee_contacts, "I", 1) OBS_F(melee_active, "B", 1) OBS_F(friendly_fire, "B", 1)
#undef OBS_F
    n += snprintf(t + n, size - n, "names parts"); for (int k = 0; k < BODY_PARTS; k++) n += snprintf(t + n, size - n, "|%s", body_names[k]);
    n += snprintf(t + n, size - n, "\nnames gaits"); for (int k = 0; k < GAITS; k++) n += snprintf(t + n, size - n, "|%s", gait_names[k]);
    n += snprintf(t + n, size - n, "\nnames moods"); for (int k = 0; k < LONK_KINDS; k++) n += snprintf(t + n, size - n, "|%s", lonk_names[k]);
    n += snprintf(t + n, size - n, "\nnames alarms"); for (int k = 0; k < AL_KINDS; k++) n += snprintf(t + n, size - n, "|%s", alarm_names[k]);
    n += snprintf(t + n, size - n, "\nnames clips|still|up|down|left|right\n");
    return n;
}
void runtime_survey_tick(uint64_t frame);   /* (this build's own tick: lonk_plugin_tick or survey_local_tick) */
static int obs_live(void) {   /* is this build the one the game runs now? (the host's survey_live: {init, command, tick, cancel_user}) */
    static const void *const *live; static int looked;
    if (!looked) { looked = 1; live = obs_host_sym("_survey_live"); }
    if (!live) return 1;
    const uintptr_t *impl = (const uintptr_t *)atomic_load((const void *_Atomic *)live);
    return !impl || impl[2] == (uintptr_t)&runtime_survey_tick;
}
/* Nearby actors, once a second, by the writer thread (a walk of the whole actor tree is ~21 ms: not the game thread's):
   read only, from the actor the game thread last saw as you (obs_near_player), every actor within 25 m of you or him.
   Record 10 (raw deflate): {u64 frame, ns} then lines "name x y z". */
static pthread_mutex_t obs_near_lock = PTHREAD_MUTEX_INITIALIZER;
static uintptr_t obs_near_player;
static float obs_near_at[2][3];
static uint64_t obs_near_frame;
static size_t obs_near_take(uint8_t *out, size_t size) {
    float at[2][3];
    pthread_mutex_lock(&obs_near_lock);
    uintptr_t player = obs_near_player;
    uint64_t frame = obs_near_frame;
    memcpy(at, obs_near_at, sizeof at);
    pthread_mutex_unlock(&obs_near_lock);
    if (!player) return 0;
    uint64_t ns = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    memcpy(out, &frame, 8); memcpy(out + 8, &ns, 8);
    size_t len = 16;
    uintptr_t root = fuse_root(player + 0x390), stack[256]; unsigned sp = 0, seen = 0;
    if (root) stack[sp++] = root;
    while (sp && seen < 30000) {
        uintptr_t nd = stack[--sp]; seen++;
        uintptr_t c0 = fuse_node_ok(read_ptr(nd)), c1 = fuse_node_ok(read_ptr(nd + 8));
        if (c0 && sp < 255) stack[sp++] = c0;
        if (c1 && sp < 255) stack[sp++] = c1;
        uintptr_t a = nd - 0x390; float q[3]; char nm[64];
        if (!read_mem(a + ACTOR_POS, q, sizeof q) || !valid_xyz(q)) continue;
        int near = 0;
        for (int w = 0; w < 2; w++) if (isfinite(at[w][0]) && fabsf(q[0] - at[w][0]) < 25 && fabsf(q[2] - at[w][2]) < 25 && fabsf(q[1] - at[w][1]) < 25) near = 1;
        if (!near || !actor_name_at(a, nm)) continue;
        int n = snprintf((char *)out + len, size - len, "%s %.2f %.2f %.2f\n", nm, q[0], q[1], q[2]);
        if (n <= 0 || len + (size_t)n >= size) break;
        len += (size_t)n;
    }
    return len;
}
static void *obs_writer(void *unused) {
    (void)unused;
    static size_t (*encode)(uint8_t *, size_t, const uint8_t *, size_t, void *, int);
    if (!encode) { void *h = dlopen("/usr/lib/libcompression.dylib", RTLD_NOW); encode = h ? (size_t (*)(uint8_t *, size_t, const uint8_t *, size_t, void *, int))dlsym(h, "compression_encode_buffer") : NULL; }
    int fd = open(obs_path, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd < 0 || !encode) { fprintf(stderr, "[obs] session: can't write %s%s\n", obs_path, encode ? "" : " (no libcompression)"); if (fd >= 0) close(fd); atomic_store(&obs_thread_on, 0); return NULL; }
    static char lt[8192];
    int ln = obs_layout_text(lt, sizeof lt);
    obs_write_rec(fd, OBS_REC_LAYOUT, lt, (uint32_t)ln, 0);
    static struct rec_frame block[OBS_BLOCK];
    static struct sim_frame sims[OBS_BLOCK];
    _Static_assert(sizeof sims <= sizeof block, "sim compression buffer");
    static uint8_t packed[OBS_BLOCK * sizeof(struct rec_frame) + 4096];
    unsigned skel_sent = 0, grace = 0;
    uint64_t near_ns = 0, last_flush = 0;
    for (;;) {
        int live = obs_live(), stopping = !live || atomic_load(&obs_off);
        if (obs_skel_seq != skel_sent && obs_skel_n) {
            static char names[OBS_BONES * 33]; int nl = 0;
            for (unsigned c = 0; c < obs_skel_n; c++) nl += snprintf(names + nl, sizeof names - nl, "%s%s", c ? "|" : "", obs_skel_names[c]);
            obs_write_rec(fd, OBS_REC_SKEL, names, (uint32_t)nl, obs_skel_n);
            skel_sent = obs_skel_seq;
        }
        unsigned ev_r = atomic_load(&obs_ev_r), ev_w = atomic_load(&obs_ev_w);
        for (; ev_r != ev_w; ev_r++) {
            const struct obs_event *e = &obs_ev[ev_r % OBS_EVENTS];
            uint8_t buf[256]; size_t tl = strnlen(e->text, sizeof e->text);
            memcpy(buf, &e->frame, 8); memcpy(buf + 8, &e->ns, 8); memcpy(buf + 16, e->text, tl);
            obs_write_rec(fd, e->type, buf, (uint32_t)(16 + tl), 1);
        }
        atomic_store(&obs_ev_r, ev_r);
        for (unsigned sr = atomic_load(&obs_scan_r), sw = atomic_load(&obs_scan_w); sr != sw; sr++) {
            const struct obs_scan *o = &obs_scan_out[sr % 3];
            static uint8_t zs[OBS_SCAN_BYTES + 1024];
            size_t zl = encode(zs, sizeof zs, o->data, o->len, NULL, 0x205);
            if (zl) obs_write_rec(fd, OBS_REC_SCAN_Z, zs, (uint32_t)zl, (uint32_t)o->len);   /* (count = the unpacked size) */
            else obs_write_rec(fd, OBS_REC_SCAN, o->data, (uint32_t)o->len, 1);
            atomic_store(&obs_scan_r, sr + 1);
        }
        if (!stopping && clock_gettime_nsec_np(CLOCK_UPTIME_RAW) - near_ns > 1000000000ull) {
            near_ns = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
            static uint8_t nb[32768], nz[32768 + 1024];
            size_t nl = obs_near_take(nb, sizeof nb);
            size_t zl = nl > 16 ? encode(nz, sizeof nz, nb, nl, NULL, 0x205) : 0;
            if (zl) obs_write_rec(fd, OBS_REC_NEAR, nz, (uint32_t)zl, (uint32_t)nl);
        }
        unsigned r = atomic_load(&obs_r), w = atomic_load(&obs_w);
        /* (a full block, or what's there every ~2 s, or all of it when stopping) */
        uint64_t now = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
        while (w - r >= OBS_BLOCK || (w != r && (now - last_flush > 2000000000ull || stopping))) {
            unsigned cnt = w - r < OBS_BLOCK ? w - r : OBS_BLOCK;
            unsigned nsim = 0;
            for (unsigned k = 0; k < cnt; k++) {
                const struct obs_slot *slot = &obs_ring[(r + k) % OBS_RING];
                block[k] = slot->rec;
                if (slot->has_sim) sims[nsim++] = slot->sim;
            }
            size_t got = encode(packed, sizeof packed, (const uint8_t *)block, cnt * sizeof(struct rec_frame), NULL, 0x205 /* COMPRESSION_ZLIB: raw deflate */);
            if (got && obs_write_rec(fd, OBS_REC_FRAMES, packed, (uint32_t)got, cnt)) {
                atomic_fetch_add(&obs_frames_out, cnt);
                if (nsim) {
                    got = encode(packed, sizeof packed, (const uint8_t *)sims, nsim * sizeof *sims, NULL, 0x205);
                    if (!got || !obs_write_rec(fd, OBS_REC_SIM, packed, (uint32_t)got, nsim))
                        atomic_fetch_add(&obs_dropped, nsim);
                }
            } else atomic_fetch_add(&obs_dropped, cnt);
            r += cnt; atomic_store(&obs_r, r); last_flush = now;
        }
        if (stopping && (live || ++grace > 5)) {
            /* Serialize the final empty check with pushes and off/on commands.
               A quick re-enable can keep this writer, even during the drain. */
            pthread_mutex_lock(&survey_lock);
            if ((!live || atomic_load(&obs_off)) && atomic_load(&obs_w) == r &&
                atomic_load(&obs_ev_w) == ev_r && atomic_load(&obs_scan_r) == atomic_load(&obs_scan_w)) {
                struct obs_slot *ring = obs_ring;
                obs_ring = NULL;
                close(fd);
                atomic_store(&obs_thread_on, 0);
                pthread_mutex_unlock(&survey_lock);
                if (ring) munmap(ring, OBS_RING * sizeof *ring);
                if (!live) fprintf(stderr, "[obs] session: an old build's writer stopped\n");
                return NULL;
            }
            pthread_mutex_unlock(&survey_lock);
            continue;
        }
        usleep(200000);
    }
}
static void obs_sim_attack(struct sim_enemy *e, uintptr_t owner, uintptr_t table) {
    uintptr_t sh = table ? read_ptr(table + V143_COMP_SENSOR_HIT) : 0;
    if (!sh || !survey_main || read_ptr(sh) != survey_main + V143_VT_SENSOR_HIT ||
        read_ptr(sh + V143_COMP_OWNER) != owner) return;
    uintptr_t atk = read_ptr(sh + V143_SH_ATK_PTR);
    uint32_t id, check;
    int32_t power;
    if (!atk || !read_mem(atk + V143_ATK_ID, &id, 4) || !id ||
        !read_mem(atk + V143_ATK_POWER, &power, 4) ||
        !read_mem(atk + V143_ATK_ID, &check, 4) || check != id) return;
    e->flags |= SIM_SENSOR;
    e->atk_id = id;
    e->atk_power = (float)power;
}

static void obs_sim_arrows(struct sim_frame *s, const struct sim_frame *prev, uintptr_t owner, uint8_t kind) {
    if (!owner || s->arrow_count == LONK_SIM_MAX_ARROWS) return;
    unsigned count = 0;
    uintptr_t shooter, pool = arrow_pool(owner, &shooter, &count);
    for (unsigned i = 0; pool && i < count && s->arrow_count < LONK_SIM_MAX_ARROWS; i++) {
        uintptr_t slot = pool + i * 0xf8;
        if (arrow_state(slot) != 2) continue;
        uintptr_t actor = eu_link_actor(slot, 0);
        struct sim_arrow a = {.owner_kind = kind, .state = 2};
        if (!actor || !read_mem(actor + V143_ACTOR_ID, &a.id, 4) || !a.id ||
            !read_mem(actor + ACTOR_POS, a.pos, sizeof a.pos) || !valid_xyz(a.pos) ||
            eu_link_actor(slot, 0) != actor || !coop_id(actor, a.id)) continue;
        a.fused = arrow_material(arrow_component(actor)) != 0;
        memcpy(a.prev, a.pos, sizeof a.pos);
        for (unsigned j = 0; prev && j < prev->arrow_count; j++)
            if (prev->arrows[j].id == a.id && prev->arrows[j].owner_kind == kind)
                memcpy(a.prev, prev->arrows[j].pos, sizeof a.prev);
        s->arrows[s->arrow_count++] = a;
    }
}

static void obs_sim_floor(const struct rec_frame *r, int who, float *height, float *up) {
    const float *p = who ? r->him : r->you;
    if (!valid_xyz(p)) return;
    if (r->has_scene) {
        if (isfinite(r->under[who]) && isfinite(r->under_deg[who])) {
            *height = p[1] + r->under[who];
            *up = cosf(r->under_deg[who] / 57.3f);
        }
    } else {
        float h, ny;
        if (ray_floor(p[0], p[2], p[1] + .7f, p[1] - 20, &h, &ny) && isfinite(h) && isfinite(ny)) {
            *height = h;
            *up = ny;
        }
    }
}

static void obs_sim_take(struct sim_frame *s, const struct rec_frame *r, uintptr_t player,
                         const struct sim_frame *prev) {
    memset(s, 0, sizeof *s);
    s->frame = r->frame;
    s->dt = lonk_dt;
    s->ground_mode = ground_mode;
    s->p_bow_out = r->ygear_out[1] > 0;
    s->p_shield_out = r->ygear_out[2] > 0;
    s->p_riding = travel_read(r->you_cmds).ride;
    uintptr_t pe = player ? read_ptr(player + V143_ACTOR_COMP_TBL) : 0;
    pe = pe ? read_ptr(pe + V143_COMP_EU) : 0;
    uintptr_t held = pe && read_ptr(pe + V143_COMP_OWNER) == player ? eu_link_actor(pe, 0) : 0;
    char name[64];
    if (held && actor_name_at(held, name))
        s->p_weapon_kind = !strncmp(name, "Weapon_Spear", 12) ? SIM_SPEAR :
                           !strncmp(name, "Weapon_Lsword", 13) ? SIM_HEAVY : SIM_SWORD;
    obs_sim_floor(r, 0, &s->you_floor, &s->you_up);
    obs_sim_floor(r, 1, &s->him_floor, &s->him_up);
    for (unsigned i = 0; i < sizeof team.tracks / sizeof *team.tracks && s->enemy_count < LONK_SIM_MAX_ENEMIES; i++) {
        const struct coop_track *t = &team.tracks[i];
        struct sim_enemy e = {.id = t->id, .kind = t->kind, .max_hp = -1};
        if (!t->actor || (e.hp = coop_read(t, e.pos)) <= 0) continue;
        e.flags = (t->kind != C_NORMAL && t->kind != C_FLY ? SIM_BOSS : 0) | (t->intent > 0 ? SIM_INTENT : 0);
        float rot[9];
        if (read_mem(t->actor + ACTOR_ROT, rot, sizeof rot)) {
            float len = hypotf(rot[2], rot[8]);
            if (isfinite(len) && len > .1f) { e.face[0] = rot[2] / len; e.face[1] = rot[8] / len; }
        }
        if (prev && prev->frame + 1 == s->frame && s->dt > 0) for (unsigned j = 0; j < prev->enemy_count; j++)
            if (prev->enemies[j].id == e.id) {
                float dx = e.pos[0] - prev->enemies[j].pos[0], dy = e.pos[1] - prev->enemies[j].pos[1], dz = e.pos[2] - prev->enemies[j].pos[2];
                if (dx*dx + dy*dy + dz*dz <= 25.f) { e.vel[0] = dx / s->dt; e.vel[1] = dy / s->dt; e.vel[2] = dz / s->dt; }
            }
        anim_cmds(t->actor, e.anim, sizeof e.anim);
        uintptr_t table = read_ptr(t->actor + V143_ACTOR_COMP_TBL);
        obs_sim_attack(&e, t->actor, table);
        uintptr_t eu = table ? read_ptr(table + V143_COMP_EU) : 0;
        if (eu && read_ptr(eu + V143_COMP_OWNER) == t->actor) for (unsigned k = 0; k < 4; k++) {
            uintptr_t w = eu_link_actor(eu, k);
            uintptr_t wt = w ? read_ptr(w + V143_ACTOR_COMP_TBL) : 0;
            uintptr_t wc = wt ? read_ptr(wt + V143_COMP_WEAPON) : 0;
            uint32_t state;
            float pos[3];
            if (!wc || read_ptr(wc) != survey_main + V143_VT_WEAPON || read_ptr(wc + V143_COMP_OWNER) != w ||
                !read_mem(w + V143_ACTOR_STATE, &state, 4) || state != 4 ||
                !read_mem(w + ACTOR_POS, pos, sizeof pos) || !valid_xyz(pos) ||
                !read_mem(w + ACTOR_ROT, rot, sizeof rot) || !weapon_rotation_valid(rot)) continue;
            obs_sim_attack(&e, w, wt);
            e.flags |= SIM_ARMED;
            memcpy(e.weapon_pos, pos, sizeof pos);
            memcpy(e.weapon_rot, rot, sizeof rot);
            if (e.atk_id) break;
        }
        if (!coop_id(t->actor, e.id)) continue;
        s->enemies[s->enemy_count++] = e;
        obs_sim_arrows(s, prev, t->actor, SIM_ENEMY);
    }
    obs_sim_arrows(s, prev, player, SIM_PLAYER);
    obs_sim_arrows(s, prev, r->him_actor, SIM_TWIN);
}
static void obs_push(const struct rec_frame *r, uintptr_t player) {   /* (the game thread: one frame into the ring) */
    obs_frame_now = r->frame;
    pthread_mutex_lock(&obs_near_lock);
    obs_near_player = player;
    obs_near_frame = r->frame;
    memcpy(obs_near_at[0], r->you, sizeof r->you);
    memcpy(obs_near_at[1], r->him, sizeof r->him);
    pthread_mutex_unlock(&obs_near_lock);
    if (!obs_path[0]) {
        time_t now = time(NULL); struct tm tm; localtime_r(&now, &tm);
        const char *home = getenv("HOME");
        char stamp[32]; strftime(stamp, sizeof stamp, "%Y%m%d_%H%M%S", &tm);
        snprintf(obs_path, sizeof obs_path, "%s/Library/Logs/MacNativeGames/lonk_session_%s.obs", home ? home : "/tmp", stamp);
        fprintf(stderr, "[obs] session: %s\n", obs_path);
    }
    if (!atomic_load(&obs_thread_on)) {
        if (obs_tries > 3) return;
        if (!obs_layout) obs_layout = ++obs_layout_seq;
        if (!obs_ring) {
            void *m = mmap(NULL, OBS_RING * sizeof *obs_ring, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
            if (m == MAP_FAILED) return;
            obs_ring = m;
        }
        atomic_store(&obs_thread_on, 1);
        pthread_t t;
        if (pthread_create(&t, NULL, obs_writer, NULL)) {
            obs_tries++;
            atomic_store(&obs_thread_on, 0);
            return;
        }
        obs_tries = 0;
        pthread_detach(t);
    }
    if (!obs_ring) return;
    unsigned w = atomic_load(&obs_w);
    if (w - atomic_load(&obs_r) >= OBS_RING) { atomic_fetch_add(&obs_dropped, 1); return; }
    struct obs_slot *slot = &obs_ring[w % OBS_RING];
    slot->has_sim = obs_sim_on;
    if (slot->has_sim) {
        const struct obs_slot *last = &obs_ring[(w - 1) % OBS_RING];
        obs_sim_take(&slot->sim, r, player, last->has_sim && last->sim.frame + 1 == r->frame ? &last->sim : NULL);
    }
    struct rec_frame *d = &slot->rec;
    *d = *r;
    if (r->said[0]) obs_event_push(OBS_REC_SAID, r->frame, r->said);
    memset(d->said, 0, sizeof d->said);
    atomic_store(&obs_w, w + 1);
}
static void rec_take(uintptr_t player, uint64_t frame) {
    uint64_t t0 = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    uintptr_t him = 0;
    int bodies = 0;
    for (unsigned i = 0; i < stalker_count; i++) if (is_lonk_name(stalkers[i].name)) { him = stalkers[i].actor; bodies++; }
    struct rec_frame *r = &rec_ring[rec_head], *q = rec_count ? &rec_ring[(rec_head + REC_FRAMES - 1) % REC_FRAMES] : NULL;
    memset(r, 0, sizeof *r);
    r->frame = frame; r->ns = t0; r->bodies = (int8_t)bodies;
    uintptr_t who[2] = {player, him};
    for (int w = 0; w < 2; w++) {
        float *pos = w ? r->him : r->you, *face = w ? r->hface : r->yface, rot[9];
        face[0] = 0; face[1] = 1;
        if (!who[w] || !read_mem(who[w] + ACTOR_POS, pos, 3 * sizeof(float)) || !valid_xyz(pos)) { pos[0] = pos[1] = pos[2] = NAN; continue; }
        if (read_mem(who[w] + ACTOR_ROT, rot, sizeof rot)) { float l = hypotf(rot[2], rot[8]); if (l > 0.1f) { face[0] = rot[2] / l; face[1] = rot[8] / l; } }
        float cell[3];
        for (int c = 0; c < 3; c++) cell[c] = 10 * floorf(pos[c] / 10);
        for (int p = 0; p < BODY_PARTS; p++) {
            int from;
            if (!body_bone(w, p, cell, frame, r->bone[w][p], &from)) continue;
            r->has[w] |= (uint16_t)(1u << p); r->from[w][p] = (uint8_t)from;
            if (body_models[w][from].changed == frame) r->fresh[w] |= (uint16_t)(1u << p);
        }
    }
    int observe = !obs_is_off();
    char cmds[400];
    anim_cmds(player, cmds, sizeof cmds);
    snprintf(r->you_cmds, sizeof r->you_cmds, "%s", cmds);
    if (observe) {
        obs_skel_take(r, frame);
        obs_side_take(r, player, him);
        obs_side_events(player, him, frame, cmds);
        /* Unmeasured parts retain the recording format's missing-value sentinels. */
        memset(r->rock_in, 0xff, sizeof r->rock_in); memset(r->rock_count, 0xff, sizeof r->rock_count);
        for (int w = 0; w < 2; w++) for (int p = 0; p < BODY_PARTS; p++) r->rock_top[w][p] = INT16_MIN;
        if (!obs_lite) obs_rock_parts(r);
        obs_scan_step(r);
        r->player_life = melee_life(player);
        float enemy_pos[3];
        r->enemy_life = lonk_enemy_left && melee_enemy ? coop_read(team.selected,enemy_pos) : -1;
        r->melee_contacts = melee_contacts;
        r->melee_active = melee_weapon != 0;
        r->friendly_fire = melee_friendly();
    }
    lonk_said_take(r->said, sizeof r->said);
    r->you_climb = (int8_t)lonk_you_climb;
    r->gait = (int8_t)lonk_gait; r->kind = (int8_t)lonk_kind; r->climb = (int8_t)lonk_climb; r->clip = (int8_t)lonk_climb_clip;
    r->dive = (int8_t)(lonk_dive != 0);
    r->air = (int8_t)(lonk_air != 0); r->swim = (int8_t)(lonk_swim != 0); r->paused = (int8_t)lonk_paused; r->emote = (int8_t)lonk_body_emote; r->armed = (int8_t)(lonk_armed != 0);
    r->loop = r->clock = NAN;
    if (him && lonk_body) { read_mem(lonk_body + 0x1e0, &r->loop, sizeof r->loop); read_mem(lonk_body + 0x1ec, &r->clock, sizeof r->clock); }
    r->rate = lonk_rate; r->v = lonk_v; r->climb_vy = climb_vy; r->side_v = climb_side_v * (float)climb_side_dir; r->gap = lonk_climb_gap - climb_fit_d; r->tilt = climb_tilt; r->yaw = climb_yaw;
    memcpy(r->anchor, lonk_anchor, sizeof r->anchor);
    r->wall_n[0] = climb_n[0]; r->wall_n[1] = climb_n[1]; r->lost = lonk_stat_lost; r->teleports = lonk_teleports; r->him_actor = him;
    bool (*drawn)(uintptr_t, uint32_t) = (bool (*)(uintptr_t, uint32_t))game_fn(V143_SIG_DRAWN);
    uintptr_t eu = him ? pouch_eu(him) : 0;
    for (int k = 0; k < 3; k++) {
        static const unsigned links[3] = {0, 3, 4};
        uintptr_t g = eu ? eu_link_actor(eu, links[k]) : 0;
        r->gear[k][0] = r->gear[k][1] = r->gear[k][2] = NAN;
        if (g && (!read_mem(g + ACTOR_POS, r->gear[k], sizeof r->gear[k]) || !valid_xyz(r->gear[k]))) r->gear[k][0] = r->gear[k][1] = r->gear[k][2] = NAN;
        r->gear_out[k] = (int8_t)(g && drawn ? drawn(eu, links[k]) : -1);
    }
    /* buried: his whole body in the rock. The inside test (rays from his chest to each part) said "a toe" while all of
       him was in the slab with only his weapon's fused rock sticking out (the user's photo, 2026-11-06): from inside,
       those rays hit nothing. So from outside in: toward his chest from 2 m off on 4 sides, from 2.5 m over him, and
       from your chest; rock first on 5 or more = buried (against a wall, in a corner or under an overhang it's 1 to 3) */
    if (isfinite(r->him[0])) {
        float c[3] = {r->him[0], r->him[1] + 1.2f, r->him[2]}, hit2[3];
        float ends[6][3] = {{c[0] + 2, c[1], c[2]}, {c[0] - 2, c[1], c[2]}, {c[0], c[1], c[2] + 2}, {c[0], c[1], c[2] - 2}, {c[0], c[1] + 2.5f, c[2]},
                            {r->you[0], r->you[1] + 1.2f, r->you[2]}};
        int n6 = 0, used = 0;
        for (int k = 0; k < 6; k++) {
            if (k == 5 && !(isfinite(r->you[0]) && hypotf(r->you[0] - c[0], r->you[2] - c[2]) < 8)) continue;
            used++;
            n6 += ray_cast(ends[k], c, hit2, NULL);
        }
        r->buried = (int8_t)(used == 6 ? n6 : n6 + (n6 >= 5));
        lonk_buried = (unsigned)r->buried;
    } else lonk_buried = 0;
    if (!obs_lite && frame % 2 == 0 && isfinite(r->him[0])) {
        static const float hts[3] = {0.6f, 1.3f, 1.75f};
        r->has_scene = 1;
        for (int k = 0; k < 3; k++) for (int d = 0; d < 16; d++) {
            float ang = d * 0.392699f, f[3] = {r->him[0], r->him[1] + hts[k], r->him[2]}, t[3] = {f[0] + sinf(ang) * SCENE_R, f[1], f[2] + cosf(ang) * SCENE_R}, hit[3];
            r->scene[k][d] = ray_cast(f, t, hit, NULL) ? hypotf(hit[0] - f[0], hit[2] - f[2]) : NAN;
        }
        for (int w = 0; w < 2; w++) {
            const float *pos = w ? r->him : r->you;
            float h, up = 1;
            r->over[w] = r->under[w] = r->under_deg[w] = r->water[w] = NAN;
            if (!isfinite(pos[0])) continue;
            float ws;
            if (observe && water_surface(pos[0], pos[2], pos[1] + 3, pos[1] - 40, &ws)) r->water[w] = ws - pos[1];
            if (ray_floor(pos[0], pos[2], pos[1] + 12, pos[1] + 1.9f, &h, NULL)) r->over[w] = h - pos[1];
            if (ray_floor(pos[0], pos[2], pos[1] + 0.7f, pos[1] - 20, &h, &up)) { r->under[w] = h - pos[1]; r->under_deg[w] = acosf(fminf(up, 1)) * 57.3f; }
        }
        snprintf(r->src, sizeof r->src, "%s", lonk_src_now);
    }
    rec_head = (rec_head + 1) % REC_FRAMES;
    if (rec_count < REC_FRAMES) rec_count++;
    if (!alarms_off) alarm_check(r, q);
    if (observe) obs_push(r, player);
    rec_spent_ns += clock_gettime_nsec_np(CLOCK_UPTIME_RAW) - t0; rec_spent_n++;
    if (!alarm_stats_ns) alarm_stats_ns = t0;
    if (t0 - alarm_stats_ns >= 60000000000ull) {   /* a line a minute: how often each test went off, on him and on you */
        char line[1200];
        int len = snprintf(line, sizeof line, "[alarm] last minute: him");
        for (int w = 1; w >= 0; w--) {
            if (!w) len += snprintf(line + len, sizeof line - len, " | you (same tests)");
            int any = 0;
            for (int k = 0; k < AL_KINDS; k++) if (alarm_n[w][k]) { len += snprintf(line + len, sizeof line - len, " %s %u", alarm_names[k], alarm_n[w][k]); any = 1; }
            if (!any) len += snprintf(line + len, sizeof line - len, " nothing");
        }
        len += snprintf(line + len, sizeof line - len, " | standing, lowest foot part: him %.2f you %.2f m | nearest a hand, out/away:", feet_n[1] ? feet_sum[1] / feet_n[1] : NAN,
                        feet_n[0] ? feet_sum[0] / feet_n[0] : NAN);
        for (int k = 0; k < 3; k++) len += snprintf(line + len, sizeof line - len, " %s %.2f/%.2f", gear_names[k], gear_d[k][1], gear_d[k][0]);
        snprintf(line + len, sizeof line - len, " | %.3f ms a frame", rec_spent_n ? rec_spent_ns / 1e6 / rec_spent_n : 0.0);
        fprintf(stderr, "%s\n", line);
        fs_print(); al_details();
        memset(alarm_n, 0, sizeof alarm_n); memset(feet_sum, 0, sizeof feet_sum); memset(feet_n, 0, sizeof feet_n);
        for (int k = 0; k < 3; k++) gear_d[k][0] = gear_d[k][1] = NAN;
        rec_spent_ns = 0; rec_spent_n = 0; alarm_stats_ns = t0;
    }
}
#endif
