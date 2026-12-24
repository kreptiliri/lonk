#ifndef LONK_TARGET_GUEST
/* Saturate the cursor at capacity on truncation or a formatting error. */
static size_t log_append(char *buf, size_t cap, size_t at, const char *fmt, ...) {
    if (at >= cap) return cap;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf + at, cap - at, fmt, ap);
    va_end(ap);
    if (n < 0) buf[at] = 0;
    return n < 0 || (size_t)n >= cap - at ? cap : at + (size_t)n;
}

#endif
/* The player's WaterDiveJump rises ~1.5 m in 0.33 s. Test the landing, not the shore
   below takeoff. No second launch when he brushes a slope on the way down. */
#define LONK_DIVE_UP 9.8f
static int dive_path(const float a[3], float fx, float fz, float vel[2]) {
    float wh, floor;
    for (int k = 0; k < 3; ++k) {
        float reach = 6.5f + k;   /* a little farther out if his side is shallow */
        float x = a[0] + fx * reach, z = a[2] + fz * reach;
        if (!water_surface(x, z, a[1]+1, a[1]-40, &wh) || a[1]-wh < lonk_dive_height ||
            ray_floor(x, z, a[1]+1, wh-2.5f, &floor, NULL)) continue;
        float t = (LONK_DIVE_UP + sqrtf(LONK_DIVE_UP*LONK_DIVE_UP + 2*LONK_GRAVITY*(a[1]-wh))) / LONK_GRAVITY;
        float speed = reach / t;
        if (speed > LONK_SPRINT) continue;
        /* Check the arc in short segments, both at his feet and above his waist. */
        float start[3] = {a[0], a[1]+0.25f, a[2]}, hit[3];
        int clear = 1;
        for (int j = 1; j <= 8 && clear; ++j) {
            float dt = t*j/8;
            float end[3] = {a[0]+fx*speed*dt, a[1]+0.25f+dt*(LONK_DIVE_UP-0.5f*LONK_GRAVITY*dt), a[2]+fz*speed*dt};
            clear = !ray_cast(start, end, hit, NULL);
            start[1] += 1.1f; end[1] += 1.1f;
            if (clear) clear = !ray_cast(start, end, hit, NULL);
            end[1] -= 1.1f;
            memcpy(start, end, sizeof start);
        }
        if (clear) { vel[0] = fx*speed; vel[1] = fz*speed; return 1; }
    }
    return 0;
}
#ifndef LONK_TARGET_GUEST
static int obs_peek(int n, char **tok, uintptr_t player, uintptr_t pouch) {
    if (n == 3 && !strcmp(tok[0], "rayflags")) {   /* "rayflags <offset> <u32>": written into the query before each cast (offset 0 = none) */
        obs_poke_off = (uint32_t)strtoul(tok[1], NULL, 0); obs_poke_val = (uint32_t)strtoul(tok[2], NULL, 0);
        if (obs_poke_off > 0x1fc) obs_poke_off = 0;
        fprintf(stderr, "[obs] rayflags +%#x = %#x\n", obs_poke_off, obs_poke_val); return 1;
    }
#ifdef LONK_DEBUG_PROBES
    if (n >= 2 && !strcmp(tok[0], "hunt") && (!strcmp(tok[1], "find") || !strcmp(tok[1], "keep") || !strcmp(tok[1], "drop") || !strcmp(tok[1], "list"))) {
        int op = !strcmp(tok[1], "find") ? 0 : !strcmp(tok[1], "keep") ? 1 : !strcmp(tok[1], "drop") ? 2 : 3;
        if (op < 3 && n != 3) { fprintf(stderr, "[obs] hunt find|keep|drop <hex u32>, hunt list\n"); return 1; }
        int idle = 0;
        if (!atomic_compare_exchange_strong(&obs_hunt_busy, &idle, 1)) { fprintf(stderr, "[obs] hunt: busy\n"); return 1; }
        obs_find_op = op; obs_find_val = op < 3 ? (uint32_t)strtoul(tok[2], NULL, 16) : 0;
        pthread_t t;
        if (pthread_create(&t, NULL, obs_find_main, NULL)) { atomic_store(&obs_hunt_busy, 0); return 1; }
        pthread_detach(t);
        return 1;
    }
    if (n == 2 && !strcmp(tok[0], "hunt")) {
        int mode = !strcmp(tok[1], "cam") ? 1 : !strcmp(tok[1], "pad") ? 2 : !strcmp(tok[1], "reread") ? 3 : !strcmp(tok[1], "padheld") ? 4 : 0;   /* (padheld: a stick held all the way) */
        if (!mode) { fprintf(stderr, "[obs] hunt cam|pad|reread\n"); return 1; }
        int idle = 0;
        if (!atomic_compare_exchange_strong(&obs_hunt_busy, &idle, 1)) { fprintf(stderr, "[obs] hunt: busy\n"); return 1; }
        obs_hunt_mode = mode;
        if (!read_mem(player + ACTOR_POS, obs_hunt_at, sizeof obs_hunt_at)) obs_hunt_at[0] = obs_hunt_at[1] = obs_hunt_at[2] = 0;
        pthread_t t;
        if (pthread_create(&t, NULL, obs_hunt_main, NULL)) { atomic_store(&obs_hunt_busy, 0); return 1; }
        pthread_detach(t);
        fprintf(stderr, "[obs] hunt %s started\n", tok[1]);
        return 1;
    }
#else
    if (n && (!strcmp(tok[0], "hunt") || !strcmp(tok[0], "moving"))) {
        fprintf(stderr, "[survey] debug probe disabled (build with -DLONK_DEBUG_PROBES)\n");
        return 1;
    }
#endif
    if (n == 1 && !strcmp(tok[0], "input")) {   /* what's held right now */
        obs_in_look();
        char line[600]; size_t len = snprintf(line, sizeof line, "[obs] input now: user keys");
        for (int k = 0; k < 128; k++) if (obs_in.user_keys && obs_in.user_keys[k]) len = log_append(line, sizeof line, len, " %d(btn %llx ax %d)", k,
                                                   obs_in.key_button ? (unsigned long long)obs_in.key_button[k] : 0ull, obs_in.key_axis ? obs_in.key_axis[k] : -1);
        len = log_append(line, sizeof line, len, " | synthetic");
        for (int k = 0; k < 128; k++) if (obs_in.keys && obs_in.keys[k]) len = log_append(line, sizeof line, len, " %d", k);
        len = log_append(line, sizeof line, len, " | mouse");
        for (int k = 0; k < 5; k++) if (obs_in.mouse_down && obs_in.mouse_down[k]) len = log_append(line, sizeof line, len, " b%d", k);
        if (obs_in.mouse_rx) len = log_append(line, sizeof line, len, " look %.2f %.2f", *obs_in.mouse_rx, *obs_in.mouse_ry);
        if (obs_in.pad) log_append(line, sizeof line, len, " | pad %llx %d %d %d %d", (unsigned long long)obs_in.pad->buttons, obs_in.pad->lx, obs_in.pad->ly, obs_in.pad->rx, obs_in.pad->ry);
        fprintf(stderr, "%s\n", line);
        return 1;
    }
    if (n == 3 && !strcmp(tok[0], "chain")) {   /* "chain <from hex> <to hex>": pointers from <from> (0x2000 bytes) and one step deeper (0x800) landing up to 0x800 before <to> */
        uintptr_t from = (uintptr_t)strtoull(tok[1], NULL, 16), to = (uintptr_t)strtoull(tok[2], NULL, 16);
        static uintptr_t blk[0x400]; unsigned hits = 0;
        if (!read_mem(from, blk, 0x2000)) { fprintf(stderr, "[obs] chain: can't read\n"); return 1; }
        static uintptr_t one[0x2000 / 8]; memcpy(one, blk, 0x2000);
        for (unsigned i = 0; i < 0x400 && hits < 20; i++) {
            uintptr_t q = one[i];
            if (q <= to && to - q < 0x800) { fprintf(stderr, "[obs] chain: [%#llx+%#x] + %#llx\n", (unsigned long long)from, i * 8, (unsigned long long)(to - q)); hits++; }
            if (q < 0x100000000ull || q > 0x7fffffffffffull || (q & 7)) continue;
            uintptr_t two[0x100];
            if (!read_mem(q, two, sizeof two)) continue;
            for (unsigned k = 0; k < 0x100 && hits < 20; k++) if (two[k] <= to && to - two[k] < 0x800) {
                fprintf(stderr, "[obs] chain: [[%#llx+%#x]+%#x] + %#llx\n", (unsigned long long)from, i * 8, k * 8, (unsigned long long)(to - two[k])); hits++; }
        }
        fprintf(stderr, "[obs] chain: %u\n", hits);
        return 1;
    }
    if (n == 4 && !strcmp(tok[0], "rock")) {   /* "rock x y z" (world): the recorder's in-rock rule at that point */
        float pt[3] = {strtof(tok[1], NULL), strtof(tok[2], NULL), strtof(tok[3], NULL)}, deep; int in, count;
        obs_rock_point(pt, &in, &deep, &count);
        fprintf(stderr, "[obs] rock %.3f %.3f %.3f: %s, %.2f m deep (count %d)\n", pt[0], pt[1], pt[2], in ? "INSIDE" : "air", deep, count);
        return 1;
    }
    if (n == 1 && !strcmp(tok[0], "skel")) {   /* both Links' skeletons, every model: index, name, parent, skinned slot, rigid slot -> obs_skel.txt */
        char path[PATH_MAX]; const char *home = getenv("HOME");
        snprintf(path, sizeof path, "%s/Library/Logs/MacNativeGames/obs_skel.txt", home ? home : "/tmp");
        FILE *f = fopen(path, "w"); if (!f) return 1;
        unsigned total = 0;
        for (int w = 0; w < 2; w++) for (int m = 0; m < 5; m++) {
            const struct body_model *bm = &body_models[w][m];
            fprintf(f, "# %s model %d %#llx bones %u palette %#llx\n", w ? "him" : "you", m, (unsigned long long)bm->model, bm->count, (unsigned long long)bm->palette);
            for (unsigned b = 0; bm->model && b < bm->count && b < 300; b++) {
                uintptr_t e = bm->bones + b * 0x58, np = read_ptr(e);
                int16_t ix[4] = {0}; uint16_t len = 0; char name[64] = "?";
                read_mem(e + 0x20, ix, sizeof ix);
                if (np && read_mem(np, &len, 2) && len > 0 && len < 63 && read_mem(np + 2, name, len)) name[len] = 0;
                fprintf(f, "%d %d %u %s %d %d %d %d\n", w, m, b, name, ix[0], ix[1], ix[2], ix[3]);
                total++;
            }
        }
        fclose(f);
        fprintf(stderr, "[obs] skel: %u bones -> %s\n", total, path);
        return 1;
    }
    if (n == 6 && !strcmp(tok[0], "divepath")) {   /* replay recorded takeoffs without moving either actor */
        float pt[3], v[2] = {0};
        for (int i = 0; i < 3; i++) pt[i] = strtof(tok[i+1], NULL);
        float dx = strtof(tok[4], NULL), dz = strtof(tok[5], NULL), len = hypotf(dx,dz);
        int ok = valid_xyz(pt) && isfinite(len) && len > 0.01f && dive_path(pt, dx/len, dz/len, v);
        fprintf(stderr, "[obs] divepath %.2f %.2f %.2f ok=%d velocity %.2f %.2f\n", pt[0], pt[1], pt[2], ok, v[0], v[1]);
        return 1;
    }
    if (n < 2 || (strcmp(tok[0], "ray") && strcmp(tok[0], "column") && strcmp(tok[0], "scan") && strcmp(tok[0], "near"))) return 0;
    uintptr_t who = !strcmp(tok[1], "him") ? pouch : player;
    float at[3] = {0, 0, 0};   /* ("abs": world coordinates) */
    if (strcmp(tok[1], "abs") && (!who || !read_mem(who + ACTOR_POS, at, sizeof at) || !valid_xyz(at))) { fprintf(stderr, "[obs] no %s\n", tok[1]); return 1; }
    if (!strcmp(tok[0], "near") && (n == 2 || n == 3)) {   /* "near <you|him> [r]": every actor in the game's actor tree (all actors, by creation number, node at actor+0x390) within r m */
        float r = n == 3 ? strtof(tok[2], NULL) : 20;
        uint64_t t0 = lonk_plat_time_ns();
        uintptr_t root = fuse_root(who + 0x390), stack[256]; unsigned sp = 0, seen = 0, shown = 0, named = 0;
        if (root) stack[sp++] = root;
        char line[1600]; int len = snprintf(line, sizeof line, "[obs] near:");
        FILE *nf = NULL;   /* (all of them -> obs_near.txt: the log line gets cut) */
        while (sp && seen < 30000) {
            uintptr_t nd = stack[--sp]; seen++;
            uintptr_t c0 = fuse_node_ok(read_ptr(nd)), c1 = fuse_node_ok(read_ptr(nd + 8));
            if (c0 && sp < 255) stack[sp++] = c0;
            if (c1 && sp < 255) stack[sp++] = c1;
            uintptr_t a = nd - 0x390; float q[3]; char nm[64];
            if (!read_mem(a + ACTOR_POS, q, sizeof q) || !valid_xyz(q) || !actor_name_at(a, nm)) continue;
            named++;
            float d = sqrtf((q[0] - at[0]) * (q[0] - at[0]) + (q[1] - at[1]) * (q[1] - at[1]) + (q[2] - at[2]) * (q[2] - at[2]));
            if (d <= r) {
                if (!nf) { char path[PATH_MAX]; const char *home = getenv("HOME"); snprintf(path, sizeof path, "%s/Library/Logs/MacNativeGames/obs_near.txt", home ? home : "/tmp"); nf = fopen(path, "w"); }
                if (nf) fprintf(nf, "%.1f %s %.2f %.2f %.2f\n", d, nm, q[0], q[1], q[2]);
                if (len < (int)sizeof line - 80) len += snprintf(line + len, sizeof line - len, " %s %.1f", nm, d);
                shown++;
            }
            if (n == 3 && strstr(nm, "Camera")) fprintf(stderr, "[obs] near: %s at %#llx\n", nm, (unsigned long long)a);
        }
        if (nf) fclose(nf);
        fprintf(stderr, "%s\n[obs] near: %u nodes, %u named actors, %u within %.0f m, %.2f ms\n", line, seen, named, shown, r, (lonk_plat_time_ns() - t0) / 1e6);
        return 1;
    }
    if (!strcmp(tok[0], "ray") && n == 8) {
        float s[3], e[3], hit[3] = {0}, nn[3] = {0}, frac; uint32_t layer;
        for (int k = 0; k < 3; k++) { s[k] = at[k] + strtof(tok[2 + k], NULL); e[k] = at[k] + strtof(tok[5 + k], NULL); }
        int got = obs_ray(s, e, hit, nn, &frac, &layer);
        uintptr_t body = 0; memcpy(&body, obs_q + 0x170, 8);
        fprintf(stderr, "[obs] ray %s (%.2f %.2f %.2f)->(%.2f %.2f %.2f): %s hit %+.3f %+.3f %+.3f n %.2f %.2f %.2f frac %.4f layer %#x body %#llx\n", tok[1],
                s[0] - at[0], s[1] - at[1], s[2] - at[2], e[0] - at[0], e[1] - at[1], e[2] - at[2], got ? "HIT" : "miss",
                hit[0] - at[0], hit[1] - at[1], hit[2] - at[2], nn[0], nn[1], nn[2], frac, layer, (unsigned long long)body);
        if (got) {   /* the query's words after the cast, to find which say what was hit */
            char line[1400]; int len = snprintf(line, sizeof line, "[obs] raw:");
            for (int o = 0x18; o < 0x1a0; o += 4) { uint32_t w; memcpy(&w, obs_q + o, 4); if (w) len += snprintf(line + len, sizeof line - len, " %x:%x", o, w); if ((size_t)len > sizeof line - 24) break; }
            fprintf(stderr, "%s\n", line);
        }
        return 1;
    }
    if (!strcmp(tok[0], "column") && n == 6) {
        float x = at[0] + strtof(tok[2], NULL), z = at[2] + strtof(tok[3], NULL), top = at[1] + strtof(tok[4], NULL), bottom = at[1] + strtof(tok[5], NULL);
        for (int dir = 0; dir < 2; dir++) {   /* 0 down from the top, 1 up from the bottom */
            char line[1000]; int len = snprintf(line, sizeof line, "[obs] column %s %+.2f %+.2f %s:", tok[1], x - at[0], z - at[2], dir ? "up" : "down");
            float y = dir ? bottom : top;
            obs_faces = 1;   /* (down: tops only; up: undersides only) */
            for (int k = 0; k < 12; k++) {
                float s[3] = {x, y, z}, e[3] = {x, dir ? top : bottom, z}, hit[3], nn[3], frac; uint32_t layer;
                if ((dir ? y >= top : y <= bottom) || !obs_ray(s, e, hit, nn, &frac, &layer)) break;
                float nl = sqrtf(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]);
                uint32_t key = 0; memcpy(&key, obs_q + 0x58, 4);
                char an[64] = "-"; uintptr_t ha = obs_hit_actor(); if (ha && !actor_name_at(ha, an)) snprintf(an, sizeof an, "%#llx", (unsigned long long)ha);
                len += snprintf(line + len, sizeof line - len, " %+.3f(%+.2f L%x %04x %s)", hit[1] - at[1], nl > 0 ? nn[1] / nl : 0, layer, key >> 16, an);
                if ((size_t)len >= sizeof line - 40) break;
                y = hit[1] + (dir ? 0.002f : -0.002f);
            }
            obs_faces = 0;
            fprintf(stderr, "%s\n", line);
        }
        return 1;
    }
    if (!strcmp(tok[0], "scan") && n == 6) {   /* "scan <you|him> <radius> <step> <top> <bottom>": every surface of a grid of columns -> obs_scan.txt */
        float r = strtof(tok[2], NULL), st = strtof(tok[3], NULL), top = at[1] + strtof(tok[4], NULL), bottom = at[1] + strtof(tok[5], NULL);
        if (!(r > 0 && r <= 12 && st >= 0.1f && st <= 2)) { fprintf(stderr, "[obs] scan: radius 0..12, step 0.1..2\n"); return 1; }
        char path[PATH_MAX]; const char *home = getenv("HOME");
        snprintf(path, sizeof path, "%s/Library/Logs/MacNativeGames/obs_scan.txt", home ? home : "/tmp");
        FILE *f = fopen(path, "w"); if (!f) return 1;
        fprintf(f, "# at %.3f %.3f %.3f r %.2f step %.2f top %.2f bottom %.2f\n", at[0], at[1], at[2], r, st, top - at[1], bottom - at[1]);
        uint64_t t0 = lonk_plat_time_ns(); unsigned casts = 0, hits = 0;
        for (float dx = -r; dx <= r + 1e-3f; dx += st) for (float dz = -r; dz <= r + 1e-3f; dz += st) for (int dir = 0; dir < 2; dir++) {
            /* tops: down from the top, faces turned up (toward the ray); undersides: up from the bottom, faces turned down */
            float x = at[0] + dx, z = at[2] + dz, y = dir ? bottom : top;
            obs_faces = 1;
            for (int k = 0; k < 40 && (dir ? y < top : y > bottom); k++) {
                float s0[3] = {x, y, z}, e0[3] = {x, dir ? top : bottom, z}, hit[3], nn[3]; uint32_t layer, key = 0;
                casts++;
                if (!obs_ray(s0, e0, hit, nn, NULL, &layer)) break;
                memcpy(&key, obs_q + 0x58, 4); hits++;
                fprintf(f, "%.2f %.2f %.3f %.3f %.3f %.3f %x %08x %c\n", dx, dz, hit[1] - at[1], nn[0], nn[1], nn[2], layer, key, dir ? 'B' : 'T');
                y = hit[1] + (dir ? 0.002f : -0.002f);
            }
            obs_faces = 0;
        }
        fclose(f);
        fprintf(stderr, "[obs] scan: %u casts, %u hits, %.1f ms -> %s\n", casts, hits, (lonk_plat_time_ns() - t0) / 1e6, path);
        return 1;
    }
    fprintf(stderr, "[obs] peek: ray <you|him> sx sy sz ex ey ez | column <you|him> dx dz top bottom | scan <you|him> r step top bottom\n");
    return 1;
}
static void peek_run(uintptr_t player) {
    static const uint32_t w_model[] = {0xf9411408, 0xb4000168, 0xf9400500, 0xb4000100, 0xf9400008};
    uintptr_t (*get_model)(uintptr_t) = (uintptr_t (*)(uintptr_t))game_fn(0xba8854, w_model, 5);
    char buf[256], *save = NULL, *tok[24];
    int n = 0;
    snprintf(buf, sizeof buf, "%s", peek_request);
    for (char *t = strtok_r(buf, " \t\r\n", &save); t && n < 24; t = strtok_r(NULL, " \t\r\n", &save)) tok[n++] = t;
    const char *dump = NULL;   /* "survey peek dump <file> <base> <off>... <bytes>": up to 4 MB written raw to <file> */
    int poke = 0;              /* "survey peek poke <base> <off>... <hex u32>": writes one word instead (debugging) */
    if (n > 0 && !strcmp(tok[0], "poke")) {
        poke = 1;
        for (int i = 1; i < n; i++) tok[i - 1] = tok[i];
        n -= 1;
    }
    if (n > 0 && !strcmp(tok[0], "dump")) {
        if (n < 2) { fprintf(stderr, "[survey] peek dump: expected a file\n"); return; }
        dump = tok[1];
        for (int i = 2; i < n; i++) tok[i - 2] = tok[i];
        n -= 2;
    }
    uintptr_t pouch = 0, addr = 0;
    for (unsigned i = 0; i < stalker_count; i++) if (is_lonk_name(stalkers[i].name)) pouch = stalkers[i].actor;
    if (obs_peek(n, tok, player, pouch)) return;
    if (n == 1 && !strcmp(tok[0], "euscan")) { eu_scan(pouch ? pouch_eu(pouch) : 0); return; }
    if (n == 2 && !strcmp(tok[0], "aread")) {   /* read-only: what one actor points at (and one pointer deeper) */
        uintptr_t a = (uintptr_t)strtoull(tok[1], NULL, 16);
        weapon_scan_area(a, 0x1000, a, tok[1], "a");
        for (uintptr_t off = 0; off < 0x1000; off += 8) {
            uintptr_t c = read_ptr(a + off);
            uint64_t probe;
            if (c < 0x100000000ull || c > 0x7fffffffffffull || (c & 7) || c == a || !read_mem(c, &probe, 8)) continue;
            char path[32]; snprintf(path, sizeof path, "a+%#llx>", (unsigned long long)off);
            weapon_scan_area(c, 0x300, a, tok[1], path);
        }
        return;
    }
    if (n >= 1 && !strcmp(tok[0], "bbdump")) {   /* "survey peek bbdump [you]": every value on his (your) blackboard (arrays at bb+0x10,
                                                  +0x18, +0x20, +0x28: string, int, float, bool; desc = 8 bytes a type: count, first, -) */
        uintptr_t who = n == 2 && !strcmp(tok[1], "you") ? player : pouch;
        uintptr_t as = who ? anim_state(who) : 0, bb = as ? read_ptr(as + 0x40) : 0, r = bb ? read_ptr(bb + 0xd0) : 0, res = r ? read_ptr(r + 0x10) : 0;
        uintptr_t desc = res ? read_ptr(res + 0x20) : 0, base = res ? read_ptr(res + 8) : 0;
        int32_t pool_off = 0;
        if (!desc || !base || !read_mem(base + 0x24, &pool_off, 4)) { fprintf(stderr, "[survey] bbdump: no blackboard\n"); return; }
        char line[3000]; int len = snprintf(line, sizeof line, "[survey] bbdump %s:", who == player ? "you" : "him");
        static const char tc[4] = {'s', 'i', 'f', 'b'};
        for (int ty = 0; ty < 4; ty++) {
            uint16_t cf[2] = {0}; read_mem(desc + ty * 8, cf, 4);
            for (unsigned i = 0; i < cf[0] && i < 64; i++) {
                uint32_t so = 0; char nm[48] = {0};
                read_mem(desc + ((uintptr_t)cf[1] + i) * 4 + 0x30, &so, 4);
                read_mem(base + (uintptr_t)(intptr_t)pool_off + (so & 0xffffff), nm, sizeof nm - 1);
                len += snprintf(line + len, sizeof line - len, " %c:%s=", tc[ty], nm);
                for (int copy = 0; copy < 1; copy++) {   /* (the values: bb+0x10.. ; the sets at +0x38 and +0x88 aren't) */
                    static const int at[1] = {0x10};
                    uintptr_t arr = read_ptr(bb + at[copy] + ty * 8);
                    char v[48] = "?";
                    if (ty == 3) { uint8_t b = 0; if (read_mem(arr + 4 + i, &b, 1)) snprintf(v, sizeof v, "%u", b); }
                    else if (ty == 1) { int32_t x = 0; if (read_mem(arr + 4 + i * 4, &x, 4)) snprintf(v, sizeof v, "%d", x); }
                    else if (ty == 2) { float x = 0; if (read_mem(arr + 4 + i * 4, &x, 4)) snprintf(v, sizeof v, "%g", x); }
                    else { uintptr_t sp = read_ptr(arr + 8 + i * 8); char s[24] = {0}; if (sp && read_mem(sp, s, sizeof s - 1)) { for (int c = 0; s[c]; c++) if (s[c] < 32 || s[c] > 126) s[c] = '.'; snprintf(v, sizeof v, "'%s'", s); } else snprintf(v, sizeof v, "%#llx", (unsigned long long)sp); }
                    len += snprintf(line + len, sizeof line - len, "%s%s", copy ? "/" : "", v);
                    if ((size_t)len > sizeof line - 120) break;
                }
            }
        }
        fprintf(stderr, "%s\n", line);
        return;
    }
    if (n == 1 && !strcmp(tok[0], "slots") && pouch) {   /* "survey peek slots": every animation slot on him: command, rate, frame, loop, clock */
        uintptr_t as = anim_state(pouch), table = as ? read_ptr(as + 0x20) : 0;
        uint32_t ns = 0; if (as) read_mem(as + 0x18, &ns, 4);
        char line[1500]; int len = snprintf(line, sizeof line, "[survey] slots: %u", ns);
        for (uint32_t k = 0; k < ns && k < 12 && table; k++) {
            uintptr_t slot = read_ptr(table + k * 0x48); char cmd[24] = {0}; float f[4] = {0}; uint32_t sw = 0;
            if (slot) { read_mem(read_ptr(slot + 0x10), cmd, sizeof cmd - 1); read_mem(slot + 0xd0, &f[0], 4); read_mem(slot + 0xf8, &f[1], 4); read_mem(slot + 0x1e0, &f[2], 4); read_mem(slot + 0x1ec, &f[3], 4); read_mem(slot + 0xbc, &sw, 4); }
            float wgt = 0; if (slot) read_mem(slot + 0x184, &wgt, 4);
            len += snprintf(line + len, sizeof line - len, " | %u %s rate %.2f frame %.1f loop %.3f clock %.1f sw %#x w184 %.2f", k, cmd, f[0], f[1], f[2], f[3], sw, wgt);
        }
        fprintf(stderr, "%s\n", line);
        return;
    }
    if (n == 2 && !strcmp(tok[0], "bbget")) { fprintf(stderr, "[survey] bbget %s: you %d him %d\n", tok[1], bb_bool(player, tok[1]), pouch ? bb_bool(pouch, tok[1]) : -2); return; }
    if (n == 1 && !strcmp(tok[0], "bbvt")) {   /* your animation blackboard's vtable, as main offsets */
        uintptr_t as = anim_state(player), bb = as ? read_ptr(as + 0x40) : 0, vt = bb ? read_ptr(bb) : 0;
        fprintf(stderr, "[survey] bbvt: as %#llx bb %#llx vt %#llx\n", (unsigned long long)as, (unsigned long long)bb, (unsigned long long)vt);
        for (int k = 0; vt && k < 24; k++) fprintf(stderr, "[survey] bbvt: +%#x main+%#llx\n", k * 8, (unsigned long long)(read_ptr(vt + k * 8) - survey_main));
        return;
    }
    if (n == 1 && !strcmp(tok[0], "fuse")) {   /* what fuse_show sees: the actors numbered after each of his weapons */
        uintptr_t eu = pouch ? pouch_eu(pouch) : 0;
        fprintf(stderr, "[survey] fuse peek: menu scene %#llx\n", (unsigned long long)fuse_menu_scene);
        for (unsigned k = 0; eu && k < 3; k++) {
            char wn[64];
            unsigned li = (unsigned[]){0, 3, 4}[k];
            eu_link_name(eu, li, wn);
            uintptr_t q = read_ptr(eu + 0x20 + li * 0x18 + 8), w = 0;   /* the link's actor, read only: live when handle+0x48 == id */
            uint32_t id = 0, now = 0;
            if (read_mem(eu + 0x20 + li * 0x18 + 0x10, &id, 4) && q && read_mem(q + 0x48, &now, 4) && now == id) w = read_ptr(q + 0x40);
            uint32_t key = w ? fuse_key(w + 0x390) : 0;
            fprintf(stderr, "[survey] fuse peek: link %u %s actor %#llx key %x\n", li, wn, (unsigned long long)w, key);
            for (uint32_t d = 1; w && d <= 6; d++) {
                uintptr_t part = fuse_lookup(w + 0x390, key + d);
                char text[64] = "-";
                float pp[3] = {NAN, NAN, NAN}, wp[3] = {NAN, NAN, NAN};
                if (part) { actor_name_at(part, text); read_mem(part + ACTOR_POS, pp, sizeof pp); read_mem(w + ACTOR_POS, wp, sizeof wp); }
                uintptr_t m = part && get_model ? get_model(part) : 0;
                fprintf(stderr, "[survey] fuse peek:   +%u %s %#llx %.2f m scene %#llx\n", d, text, (unsigned long long)part,
                        hypotf(hypotf(pp[0] - wp[0], pp[1] - wp[1]), pp[2] - wp[2]), (unsigned long long)(m ? read_ptr(m + 0x60) : 0));
            }
        }
        return;
    }
    if (n == 4 && !strcmp(tok[0], "raw")) {   /* raw <hex addr> <hex off> <words>: 8-byte words, read only */
        uintptr_t a = (uintptr_t)strtoull(tok[1], NULL, 16) + (uintptr_t)strtoull(tok[2], NULL, 16);
        int w = atoi(tok[3]);
        for (int k = 0; k < w && k < 64; k += 4) {
            uint64_t q[4] = {0}; read_mem(a + k * 8, q, sizeof q);
            fprintf(stderr, "[survey] raw %s+%#llx: %llx %llx %llx %llx\n", tok[1], (unsigned long long)(strtoull(tok[2], NULL, 16) + k * 8),
                    (unsigned long long)q[0], (unsigned long long)q[1], (unsigned long long)q[2], (unsigned long long)q[3]);
        }
        return;
    }
    if (n == 1 && !strcmp(tok[0], "euread")) { weapon_scan_area(pouch ? pouch_eu(pouch) : 0, 0x4700, 0, "him", "eu"); weapon_scan_area(pouch_eu(player), 0x4700, 0, "you", "eu"); return; }
    if (n == 1 && !strcmp(tok[0], "wscan")) { weapon_scan(pouch_eu(player), "you"); weapon_scan(pouch ? pouch_eu(pouch) : 0, "him"); return; }
    if ((n == 1 || n == 4) && !strcmp(tok[0], "fakeenemy")) {   /* (or "fakeenemy x y z": there) */
        if (n == 4) for (int k = 0; k < 3; k++) lonk_fake_at[k] = strtof(tok[1 + k], NULL);
        else if (!read_mem(player + ACTOR_POS, lonk_fake_at, sizeof lonk_fake_at)) return;
        else lonk_fake_at[0] += 6;
        lonk_fake_enemy = 600;
        fprintf(stderr, "[survey] fakeenemy: an enemy at %.1f,%.1f,%.1f for 10 s\n", lonk_fake_at[0], lonk_fake_at[1], lonk_fake_at[2]);
        return;
    }
    if (n == 1 && !strcmp(tok[0], "fakerun")) { lonk_fake_run = 600; fprintf(stderr, "[survey] fakerun: you count as running for 10 s\n"); return; }
    if (n == 1 && !strcmp(tok[0], "fakeglide")) { lonk_fake_glide = 600; fprintf(stderr, "[survey] fakeglide: you count as gliding for 10 s\n"); return; }
    if (n == 1 && !strcmp(tok[0], "fakeclimb")) { lonk_fake_climb = 600; fprintf(stderr, "[survey] fakeclimb: you count as climbing for 10 s\n"); return; }
    if (n == 1 && !strcmp(tok[0], "ledges")) {   /* walls 2.5 to 6 m high within 30 m: a floor 2 m on from another that much lower */
        float pp[3], h, h2;
        unsigned found = 0;
        if (!read_mem(player + ACTOR_POS, pp, sizeof pp)) return;
        for (int i = -15; i <= 15 && found < 8; i++) for (int j = -15; j <= 15 && found < 8; j++) {
            float x = pp[0] + i * 2, z = pp[2] + j * 2;
            if (!ray_height(x, z, pp[1] + 20, pp[1] - 20, &h)) continue;
            for (int k = 0; k < 4; k++) {
                float x2 = x + (k == 0 ? 2.0f : k == 1 ? -2.0f : 0), z2 = z + (k == 2 ? 2.0f : k == 3 ? -2.0f : 0);
                if (!ray_height(x2, z2, h + 1, h - 20, &h2) || h - h2 < 2.5f || h - h2 > 6) continue;
                fprintf(stderr, "[survey] ledge: top %.1f,%.1f,%.1f bottom %.1f,%.1f,%.1f (%.1f m)\n", x, h, z, x2, h2, z2, h - h2);
                found++;
                break;
            }
        }
        fprintf(stderr, "[survey] ledges: %u\n", found);
        return;
    }
    if (n == 1 && !strcmp(tok[0], "water")) {   /* water under you, and a 41x41 grid 10 m apart around you: where's the nearest? */
        float pp[3], h, best = 1e9f, bx = 0, bz = 0, bh = 0;
        if (!read_mem(player + ACTOR_POS, pp, sizeof pp)) return;
        int here = water_surface(pp[0], pp[2], pp[1] + 5, pp[1] - 60, &h);
        fprintf(stderr, "[survey] water: under you %s %.2f (you at %.2f; filter word %08x, hit layer %d)\n", here ? "yes" : "no", here ? h : 0.0f, pp[1],
                water_last_word, water_last_layer);
        unsigned found = 0;
        for (int i = -20; i <= 20; i++) for (int j = -20; j <= 20; j++) {
            float x = pp[0] + i * 10, z = pp[2] + j * 10;
            float fl;   /* (a pond: a floor under the water within 10 m; at an island's edge there's water with nothing under it) */
            if (!water_surface(x, z, pp[1] + 50, pp[1] - 300, &h) || !ray_floor(x, z, h, h - 10, &fl, NULL) || h - fl < 1.5f) continue;
            found++;
            fprintf(stderr, "[survey] water: %+d,%+d surface %.1f floor %.1f\n", i, j, h, fl);
            if (hypotf(i, j) * 10 < best) { best = hypotf(i, j) * 10; bx = x; bz = z; bh = h; }
        }
        fprintf(stderr, "[survey] water: %u of 1681 spots, nearest %.0f m at %.1f,%.1f,%.1f\n", found, found ? best : 0.0f, bx, bh, bz);
        return;
    }
    if (n == 1 && !strcmp(tok[0], "watchcmds")) { lonk_watch_cmds = !lonk_watch_cmds; fprintf(stderr, "[survey] watchcmds %d\n", lonk_watch_cmds); return; }
    if (n == 1 && !strcmp(tok[0], "around")) {   /* what 24 chest-high rays from him hit within 15 m (characters too), by actor name */
        float at[3];
        uint64_t keep = ray_layers;
        if (!pouch || !read_mem(pouch + ACTOR_POS, at, sizeof at)) return;
        ray_layers = 0xfffcffff00000003ull;
        for (int k = 0; k < 24; k++) {
            float r = k * 6.2832f / 24, st[3] = {at[0] + cosf(r) * 0.5f, at[1] + 1.0f, at[2] + sinf(r) * 0.5f}, en[3] = {at[0] + cosf(r) * 15, at[1] + 1.0f, at[2] + sinf(r) * 15}, hit[3];
            if (!ray_cast(st, en, hit, NULL)) continue;
            uintptr_t who = ray_hit_actor();
            char text[64] = "-";
            float wp[3] = {NAN, NAN, NAN};
            if (who) { read_mem(read_ptr(who + GAME_ACTOR_NAME), text, sizeof text - 1); read_mem(who + ACTOR_POS, wp, sizeof wp); }
            fprintf(stderr, "[survey] around: %3d deg %.1f m %s at %.2f,%.2f,%.2f\n", k * 15, hypotf(hit[0] - at[0], hit[2] - at[2]), text, wp[0], wp[1], wp[2]);
        }
        ray_layers = keep;
        return;
    }
    if (n == 1 && !strcmp(tok[0], "scene")) {   /* the scene's components and their param paths */
        uintptr_t module = read_ptr(survey_main + SCENE_SLOT), scene = module ? read_ptr(module + 0x1e8) : 0;
        int count = 0; read_mem(scene + 0x50, &count, 4);
        uintptr_t components = read_ptr(scene + 0x58);
        for (int i = 0; i < count && i < 128; ++i) {
            uintptr_t c = read_ptr(components + i * 8), ref = read_ptr(c + 8);
            char name[200] = {0}; read_mem(ref, name, sizeof name - 1);
            fprintf(stderr, "[survey] scene component %d %#llx %s\n", i, (unsigned long long)c, name);
        }
        return;
    }
    if (n == 4 && !strcmp(tok[0], "ring")) {   /* "ring <hex start> <bytes> <step>": which step-sized chunks changed since the last call */
        static float sums[512];
        static uintptr_t was;
        uintptr_t at = (uintptr_t)strtoull(tok[1], NULL, 16);
        unsigned bytes = (unsigned)strtoul(tok[2], NULL, 0), step = (unsigned)strtoul(tok[3], NULL, 0), chunks = step ? bytes / step : 0;
        char line[1200] = "";
        for (unsigned c = 0; c < chunks && c < 512; c++) {
            float f[64], sum = 0;
            if (read_mem(at + (uintptr_t)c * step, f, sizeof f)) for (int j = 0; j < 64; j++) sum += isfinite(f[j]) ? f[j] * (float)(j + 1) : 0;
            if (was == at && sum != sums[c] && strlen(line) < 1100) { char item[24]; snprintf(item, sizeof item, " +%#x", c * step); strcat(line, item); }
            sums[c] = sum;
        }
        fprintf(stderr, "[survey] ring %#llx: %s\n", (unsigned long long)at, was == at ? (line[0] ? line : " nothing changed") : " remembered");
        was = at;
        return;
    }
    if ((n == 1 || n == 2) && !strcmp(tok[0], "bonenames")) {   /* "bonenames [player]": his skeleton's bones by index (model +0x18 +0x120 +0x18: 0x58 a bone from +0x40) */
        uintptr_t who = n == 2 && !strcmp(tok[1], "player") ? player : pouch, model = who && get_model ? get_model(who) : 0;
        uintptr_t skel = model ? read_ptr(read_ptr(read_ptr(model + 0x18) + 0x120) + 0x18) : 0;
        uint16_t counts[2] = {0};
        if (!skel || !read_mem(skel + 0x38, counts, sizeof counts)) { fprintf(stderr, "[survey] bonenames: no skeleton\n"); return; }
        char line[600] = "";
        for (unsigned k = 0; k < counts[0] && k < 200; k++) {
            uintptr_t e = skel + 0x40 + k * 0x58, name = read_ptr(e);
            uint16_t idx[4] = {0};
            char text[40] = {0};
            read_mem(e + 0x20, idx, sizeof idx);
            if (name) read_mem(name + 2, text, sizeof text - 1);
            char item[64];
            snprintf(item, sizeof item, " %u:%s(%d s%d r%d)", k, text, (int16_t)idx[1], (int16_t)idx[2], (int16_t)idx[3]);
            if (strlen(line) + strlen(item) > 500) { fprintf(stderr, "[survey] bonenames:%s\n", line); line[0] = 0; }
            strcat(line, item);
        }
        fprintf(stderr, "[survey] bonenames:%s\n[survey] bonenames: %u bones, %u skinned\n", line, counts[0], counts[1]);
        return;
    }
    if ((n == 2 || n == 3) && !strcmp(tok[0], "findptr")) {
        uintptr_t who = n == 3 && !strcmp(tok[2], "player") ? player : pouch, model = who && get_model ? get_model(who) : 0;
        char path[64] = "";
        memset(limbs_seen, 0, sizeof limbs_seen); memset(limbs_seen_depth, 0, sizeof limbs_seen_depth); limbs_budget = 80000; findptr_hits = 0;
        if (model) { strcpy(path, " M"); findptr_walk(model, 4, (uintptr_t)strtoull(tok[1], NULL, 16), path, sizeof path); }
        fprintf(stderr, "[survey] findptr: %u found\n", findptr_hits);
        return;
    }
    if ((n == 1 || n == 2) && !strcmp(tok[0], "findpos")) {
        uintptr_t who = n == 2 && !strcmp(tok[1], "player") ? player : pouch, model = who && get_model ? get_model(who) : 0;
        float want[3];
        char path[64] = "";
        if (!who || !read_mem(who + ACTOR_POS, want, sizeof want)) return;
        memset(limbs_seen, 0, sizeof limbs_seen); memset(limbs_seen_depth, 0, sizeof limbs_seen_depth); limbs_budget = 80000; findpos_hits = 0;
        if (model) { strcpy(path, " M"); findpos_walk(model, 4, want, path, sizeof path); }
        strcpy(path, " A"); findpos_walk(who, 4, want, path, sizeof path);
        fprintf(stderr, "[survey] findpos: %u found near %.2f,%.2f,%.2f, %u of the budget left\n", findpos_hits, want[0], want[1], want[2], limbs_budget);
        return;
    }
    if (n == 1 && !strcmp(tok[0], "palbuf")) { palbuf_left = 6; return; }
    if (n == 1 && !strcmp(tok[0], "slotscan")) {   /* his body slot's first 0x400 bytes as floats, to diff over frames (slotscan.bin next to the log) */
        char path[512];
        snprintf(path, sizeof path, "%s/Library/Logs/MacNativeGames/slotscan.bin", getenv("HOME") ? getenv("HOME") : "/tmp");
        FILE *f = fopen(path, "ab");
        uint8_t buf[0x400] = {0};
        if (lonk_body) read_mem(lonk_body, buf, sizeof buf);
        if (f) { fwrite(buf, 1, sizeof buf, f); fclose(f); }
        fprintf(stderr, "[survey] slotscan: %#llx\n", (unsigned long long)lonk_body);
        return;
    }
    if (n == 1 && !strcmp(tok[0], "bodymodels")) {   /* the body log's models: which palette, last drawn when, has a right hand */
        static const char *const kinds[5] = {"body", "head", "upper", "lower", "arm"};
        for (int w = 0; w < 2; w++) for (int k = 0; k < 5; k++) {
            const struct body_model *m = &body_models[w][k];
            if (!m->model) continue;
            uintptr_t side = read_ptr(m->model + 0x18), recs = side ? read_ptr(side + 0x200) : 0;
            fprintf(stderr, "[survey] bodymodels %s %s: model %#llx palette %#llx (records at %#llx) %u bones, drawn %llu frames ago, hand R slots %d/%d\n",
                    w ? "him" : "you", kinds[k], (unsigned long long)m->model, (unsigned long long)m->palette, (unsigned long long)recs, m->count,
                    (unsigned long long)(body_frame_now - m->changed), m->slot[3][0], m->slot[3][1]);
        }
        return;
    }
    if ((n == 2 || n == 3) && !strcmp(tok[0], "findstr")) {
        uintptr_t who = n == 3 && !strcmp(tok[2], "player") ? player : pouch, model = who && get_model ? get_model(who) : 0;
        char path[64] = "";
        memset(limbs_seen, 0, sizeof limbs_seen); memset(limbs_seen_depth, 0, sizeof limbs_seen_depth); limbs_budget = 80000; findstr_hits = 0;
        if (model) findstr_walk(model, 4, tok[1], path, sizeof path);
        fprintf(stderr, "[survey] findstr %s: %u found, %u of the budget left\n", tok[1], findstr_hits, limbs_budget);
        return;
    }
    if (n == 2 && !strcmp(tok[0], "bonearr")) {   /* "bonearr <hex>": a bone array (3x4 rows), its size, and its first bone against the two of you */
        uintptr_t at = (uintptr_t)strtoull(tok[1], NULL, 16);
        float m[12], t0[3] = {0}, lo = 1e9f, hi = -1e9f, you[3] = {NAN, NAN, NAN}, him[3] = {NAN, NAN, NAN};
        unsigned k = 0;
        for (; k < 300 && read_mem(at + k * 0x30, m, sizeof m); k++) {
            float r0 = m[0] * m[0] + m[4] * m[4] + m[8] * m[8];
            if (!isfinite(r0) || r0 > 4 || (k && (fabsf(m[3] - t0[0]) > 3 || fabsf(m[7] - t0[1]) > 3 || fabsf(m[11] - t0[2]) > 3))) break;
            if (!k) { t0[0] = m[3]; t0[1] = m[7]; t0[2] = m[11]; fprintf(stderr, "[survey] bonearr: first at %.3f,%.3f,%.3f forward %.2f,%.2f,%.2f\n", m[3], m[7], m[11], m[2], m[6], m[10]); }
            lo = fminf(lo, m[7] - t0[1]); hi = fmaxf(hi, m[7] - t0[1]);
        }
        read_mem(player + ACTOR_POS, you, sizeof you);
        if (pouch) read_mem(pouch + ACTOR_POS, him, sizeof him);
        fprintf(stderr, "[survey] bonearr %#llx: %u bones, heights %.2f to %.2f over the first; you at %.2f,%.2f,%.2f facing %.2f,%.2f; him at %.2f,%.2f,%.2f\n",
                (unsigned long long)at, k, lo, hi, you[0], you[1], you[2], 0.0f, 0.0f, him[0], him[1], him[2]);
        return;
    }
#ifdef LONK_DEBUG_PROBES
    if (n == 2 && !strcmp(tok[0], "moving")) {   /* "moving pouch|player|new" */
        if (!strcmp(tok[1], "new")) { moving_n = 0; fprintf(stderr, "[survey] moving: forgotten\n"); return; }
        uintptr_t who = !strcmp(tok[1], "player") ? player : pouch, model = who && get_model ? get_model(who) : 0;
        if (model && read_mem(who + ACTOR_POS, limbs_origin, sizeof limbs_origin)) moving_report(model, who);
        return;
    }
#endif
    if ((n == 2 || n == 3) && !strcmp(tok[0], "bones")) {   /* "bones player|pouch [depth]" */
        uintptr_t who = !strcmp(tok[1], "player") ? player : pouch, model = who && get_model ? get_model(who) : 0;
        float pos[3];
        char path[128] = "";
        if (!model || !read_mem(who + ACTOR_POS, pos, sizeof pos)) { fprintf(stderr, "[survey] bones: no model\n"); return; }
        fprintf(stderr, "[survey] bones: model %#llx at %.2f,%.2f,%.2f\n", (unsigned long long)model, pos[0], pos[1], pos[2]);
        bones_scan(model, pos, n == 3 ? atoi(tok[2]) : 3, path, sizeof path);
        return;
    }
    if (n < 3) { fprintf(stderr, "[survey] peek: expected <base> <off>... <bytes>\n"); return; }
    if (!strcmp(tok[0], "pouch")) addr = pouch;
    else if (!strcmp(tok[0], "pmodel")) addr = pouch && get_model ? get_model(pouch) : 0;
    else if (!strcmp(tok[0], "player")) addr = player;
    else if (!strcmp(tok[0], "plmodel")) addr = get_model ? get_model(player) : 0;
    else if (!strcmp(tok[0], "main")) addr = survey_main;
    else addr = (uintptr_t)strtoull(tok[0], NULL, 16);
    for (int i = 1; i < n - 2 && addr; i++) addr = read_ptr(addr + (uintptr_t)strtoull(tok[i], NULL, 16));
    if (addr) addr += (uintptr_t)strtoull(tok[n - 2], NULL, 16);
    if (poke) {
        uint32_t value = (uint32_t)strtoul(tok[n - 1], NULL, 16), was = 0;
        if (!addr || !read_mem(addr, &was, 4)) { fprintf(stderr, "[survey] poke: unreadable (addr %#llx)\n", (unsigned long long)addr); return; }
        memcpy((void *)addr, &value, 4);
        fprintf(stderr, "[survey] poke %#llx: %08x -> %08x\n", (unsigned long long)addr, was, value);
        return;
    }
    unsigned bytes = (unsigned)strtoul(tok[n - 1], NULL, 0);
    if (dump) {
        static uint8_t chunk[65536];
        unsigned total = bytes > (4u << 20) ? 4u << 20 : bytes, done = 0;
        FILE *f = addr ? fopen(dump, "wb") : NULL;
        while (f && done < total) {
            unsigned len = total - done > sizeof chunk ? (unsigned)sizeof chunk : total - done;
            if (!read_mem(addr + done, chunk, len)) break;
            fwrite(chunk, 1, len, f); done += len;
        }
        if (f) fclose(f);
        fprintf(stderr, "[survey] peek dump %s: %u of %u bytes from %#llx\n", dump, done, total, (unsigned long long)addr);
        return;
    }
    if (bytes > 256) bytes = 256;
    bytes &= ~3u;
    uint32_t w[64] = {0};
    if (!addr || !bytes || !read_mem(addr, w, bytes)) { fprintf(stderr, "[survey] peek %s: unreadable (addr %#llx)\n", peek_request, (unsigned long long)addr); return; }
    fprintf(stderr, "[survey] peek %s @ %#llx\n", peek_request, (unsigned long long)addr);
    for (unsigned i = 0; i < bytes / 4; i += 4) {
        char line[200]; size_t len = (size_t)snprintf(line, sizeof line, "[survey]   +%03x:", i * 4);
        for (unsigned k = i; k < i + 4 && k < bytes / 4; k++) { float f; memcpy(&f, &w[k], 4); len += (size_t)snprintf(line + len, sizeof line - len, " %08x(%g)", w[k], f); }
        fprintf(stderr, "%s\n", line);
    }
}
#endif
/* An actor's animation state: as = [[[[actor+0x228]+0x40]+0x18]+0x18], 0 if any step is null. u32 as+0x130 state,
   u32 as+0x18 slots (pointers 0x48 apart at [as+0x20]), a slot's command name at [slot+0x10], its rate at slot+0xd0.
   PouchPlayer's slot 0 is the face, 1 the body, 2 the skin colour. */
