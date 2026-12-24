#ifndef LONK_TARGET_GUEST
/* Called with survey_lock held. Keep early returns and new setters under the
   same lock as the frame tick. Helpers here may only take leaf locks. */
static int survey_command_locked(const char *line) {
    char op[16], tag[64], name[64] = {0}; float xyz[3] = {0}; unsigned hold = 0; int used = 0, kind = 0;
    if (sscanf(line, "survey %15s %63s %n", op, tag, &used) == 2 && used && !line[used] && !strcmp(op, "pos")) kind = 1;
    used = 0;
    if (sscanf(line, "survey move %63s %f %f %f %u %n", tag, &xyz[0], &xyz[1], &xyz[2], &hold, &used) == 5 &&
        used && !line[used] && valid_xyz(xyz) && hold >= 1 && hold <= 600) kind = 2;
    used = 0;
    float off[3] = {2.0f, 0.0f, 1.5f};   /* optional: survey spawn <tag> <Name> [forward [sideways [up]]] metres; tag "prop" stays on its own */
#ifdef SURVEY_ACTOR_SPAWN
    if (sscanf(line, "survey spawn %63s %63s %n", tag, name, &used) == 2 && used && !line[used]) kind = 3;
    else if ((used = 0, sscanf(line, "survey spawn %63s %63s %f %n", tag, name, &off[0], &used) == 3 && used && !line[used]) ||
             (used = 0, sscanf(line, "survey spawn %63s %63s %f %f %n", tag, name, &off[0], &off[1], &used) == 4 && used && !line[used]) ||
             (used = 0, sscanf(line, "survey spawn %63s %63s %f %f %f %n", tag, name, &off[0], &off[1], &off[2], &used) == 5 && used && !line[used])) {
        if (isfinite(off[0]) && isfinite(off[1]) && isfinite(off[2]) && fabsf(off[0]) <= 30 && fabsf(off[1]) <= 30 && fabsf(off[2]) <= 30) kind = 3;
    }
    if (kind == 3) {
        for (const char *p = name; *p; ++p) if (!isalnum((unsigned char)*p) && *p != '_') kind = 0;
    }
#endif
#ifdef SURVEY_SPAWN
#if defined(TOTK_GAME_V143)
    if (!strncmp(line,"survey lonk surf ",17)) {
        char arg[64]={0}; sscanf(line+17,"%63[^\r\n]",arg);
        int t, request=0;
        used=0;
        if (!strcmp(arg,"off")) request=-1;
        else if (!strcmp(arg,"run")) request=1;
        else if (sscanf(arg,"pose %d %n",&t,&used)==1 && used && !arg[used] && t>=BOARD_ON && t<=BOARD_HIT) request=t;
        else if (strcmp(arg,"status")) { lonk_say("[survey] surf pose 3056..3069, run, off, status\n"); return 1; }
        if (request) surf.request=request;
        lonk_say("[survey] surf pose=%d speed=%.2f up=%.3f gap=%.3f samples=%u socket=%u buffers=%u child=%u ik=%u\n",
                 surf.pose,hypotf(surf.v[0],surf.v[2]),surf.up[1],surf.gap,surf.samples,surf.socket,surf.buffers,surf.children,surf.pose?fik_writes-surf.writes:0);
        return 1;
    }
#endif
    unsigned frames = 0; float speed = 2.5f, stop = 1.5f; int fields = 0;
    if (!kind && ((used = 0, (fields = sscanf(line, "survey stalk %u %n", &frames, &used)) == 1 && used && !line[used]) ||
                  (used = 0, (fields = sscanf(line, "survey stalk %u %f %n", &frames, &speed, &used)) == 2 && used && !line[used]) ||
                  (used = 0, (fields = sscanf(line, "survey stalk %u %f %f %n", &frames, &speed, &stop, &used)) == 3 && used && !line[used]))) {
        if (frames > 36000 || !isfinite(speed) || speed < 0 || speed > 20 || !isfinite(stop) || stop < 0 || stop > 30) {
            fprintf(stderr, "[survey] rejected: stalk <0..36000 frames> [0..20 m/s [0..30 m]]\n"); return 1;
        }

#if defined(TOTK_GAME_V143)
        rival_end();
#endif
        stalk_left = survey_enabled ? frames : 0; stalk_speed = speed; stalk_stop = stop; lonk_brain = 0; lonk_enter(LONK_STALK, 0);
        fprintf(stderr, "[survey] stalk: %u frames, %.2f m/s, stop at %.2f m, %u stalkers\n", stalk_left, speed, stop, stalker_count);
        if (stalk_left) atomic_store_explicit(&runtime_survey_pending, 1, memory_order_release);
        return 1;
    }
    /* "survey lonk <brain|stalk|block|behind|wander|gift|flee> <frames>", "survey lonk stop", "survey ground <player|physics|trail|terrain>" */
    char word[16] = {0};
    if (!kind && !strncmp(line, "survey lonk pillion ", 20)) {
        used = 0;
        if (sscanf(line + 20, "%15s %n", word, &used) != 1 || !used || line[20 + used] ||
            (strcmp(word, "on") && strcmp(word, "off"))) {
            lonk_say("[survey] usage: survey lonk pillion on|off\n");
            return 1;
        }
        lonk_pillion = !strcmp(word, "on");
        lonk_say("[survey] lonk: pillion %s\n", word);
        return 1;
    }
    if (!kind && (used = 0, sscanf(line, "survey ground %15s %n", word, &used)) == 1 && used && !line[used]) {
        int mode = -1;
        for (int g = 0; g < GROUND_MODES; g++) if (!strcmp(word, ground_names[g])) mode = g;
        if (mode < 0) { fprintf(stderr, "[survey] rejected: ground <player|physics|trail|terrain>\n"); return 1; }
        ground_mode = mode;
        lonk_say("[survey] lonk: ground=%s\n", ground_names[mode]);
        return 1;
    }
    /* "survey pouch": make spawned PouchPlayers draw; "survey height": log the terrain height under the player */
    if (!kind && !strncmp(line, "survey peek ", 12)) {
#ifndef LONK_DEBUG_PROBES
        if (sscanf(line + 12, "%15s", word) == 1 &&
            (!strcmp(word, "hunt") || !strcmp(word, "find") || !strcmp(word, "moving"))) {
            lonk_say("[survey] peek %s requires a build with -DLONK_DEBUG_PROBES\n", word);
            return 1;
        }
#endif
        snprintf(peek_request, sizeof peek_request, "%s", line + 12);
        peek_request[strcspn(peek_request, "\r\n")] = 0;
        atomic_store_explicit(&runtime_survey_pending, 1, memory_order_release);
        return 1;
    }
    char anim[64] = {0};
    if (!kind && (used = 0, sscanf(line, "survey drop %63[A-Za-z0-9_] %n", anim, &used)) == 1 && used && !line[used]) {
        snprintf(drop_request, sizeof drop_request, "%s", anim);
        atomic_store_explicit(&runtime_survey_pending, 1, memory_order_release);
        return 1;
    }
#if defined(TOTK_GAME_V143)
    int slot = -1, dye = 0;
    int dress = (used = 0, sscanf(line, "survey dress %n", &used)) == 0 && used && !line[used];
    if (!kind && (dress || ((((used = 0, sscanf(line, "survey equip %d %63[A-Za-z0-9_-] %n", &slot, anim, &used)) == 2 && used && !line[used]) ||
                             ((used = 0, sscanf(line, "survey equip %d %63[A-Za-z0-9_-] %d %n", &slot, anim, &dye, &used)) == 3 && used && !line[used])) &&
                            slot >= 0 && slot < 20 && dye >= -1 && dye < 64))) {
        rival_end();
        dress_dye = dye;
        dress_slot = dress ? -1 : slot; snprintf(dress_name, sizeof dress_name, "%s", dress || !strcmp(anim, "-") ? "" : anim); dress_left = 1;
        atomic_store_explicit(&runtime_survey_pending, 1, memory_order_release);
        return 1;
    }
#endif
#if defined(TOTK_GAME_V143)
    int charge_trial = (used = 0, sscanf(line, "survey lonk testcombo charge %n", &used)) == 0 && used && !line[used];
    int jump_trial = (used = 0, sscanf(line, "survey lonk testcombo jump %n", &used)) == 0 && used && !line[used];
    int blunt_trial = (used = 0, sscanf(line, "survey lonk testcombo blunt %n", &used)) == 0 && used && !line[used];
    if (!kind && (charge_trial || jump_trial || blunt_trial || ((used = 0, sscanf(line, "survey lonk testcombo %n", &used)) == 0 && used && !line[used]))) {
        if (stalk_left && stalker_count) {
            test_charge = charge_trial;
            test_jump_cut = jump_trial;
            test_blunt = blunt_trial;
            test_lock = test_combo = 240;
            test_guard_sword = 1;
            test_dodge = 0;
        }
        return 1;
    }
    /* Lonk only: 0 guard, -1/1 side hops, 2 flip, 3 forward hop, 4 sword guard. */
    int direction;
    if (!kind && (used = 0, sscanf(line, "survey lonk testlock %d %n", &direction, &used)) == 1 &&
        used && !line[used] && direction >= -1 && direction <= 4) {
        if (stalk_left && stalker_count) { test_lock = direction == 4 ? 180 : 480; test_guard_sword = direction == 4; test_dodge = test_guard_sword ? 0 : direction; }
        return 1;
    }
    if (!kind && (used = 0, sscanf(line, "survey lonk testimpact %n", &used)) == 0 && used && !line[used]) {
        if (stalk_left && stalker_count && lonk_kind == LONK_DUEL) test_impact = 360;
        return 1;
    }
    char test_pose[16];
    if (!kind && (used = 0, sscanf(line, "survey lonk test%15s %n", test_pose, &used)) == 1 && used && !line[used] &&
        (!strcmp(test_pose, "sneak") || !strcmp(test_pose, "step"))) {
        if (stalk_left && stalker_count) {
            test_sneak = 360;
            if (!strcmp(test_pose, "step")) test_step = 46;
        }
        return 1;
    }
    float test_height;
    if (!kind && (used = 0, sscanf(line, "survey lonk testland %f %n", &test_height, &used)) == 1 && used && !line[used]) {
        if (isfinite(test_height) && test_height >= 0.3f && test_height <= 5 && stalk_left && stalker_count) lonk_test_land = test_height;
        else fprintf(stderr, "[survey] rejected: lonk testland 0.3..5 m requires a live companion\n");
        return 1;
    }
    char emote[32];   /* "survey lonk emote <eat|meal|yuck|jump|sulk|look|lookup|surprise>": one now */
    if (!kind && (used = 0, sscanf(line, "survey lonk emote %31[a-z] %n", emote, &used)) == 1 && used && !line[used]) {
        static const struct { const char *name; int gait; } names[] = {{"eat", GAIT_EAT}, {"meal", GAIT_MEAL}, {"yuck", GAIT_YUCK},
            {"jump", GAIT_JUMP}, {"sulk", GAIT_SULK}, {"look", GAIT_LOOK}, {"lookup", GAIT_LOOKUP}, {"surprise", GAIT_SURPRISE}};
        int g = -1;
        for (unsigned k = 0; k < sizeof names / sizeof *names; k++) if (!strcmp(emote, names[k].name)) g = names[k].gait;
        if (g < 0) { fprintf(stderr, "[survey] lonk emote: unknown %s\n", emote); return 1; }
        if (!lonk_air) { lonk_emote_start(g); if (g == GAIT_JUMP) lonk_jump = LONK_JUMP; }
        return 1;
    }
    float draw_at;   /* "survey lonk drawat|putat <0..1>": when, in his draw / put away clip, the weapon gets to his hand / his back */
    char which[8];
    if (!kind && (used = 0, sscanf(line, "survey lonk %7[a-z] %f %n", which, &draw_at, &used)) == 2 && used && !line[used] && draw_at >= 0 && draw_at <= 1 &&
        (!strcmp(which, "drawat") || !strcmp(which, "putat"))) {
        *(which[0] == 'd' ? &lonk_draw_at : &lonk_put_at) = draw_at;
        lonk_say("[survey] lonk: %s %.2f of the clip\n", which, draw_at);
        return 1;
    }
    /* "survey lonk hit [gift|eat|silly]": as if you'd swung at him (any of the three, or that one) */
    char mad[16] = "";
    int hit = (used = 0, sscanf(line, "survey lonk hit %n", &used)) == 0 && used && !line[used];
    if (!kind && (hit || ((used = 0, sscanf(line, "survey lonk hit %15[a-z] %n", mad, &used)) == 1 && used && !line[used]))) {
        int m = -1;
        for (int k = 0; k < MAD_KINDS; k++) if (!strcmp(mad, mad_names[k])) m = k;
        if (!hit && m < 0) { fprintf(stderr, "[survey] lonk hit: unknown %s\n", mad); return 1; }
        rival_end();
        lonk_mad_force = m; lonk_enter(LONK_MAD, 600); lonk_emote_start(GAIT_SURPRISE);
        return 1;
    }
    char outfit[32];   /* "survey lonk outfit <set|random>": a whole armor set (the lowest-numbered one of each name) */
    if (!kind && (used = 0, sscanf(line, "survey lonk outfit %31[a-z] %n", outfit, &used)) == 1 && used && !line[used]) {
        static const struct { const char *name; int n; } sets[] = {{"hylian", 1}, {"wild", 5}, {"zora", 6}, {"desert", 8}, {"snowquill", 9},
            {"flamebreaker", 11}, {"stealth", 12}, {"climbing", 14}, {"radiant", 17}, {"soldier", 20}, {"rubber", 46}, {"barbarian", 48},
            {"royal", 179}, {"glide", 1006}, {"froggy", 1046}, {"miner", 1051}, {"ember", 1061}, {"charged", 1066}, {"frostbite", 1071},
            {"mystic", 1086}, {"zonaite", 1091}, {"awakening", 1096}, {"depths", 1141}, {"yiga", 1300}};
        int n = 0;
        unsigned count = sizeof sets / sizeof *sets, pick = lonk_plat_rand_u32(count);
        for (unsigned k = 0; k < count; k++) if (!strcmp(outfit, sets[k].name) || (!strcmp(outfit, "random") && k == pick)) { n = sets[k].n; snprintf(outfit, sizeof outfit, "%s", sets[k].name); }
        if (!n) { fprintf(stderr, "[survey] lonk outfit: unknown set\n"); return 1; }
        rival_end();
        lonk_outfit = n; lonk_twin = 1; dress_slot = -1; dress_left = 1;   /* (his clothes only: he keeps your weapons. Out of twins his
                                                                                 weapons hid and their fused parts floated on alone, seen) */
        lonk_say("[survey] lonk: puts on the %s set\n", outfit);
        atomic_store_explicit(&runtime_survey_pending, 1, memory_order_release);
        return 1;
    }
    int nostalk = (used = 0, sscanf(line, "survey lonk nostalk %n", &used)) == 0 && used && !line[used];
    if (!kind && (nostalk || ((used = 0, sscanf(line, "survey lonk stalkok %n", &used)) == 0 && used && !line[used]))) {
        lonk_no_stalk = nostalk;
        if (nostalk && lonk_kind == LONK_STALK && lonk_brain) lonk_phase_left = 0;
        lonk_say("[survey] lonk: stalk mode %s\n", nostalk ? "off" : "back on");
        return 1;
    }
    int nobuddy = (used = 0, sscanf(line, "survey lonk nobuddy %n", &used)) == 0 && used && !line[used];
    if (!kind && (nobuddy || ((used = 0, sscanf(line, "survey lonk buddyok %n", &used)) == 0 && used && !line[used]))) {
        lonk_no_buddy = nobuddy;
        if (nobuddy && lonk_kind == LONK_BUDDY && lonk_brain) lonk_phase_left = 0;   /* and out of it now: he rolls again */
        lonk_say("[survey] lonk: buddy mode %s\n", nobuddy ? "off (whistle still calls him)" : "back on");
        return 1;
    }
    if ((used = 0, sscanf(line, "survey lonk pose %15s %n", word, &used)) == 1 && used && !line[used]) {
        static const struct { const char *name; int gait, cling; } poses[] = {
            {"swim", GAIT_SWIM, 0}, {"tread", GAIT_TREAD, 0}, {"climb", GAIT_CLIMB, 0}, {"cling", GAIT_CLIMB, 1}, {"climbdown", GAIT_CLIMB, 2}, {"climbleft", GAIT_CLIMB, 3}, {"climbright", GAIT_CLIMB, 4}, {"glide", GAIT_GLIDE, 0}, {"swing", GAIT_SWING, 0}, {"fastswim", GAIT_SWIMDASH, 0},
            {"bowidle", GAIT_BOW_CARRY, 0}, {"bowwalk", GAIT_BOW_AIM, 0}, {"bowair", GAIT_BOW_AIR_AIM, 0}, {"off", -1, 0}};
        int found = 0;
        for (unsigned k = 0; k < sizeof poses / sizeof *poses; k++)
            if (!strcmp(word, poses[k].name)) { lonk_pose = poses[k].gait; lonk_cling = poses[k].cling; lonk_pose_left = 300; found = 1; }
        fprintf(stderr, found ? "[survey] lonk: pose %s\n" : "[survey] rejected: lonk pose <swim|fastswim|tread|climb|cling|climbdown|climbleft|climbright|glide|swing|bowidle|bowwalk|bowair|off> (%s)\n", word);
        return 1;
    }
    unsigned every;
    if ((used = 0, sscanf(line, "survey lonk bodylog %u %n", &every, &used)) == 1 && used && !line[used]) {
        body_every = every; lonk_say("[survey] lonk: body log %s%u\n", every ? "every frames: " : "off ", every); return 1;
    }
    if ((used = 0, sscanf(line, "survey lonk body %n", &used)) == 0 && used && !line[used]) {
        body_once = 4; return 1;   /* (4 frames on: what's drawn is known by then) */
    }
    if (!strncmp(line, "survey lonk mark", 16) && (!line[16] || isspace((unsigned char)line[16]))) {   /* "survey lonk mark [note]": the recorder's last 15 s to a file */
        const char *note = line + 16;
        while (isspace((unsigned char)*note)) note++;
        snprintf(mark_note, sizeof mark_note, "%s", note);
        for (size_t n = strlen(mark_note); n && isspace((unsigned char)mark_note[n - 1]); n--) mark_note[n - 1] = 0;
        mark_wanted = 1;
        atomic_store_explicit(&runtime_survey_pending, 1, memory_order_release);
        return 1;
    }
    char onoff[8];
    if ((used = 0, sscanf(line, "survey lonk feetstats %n", &used)) == 0 && used && !line[used]) { fs_print(); al_details(); return 1; }
    if ((used = 0, sscanf(line, "survey lonk footik %n", &used)) == 0 && used && !line[used]) {
        lonk_say("[survey] lonk: footik %s, lift L %+.3f R %+.3f drop %.3f, %u frames, %u matrices written (%u failed), %u legs too short\n",
                foot_ik_off ? "off" : "on", fik_dy[0], fik_dy[1], fik_drop, fik_frames, fik_writes, fik_fails, fik_short); return 1; }
    if ((used = 0, sscanf(line, "survey lonk footik trace %n", &used)) == 0 && used && !line[used]) { fik_trace_n = 0; fik_ntrace_n = 0; return 1; }
    if ((used = 0, sscanf(line, "survey lonk shake on %n", &used)) == 0 && used && !line[used]) { shake_on = 1; shake_frames = 0; lonk_say("[survey] lonk: shake on\n"); return 1; }
    if ((used = 0, sscanf(line, "survey lonk shake off %n", &used)) == 0 && used && !line[used]) { shake_on = 0; lonk_say("[survey] lonk: shake off\n"); return 1; }
    { float g; if ((used = 0, sscanf(line, "survey lonk grade %f %n", &g, &used)) == 1 && used && !line[used]) { lonk_grade_force = g; lonk_say("[survey] lonk: grade forced to %.0f\n", g); return 1; } }
    if ((used = 0, sscanf(line, "survey lonk grade off %n", &used)) == 0 && used && !line[used]) { lonk_grade_force = NAN; lonk_say("[survey] lonk: grade from the ground (now %.1f)\n", lonk_grade); return 1; }
    if ((used = 0, sscanf(line, "survey lonk footik on %n", &used)) == 0 && used && !line[used]) { foot_ik_off = 0; lonk_say("[survey] lonk: footik on\n"); return 1; }
    if ((used = 0, sscanf(line, "survey lonk footik off %n", &used)) == 0 && used && !line[used]) { foot_ik_off = 1; lonk_say("[survey] lonk: footik off\n"); return 1; }
    if ((used = 0, sscanf(line, "survey lonk feetstats reset %n", &used)) == 0 && used && !line[used]) {
        memset(fs_hist, 0, sizeof fs_hist); memset(fs_vert_sunk, 0, sizeof fs_vert_sunk); memset(fs_in_floor, 0, sizeof fs_in_floor); memset(fs_in_other, 0, sizeof fs_in_other); memset(al_in_part, 0, sizeof al_in_part); memset(al_slide_by, 0, sizeof al_slide_by);
        lonk_say("[survey] lonk: feetstats reset\n"); return 1;
    }
    if ((used = 0, sscanf(line, "survey lonk alarms %7[a-z] %n", onoff, &used)) == 1 && used && !line[used] && (!strcmp(onoff, "on") || !strcmp(onoff, "off"))) {
        alarms_off = !strcmp(onoff, "off"); lonk_say("[survey] lonk: alarms %s\n", alarms_off ? "off" : "on"); return 1;
    }
    if ((used = 0, sscanf(line, "survey lonk simrec %n", &used)) == 0 && used && !line[used]) {
        int off = obs_is_off();
        fprintf(stderr, "[obs] simrec %s (session %s)\n", obs_sim_on ? "on" : "off", off ? "off" : "on");
        return 1;
    }
    if ((used = 0, sscanf(line, "survey lonk simrec %7[a-z] %n", onoff, &used)) == 1 && used && !line[used] &&
        (!strcmp(onoff, "on") || !strcmp(onoff, "off"))) {
        obs_set_sim(!strcmp(onoff, "on"));
        fprintf(stderr, "[obs] simrec %s\n", onoff);
        return 1;
    }
    if ((used = 0, sscanf(line, "survey lonk obs %n", &used)) == 0 && used && !line[used]) {   /* the session recording's status */
        fprintf(stderr, "[obs] session %s: %s, %llu frames written, %.1f MB, %llu dropped, ring %u, %u scans (%u lost), writer %s\n", obs_is_off() ? "OFF" : obs_lite ? "lite" : "on", obs_path[0] ? obs_path : "(not yet)",
                (unsigned long long)atomic_load(&obs_frames_out), atomic_load(&obs_bytes) / 1048576.0, (unsigned long long)atomic_load(&obs_dropped),
                atomic_load(&obs_w) - atomic_load(&obs_r), obs_scans_done, obs_scans_lost, atomic_load(&obs_thread_on) ? "running" : "stopped");
        return 1;
    }
    if ((used = 0, sscanf(line, "survey lonk scan %7[a-z] %n", onoff, &used)) == 1 && used && !line[used] && (!strcmp(onoff, "you") || !strcmp(onoff, "him"))) {
        obs_scan_ask(!strcmp(onoff, "him"), 2); fprintf(stderr, "[obs] scan round %s asked\n", onoff); return 1;
    }
    if ((used = 0, sscanf(line, "survey lonk obs %7[a-z] %n", onoff, &used)) == 1 && used && !line[used] && (!strcmp(onoff, "on") || !strcmp(onoff, "off") || !strcmp(onoff, "lite"))) {
        if (!strcmp(onoff, "lite")) {
            obs_off = 0;
            obs_set_lite(1);
        } else {
            obs_off = !strcmp(onoff, "off");
            if (!obs_off) obs_set_lite(0);
        }
        if (obs_off) {
            pthread_mutex_lock(&obs_near_lock);
            obs_near_player = 0;
            pthread_mutex_unlock(&obs_near_lock);
        }
        fprintf(stderr, "[obs] session recording %s\n", obs_off ? "off" : obs_lite ? "lite" : "on"); return 1;
    }
    if ((used = 0, sscanf(line, "survey lonk rec %7[a-z] %n", onoff, &used)) == 1 && used && !line[used] && (!strcmp(onoff, "on") || !strcmp(onoff, "off"))) {
        rec_off = !strcmp(onoff, "off"); lonk_say("[survey] lonk: recorder %s\n", rec_off ? "off" : "on"); return 1;
    }
    float tc[2];
    if ((used = 0, sscanf(line, "survey lonk testclimb %f %f %n", &tc[0], &tc[1], &used)) == 2 && used && !line[used]) {
        climb_test_up = tc[0]; climb_test_side = tc[1];
        if (!lonk_climb_test || !lonk_climb) lonk_climb_test = 1;   /* (on a wall already: it just moves him there) */
        lonk_say("[survey] lonk: test climb to %.1f m up, %.1f m sideways\n", tc[0], tc[1]);
        return 1;
    }
    if ((used = 0, sscanf(line, "survey lonk testclimb off %n", &used)) == 0 && used && !line[used]) {
        lonk_climb_test = 0; lonk_say("[survey] lonk: test climb off\n"); return 1;
    }
    if ((used = 0, sscanf(line, "survey lonk testjump %n", &used)) == 0 && used && !line[used]) {
        lonk_fake_climbjump = 30; climb_test_up += 4; lonk_say("[survey] lonk: test climb jump\n"); return 1;   /* (and the test's height with it) */
    }
    if ((used = 0, sscanf(line, "survey lonk climbupright %n", &used)) == 0 && used && !line[used]) {
        lonk_climb_upright = !lonk_climb_upright;
        lonk_say("[survey] lonk: climbs with %s hips\n", lonk_climb_upright ? "the standing" : "his climb's own");
        return 1;
    }
    if ((used = 0, sscanf(line, "survey lonk climbflip %n", &used)) == 0 && used && !line[used]) {
        lonk_climb_flip = !lonk_climb_flip;
        lonk_say("[survey] lonk: climbing left and right %s\n", lonk_climb_flip ? "swapped" : "as they were");
        return 1;
    }
    float cg;
    if ((used = 0, sscanf(line, "survey lonk climbgap %f %n", &cg, &used)) == 1 && used && !line[used] && cg >= 0.2f && cg <= 1.5f) {
        lonk_climb_gap = cg;
        lonk_say("[survey] lonk: climbs %.2f m off the wall\n", lonk_climb_gap);
        return 1;
    }
    unsigned delay;
    if ((used = 0, sscanf(line, "survey lonk swimdelay %u %n", &delay, &used)) == 1 && used && !line[used] && delay < 10) {
        lonk_swim_delay = delay;
        lonk_say("[survey] lonk: swim height switches %u frames after the clip\n", delay);
        return 1;
    }
    float dh;
    if ((used = 0, sscanf(line, "survey lonk diveheight %f %n", &dh, &used)) == 1 && used && !line[used] && dh > 1) {
        lonk_dive_height = dh;
        lonk_say("[survey] lonk: dives from %.1f m over the water\n", dh);
        return 1;
    }
    int pop_n;
    if ((used = 0, sscanf(line, "survey lonk popframes %d %n", &pop_n, &used)) == 1 && used && !line[used] && pop_n >= -1 && pop_n < 10) {
        lonk_pop_frames = pop_n;
        lonk_say("[survey] lonk: clip cuts on and off a wall: %s\n", pop_n < 0 ? "not eased" : pop_n == 2 ? "eased, 2 frames on (default)" : "eased (a test delay)");
        return 1;
    }
    float push_v;
    if ((used = 0, sscanf(line, "survey lonk pushspeed %f %n", &push_v, &used)) == 1 && used && !line[used] && push_v > 0.5f) {
        lonk_push_speed = push_v;
        lonk_say("[survey] lonk: steps out of your way at up to %.1f m/s\n", push_v);
        return 1;
    }
    if ((used = 0, sscanf(line, "survey lonk outframes %u %n", &delay, &used)) == 1 && used && !line[used] && delay < 10) {
        lonk_out_frames = (int)delay;
        lonk_say("[survey] lonk: out of the water, he drops %u frames on\n", delay);
        return 1;
    }
    float sw[4];
    if ((used = 0, sscanf(line, "survey lonk swim %f %f %f %f %n", &sw[0], &sw[1], &sw[2], &sw[3], &used)) == 4 && used && !line[used] &&
        fabsf(sw[0]) < 3 && fabsf(sw[1]) < 3 && fabsf(sw[2]) <= 60 && sw[3] >= 0 && sw[3] < 1) {
        lonk_swim_lift = sw[0]; lonk_tread_lift = sw[1]; lonk_swim_pitch = sw[2]; lonk_swim_push = sw[3];
        lonk_say("[survey] lonk: swims %.2f m up, treads %.2f m up, %.0f degrees head up, push %.2f\n", sw[0], sw[1], sw[2], sw[3]);
        return 1;
    }
    if ((used = 0, sscanf(line, "survey lonk recopy %n", &used)) == 0 && used && !line[used]) {
        lonk_recopy = 1;
        lonk_say("[survey] lonk: re-copying your weapons at the next check\n");
        return 1;
    }
    int twin = (used = 0, sscanf(line, "survey lonk twin %n", &used)) == 0 && used && !line[used];
    if (!kind && (twin || ((used = 0, sscanf(line, "survey lonk naked %n", &used)) == 0 && used && !line[used]))) {
        rival_end();
        if (!twin) twin_reset();
        lonk_twin = twin; lonk_outfit = 0; dress_slot = -1; dress_left = 1;
        lonk_say("[survey] lonk: %s\n", twin ? "twins! he dresses like you" : "back in his underwear");
        atomic_store_explicit(&runtime_survey_pending, 1, memory_order_release);
        return 1;
    }
#endif
    int anim_slot = 0;
    if (!kind && (((used = 0, sscanf(line, "survey pouchanim %63[A-Za-z0-9_] %n", anim, &used)) == 1 && used && !line[used]) ||
                  ((used = 0, sscanf(line, "survey pouchanim %63[A-Za-z0-9_] %d %n", anim, &anim_slot, &used)) == 2 && used && !line[used] && anim_slot >= -1 && anim_slot < 8))) {
        snprintf(pouch_anim_name, sizeof pouch_anim_name, "%s", anim); pouch_anim_slot = anim_slot;
        atomic_store_explicit(&runtime_survey_pending, 1, memory_order_release);
        return 1;
    }
    int place = (used = 0, sscanf(line, "survey pouchplace %n", &used)) == 0 && used && !line[used];
    int info = (used = 0, sscanf(line, "survey animinfo %n", &used)) == 0 && used && !line[used];
    if (!kind && (place || info)) {
        if (place) pouch_place_request = 1; else anim_info_request = 1;
        atomic_store_explicit(&runtime_survey_pending, 1, memory_order_release);
        return 1;
    }
    int pouch = (used = 0, sscanf(line, "survey pouch %n", &used)) == 0 && used && !line[used];
    int height = !pouch && (used = 0, sscanf(line, "survey height %n", &used)) == 0 && used && !line[used];
    unsigned long long layers = 0;
    if ((used = 0, sscanf(line, "survey raylayers %llx %n", &layers, &used)) == 1 && used && !line[used]) {
        ray_layers = layers; fprintf(stderr, "[survey] ray layers %llx\n", layers); return 1;
    }
    if (!kind && (pouch || height)) {
        if (pouch) pouch_request = 1; else height_request = 1;
        atomic_store_explicit(&runtime_survey_pending, 1, memory_order_release);
        return 1;
    }
    float go[3] = {0, 0, 1.5f};
    if (!kind && (((used = 0, sscanf(line, "survey lonk goto %f %f %n", &go[0], &go[1], &used)) == 2 && used && !line[used]) ||
                  ((used = 0, sscanf(line, "survey lonk goto %f %f %f %n", &go[0], &go[1], &go[2], &used)) == 3 && used && !line[used]))) {
        if (!isfinite(go[0]) || !isfinite(go[1]) || fabsf(go[0]) > 50 || fabsf(go[1]) > 50 || !(go[2] > 0.1f && go[2] <= 12)) {
            fprintf(stderr, "[survey] rejected: lonk goto <right> <forward> [m/s] (metres up to 50, 0.1..12 m/s)\n"); return 1;
        }
        lonk_goto[0] = go[0]; lonk_goto[1] = go[1]; lonk_goto_speed = go[2]; lonk_goto_set = 1;

#if defined(TOTK_GAME_V143)
        rival_end();
#endif
        stalk_left = survey_enabled ? 36000 : 0; lonk_brain = 0; lonk_enter(LONK_WANDER, 36000);
        if (stalk_left) atomic_store_explicit(&runtime_survey_pending, 1, memory_order_release);
        return 1;
    }
    /* "survey lonk start": the whole Lonk in one line, his body (PouchPlayer, 4 m in front) and the brain for an hour */
    float bob[2];
    if (!kind && (used = 0, sscanf(line, "survey lonk bob %f %f %n", &bob[0], &bob[1], &used)) == 2 && used && !line[used] && isfinite(bob[0]) && isfinite(bob[1])) {
        lonk_bob[0] = fminf(fmaxf(bob[0], 0), 0.3f); lonk_bob[1] = bob[1] - floorf(bob[1]);
        lonk_say("[survey] lonk: his run bounces %.3f m, lowest at loop %.2f (and halfway round)\n", lonk_bob[0], lonk_bob[1]);
        return 1;
    }
    if (!kind && (used = 0, sscanf(line, "survey lonk sheathe %n", &used)) == 0 && used && !line[used]) {
        sheathe_request = 1; atomic_store_explicit(&runtime_survey_pending, 1, memory_order_release);
        return 1;
    }
#if defined(TOTK_GAME_V143)
    if (!kind && (used=0, sscanf(line,"survey lonk sfx %15s %n",word,&used))==1 && used && !line[used]) {
        if (!strcmp(word,"off")) sfx.mute=1;
        else if (!strcmp(word,"on")) sfx.mute=0;
        else if (strcmp(word,"status")) {
            fprintf(stderr,"[survey] rejected: lonk sfx on|off|status\n");
            return 1;
        }
        unsigned active=0;
        for (unsigned i=0;i<S_COUNT;i++) active+=!!sfx.slots[i].left;
        lonk_say("[survey] lonk: sfx %s active=%u starts=%u positions=%u stops=%u ended=%u id=%u calls=%u bank_mask=%u\n",
                 sfx.mute ? "off" : "on",active,sfx.starts,sfx.positions,sfx.stops,sfx.ended,
                 sfx_ext.active,sfx_ext.calls,sfx_ext.bank_mask);
        if (!strcmp(word,"status")) for (unsigned i=0;i<S_END-S_JUST;i++) {
            SoundStats *st=&sfx_ext.stats[i];
            lonk_say("[survey] sfx: id=%u req=%u starts=%u stops=%u busy=%u bank=%u\n",
                     sound_specs[i].id,st->req,st->starts,st->stops,st->busy,st->bank);
        }
        return 1;
    }
    if (!kind && (used=0,sscanf(line,"survey lonk vfx elemental %15s %n",word,&used))==1 &&
        used && !line[used] && (!strcmp(word,"on") || !strcmp(word,"off"))) {
        element.enabled=!strcmp(word,"on");
        return 1;
    }
    if (!strncmp(line,"survey lonk worldlife",21)) {
        char arg[16];
        int request=0;
        if (line[21]==' ' && sscanf(line+21," %15[a-z] %n",arg,&used)==1 && !line[21+used]) {
            for (int i=1;i<WL_IDLE;++i) if (!strcmp(arg,wl_names[i])) request=i;
            if (!strcmp(arg,"hot")) request=WL_COUNT;
            if (!strcmp(arg,"cancel")) request=-1;
        }
        if (request) wl.request=request;
        else lonk_say("[survey] worldlife: unknown request\n");
        return 1;
    }
    int toggle = (used=0, sscanf(line,"survey lonk nemesis %n",&used)) == 0 && used && !line[used];
    if (!kind && (toggle || ((used=0, sscanf(line,"survey lonk nemesis %15s %n",word,&used)) == 1 &&
                            used && !line[used] && (!strcmp(word,"on") || !strcmp(word,"off") || !strcmp(word,"status"))))) {
        if (toggle ? rv.nemesis : !strcmp(word,"off")) {
            if (rv.nemesis) rival_end();
        } else if ((toggle || strcmp(word,"status")) && !rv.phase && !rv.cooldown &&
                   stalk_left && stalker_count && !coop_active && !lonk_enemy_left && !dress_left) {
            rival_begin(RV_HIDE);
            atomic_store_explicit(&runtime_survey_pending,1,memory_order_release);
        }
        lonk_say("[survey] lonk: nemesis: %s phase=%s hp=%d/%d apples=%d cooldown=%.1f ff=%d\n",
                 rv.nemesis ? "on" : "off",rv_names[rv.phase],rv.health.hp,rv.health.max,
                 rv.health.apples,rv.cooldown,melee_friendly());
        return 1;
    }
    if (!kind && (used = 0, sscanf(line, "survey lonk vfx %n", &used)) == 0 && used && !line[used]) {
        lonk_say("[survey] lonk: vfx active=%u gait=%d clock=%.1f fired=%d\n",
                 vfx.active, vfx.gait, vfx.clock, vfx.fired);
        lonk_say("[survey] lonk: elemental=%s key=%s status=%s native=%d owned=%d\n",
                 element.enabled?"on":"off",element_key[element.kind],element_status,element.native,element.owned);
        return 1;
    }
    int bare_ff = (used = 0, sscanf(line, "survey lonk ff %n", &used)) == 0 && used && !line[used];
    if (!kind && (bare_ff ||
        ((used = 0, sscanf(line, "survey lonk ff %15s %n", word, &used)) == 1 && used && !line[used]))) {
        if (bare_ff || !strcmp(word, "status")) { /* report below */ }
        else if (!strcmp(word, "auto")) melee_ff = 0;
        else if (!strcmp(word, "on")) melee_ff = 1;
        else if (!strcmp(word, "off")) melee_ff = -1;
        else {
            fprintf(stderr, "[survey] rejected: lonk ff on|off|auto|status\n");
            return 1;
        }
        lonk_say("[survey] lonk: friendly fire %s (%s)\n", melee_friendly() ? "on" : "off",
                 melee_ff ? "manual" : "auto in duel");
        return 1;
    }
#endif
    if (!kind && (used = 0, sscanf(line, "survey lonk trace %n", &used)) == 0 && used && !line[used]) {
        lonk_trace = !lonk_trace;
        lonk_say("[survey] lonk: trace %s\n", lonk_trace ? "on" : "off");
        return 1;
    }
    /* "survey lonk start [mood]": with a mood he spawns already in it, brain off (no split second of random brain first) */
    int start_mood = LONK_KINDS;
    if (!kind && (used = 0, sscanf(line, "survey lonk start %15s %n", word, &used)) == 1 && used && !line[used]) {
        start_mood = strcmp(word, "brain") ? -1 : LONK_KINDS;
        for (int k = 0; k < LONK_KINDS; k++) if (!strcmp(word, lonk_names[k])) start_mood = k;
        if (start_mood < 0) { fprintf(stderr, "[survey] rejected: lonk start [brain|stalk|block|behind|wander|gift|flee|party|buddy|fight|duel]\n"); return 1; }
    } else if (!((used = 0, sscanf(line, "survey lonk start %n", &used)) == 0 && used && !line[used])) start_mood = -1;
    if (!kind && start_mood >= 0) {
        int busy = !survey_enabled || request.kind || hold_left || spawn_left, there = 0;
        for (unsigned i = 0; i < stalker_count; i++) if (is_lonk_name(stalkers[i].name)) there = 1;
#if defined(TOTK_GAME_V143)
        if (start_mood==LONK_DUEL && (rv.phase || rv.cooldown)) busy=1;
        if (!busy) {
            if (start_mood==LONK_DUEL) rival_begin(RV_ACTIVE);
            else rival_end();
        }
#endif
        if (!busy) {
            /* (his body only once: started again, a second one stood inside him, and came out of him in a jump, seen) */
            if (!there) {
                request.kind = 3; strcpy(request.tag, "lonk"); strcpy(request.name, LONK_ACTOR);
                request.off[0] = 4; request.off[1] = 0; request.off[2] = 0;
            }
            stalk_left = 216000000; stalk_stop = 1.5f;
            lonk_brain = start_mood == LONK_KINDS;
            if (lonk_brain) { stalk_speed = LONK_RUN; lonk_phase_left = 0; lonk_home = -1; }
            else { stalk_speed = 2.5f; lonk_enter(start_mood, stalk_left); lonk_home = start_mood; }
            atomic_store_explicit(&runtime_survey_pending, 1, memory_order_release);
        }
        lonk_say("[survey] lonk: %s%s\n", busy ? "start rejected (busy or survey off)" : there ? "already here, now: " : "starting: body + ",
                busy ? "" : start_mood == LONK_KINDS ? "brain" : lonk_names[start_mood]);
        return 1;
    }
    if (!kind && (used = 0, sscanf(line, "survey lonk stop %n", &used)) == 0 && used && !line[used]) {
#if defined(TOTK_GAME_V143)
        rival_end();
        rv.cooldown = 0;
#endif
        stalk_left = 0; lonk_brain = 0;
        lonk_say("[survey] lonk: stopped\n");
        return 1;
    }
    if (!kind && (used = 0, sscanf(line, "survey lonk fight %n", &used)) == 0 && used && !line[used]) line = "survey lonk fight 216000000";
    if (!kind && (used = 0, sscanf(line, "survey lonk duel %n", &used)) == 0 && used && !line[used]) line = "survey lonk duel 216000000";
    if (!kind && (used = 0, sscanf(line, "survey lonk %15s %u %n", word, &frames, &used)) == 2 && used && !line[used]) {
        int which = strcmp(word, "brain") ? -1 : LONK_KINDS;
        for (int k = 0; k < LONK_KINDS; k++) if (!strcmp(word, lonk_names[k])) which = k;
        if (which < 0 || frames > 216000000) { fprintf(stderr, "[survey] rejected: lonk <brain|stalk|block|behind|wander|gift|flee|party|buddy|fight|duel> <1..216000000 frames>\n"); return 1; }
#if defined(TOTK_GAME_V143)
        if (which==LONK_DUEL) {
            if (rv.phase || rv.cooldown || !frames || !survey_enabled) {
                lonk_say("[survey] lonk: rival: unavailable %s cooldown=%.1f\n",rv_names[rv.phase],rv.cooldown);
                return 1;
            }
            rival_begin(RV_ACTIVE);
        } else rival_end();
#endif
        stalk_left = survey_enabled ? frames : 0; stalk_speed = 2.5f; stalk_stop = 1.5f;
        lonk_brain = which == LONK_KINDS;
        if (lonk_brain) lonk_phase_left = 0; else lonk_enter(which, frames);
        lonk_home = lonk_brain ? -1 : which;
        lonk_say("[survey] lonk: %s for %u frames, %u body pieces, ground=%s\n", word, stalk_left, stalker_count, ground_names[ground_mode]);
        if (stalk_left) atomic_store_explicit(&runtime_survey_pending, 1, memory_order_release);
        return 1;
    }
#endif
    if (!kind) { fprintf(stderr, "[survey] rejected: expected pos <tag>, move <tag> X Y Z <1..600 frames> or spawn <tag> <ActorName>\n"); return 1; }
    if (kind==3 && strcmp(tag,"prop") && !strcmp(name,"PouchPlayer")) {
        fprintf(stderr,"[survey] rejected: reserved inventory actor\n");
        return 1;
    }
    for (const char *p = tag; *p; ++p) if (!isalnum((unsigned char)*p) && *p != '_' && *p != '-') {
        fprintf(stderr, "[survey] rejected: invalid tag\n"); return 1;
    }
    if (!survey_enabled) report(tag, "disabled", 0, 0);
#ifdef SURVEY_ACTOR_SPAWN
    else if (request.kind || hold_left || spawn_left) report(tag, "busy", 0, 0);
#else
    else if (request.kind || hold_left) report(tag, "busy", 0, 0);
#endif
    else {
        request.kind = kind; strcpy(request.tag, tag); memcpy(request.xyz, xyz, sizeof xyz); memcpy(request.off, off, sizeof off); request.hold = hold; strcpy(request.name, name);
        atomic_store_explicit(&runtime_survey_pending, 1, memory_order_release);
    }
    return 1;
}

