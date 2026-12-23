/* The body log ("survey lonk body" once, "survey lonk bodylog <frames>" every that many frames, 0 off): both Links'
   hands, elbows, feet, knees, waist and head where the game draws them, each against the floor under it, the wall in
   front (the one he climbs, or the way he faces), the water over it, and whether it's inside something (a ray from the
   chest to it hits on the way). To see the shape of things without pictures.
   Where the game has them: a Link is a few models, all on the same skeleton (127 bones, the same names): his own
   body, and from his equipment user's links his head, upper and lower armor (8, 9, 10) and his Zonai arm (18, the
   right arm below the elbow). Only what's drawn is up to date: under armor his own body isn't, and its pose stays as
   it was (seen: still while he climbed). Each model: +0x18 is its skeleton side; +0x200, +8 the skinning palette (3x4
   row matrices: the skinned bones, then the rigid ones), in world axes, kept from the corner of the 10 m cube the model
   is in; +0x120, +0x18 the skeleton resource: +0x20 the inverse bind matrices, +0x38 the counts (bones, skinned),
   from +0x40 the bones, 0x58 each: name (a length, then the text) at +0, then at +0x20 index, parent, skinned slot,
   rigid slot (int16). A skinned bone is its palette matrix times its rest place (the inverse bind's inverse); a rigid
   one, its matrix. A bone comes from the first of the models drawn lately that has it. "survey peek bonenames". */
static const char *const body_parts[] = {"Finger_C_3_L", "Wrist_L", "Elbow_L", "Finger_C_3_R", "Wrist_R", "Elbow_R", "Toe_L", "Toe_R",
                                         "Ankle_L", "Ankle_R", "Knee_L", "Knee_R", "Waist", "Head", "Spine_2"};
static const char *const body_names[] = {"hand L", "wrist L", "elbow L", "hand R", "wrist R", "elbow R", "toe L", "toe R",
                                         "ankle L", "ankle R", "knee L", "knee R", "waist", "head", "chest"};
#define BODY_PARTS 15
static const char *const leg_bones[12] = {"Leg_1_L", "Knee_L", "Leg_2_L", "Ankle_Assist_L", "Ankle_L", "Toe_L",
                                          "Leg_1_R", "Knee_R", "Leg_2_R", "Ankle_Assist_R", "Ankle_R", "Toe_R"};   /* (each leg: thigh and all below it) */
static int write_mem(uintptr_t address, const void *in, size_t size) {
    return address && mach_vm_write(mach_task_self(), address, (vm_offset_t)in, (mach_msg_type_number_t)size) == KERN_SUCCESS;
}
#define BODY_CHEST 14
static unsigned body_every, body_once;   /* (frames between body lines, 0 off; frames to a line) */
static uint64_t body_frame_now;   /* (the frame body_track last ran) */
struct body_model { uintptr_t model, palette, inv_bind, bones, copy; unsigned count, matrices; float sum, sum_b; int cur; uint64_t changed, appeared; int16_t slot[BODY_PARTS+1][2]; int16_t leg[12]; float leg_mark[2][12]; };
static struct body_model body_models[2][5];   /* (you, him: own body, head, upper, lower, arm) */
static int body_model_get(uintptr_t model, struct body_model *m) {
    uintptr_t side = model ? read_ptr(model + 0x18) : 0, res = side ? read_ptr(read_ptr(side + 0x120) + 0x18) : 0;
    uint16_t counts[2] = {0};
    if (!res || !read_mem(res + 0x38, counts, sizeof counts) || counts[0] < 2 || counts[0] > 300) return 0;
    uintptr_t palette = read_ptr(read_ptr(side + 0x200) + 8), inv = read_ptr(res + 0x20);
    if (!palette || !inv) return 0;
    if (m->model != model || m->palette != palette) {   /* (a new one: its bones by name) */
        m->model = model; m->palette = palette; m->inv_bind = inv; m->bones = res + 0x40; m->count = counts[0]; m->sum = m->sum_b = NAN; m->cur = 0; m->changed = 0;
        for (int p = 0; p <= BODY_PARTS; p++) { m->slot[p][0] = m->slot[p][1] = -1; }
        for (int j = 0; j < 12; j++) m->leg[j] = -1;
        for (int j = 0; j < 12; j++) m->leg_mark[0][j] = m->leg_mark[1][j] = NAN;
        int top = -1;
        for (unsigned b = 0; b < m->count; b++) {
            char text[24] = {0};
            int16_t idx[4];
            uintptr_t name = read_ptr(m->bones + (uintptr_t)b * 0x58);
            if (!read_mem(m->bones + (uintptr_t)b * 0x58 + 0x20, idx, sizeof idx)) continue;
            if (idx[2] > top) top = idx[2];
            if (idx[3] > top) top = idx[3];
            if (!name || !read_mem(name + 2, text, sizeof text - 1)) continue;
            for (int p = 0; p < BODY_PARTS; p++) if (!strcmp(text, body_parts[p])) { m->slot[p][0] = idx[2]; m->slot[p][1] = idx[3]; }
            if (!strcmp(text,"Weapon_Root")) {
                m->slot[BODY_PARTS][0]=idx[2];
                m->slot[BODY_PARTS][1]=idx[3];
            }
            for (int j = 0; j < 12; j++) if (!strcmp(text, leg_bones[j])) m->leg[j] = idx[2];
        }
        m->appeared=body_frame_now;
        m->matrices=top+1;
        m->copy = ((uintptr_t)(top + 1) * 0x30 + 0xff) & ~(uintptr_t)0xff;   /* (the second buffer: "survey peek palbuf") */

    }
    return 1;
}
static int body_bone(int w, int part, const float cell[3], uint64_t frame, float out[3], int *from);
static unsigned palbuf_left;   /* "survey peek palbuf": 6 frames of the pointers next to each body model's palette (a second buffer?) */
static void body_track(uintptr_t player, uintptr_t get_model_fn, uint64_t frame) {   /* each frame while it's on: which models are drawn */
    body_frame_now = frame;
    if (palbuf_left) {
        palbuf_left--;
        for (int w = 0; w < 2; w++) {
            const struct body_model *m = &body_models[w][0];
            uintptr_t side = m->model ? read_ptr(m->model + 0x18) : 0, holder = side ? read_ptr(side + 0x200) : 0;
            char line[1500];
            int len = snprintf(line, sizeof line, "[survey] palbuf f=%llu %s side+0x200=%#llx:", (unsigned long long)frame, w ? "him" : "you", (unsigned long long)holder);
            for (int q = 0; q < 8 && holder; q++) {
                uintptr_t at = read_ptr(holder + q * 8);
                float pal[24], sum = 0;
                if (at > 0x100000000ull && read_mem(at, pal, sizeof pal)) for (int c = 0; c < 24; c++) sum += pal[c] * (float)(c + 1);
                len += snprintf(line + len, sizeof line - len, " +%#x=%#llx(%.3f)", q * 8, (unsigned long long)at, sum);
            }
            fprintf(stderr, "%s\n", line);
            for (int k = 0; k < 5 && palbuf_left == 5; k++) {   /* (once) each model: its palette's size, and where a copy of its first matrix sits after it */
                const struct body_model *mk = &body_models[w][k];
                if (!mk->model) continue;
                int top = -1;
                for (unsigned b = 0; b < mk->count; b++) {
                    int16_t idx[4];
                    if (read_mem(mk->bones + (uintptr_t)b * 0x58 + 0x20, idx, sizeof idx)) { if (idx[2] > top) top = idx[2]; if (idx[3] > top) top = idx[3]; }
                }
                float a0[12], b0[12], best = INFINITY;
                int best_off = -1;
                read_mem(mk->palette, a0, sizeof a0);
                for (int off = (top + 1) * 0x30 - 0x100; off < (top + 1) * 0x30 + 0x800; off += 0x10) {
                    if (off <= 0 || !read_mem(mk->palette + (uintptr_t)off, b0, sizeof b0)) continue;
                    float d = 0;
                    for (int c = 0; c < 12; c++) d += fabsf(a0[c] - b0[c]);
                    if (d < best) { best = d; best_off = off; }
                }
                fprintf(stderr, "[survey] palbuf %s model %d: %u bones, %d blocks (%#x bytes), copy of matrix 0 best at +%#x (off by %.4f)\n", w ? "him" : "you", k, mk->count, top + 1,
                        (top + 1) * 0x30, best_off, best);
            }
            /* which 0x30 blocks from the palette on changed since the last frame (1024 of them), as ranges */
            static float last_sum[2][1024];
            uintptr_t pal = holder ? read_ptr(holder + 8) : 0;
            len = snprintf(line, sizeof line, "[survey] palbuf f=%llu %s changed blocks (bones %u):", (unsigned long long)frame, w ? "him" : "you", m->count);
            int run = -1;
            for (int b = 0; b <= 1024 && pal; b++) {
                float blk[12], sum = 0;
                int changed = 0;
                if (b < 1024 && read_mem(pal + (uintptr_t)b * 0x30, blk, sizeof blk)) {
                    for (int c = 0; c < 12; c++) sum += blk[c] * (float)(c + 1);
                    changed = sum != last_sum[w][b]; last_sum[w][b] = sum;
                }
                if (changed && run < 0) run = b;
                if (!changed && run >= 0) { if (len < (int)sizeof line - 20) len += snprintf(line + len, sizeof line - len, " %d-%d", run, b - 1); run = -1; }
            }
            fprintf(stderr, "%s\n", line);
        }
    }
    uintptr_t (*get_model)(uintptr_t) = (uintptr_t (*)(uintptr_t))get_model_fn;
    uintptr_t who[2] = {player, 0};
    for (unsigned i = 0; i < stalker_count; i++) if (is_lonk_name(stalkers[i].name)) who[1] = stalkers[i].actor;
    for (int w = 0; w < 2; w++) {
        uintptr_t eu = who[w] ? pouch_eu(who[w]) : 0, models[5] = {who[w] ? get_model(who[w]) : 0, 0, 0, 0, 0};
        static const unsigned links[4] = {8, 9, 10, 18};
        for (int l = 0; l < 4 && eu; l++) { uintptr_t part = eu_link_actor(eu, links[l]); models[l + 1] = part ? get_model(part) : 0; }
        for (int k = 0; k < 5; k++) {
            struct body_model *m = &body_models[w][k];
            if (!models[k] || !body_model_get(models[k], m)) { m->model = 0; continue; }
            /* (two buffers, one written each frame, turn about: the one that changed is the newest) */
            float pal[24], sum = 0, sum_b = 0;
            if (read_mem(m->palette, pal, sizeof pal)) for (int c = 0; c < 24; c++) sum += pal[c] * (float)(c + 1);
            if (m->copy && read_mem(m->palette + m->copy, pal, sizeof pal)) for (int c = 0; c < 24; c++) sum_b += pal[c] * (float)(c + 1);
            if (!(sum == m->sum)) { m->sum = sum; m->changed = frame; m->cur = 0; }
            if (m->copy && !(sum_b == m->sum_b)) { m->sum_b = sum_b; m->changed = frame; m->cur = 1; }
        }
    }
    fit_frame = frame;
    climb_c_hand = climb_c_foot = NAN;
    for (int k = 0; k < 4; k++) climb_c_part[k] = NAN;
    if (lonk_climb == 1 && who[1] && fabsf(lonk_pop[0]) + fabsf(lonk_pop[1]) + fabsf(lonk_pop[2]) < 0.03f) {   /* his hands and toes against the wall he climbs (along it, inwards), for the fit (not while a clip cut eases out: they're off by it) */
        float pos[3], cell[3], dx = -climb_n[0], dz = -climb_n[1];
        static const int parts[4] = {0, 3, 6, 7};   /* (hand L, hand R, toe L, toe R) */
        if (read_mem(who[1] + ACTOR_POS, pos, sizeof pos)) {
            for (int r = 0; r < 3; r++) cell[r] = 10 * floorf(pos[r] / 10);
            for (int k = 0; k < 4; k++) {
                float b[3], hit[3], h;
                int from;
                if (!body_bone(1, parts[k], cell, frame, b, &from)) continue;
                if (k >= 2 && ray_floor(b[0], b[2], b[1] + 0.3f, b[1] - 0.3f, &h, NULL) && b[1] - h < 0.15f) continue;   /* (a toe on the floor: the wall's foot, not the wall) */
                float f1[3] = {b[0] - dx * 0.8f, b[1], b[2] - dz * 0.8f}, t1[3] = {b[0] + dx * 1.2f, b[1], b[2] + dz * 1.2f};
                if (!ray_cast(f1, t1, hit, NULL)) continue;
                float c = (hit[0] - b[0]) * dx + (hit[2] - b[2]) * dz;
                float *best = k < 2 ? &climb_c_hand : &climb_c_foot;
                if (!(c >= *best)) *best = c;   /* (the nearest: NAN at first) */
                climb_c_part[k] = c; climb_c_lat[k] = b[0] * -climb_n[1] + b[2] * climb_n[0];
            }
            climb_fit_age = isfinite(climb_c_hand) || isfinite(climb_c_foot) ? 0 : climb_fit_age + 1;
        }
    }
}
static int body_bone(int w, int part, const float cell[3], uint64_t frame, float out[3], int *from) {
    for (int k = 0; k < 5; k++) {
        const struct body_model *m = &body_models[w][k];
        if (!m->model || frame - m->changed > 6 || (m->slot[part][0] < 0 && m->slot[part][1] < 0)) continue;
        float pm[12], ib[12];
        uintptr_t pal = m->palette + (m->cur ? m->copy : 0);
        if (m->slot[part][0] >= 0) {
            if (!read_mem(pal + (uintptr_t)m->slot[part][0] * 0x30, pm, sizeof pm) || !read_mem(m->inv_bind + (uintptr_t)m->slot[part][0] * 0x30, ib, sizeof ib)) continue;
            float b[3];
            for (int r = 0; r < 3; r++) b[r] = -(ib[r] * ib[3] + ib[4 + r] * ib[7] + ib[8 + r] * ib[11]);   /* (rest place: the inverse bind is [R | t], so -R^T t) */
            for (int r = 0; r < 3; r++) out[r] = pm[r * 4] * b[0] + pm[r * 4 + 1] * b[1] + pm[r * 4 + 2] * b[2] + pm[r * 4 + 3] + cell[r];
        } else {
            if (!read_mem(pal + (uintptr_t)m->slot[part][1] * 0x30, pm, sizeof pm)) continue;
            out[0] = pm[3] + cell[0]; out[1] = pm[7] + cell[1]; out[2] = pm[11] + cell[2];
        }
        if (!isfinite(out[0]) || !isfinite(out[1]) || !isfinite(out[2])) continue;
        *from = k;
        return 1;
    }
    return 0;
}
/* His foot IK. The game's own (PathFootIK in the physics controller set) needs physics PouchPlayer doesn't have: adding
   it crashes at his spawn. But the GPU draws his skinning palette as we leave it (tested: his left leg moved 0.5 m up),
   so each frame, per leg: the ground under the foot (a ray), the ankle moved up or down by how far that ground is from
   the ground under him (the clips are made for flat ground), the knee bent to reach it in the leg's own plane (two
   bones: thigh about the hip, shin about the knee), the foot turned back as it was and tilted to the ground. Each
   change is a rotation about a joint, so it's one matrix on the left of every bone below it (no bind pose needed).
   Done on both palette buffers of each drawn model, each from its own pose; a buffer we already did keeps our mark. */
