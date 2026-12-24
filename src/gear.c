#ifndef LONK_TARGET_GUEST
/* Place PouchPlayer with the game's own set-transform, as the menu does: 0x2ba758(actor, &arg, 0); arg = position, row-major
   rotation, scale, 8 zero bytes at +0x40, flags 7 at +0x48. Facing the player, where it already stands. */
static void pouch_place(uintptr_t player) {
    static const uint32_t w_set[] = {0xaa0103e8, 0x52800029, 0x1ac22121, 0xaa0803e2, 0x141c6b2b, 0x39408008};
    void (*set_transform)(uintptr_t, void *, int) = (void (*)(uintptr_t, void *, int))game_fn(0x2ba758, w_set, 6);
    if (!set_transform) { fprintf(stderr, "[survey] pouchplace: function mismatch\n"); return; }
    float pp[3] = {0};
    read_mem(player + ACTOR_POS, pp, sizeof pp);
    for (unsigned i = 0; i < stalker_count; i++) {
        if (!is_lonk_name(stalkers[i].name)) continue;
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
        if (!is_lonk_name(stalkers[i].name)) continue;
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
    if (!found) fprintf(stderr, "[survey] pouch: no companion (survey lonk start first)\n");
}
#endif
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
        lonk_plat_log("[survey] drop: %s (%#llx) live=%d hidden=%d\n", stalkers[i].name, (unsigned long long)actor, live, model != 0);
        if (is_lonk_name(stalkers[i].name)) lonk_body_lost();
        stalkers[i] = stalkers[--stalker_count];
        stalker_id[i] = stalker_id[stalker_count];
        dropped++;
    }
    if (!dropped) lonk_plat_log("[survey] drop: nothing named %s*\n", drop_request);
    if (!stalker_count) lonk_anchored = 0;
}
/* Dressing PouchPlayer the way the pause menu's OneShotChangeEquipmentForPouch does: eu = 0xcbffa0(actor) (its EquipmentUser,
   [[actor+0x228]+0x230]), then equip 0x1b6cd78(eu, slot, &name, dye -1, 0, 0) per slot. An empty name dresses like the player
   (or hair + default clothes when the player wears none). The real Player gets its Zonai arm the same way: slot 19 (Extra),
   "PlayerRaulHand". The pieces spawn asynchronously; isAllCreated 0x1b7be9c(eu) turns nonzero when they're all in. */
static uintptr_t pouch_eu(uintptr_t actor) {
    static const uint32_t w_eu[] = {0xf9411408, 0xb4000068, 0xf9411900, 0xd65f03c0};
    uintptr_t (*get_eu)(uintptr_t) = (uintptr_t (*)(uintptr_t))game_fn(0xcbffa0, w_eu, 4);
    return get_eu && actor ? get_eu(actor) : 0;
}
static unsigned dress_show(uintptr_t eu, uintptr_t world, uintptr_t pe);
static void dress_log(const char *when) {
    static const uint32_t w_done[] = {0x52887508, 0x8b080008, 0xb9400109, 0x7100053f, 0x54000500, 0xb9400909};
    uint32_t (*all_created)(uintptr_t) = (uint32_t (*)(uintptr_t))game_fn(0x1b7be9c, w_done, 6);
    for (unsigned i = 0; i < stalker_count; i++) {
        if (!is_lonk_name(stalkers[i].name)) continue;
        uintptr_t eu = pouch_eu(stalkers[i].actor);
        if (!eu) { lonk_plat_log("[survey] dress %s: no equipment user\n", when); continue; }
        uint32_t state[20] = {0};
        for (unsigned s = 0; s < 20; s++) read_mem(eu + 0x43a8 + s * 8, &state[s], 4);
        uint64_t link[3][3] = {{0}};
        for (unsigned s = 9; s < 12; s++) read_mem(eu + 0xe0 + (s - 9) * 0x18, link[s - 9], 0x18);
        lonk_plat_log("[survey] dress %s: eu=%#llx all_created=%u creating 9/10/11/19=%u/%u/%u/%u links 9=%llx,%llx 10=%llx,%llx 11=%llx,%llx\n", when,
                (unsigned long long)eu, all_created ? all_created(eu) : 0xffffffffu, state[9], state[10], state[11], state[19],
                (unsigned long long)link[0][1], (unsigned long long)link[0][2], (unsigned long long)link[1][1], (unsigned long long)link[1][2],
                (unsigned long long)link[2][1], (unsigned long long)link[2][2]);
    }
}
/* Every frame once he's dressed: the game keeps putting his pieces back in the menu's scene (that's the flashing, then no legs), so they
   go back to the world scene each frame. Logs how often that was needed every 10 s. */
static unsigned fuse_show(uintptr_t eu, uintptr_t world, uintptr_t owner, uintptr_t pe);
/* Read a single snapshot of the same pouch bank used by empty-name equip.
   No GameData reference or borrowed string survives the callback. */
typedef struct { uintptr_t desc; int32_t index; uint8_t array, pad[3]; } PouchRef;
_Static_assert(sizeof(PouchRef)==16, "pouch reference");
typedef struct {
    char name[64], part[64];
    uint32_t dye;
    int detail;
} TwinItem;

static int pouch_string(uintptr_t p, char out[64]) {
    return p && read_mem(p,out,64) && memchr(out,0,64);
}

static int twin_item(unsigned k, TwinItem *out) {
    static const uint32_t index_key[] = {0x90b81999,0x90b81999,0x90b81999,0x05777012,0xedb97ebf,0xeecbbe92};
    const PouchRef *(*category)(uintptr_t,unsigned) = game_fn(0xd61a80,(uint32_t[]){0x51002028,0x71000d1f,0x54000169,0xb9418809,0x91002008},5);
    bool (*child)(uintptr_t,PouchRef *,const PouchRef *,uint32_t) = game_fn(0x16fac0,(uint32_t[]){0x340007e3,0xf9400049,0xb40007a9,0xf9400528,0xb4000768},5);
    bool (*integer)(uintptr_t,int32_t *,const PouchRef *,uint32_t) = game_fn(0x710a20,(uint32_t[]){0xd10103ff,0xa9017bfd,0xa90257f6,0xa9034ff4,0x910043fd},5);
    bool (*element)(uintptr_t,PouchRef *,const PouchRef *,uint32_t,int32_t) = game_fn(0x282ed8,(uint32_t[]){0x34000563,0xf9400049,0xb4000529,0xf9400528,0xb40004e8},5);
    bool (*color)(uintptr_t,uint32_t *,const PouchRef *,uint32_t) = game_fn(0x980288,(uint32_t[]){0xa9bc7bfd,0xf9000bf7,0xa90257f6,0xa9034ff4,0x910003fd},5);
    bool (*name)(uintptr_t,const char **,const PouchRef *,uint32_t) = game_fn(0x6e76d0,(uint32_t[]){0xd10143ff,0xa9017bfd,0xf90013f7,0xa90357f6,0xa9044ff4},5);
    *out = (TwinItem){0};
    if (k>=6 || !category || !child || !integer || !element || !color || !name ||
        read_ptr(survey_main+0x395dff0)!=survey_main+0x3ad66b0 ||
        read_ptr(survey_main+0x39601e8)!=survey_main+0x3a81678) return 0;
    uintptr_t gd=read_ptr(survey_main+0x3ad66b0), pm=read_ptr(survey_main+0x3a81678);
    if (!gd || !pm) return 0;
    const PouchRef *root=category(pm,(unsigned[]){0,1,3,4,4,4}[k]);
    PouchRef indices={0}, item={0}, combined={0};
    int32_t i=-1;
    if (!root || (k>=3 && !child(gd,&indices,root,0x07d8b094)) ||
        !integer(gd,&i,k>=3 ? &indices : root,index_key[k])) return 0;
    if (i==-1) {
        if (k>=3) strcpy(out->name,(const char *[]){"Armor_999_Head","Armor_Default_Upper","Armor_Default_Lower"}[k-3]);
        out->detail=1;
        return 1;
    }
    const char *s="";
    if (i<0 || !element(gd,&item,root,0x4290322e,i) || !name(gd,&s,&item,0x25efa387) ||
        !pouch_string((uintptr_t)s,out->name) || !out->name[0]) return 0;
    if (k>=3) out->detail=color(gd,&out->dye,&item,0x9a5f7490);
    else if (k!=1 && child(gd,&combined,&item,0x42a18401)) {
        s="";
        out->detail=name(gd,&s,&combined,0x25efa387) && pouch_string((uintptr_t)s,out->part);
    }
    return 1;
}

typedef struct {
    TwinItem copied, pending;
    int seeded, waiting, manual;
} TwinWatch;
static KEEP TwinWatch twin_items[6];
static int twin_absent(unsigned link) {
    unsigned k=link==0 || link==11 ? 0 : link==3 || link==14 ? 1 : link==4 ? 2 : 3;
    return k<3 && twin_items[k].seeded && !twin_items[k].manual && !twin_items[k].copied.name[0];
}
static int twin_changed(const TwinItem *a, const TwinItem *b) {
    return strcmp(a->name,b->name) || (a->detail && b->detail &&
        (a->dye!=b->dye || strcmp(a->part,b->part)));
}
static void dress_invalidate(void);
static int twin_confirm(TwinWatch *w, TwinItem now, int busy) {
    if (!w->seeded || !twin_changed(&w->copied,&now)) {
        if (!w->seeded || now.detail) w->copied=now;
        w->seeded=1;
        w->waiting=0;
        return 0;
    }
    if (!w->waiting || twin_changed(&w->pending,&now) || w->pending.detail!=now.detail) {
        w->pending=now;
        w->waiting=1;
        return 0;
    }
    if (busy) return 0;
    dress_invalidate();
    w->copied=now;
    w->manual=0;
    w->waiting=0;
    return 1;
}