int runtime_survey_command(const char *line) {
    if (strncmp(line, "survey ", 7)) return 0;
    pthread_mutex_lock(&survey_lock);
    int handled = survey_command_locked(line);
    pthread_mutex_unlock(&survey_lock);
    return handled;
}

#endif
#if defined(SURVEY_SPAWN) && defined(TOTK_GAME_V143)
/* A model-free sender with native LockOn and AttackTarget clients. The
   regular PreActor path activates it in the world. Validate both directions
   and the instance id since the game recycles both addresses. */
static KEEP struct { uintptr_t pre, actor; uint32_t id; } duel_link;
static KEEP uintptr_t duel_watch;
static KEEP uint64_t duel_requested;
static KEEP uintptr_t duel_info, duel_original;

/* The sender normally belongs to a giant. Its only tags are Camera and
   Camera_LockOn_GiantSize. Give this PreActor a private untagged descriptor.
   Keep one immutable copy alive across plugin reloads and deferred deletion. */
#ifndef LONK_PLATFORM_H
/* Standalone host snippets omit the unity platform prelude. */
static inline int lonk_plat_atomic_store_ptr(uintptr_t slot, uintptr_t value) {
    __atomic_store_n((uintptr_t *)slot, value, __ATOMIC_RELEASE);
    return 1;
}
#endif
static void duel_framing(uintptr_t pre, int enable) {
    uintptr_t slot = pre + 0x18, info = read_ptr(slot);
    if (!info) return;
    if (enable && info == duel_info) return;
    if (!enable) {
        if (info == duel_info && duel_original)
            lonk_plat_atomic_store_ptr(slot, duel_original);
        return;
    }
    if (!duel_info) {
        uint32_t row[0xd8 / 4];
        if (!read_mem(info, row, sizeof row) || row[0xd0 / 4] != 2882 ||
            memcmp((char *)row + 0x14, "Enemy_Drake_Attention", sizeof "Enemy_Drake_Attention")) return;
        row[0xd0 / 4] = UINT32_MAX;
#ifdef LONK_TARGET_GUEST
        /* Native code can retain the published copy across a body reset.
           Forget the handles on reset and fully replace the bytes on reuse. */
        static _Alignas(16) uint32_t descriptor[0xd8 / 4];
        void *copy = descriptor;
#else
        void *copy = malloc(sizeof row);
#endif
        if (!copy) return;
        memcpy(copy, row, sizeof row);
        duel_original = info;
        duel_info = (uintptr_t)copy;
    }
    if (info == duel_original) lonk_plat_atomic_store_ptr(slot, duel_info);
}