static int foot_ik_off;   /* "survey lonk footik on|off" */
static float lonk_grade, lonk_grade_force = NAN;   /* (the slope along the way he faces, degrees, uphill negative as Link's PerimeterGrade; "survey lonk grade <deg|off>" forces it) */
/* The pose sent to the actor is visible to the foot solver on the following frame.
   Keep both poses so the feet compensate the actual body transform. */
struct contact_pose { float drop, lean, back, brace, fx, fz, plant; int lead; };
static struct contact_pose contact, drawn_contact;
static float fik_drop;   /* (how far his whole body goes down on a slope, so the downhill foot reaches: the waist control Link has) */
static float fik_dy[2], fik_n[2][3] = {{0, 1, 0}, {0, 1, 0}};   /* (each leg, smoothed: how far up the ankle goes, the ground's normal) */
static unsigned fik_frames, fik_writes, fik_fails, fik_short;   /* (frames done, matrices written, failed, legs that couldn't reach) */
static void rot_between(const float a[3], const float b[3], float R[9]) {   /* the rotation turning a's direction to b's */
    float la = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]), lb = sqrtf(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
    for (int i = 0; i < 9; i++) R[i] = i % 4 == 0;
    if (la < 1e-6f || lb < 1e-6f) return;
    float x[3] = {(a[1] * b[2] - a[2] * b[1]) / (la * lb), (a[2] * b[0] - a[0] * b[2]) / (la * lb), (a[0] * b[1] - a[1] * b[0]) / (la * lb)};
    float sn = sqrtf(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]), cs = (a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) / (la * lb);
    if (sn < 1e-6f) return;
    float k[3] = {x[0] / sn, x[1] / sn, x[2] / sn}, t = 1 - cs;
    R[0] = cs + k[0] * k[0] * t;        R[1] = k[0] * k[1] * t - k[2] * sn; R[2] = k[0] * k[2] * t + k[1] * sn;
    R[3] = k[1] * k[0] * t + k[2] * sn; R[4] = cs + k[1] * k[1] * t;        R[5] = k[1] * k[2] * t - k[0] * sn;
    R[6] = k[2] * k[0] * t - k[1] * sn; R[7] = k[2] * k[1] * t + k[0] * sn; R[8] = cs + k[2] * k[2] * t;
}
static void mul33(const float A[9], const float B[9], float out[9]) {
    float o[9];
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) o[i * 3 + j] = A[i * 3] * B[j] + A[i * 3 + 1] * B[3 + j] + A[i * 3 + 2] * B[6 + j];
    memcpy(out, o, sizeof o);
}
static void about(float mm[12], const float R[9], const float c[3]) {   /* a bone's matrix turned by R about the point c */
    float o[12];
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) o[i * 4 + j] = R[i * 3] * mm[j] + R[i * 3 + 1] * mm[4 + j] + R[i * 3 + 2] * mm[8 + j];
        o[i * 4 + 3] = R[i * 3] * (mm[3] - c[0]) + R[i * 3 + 1] * (mm[7] - c[1]) + R[i * 3 + 2] * (mm[11] - c[2]) + c[i];
    }
    memcpy(mm, o, sizeof o);
}
static void turn(float R[9], const float v[3], float out[3]) {
    float o[3];
    for (int i = 0; i < 3; i++) o[i] = R[i * 3] * v[0] + R[i * 3 + 1] * v[1] + R[i * 3 + 2] * v[2];
    memcpy(out, o, sizeof o);
}
static int joint_at(const struct body_model *m, const float mm[12], int slot, float out[3]) {   /* a skinned bone's joint, from its palette matrix */
    float ib[12];
    if (slot < 0 || !read_mem(m->inv_bind + (uintptr_t)slot * 0x30, ib, sizeof ib)) return 0;
    float b[3];
    for (int r = 0; r < 3; r++) b[r] = -(ib[r] * ib[3] + ib[4 + r] * ib[7] + ib[8 + r] * ib[11]);
    for (int r = 0; r < 3; r++) out[r] = mm[r * 4] * b[0] + mm[r * 4 + 1] * b[1] + mm[r * 4 + 2] * b[2] + mm[r * 4 + 3];
    return isfinite(out[0]) && isfinite(out[1]) && isfinite(out[2]);
}
static void ankle_normal(const float n[3], float nn[3]) {
    float h = hypotf(n[0], n[2]), len = hypotf(h, n[1]);
    if (!isfinite(len) || h < 1e-6f || n[1] <= 0) {
        nn[0] = nn[2] = 0;
        nn[1] = 1;
    } else if (n[1] < .8660254f * len) {
        nn[0] = .5f * n[0] / h;
        nn[1] = .8660254f;
        nn[2] = .5f * n[2] / h;
    } else {
        for (int k = 0; k < 3; k++) nn[k] = n[k] / len;
    }
}
/* Keep one support point in world space, so a turn contributes to slip too.
   Never feed the previous IK result back into the measurement. */