static uintptr_t anim_state(uintptr_t actor) {
    uintptr_t p = actor;
    static const unsigned offs[] = {0x228, 0x40, 0x18, 0x18};
    for (unsigned i = 0; i < 4 && p; i++) p = read_ptr(p + offs[i]);
    return p;
}
static void anim_log(const char *who, uintptr_t actor) {
    uintptr_t as = anim_state(actor);
    uint32_t a24 = 0, a28 = 0; read_mem(actor + 0x24, &a24, 4); read_mem(actor + 0x28, &a28, 4);
    if (!as) { lonk_plat_log("[survey] anim %s: actor=%#llx +24=%u +28=%#x no animation state\n", who, (unsigned long long)actor, a24, a28); return; }
    uint32_t state = 0, slots = 0; read_mem(as + 0x130, &state, 4); read_mem(as + 0x18, &slots, 4);
    uintptr_t slot0 = read_ptr(read_ptr(as + 0x20));
    char cmd[64] = {0}; float rate = NAN;
    if (slot0) { read_mem(read_ptr(slot0 + 0x10), cmd, sizeof cmd - 1); read_mem(slot0 + 0xd0, &rate, 4); }
    lonk_plat_log("[survey] anim %s: actor=%#llx +24=%u +28=%#x as=%#llx state=%u slots=%u slot0=%#llx cmd=\"%s\" rate=%g\n", who,
            (unsigned long long)actor, a24, a28, (unsigned long long)as, state, slots, (unsigned long long)slot0, cmd, rate);
}
/* The commands an actor's animation slots are playing, joined with '|' (slots at [as+0x20], 0x48 apart, name at +0x10) */
static void anim_cmds(uintptr_t actor, char *out, size_t len) {
    uintptr_t as = anim_state(actor), table = as ? read_ptr(as + 0x20) : 0;
    uint32_t slots = 0;
    out[0] = 0;
    if (!table || !read_mem(as + 0x18, &slots, 4)) return;
    for (uint32_t k = 0; k < slots && k < 8; k++) {
        uintptr_t slot = read_ptr(table + k * 0x48);
        char cmd[48] = {0};
        if (slot) read_mem(read_ptr(slot + 0x10), cmd, sizeof cmd - 1);
        size_t at = strlen(out);
        snprintf(out + at, len - at, "%s%s", k ? "|" : "", cmd);
    }
}
/* Start an animation command the way the game's own C++ callers do (0x1876efc, 0x1bc8dec): bool 0x4dc628(&req, 0). The
   request is {actor, name, slot, rate, -1, -1, 1}: the slot is an index into his animation slots (0x4dc628 writes the rate
   to [as+0x20] + slot * 0x48 + 0xd0 and starts the command there): 0 his face, 1 his body, 2 his skin colour. */