/* ExecutePlayerCameraLockOn reads its boom limits from a 0xa8-byte
   PlayerCameraParamLockOn. Use a private copy only for our target. */
static KEEP uintptr_t duel_node, duel_param, duel_zoom;
/* Append retained match storage after the existing camera symbols. */
static KEEP struct rival_session rival_v1;
KEEP_REG(duel_link); KEEP_REG(duel_watch); KEEP_REG(duel_requested);
KEEP_REG(duel_info); KEEP_REG(duel_original); KEEP_REG(duel_node);
KEEP_REG(duel_param); KEEP_REG(duel_zoom); KEEP_REG(rival_v1);
static struct rival_session *rival_state(void) { return &rival_v1; }
static uintptr_t duel_proxy(void) { return duel_link.actor; }
static int duel_locked(void) {
    uintptr_t node=duel_node, target=duel_proxy();
    if (!target || !node || read_ptr(node)!=survey_main+0x3793170 || !coop_id(target,duel_link.id)) return 0;
    uintptr_t camera=read_ptr(node+0x20);
    return camera && eu_link_actor(camera+0x4c0,0)==target;
}
static void duel_camera(uintptr_t player, uintptr_t target, uint64_t frame) {
    if (!duel_node && !target) return;
    if (target && !obs_cam_actor && player && !(frame % 120)) obs_cam_find(player);
    const uintptr_t vt = survey_main + 0x3793170, param_vt = survey_main + 0x3623148;
    if (duel_node && read_ptr(duel_node) != vt) duel_node = 0;
    if (!duel_node && target && obs_cam_actor) {
        char name[64];
        uintptr_t heap = read_ptr(obs_cam_actor + 8);
        uint32_t size;
        if (!actor_name_at(obs_cam_actor, name) || strcmp(name,"PlayerCamera") ||
            !heap || !read_mem(heap + 0x30, &size, 4) || size < 0x8d18 || size > 0x40000) return;
        uintptr_t node = heap + 0x8bf0, param = read_ptr(node + 0x28);
        if (read_ptr(node) != vt || !param || read_ptr(param) != param_vt) return;
        uint32_t copy[0xa8/4];
        if (!read_mem(param, copy, sizeof copy) || copy[0x84/4] != 0x40e9999a || copy[0x88/4] != 0x40a9999a) return;
        float limits[] = {7.3f * 1.10f, 5.3f * 1.10f};
        memcpy(copy + 0x84/4, limits, sizeof limits);
#ifdef LONK_TARGET_GUEST
        /* Like descriptor, this may still be installed in a native slot. */
        static _Alignas(16) uint32_t zoom[0xa8 / 4];
        duel_zoom = (uintptr_t)zoom;
#else
        if (!duel_zoom) duel_zoom = (uintptr_t)malloc(sizeof copy);
#endif
        if (!duel_zoom) return;
        memcpy((void *)duel_zoom, copy, sizeof copy);
        duel_node = node;
        duel_param = param;
    }
    if (!duel_node) return;
    uintptr_t slot = duel_node + 0x28, param = read_ptr(slot), camera = read_ptr(duel_node + 0x20);
    if (param != duel_param && param != duel_zoom) { duel_node = 0; return; }
    bool ours = target && camera && eu_link_actor(camera + 0x4c0, 0) == target;
    /* +0x78 is the native yaw limit either side of the target line.
       Ease it in from 180 degrees when locking from the far side. */
    if (ours) {
        float limit = 180.f;
        if (param == duel_zoom) memcpy(&limit, (void *)(duel_zoom + 0x78), sizeof limit);
        limit = fmaxf(60.f, limit - ease(0.15f) * 80.f);
        memcpy((void *)(duel_zoom + 0x78), &limit, sizeof limit);
    }
    uintptr_t want = ours ? duel_zoom : duel_param;
    if (param != want && !lonk_plat_atomic_store_ptr(slot, want)) return;
    if (!target) duel_node = 0;
}