/* Keep the source snapshot intact. An explicit base name bypasses
   Combined without making the watcher rediscover the same fuse. */
static uint64_t gear_frame;
static struct twin_check {
    uintptr_t parent,eu,pe;
    uint32_t key;
    uint64_t frame;
    TwinItem item;
} checked_gear[3];

/* Cache link indices only. Resolve every active link afresh, including its
   reference and the guard against displaying the player's own equipment. */
static struct {
    uintptr_t owner, eu, pe, world;
    uint32_t id, active;
    unsigned age;
    int twin, outfit;
} dress_slots;
static void dress_invalidate(void) { dress_slots.eu = 0; }

static int twin_bare(unsigned k,const TwinItem *item) {
    if (k!=0 && k!=2) return 0;
    if (!item->detail) return 1;
    const char *part=item->part;
    if (!*part) return 0;
    if (k==2) return strcmp(part,"Item_Chilled_01") && strcmp(part,"Item_Chilled_02") &&
                     strcmp(part,"Item_Chilled_03");
    return !strncmp(part,"SpObj_",6) || !strcmp(part,"BombFruit") || !strncmp(part,"Obj_Bomb",8);
}
typedef void (*TwinEquip)(uintptr_t,uint32_t,const char **,int32_t,bool,bool);
static void twin_equip(TwinEquip equip,uintptr_t eu,uintptr_t pe,unsigned slot) {
    dress_invalidate();
    static const char *empty="";
    static char bases[3][64];
    static const char *names[3];
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE_VAL(const char *, empty, "");
    GUEST_CACHE(bases);
    GUEST_CACHE(names);
#endif
    unsigned k=slot==0 ? 0 : slot==8 ? 2 : 1;
    if (k!=1) {
        checked_gear[k].parent=0;
        if (k==2 && surf.pose) surf.blocked=1;
        TwinItem item;
        unsigned link=k==2 ? 4 : 0;
        if (!twin_item(k,&item)) {
            item=(TwinItem){0};
            eu_link_name(pe,link,item.name);
        }
        if (twin_bare(k,&item)) {
            if (*item.name) {
                if (strncmp(item.name,k==2?"Weapon_Shield_":"Weapon_",k==2?14:7)) return;
                strcpy(bases[k],item.name);
                names[k]=bases[k];
                equip(eu,slot,&names[k],-1,0,0);
                return;
            }
            /* A source link with an unreadable base must never initiate
               a pouch copy. An empty slot has no equipment to promote. */
            uint32_t state;
            uintptr_t handle;
            if (!pe || twin_items[k].copied.name[0] ||
                !read_mem(pe+0x28+link*0x18,&handle,sizeof handle) || handle ||
                !read_mem(pe+0x43a8+slot*8,&state,4) || state) return;
        }
    }
    equip(eu,slot,&empty,-1,0,0);
}
static uintptr_t fuse_parent(uintptr_t actor,uintptr_t *component) {
    uintptr_t table=actor ? read_ptr(actor+0x228) : 0;
    uintptr_t part=table ? read_ptr(table+0x120) : 0;
    if (component) *component=part;
    if (!part || read_ptr(part+0x18)!=actor) return 0;
    return eu_link_actor(part+0x2f0-0x20,0);
}
/* Track only parts we actually promoted. A detach is observed at the
   parent link, including replacement without an explicit equip call. */
typedef struct {
    uintptr_t owner, actor, model, menu, world, parent;
    uint32_t owner_id, key, parent_id;
    unsigned link, retries;
    int retired, hidden;
} ShownPart;
static KEEP ShownPart fuse_shown[16];
static KEEP unsigned fuse_next;
static ShownPart *fuse_record(uintptr_t actor, uintptr_t model) {
    uint32_t key=fuse_key(actor+0x390);
    for (unsigned i=0;i<16;i++) {
        ShownPart *p=&fuse_shown[i];
        if (p->actor==actor && p->model==model && p->key==key) return p;
    }
    return NULL;
}
static int fuse_foreign(uintptr_t actor, uintptr_t pe, uintptr_t eu) {
    if (!pe || !eu || eu==pe) return 1;
    for (unsigned i=0;i<20;i++)
        if (actor==eu_link_actor(pe,i) || actor==eu_link_actor(eu,i)) return 1;
    uintptr_t parts[4];
    unsigned n=fuse_parts(pe,parts,3);
    for (unsigned i=0;i<n;i++) if (parts[i]==actor) return 1;
    return 0;
}
/* Check the actual copy before drawing a shield or writing its palette.
   A nearby sword fuse must not be mistaken for a shield attachment. */
static int twin_usable(uintptr_t eu,uintptr_t pe,unsigned k) {
    unsigned link=k==2 ? 4 : 0;
    const TwinWatch *watch=&twin_items[k];
    uintptr_t parent=eu_link_actor(eu,link);
    if (!parent || !pe || eu==pe || parent==eu_link_actor(pe,link)) return 0;
    if (watch->manual && !k) return 1;
    char name[64];
    TwinItem manual={0};
    const TwinItem *item=watch->manual ? &manual : &watch->copied;
    if (k==2 && surf.pose && surf.absent>0 && !*item->name) return 1;
    if (!watch->manual && (!watch->seeded || !*item->name || !actor_name_at(parent,name) ||
        strcmp(item->name,name))) return 0;
    if (k==0 && !twin_bare(k,item)) return 1;
    int fused=!twin_bare(k,item) && item->part[0];
    /* The creation tree walk is costly. Cache a verified bare actor
       briefly, invalidating on recopy, identity or source changes. */
    struct twin_check *cache=&checked_gear[k];
    uint32_t key=fuse_key(parent+0x390);
    if (!key) return 0;
    if (!fused && !watch->waiting && cache->parent==parent && cache->key==key && cache->eu==eu &&
        cache->pe==pe && gear_frame-cache->frame<12 && item->detail==cache->item.detail &&
        !strcmp(item->part,cache->item.part)) return 1;
    cache->parent=0;
    uintptr_t parts[4];
    unsigned count=fuse_parts(eu,parts,k),matches=0;
    for (unsigned i=0;i<count;i++) {
        uintptr_t component=0,owner=fuse_parent(parts[i],&component);
        if (!component) continue;
        if (!owner) return 0;
        if (owner!=parent) continue;
        if (!fused || ++matches>1 || !actor_name_at(parts[i],name) ||
            strcmp(name,item->part) || fuse_foreign(parts[i],pe,eu)) return 0;
    }
    if (!fused) *cache=(struct twin_check){parent,eu,pe,key,gear_frame,*item};
    return matches==(unsigned)fused;
}

static int fuse_attached(const ShownPart *p, uintptr_t parent) {
    return p->parent==parent && parent && p->parent_id==fuse_key(parent+0x390);
}
/* Creation order alone is ambiguous. Require a single promoted blade
   attachment and an independent, live ActorLink back to this weapon. */