static int anim_command(uintptr_t actor, const char *name, int slot) {
    static const uint32_t w_play[] = {0xd10683ff, 0xa9157bfd, 0xf900b3fc, 0xa9175ff8, 0xa91857f6, 0xa9194ff4};
    bool (*play)(void *, int) = (bool (*)(void *, int))game_fn(0x4dc628, w_play, 6);
    if (!play || !anim_state(actor)) return -1;
    static const char *const names[] = {"PauseMenuWait", "UseItem", "FaceDefault"};   /* the game may keep the name pointer */
    static char other[64];
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(other);
#endif
    const char *held = NULL;
    for (unsigned k = 0; k < sizeof names / sizeof *names; k++) if (!strcmp(name, names[k])) held = names[k];
    if (!held) { snprintf(other, sizeof other, "%s", name); held = other; }
    struct { uintptr_t actor; const char *name; uint32_t slot; float rate, a, b; uint8_t on, f21, f22, pad[5]; void *tail; } req;
    _Static_assert(sizeof req == 0x30, "animation request is 0x30 bytes");
    memset(&req, 0, sizeof req);
    req.actor = actor; req.name = held; req.slot = (uint32_t)slot; req.rate = 1.0f; req.a = req.b = -1.0f; req.on = 1;
    return play(&req, 0);
}
static int pouch_anim(const char *name, int slot) {
    int started = 0;
    for (unsigned i = 0; i < stalker_count; i++) {
        if (!is_lonk_name(stalkers[i].name)) continue;
        uintptr_t actor = stalkers[i].actor;
        anim_log("pouch before", actor);
        int ok = anim_command(actor, name, slot);
        if (ok < 0) { lonk_plat_log("[survey] pouchanim: no animation chain or function mismatch, not calling\n"); continue; }
        lonk_plat_log("[survey] pouchanim: %s (slot %d) -> %d\n", name, slot, ok);
        anim_log("pouch after", actor);
        started += ok;
    }
    return started;
}
/* PouchPlayer's only full-body command is the menu's PauseMenuWait, an idle that picks Nml_Cold_Wait, Nml_Wait or
   Nml_Hot_Wait from the ASB blackboard float "Temperature" (<0, 0, >0) on every update. Lonk's RomFS mod (lonk/mod) points
   the cold and hot idles at Nml_Move_Walk and Nml_Move_Run, so the temperature becomes his gait. The blackboard is
   [as+0x40]; its vtable+0x38 sets a float by name, the way ExecutePouchPlayerSetASBBParameter (0x241cc08) does. */