static void duel_target(uintptr_t player, uint64_t frame) {
    uintptr_t him = 0;
    if (!rival_quiet() && player && stalk_left && lonk_kind == LONK_DUEL && lonk_anchored && survey_force && melee_life(player) > 0)
        for (unsigned i = 0; i < stalker_count; i++)
            if (is_lonk_name(stalkers[i].name)) him = stalkers[i].actor;
    float pos[3];
    int active = him && him != player && read_mem(him + ACTOR_POS, pos, sizeof pos) && valid_xyz(pos);
    if (!active && !duel_watch && !duel_link.actor) return;
    static const uint32_t w_delete[] = {0xa9bb7bfd, 0xf9000bf9, 0xa9025ff8, 0xa90357f6, 0xa9044ff4, 0x910003fd, 0xb9402408};
    void (*remove_actor)(uintptr_t, int) = game_fn(0x63baa8, w_delete, 7);
    if (!remove_actor) return;
    if (active) pos[1] += 1.15f;   /* upper torso, including jumps */
    const char *name = "Enemy_Drake_Attention";
    if (!duel_watch && !duel_link.actor) {
        void *mgr = (void *)read_ptr(survey_main + SPAWN_MGR), *pre = NULL;
        if (!mgr || !survey_spawn_create || (duel_requested && frame - duel_requested < 120)) return;
        struct spawn_create_arg arg = {0};
        memcpy(arg.position, pos, sizeof pos);
        arg.rotation[0] = arg.rotation[4] = arg.rotation[8] = 1;
        arg.scale[0] = arg.scale[1] = arg.scale[2] = 1;
        arg.name = "";
        arg.transform_flags = 7;
        duel_requested = frame;
        if (survey_spawn_create(mgr, &name, &arg, NULL, 1, NULL, NULL, NULL, 0, NULL, &pre))
            duel_watch = (uintptr_t)pre;
        return;
    }
    char actual[64];
    if (duel_watch) {
        uintptr_t ready = read_ptr(duel_watch + 0x20);
        if (!ready || read_ptr(ready + 0x370) != duel_watch || !actor_name_at(ready, actual) ||
            strcmp(actual, name) || !read_mem(ready + 0x10, &duel_link.id, 4)) {
            if (frame - duel_requested > SPAWN_WATCH_FRAMES) duel_watch = 0;
            return;
        }
        duel_link.actor = ready;
        duel_link.pre = duel_watch;
        duel_watch = 0;
    }
    uintptr_t target = duel_link.actor, pre = read_ptr(target + 0x370);
    uint32_t id, state;
    if (pre && duel_link.pre == pre && read_ptr(pre + 0x20) == target &&
        read_mem(target + 0x10, &id, 4) && id == duel_link.id && actor_name_at(target, actual) &&
        !strcmp(actual, name) && read_mem(target + 0x24, &state, 4) && state < 7) {
        if (active) {
            if (state != 4) return;
            duel_framing(pre, 1);
            float matrix[12] = {1,0,0,pos[0], 0,1,0,pos[1], 0,0,1,pos[2]};
            survey_force((void *)target, matrix, 1);
            return;
        }
        duel_framing(pre, 0);
        remove_actor(target, 2);
        duel_requested = 0;
    }
    duel_link.actor = 0;
}
#endif