static uintptr_t fuse_blade(uintptr_t owner,uintptr_t eu,uintptr_t pe,uintptr_t blade,
                            uintptr_t *component,uint32_t *key) {
    const TwinWatch *watch=&twin_items[0];
    if (!watch->seeded || watch->manual || watch->waiting || !watch->copied.detail ||
        !*watch->copied.part || !owner || !eu || !pe || eu==pe || !blade ||
        eu_link_actor(eu,0)!=blade || eu_link_actor(pe,0)==blade) return 0;
    const ShownPart *part=NULL;
    for (int i=0;i<16;i++) {
        const ShownPart *p=&fuse_shown[i];
        if (p->owner!=owner || p->link || p->retired || p->hidden || !fuse_attached(p,blade)) continue;
        if (part) return 0;
        part=p;
    }
    if (!part || !part->world || !part->model || !part->key || !part->owner_id || !part->parent_id ||
        part->owner_id!=fuse_key(owner+0x390) || !part->actor || part->actor==owner ||
        fuse_lookup(blade+0x390,part->key)!=part->actor || fuse_key(part->actor+0x390)!=part->key ||
        fuse_parent(part->actor,component)!=blade || fuse_foreign(part->actor,pe,eu)) return 0;
    uintptr_t (*model)(uintptr_t)=game_fn(0xba8854,(uint32_t[]){0xf9411408,0xb4000168,0xf9400500,0xb4000100,0xf9400008},5);
    uintptr_t parent=model ? model(blade) : 0;
    char name[64];
    float a[3],b[3];
    if (!parent || model(part->actor)!=part->model || read_ptr(parent+0x60)!=part->world ||
        read_ptr(part->model+0x60)!=part->world || !actor_name_at(blade,name) || strcmp(name,watch->copied.name) ||
        !actor_name_at(part->actor,name) || strcmp(name,watch->copied.part) ||
        !read_mem(part->actor+ACTOR_POS,a,12) || !valid_xyz(a) || !read_mem(blade+ACTOR_POS,b,12) ||
        !valid_xyz(b) || hypotf(hypotf(a[0]-b[0],a[2]-b[2]),a[1]-b[1])>3) return 0;
    *key=part->key;
    return part->actor;
}
static void fuse_retire(uintptr_t owner, uintptr_t eu, uintptr_t pe, uintptr_t world) {
    uintptr_t (*model)(uintptr_t)=game_fn(0xba8854,(uint32_t[]){0xf9411408,0xb4000168,0xf9400500,0xb4000100,0xf9400008},5);
    void (*bind)(uintptr_t,uintptr_t)=game_fn(0x585d58,(uint32_t[]){0xaa0003e8,0xf9403000,0xf100001f,0xfa411004,0x54000081},5);
    if (!model || !bind || !world || !pe || pe==eu) return;
    for (unsigned i=0;i<16;i++) {
        ShownPart *p=&fuse_shown[i];
        if (!p->key || !p->owner_id || p->owner!=owner || p->retired || p->world!=world || p->menu!=fuse_menu_scene ||
            p->owner_id!=fuse_key(owner+0x390)) continue;
        uintptr_t current=eu_link_actor(eu,p->link);
        int attached=fuse_attached(p,current);
        int hide=!lonk_twin || twin_absent(p->link) ||
                 (p->link==4 && twin_bare(2,&twin_items[2].copied)) ||
                 (!p->link && twin_bare(0,&twin_items[0].copied));
        if (attached && (!hide || p->hidden)) continue;
        if (p->retries++>=90) { p->retired=1; continue; }
        if (p->retries>2 && p->retries%15) continue;
        if (fuse_lookup(owner+0x390,p->key)!=p->actor) { p->retired=1; continue; }
        if (fuse_foreign(p->actor,pe,eu)) continue;
        if (!hide) {
            uintptr_t parts[4];
            unsigned n=fuse_parts(eu,parts,3), j=0;
            while (j<n && parts[j]!=p->actor) ++j;
            if (j<n) continue;
        }
        if (model(p->actor)!=p->model) { p->retired=1; continue; }
        if (read_ptr(p->model+0x60)==world) bind(p->model,p->menu);
        if (read_ptr(p->model+0x60)==p->menu) {
            p->retired=!attached; p->hidden=attached;
            p->retries=0;
        }
    }
}
static int dress_probe_once;
static void __attribute__((unused)) dress_probe_request(void) { dress_probe_once = 1; }
static void dress_probe_offsets(const char *label, uintptr_t base, uintptr_t menu) {
    if (!menu) return;
    for (unsigned off = 0; off <= 0x200; off += 8)
        if (read_ptr(base + off) == menu)
            lonk_say("[survey] dress probe: %s+0x%x\n", label, off);
}
static void dress_keep(uintptr_t player) {
    static const uint32_t w_done[] = {0x52887508, 0x8b080008, 0xb9400109, 0x7100053f, 0x54000500, 0xb9400909};
    static const uint32_t w_model[] = {0xf9411408, 0xb4000168, 0xf9400500, 0xb4000100, 0xf9400008};
    static unsigned frames, moved;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(frames); GUEST_CACHE(moved);
#endif
    uint32_t (*all_created)(uintptr_t) = (uint32_t (*)(uintptr_t))game_fn(0x1b7be9c, w_done, 6);
    uintptr_t (*get_model)(uintptr_t) = (uintptr_t (*)(uintptr_t))game_fn(0xba8854, w_model, 5);
    if (!all_created || !get_model) return;
    uintptr_t world_model = get_model(player), world = world_model ? read_ptr(world_model + 0x60) : 0;
    for (unsigned i = 0; i < stalker_count; i++) {
        if (!is_lonk_name(stalkers[i].name)) continue;
        uintptr_t eu = pouch_eu(stalkers[i].actor);
        uintptr_t pe=pouch_eu(player);
        if (!eu || !world || !pe || eu==pe) continue;
        fuse_retire(stalkers[i].actor,eu,pe,world);
        int ready = all_created(eu) != 0;
        if (dress_slots.owner != stalkers[i].actor || dress_slots.id != stalker_id[i] || !ready) {
            dress_invalidate();
            dress_slots.owner = stalkers[i].actor;
            dress_slots.id = stalker_id[i];
        }
        moved+=dress_show(eu,world,pe);
        if (!ready) dress_invalidate();   /* rescan through the first complete tick */
        if (dress_probe_once) {
            dress_probe_once = 0;
            dress_probe_offsets(LONK_ACTOR, stalkers[i].actor, fuse_menu_scene);
            dress_probe_offsets("EquipmentUser", eu, fuse_menu_scene);
        }
        if (lonk_twin && ready) moved += fuse_show(eu,world,stalkers[i].actor,pe);   /* (each new part logged once) */
    }
    if (++frames == 600) { lonk_plat_log("[survey] dress keep: %u pieces moved back to the world in 600 frames\n", moved); frames = moved = 0; }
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
static unsigned fuse_show(uintptr_t eu, uintptr_t world, uintptr_t owner, uintptr_t pe) {
    static const uint32_t w_model[] = {0xf9411408, 0xb4000168, 0xf9400500, 0xb4000100, 0xf9400008};
    static const uint32_t w_bind[] = {0xaa0003e8, 0xf9403000, 0xf100001f, 0xfa411004, 0x54000081};
    static const uint32_t w_mask[] = {0x79449008, 0xb9401009, 0x6b08013f, 0x1a883128, 0x34000168};
    uintptr_t (*get_model)(uintptr_t) = (uintptr_t (*)(uintptr_t))game_fn(0xba8854, w_model, 5);
    void (*bind)(uintptr_t, uintptr_t) = (void (*)(uintptr_t, uintptr_t))game_fn(0x585d58, w_bind, 5);
    void (*set_mask)(uintptr_t, uint32_t) = (void (*)(uintptr_t, uint32_t))game_fn(0x50138c, w_mask, 5);
    if (!get_model || !bind || !set_mask || !fuse_menu_scene || !world || world==fuse_menu_scene) return 0;
    unsigned moved = 0;
    /* the search is a few thousand small reads (3.0 of his 3.4 ms a frame, measured): every 15 frames, or at once when
       his weapon, bow or shield changes */
    static uintptr_t found[3][4], had[3];
    static unsigned got[3], age;
    static uint32_t keys[3][4], parent_id[3];
    static uintptr_t last_eu, last_world, previous[3][4];
    static uint32_t last_key[3][4];
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(found); GUEST_CACHE(had); GUEST_CACHE(last_eu); GUEST_CACHE(last_world);
    GUEST_CACHE(previous); GUEST_CACHE(got); GUEST_CACHE(parent_id);
    GUEST_CACHE(last_key); GUEST_CACHE(keys); GUEST_CACHE(age);
#endif
    if (last_eu!=eu || last_world!=world) {
        memset(previous,0,sizeof previous);
        memset(had,0,sizeof had);
        memset(got,0,sizeof got);
        last_eu=eu; last_world=world;
    }
    uintptr_t has[3] = {eu_link_actor(eu, 0), eu_link_actor(eu, 3), eu_link_actor(eu, 4)};
    unsigned turn = 3;
    if (++age >= 5) { age = 0; turn = ++fuse_turn % 3; }
    for (unsigned k = 0; k < 3; k++) {
        uint32_t id=has[k] ? fuse_key(has[k]+0x390) : 0;
        if (has[k]!=had[k] || id!=parent_id[k]) memset(previous[k],0,sizeof previous[k]);
        else if (k!=turn) continue;
        parent_id[k]=id;
        got[k] = fuse_parts(eu, found[k], k);
        had[k] = has[k];
        for (unsigned j = 0; j < got[k]; j++) keys[k][j] = fuse_key(found[k][j] + 0x390);
    }
    for (unsigned k=0;k<3;k++) {
        if (!has[k] || twin_absent((unsigned[]){0,3,4}[k])) continue;
        for (unsigned j=0;j<got[k];j++) {
            char name[ACTOR_NAME_CAP];
            uintptr_t part=found[k][j];
            if (!keys[k][j] || fuse_lookup(has[k]+0x390,keys[k][j])!=part || !actor_name_at(part,name)) {
                had[k]=0; got[k]=0;
                break;
            }
            const TwinItem *item=&twin_items[k].copied;
            float p[3], w[3];
            if (!read_mem(part+ACTOR_POS,p,sizeof p) || !read_mem(has[k]+ACTOR_POS,w,sizeof w) ||
                !valid_xyz(p) || !valid_xyz(w) || hypotf(hypotf(p[0]-w[0],p[1]-w[1]),p[2]-w[2])>3) continue;
            uintptr_t model=get_model(part);
            if (twin_bare(k,item) || (item->detail && strcmp(item->part,name)) ||
                (k==2 && (twin_items[k].waiting || fuse_parent(part,NULL)!=has[k]))) continue;
            if (!model || !owner || read_ptr(model+0x60)!=fuse_menu_scene) continue;
            if (previous[k][j]!=model || last_key[k][j]!=keys[k][j]) {
                previous[k][j]=model; last_key[k][j]=keys[k][j]; continue;
            }
            uintptr_t parent_model=get_model(has[k]);
            if (!parent_model || read_ptr(parent_model+0x60)!=world || fuse_foreign(part,pe,eu)) continue;
            ShownPart *record=fuse_record(part,model);
            if (record && (record->retired || !fuse_attached(record,has[k]))) continue;
            bind(model,world);
            if (read_ptr(model+0x60)!=world) continue;
            if (!record) record=&fuse_shown[fuse_next++%16];
            *record=(ShownPart){owner,part,model,fuse_menu_scene,world,has[k],fuse_key(owner+0x390),
                keys[k][j],parent_id[k],(unsigned[]){0,3,4}[k],0,0,0};
            set_mask(model,UINT32_MAX);
            moved++;
            if (moved==1) lonk_plat_log("[survey] fuse: %s into the world\n",name);
        }
    }
    return moved;
}
/* At most the gate's 20 ActorLinks can be held together. Stop acquiring
   links at the first denied release and retain every outstanding reference
   only while the original world is still valid. */
#ifdef LONK_TARGET_GUEST
static uintptr_t pending_refs[20];
static unsigned pending_count;
static void forget_pending_refs(void) {
    memset(pending_refs, 0, sizeof pending_refs);
    pending_count = 0;
}
static int release_pending_refs(void) {
    while (pending_count) {
        if (!lonk_plat_atomic_release_ref(pending_refs[pending_count-1])) return 0;
        pending_refs[--pending_count] = 0;
    }
    return 1;
}
static void release_actor_ref(uintptr_t actor) {
    uintptr_t addr;
    if (!ptr_add_checked(actor, 0x1b0, &addr) || lonk_plat_atomic_release_ref(addr)) return;
    if (pending_count >= sizeof pending_refs / sizeof *pending_refs) {
        lonk_plat_log("[survey] ActorLink release queue full\n");
        return;
    }
    pending_refs[pending_count++] = addr;
    lonk_plat_log("[survey] holding ActorLink until writable\n");
}
#else
static inline void release_actor_ref(uintptr_t actor) {
    lonk_plat_atomic_release_ref(actor + 0x1b0);
}
#endif
static unsigned dress_show(uintptr_t eu, uintptr_t world, uintptr_t pe) {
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
    if (!valid || !get || !get_model || !bind || !set_mask) { lonk_plat_log("[survey] dress show: function mismatch\n"); return 0; }
    int full = dress_probe_once || dress_slots.eu != eu || dress_slots.pe != pe ||
               dress_slots.world != world || dress_slots.twin != lonk_twin ||
               dress_slots.outfit != lonk_outfit || dress_slots.age >= 60;
    if (full) {
        dress_slots.eu = eu;
        dress_slots.pe = pe;
        dress_slots.world = world;
        dress_slots.twin = lonk_twin;
        dress_slots.outfit = lonk_outfit;
        dress_slots.age = 0;
    }
    dress_slots.age++;
    unsigned moved = 0;
    uint32_t active = 0;
    for (int slot = 0; slot < 20; slot++) {
        uint32_t bit = 1u << slot;
        if (!full && !(dress_slots.active & bit)) continue;
        uintptr_t link = eu + 0x20 + (uintptr_t)slot * 0x18;
        if (!valid(link)) continue;
#ifdef LONK_TARGET_GUEST
        if (pending_count) break;
#endif
        link_ref ref = get(link);
        if (!ref.actor) continue;
        active |= bit;
        if (ref.actor!=eu_link_actor(pe,slot)) {
            uintptr_t model=get_model(ref.actor), scene=model ? read_ptr(model+0x60) : 0;
            if (dress_probe_once && model && scene != world) {
                char name[ACTOR_NAME_CAP];
                lonk_say("[survey] dress probe: slot %d %s\n", slot, actor_name_at(ref.actor, name) ? name : "?");
            }
            int weapon=slot<8 || (slot>=11 && slot<18);
            if (model && (twin_absent(slot) || (!lonk_twin && weapon))) set_mask(model,0);
            else if (scene && world && scene!=world) {
                bind(model,world);
                if (read_ptr(model+0x60)==world) {
                    set_mask(model,UINT32_MAX);
                    fuse_menu_scene=scene;
                    ++moved;
                }
            }
        }
        if (ref.held) release_actor_ref(ref.actor);
    }
    if (dress_slots.active & ~active) dress_invalidate();   /* replacement may still be spawning */
    dress_slots.active = active;
    return moved;
}
static void dress_run(uintptr_t player) {
    dress_invalidate();
    static const uint32_t w_equip[] = {0xd10383ff, 0xa9087bfd, 0xa9096ffc, 0xa90a67fa, 0xa90b5ff8, 0xa90c57f6};
    void (*equip)(uintptr_t, uint32_t, const char **, int32_t, bool, bool) =
        (void (*)(uintptr_t, uint32_t, const char **, int32_t, bool, bool))game_fn(0x1b6cd78, w_equip, 6);
    if (!equip) { lonk_plat_log("[survey] dress: function mismatch\n"); return; }
    static const char *empty = "", *hand = "PlayerRaulHand", *hair = "Armor_999_Head", *upper = "Armor_Default_Upper", *lower = "Armor_Default_Lower";
    static char held[64];   /* the game may keep the name pointer */
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE_VAL(const char *, empty, ""); GUEST_CACHE_VAL(const char *, hand, "PlayerRaulHand");
    GUEST_CACHE_VAL(const char *, hair, "Armor_999_Head");
    GUEST_CACHE_VAL(const char *, upper, "Armor_Default_Upper");
    GUEST_CACHE_VAL(const char *, lower, "Armor_Default_Lower");
    GUEST_CACHE(held);
#endif
    snprintf(held, sizeof held, "%s", dress_name);
    static const char *one;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(one);
#endif
    one = held;
    for (unsigned i = 0; i < stalker_count; i++) {
        if (!is_lonk_name(stalkers[i].name)) continue;
        uintptr_t eu = pouch_eu(stalkers[i].actor);
        if (!eu || eu==pouch_eu(player)) { lonk_plat_log("[survey] dress: " LONK_ACTOR " %#llx has no equipment user\n", (unsigned long long)stalkers[i].actor); continue; }
        if (dress_slot >= 0) {
            for (unsigned k=0;k<3;k++) if (dress_slot==(int[]){0,7,8}[k]) twin_items[k].manual=held[0]!=0;
            if (!held[0] && (dress_slot==0 || dress_slot==8))
                twin_equip(equip,eu,pouch_eu(player),dress_slot);
            else equip(eu, (uint32_t)dress_slot, held[0] ? &one : &empty, held[0] ? dress_dye : -1, 0, 0);
            lonk_plat_log("[survey] dress: slot %d <- \"%s\"\n", dress_slot, held);
        } else {   /* his own look (hair and underwear) by name, an outfit, or twinning: "" is "whatever the player has on" */
            memset(twin_items,0,sizeof twin_items);
            if (lonk_twin) for (unsigned k=0;k<6;k++)
                twin_items[k].seeded=twin_item(k,&twin_items[k].copied);
            static char set[3][24];
            static const char *set_ptr[3];
#ifdef LONK_TARGET_GUEST
            GUEST_CACHE(set);
            GUEST_CACHE(set_ptr);
#endif
            for (int k = 0; k < 3; k++) {
                snprintf(set[k], sizeof set[k], "Armor_%03d_%s", lonk_outfit, k == 0 ? "Head" : k == 1 ? "Upper" : "Lower");
                set_ptr[k] = set[k];
            }
            equip(eu, 9, lonk_outfit ? &set_ptr[0] : lonk_twin ? &empty : &hair, -1, 0, 0);
            equip(eu, 10, lonk_outfit ? &set_ptr[1] : lonk_twin ? &empty : &upper, -1, 0, 0);
            equip(eu, 11, lonk_outfit ? &set_ptr[2] : lonk_twin ? &empty : &lower, -1, 0, 0);
            if (lonk_outfit) lonk_plat_log("[survey] dress: %s, %s, %s (and your weapons)\n", set[0], set[1], set[2]);
            equip(eu, 19, &hand, -1, 0, 0);
            if (lonk_twin) for (unsigned w = 0; w < 3; w++) twin_equip(equip,eu,pouch_eu(player),(unsigned[]){0,7,8}[w]);   /* and your sword, bow, shield */
            if (lonk_twin && !lonk_outfit) lonk_plat_log("[survey] dress: twins (your outfit and weapons), arm %s\n", hand);
            if (!lonk_twin) lonk_plat_log("[survey] dress: %s, %s, %s, arm %s\n", hair, upper, lower, hand);
        }
        dress_watch = 600;
    }
    dress_log("called");
}
/* Only newly admitted actors enter this gate. Hold every ActorLink until
   the complete group has been checked, staged and (body last) revealed. */
typedef struct { uintptr_t actor, model, first; uint32_t id, count; } DressPiece;
static KEEP struct {
    uintptr_t owner, body;
    uint32_t id;
    uint64_t start, sample;
    unsigned age, saved;
    int submitted, outfit, twin;
    char want[4][64];
    DressPiece ready[4];
    struct { uintptr_t instance; uint32_t mask; } masks[32];
} dressing;
static void dress_begin(uintptr_t owner, uint32_t id, uint64_t frame) {
    dress_invalidate();
    memset(&dressing,0,sizeof dressing);
    dressing.owner=owner;
    dressing.id=id;
    dressing.start=frame;
    fuse_menu_scene=0;
}
static unsigned dress_instances(uintptr_t model, int body, uintptr_t *first) {
    uint32_t n;
    uint16_t cap;
    uintptr_t array=model && model<=UINTPTR_MAX-0x248 ? read_ptr(model+0x18) : 0;
    if (!array || !read_mem(model+16,&n,4) || !read_mem(model+0x248,&cap,2)) return 0;
    if (n>cap) n=cap;
    if (n>32) return 0;
    if (body && model!=dressing.body) { dressing.body=model; dressing.saved=0; dressing.sample=0; }
    for (unsigned i=0;i<n;i++) {
        if (array>UINTPTR_MAX-0x38*i) return 0;
        uintptr_t instance=read_ptr(array+0x38*i);
        uint32_t mask;
        if (!instance || instance>UINTPTR_MAX-8 || !read_mem(instance+8,&mask,4)) return 0;
        if (!i) *first=instance;
        if (!body) continue;
        unsigned j=0;
        while (j<dressing.saved && dressing.masks[j].instance!=instance) ++j;
        if (j==32) return 0;
        if (j==dressing.saved) {
            dressing.masks[j].instance=instance;
            dressing.masks[j].mask=mask;
            ++dressing.saved;
        }
    }
    return n;
}
static int dress_stable(uint64_t frame, int complete, const DressPiece pieces[4]) {
    if (!complete) { dressing.sample=0; return 0; }
    int stable=dressing.sample && frame==dressing.sample+1 && !memcmp(dressing.ready,pieces,sizeof dressing.ready);
    memcpy(dressing.ready,pieces,sizeof dressing.ready);
    dressing.sample=frame;
    return stable;
}
static int dress_expected(unsigned k, const char *name) {
    return k<4 && dressing.want[k][0] && !strcmp(name,dressing.want[k]);
}
static int dress_gate(uintptr_t player, uint64_t frame, int running) {
    uintptr_t owner=dressing.owner;
    if (!owner) return 0;
    unsigned i=0;
    while (i<stalker_count && stalkers[i].actor!=owner) ++i;
    if (i==stalker_count || owner==player || stalker_id[i]!=dressing.id || !stalker_live(i)) {
#ifdef LONK_TARGET_GUEST
        /* The guest lifecycle owns quarantining a replaced body. */
        dressing.sample=0;
        return 1;
#else
        dressing.owner=0;
        return 0;
#endif
    }
    uintptr_t (*model)(uintptr_t)=game_fn(0xba8854,(uint32_t[]){0xf9411408,0xb4000168,0xf9400500,0xb4000100,0xf9400008},5);
    void (*mask)(uintptr_t,uint32_t)=game_fn(0x50138c,(uint32_t[]){0x79449008,0xb9401009,0x6b08013f,0x1a883128,0x34000168},5);
    void (*bind)(uintptr_t,uintptr_t)=game_fn(0x585d58,(uint32_t[]){0xaa0003e8,0xf9403000,0xf100001f,0xfa411004,0x54000081},5);
    uint32_t (*done)(uintptr_t)=game_fn(0x1b7be9c,(uint32_t[]){0x52887508,0x8b080008,0xb9400109,0x7100053f,0x54000500,0xb9400909},6);
    typedef struct { uintptr_t actor; uint8_t held, pad[23]; } Ref;
    bool (*valid)(uintptr_t)=game_fn(0x1b2f20,(uint32_t[]){0xa9bd7bfd,0xf9000bf5,0xa9024ff4,0x910003fd,0xb9401008},5);
    Ref (*get)(uintptr_t)=game_fn(0x1afbe4,(uint32_t[]){0xd10183ff,0xa9017bfd,0xf90013f9,0xa9035ff8,0xa90457f6},5);
    if (!model || !mask || !bind || !done || !valid || !get
#ifdef LONK_TARGET_GUEST
        || !guest_equipment_signatures()
#endif
    ) { dressing.sample=0; return 1; }
    uintptr_t body=model(owner);
#ifdef LONK_TARGET_GUEST
    if (!guest_identity()) { dressing.sample=0; return 1; }
#endif
    uintptr_t pm=player ? model(player) : 0, first=0;
    int fresh=!dressing.saved;
    unsigned n=body && body!=pm ? dress_instances(body,1,&first) : 0;
    if (n) {
        mask(body,0);
        if (fresh) lonk_plat_log("[survey] gate: hidden frame=%llu since=%llu instances=%u mask=%x -> %x\n",
            (unsigned long long)frame,(unsigned long long)(frame-dressing.start),n,dressing.masks[0].mask,(unsigned)read_ptr(first+8));
    }
    if (running && drop_request[0]) {
        drop_run(); drop_request[0]=0;
        if (!companion_present()) dressing.owner=0;
        return 1;
    }
    if (running && ++dressing.age>=300) {
        lonk_plat_log("[survey] gate: outfit unavailable, dropping hidden companion\n");
        strcpy(drop_request,LONK_ACTOR);
        drop_run();
        drop_request[0]=0;
        dressing.owner=stalk_left=lonk_respawn_left=dress_left=pouch_idle_left=0;
        return 1;
    }
    uintptr_t world=pm ? read_ptr(pm+0x60) : 0;
    uintptr_t eu=pouch_eu(owner), pe=player ? pouch_eu(player) : 0;
    if (!n || !world || !eu || !pe || eu==pe || read_ptr(body+0x60)!=world) {
        dressing.sample=0;
        return 1;
    }
    int submit=running && (!dressing.submitted || dressing.outfit!=lonk_outfit || dressing.twin!=lonk_twin);
    if (submit) {
        for (unsigned k=0;k<3;k++) {
            char *target=dressing.want[k];
            if (lonk_outfit) snprintf(target,64,"Armor_%03d_%s",lonk_outfit,(const char *[]){"Head","Upper","Lower"}[k]);
            else if (!lonk_twin) strcpy(target,(const char *[]){"Armor_999_Head","Armor_Default_Upper","Armor_Default_Lower"}[k]);
            else {
                TwinItem item;
                if (twin_item(k+3,&item)) strcpy(target,item.name);
                else eu_link_name(pe,k+8,target);
                if (!*target) return 1;
            }
        }
        strcpy(dressing.want[3],"PlayerRaulHand");
        int pending=dress_slot;
        dress_slot=-1;
        dress_run(player);
        dress_slot=pending;
        if (pending<0) dress_left=0;
        dressing.twin=lonk_twin; dressing.outfit=lonk_outfit;
        dressing.submitted=1; dressing.sample=0;
        lonk_plat_log("[survey] gate: submitted frame=%llu %s %s %s\n",(unsigned long long)frame,
                dressing.want[0],dressing.want[1],dressing.want[2]);
    }
    Ref refs[20]={0};
    uintptr_t models[20]={0};
    DressPiece pieces[4]={0};
    uint64_t flags=0;
    int complete=running && dressing.submitted && !submit && done(eu) && read_mem(eu+0x4600,&flags,8) && !(flags&(1ull<<45));
    unsigned need=(flags&(1ull<<21)) ? 9 : 15, have=0;
    for (unsigned l=0;l<20;l++) {
        uintptr_t link=eu+0x20+l*0x18;
        if (!valid(link)) continue;
#ifdef LONK_TARGET_GUEST
        if (pending_count) break;
#endif
        refs[l]=get(link);
        uintptr_t a=refs[l].actor;
        if (!a || a==owner || a==player || a==eu_link_actor(pe,l)) continue;
        uintptr_t m=model(a), instance=0;
        if (!m || m==body || m==pm) continue;
        unsigned count=dress_instances(m,0,&instance);
        if (!count) continue;
        mask(m,0);
        models[l]=m;
        unsigned k=l==18 ? 3 : l>=8 && l<=10 ? l-8 : 4;
        char name[ACTOR_NAME_CAP];
        uint32_t id;
        if (k<4 && actor_name_at(a,name) && dress_expected(k,name) && read_mem(a+16,&id,4) && id) {
            pieces[k]=(DressPiece){a,m,instance,id,count};
            have|=1u<<k;
        }
    }
    int reveal=dress_stable(frame,complete && (have&need)==need,pieces);
    if (reveal) for (unsigned l=0;l<20;l++) {
        uintptr_t m=models[l];
        if (!m || (!lonk_twin && (l<8 || (l>=11 && l<18)))) continue;
        uintptr_t scene=read_ptr(m+0x60);
        if (scene && scene!=world && (!fuse_menu_scene || scene==fuse_menu_scene)) {
            fuse_menu_scene=scene;
            bind(m,world);
        }
        if (read_ptr(m+0x60)!=world) {
            if ((l>=8 && l<=10) || l==18) reveal=0;
            models[l]=0;
        }
    }
    reveal = reveal && read_ptr(body+0x60)==world;
    if (reveal) {
        /* Validate the entire current array before restoring any saved mask.
           An instance can detach or be replaced between hiding and binding. */
        uintptr_t array=0;
        unsigned saved[32];
        uint32_t seen=0;
        if (body>UINTPTR_MAX-0x18 || !read_mem(body+0x18,&array,sizeof array) || !array) reveal=0;
        for (unsigned j=0;reveal && j<n;j++) {
            uintptr_t inst;
            unsigned k=0;
            if (array>UINTPTR_MAX-0x38*j || !read_mem(array+0x38*j,&inst,sizeof inst) ||
                !inst || inst>UINTPTR_MAX-8) { reveal=0; break; }
            while (k<dressing.saved && dressing.masks[k].instance!=inst) ++k;
            if (k==dressing.saved || (seen & (1u<<k)) || !lonk_plat_atomic_ok(inst+8,sizeof(uint32_t))) {
                reveal=0;
                break;
            }
            seen|=1u<<k;
            saved[j]=k;
        }
        if (reveal) {
            for (unsigned l=0;l<20;l++)
                if (models[l] && (lonk_twin || (l>=8 && l<=10) || l>=18)) mask(models[l],UINT32_MAX);
            for (unsigned j=0;j<n;j++) {
                unsigned k=saved[j];
                if (!lonk_plat_atomic_store_u32(dressing.masks[k].instance+8,dressing.masks[k].mask)) {
                    mask(body,0);
                    for (unsigned l=0;l<20;l++) if (models[l]) mask(models[l],0);
                    reveal=0;
                    break;
                }
            }
        }
    }
    if (reveal) {
        lonk_plat_log("[survey] gate: reveal frame=%llu after=%llu links=%x world=1 body=%x\n",
                (unsigned long long)frame,(unsigned long long)(frame-dressing.start),have,(unsigned)read_ptr(first+8));
        dressing.owner=0;
    } else if (dressing.age==90 || dressing.age==180)
        lonk_plat_log("[survey] gate: pending age=%u done=%d have=%x need=%x\n",dressing.age,complete,have,need);
    for (unsigned l=0;l<20;l++) if (refs[l].actor && refs[l].held)
        release_actor_ref(refs[l].actor);
    return dressing.owner!=0;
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
#ifdef LONK_TARGET_GUEST
    if (pending_count) return;
#endif
    link_ref ref = get(link);
    if (!ref.actor) return;
    read_mem(read_ptr(ref.actor + GAME_ACTOR_NAME), out, 63);
    out[63] = 0;
    if (ref.held) release_actor_ref(ref.actor);
}
#ifndef LONK_TARGET_GUEST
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
        lonk_plat_log("[survey] euscan: eu+%#llx -> %s\n", (unsigned long long)off, text);
        if (ref.held) release_actor_ref(ref.actor);
    }
}
/* "survey peek wscan": what an equipment user's weapon (link 0) and shield (4) point at, looking for the fused part: actor
   pointers and ActorLinks in the actor and one pointer deeper, by name */