enum { GAIT_IDLE, GAIT_WALK, GAIT_RUN, GAIT_DASH, GAIT_PARTY, GAIT_LOOK, GAIT_SURPRISE, GAIT_EAT, GAIT_MEAL, GAIT_YUCK, GAIT_JUMP,
       GAIT_FALL, GAIT_SULK, GAIT_LOOKUP, GAIT_EQUIP, GAIT_SWIM, GAIT_TREAD, GAIT_CLIMB, GAIT_GLIDE, GAIT_SWING, GAIT_SWIMDASH, GAIT_LOW, GAIT_CREEP, GAIT_SCURRY, GAIT_STEP,
       GAIT_LOCK, GAIT_ADVANCE, GAIT_RETREAT, GAIT_LEFT, GAIT_RIGHT, GAIT_HOP_L, GAIT_HOP_R, GAIT_FLIP, GAIT_FLIP_LAND, GAIT_HOP_F,
       GAIT_CUT1, GAIT_CUT2, GAIT_CUT3, GAIT_FINISH, GAIT_DASH_CUT, GAIT_JUMP_CUT, GAIT_CUT_LAND,
       GAIT_WINDUP, GAIT_WINDUP_L, GAIT_WINDUP_3, GAIT_CHARGE, GAIT_CHARGE_L, GAIT_SPIN, GAIT_SPIN_L,
       GAIT_CHARGE_FWD, GAIT_CHARGE_BACK, GAIT_CHARGE_LEFT, GAIT_CHARGE_RIGHT,
       GAIT_CHARGE_L_FWD, GAIT_CHARGE_L_BACK, GAIT_CHARGE_L_LEFT, GAIT_CHARGE_L_RIGHT,
       GAIT_HEAVY_WIND, GAIT_HEAVY_SPIN, GAIT_HEAVY_SLAM, GAIT_HEAVY_CUT, GAIT_HEAVY_FINISH,
       GAIT_HEAVY_DASH, GAIT_HEAVY_JUMP, GAIT_HEAVY_DROP, GAIT_HEAVY_LAND,
       GAIT_BOW_CARRY, GAIT_BOW_READY, GAIT_BOW_LOAD, GAIT_BOW_AIM, GAIT_BOW_SHOOT,
       GAIT_BOW_AIR_LOAD, GAIT_BOW_AIR_AIM, GAIT_BOW_AIR_SHOOT,
       GAIT_BLOCK, GAIT_SHIELD_HIT, GAIT_PARRY, GAIT_HURT, GAIT_BREAK, GAIT_SURF, GAITS };