#ifndef LONK_TARGET_GUEST
void runtime_survey_cancel_user(void) {
    if (!atomic_load_explicit(&runtime_survey_pending, memory_order_relaxed)) return;
    pthread_mutex_lock(&survey_lock);
    request.kind = 0; hold_left = 0; atomic_store(&runtime_survey_pending, 0);
#ifdef SURVEY_ACTOR_SPAWN
    /* A spawn in flight keeps being watched during user input. */
    if (spawn_left) atomic_store(&runtime_survey_pending, 1);
#endif
#ifdef SURVEY_SPAWN
    if (duel_watch || duel_link.actor) atomic_store(&runtime_survey_pending, 1);
    if (stalk_left || pouch_idle_left || drop_request[0] || dress_left || dress_watch || lonk_respawn_left || stalker_count) atomic_store(&runtime_survey_pending, 1);
#endif
    fprintf(stderr, "[survey] cancelled: user input\n");
    pthread_mutex_unlock(&survey_lock);
}
#endif
#if defined(SURVEY_SPAWN) && defined(TOTK_GAME_V143)
/* The UI can run a different clock while the world is stopped. Never use
   the companion's advancing clip as permission to write during a menu. */
struct world_gate {
    uintptr_t player, scene;
    float clock;
    unsigned advances;
};
static int world_ready(struct world_gate *g, uintptr_t player, uintptr_t scene, float clock, int owned) {
    int valid = player && scene && isfinite(clock) && clock >= 0;
    if (!valid || !owned || player != g->player || scene != g->scene || clock == g->clock)
        g->advances = 0;
    else if (g->advances < 2) ++g->advances;   /* wrap or clip change also counts */
    g->player = valid ? player : 0;
    g->scene = scene;
    g->clock = clock;
    return g->advances == 2;
}
#ifndef LONK_TARGET_GUEST
static float spawn_resolve_y(float player_y, float floor_y, int have_floor, float up_offset) {
    float fallback = player_y + up_offset;
    if (!have_floor || !isfinite(player_y) || !isfinite(floor_y) || !isfinite(up_offset) ||
        fabsf(floor_y - player_y) > 18.0f) return fallback;
    if (up_offset > 2.0f) return fmaxf(player_y, floor_y) + up_offset;
    return floor_y + fmaxf(up_offset, 0.25f);
}
static int spawn_prop_at(uintptr_t player, const float off[3], float out[3]) {
    float pos[3], rot[9], floor_y = 0.0f;
    if (!player || !read_mem(player + ACTOR_POS, pos, sizeof pos) || !valid_xyz(pos) ||
        !read_mem(player + ACTOR_ROT, rot, sizeof rot)) return 0;
    spawn_offset_xz(pos, rot, off, &out[0], &out[2]);
    int have_floor = ray_height(out[0], out[2], pos[1] + 10.0f, pos[1] - 20.0f, &floor_y);
    if (!have_floor) have_floor = terrain_height(out[0], out[2], pos[1] + 2.0f, &floor_y);
    out[1] = spawn_resolve_y(pos[1], floor_y, have_floor, off[2]);
    return valid_xyz(out);
}
#endif
static struct world_gate companion_gate;
static int companion_permission(uintptr_t player) {
    static const uint32_t signature[] = {0xf9411408, 0xb4000168, 0xf9400500, 0xb4000100, 0xf9400008};
    uintptr_t (*model)(uintptr_t) = game_fn(0xba8854, signature, 5);
    uintptr_t pm = player && model ? model(player) : 0, world = pm ? read_ptr(pm + 0x60) : 0;
    uintptr_t as = player ? anim_state(player) : 0, table = as ? read_ptr(as + 0x20) : 0;
    uintptr_t slot = table ? read_ptr(table) : 0;
    float clock = -1;
    if (!slot || !read_mem(slot + 0x1ec, &clock, sizeof clock)) clock = -1;
    int owned = 1, seen = 0;
    for (unsigned i = 0; i < stalker_count; ++i) {
        if (!is_lonk_name(stalkers[i].name)) continue;
        uintptr_t body = stalkers[i].actor;
        if (seen++ || !model || body == player || !stalker_live(i)) { owned = 0; break; }
        uintptr_t bm = model(body), bas = anim_state(body);
        if (!bm || bm == pm || read_ptr(bm + 0x60) != world || !as || !bas || bas == as ||
            !read_ptr(bas + 0x40) || read_ptr(bas + 0x40) == read_ptr(as + 0x40)) owned = 0;
    }
    /* An absent body may finish spawning or respawn once the world runs.
       No companion step is permitted until it has a validated identity. */
    int ready = world_ready(&companion_gate, player, world, clock, owned);
    if (ready == lonk_paused) {
        lonk_say("[survey] lonk: world %s (owned=%d, clock=%.2f)\n", ready ? "resumed" : "held", owned, clock);
        if (ready) resume_world = 1;
    }
    lonk_paused = !ready;
    return ready;
}
#endif
#ifndef LONK_TARGET_GUEST
void runtime_survey_tick(uint64_t frame) {
    if (in_tick || !atomic_load_explicit(&runtime_survey_pending, memory_order_acquire)) return;
    in_tick = 1;
    uint64_t t0 = lonk_plat_time_ns();
    pthread_mutex_lock(&survey_lock);
    uintptr_t actor = player_actor();
    int pending;
#ifdef SURVEY_SPAWN
    if (stalker_count) PART(1, stalkers_check());
    int running=companion_permission(actor), resumed=resume_world;
    /* A pending creation can acquire its model on a stopped world clock.
       Only discover and mask it here. No equip or gameplay until resume. */
    if (!running && spawn_left && spawn_body && is_lonk_name(spawn_name) && spawn_find_actor(&(unsigned){0}))
        spawn_watch(frame);
    gear_frame=frame;
    if (!nock.arrow && (arrow_fuse.watcher || arrow_fuse.arrow)) arrow_cancel(frame,0);
    if (dress_gate(actor,frame,running) || !running) {
        mirror_armed=false;
        arrow_cancel(frame,0);
        vfx_update(0,frame);
        sound_update(0,frame);
        goto done;
    }
#endif
#ifdef SURVEY_ACTOR_SPAWN
    if (spawn_left) {
#ifdef SURVEY_SPAWN
        unsigned before = stalker_count;
#endif
        spawn_watch(frame);
#ifdef SURVEY_SPAWN
        if (before != stalker_count) {
            dress_gate(actor,frame,0);
            goto done;
        }
#endif
    }
    if (request.kind == 3 && actor && !spawn_left) {   /* tag "prop": a thing on its own, not a piece of him */
#ifdef SURVEY_SPAWN
        spawn_body = strcmp(request.tag, "prop") != 0;
        float at[3];
        if (!spawn_body && survey_main && survey_spawn_create && read_ptr(survey_main + SPAWN_MGR) &&
            spawn_prop_at(actor, request.off, at))
            spawn_where = at;
#endif
        spawn_request(request.tag, request.name, request.off, frame, actor);
        spawn_where = NULL;
        request.kind = 0;
    }
#endif
#ifdef SURVEY_SPAWN
#if defined(TOTK_GAME_V143)
    if (!rv.phase && stalk_left && !lonk_brain && lonk_kind==LONK_DUEL) rival_begin(RV_ACTIVE);
    rival_validate(actor);
    if (!actor || !stalk_left || !companion_present()) {
        rv.strike = 0;
        whistle_left = whistle_debounce = 0;
        twin_reset();
    } else if (rv.strike && melee_life(actor) <= 0) rv.strike = 0;
#endif
    if (stalk_left && actor && stalker_count) { PART(0, lonk_step(frame, actor)); if (!--stalk_left) lonk_say("[survey] lonk: done\n"); }
    /* never gone for long: once the player stands somewhere real again (not the loading screen's origin), he respawns */
    if (lonk_respawn_left && companion_present()) lonk_respawn_left = 0;
    if (lonk_respawn_left && actor && !spawn_left && !request.kind) {
        float pp[3];
        int real = read_mem(actor + ACTOR_POS, pp, sizeof pp) && valid_xyz(pp) && (fabsf(pp[0]) > 1 || fabsf(pp[2]) > 1);
#if defined(TOTK_GAME_V143)
        /* Body loss cannot turn a parked trip into a spawn over a void. */
        if (real) {
            char commands[400];
            anim_cmds(actor,commands,sizeof commands);
            struct travel_input t=travel_read(commands);
            if (t.ride) {
                trip_v1.kind=t.ride;
                read_mem(actor+0x10,&trip_v1.owner,sizeof trip_v1.owner);
            }
            if (trip_v1.kind) {
                float h;
                real=t.foot && !t.ride && ride_ground(pp,0,1,.35f,&h);
                if (real && lonk_respawn_left==1) { trip_v1.kind=0; ride=(struct ride_state){0}; }
            }
        }
#endif
        if (!real) lonk_respawn_left = 120;
        else if (!--lonk_respawn_left) {
            float off[3] = {4, 0, 0};
            lonk_say("[survey] lonk: he's back\n");
            spawn_body = 1; lonk_anchored = 0;
            spawn_request("lonk", LONK_ACTOR, off, frame, actor);
        }
    }
#if defined(TOTK_GAME_V143)
    if (pouch_request && actor) { pouch_request = 0; pouch_show(actor); }
    if (peek_request[0] && actor) { peek_run(actor); peek_request[0] = 0; }
    if (pouch_anim_name[0] && actor) { pouch_anim(pouch_anim_name, pouch_anim_slot); pouch_anim_name[0] = 0; }
    if (pouch_place_request && actor) { pouch_place_request = 0; pouch_place(actor); }
    if (drop_request[0] && actor) { drop_run(); drop_request[0] = 0; }
    if (pouch_idle_left && actor && !--pouch_idle_left && !pouch_anim("PauseMenuWait", 1) && --pouch_idle_tries) pouch_idle_left = 30;   /* slot 1, his body: slot 0 (it was) is his face, and it took his face's place */
    if (lonk_watch_cmds && actor) {
        static char last[256];
        char now[256];
        anim_cmds(actor, now, sizeof now);
        if (strcmp(now, last)) { fprintf(stderr, "[survey] player cmds f=%llu %s\n", (unsigned long long)frame, now); snprintf(last, sizeof last, "%s", now); }
    }
    if (dress_left && actor && !--dress_left) dress_run(actor);
    if (sheathe_request && actor) { sheathe_request = 0; lonk_sheathe(); }
    if (surf.pose && (!stalk_left || !stalker_count || !actor || !lonk_twin)) surf=(struct surf_state){.restore=1};
    if (!stalk_left && rv.phase) rival_end();
    PART(4, {
        melee_update(actor, frame);
        vfx_update(actor, frame);
        duel_target(actor, frame);
        duel_camera(actor, !rival_quiet() && lonk_kind==LONK_DUEL ? duel_link.actor : 0, frame);
        if (actor && stalk_left && stalker_count && !lonk_paused) {
            arrow_update(actor,frame);
            if (nock.frame!=frame && (nock.arrow || arrow_fuse.watcher)) arrow_cancel(frame,1);
        } else {
            mirror_armed=false;
            arrow_cancel(frame,0);
            if (rival_quiet() || !melee_friendly()) rival_arrow(actor,frame,0);
        }
        sound_update(actor,frame);
    });
    if (!lonk_paused && actor) rv.cleanup=0;
    int recording = !rec_off && stalker_count;
    if (actor && (body_once || body_every || edge.fading || surf.pose || surf.restore || surf.recover>0 || lonk_climb || sneak_release > 0 || duel_bow || lonk_bow || recording)) {   /* (tracked every frame, to know what's drawn; a line now and then; his fit on a wall; the recorder) */
        uintptr_t gm = (uintptr_t)game_fn(V143_SIG_MODEL);
        if (gm) PART(5, {
            body_track(actor, gm, frame);
            if (stalker_count) {
                uintptr_t him_ = 0;
                for (unsigned i = 0; i < stalker_count; i++)
                    if (is_lonk_name(stalkers[i].name)) him_ = stalkers[i].actor;
                foot_ik(him_, frame, lonk_pose >= 0);
                board_place(actor,him_,frame);
                if (shake_on) shake_step(actor, him_, frame, gait_names[lonk_gait < 0 ? 0 : lonk_gait]);
            }
            if (body_once ? !--body_once : body_every && frame % body_every == 0) body_report(actor, frame);
        });
        if (gm && recording) PART(6, rec_take(actor, frame));
    }
    if (mark_wanted) { mark_wanted = 0; mark_start("you asked", mark_note); }
    if (mark_due_ns && lonk_plat_time_ns() >= mark_due_ns) { mark_due_ns = 0; mark_alarm_ns = t0; mark_alarm_files++; mark_start(mark_why, ""); }
    mark_continue();
    if (lonk_twin && stalker_count && actor) twin_watch(actor,resumed);
    if (lonk_twin && stalker_count && actor && !lonk_paused) PART(2, twin_draw(actor));
    if (dress_watch && actor && (--dress_watch % 30) == 0) dress_log(dress_watch ? "waiting" : "done watching");
    if (stalker_count && actor) PART(3, dress_keep(actor));
    if (anim_info_request && actor) {
        anim_info_request = 0;
        anim_log("player", actor);
        for (unsigned i = 0; i < stalker_count; i++) anim_log(stalkers[i].name, stalkers[i].actor);
    }
    if (height_request && actor) {
        float p[3], h = NAN;
        height_request = 0;
        int ok = read_mem(actor + ACTOR_POS, p, sizeof p) && terrain_height(p[0], p[2], p[1] + 2, &h);
        float r = NAN;
        int hit = ok && ray_height(p[0] + 1.5f, p[2], p[1] + 3, p[1] - 57, &r);
        fprintf(stderr, "[survey] height: ok=%d terrain=%.2f ray=%d %.2f (1.5 m east) player=%.2f layers=%llx\n", ok, h, hit, r, p[1], (unsigned long long)ray_layers);
        if (ray_last) for (int k = 0x20; k < 0x128; k += 0x20) {
            const uint32_t *w = (const uint32_t *)(ray_last + k);
            fprintf(stderr, "[survey] height: q+%#x %08x %08x %08x %08x %08x %08x %08x %08x\n", k, w[0], w[1], w[2], w[3], w[4], w[5], w[6], w[7]);
        }
    }
#endif
#endif
    if (!actor) {
#ifdef SURVEY_ACTOR_SPAWN
        if (!request.kind && !hold_left) goto done;   /* stalking or watching a spawn: wait for the player to come back */
#endif
        report(request.kind ? request.tag : hold_tag, "no_player", frame, 0);
        request.kind = 0; hold_left = 0;
    } else if (request.kind == 1) {
        report(request.tag, "position", frame, actor); request.kind = 0;
    } else {
        if (request.kind == 2) {
            memcpy(hold_xyz, request.xyz, sizeof hold_xyz); strcpy(hold_tag, request.tag);
            hold_left = request.hold; request.kind = 0;
            report(hold_tag, "move_begin", frame, actor);
        }
        if (hold_left) {
            float rot[9] = {0}, matrix[12];
            int ok = read_mem(actor + ACTOR_ROT, rot, sizeof rot);
            for (unsigned i = 0; i < 9; i++) if (!isfinite(rot[i]) || fabsf(rot[i]) > 2) ok = 0;
            if (ok) {
                for (unsigned row = 0; row < 3; row++) {
                    for (unsigned col = 0; col < 3; col++) matrix[row * 4 + col] = rot[row * 3 + col];
                    matrix[row * 4 + 3] = hold_xyz[row];
                }
                survey_force((void *)actor, matrix, 0);
                if (!--hold_left) report(hold_tag, "move_done", frame, actor);
            } else { report(hold_tag, "invalid_rotation", frame, actor); hold_left = 0; }
        }
    }
#ifdef SURVEY_ACTOR_SPAWN
done:
#endif
    pending = request.kind || hold_left;
#ifdef SURVEY_ACTOR_SPAWN
    pending = pending || spawn_left;
#endif
#ifdef SURVEY_SPAWN
    pending = pending || stalk_left || pouch_request || height_request || peek_request[0] ||
              pouch_anim_name[0] || pouch_place_request || anim_info_request || drop_request[0] || pouch_idle_left ||
              duel_watch || duel_link.actor || dress_left || dress_watch || lonk_respawn_left || stalker_count;
#endif
    atomic_store_explicit(&runtime_survey_pending, pending, memory_order_release);
    pthread_mutex_unlock(&survey_lock);
    uint64_t took = lonk_plat_time_ns() - t0;   /* his cost per frame, for the stats line */
    tick_ns_sum += took; tick_n++;
    if (took > tick_ns_max) tick_ns_max = took;
    in_tick = 0;
}
#ifndef LONK_PLUGIN
/* Hot reload: TOTK_LONK_PLUGIN names a dylib built from world_survey.c with -DLONK_PLUGIN (lonk's tools/plugin.sh). It's loaded
   at start, and again when the file changes (checked every 30 game frames while the survey runs, and before each command)
   or on "survey reload". Each load is a fresh copy of the file (dyld hands back the image it already has for a path); the
   new copy's init runs, then the frame-end thread transfers state and publishes the new dispatch table.
   Old images stay mapped while their background writers drain. */