#endif
static int actor_name_at(uintptr_t actor, char out[ACTOR_NAME_CAP]) {
    uintptr_t np = read_ptr(actor + GAME_ACTOR_NAME);
    out[0] = 0;
    if (np < 0x100000000ull || np > 0x7fffffffffffull || !read_mem(np, out, ACTOR_NAME_CAP - 1)) return 0;
    out[ACTOR_NAME_CAP - 1] = 0;
    int k = 0;
    while (out[k] && (isalnum((unsigned char)out[k]) || out[k] == '_')) k++;
    return k >= 4 && !out[k];
}
#ifndef LONK_TARGET_GUEST
static void weapon_scan_area(uintptr_t base, size_t size, uintptr_t self, const char *who, const char *path) {
    for (uintptr_t off = 0; off + 8 <= size; off += 8) {
        uintptr_t v = read_ptr(base + off), q = read_ptr(base + off + 8);
        char text[64];
        if (v != self && v >= 0x100000000ull && v <= 0x7fffffffffffull && !(v & 7) && actor_name_at(v, text))
        {
            float at[3] = {NAN, NAN, NAN};
            read_mem(v + ACTOR_POS, at, sizeof at);
            lonk_plat_log("[survey] wscan %s: %s+%#llx -> actor %s (%#llx) at %.2f,%.2f,%.2f\n", who, path, (unsigned long long)off, text, (unsigned long long)v, at[0], at[1], at[2]);
        }
        /* an ActorLink, decoded by reading only (calling the game's get on what merely looks like one crashed the game: it locks
           the handle's mutex): {.., handle +8, id +0x10}, live when handle+0x48 == id, the actor's base at handle+0x40 */
        uint32_t id = 0, now = 0;
        if (q < 0x100000000ull || q > 0x7fffffffffffull || (q & 7) || !read_mem(base + off + 0x10, &id, 4) || id == 0xffffffffu || !id) continue;
        if (!read_mem(q + 0x48, &now, 4) || now != id) continue;
        uintptr_t obj = read_ptr(q + 0x40);
        if (obj && obj != self && actor_name_at(obj, text))
            lonk_plat_log("[survey] wscan %s: %s+%#llx -> link %s (%#llx)\n", who, path, (unsigned long long)off, text, (unsigned long long)obj);
    }
}
static void weapon_scan(uintptr_t eu, const char *who) {
    static const uint32_t w_valid[] = {0xa9bd7bfd, 0xf9000bf5, 0xa9024ff4, 0x910003fd, 0xb9401008};
    static const uint32_t w_get[] = {0xd10183ff, 0xa9017bfd, 0xf90013f9, 0xa9035ff8, 0xa90457f6};
    typedef struct { uintptr_t actor; uint8_t held, pad[23]; } link_ref;
    bool (*valid)(uintptr_t) = (bool (*)(uintptr_t))game_fn(0x1b2f20, w_valid, 5);
    link_ref (*get)(uintptr_t) = (link_ref (*)(uintptr_t))game_fn(0x1afbe4, w_get, 5);
    if (!eu || !valid || !get) { lonk_plat_log("[survey] wscan %s: no equipment user\n", who); return; }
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
            lonk_plat_log("[survey] wscan %s: link %d = %s (%#llx) at %.2f,%.2f,%.2f\n", who, k ? 4 : 0, text, (unsigned long long)ref.actor, at[0], at[1], at[2]);
        }
        weapon_scan_area(ref.actor, 0x1000, ref.actor, who, "w");
        {   /* the component that points at your fused part (w+0x398), raw */
            uintptr_t c = read_ptr(ref.actor + 0x398);
            uint64_t q[16] = {0};
            read_mem(c, q, sizeof q);
            lonk_plat_log("[survey] wscan %s: w+0x398 = %#llx:", who, (unsigned long long)c);
            for (int k = 0; k < 16; k++) lonk_plat_log(" %llx", (unsigned long long)q[k]);
            lonk_plat_log("\n");
        }
        for (uintptr_t off = 0; off < 0x1000; off += 8) {   /* one pointer deeper: its components */
            uintptr_t c = read_ptr(ref.actor + off);
            uint64_t probe;
            if (c < 0x100000000ull || c > 0x7fffffffffffull || (c & 7) || c == ref.actor || !read_mem(c, &probe, 8)) continue;
            snprintf(path, sizeof path, "w+%#llx>", (unsigned long long)off);
            weapon_scan_area(c, 0x300, ref.actor, who, path);
        }
        if (ref.held) release_actor_ref(ref.actor);
    }
}
#endif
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
    if (!sheathe) { lonk_plat_log("[survey] sheathe: function mismatch\n"); return; }
    for (unsigned i = 0; i < stalker_count; i++) {
        if (!is_lonk_name(stalkers[i].name)) continue;
        uintptr_t eu = pouch_eu(stalkers[i].actor);
        if (!eu) continue;
        uint8_t before[8] = {0}, after[8] = {0};
        read_mem(eu + 0x4620, before, sizeof before);
        for (unsigned k = 0; k < 3; k++) sheathe(eu, (uint32_t[]){0, 4, 3}[k], 0);
        read_mem(eu + 0x4620, after, sizeof after);
        lonk_plat_log("[survey] sheathe: states weapon/bow/shield %u/%u/%u -> %u/%u/%u\n", before[0], before[3], before[4], after[0], after[3], after[4]);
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
static int player_bow_out(uintptr_t player) {
    static const uint32_t words[]={0xd101c3ff, 0xa9017bfd, 0xf90013fb, 0xa90367fa, 0xa9045ff8, 0xa90557f6};
    bool (*drawn)(uintptr_t,uint32_t)=game_fn(0x3e322c,words,6);
    uintptr_t pe=pouch_eu(player);
    return drawn && pe && drawn(pe,3) && !drawn(pe,0) && !drawn(pe,4);
}
static int draw_was, draw_reaching, draw_fresh;
static unsigned draw_settle;
/* Classify the base link, never the fuse child or Weapon_SpearSheath. */
static const char *twin_weapon_kind(uintptr_t eu) {
    char name[64];
    eu_link_name(eu, 0, name);
    if (!strncmp(name, "Weapon_Spear_", 13)) return "Spear";
    if (!strncmp(name, "Weapon_Lsword_", 14)) return "Lsword";
    return !strncmp(name, "Weapon_Sword_", 13) ? "Sword" : "";
}
static void twin_reset(void) {
    draw_was = draw_reaching = draw_fresh = draw_settle = 0;
    lonk_armed = lonk_shield = lonk_bow = lonk_arm_blunt = lonk_arm_fused = 0;
    lonk_equip_clip = bow_legs = duel_bow = 0;
    lonk_winding = 0;
    if (lonk_emote == GAIT_EQUIP) lonk_emote_left = 0;
}
static int player_drawn, ride_stowed, block_shield, block_weapon;
/* Autonomous shots need a distinct equipped twin link. Neither the
   player's drawn state nor the count in the player's quiver is relevant. */
static int twin_bow_ready(uintptr_t pe, uintptr_t twin) {
    uintptr_t eu=twin ? pouch_eu(twin) : 0;
    if (!pe || !eu || eu==pe) return 0;
    uintptr_t mine=eu_link_actor(eu,3), yours=eu_link_actor(pe,3);
    return mine && yours && mine!=yours;
}
static void twin_draw(uintptr_t player) {
    player_drawn=0;
    static const uint32_t w_draw[] = {0xd102c3ff, 0xa9067bfd, 0xa90767fa, 0xa9085ff8, 0xa90957f6, 0xa90a4ff4};
    static const uint32_t w_drawn[] = {0xd101c3ff, 0xa9017bfd, 0xf90013fb, 0xa90367fa, 0xa9045ff8, 0xa90557f6};
    static const uint32_t w_sheathe[] = {0xd10183ff, 0xa9017bfd, 0xf90013f9, 0xa9035ff8, 0xa90457f6, 0xa9054ff4};
    void (*draw)(uintptr_t, uint32_t) = (void (*)(uintptr_t, uint32_t))game_fn(0x4f5700, w_draw, 6);
    void (*sheathe)(uintptr_t, uint32_t, uint32_t) = (void (*)(uintptr_t, uint32_t, uint32_t))game_fn(0x4f5194, w_sheathe, 6);
    bool (*drawn)(uintptr_t, uint32_t) = (bool (*)(uintptr_t, uint32_t))game_fn(0x3e322c, w_drawn, 6);
    uintptr_t pe = pouch_eu(player);
    if (!draw || !sheathe || !drawn || !pe || !companion_present()) { twin_reset(); return; }
    if (surf.pose) {
        lonk_armed=lonk_shield=lonk_bow=draw_reaching=0;
        uintptr_t eu=0;
        for (unsigned i=0;i<stalker_count;i++) if (stalkers[i].actor==surf.owner &&
            is_lonk_name(stalkers[i].name)) eu=pouch_eu(surf.owner);
        if (eu && eu!=pe && eu_link_actor(eu,4)==surf.shield && fuse_key(surf.shield+0x390)==surf.shield_id)
            for (unsigned k=0;k<3;k++) {
                unsigned link=(unsigned[]){0,3,4}[k];
                if (drawn(eu,link)) sheathe(eu,link,0);
            }
        return;
    }
    block_shield=block_weapon=1;
    for (unsigned i=0;i<stalker_count;i++) {
        if (!is_lonk_name(stalkers[i].name)) continue;
        uintptr_t eu=pouch_eu(stalkers[i].actor);
        if (eu && eu!=pe) {
            block_shield=!twin_usable(eu,pe,2);
            block_weapon=!twin_usable(eu,pe,0);
            /* Decide which hands to use from this frame's copy, including
               the first frame after a bow or a weapon swap. */
            const char *kind=twin_weapon_kind(eu);
            if (*kind) strcpy(lonk_arm_kind,kind);
            else block_weapon=1;
            if (!strcmp(kind,"Spear")) {
                const TwinWatch *watch=&twin_items[0];
                lonk_arm_fused=!watch->manual && !twin_bare(0,&watch->copied) && watch->copied.part[0];
            }
        }
        break;
    }
    /* Guarding with an empty sword hand still draws the shield. Keep the
       sword's reach animation and armed poses independent of that hand. */
    int yours = drawn(pe, 0), shield = drawn(pe, 4);
    int spear = !strcmp(lonk_arm_kind, "Spear");
    player_drawn=yours || drawn(pe,3);
    if (test_lock && !yours && !drawn(pe, 3)) {
        shield = 1;
        if (test_guard_sword && (spear || !strcmp(lonk_arm_kind, "Sword") || (test_combo && !strcmp(lonk_arm_kind, "Lsword")))) yours = 1;
    }
    lonk_bow = drawn(pe, 3) && !yours && !shield;
    if (lonk_kind == LONK_DUEL || coop_active) {
        int two_handed = spear || !strcmp(lonk_arm_kind, "Lsword");
        lonk_bow = 0;
        if (duel_bow && (coop_active || melee_friendly()))
            for (unsigned i=0;i<stalker_count;i++)
                if (is_lonk_name(stalkers[i].name))
                    lonk_bow=twin_bow_ready(pe,stalkers[i].actor);
        shield = !two_handed && !lonk_bow;
        yours = !lonk_bow && eu_link_actor(pe, 0);
        /* While the pouch copy settles, don't start a thrust with a
           spear left over from a different source weapon. */
        if (yours && spear && strcmp(twin_weapon_kind(pe), "Spear")) yours = 0;
    }
    if (yours && (coop_active || lonk_kind == LONK_DUEL || lonk_kind == LONK_SPAR)) {
        int available = 0;
        for (unsigned i = 0; i < stalker_count; i++) {
            if (!is_lonk_name(stalkers[i].name)) continue;
            uintptr_t eu = pouch_eu(stalkers[i].actor);
            available = eu && eu != pe && eu_link_actor(eu,0) && eu_link_actor(eu,0)!=eu_link_actor(pe,0);
            break;
        }
        if (!available) yours = 0;
    }
    if (block_weapon) yours=0;
    if (block_shield || (spear && yours)) shield=lonk_shield=0;
    if (ride_stowed || rival_quiet()) yours = shield = lonk_bow = 0;
    lonk_armed = yours;
    lonk_arm_blunt = yours && !spear && ((test_combo && test_blunt) || bb_bool(player, "WeaponBlunt") == 1);
    if (yours && !spear) { int v = bb_bool(player, "IsAttachedWeapon"); if (v == 0 || v == 1) lonk_arm_fused = v == 1; }
    if (yours != draw_was) lonk_plat_log("[survey] twins: you %s your weapons, so does he\n", yours ? "draw" : "put away");
    draw_was = yours;
    int clip_on = lonk_emote == GAIT_EQUIP && lonk_emote_left, playing = clip_on && lonk_gait == GAIT_EQUIP;
    float loop = 0;
    if (playing && lonk_body) read_mem(lonk_body + 0x1e0, &loop, sizeof loop);
    if (draw_reaching && (!clip_on || (draw_reaching == 1) != yours)) draw_reaching = 0;   /* cut short, or you changed your mind: they just switch */
    if (playing && loop < 0.15f) draw_fresh = 1;   /* (the slot shows the last clip's loop for a frame or two) */
    for (unsigned i = 0; i < stalker_count; i++) {
        if (!is_lonk_name(stalkers[i].name)) continue;
        uintptr_t eu = pouch_eu(stalkers[i].actor);
        if (!eu || eu==pe) { twin_reset(); continue; }
        /* his bow never stays out without yours: the game draws it on him by itself (he's the pause menu's Link: right after
           you picked up arrows it came out and sat in his left hand 80 s, till you picked up a mushroom; measured) */
        static uintptr_t bow_owner;
#ifdef LONK_TARGET_GUEST
        GUEST_CACHE(bow_owner);
#endif
        int planned_sheath=bow_owner==eu;
        bow_owner=lonk_bow ? eu : 0;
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
#ifdef LONK_TARGET_GUEST
            GUEST_CACHE(times); GUEST_CACHE(said_at);
#endif
            sheathe(eu, 3, 0);
            if (!planned_sheath) {
                ++times;
                if (body_frame_now-said_at>120) {
                    lonk_say("[survey] lonk: his bow was out on its own, put away (%u)\n",times);
                    said_at=body_frame_now;
                }
            }
        }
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
            lonk_plat_log("[survey] twins: he reaches for his %s (%s)\n", lonk_arm_kind, yours ? "draw" : "put away");
        }
        if (draw_reaching == 1 && (!playing || !draw_fresh || loop < lonk_draw_at)) continue;
        if (draw_reaching == 2 && (!playing || !draw_fresh || loop < lonk_put_at)) continue;
        draw_reaching = 0;
        for (unsigned k = 0; k < 2; k++) {   /* each one as yours: with a two-hander your shield stays on your back (tested) */
            uint32_t link = k ? 4 : 0;
            int want = k ? shield : yours;
            if (want && !drawn(eu, link)) draw(eu, link);
            else if (!want && drawn(eu, link)) sheathe(eu, link, 0);
            if (link == 4) lonk_shield = want && drawn(eu, 4);
        }
    }
}
/* Watch individual pouch slots independently of the slow repair and tree scan. */
static int lonk_paused;   /* World clock or ownership check suspended companion writes. */
static int lonk_recopy;   /* "survey lonk recopy": re-copy your weapons, bow and shield now (a test of the fuse re-copy) */

