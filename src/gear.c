/* Place PouchPlayer with the game's own set-transform, as the menu does: 0x2ba758(actor, &arg, 0); arg = position, row-major
   rotation, scale, 8 zero bytes at +0x40, flags 7 at +0x48. Facing the player, where it already stands. */
static void pouch_place(uintptr_t player) {
    static const uint32_t w_set[] = {0xaa0103e8, 0x52800029, 0x1ac22121, 0xaa0803e2, 0x141c6b2b, 0x39408008};
    void (*set_transform)(uintptr_t, void *, int) = (void (*)(uintptr_t, void *, int))game_fn(0x2ba758, w_set, 6);
    if (!set_transform) { fprintf(stderr, "[survey] pouchplace: function mismatch\n"); return; }
    float pp[3] = {0};
    read_mem(player + ACTOR_POS, pp, sizeof pp);
    for (unsigned i = 0; i < stalker_count; i++) {
        if (strcmp(stalkers[i].name, "PouchPlayer")) continue;
        float pos[3];
        if (!read_mem(stalkers[i].actor + ACTOR_POS, pos, sizeof pos)) continue;
        float hx = pp[0] - pos[0], hz = pp[2] - pos[2], hl = hypotf(hx, hz);
        if (hl < 0.01f) { hx = 0; hz = 1; hl = 1; }
        hx /= hl; hz /= hl;
        struct { float pos[3], rot[9], scale[3]; uint8_t pad3c[4], zero40[8]; uint8_t flags; uint8_t pad[7]; } arg;
        _Static_assert(sizeof arg == 0x50, "set-transform argument is 0x50 bytes");
        memset(&arg, 0, sizeof arg);
        memcpy(arg.pos, pos, sizeof pos);
        float rot[9] = {hz, 0, hx, 0, 1, 0, -hx, 0, hz};
        memcpy(arg.rot, rot, sizeof rot);
        arg.scale[0] = arg.scale[1] = arg.scale[2] = 1; arg.flags = 7;
        set_transform(stalkers[i].actor, &arg, 0);
        fprintf(stderr, "[survey] pouchplace: set at %.2f,%.2f,%.2f\n", pos[0], pos[1], pos[2]);
    }
}
static void pouch_show(uintptr_t player) {
    static const uint32_t w_model[] = {0xf9411408, 0xb4000168, 0xf9400500, 0xb4000100, 0xf9400008};
    static const uint32_t w_bind[] = {0xaa0003e8, 0xf9403000, 0xf100001f, 0xfa411004, 0x54000081};
    static const uint32_t w_mask[] = {0x79449008, 0xb9401009, 0x6b08013f, 0x1a883128, 0x34000168};
    uintptr_t (*get_model)(uintptr_t) = (uintptr_t (*)(uintptr_t))game_fn(0xba8854, w_model, 5);
    void (*bind)(uintptr_t, uintptr_t) = (void (*)(uintptr_t, uintptr_t))game_fn(0x585d58, w_bind, 5);
    void (*set_mask)(uintptr_t, uint32_t) = (void (*)(uintptr_t, uint32_t))game_fn(0x50138c, w_mask, 5);
    if (!get_model || !bind || !set_mask) {
        fprintf(stderr, "[survey] pouch: function mismatch model=%d bind=%d mask=%d\n", !!get_model, !!bind, !!set_mask); return;
    }
    uintptr_t world_model = get_model(player), world = world_model ? read_ptr(world_model + 0x60) : 0;
    uintptr_t table = read_ptr(survey_main + 0x3adade8), entries = table ? read_ptr(table + 0x48) : 0;
    fprintf(stderr, "[survey] pouch: player model=%#llx scene=%#llx | table entry0=%#llx [entry0]=%#llx entry1=%#llx [entry1]=%#llx\n",
            (unsigned long long)world_model, (unsigned long long)world, (unsigned long long)entries, (unsigned long long)read_ptr(entries),
            (unsigned long long)(entries + 0x60), (unsigned long long)read_ptr(entries + 0x60));
    int found = 0;
    for (unsigned i = 0; i < stalker_count; i++) {
        if (strcmp(stalkers[i].name, "PouchPlayer")) continue;
        found = 1;
        uintptr_t model = get_model(stalkers[i].actor);
        if (!model) { fprintf(stderr, "[survey] pouch: actor %#llx has no model\n", (unsigned long long)stalkers[i].actor); continue; }
        for (int pass = 0; pass < 2; pass++) {
            uint32_t n = 0; uint16_t n2 = 0;
            read_mem(model + 0x10, &n, 4); read_mem(model + 0x248, &n2, 2);
            if (n2 < n) n = n2;
            uintptr_t arr = read_ptr(model + 0x18);
            char masks[256] = {0}; size_t len = 0;
            for (uint32_t k = 0; k < n && k < 24; k++) {
                uint32_t mask = 0; read_mem(read_ptr(arr + k * 0x38) + 8, &mask, 4);
                len += (size_t)snprintf(masks + len, sizeof masks - len, " %x", mask);
                if (len >= sizeof masks) break;
            }
            fprintf(stderr, "[survey] pouch: %s model=%#llx scene=%#llx instances=%u masks:%s\n", pass ? "after" : "before",
                    (unsigned long long)model, (unsigned long long)read_ptr(model + 0x60), n, masks);
            if (pass) break;
            if (world && read_ptr(model + 0x60) != world) bind(model, world);
            set_mask(model, 0xffffffffu);
        }
    }
    if (!found) fprintf(stderr, "[survey] pouch: no spawned PouchPlayer (survey spawn <tag> PouchPlayer first)\n");
}
/* "survey drop <name prefix|all>": body pieces leave Lonk. There's no delete yet, so each one is hidden (view mask 0) and put
   50 m under where it stands, out of the player's reach and interaction search. */