struct guard_foot {
    uintptr_t actor, palette, body;
    uint64_t frame;
    unsigned id, teleports;
    float toe[2][3], slow[2], pin[2], shift[2], age, release, lift[2], lead[2];
    int side;
};
static struct guard_foot plant;
static struct guard_motion {
    float speed, still, dx, dz;
    int gait;
    uint64_t frame;
} guard_motion;
static void guard_contact(struct guard_foot *p, float toe[2][3], const float gap[2], float dt) {
    float speed[2], vy[2];
    int best=-1;
    for (int i=0;i<2;i++) {
        float dx=toe[i][0]-p->toe[i][0], dz=toe[i][2]-p->toe[i][2];
        speed[i]=hypotf(dx,dz)/dt;
        vy[i]=(toe[i][1]-p->toe[i][1])/dt;
        int low=gap[i]>=-.05f && gap[i]<=.035f && fabsf(vy[i])<.45f;
        p->slow[i]=low && speed[i]<.8f ? p->slow[i]+dt : 0;
        if (p->slow[i]>=.033f && (best<0 || speed[i]<speed[best])) best=i;
    }
    if (!p->side && best>=0) {
        p->side=best+1;
        p->age=0;
        p->pin[0]=toe[best][0];
        p->pin[1]=toe[best][2];
    }
    float phase;
    int cycle=guard_motion.speed>1 && read_mem(lonk_body+0x1e0,&phase,4) && phase>=0 && phase<=1;
    for (int i=0;i<2;i++) {
        float travel=(toe[i][0]-p->toe[i][0])*guard_motion.dx+(toe[i][2]-p->toe[i][2])*guard_motion.dz;
        /* In all four guard strides the left toe comes down just after
           wrap and the right half a cycle later. Lead the swing slightly
           so its last few centimetres are covered before it plants. */
        float u=cycle ? remainderf(phase-.5f*i,1) : 0;
        float lead=0;
        if (cycle && u>-.32f && u<.09f && travel>dt*1.5f && p->side!=i+1)
            lead=.08f*fminf(1,fminf((u+.32f)/.24f,(.09f-u)/.085f));
        float limit=2.4f*dt;
        p->lead[i]+=fmaxf(-limit,fminf(limit,lead-p->lead[i]));
        float swing=travel>dt*2 && speed[1-i]<fminf(3,guard_motion.speed) && gap[1-i]<.075f ?
                    fminf(1,(travel/dt-2)*.30f) : 0;
        p->lift[i]+=fminf(1,dt/.04f)*(.045f*swing-p->lift[i]);
    }
    memcpy(p->toe,toe,sizeof p->toe);
    if (!p->side) return;
    int k=p->side-1;
    float x=p->pin[0]-toe[k][0], z=p->pin[1]-toe[k][2], d=hypotf(x,z);
    p->age+=dt;
    if (!p->release && (gap[k]>.065f || vy[k]>.6f || d>.12f || speed[k]>3 ||
                       (p->age>=.25f && guard_motion.speed>.2f))) p->release=.05f;
    float w=fminf(1,p->age/.04f)*fminf(1,.08f/fmaxf(.001f,d));
    float dx=w*x-p->shift[0], dz=w*z-p->shift[1];
    if (p->release) {
        float f=fminf(1,dt/p->release);
        dx=-p->shift[0]*f; dz=-p->shift[1]*f;
        p->release=fmaxf(0,p->release-dt);
        if (!p->release) { p->side=0; p->slow[0]=p->slow[1]=0; }
    }
    float gain=fminf(1,2.4f*dt/fmaxf(.001f,hypotf(dx,dz)));
    p->shift[0]+=dx*gain; p->shift[1]+=dz*gain;
}
static int guard_support(uintptr_t actor, uint64_t frame, const float cell[3], float lift[2]) {
    if (guard_motion.frame!=frame || !guard_motion.gait || lonk_gait!=guard_motion.gait ||
        drawn_contact.drop || drawn_contact.brace || dry_weight<1 || !(lonk_dt>.002f && lonk_dt<=.06f)) return 0;
    struct body_model *m=NULL;
    for (int i=0;i<5;i++) {
        struct body_model *model=&body_models[1][i];
        if (model->model && model->changed==frame && model->leg[0]>=0) { m=model; break; }
    }
    if (!m || !actor || !lonk_body || m->appeared>=frame) return 0;
    for (int i=0;i<5;i++) if (body_models[0][i].palette==m->palette) return 0;
    unsigned id=fuse_key(actor+0x390);
    if (!id) return 0;
    uintptr_t at=m->palette+(m->cur?m->copy:0);
    float toe[2][3],gap[2];
    for (int i=0;i<2;i++) {
        float a[3],t[3],ma[12],mt[12],r[9],rel[3],h,up;
        int sa=m->leg[6*i+4],st=m->leg[6*i+5];
        if ((unsigned)sa>=m->matrices || (unsigned)st>=m->matrices ||
            !read_mem(at+sa*48,ma,sizeof ma) || !read_mem(at+st*48,mt,sizeof mt) ||
            !joint_at(m,ma,sa,a) || !joint_at(m,mt,st,t)) return 0;
        rot_between((float[3]){0,1,0},fik_n[i],r);
        for (int k=0;k<3;k++) rel[k]=t[k]-a[k];
        turn(r,rel,rel);
        for (int k=0;k<3;k++) toe[i][k]=cell[k]+a[k]+rel[k];
        toe[i][1]+=fik_dy[i]+fik_drop;
        if (!valid_xyz(toe[i]) || !ray_floor(toe[i][0],toe[i][2],toe[i][1]+.35f,toe[i][1]-.45f,&h,&up) ||
            !(up>=.93969f) || !isfinite(h) || ray_hit_actor()) return 0;
        gap[i]=toe[i][1]-h;
    }
    if (plant.actor!=actor || plant.id!=id || plant.body!=lonk_body || plant.palette!=m->palette ||
        plant.frame+1!=frame || plant.teleports!=lonk_teleports) {
        plant=(struct guard_foot){.actor=actor,.id=id,.body=lonk_body,.palette=m->palette,.teleports=lonk_teleports};
        memcpy(plant.toe,toe,sizeof toe);
    } else guard_contact(&plant,toe,gap,lonk_dt);
    plant.frame=frame;
    for (int i=0;i<2;i++) {
        int support=plant.side==i+1;
        if (!support && !plant.lead[i]) continue;
        float h,up,dx=support ? plant.shift[0] : plant.lead[i]*guard_motion.dx;
        float dz=support ? plant.shift[1] : plant.lead[i]*guard_motion.dz;
        if (!ray_floor(toe[i][0]+dx,toe[i][2]+dz,toe[i][1]+.35f,toe[i][1]-.45f,&h,&up) ||
            !(up>=.93969f) || ray_hit_actor() || !isfinite(h) || fabsf(h-toe[i][1]+gap[i])>.04f) return 0;
        lift[i]=fmaxf(lift[i],h+.02f-toe[i][1]);
    }
    for (int i=0;i<2;i++) lift[i]=fminf(.22f,lift[i]+plant.lift[i]);
    return 1;
}
static int leg_ik(struct body_model *m, uintptr_t pal, int side, float dy, const float n[3], float stride, float mats[6][12]) {   /* one leg of one buffer */
    const int16_t *slot = m->leg + side * 6;   /* (thigh, knee helper, shin, ankle helper, ankle, toe) */
    for (int j = 0; j < 6; j++) if ((unsigned)slot[j] >= m->matrices || !read_mem(pal + (uintptr_t)slot[j] * 0x30, mats[j], sizeof mats[j])) return 0;
    float H[3], K[3], A[3], T[3];
    if (!joint_at(m, mats[0], slot[0], H) || !joint_at(m, mats[2], slot[2], K) || !joint_at(m, mats[4], slot[4], A) || !joint_at(m, mats[5], slot[5], T)) return 0;
    float l1 = sqrtf((K[0] - H[0]) * (K[0] - H[0]) + (K[1] - H[1]) * (K[1] - H[1]) + (K[2] - H[2]) * (K[2] - H[2]));
    float l2 = sqrtf((A[0] - K[0]) * (A[0] - K[0]) + (A[1] - K[1]) * (A[1] - K[1]) + (A[2] - K[2]) * (A[2] - K[2]));
    if (l1 < 0.1f || l2 < 0.1f) return 0;
    float goal[3] = {A[0] + stride * drawn_contact.fx, A[1] + dy, A[2] + stride * drawn_contact.fz}, v[3] = {goal[0] - H[0], goal[1] - H[1], goal[2] - H[2]};
    float d = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), lo = fabsf(l1 - l2) + 0.01f, hi = (l1 + l2) * 0.995f;
    if (plant.frame==body_frame_now && (plant.side==side+1 || plant.lead[side]>0)) {
        float dx=plant.side==side+1 ? plant.shift[0] : plant.lead[side]*guard_motion.dx;
        float dz=plant.side==side+1 ? plant.shift[1] : plant.lead[side]*guard_motion.dz;
        /* On overreach sacrifice the horizontal correction first. */
        for (float w=1;w>=.0625f;w*=.5f) {
            float x=v[0]+w*dx, z=v[2]+w*dz;
            float reach=sqrtf(x*x+v[1]*v[1]+z*z);
            if (reach>=lo && reach<=hi) { v[0]=x; v[2]=z; d=reach; break; }
        }
    }
    if (d < 1e-4f) return 0;
    if (d > hi) fik_short++;
    float dc = d < lo ? lo : d > hi ? hi : d, u[3] = {v[0] / d, v[1] / d, v[2] / d};
    for (int r = 0; r < 3; r++) goal[r] = H[r] + u[r] * dc;
    /* (the way the knee bends: the clip's own, from the hip-to-ankle line it has (from the target's line it flipped
       sides when the target swung past the knee: his knee snapped left and right on rock), a little forward like a knee) */
    float kh[3] = {K[0] - H[0], K[1] - H[1], K[2] - H[2]}, ah0[3] = {A[0] - H[0], A[1] - H[1], A[2] - H[2]};
    float al = sqrtf(ah0[0] * ah0[0] + ah0[1] * ah0[1] + ah0[2] * ah0[2]);
    if (al < 1e-4f) return 0;
    float ua = (kh[0] * ah0[0] + kh[1] * ah0[1] + kh[2] * ah0[2]) / (al * al);
    float p[3] = {kh[0] - ah0[0] * ua, kh[1] - ah0[1] * ua, kh[2] - ah0[2] * ua};
    float fw[3] = {T[0] - A[0], 0, T[2] - A[2]}, fl = sqrtf(fw[0] * fw[0] + fw[2] * fw[2]);
    if (fl > 1e-4f) { p[0] += fw[0] / fl * 0.03f; p[2] += fw[2] / fl * 0.03f; }
    float pu = p[0] * u[0] + p[1] * u[1] + p[2] * u[2];
    for (int r = 0; r < 3; r++) p[r] -= u[r] * pu;
    float pl = sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
    if (pl < 1e-5f) return 0;
    for (int r = 0; r < 3; r++) p[r] /= pl;
    float a = (l1 * l1 - l2 * l2 + dc * dc) / (2 * dc), h = sqrtf(fmaxf(0, l1 * l1 - a * a));
    float K2[3] = {H[0] + u[0] * a + p[0] * h, H[1] + u[1] * a + p[1] * h, H[2] + u[2] * a + p[2] * h};
    float R1[9], R2[9], R12[9], R3[9], Rt[9], back[9];
    float k2h[3] = {K2[0] - H[0], K2[1] - H[1], K2[2] - H[2]};
    rot_between(kh, k2h, R1);
    float ah[3] = {A[0] - H[0], A[1] - H[1], A[2] - H[2]}, A1[3];
    turn(R1, ah, A1);
    for (int r = 0; r < 3; r++) A1[r] += H[r];
    float s1[3] = {A1[0] - K2[0], A1[1] - K2[1], A1[2] - K2[2]}, s2[3] = {goal[0] - K2[0], goal[1] - K2[1], goal[2] - K2[2]};
    rot_between(s1, s2, R2);
    mul33(R2, R1, R12);
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) back[i * 3 + j] = R12[j * 3 + i];   /* (the foot as it was) */
    float up[3] = {0, 1, 0}, nn[3];
    ankle_normal(n, nn);
    if (drawn_contact.lean != 0) {
        up[0] = sinf(drawn_contact.lean)*drawn_contact.fx; up[1] = cosf(drawn_contact.lean);
        up[2] = sinf(drawn_contact.lean)*drawn_contact.fz;
    }
    rot_between(up, nn, Rt);
    mul33(Rt, back, R3);
    for (int j = 0; j < 6; j++) about(mats[j], R1, H);
    for (int j = 2; j < 6; j++) about(mats[j], R2, K2);
    for (int j = 4; j < 6; j++) about(mats[j], R3, goal);
    return 1;
}
static char fik_trace[64]; static unsigned fik_trace_n = 60, fik_ntrace_n = 40;   /* "survey lonk footik trace": 60 frames of which buffers the game rewrote (0/1/B both/- none), lower case = ours survived */
static void fik_trace_step(uint64_t frame) {
    if (fik_trace_n >= 60) return;
    for (int k = 0; k < 5; k++) {
        struct body_model *m = &body_models[1][k];
        if (!m->model || frame - m->changed > 6 || m->leg[0] < 0) continue;
        int fresh[2] = {0, 0};
        for (int b = 0; b < 2; b++) {
            float first[12];
            if (b && !m->copy) continue;
            if (read_mem(m->palette + (b ? m->copy : 0) + (uintptr_t)m->leg[0] * 0x30, first, sizeof first)) fresh[b] = memcmp(first, m->leg_mark[b], sizeof first) != 0;
        }
        fik_trace[fik_trace_n++] = fresh[0] && fresh[1] ? 'B' : fresh[0] ? '0' : fresh[1] ? '1' : '-';
        if (fik_trace_n == 60) lonk_say("[survey] lonk: footik trace (model %d, cur %d): %.60s\n", k, m->cur, fik_trace);
        return;
    }
}
static void shore_support(int wet, int supported) {
    if (wet || (dry_weight < 1 && !supported)) {
        plant=(struct guard_foot){0};
        guard_motion=(struct guard_motion){0};
        dry_samples = 0;
        dry_weight = fik_drop = fik_dy[0] = fik_dy[1] = 0;
        contact = drawn_contact = (struct contact_pose){0};
        for (int i = 0; i < 2; ++i) {
            fik_n[i][0] = fik_n[i][2] = 0;
            fik_n[i][1] = 1;
        }
    } else if (dry_weight < 1 && ++dry_samples >= 2) {
        dry_weight = fminf(1, dry_weight + lonk_dt/.12f);
    }
}
/* The animation module follows body.c in the unity build. */
static int pillion_riding(void);