/* No actor or buffer addresses survive here. Only undo an exact match on
   the same live equipment generation, never overwrite a new engine pose. */
struct board_copy {
    uint32_t key;
    float original[12], drawn[12];
};
static struct board_copy board_copies[2][2];
static int board_restore(struct board_copy *copy,uint32_t key,uintptr_t at,const float *m) {
    int same=key && key==copy->key && !memcmp(m,copy->drawn,sizeof copy->drawn);
    copy->key=0;
    return same && write_mem(at,copy->original,sizeof copy->original);
}
/* The equipment controller replaces actor transforms before drawing.
   Move only a rigid palette matching the live attachment, once per buffer.
   The next equipment update restores the original on dismount. */
static int board_palette(uintptr_t model,const float *pos,const float *old,const float *rot,
                         const float *mat,uint32_t key,int child) {
    uintptr_t side=read_ptr(model+0x18),pal=read_ptr(read_ptr(side+0x200)+8);
    uintptr_t res=read_ptr(read_ptr(side+0x120)+0x18);
    uint16_t counts[3];
    if (!key || !pal || !res || !read_mem(res+0x38,counts,sizeof counts) || counts[1] || counts[2] ||
        !counts[0] || counts[0]>64) return 0;
    int wrote=0;
    for (int b=0;b<2;b++) {
        float m[12],out[12]={0},offset[3],cell[3];
        uintptr_t at=pal+b*0x100;
        if (!read_mem(at,m,sizeof m)) continue;
        struct board_copy *copy=&board_copies[child][b];
        if (!mat) { board_restore(copy,key,at,m); continue; }
        if (copy->key==key && !memcmp(m,copy->drawn,sizeof m)) continue;
        copy->key=0;
        int match=1;
        for (int k=0;k<3;k++) {
            cell[k]=10*floorf(pos[k]/10);
            float v=m[4*k+3]+cell[k];
            if (!isfinite(v) || fabsf(v-pos[k])>.03f) match=0;
            offset[k]=v-old[k];
        }
        for (int k=0;k<12;k++) if (!isfinite(m[k])) match=0;
        if (!match) continue;
        for (int i=0;i<3;i++) {
            out[4*i+3]=mat[4*i+3]-cell[i];
            for (int k=0;k<3;k++) for (int a=0;a<3;a++) {
                float delta=mat[4*i+a]*rot[3*k+a];
                out[4*i+3]+=delta*offset[k];
                for (int j=0;j<3;j++) out[4*i+j]+=delta*m[4*k+j];
            }
        }
        for (int k=0;k<12;k++) if (!isfinite(out[k])) match=0;
        if (!match || !write_mem(at,out,sizeof out)) continue;
        copy->key=key;
        memcpy(copy->original,m,sizeof m);
        memcpy(copy->drawn,out,sizeof out);
        wrote++;
        if (!child && read_mem(at,m,sizeof m)) {
            surf.buffers|=1u<<b;
            /* Estimate each sole from the lower of its toe and heel, using
               joint heights above level ground and the read-back grip plane. */
            float clearance[2]={INFINITY,INFINITY};
            for (int i=0;i<4;i++) {
                float distance=i<2?-.035f:-.115f;
                for (int k=0;k<3;k++) distance+=(surf.joints[i][k]-cell[k]-m[4*k+3])*m[4*k+1];
                clearance[i%2]=fminf(clearance[i%2],distance);
            }
            surf.gap=fmaxf(fabsf(clearance[0]),fabsf(clearance[1]));
        }
    }
    return wrote;
}
/* The slide leaves are single samples. Cross-fade only the freshly
   drawn pose over the preceding buffer, in actor-relative coordinates.
   Never include root travel, an old costume, or the player's palettes. */