static void lonk_body_lost(void);
static void drop_run(void) {
    static const uint32_t w_model[] = {0xf9411408, 0xb4000168, 0xf9400500, 0xb4000100, 0xf9400008};
    static const uint32_t w_mask[] = {0x79449008, 0xb9401009, 0x6b08013f, 0x1a883128, 0x34000168};
    uintptr_t (*get_model)(uintptr_t) = (uintptr_t (*)(uintptr_t))game_fn(0xba8854, w_model, 5);
    void (*set_mask)(uintptr_t, uint32_t) = (void (*)(uintptr_t, uint32_t))game_fn(0x50138c, w_mask, 5);
    int all = !strcmp(drop_request, "all");
    size_t len = strlen(drop_request);
    unsigned dropped = 0;
    for (unsigned i = 0; i < stalker_count;) {
        if (!all && strncmp(stalkers[i].name, drop_request, len)) { ++i; continue; }
        uintptr_t actor = stalkers[i].actor;
        float pos[3];
        int live = stalker_live(i);
        uintptr_t model = live && get_model && set_mask ? get_model(actor) : 0;
        if (model) set_mask(model, 0);
        if (live && read_mem(actor + ACTOR_POS, pos, sizeof pos) && valid_xyz(pos)) {
            float matrix[12] = {1, 0, 0, pos[0], 0, 1, 0, pos[1] - 50, 0, 0, 1, pos[2]};
            survey_force((void *)actor, matrix, 0);
        }
        fprintf(stderr, "[survey] drop: %s (%#llx) live=%d hidden=%d\n", stalkers[i].name, (unsigned long long)actor, live, model != 0);
        if (!strcmp(stalkers[i].name, "PouchPlayer")) lonk_body_lost();
        stalkers[i] = stalkers[--stalker_count];
        stalker_id[i] = stalker_id[stalker_count];
        dropped++;
    }
    if (!dropped) fprintf(stderr, "[survey] drop: nothing named %s*\n", drop_request);
    if (!stalker_count) lonk_anchored = 0;
}
/* Dressing PouchPlayer the way the pause menu's OneShotChangeEquipmentForPouch does: eu = 0xcbffa0(actor) (its EquipmentUser,
   [[actor+0x228]+0x230]), then equip 0x1b6cd78(eu, slot, &name, dye -1, 0, 0) per slot. An empty name dresses like the player
   (or hair + default clothes when the player wears none). The real Player gets its Zonai arm the same way: slot 19 (Extra),
   "PlayerRaulHand". The pieces spawn asynchronously; isAllCreated 0x1b7be9c(eu) turns nonzero when they're all in. */
static uintptr_t pouch_eu(uintptr_t actor) {
    static const uint32_t w_eu[] = {0xf9411408, 0xb4000068, 0xf9411900, 0xd65f03c0};
    uintptr_t (*get_eu)(uintptr_t) = (uintptr_t (*)(uintptr_t))game_fn(0xcbffa0, w_eu, 4);
    return get_eu ? get_eu(actor) : 0;
}
static unsigned dress_show(uintptr_t eu, uintptr_t world, bool quiet);
static void dress_log(const char *when, uintptr_t player) {
    static const uint32_t w_done[] = {0x52887508, 0x8b080008, 0xb9400109, 0x7100053f, 0x54000500, 0xb9400909};
    uint32_t (*all_created)(uintptr_t) = (uint32_t (*)(uintptr_t))game_fn(0x1b7be9c, w_done, 6);
    for (unsigned i = 0; i < stalker_count; i++) {
        if (strcmp(stalkers[i].name, "PouchPlayer")) continue;
        uintptr_t eu = pouch_eu(stalkers[i].actor);
        if (!eu) { fprintf(stderr, "[survey] dress %s: no equipment user\n", when); continue; }
        uint32_t state[20] = {0};
        for (unsigned s = 0; s < 20; s++) read_mem(eu + 0x43a8 + s * 8, &state[s], 4);
        uint64_t link[3][3] = {{0}};
        for (unsigned s = 9; s < 12; s++) read_mem(eu + 0xe0 + (s - 9) * 0x18, link[s - 9], 0x18);
        fprintf(stderr, "[survey] dress %s: eu=%#llx all_created=%u creating 9/10/11/19=%u/%u/%u/%u links 9=%llx,%llx 10=%llx,%llx 11=%llx,%llx\n", when,
                (unsigned long long)eu, all_created ? all_created(eu) : 0xffffffffu, state[9], state[10], state[11], state[19],
                (unsigned long long)link[0][1], (unsigned long long)link[0][2], (unsigned long long)link[1][1], (unsigned long long)link[1][2],
                (unsigned long long)link[2][1], (unsigned long long)link[2][2]);
        if (all_created && all_created(eu)) {   /* again every check: a piece's model can arrive after the piece (real armor loads first) */
            static const uint32_t w_model[] = {0xf9411408, 0xb4000168, 0xf9400500, 0xb4000100, 0xf9400008};
            uintptr_t (*get_model)(uintptr_t) = (uintptr_t (*)(uintptr_t))game_fn(0xba8854, w_model, 5);
            uintptr_t world_model = player && get_model ? get_model(player) : 0;
            dress_show(eu, world_model ? read_ptr(world_model + 0x60) : 0, false);
        }
    }
}
/* Every frame once he's dressed: the game keeps putting his pieces back in the menu's scene (that's the flashing, then no legs), so they
   go back to the world scene each frame. Logs how often that was needed every 10 s. */
static unsigned fuse_show(uintptr_t eu, uintptr_t world, bool quiet);
static void fuse_orphans_hide(uintptr_t eu, uintptr_t world);
static unsigned fuse_parts(uintptr_t eu, uintptr_t out[4], unsigned only);
/* Nearby creation numbers can also identify the player's new weapon.
   Only undo scene changes we made ourselves, even after an actor address is reused. */
