/* Game functions found statically (1.4.3 only), each called only when its first words match. */
static void *game_fn(uintptr_t off, const uint32_t *words, size_t n) {
#ifdef LONK_TARGET_GUEST
    uint32_t entry[32];
    if (n > sizeof entry / sizeof *entry || off > guest_text_end || n * 4 > guest_text_end - off ||
        !read_mem(survey_main + off, entry, n * 4) || memcmp(entry, words, n * 4)) return NULL;
    return (void *)(survey_main + off);
#else
    return memcmp((const void *)(survey_main + off), words, n * 4) ? NULL : (void *)(survey_main + off);
#endif
}
/* The terrain heightmap query behind the AI node QueryTerrainGetGroundHeight (main+0x272350c): T = [main+0x3add550],
   scene = 0x2b7332c(T, pos, 1, 0, 300), 0x5db4c0(&height, xz, scene, -1, 0, 1, 0) answers 1 or 2. No buildings or sky islands. */
static int terrain_height(float x, float z, float probe_y, float *out) {
    static const uint32_t w_scene[] = {0xf0007b08, 0x9133c108, 0xf9400108, 0xb4000da8, 0xd10283ff};
    static const uint32_t w_height[] = {0xb40055a2, 0xf940044b, 0xb400556b, 0xd10283ff, 0xa9057bfd};
    static void *(*scene_fn)(void *, const float *, int, int, float);
    static int (*height_fn)(float *, const float *, void *, int, int, int, int);
    static int checked;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(checked); GUEST_CACHE(scene_fn); GUEST_CACHE(height_fn);
#endif
    if (!checked) {
        checked = 1;
        scene_fn = (void *(*)(void *, const float *, int, int, float))game_fn(0x2b7332c, w_scene, 5);
        height_fn = (int (*)(float *, const float *, void *, int, int, int, int))game_fn(0x5db4c0, w_height, 5);
        lonk_plat_log("[survey] terrain query: scene %s, height %s\n", scene_fn ? "ok" : "MISMATCH", height_fn ? "ok" : "MISMATCH");
    }
    void *t = (void *)read_ptr(survey_main + 0x3add550);
    if (!scene_fn || !height_fn || !t) return 0;
    float pos[3] = {x, probe_y, z}, xz[2] = {x, z}, h = NAN;
    void *scene = scene_fn(t, pos, 1, 0, 300.0f);
    if (!scene) return 0;
    int r = height_fn(&h, xz, scene, -1, 0, 1, 0);
    if ((r != 1 && r != 2) || !isfinite(h)) return 0;
    *out = h;
    return 1;
}
/* A physics raycast, set up the way the AI node QueryCheckCliffRayCast (0x260b30c) builds one on its stack: a 0x178-byte
   query, vtable [main+0x395d990]+0x10, start at +0x08, end at +0x14, fraction -1 at +0x3c, a collision filter at +0x128
   (vtable [main+0x3988178]+0x10, layers 0xfffcffff00000011) pointed to by +0x60; bool 0x1952a4(&query, 0) casts it and
   leaves the hit position at +0x24. Unlike the terrain query it sees sky islands, buildings, bridges and rocks. */
static uint64_t ray_layers = 0xfffcffff00000001ull;   /* the cliff-check node's filter minus bit 4, which also hits big invisible volumes (the Temple of Time hall has a 15 m one he climbed); "survey raylayers <hex>" tries others */
static uint8_t *ray_last;
static int ray_cast(const float start[3], const float end[3], float hit[3], float normal[3]) {
    static const uint32_t w_cast[] = {0x39446008, 0x37184b08, 0xa9ba7bfd, 0xa9016ffc, 0x910003fd, 0xa90267fa};
    static int checked, ok;
    static bool (*cast)(void *, int);
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(checked); GUEST_CACHE(ok); GUEST_CACHE(cast);
#endif
    if (!checked) {
        checked = 1;
        cast = (bool (*)(void *, int))game_fn(0x1952a4, w_cast, 6);
        ok = cast && read_ptr(survey_main + 0x395d990) == survey_main + 0x361da10 && read_ptr(survey_main + 0x3988178) == survey_main + 0x3929490;
        lonk_plat_log("[survey] raycast: %s\n", ok ? "ok" : "MISMATCH");
    }
    if (!ok) return 0;
    static _Alignas(16) uint8_t q[0x200];   /* static: "survey height" logs the last hit */
    GUEST_CACHE(q);
    memset(q, 0, sizeof q);
    uintptr_t vt = survey_main + 0x361da10 + 0x10, filter = (uintptr_t)(q + 0x128), filter_vt = survey_main + 0x3929490 + 0x10;
    float fraction = -1;
    uint32_t one = 1;
    uint64_t layers = ray_layers, low = 0xffffffffull, all = ~0ull, one64 = 1;
    memcpy(q, &vt, 8); memcpy(q + 0x08, start, 12); memcpy(q + 0x14, end, 12); memcpy(q + 0x3c, &fraction, 4);
    memcpy(q + 0x60, &filter, 8); memcpy(q + 0x90, &one, 4); memcpy(q + 0x114, &one, 4);
    memcpy(q + 0x128, &filter_vt, 8); memcpy(q + 0x130, &layers, 8); memcpy(q + 0x138, &low, 8); memcpy(q + 0x140, &all, 8);
    memcpy(q + 0x150, &one64, 8);
    ray_last = q;
    if (!cast(q, 0)) return 0;
    memcpy(hit, q + 0x24, 12);
    if (normal) memcpy(normal, q + 0x30, 12);
    for (int k = 0; k < 3; k++) if (!isfinite(hit[k]) || (normal && (!isfinite(normal[k]) || fabsf(normal[k]) > 1.01f))) return 0;
    return 1;
}
/* Water's surface straight down (x, z) from top to bottom, 0 if no water: the game's QueryPhysicsRaycastWaterSurfaceIn-
   DownwardFromPosition (0x26f144c) is the same cast with the filter's layer word made by 0xb693dc for collision layer
   0x26: the u32 at [[[[main+0x395dac0]]+0x18]+0x48] + 0x26*4 in the high half, 0x11 in the low, minus the 0xfffc bits as
   ever; a hit is water when its layer (q+0x48) is 0x26 to 0x2b. */