/* ACTOR_ROT is row-major with right, up and forward in its columns.
   Reject reflections, shear and a vertical heading before deriving yaw. */
static int pillion_basis(const float rot[9], float up[3], float fwd[3]) {
    if (!rot) return 0;
    float right[3], cross[3];
    for (int i = 0; i < 3; i++) {
        right[i] = rot[3*i];
        up[i] = rot[3*i+1];
        fwd[i] = rot[3*i+2];
    }
    float len2 = photo_dot(fwd, fwd);
    if (!(fabsf(len2 - 1) < .01f && fabsf(photo_dot(right, right) - 1) < .01f &&
          fabsf(photo_dot(up, up) - 1) < .01f && fabsf(photo_dot(right, up)) < .01f &&
          fabsf(photo_dot(right, fwd)) < .01f && fabsf(photo_dot(up, fwd)) < .01f &&
          hypotf(fwd[0], fwd[2]) > .01f)) return 0;
    photo_cross(fwd, right, cross);
    if (photo_dot(cross, up) <= 0) return 0;
    float up_len = sqrtf(photo_dot(cross, cross)), fwd_len = sqrtf(len2);
    for (int i = 0; i < 3; i++) {
        up[i] = cross[i] / up_len;
        fwd[i] /= fwd_len;
    }
    return 1;
}

static void __attribute__((unused)) pillion_saddle_pose(const float mount_pos[3], const float mount_rot[9],
        const float mount_vel[3], float dt, float back_offset, float up_offset, float out_pos[3], float *out_yaw) {
    float up[3], fwd[3];
    if (!pillion_basis(mount_rot, up, fwd)) {
        up[0] = up[2] = fwd[0] = fwd[1] = 0;
        up[1] = fwd[2] = 1;
    }
    float back = isfinite(back_offset) && back_offset > 0 ? fmaxf(.60f, back_offset) : .65f;
    float height = isfinite(up_offset) ? up_offset : 0;
    /* Predict the saddle first. Clearance is relative to that same frame. */
    float lead = 0;
    if (mount_vel && isfinite(dt) && dt > 0) {
        double speed = hypot(hypot(mount_vel[0], mount_vel[1]), mount_vel[2]);
        if (isfinite(speed)) lead = fminf(dt, .05f) * (speed > 25 ? 25 / speed : 1);
    }
    for (int i = 0; i < 3; i++) {
        float origin = isfinite(mount_pos[i]) ? mount_pos[i] : 0;
        if (lead > 0) origin += lead * mount_vel[i];
        out_pos[i] = origin + height * up[i] - back * fwd[i];
    }
    *out_yaw = atan2f(fwd[0], fwd[2]);
}

/* A bad sample yields a neutral seat until the next motion estimate. */
static int __attribute__((unused)) pillion_classify_motion(float speed, float yaw_rate, int *out_gear, int *out_curve) {
    if (!isfinite(speed) || !isfinite(yaw_rate)) {
        *out_gear = *out_curve = 0;
        return 0;
    }
    *out_gear = speed < .5f ? 0 : speed < 4 ? 1 : speed < 8.5f ? 2 : speed < 13 ? 3 : 4;
    *out_curve = yaw_rate < -.45f ? -1 : yaw_rate > .45f ? 1 : 0;
    return 1;
}

/* The deck owns both feet until dismount. No retained actor pointers across reloads. */
enum { BOARD_ON=3056, BOARD_MOVING, BOARD_WAIT, BOARD_GO, BOARD_RIGHT, BOARD_LEFT,
       BOARD_BRAKE, BOARD_SPIN, BOARD_JUMP, BOARD_FALL, BOARD_LOOP, BOARD_LAND, BOARD_OFF, BOARD_HIT };
static struct surf_state {
    int pose, request, airborne, previous, blocked, forced, entry, restore;
    uintptr_t owner, shield;
    uint32_t owner_id, shield_id, player_id;
    float v[3], up[3], feet[2][3], joints[4][3], yaw, lean, age, time, missing, off_wait, absent, stall, gap, recover, plane[3], roll;
    unsigned writes, samples, socket, children, buffers;
} surf;
static void foot_ik(uintptr_t him, uint64_t frame, int posing) {   /* (posing: a loop played where he stands) */
    float pos[3];
    if (surf.pose || pillion_riding()) {
        fik_drop=fik_dy[0]=fik_dy[1]=0;
        for (int i=0;i<2;i++) {
            fik_n[i][0]=fik_n[i][2]=0;
            fik_n[i][1]=1;
        }
        drawn_contact.drop=0;
        return;
    }
    if (lonk_swim || !dry_weight || !him || !read_mem(him + ACTOR_POS, pos, sizeof pos)) return;
    float cell[3];
    for (int r = 0; r < 3; r++) cell[r] = 10 * floorf(pos[r] / 10);
    fik_trace_step(frame);
    /* Read before IK: lifting a toe out of the floor must not make the
       next frame lower his waist again. */
    if (sneak_release > 0) {
        float w[3], l[3], r[3];
        int src;
        if (body_bone(1,12,cell,frame,w,&src) && body_bone(1,6,cell,frame,l,&src) && body_bone(1,7,cell,frame,r,&src)) {
            sneak_fit = fminf(.55f, fmaxf(0, .94f - (w[1]-fminf(l[1],r[1]))));
            sneak_fit_frame = frame;
        }
    }
    int on = !foot_ik_off && !lonk_climb && !lonk_swim && !lonk_air && !posing;
    float target[2] = {0, 0}, tn[2][3] = {{0, 1, 0}, {0, 1, 0}};
    /* (the ground as one slope through 5 rays around him, 0.35 m out: one ray right under each foot followed every
       bump and crease of rocky ground, and his legs twitched through them (the user: only on rock, never on grass)) */
    float g0, gx = 0, gz = 0;
    int have = 0;
    if (on && ray_floor(pos[0], pos[2], pos[1] + 0.8f, pos[1] - 1.0f, &g0, NULL)) {
        static const float ox[4] = {0.35f, -0.35f, 0, 0}, oz[4] = {0, 0, 0.35f, -0.35f};
        float h[4], sum = g0;
        int got[4], n = 1;
        for (int q = 0; q < 4; q++) {
            got[q] = ray_floor(pos[0] + ox[q], pos[2] + oz[q], pos[1] + 0.8f, pos[1] - 1.0f, &h[q], NULL) && fabsf(h[q] - g0) < 0.45f;
            if (got[q]) { sum += h[q]; n++; }
        }
        /* (each way's slope from the pair, or one side and the middle) */
        gx = got[0] && got[1] ? (h[0] - h[1]) / 0.7f : got[0] ? (h[0] - g0) / 0.35f : got[1] ? (g0 - h[1]) / 0.35f : 0;
        gz = got[2] && got[3] ? (h[2] - h[3]) / 0.7f : got[2] ? (h[2] - g0) / 0.35f : got[3] ? (g0 - h[3]) / 0.35f : 0;
        float mx = 0, mz = 0;   /* (the plane through the mean of the points it has) */
        for (int q = 0; q < 4; q++) if (got[q]) { mx += ox[q]; mz += oz[q]; }
        g0 = sum / n - gx * mx / n - gz * mz / n;
        float steep = sqrtf(gx * gx + gz * gz);
        if (steep > 1.2f) { gx *= 1.2f / steep; gz *= 1.2f / steep; }   /* (50 degrees at most) */
        have = 1;
    }
    {   /* (the grade for his walk and run's slope clips: the mod blends them in from 15 degrees) */
        float rot[9], g = 0;
        if (have && read_mem(him + ACTOR_ROT, rot, sizeof rot)) {
            float l = hypotf(rot[2], rot[8]);
            if (l > 0.1f) g = -atanf((gx * rot[2] + gz * rot[8]) / l) * 57.2958f;
        }
        lonk_grade += (g - lonk_grade) * 0.15f;
        if (lonk_grade > 45) lonk_grade = 45;
        if (lonk_grade < -45) lonk_grade = -45;
    }
    float stride[2] = {0}, lift[2] = {0}, lower[2] = {0};
    if (have) {
        for (int k = 0; k < 5; k++) {
            struct body_model *m = &body_models[1][k];
            if (!m->model || frame - m->changed > 1 || m->leg[0] < 0) continue;
            uintptr_t pal = m->palette + (m->cur ? m->copy : 0);
            for (int side = 0; side < 2; side++) {
                float ma[12], mt[12], A[3], T[3];
                if (!read_mem(pal + (uintptr_t)m->leg[side * 6 + 4] * 0x30, ma, sizeof ma) || !read_mem(pal + (uintptr_t)m->leg[side * 6 + 5] * 0x30, mt, sizeof mt) ||
                    !joint_at(m, ma, m->leg[side * 6 + 4], A) || !joint_at(m, mt, m->leg[side * 6 + 5], T)) continue;
                float x = (A[0] + T[0]) / 2 + cell[0] - pos[0], z = (A[2] + T[2]) / 2 + cell[2] - pos[2];
                if (sneak_release > 0 && drawn_contact.drop == 0) {
                    float floor_y;
                    if (ray_height(T[0]+cell[0], T[2]+cell[2], g0+.4f, g0-.4f, &floor_y))
                        lift[side] = fminf(.22f, fmaxf(0, floor_y+.02f - (T[1]+cell[1]+fik_drop+fik_dy[side])));
                }
                if (drawn_contact.drop > 0) {
                    struct contact_pose c = drawn_contact;
                    float along = c.fx*x + c.fz*z;
                    /* Restore the foot under the pitching body. For a stop, extend the
                       leading foot while the other catches up. Sample the slope there. */
                    float reach = side == c.lead ? 0.31f : -0.23f;
                    float offset = c.brace * fminf(0.32f, fmaxf(-0.32f, reach - along));
                    /* The outgoing run may have both feet airborne. A bend alone
                       preserves that clearance. Plant one toe at the new contact
                       point, without stretching the leg or pulling down a swing foot. */
                    stride[side] = c.back + offset;
                    lift[side] = c.drop + sinf(c.lean)*along + offset*(gx*c.fx + gz*c.fz);
                    /* Measure at the toe after the foot rotates back to the slope.
                       A root-relative floor is several cm off even on a gentle bank. */
                    float up[3] = {sinf(c.lean)*c.fx, cosf(c.lean), sinf(c.lean)*c.fz};
                    float normal[3] = {-gx, 1, -gz}, rot[9], toe[3];
                    float rel[3] = {T[0]-A[0], T[1]-A[1], T[2]-A[2]};
                    rot_between(up, normal, rot);
                    turn(rot, rel, toe);
                    float tx = A[0]+toe[0]+cell[0]+stride[side]*c.fx;
                    float tz = A[2]+toe[2]+cell[2]+stride[side]*c.fz;
                    float floor_y;
                    if (ray_height(tx, tz, g0+0.4f, g0-0.4f, &floor_y)) {
                        float predicted = A[1]+toe[1]+cell[1]+lift[side]+fik_drop+fik_dy[side];
                        float gap = predicted-floor_y-0.025f;
                        lift[side] += c.plant*fminf(0.10f, fmaxf(0, -gap));
                        lower[side] = fminf(0.38f, fmaxf(0, gap));
                    }
                }
                float dy = gx * x + gz * z;   /* (the slope's height at the foot, from the height under him) */
                target[side] = dy < -0.35f ? -0.35f : dy > 0.35f ? 0.35f : dy;
                float nl = sqrtf(gx * gx + 1 + gz * gz);
                tn[side][0] = -gx / nl; tn[side][1] = 1 / nl; tn[side][2] = -gz / nl;
                if (fik_ntrace_n < 40 && side == 0) { fik_ntrace_n++; fprintf(stderr, "[fik] f=%llu L dy %+.3f slope %+.2f %+.2f\n", (unsigned long long)frame, dy, gx, gz); }
            }
            break;
        }
    }
    if (drawn_contact.plant > 0) {
        int support = drawn_contact.brace > 0.25f ? drawn_contact.lead : lower[1] < lower[0];
        float shared = fminf(lower[0],lower[1]);
        for (int side = 0; side < 2; side++) {
            float extra = side == support ? fminf(0.07f, lower[side]-shared) : 0;
            lift[side] -= (shared + extra)*drawn_contact.plant;
        }
    }
    if (dry_weight < 1) for (int side = 0; side < 2; ++side) {
        lift[side] *= dry_weight;
        stride[side] *= dry_weight;
        target[side] *= dry_weight;
        for (int k = 0; k < 3; ++k) tn[side][k] = (k == 1)*(1-dry_weight) + dry_weight*tn[side][k];
    }
    float lowest = target[0] < target[1] ? target[0] : target[1], want = on && lowest < 0 ? -lowest * 0.5f : 0;
    fik_drop += ((want > 0.15f ? 0.15f : want) - fik_drop) * 0.1f;
    int any = fik_drop > 0.003f || drawn_contact.drop > 0 || lift[0] > 0 || lift[1] > 0;
    for (int side = 0; side < 2; side++) {
        fik_dy[side] += (target[side] - fik_dy[side]) * 0.35f;
        for (int r = 0; r < 3; r++) fik_n[side][r] += (tn[side][r] - fik_n[side][r]) * 0.35f;
        if (fabsf(fik_dy[side]) > 0.003f || fik_n[side][1] < 0.999f) any = 1;
    }
    if (!have || !guard_support(him,frame,cell,lift)) plant=(struct guard_foot){0};
    if (plant.side || plant.lead[0] || plant.lead[1] || lift[0]>.0001f || lift[1]>.0001f) any=1;
    if (!any) return;
    fik_frames++;
    for (int k = 0; k < 5; k++) {
        struct body_model *m = &body_models[1][k];
        if (!m->model || frame - m->changed > 6 || m->leg[0] < 0) continue;
        for (int b = 0; b < 2; b++) {
            if (plant.frame==frame && (m->changed!=frame || b!=m->cur)) continue;
            if (b && !m->copy) continue;
            uintptr_t pal = m->palette + (b ? m->copy : 0);
            float first[12];
            if (!read_mem(pal + (uintptr_t)m->leg[0] * 0x30, first, sizeof first) || !memcmp(first, m->leg_mark[b], sizeof first)) continue;   /* (still ours) */
            for (int side = 0; side < 2; side++) {
                float mats[6][12];
                if (!leg_ik(m, pal, side, fik_dy[side] + fik_drop + lift[side], fik_n[side], stride[side], mats)) continue;   /* (his body went down by the drop: the feet come back up by it) */
                int finite = 1;
                for (int j = 0; j < 6; j++)
                    for (int k = 0; k < 12; k++) finite &= !!isfinite(mats[j][k]);
                if (!finite) { fik_fails++; continue; }
                for (int j = 0; j < 6; j++) {
                    if (write_mem(pal + (uintptr_t)m->leg[side * 6 + j] * 0x30, mats[j], sizeof mats[j])) fik_writes++; else fik_fails++;
                }
                if (side == 0) memcpy(m->leg_mark[b], mats[0], sizeof mats[0]);
            }
        }
    }
}
/* "survey lonk shake on|off": a flicker meter, every frame: both Links' knees, ankles and toes from their waist, how hard
   each jerks (the change of its velocity, cm a frame per frame) and how often it turns back on itself (a flicker goes
   back and forth), and how much the foot IK's own lift jumped. A line every 60 frames, him and you side by side. */