static struct { uintptr_t actor, model; uint32_t key; } fuse_shown[16];
static unsigned fuse_next;
static void fuse_remember(uintptr_t actor, uintptr_t model) {
    uint32_t key = fuse_key(actor + 0x390);
    unsigned i = 0;
    while (i < 16 && fuse_shown[i].actor != actor) i++;
    if (i == 16) i = fuse_next++ % 16;
    fuse_shown[i].actor = actor;
    fuse_shown[i].model = model;
    fuse_shown[i].key = key;
}
static int fuse_was_shown(uintptr_t actor, uintptr_t model) {
    for (unsigned i = 0; i < 16; i++)
        if (fuse_shown[i].actor == actor && fuse_shown[i].model == model &&
            fuse_shown[i].key == fuse_key(actor + 0x390)) return 1;
    return 0;
}
static unsigned fuse_hide_left;   /* out of twins: his weapons hide, so their fused parts go to the menu's scene too, a few times over 2 s */
static void fuse_hide_all(uintptr_t eu, uintptr_t world) {
    static const uint32_t w_model[] = {0xf9411408, 0xb4000168, 0xf9400500, 0xb4000100, 0xf9400008};
    static const uint32_t w_bind[] = {0xaa0003e8, 0xf9403000, 0xf100001f, 0xfa411004, 0x54000081};
    uintptr_t (*get_model)(uintptr_t) = (uintptr_t (*)(uintptr_t))game_fn(0xba8854, w_model, 5);
    void (*bind)(uintptr_t, uintptr_t) = (void (*)(uintptr_t, uintptr_t))game_fn(0x585d58, w_bind, 5);
    uintptr_t parts[4];
    unsigned n = fuse_parts(eu, parts, 3);
    if (!get_model || !bind || !fuse_menu_scene) return;
    for (unsigned i = 0; i < n; i++) {
        uintptr_t model = get_model(parts[i]);
        if (!model || read_ptr(model + 0x60) != world) continue;
        char text[64] = "?";
        actor_name_at(parts[i], text);
        if (!fuse_was_shown(parts[i], model)) continue;
        bind(model, fuse_menu_scene);
        fprintf(stderr, "[survey] fuse: %s hidden with his weapons\n", text);
    }
}
static void dress_keep(uintptr_t player) {
    static const uint32_t w_done[] = {0x52887508, 0x8b080008, 0xb9400109, 0x7100053f, 0x54000500, 0xb9400909};
    static const uint32_t w_model[] = {0xf9411408, 0xb4000168, 0xf9400500, 0xb4000100, 0xf9400008};
    static unsigned frames, moved;
    uint32_t (*all_created)(uintptr_t) = (uint32_t (*)(uintptr_t))game_fn(0x1b7be9c, w_done, 6);
    uintptr_t (*get_model)(uintptr_t) = (uintptr_t (*)(uintptr_t))game_fn(0xba8854, w_model, 5);
    if (!all_created || !get_model) return;
    uintptr_t world_model = get_model(player), world = world_model ? read_ptr(world_model + 0x60) : 0;
    for (unsigned i = 0; i < stalker_count; i++) {
        if (strcmp(stalkers[i].name, "PouchPlayer")) continue;
        uintptr_t eu = pouch_eu(stalkers[i].actor);
        if (eu && world && all_created(eu)) moved += dress_show(eu, world, true);
        if (eu && world && lonk_twin) moved += fuse_show(eu, world, true);   /* (each new part logged once) */
        if (eu && world) fuse_orphans_hide(eu, world);
        if (eu && world && !lonk_twin && fuse_hide_left && (fuse_hide_left = tick_down(fuse_hide_left)) % 30 == 0) fuse_hide_all(eu, world);
    }
    if (++frames == 600) { fprintf(stderr, "[survey] dress keep: %u pieces moved back to the world in 600 frames\n", moved); frames = moved = 0; }
}
/* The pieces the equipment user made sit in ActorLinks from eu+0x20, 0x18 apart: weapon 0, bow 3, shield 4, head 8, upper 9,
   lower 10, sheath 11, quiver 14, the arm 18 (found with "survey peek euscan"); slot s of the armor is at eu+0xe0+(s-9)*0x18. get 0x1afbe4(link) returns
   {actor, holds a reference} through x8 (the reference is a count at actor+0x1b0, dropped the way 0x1b6cd78 drops it).
   A pouch user's pieces may be made for the menu's own scene, so each one is bound to the world scene and drawn everywhere,
   like the body (pouch_show). */
/* His fused parts (a rock on his sword...). The menu's equip makes his weapon with your fuse material ("Equipment_Attachment"),
   and the weapon makes the part and holds it on the blade, but the part's model stays in the menu's scene like all his
   pieces (tested: plain sword, plain shield). It isn't in his equipment user's links, and his weapon doesn't point at it
   the way yours does (your weapon+0x398). What does: every actor sits in one tree, sorted by a creation number, its node at
   actor+0x390 = {child, child, parent | bits, key (low 32 bits)}, and a weapon makes its part right after itself (your
   sword d86c, its rock d86d; his d86f, d870). So: the few actors numbered just after his weapon, near it, stuck in the
   menu's scene. Read only, a few reads a frame. */