static uint32_t water_last_word;
static int water_last_layer;   /* (what the last look hit: -1 nothing, else its layer) */
static int water_surface(float x, float z, float top, float bottom, float *out) {
    uintptr_t g = read_ptr(survey_main + 0x395dac0), t = g ? read_ptr(g) : 0;   /* (a GOT slot: twice) */
    uintptr_t u = t ? read_ptr(t + 0x18) : 0, table = u ? read_ptr(u + 0x48) : 0;
    uint32_t word = 0;
    if (!table || !read_mem(table + 0x26 * 4, &word, 4)) return 0;
    uint64_t keep = ray_layers;
    ray_layers = ((uint64_t)word << 32 | 0x11) & 0xfffcffffffffffffull;
    float start[3] = {x, top, z}, end[3] = {x, bottom, z}, hit[3];
    int got = ray_cast(start, end, hit, NULL);
    ray_layers = keep;
    uint32_t layer = 0;
    if (got && ray_last) read_mem((uintptr_t)(ray_last + 0x48), &layer, 4);
    water_last_word = word; water_last_layer = got ? (int)layer : -1;
    if (!got || layer - 0x26u >= 6) return 0;
    *out = hit[1];
    return 1;
}
/* The actor a ray hit, if it hit one: the hit body is at q+0x170, its ActorLink at [body+0x110]+0x18 (a {?, object, id}
   link: the actor is [object+0x40] while [object+0x48] still holds the id). The game's QueryPhysicsRaycastIsHitDynamicActor
   (0x26f0448) reads it the same way, through 0x1cf46d4 and 0x5fe3b0. */