#include <copyfile.h>
#include <dlfcn.h>
#include <mach-o/getsect.h>
#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#include <sys/stat.h>
#undef runtime_survey_init
#undef runtime_survey_command
#undef runtime_survey_tick
#undef runtime_survey_cancel_user
struct survey_impl { void (*init)(Module *); int (*command)(const char *); void (*tick)(uint64_t); void (*cancel_user)(void); };
static const struct survey_impl survey_local = {survey_local_init, survey_local_command, survey_local_tick, survey_local_cancel_user};
static const struct survey_impl *_Atomic survey_live = &survey_local;
/* Dispatch takes the host lock before the image's survey_lock, then leaf
   locks (said_lock, obs_near_lock). plugin_lock is released before dispatch. */
static pthread_rwlock_t survey_swap_lock = PTHREAD_RWLOCK_INITIALIZER;
static Module *survey_module;
static char *plugin_path;
static struct timespec plugin_seen;
static unsigned plugin_loads;
static _Atomic int plugin_reload;
static pthread_mutex_t plugin_lock = PTHREAD_MUTEX_INITIALIZER;
#if __has_feature(address_sanitizer)
#include <sanitizer/asan_interface.h>
#endif
/* The legacy symbol table only gives start addresses. Its inferred sizes
   include any padding up to the next symbol or the end of the section. */