static unsigned fuse_turn;
static unsigned fuse_show(uintptr_t eu, uintptr_t world, bool quiet) {
    static const uint32_t w_model[] = {0xf9411408, 0xb4000168, 0xf9400500, 0xb4000100, 0xf9400008};
    static const uint32_t w_bind[] = {0xaa0003e8, 0xf9403000, 0xf100001f, 0xfa411004, 0x54000081};
    static const uint32_t w_mask[] = {0x79449008, 0xb9401009, 0x6b08013f, 0x1a883128, 0x34000168};
    uintptr_t (*get_model)(uintptr_t) = (uintptr_t (*)(uintptr_t))game_fn(0xba8854, w_model, 5);
    void (*bind)(uintptr_t, uintptr_t) = (void (*)(uintptr_t, uintptr_t))game_fn(0x585d58, w_bind, 5);
    void (*set_mask)(uintptr_t, uint32_t) = (void (*)(uintptr_t, uint32_t))game_fn(0x50138c, w_mask, 5);
    if (!get_model || !bind || !set_mask || !fuse_menu_scene || !world) return 0;
    unsigned moved = 0;
    /* the search is a few thousand small reads (3.0 of his 3.4 ms a frame, measured): every 15 frames, or at once when
       his weapon, bow or shield changes */
    static uintptr_t found[3][4], had[3];
    static unsigned got[3], age;
    static uint32_t keys[3][4];
    uintptr_t has[3] = {eu_link_actor(eu, 0), eu_link_actor(eu, 3), eu_link_actor(eu, 4)};
    unsigned turn = 3;
    if (++age >= 5) { age = 0; turn = ++fuse_turn % 3; }
    for (unsigned k = 0; k < 3; k++) {
        if (has[k] == had[k] && k != turn) continue;
        got[k] = fuse_parts(eu, found[k], k);
        had[k] = has[k];
        for (unsigned j = 0; j < got[k]; j++) keys[k][j] = fuse_key(found[k][j] + 0x390);
    }
    uintptr_t parts[4];
    unsigned n = 0;
    for (unsigned k = 0; k < 3; k++)
        for (unsigned j = 0; j < got[k] && n < 4; j++) {
            int dup = 0;
            for (unsigned i = 0; i < n; i++) dup |= parts[i] == found[k][j];
            if (dup) continue;
            float pos[3];
            char name[ACTOR_NAME_CAP];
            uintptr_t part = found[k][j];
            if (!has[k] || !keys[k][j] || fuse_lookup(has[k] + 0x390, keys[k][j]) != part ||
                !actor_name_at(part, name) || !read_mem(part + ACTOR_POS, pos, sizeof pos) || !valid_xyz(pos)) {
                had[k] = 0;
                got[k] = 0;
                break;
            }
            parts[n++] = part;
        }
    for (unsigned i = 0; i < n; i++) {
        uintptr_t model = get_model(parts[i]);
        if (!model || read_ptr(model + 0x60) != fuse_menu_scene) continue;
        fuse_remember(parts[i], model);
        bind(model, world);
        set_mask(model, 0xffffffffu);
        moved++;
        static uintptr_t told[4];
        char text[64];
        if (!quiet || told[i] != parts[i]) { actor_name_at(parts[i], text); fprintf(stderr, "[survey] fuse: %s (fused on his weapons) into the world\n", text); }
        told[i] = parts[i];
    }
    return moved;
}
/* Before he re-copies a weapon, bow or shield, the parts fused on his old ones are noted; 1.5 s later any of them still
   alive (found in the actor tree under its number), not on his new weapons and still drawn in the world goes back to the
   menu's scene, out of sight: once the old shield's horn stayed on after a re-copy, a second one floating on him (tested). */