/* Use the lateral axis as a reference even when the soles point
   straight ahead or behind. Fall back to the banked deck on bad bones. */
static void board_flip_mat(float *mat,const float *sole,const float *waist,float yaw) {
    float u[3];
    for (int k=0;k<3;k++) u[k]=waist[k]-sole[k];
    float len=hypotf(hypotf(u[0],u[2]),u[1]);
    if (!(len>=.35f && len<=1.4f)) return;
    for (int k=0;k<3;k++) u[k]/=len;
    float rx=cosf(yaw),rz=-sinf(yaw);
    float f[]={-rz*u[1],rz*u[0]-rx*u[2],rx*u[1]};
    len=hypotf(hypotf(f[0],f[2]),f[1]);
    if (!(len>.1f)) return;
    for (int k=0;k<3;k++) f[k]/=len;
    for (int k=0;k<3;k++) {
        int i=(k+1)%3,j=(k+2)%3;
        mat[4*k]=u[i]*f[j]-u[j]*f[i];
        mat[4*k+1]=u[k];
        mat[4*k+2]=f[k];
        mat[4*k+3]=sole[k]-.075f*u[k];
    }
}
static void board_fade(uint64_t frame,const float *pos,const float *cell) {
    static float prev[3];
    static uint32_t owner;
    static uint64_t seen;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(prev);
    GUEST_CACHE(owner);
    GUEST_CACHE(seen);
#endif
    int consecutive=owner==surf.owner_id && seen+1==frame;
    owner=surf.owner_id;
    seen=frame;
    float shift[3];
    for (int k=0;k<3;k++) {
        shift[k]=pos[k]-cell[k]-prev[k];
        prev[k]=pos[k]-cell[k];
    }
    if (!consecutive || surf.age>.18f) return;
    float mix=fminf(1,lonk_dt/fmaxf(.01f,.17f-surf.age));
    if (mix>=1) return;
    for (int i=0;i<5;i++) {
        struct body_model *m=&body_models[1][i];
        if (!m->model || m->changed!=frame || frame<=m->appeared+1 || !m->matrices || m->matrices>m->count ||
            m->matrices>300 || !m->copy) continue;
        int shared=0;
        for (int j=0;j<5;j++) if (body_models[0][j].palette==m->palette) shared=1;
        if (shared) continue;
        uintptr_t at=m->palette+(m->cur?m->copy:0),before=m->palette+(m->cur?0:m->copy);
        float a[300*12],b[300*12];
        size_t bytes=m->matrices*12*sizeof(float);
        if (!read_mem(before,a,bytes) || !read_mem(at,b,bytes)) continue;
        unsigned k=0;
        for (;k<m->matrices*12;k++) {
            float from=a[k]+(k%4==3?shift[k%12/4]:0);
            if (!isfinite(from) || !isfinite(b[k]) || fabsf(from-b[k])>5) break;
            b[k]=from+(b[k]-from)*mix;
        }
        if (k<m->matrices*12 || k<24 || !write_mem(at,b,bytes)) continue;
        /* Don't let our own write win the next buffer change detection. */
        float sum=0;
        for (k=0;k<24;k++) sum+=b[k]*(float)(k+1);
        if (m->cur) m->sum_b=sum; else m->sum=sum;
    }
}
/* Link 4 stays equipped. Resolve it again before drawing, since a recopy
   can retire the shield between the movement and attachment passes. */