static int shake_on;
static float shake_prev[2][6][2][3];   /* (who, part, 1 and 2 frames ago) */
static float shake_acc_prev[2][6][3];
static int shake_have[2][6];
static double shake_sum[2][6]; static float shake_max[2][6]; static unsigned shake_flips[2][6], shake_n[2][6], shake_frames;
static float shake_ik_last[2]; static double shake_ik_sum; static float shake_ik_max; static uint64_t shake_last_frame;
static unsigned lonk_stat_detour, lonk_stat_boxed;   /* (declared again below, with the steering stats) */
static float lonk_want_off; static int lonk_want_why;   /* (his facing: how far the way he wants to face was from it, degrees; why: 0 the way he goes, 1 you, 2 your way, 3 his enemy) */
struct jerk { float p1[3], p2[3], a1[3]; int have; double sum; float max; unsigned flips, n; };
static const char *shake_who, *shake_part; static uint64_t shake_f; static unsigned shake_events; static float shake_slope;
static void shake_event(float al, float pl) {   /* (one hard jerk that went back on itself: say it now, at most 6 a second) */
    static uint64_t last_f; static unsigned in_s;
    if (shake_f / 30 != last_f / 30) in_s = 0;
    last_f = shake_f;
    if (in_s++ >= 6) return;
    shake_events++;
    fprintf(stderr, "[shake!] f=%llu %s %s jerked %.0f then %.0f back (gait %d, slope %.0f deg, ik lift L %+.2f R %+.2f drop %.2f, climb %d air %d, detours %u boxed %u, wants to face %+.0f off (%d))\n",
            (unsigned long long)shake_f, shake_who, shake_part, pl, al, lonk_gait, shake_slope, fik_dy[0], fik_dy[1], fik_drop, lonk_climb, lonk_air, lonk_stat_detour, lonk_stat_boxed, lonk_want_off, lonk_want_why);
}
static struct jerk shake_root[2][4];   /* (who: root sideways+forward, root up, facing (degrees), drawn waist in the world) */
static void jerk_add(struct jerk *j, const float v[3], float scale) {   /* (a reset have = 0 restarts it) */
    if (j->have >= 2) {
        float a[3], al = 0, dot = 0, pl = 0;
        for (int r = 0; r < 3; r++) { a[r] = v[r] - 2 * j->p1[r] + j->p2[r]; al += a[r] * a[r]; dot += a[r] * j->a1[r]; pl += j->a1[r] * j->a1[r]; }
        al = sqrtf(al) * scale; pl = sqrtf(pl) * scale;
        j->sum += al; j->n++;
        if (al > j->max) j->max = al;
        if (al > 3 && pl > 3 && dot * scale * scale < -0.5f * pl * al) { j->flips++; if (al > 20 && pl > 20) shake_event(al, pl); }
        memcpy(j->a1, a, sizeof a);
    }
    memcpy(j->p2, j->p1, sizeof j->p1); memcpy(j->p1, v, sizeof j->p1);
    if (j->have < 2) j->have++;
}
static void shake_step(uintptr_t player, uintptr_t him, uint64_t frame, const char *gait) {
    static const int parts[6] = {10, 11, 8, 9, 6, 7};   /* (knee L R, ankle L R, toe L R) */
    static const char *const names[6] = {"knee L", "knee R", "ankle L", "ankle R", "toe L", "toe R"};
    if (frame != shake_last_frame + 1) { memset(shake_have, 0, sizeof shake_have); for (int w = 0; w < 2; w++) for (int q = 0; q < 4; q++) shake_root[w][q].have = 0; }   /* (a skipped frame: start over) */
    shake_last_frame = frame;
    uintptr_t who[2] = {him, player};
    shake_f = frame; shake_slope = acosf(fminf(1, fik_n[0][1])) * 57.3f;
    for (int w = 0; w < 2; w++) {
        float pos[3], cell[3], waist[3];
        int from;
        if (!who[w] || !read_mem(who[w] + ACTOR_POS, pos, sizeof pos)) continue;
        for (int r = 0; r < 3; r++) cell[r] = 10 * floorf(pos[r] / 10);
        int bw = w ? 0 : 1;   /* (body_bone: 0 you, 1 him) */
        {   /* (the root: where the game has him, his facing; then his drawn waist) */
            float rot[9], hz[3] = {pos[0], 0, pos[2]}, vt[3] = {0, pos[1], 0}, fa[3] = {0, 0, 0};
            if (read_mem(who[w] + ACTOR_ROT, rot, sizeof rot)) fa[0] = atan2f(rot[2], rot[8]) * 57.2958f;
            if (shake_root[w][2].have) fa[0] = shake_root[w][2].p1[0] + remainderf(fa[0] - shake_root[w][2].p1[0], 360);   /* (no jump at +-180, however far it has wound) */
            shake_who = w ? "you" : "him";
            shake_part = "body sideways"; jerk_add(&shake_root[w][0], hz, 100);
            shake_part = "body height"; jerk_add(&shake_root[w][1], vt, 100);
            shake_part = "facing (deg)"; jerk_add(&shake_root[w][2], fa, 1);
        }
        if (!body_bone(bw, 12, cell, frame, waist, &from)) { memset(shake_have[w], 0, sizeof shake_have[w]); continue; }
        shake_part = "drawn waist"; jerk_add(&shake_root[w][3], waist, 100);
        for (int k = 0; k < 6; k++) {
            float b[3], o[3];
            if (!body_bone(bw, parts[k], cell, frame, b, &from)) { shake_have[w][k] = 0; continue; }
            for (int r = 0; r < 3; r++) o[r] = b[r] - waist[r];
            if (shake_have[w][k] >= 2) {
                float a[3], al = 0, dot = 0, pl = 0;
                for (int r = 0; r < 3; r++) { a[r] = o[r] - 2 * shake_prev[w][k][0][r] + shake_prev[w][k][1][r]; al += a[r] * a[r]; dot += a[r] * shake_acc_prev[w][k][r]; pl += shake_acc_prev[w][k][r] * shake_acc_prev[w][k][r]; }
                al = sqrtf(al) * 100;
                shake_sum[w][k] += al; shake_n[w][k]++;
                if (al > shake_max[w][k]) shake_max[w][k] = al;
                if (al > 3 && sqrtf(pl) * 100 > 3 && dot < -0.5f * sqrtf(pl) * al / 100) {   /* (hard, and back the other way) */
                    shake_flips[w][k]++;
                    if (al > 25 && sqrtf(pl) * 100 > 25) { shake_who = w ? "you" : "him"; shake_part = names[k]; shake_event(al, sqrtf(pl) * 100); }
                }
                memcpy(shake_acc_prev[w][k], a, sizeof a);
            }
            memcpy(shake_prev[w][k][1], shake_prev[w][k][0], sizeof o);
            memcpy(shake_prev[w][k][0], o, sizeof o);
            if (shake_have[w][k] < 2) shake_have[w][k]++;
        }
    }
    for (int side = 0; side < 2; side++) {
        float d = fabsf(fik_dy[side] + fik_drop - shake_ik_last[side]) * 100;
        shake_ik_sum += d; if (d > shake_ik_max) shake_ik_max = d;
        shake_ik_last[side] = fik_dy[side] + fik_drop;
    }
    if (++shake_frames < 60) return;
    char line[1200];
    int len = snprintf(line, sizeof line, "[shake] f=%llu him %s, ik lift jumps avg %.2f max %.2f cm, drop %.2f |", (unsigned long long)frame, gait,
                       shake_ik_sum / (2 * shake_frames), shake_ik_max, fik_drop);
    for (int w = 0; w < 2; w++) {
        len += snprintf(line + len, sizeof line - len, " %s:", w ? "you" : "him");
        static const char *const rn[4] = {"root", "rootup", "facing", "waist"};
        for (int q = 0; q < 4; q++) {
            struct jerk *j = &shake_root[w][q];
            len += snprintf(line + len, sizeof line - len, " %s %.1f/%.0f/%u", rn[q], j->n ? j->sum / j->n : 0, j->max, j->flips);
            j->sum = 0; j->max = 0; j->flips = 0; j->n = 0;
        }
        for (int k = 0; k < 6 && len < (int)sizeof line - 60; k++)
            len += snprintf(line + len, sizeof line - len, " %s %.1f/%.0f/%u", names[k], shake_n[w][k] ? shake_sum[w][k] / shake_n[w][k] : 0, shake_max[w][k], shake_flips[w][k]);
        len += snprintf(line + len, sizeof line - len, " |");
    }
    fprintf(stderr, "%s\n", line);
    memset(shake_sum, 0, sizeof shake_sum); memset(shake_max, 0, sizeof shake_max); memset(shake_flips, 0, sizeof shake_flips); memset(shake_n, 0, sizeof shake_n);
    shake_frames = 0; shake_ik_sum = 0; shake_ik_max = 0;
}
/* The parts of one body (bone: where each is, has: which, a bit each), as the body log writes them, onto line: each one
   from his feet (r right, u up, f forward, as he faces), against the wall (wall_way: into it; NULL, the way he faces),
   the floor and the water, and IN if a ray from his chest to it hits something on the way. (The recorder's marks too.) */