static uintptr_t orphan[4];
static uint32_t orphan_key[4];
static unsigned orphan_n, orphan_left;
static void fuse_orphans_note(uintptr_t eu) {
    if (orphan_left) return;
    uintptr_t parts[4];
    unsigned n = fuse_parts(eu, parts, 3);
    for (unsigned i = 0; i < n; i++) { orphan[i] = parts[i]; orphan_key[i] = fuse_key(parts[i] + 0x390); }
    orphan_n = n; orphan_left = n ? 90 : 0;
}
static void fuse_orphans_hide(uintptr_t eu, uintptr_t world) {
    static const uint32_t w_model[] = {0xf9411408, 0xb4000168, 0xf9400500, 0xb4000100, 0xf9400008};
    static const uint32_t w_bind[] = {0xaa0003e8, 0xf9403000, 0xf100001f, 0xfa411004, 0x54000081};
    if (!orphan_left || --orphan_left) return;
    uintptr_t (*get_model)(uintptr_t) = (uintptr_t (*)(uintptr_t))game_fn(0xba8854, w_model, 5);
    void (*bind)(uintptr_t, uintptr_t) = (void (*)(uintptr_t, uintptr_t))game_fn(0x585d58, w_bind, 5);
    uintptr_t from = 0, now[4];
    for (unsigned k = 0; k < 3 && !from; k++) from = eu_link_actor(eu, (unsigned[]){0, 3, 4}[k]);
    unsigned n = fuse_parts(eu, now, 3);
    if (!get_model || !bind || !fuse_menu_scene || !world || !from) return;
    for (unsigned i = 0; i < orphan_n; i++) {
        int still_his = 0;
        for (unsigned j = 0; j < n; j++) still_his |= now[j] == orphan[i];
        if (still_his || fuse_lookup(from + 0x390, orphan_key[i]) != orphan[i]) continue;
        uintptr_t model = get_model(orphan[i]);
        if (!model || read_ptr(model + 0x60) != world) continue;
        char text[64] = "?";
        if (!fuse_was_shown(orphan[i], model)) continue;
        actor_name_at(orphan[i], text);
        bind(model, fuse_menu_scene);
        fprintf(stderr, "[survey] fuse: %s was left over from his old weapon, hidden\n", text);
    }
    orphan_n = 0;
}
static unsigned dress_show(uintptr_t eu, uintptr_t world, bool quiet) {
    static const uint32_t w_valid[] = {0xa9bd7bfd, 0xf9000bf5, 0xa9024ff4, 0x910003fd, 0xb9401008};
    static const uint32_t w_get[] = {0xd10183ff, 0xa9017bfd, 0xf90013f9, 0xa9035ff8, 0xa90457f6};
    static const uint32_t w_model[] = {0xf9411408, 0xb4000168, 0xf9400500, 0xb4000100, 0xf9400008};
    static const uint32_t w_bind[] = {0xaa0003e8, 0xf9403000, 0xf100001f, 0xfa411004, 0x54000081};
    static const uint32_t w_mask[] = {0x79449008, 0xb9401009, 0x6b08013f, 0x1a883128, 0x34000168};
    typedef struct { uintptr_t actor; uint8_t held, pad[23]; } link_ref;   /* > 16 bytes: returned through x8, as the game does */
    bool (*valid)(uintptr_t) = (bool (*)(uintptr_t))game_fn(0x1b2f20, w_valid, 5);
    link_ref (*get)(uintptr_t) = (link_ref (*)(uintptr_t))game_fn(0x1afbe4, w_get, 5);
    uintptr_t (*get_model)(uintptr_t) = (uintptr_t (*)(uintptr_t))game_fn(0xba8854, w_model, 5);
    void (*bind)(uintptr_t, uintptr_t) = (void (*)(uintptr_t, uintptr_t))game_fn(0x585d58, w_bind, 5);
    void (*set_mask)(uintptr_t, uint32_t) = (void (*)(uintptr_t, uint32_t))game_fn(0x50138c, w_mask, 5);
    if (!valid || !get || !get_model || !bind || !set_mask) { fprintf(stderr, "[survey] dress show: function mismatch\n"); return 0; }
    unsigned moved = 0;
    for (int slot = 0; slot < 20; slot++) {   /* every link: weapons, armor, sheath, quiver, the arm (eu+0x20, 0x18 apart, their own order) */
        uintptr_t link = eu + 0x20 + (uintptr_t)slot * 0x18;
        if (!valid(link)) continue;
        link_ref ref = get(link);
        if (!ref.actor) continue;
        uintptr_t model = get_model(ref.actor), scene = model ? read_ptr(model + 0x60) : 0;
        if (model && !lonk_twin && (slot < 8 || (slot >= 11 && slot < 18))) set_mask(model, 0);   /* out of twins: weapons stay hidden */
        else if (model && world && scene != world) {
            bind(model, world);
            set_mask(model, 0xffffffffu);
            moved++;
            if (scene) fuse_menu_scene = scene;
            if (!quiet) {
                char text[64] = {0};
                read_mem(read_ptr(ref.actor + GAME_ACTOR_NAME), text, sizeof text - 1);
                fprintf(stderr, "[survey] dress show: link %d %s (%#llx) model=%#llx scene %#llx -> %#llx\n", slot, text, (unsigned long long)ref.actor,
                    (unsigned long long)model, (unsigned long long)scene, (unsigned long long)world);
            }
        }
        if (ref.held) __atomic_fetch_sub((int32_t *)(ref.actor + 0x1b0), 1, __ATOMIC_SEQ_CST);
    }
    return moved;
}
static void dress_run(uintptr_t player) {
    static const uint32_t w_equip[] = {0xd10383ff, 0xa9087bfd, 0xa9096ffc, 0xa90a67fa, 0xa90b5ff8, 0xa90c57f6};
    void (*equip)(uintptr_t, uint32_t, const char **, int32_t, bool, bool) =
        (void (*)(uintptr_t, uint32_t, const char **, int32_t, bool, bool))game_fn(0x1b6cd78, w_equip, 6);
    if (!equip) { fprintf(stderr, "[survey] dress: function mismatch\n"); return; }
    static const char *empty = "", *hand = "PlayerRaulHand", *hair = "Armor_999_Head", *upper = "Armor_Default_Upper", *lower = "Armor_Default_Lower";
    static char held[64];   /* the game may keep the name pointer */
    snprintf(held, sizeof held, "%s", dress_name);
    static const char *one;
    one = held;
    for (unsigned i = 0; i < stalker_count; i++) {
        if (strcmp(stalkers[i].name, "PouchPlayer")) continue;
        uintptr_t eu = pouch_eu(stalkers[i].actor);
        if (!eu) { fprintf(stderr, "[survey] dress: PouchPlayer %#llx has no equipment user\n", (unsigned long long)stalkers[i].actor); continue; }
        if (dress_slot >= 0) {
            equip(eu, (uint32_t)dress_slot, held[0] ? &one : &empty, held[0] ? dress_dye : -1, 0, 0);
            fprintf(stderr, "[survey] dress: slot %d <- \"%s\"\n", dress_slot, held);
        } else {   /* his own look (hair and underwear) by name, an outfit, or twinning: "" is "whatever the player has on" */
            static char set[3][24];
            static const char *set_ptr[3];
            for (int k = 0; k < 3; k++) {
                snprintf(set[k], sizeof set[k], "Armor_%03d_%s", lonk_outfit, k == 0 ? "Head" : k == 1 ? "Upper" : "Lower");
                set_ptr[k] = set[k];
            }
            equip(eu, 9, lonk_outfit ? &set_ptr[0] : lonk_twin ? &empty : &hair, -1, 0, 0);
            equip(eu, 10, lonk_outfit ? &set_ptr[1] : lonk_twin ? &empty : &upper, -1, 0, 0);
            equip(eu, 11, lonk_outfit ? &set_ptr[2] : lonk_twin ? &empty : &lower, -1, 0, 0);
            if (lonk_outfit) fprintf(stderr, "[survey] dress: %s, %s, %s (and your weapons)\n", set[0], set[1], set[2]);
            equip(eu, 19, &hand, -1, 0, 0);
            if (lonk_twin) for (unsigned w = 0; w < 3; w++) equip(eu, (uint32_t[]){0, 7, 8}[w], &empty, -1, 0, 0);   /* and your sword, bow, shield */
            if (lonk_twin && !lonk_outfit) fprintf(stderr, "[survey] dress: twins (your outfit and weapons), arm %s\n", hand);
            else if (!lonk_twin) fuse_hide_left = 120;   /* (his weapons hide: their fused parts too) */
            if (!lonk_twin) fprintf(stderr, "[survey] dress: %s, %s, %s, arm %s\n", hair, upper, lower, hand);
        }
        dress_watch = 600;
    }
    dress_log("called", player);
}
/* The name of the piece in one link of an equipment user ("" if none; links as in dress_show), through the same calls */
static void eu_link_name(uintptr_t eu, unsigned index, char out[64]) {
    static const uint32_t w_valid[] = {0xa9bd7bfd, 0xf9000bf5, 0xa9024ff4, 0x910003fd, 0xb9401008};
    static const uint32_t w_get[] = {0xd10183ff, 0xa9017bfd, 0xf90013f9, 0xa9035ff8, 0xa90457f6};
    typedef struct { uintptr_t actor; uint8_t held, pad[23]; } link_ref;
    bool (*valid)(uintptr_t) = (bool (*)(uintptr_t))game_fn(0x1b2f20, w_valid, 5);
    link_ref (*get)(uintptr_t) = (link_ref (*)(uintptr_t))game_fn(0x1afbe4, w_get, 5);
    out[0] = 0;
    uintptr_t link = eu + 0x20 + index * 0x18;
    if (!eu || !valid || !get || !valid(link)) return;
    link_ref ref = get(link);
    if (!ref.actor) return;
    read_mem(read_ptr(ref.actor + GAME_ACTOR_NAME), out, 63);
    out[63] = 0;
    if (ref.held) __atomic_fetch_sub((int32_t *)(ref.actor + 0x1b0), 1, __ATOMIC_SEQ_CST);
}
/* "survey peek euscan": every ActorLink-looking spot in his equipment user (a heap pointer at +8) that resolves to an actor */
static void eu_scan(uintptr_t eu) {
    static const uint32_t w_valid[] = {0xa9bd7bfd, 0xf9000bf5, 0xa9024ff4, 0x910003fd, 0xb9401008};
    static const uint32_t w_get[] = {0xd10183ff, 0xa9017bfd, 0xf90013f9, 0xa9035ff8, 0xa90457f6};
    typedef struct { uintptr_t actor; uint8_t held, pad[23]; } link_ref;
    bool (*valid)(uintptr_t) = (bool (*)(uintptr_t))game_fn(0x1b2f20, w_valid, 5);
    link_ref (*get)(uintptr_t) = (link_ref (*)(uintptr_t))game_fn(0x1afbe4, w_get, 5);
    if (!eu || !valid || !get) return;
    for (uintptr_t off = 0; off < 0x4400; off += 8) {
        uintptr_t q = read_ptr(eu + off + 8), id = read_ptr(eu + off + 0x10);
        if (q < 0x100000000ull || q > 0x7fffffffffffull || (q & 7) || !id) continue;
        uint64_t probe;
        if (!read_mem(q, &probe, 8) || !valid(eu + off)) continue;
        link_ref ref = get(eu + off);
        if (!ref.actor) continue;
        char text[64] = {0};
        read_mem(read_ptr(ref.actor + GAME_ACTOR_NAME), text, sizeof text - 1);
        fprintf(stderr, "[survey] euscan: eu+%#llx -> %s\n", (unsigned long long)off, text);
        if (ref.held) __atomic_fetch_sub((int32_t *)(ref.actor + 0x1b0), 1, __ATOMIC_SEQ_CST);
    }
}
/* "survey peek wscan": what an equipment user's weapon (link 0) and shield (4) point at, looking for the fused part: actor
   pointers and ActorLinks in the actor and one pointer deeper, by name */