#define GAIT_HOLD_DEFAULTS {0, 11, 12, 13, 14, 0, 0, 0, 0, 0, 15, 15, 0, 0, 0, 15, 15, 15, 15, 15, 15, 14, 14, 14, 14, \
    14, 14, 14, 14, 14, 14, 14, 14, 14, 14}
static const char *const gait_names[GAITS] = {"idle", "walk", "run", "dash", "party", "look around", "surprise", "eat", "meal", "yuck",
                                              "jump", "fall", "sulk", "look up", "draw", "swim", "tread water", "climb", "glide", "swing", "fast swim", "crouch", "sneak walk", "sneak run", "sneak hop",
                                              "lock", "advance", "retreat", "strafe left", "strafe right", "hop left", "hop right", "flip", "flip land", "hop forward",
                                              "cut 1", "cut 2", "cut 3", "finisher", "dash cut", "jump cut", "cut landing",
                                              "wind up", "wind up left", "wind up third", "charge", "charge left", "spin", "spin left",
                                              "charge advance", "charge retreat", "charge step left", "charge step right",
                                              "left charge advance", "left charge retreat", "left charge step left", "left charge step right",
                                              "heavy wind", "heavy spin", "heavy slam", "heavy cut", "heavy finish",
                                              "heavy dash", "heavy jump", "heavy drop", "heavy land",
                                              "bow carry", "bow ready", "bow load", "bow aim", "bow shoot",
                                              "air bow load", "air bow aim", "air bow shoot", "block", "shield hit", "parry", "hurt", "guard break", "surf"};
static int lonk_bow, bow_legs;
static float bow_clock_scale = 1.f;

static int bow_pose(const char *commands, int air) {
    const char *upper = strchr(commands, '|');
    if (!upper) return 0;
    upper++;
    size_t n = strcspn(upper, "|");
    int pose = n == 9 && !strncmp(upper, "BowReLoad", n) ? GAIT_BOW_LOAD :
               n == 9 && !strncmp(upper, "BowCharge", n) ? GAIT_BOW_AIM :
               n == 8 && !strncmp(upper, "BowShoot", n) ? GAIT_BOW_SHOOT : 0;
    return pose && air ? pose + GAIT_BOW_AIR_LOAD - GAIT_BOW_LOAD : pose;
}

/* The first two seconds of ChargeLSwordSpin are the draw-back and
   acceleration. The actor supplies the turn, even during the short loop. */
static int heavy_cut(const char *all, float dt) {
    static float held;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(held);
#endif
    static const char *const names[] = {"ChargeAttack", "CutS1", "CutSF", "CutDash", "CutJumpSt", "CutJumpEd", "CutJumpLand"};
    size_t len = strcspn(all, "|");
    if (len == 16 && !strncmp(all, "ChargeLSwordSpin", len)) {
        held += dt;
        return held > 2.001f ? GAIT_HEAVY_SPIN : GAIT_HEAVY_WIND;
    }
    held = 0;
    for (unsigned i = 0; i < sizeof names / sizeof *names; i++)
        if (strlen(names[i]) == len && !strncmp(all, names[i], len)) return GAIT_HEAVY_SLAM + i;
    return 0;
}

/* ChargeWait is the backswing on a tap too. The second and last
   cuts draw back to the left, the third has its own preparation. */
static int sword_cut(const char *all) {
    static const char *const names[] = {"CutS1", "CutS2", "CutS3", "CutSF", "CutDash", "CutJumpSt", "CutJumpLand"};
    static int last;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(last);
#endif
    size_t len = strcspn(all, "|");
    if (len == 10 && !strncmp(all, "ChargeWait", len)) {
        if (last == GAIT_CUT1 || last == GAIT_CUT3) last = GAIT_WINDUP_L;
        else if (last == GAIT_CUT2) last = GAIT_WINDUP_3;
        else if (last == GAIT_CHARGE_FWD || last == GAIT_CHARGE_L_FWD)
            last = last == GAIT_CHARGE_FWD ? GAIT_CHARGE : GAIT_CHARGE_L;
        else if (last < GAIT_WINDUP || last == GAIT_SPIN || last == GAIT_SPIN_L) last = GAIT_WINDUP;
        return last;
    }
    int left = last == GAIT_WINDUP_L || last == GAIT_CHARGE_L || last == GAIT_CHARGE_L_FWD;
    if (len == 10 && !strncmp(all, "ChargeMove", len))
        return last = left ? GAIT_CHARGE_L_FWD : GAIT_CHARGE_FWD;
    if (len == 12 && !strncmp(all, "ChargeAttack", len))
        return last = (left || last == GAIT_SPIN_L) ? GAIT_SPIN_L : GAIT_SPIN;
    if (len == 9 && !strncmp(all, "CutJumpEd", len)) return last = GAIT_JUMP_CUT;
    for (unsigned i = 0; i < sizeof names / sizeof *names; i++)
        if (strlen(names[i]) == len && !strncmp(all, names[i], len)) return last = GAIT_CUT1 + i;
    return last = 0;
}