static int body_text(char *line, int len, int size, const float pos[3], const float face[2], const float wall_way[2], float bone[BODY_PARTS][3], unsigned has,
                     const uint8_t from_of[BODY_PARTS]) {
    static const char froms[] = "bhula";   /* (body, head, upper, lower, arm) */
    int have_chest = has >> BODY_CHEST & 1, shown = 0;
    const float *chest = bone[BODY_CHEST];
    float fx = face[0], fz = face[1], rx = -fz, rz = fx;   /* (his right, as he faces: +x for facing +z) */
    float dx = wall_way ? wall_way[0] : fx, dz = wall_way ? wall_way[1] : fz;   /* (into the wall) */
    for (int p = 0; p < BODY_PARTS - 1 && len < size - 140; p++) {
        if (!(has >> p & 1)) continue;
        const float *b = bone[p];
        int from = from_of[p] < 5 ? from_of[p] : 0;
        shown++;
        float ox = b[0] - pos[0], oy = b[1] - pos[1], oz = b[2] - pos[2];
        char wall[16] = "-", floor_[16] = "-", water[16] = "", in[4] = "";
        float h, wh, hit[3];
        float f1[3] = {b[0] - dx * 0.8f, b[1], b[2] - dz * 0.8f}, t1[3] = {b[0] + dx * 1.2f, b[1], b[2] + dz * 1.2f};
        if (ray_cast(f1, t1, hit, NULL)) snprintf(wall, sizeof wall, "%+.2f", (hit[0] - b[0]) * dx + (hit[2] - b[2]) * dz);
        if (ray_floor(b[0], b[2], b[1] + 0.6f, b[1] - 3, &h, NULL)) snprintf(floor_, sizeof floor_, "%+.2f", b[1] - h);
        if (water_surface(b[0], b[2], b[1] + 3, b[1] - 3, &wh)) snprintf(water, sizeof water, " water%+.2f", wh - b[1]);
        if (have_chest && ray_cast(chest, b, hit, NULL)) strcpy(in, " IN");
        len += snprintf(line + len, size - len, " | %s r%+.2f u%.2f f%+.2f wall%s floor%s%s%s (%c)", body_names[p], ox * rx + oz * rz, oy, ox * fx + oz * fz,
                        wall, floor_, water, in, froms[from]);
    }
    if (!shown) len += snprintf(line + len, size - len, " nothing drawn lately");
    return len;
}
static void body_line(int w, const char *who, uintptr_t actor, const float wall_way[2], const float face[2], const char *doing, uint64_t frame) {
    float pos[3], cell[3], bone[BODY_PARTS][3];
    uint8_t from_of[BODY_PARTS] = {0};
    unsigned has = 0;
    if (!actor || !read_mem(actor + ACTOR_POS, pos, sizeof pos)) return;
    for (int r = 0; r < 3; r++) cell[r] = 10 * floorf(pos[r] / 10);
    for (int p = 0; p < BODY_PARTS; p++) {
        int from;
        if (body_bone(w, p, cell, frame, bone[p], &from)) { has |= 1u << p; from_of[p] = (uint8_t)from; }
    }
    char line[2000];
    int len = snprintf(line, sizeof line, "[body] %s %s at %.2f,%.2f,%.2f facing %.2f,%.2f:", who, doing, pos[0], pos[1], pos[2], face[0], face[1]);
    body_text(line, len, sizeof line, pos, face, wall_way, bone, has, from_of);
    fprintf(stderr, "%s\n", line);
}
static void body_report(uintptr_t player, uint64_t frame) {
    uintptr_t him = 0;
    for (unsigned i = 0; i < stalker_count; i++) if (is_lonk_name(stalkers[i].name)) him = stalkers[i].actor;
    char doing[96];
    float rot[9], yface[2] = {0, 1}, hface[2] = {0, 1};
    if (read_mem(player + ACTOR_ROT, rot, sizeof rot)) { float l = hypotf(rot[2], rot[8]); if (l > 0.1f) { yface[0] = rot[2] / l; yface[1] = rot[8] / l; } }
    if (him && read_mem(him + ACTOR_ROT, rot, sizeof rot)) { float l = hypotf(rot[2], rot[8]); if (l > 0.1f) { hface[0] = rot[2] / l; hface[1] = rot[8] / l; } }
    snprintf(doing, sizeof doing, "(%s)", lonk_you_climb ? "climbing" : "not climbing");
    body_line(0, "you", player, NULL, yface, doing, frame);
    if (him) {
        static const char *const ways[] = {"still", "up", "down", "left", "right"};
        float in[2] = {-climb_n[0], -climb_n[1]};
        if (lonk_climb) snprintf(doing, sizeof doing, "(climb %d %s, %.2f m/s up, %.2f sideways, %.2f m off, leaning %.0f deg)", lonk_climb, ways[lonk_climb_clip], climb_vy,
                                 climb_side_v * climb_side_dir, lonk_climb_gap - climb_fit_d, climb_tilt * 57.3f);
        else snprintf(doing, sizeof doing, "(gait %d)", lonk_gait);
        body_line(1, "him", him, lonk_climb ? in : NULL, hface, doing, frame);
    }
}
/* ===== OBSERVATORY (a recording and analysis tool: capture only, nothing here changes what he does) =====
   Phase 0 probes. "survey peek ray <you|him> sx sy sz ex ey ez": one physics ray between two points given relative to
   that Link's feet, with what the query leaves behind (hit, normal, fraction, layer, body). "survey peek column <you|him>
   dx dz top bottom": every surface along a vertical line, down from top and up from bottom (each cast starts just past
   the last hit), to learn what a ray does from inside rock and whether it sees back faces. */
/* The observatory's own copy of ray_cast (his code's casts and its ray_last stay untouched): same query, its own buffer,
   and the two words the cliff-check node sets to 1 (+0x90, +0x114) can be set for tests ("survey peek rayflags a b") */