static int actor_name_at(uintptr_t actor, char out[ACTOR_NAME_CAP]) {
    uintptr_t np = read_ptr(actor + GAME_ACTOR_NAME);
    out[0] = 0;
    if (np < 0x100000000ull || np > 0x7fffffffffffull || !read_mem(np, out, ACTOR_NAME_CAP - 1)) return 0;
    out[ACTOR_NAME_CAP - 1] = 0;
    int k = 0;
    while (out[k] && (isalnum((unsigned char)out[k]) || out[k] == '_')) k++;
    return k >= 4 && !out[k];
}
static void weapon_scan_area(uintptr_t base, size_t size, uintptr_t self, const char *who, const char *path) {
    for (uintptr_t off = 0; off + 8 <= size; off += 8) {
        uintptr_t v = read_ptr(base + off), q = read_ptr(base + off + 8);
        char text[64];
        if (v != self && v >= 0x100000000ull && v <= 0x7fffffffffffull && !(v & 7) && actor_name_at(v, text))
        {
            float at[3] = {NAN, NAN, NAN};
            read_mem(v + ACTOR_POS, at, sizeof at);
            fprintf(stderr, "[survey] wscan %s: %s+%#llx -> actor %s (%#llx) at %.2f,%.2f,%.2f\n", who, path, (unsigned long long)off, text, (unsigned long long)v, at[0], at[1], at[2]);
        }
        /* an ActorLink, decoded by reading only (calling the game's get on what merely looks like one crashed the game: it locks
           the handle's mutex): {.., handle +8, id +0x10}, live when handle+0x48 == id, the actor's base at handle+0x40 */
        uint32_t id = 0, now = 0;
        if (q < 0x100000000ull || q > 0x7fffffffffffull || (q & 7) || !read_mem(base + off + 0x10, &id, 4) || id == 0xffffffffu || !id) continue;
        if (!read_mem(q + 0x48, &now, 4) || now != id) continue;
        uintptr_t obj = read_ptr(q + 0x40);
        if (obj && obj != self && actor_name_at(obj, text))
            fprintf(stderr, "[survey] wscan %s: %s+%#llx -> link %s (%#llx)\n", who, path, (unsigned long long)off, text, (unsigned long long)obj);
    }
}
static void weapon_scan(uintptr_t eu, const char *who) {
    static const uint32_t w_valid[] = {0xa9bd7bfd, 0xf9000bf5, 0xa9024ff4, 0x910003fd, 0xb9401008};
    static const uint32_t w_get[] = {0xd10183ff, 0xa9017bfd, 0xf90013f9, 0xa9035ff8, 0xa90457f6};
    typedef struct { uintptr_t actor; uint8_t held, pad[23]; } link_ref;
    bool (*valid)(uintptr_t) = (bool (*)(uintptr_t))game_fn(0x1b2f20, w_valid, 5);
    link_ref (*get)(uintptr_t) = (link_ref (*)(uintptr_t))game_fn(0x1afbe4, w_get, 5);
    if (!eu || !valid || !get) { fprintf(stderr, "[survey] wscan %s: no equipment user\n", who); return; }
    for (unsigned k = 0; k < 2; k++) {
        uintptr_t link = eu + 0x20 + (k ? 4 : 0) * 0x18;
        if (!valid(link)) continue;
        link_ref ref = get(link);
        if (!ref.actor) continue;
        char text[64], path[32];
        actor_name_at(ref.actor, text);
        {
            float at[3] = {NAN, NAN, NAN};
            read_mem(ref.actor + ACTOR_POS, at, sizeof at);
            fprintf(stderr, "[survey] wscan %s: link %d = %s (%#llx) at %.2f,%.2f,%.2f\n", who, k ? 4 : 0, text, (unsigned long long)ref.actor, at[0], at[1], at[2]);
        }
        weapon_scan_area(ref.actor, 0x1000, ref.actor, who, "w");
        {   /* the component that points at your fused part (w+0x398), raw */
            uintptr_t c = read_ptr(ref.actor + 0x398);
            uint64_t q[16] = {0};
            read_mem(c, q, sizeof q);
            fprintf(stderr, "[survey] wscan %s: w+0x398 = %#llx:", who, (unsigned long long)c);
            for (int k = 0; k < 16; k++) fprintf(stderr, " %llx", (unsigned long long)q[k]);
            fprintf(stderr, "\n");
        }
        for (uintptr_t off = 0; off < 0x1000; off += 8) {   /* one pointer deeper: its components */
            uintptr_t c = read_ptr(ref.actor + off);
            uint64_t probe;
            if (c < 0x100000000ull || c > 0x7fffffffffffull || (c & 7) || c == ref.actor || !read_mem(c, &probe, 8)) continue;
            snprintf(path, sizeof path, "w+%#llx>", (unsigned long long)off);
            weapon_scan_area(c, 0x300, ref.actor, who, path);
        }
        if (ref.held) __atomic_fetch_sub((int32_t *)(ref.actor + 0x1b0), 1, __ATOMIC_SEQ_CST);
    }
}
/* His weapons on his back. A pouch user's weapons come out drawn (in his hands: his sword and shield sat there through
   every run); the menu's AI node OneShotChangeDrawnSwordStateForPouchPlayer (getName 0x2508168, run 0x2507a80, found
   through its name string and its vtable) puts them away, when you hold nothing in the menu, with 0x4f5194(eu, link, 0)
   on the weapon (0), the shield (4) and the bow (3): it sets the link's state byte (eu+0x4620+link) to 4 and clears
   its "drawn" flag; 0x4f5700(eu, link) is the other way round (state 2, drawn). Not solved: "survey lonk sheathe" does
   that (the states go 0 -> 4, and back to 0 a frame or so later) and his sword stays in his hand, even called every frame
   or before a re-equip. Next to look at: the bone the weapon piece is attached to, the IsAlwaysASTrgDrawn parameter. */