static float lonk_winding, heavy_jump_rate;
static int lonk_body_emote;   /* his body slot is playing the UseItem command (an emote, his take-off) */
static KEEP int lonk_pose = -1, lonk_cling;   /* "survey lonk pose <swim|fastswim|tread|climb|cling|climbdown|climbleft|climbright|glide|swing|bowidle|bowwalk|bowair|off>": play that loop where he stands (cling: 1 hanging still, 2 to 4 down, left, right) */
static int lonk_pose_left;   /* (frames the pose has left) */
static int lonk_you_glide;   /* your body plays a glide (the paraglider) */
static int lonk_equip_clip;   /* the mod's draw/put away clip: 21 sword, 22 two-hander, 23 spear out; 24 two-hander, 25 spear, else sword away */
static int lonk_shield;   /* his shield is drawn, with or without a sword */
static int lonk_armed;   /* his weapons are out (twin_draw), and what kind: the mod's walk and run carry them (arms) */
static char lonk_arm_kind[8] = "Sword";
static int lonk_arm_blunt;
static int lonk_arm_fused;   /* copied spear attachment, otherwise IsAttachedWeapon for the armed idle's _Build clip */
/* You hit him (LONK_MAD): what he does about it once he's stepped back. "survey lonk hit [gift|eat|silly]" picks one. */
enum { MAD_GIFT, MAD_EAT, MAD_SILLY, MAD_KINDS };   /* one in three each (tested) */
static const char *const mad_names[MAD_KINDS] = {"gift", "eat", "silly"};
static int lonk_mad_force = -1;
/* Match guard playback to the displacement left after steering and braking.
   The selector's right axis is (-forward.z, forward.x). */
static float guard_stride(uint64_t frame, int *gait, float mx, float mz, float fx, float fz, float speed) {
    struct guard_motion *g=&guard_motion;
    float dt=lonk_dt, d=hypotf(mx,mz);
    if (*gait<GAIT_LOCK || *gait>GAIT_RIGHT || !lonk_twin || !lonk_armed || !lonk_shield ||
        lonk_bow || lonk_air || lonk_swim || lonk_climb || dry_weight<1 || surf.pose ||
        !(dt>.002f && dt<=.06f && d<2 && fabsf(hypotf(fx,fz)-1)<.01f)) {
        *g=(struct guard_motion){0};
        return speed;
    }
    if (g->frame+1!=frame) *g=(struct guard_motion){0};
    g->still=d<.001f || d<dt*.2f ? g->still+dt : 0;
    if (g->still>=.033f) *gait=GAIT_LOCK;
    float forward=(*gait==GAIT_ADVANCE)-(*gait==GAIT_RETREAT);
    float right=(*gait==GAIT_RIGHT)-(*gait==GAIT_LEFT);
    g->dx=forward*fx-right*fz; g->dz=forward*fz+right*fx;
    float v=fmaxf(0,(g->dx*mx+g->dz*mz)/dt);
    g->speed=g->gait!=*gait || v<=g->speed ? v : v+(g->speed-v)*expf(-dt/.045f);
    g->gait=*gait; g->frame=frame;
    return g->speed;
}
/* The v143 body slot blends joints before attachments, skinning and effects.
   The inner selector normally replaces the command fade with a zero-length
   cut on its first evaluation. Preserve that evaluation's fade only. */
struct pose_fade {
    float progress, curve, inverse_frames, weight;
    uint8_t flags;
};
static struct pose_edge {
    uintptr_t actor, slot;
    uint32_t id;
    unsigned teleports;
    uint64_t frame;
    int gait, restore, fading;
    float duration;
} edge;
static float glide_remaining;
static int glide_target;
static float pose_duration(int before,int after,float dt) {
    if (!(dt>.002f && dt<=.06f) || before==after || before<0 || surf.pose || lonk_swim ||
        dry_weight<1 || lonk_pose>=0 || lonk_dive || lonk_bow) return 0;
    if (after==GAIT_FINISH && before==GAIT_WINDUP_L && !lonk_air && lonk_armed && lonk_v<.3f) return 4.5f;
    if (after==GAIT_HEAVY_SLAM && before==GAIT_HEAVY_SPIN && !lonk_air && lonk_armed && lonk_v<.3f) return 6;
    if (lonk_armed || lonk_shield) return 0;
    if (after==GAIT_GLIDE && (before<=GAIT_DASH || before==GAIT_FALL || before==GAIT_JUMP)) return 10.5f;
    if (before==GAIT_GLIDE && after<=GAIT_DASH && glide_remaining>0)
        return fminf(10.5f,30*glide_remaining);
    if (before==GAIT_CLIMB && after<=GAIT_DASH && !lonk_air && !lonk_climb) return 5;
    if (before==GAIT_FALL && after<=GAIT_DASH && !lonk_air) return 4;
    return 0;
}
static int pose_read(uintptr_t slot,struct pose_fade *f) {
    return read_mem(slot+0x180,f,17) && f->progress>=0 && f->progress<=1 &&
           f->curve>=0 && f->curve<=1 && f->weight>=0 && f->weight<=1 &&
           f->inverse_frames>=0 && f->inverse_frames<=30;
}
static void pose_edge(uintptr_t actor,uintptr_t slot,uint64_t frame,int shown,int accepted) {
    uint32_t id=fuse_key(actor+0x390);
    uint8_t flags;
    uintptr_t as=anim_state(actor);
    if (!id || !slot || !as || read_ptr(slot+0x90)!=as || !read_mem(slot+0xc9,&flags,1)) {
        edge=(struct pose_edge){0};
        return;
    }
    int same=edge.actor==actor && edge.id==id && edge.slot==slot;
    if (same && edge.restore && (flags&16)) {
        flags&=~16;
        write_mem(slot+0xc9,&flags,1);
    }
    int valid=same && edge.frame+1==frame && edge.teleports==lonk_teleports && accepted;
    int before=valid ? edge.gait : -1;
    float prior=edge.duration;
    int continuing=before==shown && edge.fading && lonk_dt>.002f && lonk_dt<=.06f;
    float duration=pose_duration(before,shown,lonk_dt);
    int interrupt=same && edge.fading && !continuing && !duration && accepted;
    edge=(struct pose_edge){.actor=actor,.slot=slot,.id=id,.frame=frame,.teleports=lonk_teleports,
                            .gait=accepted?shown:-1};
    if (!duration && !interrupt && !continuing) return;
    struct pose_fade fade;
    if (!pose_read(slot,&fade)) return;
    if (continuing) {
        edge.fading=fade.progress<1;
        edge.duration=prior;
        return;
    }
    if (interrupt) {
        /* A new command owns its own fade. */
        if (shown<GAIT_HOP_L && shown!=GAIT_JUMP && shown!=GAIT_EQUIP && !lonk_body_emote && fade.progress<1 && fabsf(fade.inverse_frames*prior-1)<.001f) {
            fade=(struct pose_fade){1,1,0,1,fade.flags&~3};
            write_mem(slot+0x180,&fade,17);
        }
        return;
    }
    if (duration<=1 || (flags&16)) return;
    flags|=16;
    if (!write_mem(slot+0xc9,&flags,1)) return;
    edge.restore=1;
    fade=(struct pose_fade){0,0,1/duration,0,fade.flags|3};
    edge.fading=write_mem(slot+0x180,&fade,17);
    edge.duration=duration;
}
/* lonkmod63, selector 178. Zero keeps the normal branch. Idle already
   selects the same wait at 2003 and UseItem owns draw/put-away (23/25).
   3072 has zero frames and curves. Keep the animated squat, steps and hops. */
static float spear_pose_temp(int gait) {
    if (!lonk_armed || strcmp(lonk_arm_kind, "Spear")) return 0;
    switch (gait) {
    case GAIT_LOCK: return 3071;
    case GAIT_BLOCK: return 3073;
    case GAIT_SHIELD_HIT: return 3074;
    case GAIT_PARRY: return 3075;
    case GAIT_BREAK: return 3076;
    case GAIT_SWING: case GAIT_CUT1: case GAIT_HEAVY_CUT: return 3079;
    case GAIT_CUT2: return 3080;
    case GAIT_CUT3: case GAIT_FINISH: case GAIT_HEAVY_FINISH: return 3081;
    case GAIT_DASH_CUT: case GAIT_HEAVY_DASH: return 3082;
    case GAIT_JUMP_CUT: case GAIT_HEAVY_JUMP: case GAIT_HEAVY_DROP: return 3083;
    case GAIT_WINDUP: case GAIT_WINDUP_L: case GAIT_WINDUP_3: case GAIT_HEAVY_WIND: return 3084;
    /* ChargeWait starts in WINDUP. Finish the 30-frame draw before looping. */
    case GAIT_CHARGE: case GAIT_CHARGE_L: return lonk_winding >= 1.f ? 3085 : 3084;
    case GAIT_SPIN: case GAIT_SPIN_L: case GAIT_HEAVY_SPIN: case GAIT_HEAVY_SLAM: return 3086;
    default: return 0;
    }
}
/* The seat and its actor reference expire together on reload. */
struct pillion_state {
    int active, gear, curve, dismount;
    float pose;
    uintptr_t mount;
    uint32_t mount_id;
    float mount_prev[3], mount_vel[3];
    int has_prev, miss, drop;
    float dismount_left;
};
static struct pillion_state pillion;
static int pillion_riding(void) { return pillion.active; }

/* lonkmod63, selector 178. Keep hands-free no-rein riding on straight gallops
   so the passenger never crouches or reaches phantom reins into Link's back. */