static _Alignas(16) uint8_t obs_q[0x200];
static uint32_t obs_q90 = 1, obs_q114 = 1, obs_poke_off, obs_poke_val, obs_faces;   /* (obs_faces: +0x84, 1 = only faces turned toward the ray, 2 = only faces turned away, 0 both: the cast ORs it into Havok's ray flags) */
static int obs_ray(const float s[3], const float e[3], float hit[3], float n[3], float *frac, uint32_t *layer) {
    static int checked;
    if (!checked) { float h0[3]; ray_cast(s, s, h0, NULL); checked = 1 + (ray_last != NULL); }   /* (once: ray_cast checks the code and tables) */
    if (checked != 2) return 0;
    static const uint32_t w_cast[] = {0x39446008, 0x37184b08, 0xa9ba7bfd, 0xa9016ffc, 0x910003fd, 0xa90267fa};
    bool (*cast)(void *, int) = (bool (*)(void *, int))game_fn(0x1952a4, w_cast, 6);
    if (!cast) return 0;
    uint8_t *q = obs_q;
    memset(q, 0, sizeof obs_q);
    uintptr_t vt = survey_main + 0x361da10 + 0x10, filter = (uintptr_t)(q + 0x128), filter_vt = survey_main + 0x3929490 + 0x10;
    float fraction = -1;
    uint64_t layers = ray_layers, low = 0xffffffffull, all = ~0ull, one64 = 1;
    memcpy(q, &vt, 8); memcpy(q + 0x08, s, 12); memcpy(q + 0x14, e, 12); memcpy(q + 0x3c, &fraction, 4);
    memcpy(q + 0x60, &filter, 8); memcpy(q + 0x90, &obs_q90, 4); memcpy(q + 0x114, &obs_q114, 4);
    memcpy(q + 0x128, &filter_vt, 8); memcpy(q + 0x130, &layers, 8); memcpy(q + 0x138, &low, 8); memcpy(q + 0x140, &all, 8);
    memcpy(q + 0x150, &one64, 8);
    memcpy(q + 0x84, &obs_faces, 4);
    if (obs_poke_off) memcpy(q + obs_poke_off, &obs_poke_val, 4);
    int got = cast(q, 0);
    if (got) { memcpy(hit, q + 0x24, 12); for (int k = 0; k < 3; k++) if (!isfinite(hit[k])) got = 0; }
    if (got && n) memcpy(n, q + 0x30, 12);
    if (frac) memcpy(frac, q + 0x3c, 4);
    if (layer) { *layer = 0; if (got) memcpy(layer, q + 0x48, 4); }
    return got;
}
static uintptr_t obs_hit_actor(void) {   /* (the actor whose body the last obs_ray hit, as ray_hit_actor reads it) */
    uintptr_t body = 0; memcpy(&body, obs_q + 0x170, 8);
    uintptr_t holder = body ? read_ptr(body + 0x110) : 0;
    if (!holder) return 0;
    uintptr_t link = holder + 0x18, object = read_ptr(link + 8);
    uint32_t id = 0, now = 0;
    if (!object || !read_mem(link + 0x10, &id, 4) || id == 0xffffffffu || !read_mem(object + 0x48, &now, 4) || now != id) return 0;
    return read_ptr(object + 0x40);
}
/* Only the world's own geometry for the rock tests: a hit on an actor's body (gear, his fused rocks, an enemy, a thing
   you carry) is passed through and the cast goes on (static rock and ground have no actor). obs_skipped counts them,
   obs_skipped_name keeps the last one's name. */
static unsigned obs_skipped; static char obs_skipped_name[ACTOR_NAME_CAP];
static int obs_ray_static(const float s0[3], const float e[3], float hit[3], float n[3]) {
    float a[3] = {s0[0], s0[1], s0[2]}, d[3] = {e[0] - s0[0], e[1] - s0[1], e[2] - s0[2]};
    float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (len <= 0) return 0;
    for (int k = 0; k < 6; k++) {
        if (!obs_ray(a, e, hit, n, NULL, NULL)) return 0;
        uintptr_t act = obs_hit_actor();
        if (!act) return 1;
        obs_skipped++;
        if (!actor_name_at(act, obs_skipped_name)) snprintf(obs_skipped_name, sizeof obs_skipped_name, "%#llx", (unsigned long long)act);
        for (int q = 0; q < 3; q++) a[q] = hit[q] + d[q] / len * 0.002f;
    }
    return 0;
}
#ifdef LONK_DEBUG_PROBES
/* "survey peek hunt <cam|pad|reread>": a whole-memory search on its own thread (never the game's: deep walks there froze
   the game twice), over resident read-write pages only, writing candidates to obs_hunt.txt (reread: the same addresses
   again -> obs_hunt2.txt) for the tools to compare. cam: {position, look-at, up} (9 floats: |up| = 1, position within
   40 m of you, look-at 0.3-40 m from it; sead's LookAtCamera keeps them so). pad: a 40-byte NpadState as input.c hands it
   to the game {int64 sampling, u64 buttons, int32 lx ly rx ry, u32 attributes = 1, 0}. */
static _Atomic int obs_hunt_busy;
static int obs_hunt_mode; static float obs_hunt_at[3];
static void obs_hunt_line(FILE *f, int mode, uintptr_t a, const uint8_t *p) {
    if (mode == 1) { const float *v = (const float *)p; fprintf(f, "%llx %.3f %.3f %.3f %.3f %.3f %.3f %.4f %.4f %.4f %.4f %.4f %.4f\n", (unsigned long long)a, v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9], v[10], v[11]); }
    else { int64_t smp; uint64_t b; int32_t ax[4]; uint32_t at[2]; memcpy(&smp, p, 8); memcpy(&b, p + 8, 8); memcpy(ax, p + 16, 16); memcpy(at, p + 32, 8);
           fprintf(f, "%llx %lld %llx %d %d %d %d %u %u\n", (unsigned long long)a, (long long)smp, (unsigned long long)b, ax[0], ax[1], ax[2], ax[3], at[0], at[1]); }
}
static void *obs_hunt_main(void *unused) {
    (void)unused;
    const char *home = getenv("HOME"); char path[PATH_MAX], path2[PATH_MAX];
    snprintf(path, sizeof path, "%s/Library/Logs/MacNativeGames/obs_hunt.txt", home ? home : "/tmp");
    snprintf(path2, sizeof path2, "%s/Library/Logs/MacNativeGames/obs_hunt2.txt", home ? home : "/tmp");
    uint64_t t0 = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    unsigned found = 0; unsigned long long scanned = 0;
    if (obs_hunt_mode == 3) {   /* reread: mode word on the first line */
        FILE *in = fopen(path, "r"), *out = fopen(path2, "w");
        char line[400]; int mode = 1;
        if (in && out && fgets(line, sizeof line, in)) { sscanf(line, "# mode %d", &mode); fputs(line, out); }
        while (in && out && fgets(line, sizeof line, in)) {
            unsigned long long a = strtoull(line, NULL, 16); uint8_t p[48];
            if (a && read_mem((uintptr_t)a, p, sizeof p)) { obs_hunt_line(out, mode, (uintptr_t)a, p); found++; }
        }
        if (in) fclose(in);
        if (out) fclose(out);
        fprintf(stderr, "[obs] hunt reread: %u -> %s\n", found, path2);
        atomic_store(&obs_hunt_busy, 0); return NULL;
    }
    FILE *f = fopen(path, "w");
    if (!f) { atomic_store(&obs_hunt_busy, 0); return NULL; }
    fprintf(f, "# mode %d at %.3f %.3f %.3f\n", obs_hunt_mode == 4 ? 2 : obs_hunt_mode, obs_hunt_at[0], obs_hunt_at[1], obs_hunt_at[2]);
    static uint8_t buf[1 << 20];
    int disp[(1 << 20) / 4096];
    mach_vm_address_t addr = 0;
    natural_t depth = 0;
    const vm_size_t page = vm_page_size;
    while (found < 20000) {
        mach_vm_size_t size = 0; vm_region_submap_info_data_64_t info; mach_msg_type_number_t count = VM_REGION_SUBMAP_INFO_COUNT_64;
        if (mach_vm_region_recurse(mach_task_self(), &addr, &size, &depth, (vm_region_recurse_info_t)&info, &count) != KERN_SUCCESS) break;
        if (info.is_submap) { depth++; continue; }
        if ((info.protection & (VM_PROT_READ | VM_PROT_WRITE)) == (VM_PROT_READ | VM_PROT_WRITE) && info.pages_resident > 0 &&
            !(addr <= (uintptr_t)buf && (uintptr_t)buf < addr + size)) {
            for (mach_vm_address_t w = addr; w < addr + size && found < 20000; w += sizeof buf) {
                mach_vm_size_t len = addr + size - w; if (len > sizeof buf) len = sizeof buf;
                mach_vm_size_t pages = len / page, dn = pages;
                if (mach_vm_page_range_query(mach_task_self(), w, len, (mach_vm_address_t)disp, &dn) != KERN_SUCCESS) continue;
                for (mach_vm_size_t pg = 0; pg < dn && pg < pages; pg++) {
                    if (!(disp[pg] & VM_PAGE_QUERY_PAGE_PRESENT)) continue;
                    mach_vm_size_t got = 0;
                    if (mach_vm_read_overwrite(mach_task_self(), w + pg * page, page, (mach_vm_address_t)buf, &got) != KERN_SUCCESS || got != page) continue;
                    scanned += page;
                    if (obs_hunt_mode == 1) {
                        for (size_t i = 0; i + 48 <= page; i += 4) {
                            const float *v = (const float *)(buf + i);
                            if (!(v[7] > 0.3f && v[7] < 1.0001f)) continue;
                            float u2 = v[6] * v[6] + v[7] * v[7] + v[8] * v[8];
                            if (!(u2 > 0.98f && u2 < 1.02f)) continue;
                            float d0 = v[0] - obs_hunt_at[0], d1 = v[1] - obs_hunt_at[1], d2 = v[2] - obs_hunt_at[2];
                            if (!(d0 * d0 + d1 * d1 + d2 * d2 < 1600)) continue;
                            float e0 = v[3] - v[0], e1 = v[4] - v[1], e2 = v[5] - v[2], l2 = e0 * e0 + e1 * e1 + e2 * e2;
                            if (!(l2 > 0.09f && l2 < 1600)) continue;
                            obs_hunt_line(f, 1, (uintptr_t)(w + pg * page + i), buf + i); if (++found >= 20000) break;
                        }
                    } else {
                        for (size_t i = 0; i + 48 <= page; i += 8) {
                            uint32_t at[2]; memcpy(at, buf + i + 32, 8);
                            if (at[0] != 1 || at[1] != 0) continue;
                            int64_t smp; uint64_t b; int32_t ax[4]; memcpy(&smp, buf + i, 8); memcpy(&b, buf + i + 8, 8); memcpy(ax, buf + i + 16, 16);
                            if (smp < 100 || smp > 10000000000ll || b >= (1ull << 32)) continue;
                            int okax = 1, full = 0; for (int k = 0; k < 4; k++) { if (ax[k] < -32768 || ax[k] > 32767) okax = 0; if (ax[k] == 32767 || ax[k] == -32767) full = 1; }
                            if (!okax || (obs_hunt_mode == 4 && !full)) continue;
                            obs_hunt_line(f, 2, (uintptr_t)(w + pg * page + i), buf + i); if (++found >= 20000) break;
                        }
                    }
                }
            }
        }
        addr += size;
    }
    fclose(f);
    fprintf(stderr, "[obs] hunt %s: %u found in %.0f MB, %.1f s -> %s\n", obs_hunt_mode == 1 ? "cam" : obs_hunt_mode == 4 ? "padheld" : "pad", found, scanned / 1048576.0,
            (clock_gettime_nsec_np(CLOCK_UPTIME_RAW) - t0) / 1e9, path);
    atomic_store(&obs_hunt_busy, 0);
    return NULL;
}
/* "survey peek hunt find <hex u32>" (every 4-aligned word with that value, resident read-write memory, up to 4M),
   "hunt keep <hex>" / "hunt drop <hex>" (keep the candidates now equal / not equal to it), "hunt list" (up to 64 with the
   words around them -> obs_hunt.txt): narrowing on its own thread, to find fields that follow a key held or let go. */