static KEEP int sheathe_request;
static void lonk_sheathe(void) {
    static const uint32_t w_sheathe[] = {0xd10183ff, 0xa9017bfd, 0xf90013f9, 0xa9035ff8, 0xa90457f6, 0xa9054ff4};
    void (*sheathe)(uintptr_t, uint32_t, uint32_t) = (void (*)(uintptr_t, uint32_t, uint32_t))game_fn(0x4f5194, w_sheathe, 6);
    if (!sheathe) { fprintf(stderr, "[survey] sheathe: function mismatch\n"); return; }
    for (unsigned i = 0; i < stalker_count; i++) {
        if (strcmp(stalkers[i].name, "PouchPlayer")) continue;
        uintptr_t eu = pouch_eu(stalkers[i].actor);
        if (!eu) continue;
        uint8_t before[8] = {0}, after[8] = {0};
        read_mem(eu + 0x4620, before, sizeof before);
        for (unsigned k = 0; k < 3; k++) sheathe(eu, (uint32_t[]){0, 4, 3}[k], 0);
        read_mem(eu + 0x4620, after, sizeof after);
        fprintf(stderr, "[survey] sheathe: states weapon/bow/shield %u/%u/%u -> %u/%u/%u\n", before[0], before[3], before[4], after[0], after[3], after[4]);
    }
}
static int lonk_emote_start(int gait);
static KEEP float lonk_draw_at = 0.12f, lonk_put_at = 0.15f;   /* how far into the draw clip his hand is on the hilt, into the put away clip it lets go (its loop, 0 to 1): "survey lonk drawat|putat <x>" */
/* Twins draw together: your sword or shield out, his come out too, and go away when yours do. The menu's own "draw",
   0x4f5700(eu, link) (state byte eu+0x4620+link 2), and "put away", 0x4f5194(eu, link, 0), on the weapon (0) and the
   shield (4); is one drawn: 0x3e322c(eu, link). Each frame, whichever of his doesn't match yours. Standing, he reaches
   for them like Link (the mod's draw/put away clips, an emote): drawn once his hand is over his shoulder (Link's own
   tree has its WeaponDrawn event at frame 0, but there the clip starts further in: at its frame 0, I saw the sword
   jump into his hand before he reached for it), put away 15% in (Link's WeaponHold event is at frame 4 of 14: a bit late, to my eye); moving, they just switch (the clips
   are his whole body: his legs would stop). */