struct keep_var { const char *name; uint8_t *at; size_t size; };
static int keep_cmp(const void *x, const void *y) {
    const struct keep_var *a = x, *b = y;
    return (uintptr_t)a->at < (uintptr_t)b->at ? -1 : (uintptr_t)a->at > (uintptr_t)b->at;
}
struct keep_image {
    const struct keep_desc *desc;
    size_t count;
    struct keep_var *legacy;
    unsigned nlegacy;
};
static int keep_vars(const void *code, struct keep_image *image) {
    Dl_info info;
    if (!dladdr(code, &info)) return 0;
    const struct mach_header_64 *mh = info.dli_fbase;
    unsigned long bytes = 0;
    image->desc = (const void *)getsectiondata(mh, "__DATA", "__lonk_keep_desc", &bytes);
    if (bytes % sizeof(struct keep_desc)) {
        fprintf(stderr, "[lonk-reload] corrupt KEEP descriptor section: %lu bytes in %s\n", bytes, info.dli_fname);
        return 0;
    }
    image->count = bytes / sizeof(struct keep_desc);
    for (size_t i = 0; i < image->count; ++i) {
        const struct keep_desc *d = &image->desc[i];
        if (d->magic != KEEP_DESC_MAGIC || !d->name || !d->ptr || !d->size) {
            fprintf(stderr, "[lonk-reload] corrupt KEEP descriptor %zu (magic %#x) in %s\n", i, d->magic, info.dli_fname);
            return 0;
        }
    }

    unsigned long size = 0;
    uint8_t *section = getsectiondata(mh, "__DATA", "__lonk_keep", &size);
    const struct load_command *lc = (const void *)(mh + 1);
    const struct symtab_command *st = NULL;
    const struct segment_command_64 *linkedit = NULL, *text = NULL;
    unsigned keep_index = 0, index = 0;
    for (uint32_t i = 0; i < mh->ncmds; i++, lc = (const void *)((const uint8_t *)lc + lc->cmdsize)) {
        if (lc->cmd == LC_SYMTAB) st = (const void *)lc;
        if (lc->cmd != LC_SEGMENT_64) continue;
        const struct segment_command_64 *seg = (const void *)lc;
        if (!strcmp(seg->segname, "__LINKEDIT")) linkedit = seg;
        if (!strcmp(seg->segname, "__TEXT")) text = seg;
        const struct section_64 *sec = (const void *)(seg + 1);
        for (uint32_t k = 0; k < seg->nsects; k++) { index++; if (!strcmp(sec[k].sectname, "__lonk_keep")) keep_index = index; }
    }
    if (!section || !st || !linkedit || !text || !keep_index) return image->count != 0;
    intptr_t slide = (intptr_t)mh - (intptr_t)text->vmaddr;
    const uint8_t *base = (const uint8_t *)(linkedit->vmaddr + slide - linkedit->fileoff);
    const struct nlist_64 *sym = (const void *)(base + st->symoff);
    const char *names = (const char *)(base + st->stroff);
    /* Count first: truncating would make the last symbol span the rest of the section. */
    unsigned n = 0;
    for (uint32_t i = 0; i < st->nsyms; ++i)
        if ((sym[i].n_type & (N_TYPE | N_STAB)) == N_SECT && sym[i].n_sect == keep_index) ++n;
    if (!n) return image->count != 0;
    struct keep_var *out = calloc(n, sizeof *out);
    if (!out) return 0;
    image->legacy = out;
    for (uint32_t i = 0; i < st->nsyms; ++i)
        if ((sym[i].n_type & (N_TYPE | N_STAB)) == N_SECT && sym[i].n_sect == keep_index)
            out[image->nlegacy++] = (struct keep_var){names + sym[i].n_un.n_strx, (uint8_t *)(sym[i].n_value + slide), 0};
    qsort(out, n, sizeof *out, keep_cmp);
    for (unsigned i = 0; i < n; i++) {
        out[i].size = (uintptr_t)(i + 1 < n ? out[i + 1].at : section + size) - (uintptr_t)out[i].at;
#if __has_feature(address_sanitizer)
        /* Legacy objects still carry ASan redzones. Never copy those as padding. */
        void *poison = __asan_region_is_poisoned(out[i].at, out[i].size);
        if (poison) out[i].size = (uintptr_t)poison - (uintptr_t)out[i].at;
#endif
    }
    return 1;
}
static const struct keep_desc *keep_at(const struct keep_image *image, const void *ptr) {
    for (size_t i = 0; i < image->count; ++i)
        if (image->desc[i].ptr == ptr) return &image->desc[i];
    return NULL;
}
struct keep_move { void *dst; const void *src; size_t size; };
struct keep_plan { size_t count; struct keep_move moves[]; };
/* Only metadata is immutable during dispatch. Resolve dyld, symbols and all
   matches before taking the swap lock. Read the actual values only in keep_copy. */