static uintptr_t *obs_cand; static unsigned obs_cand_n; static uint32_t obs_find_val; static int obs_find_op;
static void *obs_find_main(void *unused) {
    (void)unused;
    uint64_t t0 = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    const unsigned cap = 4u << 20;
    if (!obs_cand) obs_cand = malloc(cap * sizeof *obs_cand);
    if (!obs_cand) { atomic_store(&obs_hunt_busy, 0); return NULL; }
    if (obs_find_op == 0) {
        static uint8_t buf[1 << 20]; int disp[(1 << 20) / 4096]; const vm_size_t page = vm_page_size;
        mach_vm_address_t addr = 0; natural_t depth = 0; obs_cand_n = 0;
        while (obs_cand_n < cap) {
            mach_vm_size_t size = 0; vm_region_submap_info_data_64_t info; mach_msg_type_number_t count = VM_REGION_SUBMAP_INFO_COUNT_64;
            if (mach_vm_region_recurse(mach_task_self(), &addr, &size, &depth, (vm_region_recurse_info_t)&info, &count) != KERN_SUCCESS) break;
            if (info.is_submap) { depth++; continue; }
            if ((info.protection & (VM_PROT_READ | VM_PROT_WRITE)) == (VM_PROT_READ | VM_PROT_WRITE) && info.pages_resident > 0 &&
                !(addr <= (uintptr_t)buf && (uintptr_t)buf < addr + size) && !(addr <= (uintptr_t)obs_cand && (uintptr_t)obs_cand < addr + size)) {
                for (mach_vm_address_t w = addr; w < addr + size && obs_cand_n < cap; w += sizeof buf) {
                    mach_vm_size_t len = addr + size - w; if (len > sizeof buf) len = sizeof buf;
                    mach_vm_size_t pages = len / page, dn = pages;
                    if (mach_vm_page_range_query(mach_task_self(), w, len, (mach_vm_address_t)disp, &dn) != KERN_SUCCESS) continue;
                    for (mach_vm_size_t pg = 0; pg < dn && pg < pages && obs_cand_n < cap; pg++) {
                        mach_vm_size_t got = 0;
                        if (!(disp[pg] & VM_PAGE_QUERY_PAGE_PRESENT) || mach_vm_read_overwrite(mach_task_self(), w + pg * page, page, (mach_vm_address_t)buf, &got) != KERN_SUCCESS || got != page) continue;
                        const uint32_t *v = (const uint32_t *)buf;
                        for (size_t i = 0; i < page / 4 && obs_cand_n < cap; i++) if (v[i] == obs_find_val) obs_cand[obs_cand_n++] = (uintptr_t)(w + pg * page + i * 4);
                    }
                }
            }
            addr += size;
        }
    } else if (obs_find_op == 1 || obs_find_op == 2) {
        unsigned k = 0;
        for (unsigned i = 0; i < obs_cand_n; i++) { uint32_t v; if (read_mem(obs_cand[i], &v, 4) && ((v == obs_find_val) == (obs_find_op == 1))) obs_cand[k++] = obs_cand[i]; }
        obs_cand_n = k;
    } else {
        const char *home = getenv("HOME"); char path[PATH_MAX];
        snprintf(path, sizeof path, "%s/Library/Logs/MacNativeGames/obs_hunt.txt", home ? home : "/tmp");
        FILE *f = fopen(path, "w");
        for (unsigned i = 0; f && i < obs_cand_n && i < 64; i++) {
            uint32_t v[16] = {0}; read_mem(obs_cand[i] - 16, v, sizeof v);
            fprintf(f, "%llx", (unsigned long long)obs_cand[i]);
            for (int k = 0; k < 16; k++) fprintf(f, " %08x", v[k]);
            fprintf(f, "\n");
        }
        if (f) fclose(f);
    }
    fprintf(stderr, "[obs] hunt %s %x: %u candidates, %.1f s\n", (const char *[]){"find", "keep", "drop", "list"}[obs_find_op], obs_find_val, obs_cand_n,
            (clock_gettime_nsec_np(CLOCK_UPTIME_RAW) - t0) / 1e9);
    atomic_store(&obs_hunt_busy, 0);
    return NULL;
}
#endif
/* The user's input, read-only, from the host's own statics (input.c, gamepad.m) found by name in the main executable's
   symbol table (static symbols are kept: nothing is stripped). Never calls anything there (runtime_gamepad_read clears
   the pressed edges: calling it would eat the user's presses). A build without one of them just has no such channel. */
struct obs_in_syms { const uint8_t *keys, *user_keys, *mouse_down, *key_axis; const uint64_t *key_button, *mouse_button, *pending; const float *mouse_rx, *mouse_ry;
                     const uint8_t *mouse_axis; const struct { uint64_t buttons; int32_t lx, ly, rx, ry; int connected; } *pad; int looked; };
static struct obs_in_syms obs_in;
static const void *obs_host_sym(const char *want) {
    const struct mach_header_64 *mh = (const struct mach_header_64 *)_dyld_get_image_header(0);
    intptr_t slide = _dyld_get_image_vmaddr_slide(0);
    const struct load_command *lc = (const void *)(mh + 1);
    const struct symtab_command *st = NULL; const struct segment_command_64 *linkedit = NULL;
    for (uint32_t i = 0; i < mh->ncmds; i++, lc = (const void *)((const uint8_t *)lc + lc->cmdsize)) {
        if (lc->cmd == LC_SYMTAB) st = (const void *)lc;
        if (lc->cmd == LC_SEGMENT_64 && !strcmp(((const struct segment_command_64 *)lc)->segname, "__LINKEDIT")) linkedit = (const void *)lc;
    }
    if (!st || !linkedit) return NULL;
    const uint8_t *base = (const uint8_t *)(linkedit->vmaddr + slide - linkedit->fileoff);
    const struct nlist_64 *sym = (const void *)(base + st->symoff);
    const char *names = (const char *)(base + st->stroff);
    for (uint32_t i = 0; i < st->nsyms; i++)
        if ((sym[i].n_type & N_TYPE) == N_SECT && !(sym[i].n_type & N_STAB) && !strcmp(names + sym[i].n_un.n_strx, want)) return (const void *)(sym[i].n_value + slide);
    return NULL;
}
static void obs_in_look(void) {
    if (obs_in.looked) return;
    obs_in.looked = 1;
    obs_in.keys = obs_host_sym("_keys"); obs_in.user_keys = obs_host_sym("_userKeys"); obs_in.mouse_down = obs_host_sym("_mouseDown");
    obs_in.key_axis = obs_host_sym("_keyAxis"); obs_in.key_button = obs_host_sym("_keyButton"); obs_in.mouse_button = obs_host_sym("_mouseButton");
    obs_in.pending = obs_host_sym("_pending"); obs_in.mouse_rx = obs_host_sym("_mouseRx"); obs_in.mouse_ry = obs_host_sym("_mouseRy");
    obs_in.mouse_axis = obs_host_sym("_mouseAxis"); obs_in.pad = obs_host_sym("_gamepadState");
    fprintf(stderr, "[obs] input: keys %s userKeys %s mouse %s map %s pad %s\n", obs_in.keys ? "ok" : "-", obs_in.user_keys ? "ok" : "-", obs_in.mouse_down ? "ok" : "-",
            obs_in.key_button && obs_in.key_axis ? "ok" : "-", obs_in.pad ? "ok" : "-");
}
static void obs_rock_point(const float b[3], int *in, float *deep, int *count) {
    /* every surface above (to 8 m) and the two nearest below, each: gap, top or underside, |n_y| */
    struct { float g, ny; int under; } up[24], dn[8]; int nu = 0, nd = 0, tops = 0, unders = 0, hi_under = 0; float hi = -INFINITY, top = b[1] + 8;
    for (int dir = 0; dir < 2; dir++) {
        float y = dir ? b[1] : top;
        obs_faces = 1;
        for (int k = 0; k < 10 && nu < 24; k++) {
            float s0[3] = {b[0], y, b[2]}, e0[3] = {b[0], dir ? top : b[1], b[2]}, hit[3], nn[3];
            if ((dir ? y >= top : y <= b[1]) || !obs_ray_static(s0, e0, hit, nn)) break;
            if (dir) unders++; else tops++;
            if (hit[1] > hi) { hi = hit[1]; hi_under = dir; }
            float nl = sqrtf(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]), ny = nl > 0 ? fabsf(nn[1]) / nl : 1;
            up[nu].g = hit[1] - b[1]; up[nu].under = dir; up[nu].ny = ny; nu++;
            y = hit[1] + (dir ? 0.002f : -0.002f);
        }
    }
    for (int kind = 1; kind <= 2; kind++) {
        float s0[3] = {b[0], b[1], b[2]}, e0[3] = {b[0], b[1] - 8, b[2]}, hit[3], nn[3];
        obs_faces = (uint32_t)kind;
        for (int k = 0; k < 3 && nd < 8; k++) {   /* (the nearest few of this kind) */
            if (!obs_ray_static(s0, e0, hit, nn)) break;
            float nl = sqrtf(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]), ny = nl > 0 ? fabsf(nn[1]) / nl : 1;
            dn[nd].g = b[1] - hit[1]; dn[nd].under = kind == 2; dn[nd].ny = ny; nd++;
            if (ny >= 0.25f) break;
            s0[1] = hit[1] - 0.002f;
        }
    }
    obs_faces = 0;
    *count = tops - unders + hi_under;
    /* nearest above, nearest below. An edge (a top and an underside within 3 cm: the line runs along where a rock's top
       meets its side; which is "nearer" flips with a millimetre) is skipped whole, near-wall faces included in finding
       it; then near-wall faces (|n_y| < 0.25: a vertical line only grazes them; the sideways rays judge walls) are passed */
    for (int i = 1; i < nu; i++) for (int j = i; j > 0 && up[j].g < up[j - 1].g; j--) { __typeof__(up[0]) t = up[j]; up[j] = up[j - 1]; up[j - 1] = t; }
    for (int i = 1; i < nd; i++) for (int j = i; j > 0 && dn[j].g < dn[j - 1].g; j--) { __typeof__(dn[0]) t = dn[j]; dn[j] = dn[j - 1]; dn[j - 1] = t; }
    int ia = 0, ib = 0;
    for (;;) {
        if (ia + 1 < nu && up[ia].under != up[ia + 1].under && up[ia + 1].g - up[ia].g < 0.03f) { ia += 2; continue; }
        if (ia < nu && up[ia].ny < 0.25f) { ia++; continue; }
        break;
    }
    for (;;) {
        if (ib + 1 < nd && dn[ib].under != dn[ib + 1].under && dn[ib + 1].g - dn[ib].g < 0.03f) { ib += 2; continue; }
        if (ib < nd && dn[ib].ny < 0.25f) { ib++; continue; }
        break;
    }
    int above_top = ia < nu && !up[ia].under, below_under = ib < nd && dn[ib].under;
    *in = above_top || below_under;
    if (!*in) { *deep = 0; return; }
    float d = INFINITY;
    if (ia < nu) d = up[ia].g * up[ia].ny;
    if (ib < nd && dn[ib].g * dn[ib].ny < d) d = dn[ib].g * dn[ib].ny;
    /* and sideways: inside, the way out through a steep face is across, not up or down: 8 rays out 1.5 m, faces turned
       away from the ray (the rock's outside, seen from within) */
    obs_faces = 2;
    for (int k = 0; k < 8; k++) {
        float ang = k * 0.785398f, e0[3] = {b[0] + sinf(ang) * 1.5f, b[1], b[2] + cosf(ang) * 1.5f}, hit[3], nn[3];
        if (obs_ray_static(b, e0, hit, nn)) { float h = hypotf(hit[0] - b[0], hit[2] - b[2]); if (h < d) d = h; }
    }
    obs_faces = 0;
    *deep = isfinite(d) ? d : 0;
}