static int duel_bow, coop_active;
static int rival_quiet(void);
static int melee_friendly(void);
static int draw_was, draw_reaching, draw_fresh;
static unsigned draw_settle;
static void twin_reset(void) {
    draw_was = draw_reaching = draw_fresh = draw_settle = 0;
    lonk_armed = lonk_shield = lonk_bow = lonk_arm_blunt = lonk_arm_fused = 0;
    lonk_equip_clip = bow_legs = duel_bow = 0;
    lonk_winding = 0;
    if (lonk_emote == GAIT_EQUIP) lonk_emote_left = 0;
}
static void twin_draw(uintptr_t player) {
    static const uint32_t w_draw[] = {0xd102c3ff, 0xa9067bfd, 0xa90767fa, 0xa9085ff8, 0xa90957f6, 0xa90a4ff4};
    static const uint32_t w_drawn[] = {0xd101c3ff, 0xa9017bfd, 0xf90013fb, 0xa90367fa, 0xa9045ff8, 0xa90557f6};
    static const uint32_t w_sheathe[] = {0xd10183ff, 0xa9017bfd, 0xf90013f9, 0xa9035ff8, 0xa90457f6, 0xa9054ff4};
    void (*draw)(uintptr_t, uint32_t) = (void (*)(uintptr_t, uint32_t))game_fn(0x4f5700, w_draw, 6);
    void (*sheathe)(uintptr_t, uint32_t, uint32_t) = (void (*)(uintptr_t, uint32_t, uint32_t))game_fn(0x4f5194, w_sheathe, 6);
    bool (*drawn)(uintptr_t, uint32_t) = (bool (*)(uintptr_t, uint32_t))game_fn(0x3e322c, w_drawn, 6);
    uintptr_t pe = pouch_eu(player);
    if (!draw || !sheathe || !drawn || !pe || !companion_present()) { twin_reset(); return; }
    /* Guarding with an empty sword hand still draws the shield. Keep the
       sword's reach animation and armed poses independent of that hand. */
    int yours = drawn(pe, 0), shield = drawn(pe, 4);
    if (test_lock && !yours && !drawn(pe, 3)) {
        shield = 1;
        if (test_guard_sword && (!strcmp(lonk_arm_kind, "Sword") || (test_combo && !strcmp(lonk_arm_kind, "Lsword")))) yours = 1;
    }
    lonk_bow = drawn(pe, 3) && !yours && !shield;
    if (lonk_kind == LONK_DUEL || coop_active) {
        int heavy = !strcmp(lonk_arm_kind, "Lsword");
        lonk_bow = duel_bow && (coop_active || melee_friendly()) && eu_link_actor(pe,3);
        shield = !heavy && !lonk_bow;
        yours = !lonk_bow && (heavy || !strcmp(lonk_arm_kind, "Sword")) && eu_link_actor(pe, 0);
    }
    if (yours && (coop_active || lonk_kind == LONK_DUEL || lonk_kind == LONK_SPAR)) {
        int available = 0;
        for (unsigned i = 0; i < stalker_count; i++) {
            if (strcmp(stalkers[i].name,"PouchPlayer")) continue;
            uintptr_t eu = pouch_eu(stalkers[i].actor);
            available = eu && eu != pe && eu_link_actor(eu,0);
            break;
        }
        if (!available) yours = 0;
    }
    if (rival_quiet()) yours = shield = lonk_bow = 0;
    lonk_armed = yours;
    lonk_arm_blunt = yours && ((test_combo && test_blunt) || bb_bool(player, "WeaponBlunt") == 1);
    if (yours) { int v = bb_bool(player, "IsAttachedWeapon"); if (v == 0 || v == 1) lonk_arm_fused = v == 1; }
    if (yours != draw_was) fprintf(stderr, "[survey] twins: you %s your weapons, so does he\n", yours ? "draw" : "put away");
    draw_was = yours;
    int clip_on = lonk_emote == GAIT_EQUIP && lonk_emote_left, playing = clip_on && lonk_gait == GAIT_EQUIP;
    float loop = 0;
    if (playing && lonk_body) read_mem(lonk_body + 0x1e0, &loop, sizeof loop);
    if (draw_reaching && (!clip_on || (draw_reaching == 1) != yours)) draw_reaching = 0;   /* cut short, or you changed your mind: they just switch */
    if (playing && loop < 0.15f) draw_fresh = 1;   /* (the slot shows the last clip's loop for a frame or two) */
    for (unsigned i = 0; i < stalker_count; i++) {
        if (strcmp(stalkers[i].name, "PouchPlayer")) continue;
        uintptr_t eu = pouch_eu(stalkers[i].actor);
        if (!eu) { twin_reset(); continue; }
        /* his bow never stays out without yours: the game draws it on him by itself (he's the pause menu's Link: right after
           you picked up arrows it came out and sat in his left hand 80 s, till you picked up a mushroom; measured) */
        if (lonk_bow) {
            draw_reaching = 0;
            if (drawn(eu, 0)) sheathe(eu, 0, 0);
            if (drawn(eu, 4)) sheathe(eu, 4, 0);
            lonk_shield = 0;
            if (!drawn(eu, 3)) draw(eu, 3);
            continue;
        }
        if (drawn(eu, 3)) {
            static unsigned times; static uint64_t said_at;
            sheathe(eu, 3, 0); times++;
            if (body_frame_now - said_at > 120) { lonk_say("[survey] lonk: his bow was out on its own, put away (%u)\n", times); said_at = body_frame_now; }
        }
        char weapon[64];
        eu_link_name(eu, 0, weapon);
        snprintf(lonk_arm_kind, sizeof lonk_arm_kind, "%s", !strncmp(weapon, "Weapon_Lsword", 13) ? "Lsword" : !strncmp(weapon, "Weapon_Spear", 12) ? "Spear" : "Sword");
        int his = drawn(eu, 0);
        /* (or still in his draw clip: it takes a second, and you'd put yours away before it was over, and his just went) */
        int busy = lonk_emote_left && lonk_emote != GAIT_EQUIP;
        /* A cut can interrupt the reach before the hand gets its sword. */
        int cutting = yours && lonk_gait >= GAIT_CUT1;
        if (cutting) draw_reaching = 0;
        int can = !cutting && !lonk_air && !busy && (lonk_gait == GAIT_IDLE || lonk_gait == GAIT_EQUIP) && lonk_v < 0.3f;
        draw_settle = his == yours || can ? 0 : draw_settle + lonk_ticks;
        if (his != yours && !cutting && !draw_reaching && !can && draw_settle < 30 && lonk_v < 1.5f) continue;   /* half a second to come to a stop (still walking, it just switches) */
        if (his != yours && !draw_reaching && can) {
            int kind = !strcmp(lonk_arm_kind, "Lsword") ? 1 : !strcmp(lonk_arm_kind, "Spear") ? 2 : 0;
            lonk_equip_clip = yours ? 21 + kind : kind ? 23 + kind : 26;
            lonk_emote_start(GAIT_EQUIP);
            if (lonk_gait == GAIT_EQUIP) lonk_gait = -1;   /* from one of these clips to the other: pouch_gait starts it over */
            draw_reaching = yours ? 1 : 2; draw_fresh = 0;
            fprintf(stderr, "[survey] twins: he reaches for his %s (%s)\n", lonk_arm_kind, yours ? "draw" : "put away");
        }
        if (draw_reaching == 1 && (!playing || !draw_fresh || loop < lonk_draw_at)) continue;
        if (draw_reaching == 2 && (!playing || !draw_fresh || loop < lonk_put_at)) continue;
        draw_reaching = 0;
        for (unsigned k = 0; k < 2; k++) {   /* each one as yours: with a two-hander your shield stays on your back (tested) */
            uint32_t link = k ? 4 : 0;
            int want = k ? shield : yours;
            if (want && !drawn(eu, link)) draw(eu, link);
            else if (!want && drawn(eu, link)) sheathe(eu, link, 0);
            if (link == 4) lonk_shield = drawn(eu, 4);
        }
    }
}
/* Twins: once a second, what the player has on (weapon, bow, shield, head, upper, lower, and what's fused on the first
   three); what changed is copied onto him (the equip copies your fuse too) */
static int lonk_paused;   /* World clock or ownership check suspended companion writes. */
static int lonk_recopy;   /* "survey lonk recopy": re-copy your weapons, bow and shield now (a test of the fuse re-copy) */