static struct keep_plan *keep_prepare(const void *from_code, const void *to_code) {
    struct keep_image from = {0}, to = {0};
    struct keep_plan *plan = NULL;
    if (!keep_vars(from_code, &from) || !keep_vars(to_code, &to)) goto done;
    plan = calloc(1, sizeof *plan + (to.count + to.nlegacy) * sizeof *plan->moves);
    if (!plan) goto done;
    for (size_t i = 0; i < to.count; ++i) {
        const struct keep_desc *dst = &to.desc[i];
        for (size_t k = 0; k < from.count; ++k) {
            const struct keep_desc *src = &from.desc[k];
            if (strcmp(dst->name, src->name)) continue;
            if (dst->size == src->size)
                plan->moves[plan->count++] = (struct keep_move){dst->ptr, src->ptr, dst->size};
            break;
        }
    }
    for (unsigned i = 0; i < to.nlegacy; ++i) {
        const struct keep_var *dst = &to.legacy[i];
        const struct keep_desc *d = keep_at(&to, dst->at);
        /* A registered pair is authoritative even if its sizes differ.
           Never overwrite a match by label with a padded symbol copy. */
        if (d) {
            size_t k = 0;
            while (k < from.count && strcmp(d->name, from.desc[k].name)) ++k;
            if (k < from.count) continue;
        }
        for (unsigned k = 0; k < from.nlegacy; ++k) {
            const struct keep_var *src = &from.legacy[k];
            if (strcmp(dst->name, src->name)) continue;
            const struct keep_desc *s = keep_at(&from, src->at);
            if (d && s) break;
            size_t size = d ? d->size : s ? s->size : dst->size;
            if ((d || s || dst->size == src->size) && size <= dst->size && size <= src->size)
                plan->moves[plan->count++] = (struct keep_move){dst->at, src->at, size};
            break;
        }
    }
done:
    free(from.legacy);
    free(to.legacy);
    return plan;
}
static void keep_copy(const struct keep_plan *plan) {
    for (size_t i = 0; i < plan->count; ++i) {
        const struct keep_move *move = &plan->moves[i];
        memcpy(move->dst, move->src, move->size);
    }
}
static int plugin_changed(void) {
    struct stat st;
    if (stat(plugin_path, &st) || st.st_size <= 0) return 0;
    pthread_mutex_lock(&plugin_lock);
    int changed = st.st_mtimespec.tv_sec != plugin_seen.tv_sec || st.st_mtimespec.tv_nsec != plugin_seen.tv_nsec;
    if (changed) plugin_seen = st.st_mtimespec;
    pthread_mutex_unlock(&plugin_lock);
    return changed;
}
static void plugin_load(const char *why) {
    char copy[PATH_MAX];
    const char *tmp = getenv("TMPDIR");
    snprintf(copy, sizeof copy, "%s/lonk-%d-%u.dylib", tmp && *tmp ? tmp : "/tmp", getpid(), ++plugin_loads);
    if (copyfile(plugin_path, copy, NULL, COPYFILE_DATA | COPYFILE_STAT)) { fprintf(stderr, "[lonk-reload] can't copy %s\n", plugin_path); return; }
    void *h = dlopen(copy, RTLD_NOW | RTLD_LOCAL);
    unlink(copy);
    struct survey_impl *impl = h ? calloc(1, sizeof *impl) : NULL;
    if (impl) {
        impl->init = (void (*)(Module *))dlsym(h, "lonk_plugin_init");
        impl->command = (int (*)(const char *))dlsym(h, "lonk_plugin_command");
        impl->tick = (void (*)(uint64_t))dlsym(h, "lonk_plugin_tick");
        impl->cancel_user = (void (*)(void))dlsym(h, "lonk_plugin_cancel_user");
    }
    if (!impl || !impl->init || !impl->command || !impl->tick || !impl->cancel_user) {
        fprintf(stderr, "[lonk-reload] %s: load %u failed: %s\n", why, plugin_loads, h ? "entry points missing" : dlerror());
        free(impl); return;
    }
    impl->init(survey_module);
    const struct survey_impl *old = atomic_load(&survey_live);
    /* Only the frame-end thread loads after startup. */
    struct keep_plan *plan = keep_prepare((const void *)old->tick, (const void *)impl->tick);
    if (!plan) {
        fprintf(stderr, "[lonk-reload] %s: load %u failed: cannot migrate state\n", why, plugin_loads);
        free(impl);
        return;
    }
    pthread_rwlock_wrlock(&survey_swap_lock);
    keep_copy(plan);
    atomic_store(&survey_live, impl);
    pthread_rwlock_unlock(&survey_swap_lock);
    fprintf(stderr, "[lonk-reload] %s: load %u, %zu variables of his state kept\n", why, plugin_loads, plan->count);
    free(plan);
}
void runtime_survey_init(Module *m) {
    survey_module = m;
    survey_local_init(m);
    const char *path = getenv("TOTK_LONK_PLUGIN");
    if (!path || !*path || !survey_enabled) return;
    plugin_path = strdup(path);
    if (plugin_path && plugin_changed()) plugin_load("start");
    else fprintf(stderr, "[lonk-reload] waiting for %s\n", path);
}
int runtime_survey_command(const char *line) {
    if (plugin_path && !strncmp(line, "survey ", 7)) {
        int asked = !strncmp(line, "survey reload", 13);
        if (asked || plugin_changed()) { atomic_store(&plugin_reload, 1); atomic_store_explicit(&runtime_survey_pending, 1, memory_order_release); }
        if (asked) return 1;
    }
    pthread_rwlock_rdlock(&survey_swap_lock);
    int handled = atomic_load(&survey_live)->command(line);
    pthread_rwlock_unlock(&survey_swap_lock);
    return handled;
}
void runtime_survey_tick(uint64_t frame) {
    if (plugin_path && (atomic_exchange(&plugin_reload, 0) || (frame % 30 == 0 && plugin_changed()))) plugin_load("changed");
    pthread_rwlock_rdlock(&survey_swap_lock);
    atomic_load(&survey_live)->tick(frame);
    pthread_rwlock_unlock(&survey_swap_lock);
}
void runtime_survey_cancel_user(void) {
    pthread_rwlock_rdlock(&survey_swap_lock);
    atomic_load(&survey_live)->cancel_user();
    pthread_rwlock_unlock(&survey_swap_lock);
}
#endif
#endif