static float pillion_pose_temp(int gear, int curve, int dismount) {
    if (dismount == 1) return 3099;  /* left */
    if (dismount == 2) return 3100;  /* right */
    if (dismount == 3) return 3101;  /* back */
    if (gear <= 0) return 3090;
    if (gear == 1) return 3091;
    if (gear == 2) return curve < 0 ? 3095 : curve > 0 ? 3096 : 3092;
    if (gear >= 3 && curve != 0) return curve < 0 ? 3097 : 3098;
    return 3092;
}
static void pouch_gait(int gait, float speed, uint64_t frame) {
    /* PauseMenuWait starts with a selector on the int HoldAnimationType; the mod points its cases 2 to 5 at the run, sprint,
       the cooking "great meal" celebration (his party) and his fall; 0 is the plain idle, which shivers, sweats or pants by
       itself where you are. Only that int: the game sets Temperature and Stamina every frame from where you are (the
       menu's ExecutePouchPlayerSetASBBParameter), and fighting it restarted his walk every few steps. It writes
       HoldAnimationType too (from the weapon in your hands, it seems), so ours goes in every frame, after the game's.
       Each move clip plays at Link's own rate for it, scaled by his speed. Blackboard setters by name: string +0x28,
       int +0x30, float +0x38, bool +0x40. */
    /* While seated the mount owns movement. Suppress UseItem, stride
       clocks and weapon layers, including on the way off the saddle. */
    int seated = pillion.active || pillion.dismount > 0;
    float prior_seat = pillion.pose;
    pillion.pose = seated ? pillion_pose_temp(pillion.gear, pillion.curve, pillion.dismount) : 0;
    if (seated) gait = GAIT_IDLE;
    /* (the mod's cases sit at 11 to 15: at 1 to 5 the menu's AI took them for a weapon in his hands and drew his sword) */
    static int hold[GAITS] = GAIT_HOLD_DEFAULTS;   /* (an emote: what's under it, the idle; the take-off: the fall after it) */
#ifdef LONK_TARGET_GUEST
    typedef int hold_table[GAITS];
    GUEST_CACHE_VAL(hold_table, hold, GAIT_HOLD_DEFAULTS);
#endif
#undef GAIT_HOLD_DEFAULTS
    /* (swimming, a fast swim, treading water, climbing, gliding and a sword swing sit under his fall in the mod, picked
       by four bools, below; with an older mod they're his fall) */
    /* Guard with the left arm alone, or both arms for sword and shield.
       A flip uses its own arm motion through take-off and recovery. */
    int spear = lonk_armed && !strcmp(lonk_arm_kind, "Spear");
    hold[GAIT_SWING] = spear ? 20 : 15;
    if (gait >= GAIT_LOCK) {
        int guard = !spear && gait < GAIT_CUT1 && lonk_twin && lonk_shield && gait != GAIT_FLIP && gait != GAIT_FLIP_LAND;
        hold[gait] = gait >= GAIT_BLOCK ? 20 : gait >= GAIT_BOW_AIR_LOAD ? 29 + gait - GAIT_BOW_AIR_LOAD : gait >= GAIT_BOW_CARRY ? 27 + gait - GAIT_BOW_CARRY :
                     gait >= GAIT_HEAVY_WIND ? 20 : gait >= GAIT_CHARGE_L_FWD ? 19 : gait >= GAIT_CHARGE_FWD ? 18 : guard ? (lonk_armed ? 17 : 16) : 14;
        /* Anchor thrusts and keep directional charge steps free of the
           sword-only upper layers on 18/19. */
        if (spear && gait >= GAIT_CUT1 && gait < GAIT_BOW_CARRY) hold[gait] = 20;
    }
    /* The running bow layer moves his root even if the legs are idle. */
    if (gait == GAIT_BOW_CARRY && bow_legs == GAIT_IDLE) hold[gait] = 33;
    hold[GAIT_EQUIP] = lonk_equip_clip;   /* drawing or putting away: which clip (the mod's selector under UseItem, 21 to 25) */
    /* Only the spin needs the traveling root. */
    hold[GAIT_SURF] = surf.pose!=BOARD_SPIN ? 20 : 14;
    /* The arm draw is a one-shot. Keep its progress through landing,
       then change just the arm layer before the 24-frame clip wraps. */
    static double draw_age;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(draw_age);
#endif
    int aiming = gait == GAIT_BOW_AIM || gait == GAIT_BOW_AIR_AIM;
    draw_age = aiming ? draw_age + fminf(lonk_dt_wall,1.f/15) : 0;
    if (draw_age >= .55f) hold[gait] = 32;
    /* The emotes and his take-off are the UseItem command, played in his body slot, its string picking the clip (the mod
       renamed some: look around, the take-off, a startle, a sulk, look up). They used to go through PauseMenuWait's case
       1, where the root's sync (which makes run and sprint flow into each other) started them wherever his loop was: an
       emote had to wait for his loop to come round (up to 40 frames, running on the spot), and the take-off, which can't
       wait, started at its end and sat in its last pose. As a command of its own, a clip starts at its first frame at
       once (traced: 0.7 of 29 frames), and when it's done the game fades him back to PauseMenuWait by itself (the ASB's
       UseItem -> PauseMenuWait transition, 10 frames), which is also how we know it's over. */
    /* (the meal's "EatCookingDish" is the mod's draw and put away now: a meal eats like a snack) */
    static const char *const use_item[GAITS] = {[GAIT_LOOK] = "EatCookingSkewer", [GAIT_EAT] = "EatFood", [GAIT_MEAL] = "EatFood", [GAIT_EQUIP] = "EatCookingDish",
        [GAIT_YUCK] = "EatBizarre", [GAIT_JUMP] = "EatTooHard", [GAIT_SURPRISE] = "Drink", [GAIT_SULK] = "UseFairy", [GAIT_LOOKUP] = "UseEnergyMaterial"};
    struct { const char *name; uint64_t zero; } h_key = {"HoldAnimationType", 0}, u_key = {"UseItem", 0};
    int waiting = 0;
    int requested_gait=gait;
    /* Lead the visual selector only. Keep the public gait and contact
       timing on the physical crossing, including the two-update lead. */
    if (gait==GAIT_GLIDE && glide_remaining>0 && glide_remaining<.36f &&
        edge.frame+1==frame && edge.teleports==lonk_teleports && lonk_pose<0 &&
        !lonk_armed && !lonk_shield && !lonk_bow && dry_weight==1) gait=glide_target;
    for (unsigned i = 0; i < stalker_count; i++) {
        if (!is_lonk_name(stalkers[i].name)) continue;
        uintptr_t actor = stalkers[i].actor, as = anim_state(actor), bb = as ? read_ptr(as + 0x40) : 0, vt = bb ? read_ptr(bb) : 0;
        uintptr_t set_int = vt ? read_ptr(vt + 0x30) : 0, set_float = vt ? read_ptr(vt + 0x38) : 0, set_bool = vt ? read_ptr(vt + 0x40) : 0;
        uintptr_t set_string = vt ? read_ptr(vt + 0x28) : 0;   /* the menu's node sets "Arrow" through it */
        int ok = 1;
        uintptr_t setters[4] = {set_int, set_float, set_bool, set_string};
        for (int k = 0; k < 4; k++) if (setters[k] < survey_main || setters[k] >= survey_main + 0x2bb9c00) ok = 0;
        if (!ok) {
            if (gait != lonk_gait) lonk_plat_log("[survey] gait: no blackboard setter (as=%#llx)\n", (unsigned long long)as);
            continue;
        }
        /* his body: the slot playing PauseMenuWait or UseItem (0 is his face, 2 his skin colour) */
        uint32_t slots = 0;
        read_mem(as + 0x18, &slots, 4);
        uintptr_t body = 0, table = read_ptr(as + 0x20);
        int body_slot = -1, emote_cmd = 0;
        for (uint32_t k = 0; k < slots && k < 8 && table && !body; k++) {
            uintptr_t slot = read_ptr(table + k * 0x48);
            char cmd[16] = {0};
            if (slot && read_mem(read_ptr(slot + 0x10), cmd, sizeof cmd - 1) && (!strcmp(cmd, "PauseMenuWait") || !strcmp(cmd, "UseItem"))) {
                body = slot; body_slot = (int)k; emote_cmd = !strcmp(cmd, "UseItem");
            }
        }
        if (!body) continue;
        int selected_hold = seated ? 14 : hold[gait];
        if (use_item[gait]) {
            /* an emote: a new one starts its own clip (the same one again too: from one emote to the next) */
            if (gait != lonk_gait) {
                ((void (*)(uintptr_t, const void *, const char *))set_string)(bb, &u_key, use_item[gait]);
                ((void (*)(uintptr_t, const void *, int))set_int)(bb, &h_key, hold[gait]);   /* (before: the draw clip's pick) */
                if (anim_command(actor, "UseItem", body_slot) > 0) emote_cmd = 1;
            }
        } else if (emote_cmd) {   /* back from an emote before its clip was done (a landing, a mood that can't wait) */
            ((void (*)(uintptr_t, const void *, int))set_int)(bb, &h_key, selected_hold);
            if (anim_command(actor, "PauseMenuWait", body_slot) > 0) emote_cmd = 0;
        }
        /* the party is still PauseMenuWait's case 4, under the root's sync: it waits for his loop to come round (writing
           the gait he has meanwhile, or the game's HoldAnimationType gets in) */
        static unsigned waited;
#ifdef LONK_TARGET_GUEST
        GUEST_CACHE(waited);
#endif
        if (gait != GAIT_PARTY || gait == lonk_gait) waited = 0;
        else if (lonk_gait != GAIT_PARTY && !emote_cmd) {
            float phase = 0;
            read_mem(body + 0x1e0, &phase, sizeof phase);
            if (phase > 0.06f && phase < 0.995f && ++waited < 40) {
                if (lonk_gait >= 0) ((void (*)(uintptr_t, const void *, int))set_int)(bb, &h_key, hold[lonk_gait]);
                waiting = 1;
            }
        }
        if (!waiting) ((void (*)(uintptr_t, const void *, int))set_int)(bb, &h_key, selected_hold);
        /* weapons out: the mod's walk and run play the weapon's arms (a bool selector on IsAttachedWeapon, then its kind in
           the string "Arrow", which the menu only uses for the bow) */
        struct { const char *name; uint64_t zero; } a_key = {"IsAttachedWeapon", 0}, k_key = {"Arrow", 0};
        /* (under his fall, the mod's loops: WeaponFire alone swims, with WeaponGuardEnhance glides (those two without the
           mod's root blender); WeaponGuardEnhance alone treads water, ShieldEquip alone climbs, both a sword swing; written
           for every use of case 15, and put back once after a loop. IsAttachedWeapon was "a loop" too, but it also puts the weapon arms
           on him: every loop came with his arms holding a bow, seen) */
        /* (the gait that's showing: while the switch waits for his loop to wrap, his idle branch is still on, and it reads
           the same three bools for the menu's weapon and shield poses) */
        int on = waiting && lonk_gait >= 0 ? lonk_gait : gait, loop = on >= GAIT_SWIM && on <= GAIT_SWIMDASH;
        static int was_loop;
#ifdef LONK_TARGET_GUEST
        GUEST_CACHE(was_loop);
#endif
        ((void (*)(uintptr_t, const void *, bool))set_bool)(bb, &a_key, !seated && !loop && lonk_armed != 0 && hold[on] != 15);
        if (seated) {
            struct { const char *name; uint64_t zero; } t_key = {"Temperature", 0};
            ((void (*)(uintptr_t, const void *, float))set_float)(bb, &t_key, pillion.pose);
            /* Start fresh on first mount (avoids standing->seated root dip) and on dismount. */
            if (((pillion.active && prior_seat == 0) ||
                 (pillion.dismount > 0 && pillion.pose != prior_seat)) && !emote_cmd) {
                anim_command(actor, "Lift", body_slot);
                anim_command(actor, "PauseMenuWait", body_slot);
            }
        }
        /* standing with it out: Link's own armed arm poses (lonkmod39: the idle's first node, once the menu's bool selector
           on "Carrying", reads IsAttachedWeapon above, true -> a float selector on Temperature: 2001 sword, 2002 two-hander,
           2003 spear, +10 fused -> A_Pose_*_Wait). The menu's idle held his sword 30 deg off in his hand and his hand ~50
           deg off yours (measured: lens grip). (lonkmod38 named clips that don't exist, "Sword_Wait": he played nothing and
           froze in his last pose, mid-stride after a walk, the menu's hand after an emote.) The kind goes in Temperature
           only while he stands or emotes: walking, it's the slope */
        if (!seated && !loop && lonk_armed != 0 && (on == GAIT_IDLE || use_item[on])) {
            struct { const char *name; uint64_t zero; } t_key = {"Temperature", 0};
            int kind = !strcmp(lonk_arm_kind, "Lsword") ? 2 : !strcmp(lonk_arm_kind, "Spear") ? 3 : 1;
            ((void (*)(uintptr_t, const void *, float))set_float)(bb, &t_key, 2000.0f + kind + (lonk_arm_fused && kind != 3 ? 10.0f : 0.0f));
        }
        /* Case 14 also holds sneaking and lock-on poses. Reset the selector for a
           celebration even when he was crouching on the previous frame. */
        float spear_pose = spear_pose_temp(on);
        if (!seated && (on >= GAIT_LOW || on == GAIT_PARTY || spear_pose)) {
            struct { const char *name; uint64_t zero; } key = {"Temperature", 0};
            float pose = on == GAIT_PARTY ? 0.f : 3000.f + on - GAIT_LOW;
            if (on == GAIT_SURF) pose = surf.pose;
            else if (on >= GAIT_BLOCK) pose = 3051.f + on - GAIT_BLOCK;
            else if (on >= GAIT_BOW_AIR_LOAD) pose = 3047.f;
            else if (on >= GAIT_BOW_CARRY) pose = bow_legs >= GAIT_LOCK ? 3004.f + bow_legs - GAIT_LOCK : 3048.f + bow_legs;
            else if (on >= GAIT_HEAVY_WIND) pose = 3036.f + on - GAIT_HEAVY_WIND;
            else if (on >= GAIT_CHARGE) pose = 3028.f + on - GAIT_CHARGE - (on >= GAIT_CHARGE_L_FWD ? 4 : 0);
            if (lonk_arm_blunt && on >= GAIT_CUT1 && on <= GAIT_FINISH)
                pose = 3024.f + on - GAIT_CUT1;
            if (spear_pose) pose = spear_pose;
            ((void (*)(uintptr_t, const void *, float))set_float)(bb, &key, pose);
            static int last_board;
#ifdef LONK_TARGET_GUEST
            GUEST_CACHE(last_board);
#endif
            int fresh_board=on==GAIT_SURF && surf.pose!=last_board;
            last_board=on==GAIT_SURF?surf.pose:0;
            /* Wind-up/charge and jump/drop share a clip. A separate
               strike still restarts, even if it reuses the finisher. */
            int continuing = spear && ((on == GAIT_HEAVY_DROP && lonk_gait == GAIT_HEAVY_JUMP) ||
                ((on == GAIT_CHARGE || on == GAIT_CHARGE_L) && lonk_gait >= GAIT_WINDUP && lonk_gait <= GAIT_WINDUP_3));
            if ((on == GAIT_STEP || on >= GAIT_HOP_L || (spear && on == GAIT_SWING)) &&
                (lonk_gait != on || fresh_board) && !continuing && !emote_cmd &&
                !(aiming && (lonk_gait == GAIT_BOW_AIR_AIM || lonk_gait == GAIT_BOW_AIM))) {
                /* Keep the fade into the backswing. It lasts longer than
                   the strike, so restart the hit via Lift without it. */
                /* The finisher starts low and turns before impact.
                   Blend into that crouch instead of snapping down. */
                int strike = (on >= GAIT_CUT1 && on <= GAIT_CUT3) || on == GAIT_DASH_CUT ||
                             on == GAIT_HEAVY_CUT || on == GAIT_HEAVY_DASH || on == GAIT_HEAVY_SPIN || on == GAIT_BOW_SHOOT || on == GAIT_BOW_AIR_SHOOT;
                anim_command(actor, strike ? "Lift" : "UseItem", body_slot);
                anim_command(actor, "PauseMenuWait", body_slot);
            }
        }
        /* The spar clip can park at phase 1 indefinitely while its command
           clock keeps advancing. Give him a recovery beat, then restart
           the actual clip so the next hit follows a visible backswing. */
        static float spar_end;
#ifdef LONK_TARGET_GUEST
        GUEST_CACHE(spar_end);
#endif
        float phase;
        if (on == GAIT_SWING && lonk_gait == on && !emote_cmd &&
            read_mem(body+0x1e0,&phase,4) && phase >= .999f && phase <= 1) {
            spar_end += lonk_dt;
            if (spar_end >= .3f) {
                anim_command(actor,"Lift",body_slot);
                anim_command(actor,"PauseMenuWait",body_slot);
                spar_end = 0;
            }
        } else spar_end = 0;
        if (!seated && lonk_gait==GAIT_SURF && on<=GAIT_DASH && !emote_cmd) {
            anim_command(actor,"UseItem",body_slot);
            anim_command(actor,"PauseMenuWait",body_slot);
        }
        int fire_now = 0;   /* (WeaponFire this frame: round the root's blender, lonkmod41 reads "Burning" for that, below) */
        /* Jump also selects case 15 under UseItem. Until his first real climb the menu's ShieldEquip
           could select a wall hang during an ordinary fall. Set all three selectors even for a plain fall. */
        if (on == GAIT_JUMP || on == GAIT_FALL || loop || was_loop) {
            struct { const char *name; uint64_t zero; } g_key = {"WeaponGuardEnhance", 0}, s_key = {"ShieldEquip", 0}, f_key = {"WeaponFire", 0};
            int swims = loop && (on == GAIT_SWIM || on == GAIT_SWIMDASH);
            /* climbing: which way, by Temperature (the mod's 1001 up, 1002 down, 1003 left, anything else hanging still) and
               right by all three bools (the selector had room for four). Posed: up, or hanging still to cling */
            static const int posed[5] = {CLIMB_UP, CLIMB_STILL, CLIMB_DOWN, CLIMB_LEFT, CLIMB_RIGHT};
            int climbs = loop && on == GAIT_CLIMB, way = lonk_climb == 2 ? CLIMB_UP : lonk_climb ? lonk_climb_clip : posed[lonk_cling >= 0 && lonk_cling < 5 ? lonk_cling : 0];
            int right = climbs && way == CLIMB_RIGHT;
            ((void (*)(uintptr_t, const void *, bool))set_bool)(bb, &g_key, right || (loop && (on == GAIT_TREAD || on == GAIT_GLIDE || on == GAIT_SWING)));
            ((void (*)(uintptr_t, const void *, bool))set_bool)(bb, &s_key, loop && (on == GAIT_CLIMB || on == GAIT_SWING));
            fire_now = right || swims || (loop && on == GAIT_GLIDE) || (climbs && !lonk_climb_upright);
            ((void (*)(uintptr_t, const void *, bool))set_bool)(bb, &f_key, fire_now);   /* (climbing: round the root's blender, to the mod's that holds his Root alone) */
            if (climbs) {
                struct { const char *name; uint64_t zero; } t_key = {"Temperature", 0};
                ((void (*)(uintptr_t, const void *, float))set_float)(bb, &t_key, lonk_climb == 2 ? 1004.0f : climb_jump_t >= 0 ? 1005.0f : way == CLIMB_UP ? 1001.0f : way == CLIMB_DOWN ? 1002.0f :
                                                                       way == CLIMB_LEFT ? 1003.0f : 1000.0f);   /* (1004: over the top, Link's pull-up, lonkmod33 on) */
            }
            /* the pull-up and the climb jump from their first frame: a clip plays at its command's clock, which ran on from
               his climb (it started halfway, or near its end and held: "sometimes he plays it, sometimes not", the user).
               The same command again did nothing, nor writing his slot's clock (+0xf8 the frame, +0x1e0 that over the
               clip's length: the game works them out again); another command and back in the same frame starts it over */
            static int was_fresh;
#ifdef LONK_TARGET_GUEST
            GUEST_CACHE(was_fresh);
#endif
            int fresh_clip = climbs && (lonk_climb == 2 || climb_jump_t >= 0);
            if (fresh_clip && !was_fresh && !emote_cmd) {
                float before = -1;
                read_mem(body + 0x1e0, &before, 4);
                int u = anim_command(actor, "UseItem", body_slot), w = anim_command(actor, "PauseMenuWait", body_slot);
                if (u <= 0 || w <= 0) lonk_say("[survey] lonk: his clip didn't start over (it was at %.2f; %d %d)\n", before, u, w);
            }
            was_fresh = fresh_clip;
        }
        /* "Burning" (lonkmod41): round the root's blender (his whole tree without the standing root bones over it): wherever
           WeaponFire is (swims, glides, climbs) and his high dive, which under his fall plays Link's Swim_Dive_St, from its
           first frame (a new clip starts wherever his command's clock is: started over, as the climbs' fresh clips). Under
           the blender the dive played upright: arms ahead, legs straight, head over his waist all the way (the clip tips
           him over in its root bones; your own went 0.48 m head below waist, measured, 2026-11-07) */
        {
            struct { const char *name; uint64_t zero; } d_key = {"Burning", 0};
            int dives = lonk_dive && on == GAIT_FALL;
            static int was_dive;
#ifdef LONK_TARGET_GUEST
            GUEST_CACHE(was_dive);
#endif
            /* Guard poses already anchor the root. Nesting them under the
               standing blender brings back a metre of travel per stride. */
            int guarded = (hold[on] >= 16 && hold[on] <= 19) || (spear && hold[on] == 20);
            ((void (*)(uintptr_t, const void *, bool))set_bool)(bb, &d_key, seated || dives || fire_now || on == GAIT_FLIP || on == GAIT_FINISH || on == GAIT_CUT_LAND || on >= GAIT_CHARGE ||
                (on >= GAIT_WINDUP && on < GAIT_CHARGE && lonk_winding >= .18f) || guarded);
            if (dives && !was_dive && !emote_cmd) { anim_command(actor, "UseItem", body_slot); anim_command(actor, "PauseMenuWait", body_slot); }
            was_dive = dives;
        }
        was_loop = loop;
        if (!loop && (on == GAIT_WALK || on == GAIT_RUN)) {   /* (walking or running: the slope, for the mod's blend into Link's up and down 45-degree clips) */
            struct { const char *name; uint64_t zero; } t_key = {"Temperature", 0};
            ((void (*)(uintptr_t, const void *, float))set_float)(bb, &t_key, isfinite(lonk_grade_force) ? lonk_grade_force : lonk_grade);
        }
        ((void (*)(uintptr_t, const void *, const char *))set_string)(bb, &k_key, lonk_arm_kind);
        if (requested_gait != lonk_gait && !waiting) lonk_plat_log("[survey] gait: %s\n", gait_names[requested_gait]);
        /* the rate Link's own tree plays them at (its frame controllers: walk 0.9, run 1.5, sprint 1.75), scaled by how fast he goes
           against Link's own speeds; matching his steps to the ground instead came out at 1.1 to 1.2, which looked a bit
           slow. Everything else at 1, as in the Player's tree (the take-off too: Nml_Wait_Jump has no frame controller) */
        int shown = waiting ? lonk_gait : gait;
        int pace = shown == GAIT_BOW_CARRY ? bow_legs : shown;
        int moving = !emote_cmd && pace >= GAIT_WALK && pace <= GAIT_DASH;
        /* on the wall: his climb as fast as he goes that way (half at least), hanging still at Link's own rate */
        float climb_rate = climb_jump_t >= 0 ? 1.0f : lonk_climb == 1 && lonk_climb_clip != CLIMB_STILL ? fmaxf(lonk_climb_speed / 1.2f, 0.5f) : 1.0f;
        float rate = shown == GAIT_SWIM ? fminf(fmaxf(speed / 2.5f, 0.8f), 2.0f) : !moving ? (shown == GAIT_CLIMB ? climb_rate : 1.0f) : pace == GAIT_WALK ? fminf(fmaxf(0.9f * speed / LONK_WALK, 0.5f), 2.0f) :
                     fminf(fmaxf(pace == GAIT_DASH ? 1.75f * speed / LONK_SPRINT : 1.5f * speed / LONK_RUN, 1.0f), 2.5f);   /* never slow motion */
        /* Same clip, different clocks: in two paired dives his head passed waist
           height at 0.62 s, the player's at 0.34 s. Only accelerate the dive. */
        if (aiming && hold[gait] != 32) rate = 1.25f;
        /* Bullet time slows his entire body slot, but the player's bow
           still draws in real time. Correct only active air shots. */
        if (shown >= GAIT_BOW_AIR_LOAD && shown < GAIT_BLOCK) rate *= bow_clock_scale;
        if (shown == GAIT_SURF && (surf.pose==BOARD_ON || surf.pose==BOARD_MOVING)) rate=.80f;
        /* Keep the hand sweep on dismount below the follow transition speed. */
        if (shown == GAIT_SURF && surf.pose==BOARD_OFF) rate=.85f;
        if (shown == GAIT_FLIP) rate = 1.6f;
        if (shown >= GAIT_WINDUP && shown < GAIT_CHARGE && lonk_winding < .16f) rate = 2.f;
        if (shown >= GAIT_CHARGE_FWD && shown < GAIT_HEAVY_WIND) rate = fminf(1.6f, fmaxf(.65f, speed / 1.7f));
        if (shown == GAIT_HEAVY_JUMP) rate = heavy_jump_rate;
        if (shown == GAIT_CUT1) rate = 1.15f;
        /* His first visible sample comes after two advances. Preserve
           the overhead pose before the fast downward sweep. */
        if (((shown >= GAIT_CUT1 && shown <= GAIT_FINISH) || shown == GAIT_DASH_CUT ||
             shown == GAIT_HEAVY_CUT || shown == GAIT_HEAVY_DASH) && shown != lonk_gait) rate = .15f;
        /* At rate 1 the forward stride covers about 3.8 m/s. His shorter
           backward and sideways steps only cover about 2.2 m/s. */
        int stride = shown == GAIT_BOW_AIM && hold[gait] == 32 ? bow_legs : shown;
        if (stride >= GAIT_ADVANCE && stride <= GAIT_RIGHT) {
            float stride_speed = stride == GAIT_ADVANCE ? 3.8f : stride == GAIT_RETREAT ? 2.3f : 2.2f;
            rate = fminf(1.85f, fmaxf(.45f, speed / stride_speed));
            if (lonk_pose == GAIT_BOW_AIM && shown == GAIT_BOW_AIM) rate = 1.45f;
        }
        if (shown == GAIT_CREEP) rate = fminf(1.3f, fmaxf(0.5f, speed * 0.8f / 1.5f));
        if (shown == GAIT_SCURRY) rate = fminf(1.6f, fmaxf(0.7f, speed / 3.0f));
        if (shown == GAIT_FALL && lonk_dive) rate = 1.85f;
        if (pillion.active && !pillion.dismount && pillion.gear >= 3 && !pillion.curve)
            rate = pillion.gear >= 4 ? 1.40f : 1.20f;
#ifdef LONK_TARGET_GUEST
        if (!write_mem(body + 0xd0, &rate, sizeof rate)) return;
#else
        memcpy((void *)(body + 0xd0), &rate, sizeof rate);
#endif
        pose_edge(actor,body,frame,shown,!waiting && (!emote_cmd || shown==GAIT_JUMP));
        lonk_rate = rate;
        lonk_body = body; lonk_body_emote = emote_cmd;
    }
    if (!waiting) lonk_gait = requested_gait;
}