static uintptr_t ray_hit_actor(void) {
    uintptr_t body = ray_last ? read_ptr((uintptr_t)(ray_last + 0x170)) : 0, holder = body ? read_ptr(body + 0x110) : 0;
    if (!holder) return 0;
    uintptr_t link = holder + 0x18, object = read_ptr(link + 8);
    uint32_t id = 0, now = 0;
    if (!object || !read_mem(link + 0x10, &id, 4) || id == 0xffffffffu || !read_mem(object + 0x48, &now, 4) || now != id) return 0;
    return read_ptr(object + 0x40);
}
/* The floor straight down from top to bottom, and how flat it is (up: the normal's y, 1 = flat, 0 = a wall) */
static int ray_floor(float x, float z, float top, float bottom, float *out, float *up) {
    float start[3] = {x, top, z}, end[3] = {x, bottom, z}, hit[3], normal[3];
    /* a hit right at the start means the ray began inside something (a pillar, a mound): that's not a floor */
    if (!ray_cast(start, end, hit, normal) || hit[1] > top - 0.02f || hit[1] < bottom - 0.01f) return 0;
    float nl = sqrtf(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
    *out = hit[1];
    if (up) *up = nl > 0.5f && nl < 1.5f ? normal[1] / nl : 1;
    return 1;
}
static int ray_height(float x, float z, float top, float bottom, float *out) { return ray_floor(x, z, top, bottom, out, NULL); }
static int walkable_n(const float n[3]) {   /* (a hit's normal: ground he can walk up, up to 53 degrees) */
    float nl = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    return nl > 0.5f && nl < 1.5f && n[1] / nl > 0.6f;
}
/* Something in the way, knee high, within <reach> m along (dx, dz)? A walkable slope (normal pointing up) doesn't count. */
static int ray_blocked(const float at[3], float dx, float dz, float reach) {
    float start[3] = {at[0], at[1] + 0.6f, at[2]}, end[3] = {at[0] + dx * reach, at[1] + 0.6f, at[2] + dz * reach}, hit[3], normal[3];
    /* chest high too: a wall that leans out at the bottom reads as a walkable slope at the knee, and he walked into it */
    float chest[3] = {at[0], at[1] + 1.3f, at[2]}, chest_end[3] = {at[0] + dx * reach, at[1] + 1.3f, at[2] + dz * reach};
    /* (but not ground he could walk on: running up a 50-degree slope, it reaches chest height within the metre, and a
       one-frame "blocked" swerved him 40 degrees and back: the user saw him flicker left and right on steep slopes;
       a leaning slab's underside faces sideways or down, it still counts) */
    if (lonk_sneak) chest[1] = chest_end[1] = at[1] + (step_age > 0 ? 1.37f : 1.08f);
    if (ray_cast(chest, chest_end, hit, normal) && !walkable_n(normal)) return 1;
    /* and head high: under a leaning slab the rock reaches his head before his chest, and he walked in under it to the
       shoulders and stood there (seen, 2026-11-06) */
    float head[3] = {at[0], at[1] + 1.75f, at[2]}, head_end[3] = {at[0] + dx * reach, at[1] + 1.75f, at[2] + dz * reach};
    if (!lonk_sneak && ray_cast(head, head_end, hit, normal) && !walkable_n(normal)) return 1;
    if (!ray_cast(start, end, hit, normal)) return 0;
    float nl = sqrtf(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
    if (nl > 0.5f && nl < 1.5f && normal[1] / nl > 0.6f) return 0;   /* (0.6 = his walk's own limit for steep, 53 degrees: at 0.65 bumpy 45-degree ground flipped walkable/not frame to frame) */
    /* a stair: what he hit has its top a step above his knee, rising gently from his feet. Going up stairs the knee ray
       hit the steps a metre ahead as walls and he swerved out and back every few frames (tested) */
    float d = hypotf(hit[0] - at[0], hit[2] - at[2]), h;
    if (ray_height(hit[0] + dx * 0.2f, hit[2] + dz * 0.2f, at[1] + 0.95f, at[1] + 0.6f, &h) && h - at[1] < 0.7f * (d + 0.2f) + 0.2f) return 0;
    return 1;
}
/* A ledge 0.8 m along (dx, dz): no floor from a step above his feet to 2.5 m below them (a wall too tall to step onto reads
   the same, but the knee-high probe usually sees that first). */
static int ray_ledge(const float at[3], float dx, float dz) {
    float h;
    /* (from 1.7 m up: from 0.7 m, going up a slope over 41 degrees the ground 0.8 m ahead was above the ray's start, it
       found no floor, "a ledge", and he swerved every 3 frames running uphill: the shake meter's sideways jerks) */
    return !ray_height(at[0] + dx * 0.8f, at[2] + dz * 0.8f, at[1] + (lonk_sneak ? 0.8f : 1.7f), at[1] - 2.5f, &h);
}
/* you're swimming: under the water's surface with no floor at your feet (on a lily pad your weight sinks, you stand in the
   water on it: that's standing, the user's photo) */
static int you_swimming(const float p[3]) {
    float surf, h;
    if (!water_surface(p[0], p[2], p[1] + 3, p[1] - 1, &surf) || p[1] > surf - 0.3f) return 0;
    return !ray_height(p[0], p[2], p[1] + 0.5f, p[1] - 0.4f, &h);
}
static int lonk_drop_ok;   /* following you down: ledges don't stop him (he falls off them), walls still do */
/* (swimming, a drop doesn't count: raised to tread water at the surface, the pond floor was a cliff every way, and he was
   boxed in, seen) */
static int way_blocked(const float at[3], float dx, float dz) { return ray_blocked(at, dx, dz, 1.0f) || (!lonk_drop_ok && !lonk_swim && ray_ledge(at, dx, dz)); }
/* How far he can go from <at> along (dx, dz), up to <reach> m: until something knee high is in the way (a walkable slope
   doesn't count) or there's no floor within a step above to 2.5 m below, checked every metre. */
static float path_free(const float at[3], float dx, float dz, float reach) {
    float start[3] = {at[0], at[1] + 0.6f, at[2]}, end[3] = {at[0] + dx * reach, at[1] + 0.6f, at[2] + dz * reach}, hit[3], normal[3];
    float free = reach;
    if (ray_cast(start, end, hit, normal)) {
        float nl = sqrtf(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
        if (!(nl > 0.5f && nl < 1.5f && normal[1] / nl > 0.65f)) free = hypotf(hit[0] - at[0], hit[2] - at[2]);
    }
    float y = at[1], h;
    for (float d = 1; d <= free; d += 1) {
        if (!ray_height(at[0] + dx * d, at[2] + dz * d, y + 0.7f, y - 2.5f, &h)) return d - 1;
        y = h;   /* follows the floor up and down a slope */
    }
    return free;
}
/* The camera stores eye, look-at and up. Use a conservative central cone
   because the active zoom and crop are unknown. */
static int lonk_read_camera(uintptr_t player, uint64_t now, float c[9]);
struct photo_view { float eye[3], forward[3], right[3], up[3]; };
static float photo_dot(const float *a, const float *b) {
    return a[0]*b[0] + a[1]*b[1] + a[2]*b[2];
}
static void photo_cross(const float *a, const float *b, float *out) {
    for (int i = 0; i < 3; i++) out[i] = a[(i+1)%3]*b[(i+2)%3] - a[(i+2)%3]*b[(i+1)%3];
}
static int photo_basis(const float c[9], const float p[3], struct photo_view *v) {
    float d[3];
    for (int i = 0; i < 3; i++) {
        v->eye[i] = c[i];
        d[i] = p[i] - c[i];
        v->forward[i] = c[i+3] - c[i];
    }
    float len = sqrtf(photo_dot(v->forward, v->forward));
    float up = sqrtf(photo_dot(c+6, c+6));
    if (!(len >= .3f && len <= 40 && photo_dot(d,d) <= 1600 && isfinite(up) && up > .001f)) return 0;
    for (int i = 0; i < 3; i++) v->forward[i] /= len;
    if (hypotf(v->forward[0], v->forward[2]) < .2f) return 0;
    photo_cross(v->forward, c+6, v->right);
    float width = sqrtf(photo_dot(v->right, v->right));
    if (!isfinite(width) || width < .01f*up) return 0;
    for (int i = 0; i < 3; i++) v->right[i] /= width;
    photo_cross(v->right, v->forward, v->up);
    return 1;
}
static int photo_visible(const struct photo_view *v, const float pos[3]) {
    for (int k = 0; k < 2; k++) {
        float point[3] = {pos[0], pos[1] + (k ? 1.55f : 1.f), pos[2]}, d[3], hit[3];
        for (int i = 0; i < 3; i++) d[i] = point[i] - v->eye[i];
        float z = photo_dot(d, v->forward);
        if (!(z > .3f && fabsf(photo_dot(d,v->right)) <= .4f*z && fabsf(photo_dot(d,v->up)) <= .32f*z)) return 0;
        if (ray_cast(v->eye, point, hit, NULL)) {
            for (int i = 0; i < 3; i++) d[i] = point[i] - hit[i];
            if (photo_dot(d,d) > .09f) return 0;
        }
    }
    return 1;
}
static int photo_plan(const struct photo_view *v, const float *p, const float *a, float fx, float fz,
                      int selfie, float *side, float spot[2]) {
    float lead = selfie ? 1 : 3.5f;
    const float *eye = v ? v->eye : p;
    if (v) {
        float h = hypotf(v->forward[0], v->forward[2]);
        fx = v->forward[0]/h; fz = v->forward[2]/h;
        lead = fmaxf(3, lead + (p[0]-eye[0])*fx + (p[2]-eye[2])*fz);
    } else if (selfie) { fx = -fx; fz = -fz; }
    int routes = 0;
    for (int k = 0; k < 4 && routes < 2; ++k) {
        float s = k%2 ? -*side : *side, ahead = lead + k/2;
        float q[3] = {eye[0] + fx*ahead - fz*s, p[1], eye[2] + fz*ahead + fx*s};
        float off = hypotf(q[0]-p[0], q[2]-p[2]), dx = q[0]-a[0], dz = q[2]-a[2], len = hypotf(dx,dz);
        float up, water, hit[3];
        if (off < 1.25f || off > 7 || len > 32 ||
            !ray_floor(q[0],q[2],p[1]+1.2f,p[1]-1.5f,&q[1],&up) || up <= .65f ||
            water_surface(q[0],q[2],q[1]+2,q[1],&water)) continue;
        float low[3] = {q[0], q[1]+.1f, q[2]}, high[3] = {q[0], q[1]+1.9f, q[2]};
        if (ray_cast(low, high, hit, NULL) || (v && !photo_visible(v,q))) continue;
        routes++;
        if (len >= .2f && path_free(a,dx/len,dz/len,len) < len) continue;
        spot[0] = q[0]; spot[1] = q[2]; *side = s;
        return 1;
    }
    return 0;
}
/* The clearest of <tries> directions: the first that's free for <want> m, else the one that goes furthest. Directions
   are (base angle + offs[i]); returns the free length and the direction in out. */
static float best_way(const float at[3], float base, const float *offs, int tries, float want, float out[2]) {
    float best = -1;
    for (int i = 0; i < tries; i++) {
        float r = base + offs[i], dx = cosf(r), dz = sinf(r), f = path_free(at, dx, dz, want);
        if (f > best) { best = f; out[0] = dx; out[1] = dz; }
        if (f >= want) break;
    }
    return best;
}
/* Somewhere to put him next to the player (p, facing fx, fz), wherever there's flat floor about as high as the player's. */
static void spot_near(const float p[3], float fx, float fz, float out[2]) {
    /* behind first, then the sides, then in front, at 1.5 m, then 2.5 and 1 m; nowhere at all (a nook): your own spot,
       and the keep-out nudges him off you (before, "behind anyway" could be over a hole, and he was lost again) */
    static const float dirs[8][2] = {{-1, 0}, {0, 1}, {0, -1}, {-0.7f, 0.7f}, {-0.7f, -0.7f}, {0.7f, 0.7f}, {0.7f, -0.7f}, {1, 0}};   /* (forward, right) */
    static const float reach[3] = {1.5f, 2.5f, 1.0f};
    for (int r = 0; r < 3; r++)
        for (int i = 0; i < 8; i++) {
            float x = p[0] + (fx * dirs[i][0] - fz * dirs[i][1]) * reach[r], z = p[2] + (fz * dirs[i][0] + fx * dirs[i][1]) * reach[r], h, up;
            if (ray_floor(x, z, p[1] + 0.7f, p[1] - 1.0f, &h, &up) && up > 0.6f) { out[0] = x; out[1] = z; return; }
        }
    out[0] = p[0]; out[1] = p[2];
}
/* PouchPlayer, spawned by us, stays invisible: the pause menu normally binds its model to the UI model scene and switches its
   view masks. getModel 0xba8854, model+0x60 = its model scene, bindScene 0x585d58(model, scene), 0x50138c(model, mask) sets
   every draw instance's view mask (instances: min(u32 model+0x10, u16 model+0x248) at [model+0x18], mask at inst+8).
   The world scene is read from the player's own model. Logs before and after. */
#ifndef LONK_TARGET_GUEST
/* "survey peek <base> <off>... <bytes>": base is pouch, pmodel (its model), player, plmodel, main or a hex address; every
   offset but the last is followed as a pointer (addr = [addr+off]), then <bytes> (<= 256) at addr+last are logged as words
   and floats. Read-only. */
/* "survey peek bones <base>": looks for his skeleton's world matrices. Follows pointers from <base> (pmodel) three deep,
   0x800 bytes each, and logs every buffer holding 20+ 3x4 matrices in a row (rotation rows about unit length) whose
   translations are within 3 m of his actor position. Found: [[model+0x458]+8], 97 column matrices, [[[model+0x3b8]+0x540]
   +0x80], 89, and (four pointers deep) seven more arrays of 20 to 63; none of them changes while he runs, so his live pose
   isn't kept as plain matrices anywhere this reaches. */
static unsigned bones_count(uintptr_t at, const float pos[3]) {
    /* row-major 3x4 (translation at 3, 7, 11) or 4x3 columns (9, 10, 11); in the world (near pos) or in the model (near 0) */
    static const int tx[2][3] = {{3, 7, 11}, {9, 10, 11}};
    unsigned best = 0;
    for (int layout = 0; layout < 2; layout++) for (int world = 0; world < 2; world++) {
        float m[12];
        unsigned k = 0;
        for (; k < 256 && read_mem(at + k * 0x30, m, sizeof m); k++) {
            float r0 = m[0] * m[0] + m[1] * m[1] + m[2] * m[2];
            const int *t = tx[layout];
            float ox = world ? pos[0] : 0, oy = world ? pos[1] : 0, oz = world ? pos[2] : 0;
            if (!(fabsf(r0 - 1) < 0.1f && fabsf(m[t[0]] - ox) < 3 && fabsf(m[t[1]] - oy) < 3 && fabsf(m[t[2]] - oz) < 3)) break;
            if (!world && fabsf(m[t[0]]) + fabsf(m[t[1]]) + fabsf(m[t[2]]) < 1e-4f && k > 2) break;   /* not all identities */
        }
        if (k > best) best = k | (unsigned)(layout << 16) | (unsigned)(world << 17);
    }
    return best;
}
static void bones_scan(uintptr_t base, const float pos[3], int depth, char *path, size_t len) {
    uint64_t words[0x100];
    if (!read_mem(base, words, sizeof words)) return;
    for (unsigned i = 0; i < 0x100; i++) {
        uintptr_t q = (uintptr_t)words[i];
        if (q < 0x100000000ull || q > 0x7fffffffffffull || (q & 7)) continue;
        size_t at = strlen(path);
        snprintf(path + at, len - at, " %x", i * 8);
        unsigned n = bones_count(q, pos);
        if ((n & 0xffff) >= 20) fprintf(stderr, "[survey] bones:%s -> %#llx: %u matrices (%s, %s)\n", path, (unsigned long long)q, n & 0xffff,
                                        n >> 16 & 1 ? "columns" : "rows", n >> 17 & 1 ? "world" : "model");
        else if (depth > 1) bones_scan(q, pos, depth - 1, path, len);
        path[at] = 0;
    }
}
/* (the walks below: what's been seen, how deep, how many more pointers) */
static uintptr_t limbs_seen[1 << 16];
static unsigned char limbs_seen_depth[1 << 16];   /* (seen with that many steps left: again only with more) */
static unsigned limbs_budget;
#ifdef LONK_DEBUG_PROBES
static float limbs_origin[3];   /* (world-space arrays: near where he stands) */
/* "survey peek moving [player|pouch]": every block (1 KB) his model's pointers reach within 4 steps, 16 sums of 64 bytes
   each; called again, the blocks that changed in many places and hold mostly body-sized floats (-3 to 3 m, or near
   where he stands): where a live pose might be */
#define MOVING_MAX 40000
static struct { uintptr_t at; float sig[16]; char path[36]; } moving[MOVING_MAX];
static unsigned moving_n;
static void moving_sig(uintptr_t at, float sig[16], unsigned *plausible) {
    float f[256];
    *plausible = 0;
    if (!read_mem(at, f, sizeof f)) { for (int k = 0; k < 16; k++) sig[k] = NAN; return; }
    for (int k = 0; k < 16; k++) {
        float sum = 0;
        for (int j = 0; j < 16; j++) {
            float v = f[k * 16 + j];
            if (isfinite(v)) { sum += v * (float)(j + 1); if (fabsf(v) < 3 || (fabsf(v - limbs_origin[0]) < 5 || fabsf(v - limbs_origin[1]) < 5 || fabsf(v - limbs_origin[2]) < 5)) ++*plausible; }
        }
        sig[k] = sum;
    }
}
static void moving_collect(uintptr_t base, int depth, char *path, size_t len) {
    uint64_t words[0x80];
    if (moving_n >= MOVING_MAX || !read_mem(base, words, sizeof words)) return;
    for (unsigned i = 0; i < 0x80 && moving_n < MOVING_MAX; i++) {
        uintptr_t q = (uintptr_t)words[i];
        if (q < 0x100000000ull || q > 0x7fffffffffffull || (q & 7)) continue;
        unsigned h = (unsigned)((q >> 3) * 2654435761u) & 0xffff, probe = 0;
        while (limbs_seen[h] && limbs_seen[h] != q && probe++ < 16) h = (h + 1) & 0xffff;
        if (limbs_seen[h] == q && limbs_seen_depth[h] >= depth) continue;
        int fresh = limbs_seen[h] != q;
        if (!limbs_seen[h] || limbs_seen[h] == q) { limbs_seen[h] = q; limbs_seen_depth[h] = (unsigned char)depth; }
        size_t at = strlen(path);
        snprintf(path + at, len - at, " %x", i * 8);
        if (fresh) {
            unsigned pl;
            moving[moving_n].at = q;
            moving_sig(q, moving[moving_n].sig, &pl);
            snprintf(moving[moving_n].path, sizeof moving[moving_n].path, "%s", path);
            moving_n++;
        }
        if (depth > 1) moving_collect(q, depth - 1, path, len);
        path[at] = 0;
    }
}
static void moving_report(uintptr_t model, uintptr_t actor) {
    if (!moving_n) {
        char path[64] = "";
        memset(limbs_seen, 0, sizeof limbs_seen); memset(limbs_seen_depth, 0, sizeof limbs_seen_depth);
        moving_collect(model, 4, path, sizeof path);
        path[0] = 0;
        strcpy(path, " A");
        moving_collect(actor, 3, path, sizeof path);
        fprintf(stderr, "[survey] moving: %u blocks remembered\n", moving_n);
        return;
    }
    unsigned shown = 0;
    for (unsigned k = 0; k < moving_n && shown < 60; k++) {
        float sig[16];
        unsigned pl, changed = 0;
        moving_sig(moving[k].at, sig, &pl);
        for (int j = 0; j < 16; j++) changed += !(sig[j] == moving[k].sig[j]) && isfinite(sig[j]);
        if (changed >= 8 && pl >= 180) {
            fprintf(stderr, "[survey] moving:%s -> %#llx: %u of 16 parts changed, %u of 256 floats body-sized\n", moving[k].path,
                    (unsigned long long)moving[k].at, changed, pl);
            shown++;
        }
        memcpy(moving[k].sig, sig, sizeof sig);
    }
    fprintf(stderr, "[survey] moving: %u shown\n", shown);
}
#endif
/* "survey peek findstr <text> [player|pouch]": pointers within 4 steps of the model to that text (or to a length then
   the text, the way bfres keeps names): where its bone names are */
static unsigned findstr_hits;
static void findstr_walk(uintptr_t base, int depth, const char *text, char *path, size_t len) {
    uint64_t words[0x80];
    if (findstr_hits >= 24 || !limbs_budget || !read_mem(base, words, sizeof words)) return;
    size_t tl = strlen(text);
    for (unsigned i = 0; i < 0x80 && findstr_hits < 24 && limbs_budget; i++) {
        uintptr_t q = (uintptr_t)words[i];
        if (q < 0x100000000ull || q > 0x7fffffffffffull) continue;
        char got[40] = {0};
        size_t at = strlen(path);
        snprintf(path + at, len - at, " %x", i * 8);
        if (read_mem(q, got, tl + 2 < sizeof got ? tl + 2 : sizeof got - 1) && (!memcmp(got, text, tl) || !memcmp(got + 2, text, tl))) {
            fprintf(stderr, "[survey] findstr %s:%s -> %#llx%s\n", text, path, (unsigned long long)q, memcmp(got, text, tl) ? " (after its length)" : "");
            findstr_hits++;
        }
        if (!(q & 7)) {
            unsigned h = (unsigned)((q >> 3) * 2654435761u) & 0xffff, probe = 0;
            while (limbs_seen[h] && limbs_seen[h] != q && probe++ < 16) h = (h + 1) & 0xffff;
            if (!(limbs_seen[h] == q && limbs_seen_depth[h] >= depth)) {
                if (!limbs_seen[h] || limbs_seen[h] == q) { limbs_seen[h] = q; limbs_seen_depth[h] = (unsigned char)depth; }
                limbs_budget--;
                if (depth > 1) findstr_walk(q, depth - 1, text, path, len);
            }
        }
        path[at] = 0;
    }
}
/* "survey peek findpos [player|pouch]": 3x4 matrices (rows: translation at 3, 7, 11; or 4x3 columns at 9, 10, 11) whose
   place is his to 5 cm, in the blocks within 4 steps of his model and actor: his root bone's live matrix, maybe, and
   the bones' next to it */
static unsigned findpos_hits;
static void findpos_walk(uintptr_t base, int depth, const float want[3], char *path, size_t len) {
    uint64_t words[0x80];
    if (findpos_hits >= 30 || !limbs_budget || !read_mem(base, words, sizeof words)) return;
    const float *f = (const float *)words;
    for (unsigned o = 0; o + 12 <= 0x100 && findpos_hits < 30; o++) {
        int rows = fabsf(f[o + 3] - want[0]) < 0.05f && fabsf(f[o + 7] - want[1]) < 0.05f && fabsf(f[o + 11] - want[2]) < 0.05f;
        int cols = fabsf(f[o + 9] - want[0]) < 0.05f && fabsf(f[o + 10] - want[1]) < 0.05f && fabsf(f[o + 11] - want[2]) < 0.05f;
        float r0 = rows ? f[o] * f[o] + f[o + 4] * f[o + 4] + f[o + 8] * f[o + 8] : f[o] * f[o] + f[o + 1] * f[o + 1] + f[o + 2] * f[o + 2];
        if ((rows || cols) && fabsf(r0 - 1) < 0.2f) {
            fprintf(stderr, "[survey] findpos:%s -> %#llx +%#x (%s)\n", path, (unsigned long long)base, o * 4, rows ? "rows" : "columns");
            findpos_hits++;
            o += 11;
        }
    }
    for (unsigned i = 0; i < 0x80 && findpos_hits < 30 && limbs_budget; i++) {
        uintptr_t q = (uintptr_t)words[i];
        if (q < 0x100000000ull || q > 0x7fffffffffffull || (q & 7)) continue;
        unsigned h = (unsigned)((q >> 3) * 2654435761u) & 0xffff, probe = 0;
        while (limbs_seen[h] && limbs_seen[h] != q && probe++ < 16) h = (h + 1) & 0xffff;
        if (limbs_seen[h] == q && limbs_seen_depth[h] >= depth) continue;
        if (!limbs_seen[h] || limbs_seen[h] == q) { limbs_seen[h] = q; limbs_seen_depth[h] = (unsigned char)depth; }
        limbs_budget--;
        size_t at = strlen(path);
        snprintf(path + at, len - at, " %x", i * 8);
        if (depth > 0) findpos_walk(q, depth - 1, want, path, len);
        path[at] = 0;
    }
}
/* "survey peek findptr <hex> [player|pouch]": where within 4 steps of the model a pointer to that address is */
static unsigned findptr_hits;
static void findptr_walk(uintptr_t base, int depth, uintptr_t want, char *path, size_t len) {
    uint64_t words[0x80];
    if (findptr_hits >= 20 || !limbs_budget || !read_mem(base, words, sizeof words)) return;
    for (unsigned i = 0; i < 0x80 && findptr_hits < 20 && limbs_budget; i++) {
        uintptr_t q = (uintptr_t)words[i];
        if (q < 0x100000000ull || q > 0x7fffffffffffull || (q & 7)) continue;
        size_t at = strlen(path);
        snprintf(path + at, len - at, " %x", i * 8);
        if (q == want) { fprintf(stderr, "[survey] findptr:%s\n", path); findptr_hits++; }
        unsigned h = (unsigned)((q >> 3) * 2654435761u) & 0xffff, probe = 0;
        while (limbs_seen[h] && limbs_seen[h] != q && probe++ < 16) h = (h + 1) & 0xffff;
        if (!(limbs_seen[h] == q && limbs_seen_depth[h] >= depth)) {
            if (!limbs_seen[h] || limbs_seen[h] == q) { limbs_seen[h] = q; limbs_seen_depth[h] = (unsigned char)depth; }
            limbs_budget--;
            if (depth > 1) findptr_walk(q, depth - 1, want, path, len);
        }
        path[at] = 0;
    }
}
static void weapon_scan_area(uintptr_t base, size_t size, uintptr_t self, const char *who, const char *path);
static void eu_scan(uintptr_t eu);
static void weapon_scan(uintptr_t eu, const char *who);
#endif
enum { ACTOR_NAME_CAP = 64 };
static int actor_name_at(uintptr_t actor, char out[ACTOR_NAME_CAP]);

static uintptr_t pouch_eu(uintptr_t actor);
static KEEP uintptr_t fuse_menu_scene;   /* the menu's scene his pieces come from (dress_show sees it) */
static uintptr_t fuse_node_ok(uintptr_t n) { return n >= 0x100000000ull && n <= 0x7fffffffffffull && !(n & 7) ? n : 0; }
static uint32_t fuse_key(uintptr_t n) { uint32_t k = 0; read_mem(n + 0x18, &k, 4); return k; }
static uintptr_t fuse_root(uintptr_t from) {
    uintptr_t n = from, up;
    for (int k = 0; k < 64 && (up = fuse_node_ok(read_ptr(n + 0x10) & ~7ull)); k++) n = up;
    return n;
}
static uintptr_t fuse_find(uintptr_t root, uint32_t key) {   /* the actor with creation number key under root, 0 if none */
    uintptr_t n = root;
    for (int k = 0; k < 64 && n; k++) {
        uint32_t here = fuse_key(n);
        if (here == key) return n - 0x390;
        uintptr_t c0 = fuse_node_ok(read_ptr(n)), c1 = fuse_node_ok(read_ptr(n + 8)), next = 0;
        /* (which side is smaller: whichever child's key is on that side) */
        if (c0 && (key < here) == (fuse_key(c0) < here)) next = c0;
        else if (c1 && (key < here) == (fuse_key(c1) < here)) next = c1;
        n = next;
    }
    return 0;
}
static uintptr_t fuse_lookup(uintptr_t from, uint32_t key) { return fuse_find(fuse_root(from), key); }
static void eu_link_name(uintptr_t eu, unsigned index, char out[64]);
static uintptr_t eu_link_actor(uintptr_t eu, unsigned index) {   /* read only: live when handle+0x48 == id */
    uintptr_t q = read_ptr(eu + 0x20 + index * 0x18 + 8);
    uint32_t id = 0, now = 0;
    return q && read_mem(eu + 0x20 + index * 0x18 + 0x10, &id, 4) && id != 0xffffffffu && read_mem(q + 0x48, &now, 4) && now == id ? read_ptr(q + 0x40) : 0;
}
/* The parts fused on an equipment user's weapon, bow and shield (links 0, 3, 4): actors numbered just after one of those
   (up to 8 on: when all three are made at once, the parts come after all three, so which goes on which isn't told
   apart), within 3 m of it (a spear's part sits 2.3 m from its grip), not one of your own pieces (a sheath, a quiver).
   Up to 4, the number found. */
static unsigned fuse_parts(uintptr_t eu, uintptr_t out[4], unsigned only) {   /* only: 0..2 = just that one of the three, else all */
    unsigned n = 0, have_links = 0;
    uintptr_t links[20];
    for (unsigned k = 0; eu && k < 3; k++) {
        if (only < 3 && k != only) continue;
        uintptr_t w = eu_link_actor(eu, (unsigned[]){0, 3, 4}[k]);
        float wp[3];
        if (!w || !read_mem(w + ACTOR_POS, wp, sizeof wp)) continue;
        uint32_t key = fuse_key(w + 0x390);
        uintptr_t root = fuse_root(w + 0x390);
        if (!have_links) for (unsigned l = 0; l < 20; l++) links[l] = eu_link_actor(eu, l);
        have_links = 1;
        for (uint32_t d = 1; d <= 8 && n < 4; d++) {
            uintptr_t part = fuse_find(root, key + d);
            float pp[3];
            char name[64];
            if (!part || !read_mem(part + ACTOR_POS, pp, sizeof pp) || !valid_xyz(pp) ||
                hypotf(hypotf(pp[0] - wp[0], pp[1] - wp[1]), pp[2] - wp[2]) > 3 || !actor_name_at(part, name)) continue;
            int skip = part == read_ptr(eu + 0x18);
            for (unsigned l = 0; l < 20; l++) skip |= links[l] == part;
            for (unsigned i = 0; i < n; i++) skip |= out[i] == part;
            if (!skip) out[n++] = part;
        }
    }
    return n;
}
static uintptr_t anim_state(uintptr_t actor);
/* One bool on an actor's animation blackboard, by name, read only (-1: none). The way the game's set-by-name (vtable +0xb0,
   0x29393e0) finds it: r = [bb+0xd0], resource [r+0x10]; the bools' table [res+0x20]: count u16 +0x18, first u16 +0x1a,
   name offsets u32 (low 24 bits) from +0x30; names at [res+8] + i32 [[res+8]+0x24]; values: bytes at [bb+0x28]+4. In
   Link's own tree "IsAttachedWeapon" is "the weapon in hand is fused" (it picks the _Build clips), "IsAttachedShield" too. */
static int bb_bool(uintptr_t actor, const char *name) {
    uintptr_t as = anim_state(actor), bb = as ? read_ptr(as + 0x40) : 0, r = bb ? read_ptr(bb + 0xd0) : 0, res = r ? read_ptr(r + 0x10) : 0;
    uintptr_t desc = res ? read_ptr(res + 0x20) : 0, base = res ? read_ptr(res + 8) : 0, vals = bb ? read_ptr(bb + 0x28) : 0;
    int32_t pool_off = 0;
    uint16_t count = 0, first = 0;
    if (!desc || !base || !vals || !read_mem(base + 0x24, &pool_off, 4) || !read_mem(desc + 0x18, &count, 2) || !read_mem(desc + 0x1a, &first, 2)) return -1;
    size_t len = strlen(name) + 1;
    for (uint32_t i = 0; i < count && i < 512; i++) {
        uint32_t so = 0;
        char text[64] = {0};
        if (!read_mem(desc + ((uintptr_t)first + i) * 4 + 0x30, &so, 4) || !read_mem(base + (uintptr_t)(intptr_t)pool_off + (so & 0xffffff), text, len < sizeof text ? len : sizeof text - 1)) continue;
        if (strcmp(text, name)) continue;
        uint32_t n = 0;
        uint8_t v = 0;
        return read_mem(vals, &n, 4) && i < n && read_mem(vals + 4 + i, &v, 1) ? v : -1;
    }
    return -1;
}