static void board_place(uintptr_t player,uintptr_t him,uint64_t frame) {
    static uint32_t last_owner,last_shield;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(last_owner); GUEST_CACHE(last_shield);
#endif
    int riding=surf.pose!=0;
    surf.restore=0;
    if (!him || lonk_paused || !lonk_twin || (!riding && !last_shield)) return;
    uintptr_t eu=pouch_eu(him),pe=pouch_eu(player),board=eu?eu_link_actor(eu,4):0;
    uint32_t owner_id=fuse_key(him+0x390), key=board?fuse_key(board+0x390):0;
    if (riding && (surf.blocked || !eu || !pe || !twin_usable(eu,pe,2))) {
        surf.pose=0; surf.blocked=1; riding=0;
    }
    int restore=!riding && owner_id==last_owner && key==last_shield;
    last_owner=last_shield=0;
    if (!eu || !pe || eu==pe || !board || eu_link_actor(pe,4)==board ||
        (!restore && (!riding || surf.owner!=him || surf.shield!=board ||
                      surf.owner_id!=owner_id || surf.shield_id!=key))) return;
    uintptr_t (*gm)(uintptr_t)=game_fn(0xba8854,(uint32_t[]){0xf9411408,0xb4000168,0xf9400500,0xb4000100,0xf9400008},5);
    if (!gm) return;
    uintptr_t model=gm(board);
    float pos[3],cell[3],sole[3]={0},old[3],rot[9];
    if (!model || !read_mem(him+ACTOR_POS,pos,sizeof pos) || !read_mem(board+ACTOR_POS,old,sizeof old) ||
        !read_mem(board+ACTOR_ROT,rot,sizeof rot) || !valid_xyz(pos) || !valid_xyz(old)) return;
    for (int k=0;k<3;k++) cell[k]=10*floorf(pos[k]/10);
    float mat[12];
    int wrote;
    if (restore) goto apply;
    last_owner=owner_id;
    last_shield=key;
    board_fade(frame,pos,cell);
    float feet[2][3]={{0}},joints[4][3];
    int src;
    for (int i=6;i<10;i++) {
        float b[3];
        if (!body_bone(1,i,cell,frame,b,&src)) {
            /* Static, one-frame poses stop changing the tracking checksum. */
            if (!surf.samples) return;
            memcpy(feet,surf.feet,sizeof feet);
            memcpy(joints,surf.joints,sizeof joints);
            break;
        }
        memcpy(joints[i-6],b,sizeof b);
        for (int k=0;k<3;k++) feet[i%2][k]+=.5f*b[k];
    }
    for (int k=0;k<3;k++) sole[k]=.5f*(feet[0][k]+feet[1][k]);
    /* A carve lifts one boot. Bank the deck toward the line through
       both soles, limiting the correction during the flip. */
    float n[3],span[3],length=0,dot=0;
    for (int k=0;k<3;k++) {
        span[k]=feet[1][k]-feet[0][k];
        length+=span[k]*span[k];
        dot+=surf.plane[k]*span[k];
    }
    float bank=dot/fmaxf(.04f,length);
    if (fabsf(bank)*sqrtf(length)>.28f) bank=copysignf(.28f/sqrtf(length),bank);
    for (int k=0;k<3;k++) n[k]=surf.plane[k]-bank*span[k];
    float norm=hypotf(hypotf(n[0],n[2]),n[1]);
    for (int k=0;k<3;k++) n[k]/=norm;
    float x=sinf(surf.yaw),z=cosf(surf.yaw);
    float y=-(n[0]*x+n[2]*z)/n[1],l=hypotf(1,y);
    x/=l; y/=l; z/=l;
    /* The shield's positive Y points into the grip, Z along the deck. */
    memcpy(mat,(float[]){n[1]*z-n[2]*y,n[0],x,0, n[2]*x-n[0]*z,n[1],y,0, n[0]*y-n[1]*x,n[2],z,0},sizeof mat);
    for (int k=0;k<3;k++) {
        if (!isfinite(sole[k]) || fabsf(sole[k]-pos[k])>2.5f) return;
        mat[4*k+3]=sole[k]-.075f*n[k];
    }
    float waist[3];
    if ((surf.pose==BOARD_ON || surf.pose==BOARD_MOVING) && body_bone(1,12,cell,frame,waist,&src))
        board_flip_mat(mat,sole,waist,surf.yaw);
    /* Prefer the authored socket when the drawn model exposes it and
       its pivot agrees with the boots. Armor can omit non-skinned bones. */
    float socket[3];
    if (body_bone(1,BODY_PARTS,cell,frame,socket,&src) &&
        hypotf(hypotf(socket[0]-mat[3],socket[2]-mat[11]),socket[1]-mat[7])<.04f) {
        for (int k=0;k<3;k++) mat[4*k+3]=socket[k];
        surf.socket++;
    }
    memcpy(surf.feet,feet,sizeof feet);
    memcpy(surf.joints,joints,sizeof joints);
apply:
    /* Candidate searches also find nearby sword fuses. Only an actual
       link-4 promotion with the right owner, parent and part may ride. */
    wrote=board_palette(model,old,old,rot,restore?NULL:mat,key,0);
    if (!wrote && !restore) return;
    surf.samples+=wrote;
    const TwinItem *item=&twin_items[2].copied;
    if (!item->detail || !item->part[0] || twin_bare(2,item)) return;
    for (int j=0;j<16;j++) {
        ShownPart *part=&fuse_shown[j];
        char name[ACTOR_NAME_CAP];
        if (part->owner!=him || part->owner_id!=owner_id || part->retired || part->hidden ||
            part->link!=4 || fuse_parent(part->actor,NULL)!=board || !fuse_attached(part,board) || !part->key ||
            fuse_lookup(board+0x390,part->key)!=part->actor || fuse_foreign(part->actor,pe,eu) ||
            !actor_name_at(part->actor,name) || strcmp(name,item->part) ||
            gm(part->actor)!=part->model || read_ptr(part->model+0x60)!=read_ptr(model+0x60)) continue;
        float child[3];
        if (read_mem(part->actor+ACTOR_POS,child,sizeof child) && valid_xyz(child) &&
            hypotf(hypotf(child[0]-old[0],child[2]-old[2]),child[1]-old[1])<3) {
            surf.children+=board_palette(part->model,child,old,rot,restore?NULL:mat,part->key,1);
            break;
        }
    }
}
static int board_step(uint64_t,uintptr_t,const char *,const float *,float,float,float,int);
