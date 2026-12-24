#if defined(TOTK_GAME_V143)
/* The companion has a NormalArrow pool of his own. Use the
   shooter directly. The equipment user's post-shot callbacks also
   change pouch state and weapon durability. */
enum { ARROW_KEY = 0x669e0164 };
static uintptr_t arrow_pool(uintptr_t owner, uintptr_t *shooter, unsigned *count) {
    uintptr_t components = read_ptr(owner + 0x228);
    *shooter = components ? read_ptr(components + 0x448) : 0;
    if (!*shooter || read_ptr(*shooter + 0x18) != owner) return 0;
    uintptr_t table = read_ptr(*shooter + 0x20);
    uint32_t n = 0;
    if (!table || !read_mem(*shooter + 0x2c, &n, 4) || !n || n > 128) return 0;
    for (unsigned i = 0; i < n; i++) {
        uintptr_t entry = table + ((ARROW_KEY % n + i) % n) * 0x38;
        uint32_t key;
        if (!read_mem(entry, &key, 4) || !key) break;
        if (key == ARROW_KEY && read_mem(entry + 8, count, 4) && *count && *count <= 64)
            return read_ptr(entry + 0x10);
    }
    return 0;
}

static int arrow_fire_ok(uintptr_t shooter,unsigned index);
static int arrow_request(uintptr_t shooter, unsigned count, int index, const float start[3], const float velocity[3], const float stats[6], int power) {
    static const uint32_t w_init[] = {0xaa0003e8, 0xaa0003e9, 0xb900081f, 0xaa0003ee, 0xb000eeea};
    static const uint32_t w_prep[] = {0xa9bd7bfd, 0xf9000bf5, 0xa9024ff4, 0x910003fd, 0x52832e08};
    static const uint32_t w_fire[] = {0xd10143ff, 0xa9017bfd, 0xf90013f7, 0xa90357f6, 0xa9044ff4};
    void (*init)(void *) = game_fn(0x1b809ec, w_init, 5);
    int (*prepare)(uintptr_t, void *) = game_fn(0x1bf8df4, w_prep, 5);
    bool (*fire)(uintptr_t, void *, const float *, bool, const float *) = game_fn(0x1bf8f74, w_fire, 5);
    uintptr_t vt = survey_main + 0x3672538;
    if (!init || !prepare || !fire || read_ptr(vt + 0x28) != survey_main + 0x1b8066c) return -2;
    /* Prepare uses the same inline blackboard as the launch request,
       offset by 16 bytes. The slot and actor belong exclusively to him. */
    union { uint64_t align; unsigned char b[0x1980]; } arg = {0};
    unsigned char *b = arg.b;
    uint32_t key = ARROW_KEY;
    if (index < 0) {
        /* A release may only consume the nock prepared during draw. */
        if (lonk_gait==GAIT_BOW_SHOOT || lonk_gait==GAIT_BOW_AIR_SHOOT) return -1;
        init(b + 16);
        uint32_t any = UINT32_MAX;
        memcpy(b, &key, 4);
        uintptr_t empty = read_ptr(survey_main + 0x395db78);
        memcpy(b + 8, &empty, 8);
        memset(b + 16, 0, 8);
        memcpy(b + 20, &any, 4);
        memcpy(b + 0x1930, start, 12);
        float one = 1, nan = NAN;
        for (int i = 0; i < 3; i++) memcpy(b + 0x193c + i * 16, &one, 4);
        memcpy(b + 0x1960, &nan, 4);
        b[0x1964] = 18;
        b[0x1968] = 1;
        memcpy(b + 0x196c, &one, 4);
        b[0x1970] = 1;
        return prepare(shooter, b);
    }
    if ((unsigned)index >= count || !arrow_fire_ok(shooter,index)) return -1;
    init(b);
    memcpy(b, &vt, 8);
    memcpy(b + 0x1928, &key, 4);
    memcpy(b + 0x1950, velocity, 12);
    memcpy(b + 0x1930, &power, 4);
    /* Fire the exact nocked slot with normal recoverable-arrow flags. */
    memcpy(b + 0x192c, &index, 4);
    b[0x1938] = 2;
    b[0x1939] = 11;
    static const char *const names[] = {"Range", "Acceleration", "TerminalSpeed", "FallAcceleration", "FallSpeed", "GravitationalAcceleration"};
    b[0x18] = 6;
    for (int i = 0; i < 6; i++) {
        unsigned char *p = b + 0x20 + 0xc8 * i;
        p[0] = 3;
        snprintf((char *)p + 0x14, 128, "ShootableArrow_%s", names[i]);
        memcpy(p + 0x98, &stats[i], 4);
    }
    return fire(shooter, b, velocity, false, start) ? index : -1;
}

static int arrow_show(uintptr_t player, uintptr_t arrow) {
    static const uint32_t w_model[] = {0xf9411408, 0xb4000168, 0xf9400500, 0xb4000100, 0xf9400008};
    static const uint32_t w_bind[] = {0xaa0003e8, 0xf9403000, 0xf100001f, 0xfa411004, 0x54000081};
    static const uint32_t w_mask[] = {0x79449008, 0xb9401009, 0x6b08013f, 0x1a883128, 0x34000168};
    uintptr_t (*get_model)(uintptr_t) = (uintptr_t (*)(uintptr_t))game_fn(0xba8854, w_model, 5);
    void (*bind)(uintptr_t, uintptr_t) = (void (*)(uintptr_t, uintptr_t))game_fn(0x585d58, w_bind, 5);
    void (*set_mask)(uintptr_t, uint32_t) = (void (*)(uintptr_t, uint32_t))game_fn(0x50138c, w_mask, 5);
    if (!get_model || !bind || !set_mask) return 0;
    uintptr_t model = get_model(arrow), body = get_model(player);
    if (!model || !body) return 0;
    uintptr_t world = read_ptr(body + 0x60), scene = read_ptr(model + 0x60);
    if (!world || !scene) return 0;
    if (scene != world && scene == fuse_menu_scene) {
        bind(model, world);
        set_mask(model, 0xffffffffu);
    }
    return read_ptr(model + 0x60) == world;
}

static float arrow_distance(const float a[3], const float b[3]) {
    return hypotf(hypotf(a[0]-b[0], a[2]-b[2]), a[1]-b[1]);
}

/* Keep the whole forward ray clear of the player's body, including
   near-vertical shots. Never redirect a blocked shot. */
static bool arrow_clear(const float start[3], const float v[3], const float player[3]) {
    float x = player[0]-start[0], z = player[2]-start[2];
    float d = v[0]*v[0] + v[2]*v[2];
    float t = d > 0 ? fmaxf(0, (x*v[0]+z*v[2])/d) : 0;
    return hypotf(x-t*v[0], z-t*v[2]) > .75f;
}

/* Slot states are asynchronous. While a change is pending, the requested
   state (not the old one) determines whether we can move or retire it. */
static int arrow_state(uintptr_t slot) {
    unsigned char state[3];
    if (!read_mem(slot + 0xde, state, sizeof state)) return -1;
    return state[2] ? state[1] : state[0];
}

static bool arrow_return(uintptr_t shooter, uintptr_t slot) {
    static const uint32_t sig[] = {0xd100c3ff, 0xa9017bfd, 0xa9024ff4, 0x910043fd, 0x39437828};
    bool (*retire)(uintptr_t, uintptr_t, bool) = game_fn(0x1bfa7a8, sig, 5);
    return retire && retire(shooter, slot, false);
}

static int arrow_ready(uintptr_t shooter, uintptr_t pool, unsigned count, const float start[3]) {
    int free_slot = 0;
    uint32_t oldest = UINT32_MAX;
    uintptr_t recycle = 0;
    for (unsigned i = 0; i < count; i++) {
        uintptr_t slot = pool + i * 0xf8;
        int state = arrow_state(slot);
        if (state == 1) return (int)i;
        if (state == 0) free_slot = 1;
        uint32_t seq;
        if (state == 3 && read_mem(slot + 0xd4, &seq, 4) && seq < oldest) {
            oldest = seq;
            recycle = slot;
        }
    }
    /* Leave landed arrows available until a new draw needs the space.
       Never recycle an arrow in flight or one being picked up. */
    if (!free_slot) {
        if (recycle) arrow_return(shooter, recycle);
        return -1;
    }
    int index = arrow_request(shooter, count, -1, start, NULL, NULL, 0);
    return (unsigned)index < count ? index : -1;
}

static bool mirror_armed;
static uintptr_t released_slot;
static uint64_t released_frame;

/* The bow's material normally goes through inventory selection. Create
   a separate attachment with a private watcher instead. */
static KEEP struct {
    uintptr_t watcher, arrow, copy;
    uint32_t copy_id;
    uint64_t requested;
    char name[64];
} arrow_fuse;

static uintptr_t arrow_component(uintptr_t actor) {
    uintptr_t components = read_ptr(actor + 0x228);
    uintptr_t c = components ? read_ptr(components + 0x440) : 0;
    return c && read_ptr(c + 0x18) == actor ? c : 0;
}

/* Zero is a readable empty nock. A stale ActorLink or a failed read
   must not pass the autonomous plain-arrow check. */
static uintptr_t arrow_material(uintptr_t c) {
    uintptr_t link,handle;
    if (!c || !read_mem(c+0x130,&link,sizeof link)) return UINTPTR_MAX;
    if (!link) return 0;
    if (!read_mem(link+8,&handle,sizeof handle)) return UINTPTR_MAX;
    if (!handle) {
        uint32_t id;
        return read_mem(link+0x10,&id,4) && (!id || id==UINT32_MAX) ? 0 : UINTPTR_MAX;
    }
    uintptr_t actor=eu_link_actor(link-0x20,0);
    return actor ? actor : UINTPTR_MAX;
}

/* Only mirror the live material link on the player's prepared normal
   arrow. Never pass the source actor, handle or inventory to creation. */
static uintptr_t arrow_selection(uintptr_t player, char name[64]) {
    name[0] = 0;
    uintptr_t eu = pouch_eu(player), shooter;
    unsigned count;
    uint32_t key, index;
    if (!eu || !read_mem(eu + 0x3ef8, &key, 4) || key != ARROW_KEY ||
        !read_mem(eu + 0x3efc, &index, 4)) return 0;
    uintptr_t pool = arrow_pool(player, &shooter, &count);
    if (!pool || index >= count) return 0;
    uintptr_t slot = pool + index * 0xf8;
    if (arrow_state(slot) != 1) return 0;
    uintptr_t actor = eu_link_actor(slot, 0);
    uintptr_t part = actor ? arrow_material(arrow_component(actor)) : 0;
    if (!actor || part==UINTPTR_MAX) return 0;
    if (!part) return slot;
    char item[64];
    uintptr_t components = part ? read_ptr(part + 0x228) : 0;
    if (!components || !read_ptr(components + 0x120) || !actor_name_at(part, item) ||
        !strncmp(item, "Enemy_", 6) || !strncmp(item, "Player", 6) || !strcmp(item, "PouchPlayer") || is_lonk_name(item)) return 0;
    snprintf(name, 64, "%s", item);
    return slot;
}

static bool arrow_blast_clear(const char *item, const float start[3], const float v[3], float speed, const float you[3]) {
    /* Secondary effects may reach the player even if the shaft misses.
       Skip nearby terrain impacts for common area-effect attachments. */
    if (strcmp(item, "BombFruit") && strcmp(item, "FireFruit") && strcmp(item, "ElectricalFruit") &&
        strcmp(item, "IceFruit") && strncmp(item, "Item_Chuchu", 11) && strncmp(item, "Item_Ore_", 9)) return true;
    float end[3], hit[3];
    for (int i = 0; i < 3; i++) end[i] = start[i] + v[i] * (12.f / speed);
    return !ray_cast(start, end, hit, NULL) || arrow_distance(hit, you) > 8.f;
}

static int arrow_physical(const char *name) {
    return name && (!strcmp(name,"Item_Enemy_106") || !strcmp(name,"Item_Enemy_69"));
}
static int arrow_can_attach(uintptr_t arrow,const char *name,uint64_t frame);
static uint32_t arrow_id(uintptr_t actor);
static void arrow_copy_material(uintptr_t player, uintptr_t arrow, const char *name, uint64_t frame) {
    static const uint32_t w_init[] = {0xaa0003e8, 0xaa0003e9, 0xb900081f, 0xaa0003ee, 0xb000eeea};
    static const uint32_t w_bool[] = {0xa9bc7bfd, 0xa9015ff8, 0xa90257f6, 0xa9034ff4, 0x910003fd};
    static const uint32_t w_create[] = {0xa9ba7bfd, 0xa9016ffc, 0x910003fd, 0xa90267fa, 0xa9035ff8};
    static const uint32_t w_take[] = {0xa9bd7bfd, 0xa90157f6, 0xa9024ff4, 0x910003fd, 0xaa0003f5};
    static const uint32_t w_cancel[] = {0xf9400008, 0xb5000068, 0x52800020, 0xd65f03c0, 0xd10143ff};
    static const uint32_t w_attach[] = {0xd10143ff, 0xa9017bfd, 0xf90013f7, 0xa90357f6, 0xa9044ff4};
    static const uint32_t w_clear[] = {0xa9bb7bfd, 0xf9000bf9, 0xa9025ff8, 0xa90357f6, 0xa9044ff4};
    static const uint32_t w_set[] = {0xaa0103e8, 0x52800029, 0x1ac22121, 0xaa0803e2, 0x141c6b2b};
    void (*init)(void *) = game_fn(0x1b809ec, w_init, 5);
    void (*set_bool)(void *, const char **, const uint8_t *) = game_fn(0xc32658, w_bool, 5);
    spawn_create_fn create = game_fn(0x599670, w_create, 5);
    bool (*take)(uintptr_t *, void *, int, uintptr_t) = game_fn(0x19682f8, w_take, 5);
    void (*cancel)(uintptr_t *, bool) = game_fn(0x97df04, w_cancel, 5);
    void (*attach)(uintptr_t, void *, bool) = game_fn(0x1d1ee5c, w_attach, 5);
    void (*clear)(void *) = game_fn(0x1aff9c, w_clear, 5);
    void (*set_transform)(uintptr_t, void *, int) = game_fn(0x2ba758, w_set, 5);
    if (!cancel) return;
    if (!arrow_physical(name) || !arrow_can_attach(arrow,name,frame)) arrow=0;
    uintptr_t *watch = &arrow_fuse.watcher;
    if (*watch && (arrow != arrow_fuse.arrow || strcmp(arrow_fuse.name, name) || frame - arrow_fuse.requested > 120)) {
        cancel(watch, true);
        *watch = 0;
        arrow_fuse.arrow = 0;
    }
    if (!arrow || !*name) {
        arrow_fuse.arrow=arrow_fuse.copy=arrow_fuse.copy_id=0;
        return;
    }
    if (!init || !set_bool || !create || !take || !attach || !clear || !set_transform) return;
    uintptr_t c = arrow_component(arrow);
    uintptr_t drawn = c ? read_ptr(c + 0x40) : 0;
    if (!drawn || read_ptr(c + 0x30) != drawn || read_ptr(drawn + 0x18) != arrow ||
        read_ptr(drawn + 0x50) != c) return;
    if (!*watch) {
        if (arrow_fuse.arrow == arrow && !strcmp(arrow_fuse.name, name) && frame - arrow_fuse.requested < 30) return;
        uintptr_t manager = read_ptr(read_ptr(survey_main + 0x395e008));
        struct spawn_create_arg arg = {0};
        if (!manager || !read_mem(arrow + ACTOR_POS, arg.position, 12) || !valid_xyz(arg.position)) return;
        arg.rotation[0] = arg.rotation[4] = arg.rotation[8] = 1;
        arg.scale[0] = arg.scale[1] = arg.scale[2] = 1;
        arg.name = "";
        arg.flags48[0] = arg.flags48[6] = arg.flags48[7] = 1;
        arg.transform_flags = 1;
        uint64_t request[0x1980 / 8] = {0};
        init(request);
        arg.blackboard_info = request + 1;
        const char *key = "Attachment_IsCreatedAsAttachment";
        uint8_t yes = 1, no = 0;
        set_bool(arg.blackboard_info, &key, &yes);
        key = "Attachment_CanPuchToPouch";
        set_bool(arg.blackboard_info, &key, &no);
        arrow_fuse.arrow = arrow;
        arrow_fuse.requested = frame;
        snprintf(arrow_fuse.name, sizeof arrow_fuse.name, "%s", name);
        const char *item = arrow_fuse.name;
        create((void *)manager, &item, &arg, watch, 0, NULL, NULL, NULL, 0, NULL, NULL);
        return;
    }
    uint16_t phase;
    if (!read_mem(*watch, &phase, 2) || phase != 3) return;
    /* Temporary ActorLink, released after the arrow has its own reference. */
    struct { uintptr_t vt, handle; uint32_t id, flags; } link = {survey_main + 0x361dbf8, 0, UINT32_MAX, 1};
    if (!take(watch, &link, 0, 0)) return;
    uintptr_t material = eu_link_actor((uintptr_t)&link - 0x20, 0);
    char actual[64];
    uint32_t id=arrow_id(material);
    if (id && actor_name_at(material,actual) && arrow_physical(actual) && !strcmp(actual,name) &&
        arrow_can_attach(arrow,name,frame) && arrow_material(c)==0) {
        uint64_t transform[10] = {0};
        set_transform(material, transform, 0);
        attach(drawn, &link, false);
        arrow_fuse.copy=material;
        arrow_fuse.copy_id=id;
        int linked = arrow_material(c) == material;
        int visible = linked && arrow_show(player, material);
        lonk_plat_log("[survey] arrow: fuse=%s linked=%d world=%d frame=%llu\n",
                actual, linked, visible, (unsigned long long)frame);
    }
    clear(&link);
}

/* A token belongs to one draw and one pair of pools. Do not carry
   release authority across a reload, even when native links survive. */
static struct arrow_draw {
    uintptr_t player,him,source,shooter,slot,arrow,source_slot,original;
    uint32_t pid,hid,aid,original_id,part_id;
    uintptr_t source_part;
    uint64_t frame;
    int mode;
    char raw[64],allowed[64];
} nock;
static uint32_t arrow_id(uintptr_t actor) {
    uint32_t id;
    return actor && read_mem(actor+0x10,&id,4) && id!=UINT32_MAX ? id : 0;
}
static int arrow_mode(void) {
    return lonk_kind==LONK_DUEL ? 1 : coop_active ? 2 : 0;
}
static int arrow_owned(const struct arrow_draw *d) {
    if (!d->arrow || !d->aid || !d->pid || !d->hid || d->him==d->player ||
        arrow_id(d->him)!=d->hid || arrow_id(d->player)!=d->pid || arrow_id(d->arrow)!=d->aid) return 0;
    uintptr_t shooter,source;
    unsigned count,n;
    uintptr_t own=arrow_pool(d->him,&shooter,&count),other=arrow_pool(d->player,&source,&n);
    if (!own || !other || own==other || count>6 || shooter!=d->shooter || source!=d->source ||
        shooter==source || d->slot<own || d->slot>=own+count*0xf8 || (d->slot-own)%0xf8 ||
        arrow_state(d->slot)!=1 || eu_link_actor(d->slot,0)!=d->arrow) return 0;
    for (unsigned i=0;i<n;i++) if (eu_link_actor(other+i*0xf8,0)==d->arrow) return 0;
    return 1;
}
static int arrow_can_attach(uintptr_t arrow,const char *name,uint64_t frame) {
    char selected[64];
    return !arrow_mode() && nock.frame==frame && arrow==nock.arrow && arrow_owned(&nock) &&
           arrow_selection(nock.player,selected)==nock.source_slot && nock.source_slot &&
           eu_link_actor(nock.source_slot,0)==nock.original && arrow_id(nock.original)==nock.original_id &&
           arrow_material(arrow_component(nock.original))==nock.source_part &&
           arrow_id(nock.source_part)==nock.part_id && !strcmp(selected,name) && !strcmp(name,nock.allowed);
}
static int arrow_copy_matches(uintptr_t part) {
    return part && part!=UINTPTR_MAX && part==arrow_fuse.copy && arrow_fuse.copy_id &&
           arrow_id(part)==arrow_fuse.copy_id && arrow_fuse.arrow==nock.arrow;
}
static int arrow_fire_ok(uintptr_t shooter,unsigned index) {
    struct arrow_draw *d=&nock;
    uintptr_t s;
    unsigned count;
    char name[64];
    if (d->shooter!=shooter || d->mode!=arrow_mode() || !arrow_owned(d) ||
        arrow_pool(d->him,&s,&count)+index*0xf8!=d->slot ||
        !actor_name_at(d->arrow,name) || strcmp(name,"NormalArrow")) return 0;
    uintptr_t part=arrow_material(arrow_component(d->arrow));
    if (part==UINTPTR_MAX) return 0;
    if (d->mode) return !part;
    if (released_frame!=d->frame+1 || released_slot!=d->source_slot || arrow_state(released_slot)!=2 ||
        eu_link_actor(released_slot,0)!=d->original || arrow_id(d->original)!=d->original_id ||
        !actor_name_at(d->original,name) || strcmp(name,"NormalArrow")) return 0;
    uintptr_t original=arrow_material(arrow_component(d->original));
    if (original==UINTPTR_MAX || original!=d->source_part || arrow_id(original)!=d->part_id ||
        (!!original!=!!*d->raw) ||
        (original && (!actor_name_at(original,name) || strcmp(name,d->raw)))) return 0;
    if (!*d->allowed) return !part && !arrow_physical(d->raw);
    return arrow_copy_matches(part) && part!=original && arrow_physical(d->allowed) && !strcmp(d->raw,d->allowed) &&
           actor_name_at(part,name) && !strcmp(name,d->allowed);
}
static void arrow_cancel(uint64_t frame,int retire) {
    if (arrow_fuse.arrow || arrow_fuse.watcher) arrow_copy_material(0,0,"",frame);
    if (retire && arrow_owned(&nock)) arrow_return(nock.shooter,nock.slot);
    nock=(struct arrow_draw){0};
}
static void arrow_nock(uintptr_t player, uint64_t frame, bool drawing) {
    if (!drawing) { arrow_cancel(frame,1); return; }
    uintptr_t him=0,shooter,source;
    for (unsigned i=0;i<stalker_count;i++)
        if (is_lonk_name(stalkers[i].name)) him=stalkers[i].actor;
    if (!him || him==player) return;
    unsigned count,n;
    uintptr_t pool=arrow_pool(him,&shooter,&count),other=arrow_pool(player,&source,&n);
    if (!pool || !other || count>6 || pool==other || shooter==source) return;
    int mode=arrow_mode();
    if (nock.arrow && (nock.frame+1!=frame || nock.mode!=mode || nock.him!=him || nock.player!=player ||
        nock.shooter!=shooter || nock.source!=source || !arrow_owned(&nock))) {
        arrow_cancel(frame,1);
        return;
    }
    float pos[3], cell[3], l[3], r[3];
    int from;
    if (!read_mem(him + ACTOR_POS, pos, 12) || !valid_xyz(pos)) return;
    for (int i = 0; i < 3; i++) cell[i] = 10 * floorf(pos[i] / 10);
    if (!body_bone(1, 1, cell, frame, l, &from) || !body_bone(1, 4, cell, frame, r, &from) ||
        arrow_distance(l, pos) > 2.5f || arrow_distance(r, pos) > 2.5f) return;
    float span = arrow_distance(l, r);
    if (!(span > .3f && span < 1.2f)) return;
    float x = (l[0]-r[0])/span, y = (l[1]-r[1])/span, z = (l[2]-r[2])/span;
    float h = hypotf(x,z);
    if (!(h > .05f)) return;
    /* The shaft points along local Z. Set its centre between the string
       hand and the bow, keeping the tail by the string during the draw. */
    float start[3] = {r[0]+.46f*x, r[1]+.46f*y, r[2]+.46f*z};
    float m[12] = {z/h, -x*y/h, x, start[0], 0, h, y, start[1], -x/h, -z*y/h, z, start[2]};
    int index = arrow_ready(shooter, pool, count, start);
    if (index < 0) return;
    uintptr_t slot=pool+index*0xf8,arrow=eu_link_actor(slot,0);
    struct arrow_draw next={.player=player,.him=him,.source=source,.shooter=shooter,
        .slot=slot,.arrow=arrow,.pid=arrow_id(player),.hid=arrow_id(him),.aid=arrow_id(arrow),
        .mode=mode,.frame=frame};
    char name[64];
    if (!arrow_owned(&next) || !actor_name_at(arrow,name) || strcmp(name,"NormalArrow")) return;
    if (!mode) {
        next.source_slot=arrow_selection(player,next.raw);
        if (!next.source_slot) return;
        next.original=eu_link_actor(next.source_slot,0);
        next.original_id=arrow_id(next.original);
        if (!next.original_id || next.original==arrow || !actor_name_at(next.original,name) ||
            strcmp(name,"NormalArrow")) return;
        next.source_part=arrow_material(arrow_component(next.original));
        if (next.source_part==UINTPTR_MAX || (!!next.source_part!=!!*next.raw)) return;
        next.part_id=arrow_id(next.source_part);
        if (next.source_part && !next.part_id) return;
        if (arrow_physical(next.raw)) strcpy(next.allowed,next.raw);
    }
    if ((arrow_fuse.watcher && frame-arrow_fuse.requested>120) ||
        (nock.arrow && (nock.arrow!=arrow || nock.original!=next.original ||
                        nock.original_id!=next.original_id || nock.source_part!=next.source_part ||
                        nock.part_id!=next.part_id || strcmp(nock.raw,next.raw)))) {
        arrow_cancel(frame,1);
        return;
    }
    nock=next;
    uintptr_t part=arrow_material(arrow_component(arrow));
    if (part && (!arrow_copy_matches(part) || !*next.allowed || !actor_name_at(part,name) ||
                 strcmp(name,next.allowed))) { arrow_cancel(frame,1); return; }
    if (!arrow_show(player,arrow)) { arrow_cancel(frame,1); return; }
    survey_force((void *)arrow,m,1);
    if (!part && *next.allowed) arrow_copy_material(player,arrow,next.allowed,frame);
}

static uint64_t shot_frame;
static void arrow_step(uintptr_t player, uint64_t frame, bool drawing) {
    static uintptr_t last_owner, last_shooter;
    static uint64_t last_frame;
    static uint32_t last_seq;
    static float last_pos[3], last_player[3];
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(last_owner); GUEST_CACHE(last_shooter);
    GUEST_CACHE(last_frame);
    GUEST_CACHE(last_seq);
    GUEST_CACHE(last_pos); GUEST_CACHE(last_player);
#endif
    int releasing = lonk_gait == GAIT_BOW_SHOOT || lonk_gait == GAIT_BOW_AIR_SHOOT;
    if (!lonk_twin || lonk_pose >= 0 || (!drawing && !releasing)) return;

    uintptr_t him = 0, source;
    for (unsigned i = 0; i < stalker_count; i++)
        if (is_lonk_name(stalkers[i].name)) him = stalkers[i].actor;
    if (!him || him == player) return;
    unsigned n;
    uintptr_t pool = arrow_pool(player, &source, &n);
    uint32_t seq;
    float pos[3], you[3];
    if (!pool || !read_mem(source + 0x6c, &seq, 4) ||
        !read_mem(him + ACTOR_POS, pos, 12) || !valid_xyz(pos) ||
        !read_mem(player + ACTOR_POS, you, 12) || !valid_xyz(you)) return;

    /* Snapshot on draw. Consume each change even if the shot is blocked,
       so a later frame, menu exit or warp can't replay it. */
    static bool was_drawing;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(was_drawing);
#endif
    bool continuous=last_owner==him && last_shooter==source && frame==last_frame+1 &&
                    arrow_distance(pos,last_pos)<2 && arrow_distance(you,last_player)<2;
    if (!continuous) mirror_armed=was_drawing=false;
    if (drawing && !was_drawing) mirror_armed=true;
    was_drawing=drawing;
    bool fresh=mirror_armed && continuous && seq && seq!=last_seq;
    if (fresh) mirror_armed=false;
    last_frame = frame;
    last_owner = him;
    last_shooter = source;
    last_seq = seq;
    memcpy(last_pos, pos, 12);
    memcpy(last_player, you, 12);
    if (!fresh || arrow_distance(pos, you) > 8) return;

    uintptr_t slot = 0;
    for (unsigned i = 0; i < n; i++) {
        uintptr_t s = pool + i * 0xf8;
        uint32_t id;
        if (read_mem(s + 0xd4, &id, 4) && id == seq) { slot = s; break; }
    }
    float v[3], origin[3], stats[6];
    int power, entries;
    if (!slot || !read_mem(slot + 0x7c, v, 12) || !read_mem(slot + 0xa0, origin, 12) ||
        !valid_xyz(origin) || arrow_distance(origin, you) > 3 ||
        !read_mem(slot + 0xbc, &power, 4) || power <= 0 || power > 1000 ||
        !read_mem(slot + 0x10, &entries, 4) || entries < 6) return;
    float speed = hypotf(hypotf(v[0],v[2]),v[1]);
    if (!(speed > .1f && speed < 30)) return;
    uintptr_t values = read_ptr(slot + 8);
    if (!values) return;
    for (int i = 0; i < 6; i++)
        if (!read_mem(values + i * 0xc8 + 0x98, &stats[i], 4) || !isfinite(stats[i])) return;

    float start[3], cell[3];
    int from;
    for (int i = 0; i < 3; i++) cell[i] = 10 * floorf(pos[i]/10);
    /* The left wrist holds his bow. When culled, use the same local
       launch offset as the player's, translated to his position. */
    bool wrist = body_bone(1, 1, cell, frame, start, &from) && arrow_distance(start, pos) <= 2.5f;
    if (!wrist)
        for (int i = 0; i < 3; i++) start[i] = pos[i] + (origin[i] - you[i]);
    if (!arrow_clear(start, v, you)) {
        lonk_plat_log("[survey] arrow: seq=%u blocked by player\n", seq);
        return;
    }

    uintptr_t shooter;
    unsigned count;
    uintptr_t own = arrow_pool(him, &shooter, &count);
    if (!own || count > 6 || shooter == source || own == pool) return;
    /* Use the native allocator's slot so a follow-up leaves earlier arrows in flight. */
    int index = arrow_ready(shooter, own, count, start);
    if (index >= 0) {
        uintptr_t nocked = eu_link_actor(own + index * 0xf8, 0);
        uintptr_t material = nocked ? arrow_material(arrow_component(nocked)) : 0;
        char item[64];
        if (material && (material==UINTPTR_MAX || !actor_name_at(material,item) || !arrow_physical(item) ||
            !arrow_blast_clear(item,start,v,speed,you))) {
            lonk_plat_log("[survey] arrow: rejected nock seq=%u\n", seq);
            return;
        }
        released_slot=slot;
        released_frame=frame;
        index = arrow_request(shooter, count, index, start, v, stats, power);
    }
    uintptr_t arrow = index >= 0 ? eu_link_actor(own + index * 0xf8, 0) : 0;
    char name[64];
    int shown = arrow && arrow != eu_link_actor(slot, 0) && actor_name_at(arrow, name) &&
                !strcmp(name, "NormalArrow") && arrow_show(player, arrow);
    if (shown) shot_frame=frame;
    lonk_plat_log("[survey] arrow: frame=%llu seq=%u slot=%d world=%d wrist=%d speed=%.2f power=%d\n",
            (unsigned long long)frame, seq, index, shown, wrist, speed, power);
}

static int coop_release(const float *start, float *aim);
/* v143 BowParam.BaseAttack per projectile. Resolve the equipped copy at
   release so a swap cannot inherit a previous arrow's fuse or modifiers. */
static int bow_base_attack(const char *name) {
    static const unsigned char power[] = {
        [1]=5,[2]=14,[3]=12,[4]=4,[6]=14,[9]=10,[11]=25,[13]=15,[14]=20,[15]=25,
        [16]=8,[17]=14,[26]=20,[27]=24,[28]=28,[29]=10,[30]=36,[32]=32,[33]=50,
        [35]=26,[36]=38,[38]=4,[40]=14,[72]=30,[101]=30,[104]=5,[105]=11,[106]=24,
        [107]=4,[116]=9,[128]=26,[129]=28,[166]=25
    };
    if (!name || strncmp(name,"Weapon_Bow_",11) || strlen(name)!=14) return 0;
    unsigned index=0;
    for (int i=11;i<14;i++) {
        if (name[i]<'0' || name[i]>'9') return 0;
        index=index*10+name[i]-'0';
    }
    return index<sizeof power ? power[index] : 0;
}

static int rival_aim(float v[3], const float start[3], const float target[3], int allowed) {
    if (!allowed) return 0;
    float d = arrow_distance(start,target);
    if (!(d >= 3 && d <= 37)) return 0;
    for (int k = 0; k < 3; k++) v[k] = (target[k]-start[k])*4.5f/d;
    return 1;
}

/* Own only autonomous draw state. The late arrow pass records the
   successful serial before sound or mirrored fire can change shot_frame. */
static struct {
    unsigned serial, fired;
    int mode;
    float clear, elapsed, retry, reload;
} volley;

static void bow_cancel(void) {
    if (volley.elapsed && volley.fired!=volley.serial) volley.retry=.35f;
    volley.clear=volley.elapsed=0;
    duel_bow=0;
}
static int bow_tick(int lane, float dt) {
    if (volley.elapsed>=1.16f) {
        if (volley.fired!=volley.serial || (volley.elapsed+=dt)>=1.55f) {
            bow_cancel();
            return 0;
        }
        return GAIT_BOW_SHOOT;
    }
    if (!lane || volley.retry || volley.reload>.12f) { bow_cancel(); return 0; }
    if (!volley.elapsed) {
        if ((volley.clear+=dt)<.12f || volley.reload) return 0;
        ++volley.serial;
    }
    volley.elapsed+=dt;
    return volley.elapsed<1.16f ? GAIT_BOW_AIM : GAIT_BOW_SHOOT;
}
static int bow_terrain(const float *start, const float *target) {
    uint64_t keep=ray_layers;
    ray_layers=0xfffcffff00000001ull;
    float h,hit[3],d=hypotf(target[0]-start[0],target[2]-start[2]);
    int clear=d>=4 && d<=35 && valid_xyz(start) && valid_xyz(target) &&
              ray_height(start[0],start[2],start[1]+.6f,start[1]-4,&h) && isfinite(h) &&
              h<start[1] && !ray_cast(start,target,hit,NULL);
    ray_layers=keep;
    return clear;
}

/* Own only the single plain arrow released by this combatant. Restore its
   Bullet layer before returning the slot to the shared companion pool. */
static void rival_arrow(uintptr_t player, uint64_t frame, int release) {
    /* v143 SensorHit name table: Weapon is 0, Bullet is 18. */
    enum { BULLET = 18 };
    static KEEP struct {
        uintptr_t shooter, slot, arrow, sensor;
        unsigned original;
        uint32_t id;
    } flight;
    static int enemy_shot;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(flight); GUEST_CACHE(enemy_shot);
#endif
    int ally = coop_active && lonk_kind != LONK_DUEL;
    if (!flight.slot && !release) return;
    uintptr_t him = 0, shooter = 0, source = 0;
    unsigned n = 0, count = 0;
    for (unsigned i = 0; i < stalker_count; i++)
        if (is_lonk_name(stalkers[i].name)) him = stalkers[i].actor;
    uintptr_t pool = him && him != player ? arrow_pool(him,&shooter,&count) : 0;
    uintptr_t other = player ? arrow_pool(player,&source,&n) : 0;
    if (!pool || count > 6 || pool == other || shooter == source) return;
    static const uint32_t body_sig[] = {0xd10183ff,0xa9017bfd,0xa90267fa,0xa9035ff8,0xa90457f6};
    static const uint32_t layer_sig[] = {0xd10103ff,0xa9017bfd,0xa90257f6,0xa9034ff4,0x910043fd};
    uintptr_t (*body)(uintptr_t,unsigned) = game_fn(0x28d400,body_sig,5);
    void (*layer)(uintptr_t,unsigned,unsigned) = game_fn(0x1bf372c,layer_sig,5);
    if (!body || !layer) return;
    int allowed = !rival_quiet() && (ally || (lonk_kind == LONK_DUEL && melee_friendly())) && stalk_left && lonk_twin &&
                  lonk_pose < 0 && !test_combo && !test_impact && !lonk_fake_enemy;
    if (flight.slot) {
        uintptr_t slot = flight.slot;
        uint32_t id;
        if (shooter == flight.shooter && slot >= pool && slot < pool+count*0xf8 &&
            eu_link_actor(slot,0) == flight.arrow && read_mem(flight.arrow+0x10,&id,4) && id == flight.id &&
            read_ptr(flight.sensor+0x18) == flight.arrow) {
            if (allowed && ally == enemy_shot && arrow_state(slot) == 2) {
                layer(flight.sensor,BULLET,enemy_shot ? 9 : 14);
                return;
            }
            layer(flight.sensor,BULLET,flight.original);
            if (arrow_state(slot) == 2) arrow_return(shooter,slot);
        }
        memset(&flight,0,sizeof flight);
    }
    if (!release || !allowed || !lonk_bow || duel_bow != GAIT_BOW_SHOOT ||
        !twin_bow_ready(pouch_eu(player),him)) return;
    for (unsigned i = 0; i < count; i++) {
        uintptr_t slot = pool+i*0xf8;
        if (arrow_state(slot) != 1) continue;
        uintptr_t arrow = eu_link_actor(slot,0);
        char name[64];
        uint32_t id;
        float start[3], target[3], v[3];
        if (!arrow || !actor_name_at(arrow,name) || strcmp(name,"NormalArrow") ||
            !read_mem(arrow+0x10,&id,4) || arrow_material(arrow_component(arrow)) ||
            !read_mem(arrow+ACTOR_POS,start,12) || !valid_xyz(start) ||
            !read_mem(player+ACTOR_POS,target,12) || !valid_xyz(target) ||
            arrow_distance(start,lonk_anchor) > 2.5f) return;
        float you[3];
        memcpy(you,target,sizeof you);
        if (ally) {
            if (!coop_release(start,target)) return;
        } else {
            target[1] += 1;
            if (!bow_terrain(start,target)) return;
        }
        if (!valid_xyz(target) || !rival_aim(v,start,target,allowed)) return;
        if (ally && !arrow_clear(start,v,you)) return;
        uintptr_t table = read_ptr(arrow+0x228), sh = table ? read_ptr(table+0x428) : 0;
        if (!sh || read_ptr(sh) != survey_main+0x367c398 || read_ptr(sh+0x18) != arrow || !read_ptr(sh+0x68)) return;
        uintptr_t rb = body(sh,BULLET), filter = rb ? read_ptr(rb+0x148) : 0;
        if (!filter) return;
        unsigned original = read_ptr(filter+8)&63;
        if (ally && original != 9) return;
        const float stats[] = {40,-.1f,3,-.2f,1,-9.8f};
        int power=1;
        if (ally) {
            char bow[64];
            eu_link_name(pouch_eu(him),3,bow);
            power=bow_base_attack(bow);
            if (!power) return;
        }
        if (arrow_request(shooter,count,i,start,v,stats,power) != (int)i) return;
        volley.fired=volley.serial;
        volley.reload=ally ? 2.59f : 4.39f;
        shot_frame=frame;
        flight.shooter = shooter; flight.slot = slot; flight.arrow = arrow;
        flight.sensor = sh; flight.original = original; flight.id = id;
        enemy_shot = ally;
        layer(sh,BULLET,ally ? 9 : 14);
        lonk_plat_log("[survey] %s: arrow frame=%llu layer=%u power=%d\n",ally ? "coop" : "duel",(unsigned long long)frame,ally ? 9u : 14u,power);
        return;
    }
}

static void arrow_update(uintptr_t player, uint64_t frame) {
    bool drawing = lonk_gait == GAIT_BOW_AIM || lonk_gait == GAIT_BOW_AIR_AIM;
    /* Consume the release before cancelling any unused nock. */
    static int aimed;
    static unsigned serial;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(aimed);
    GUEST_CACHE(serial);
#endif
    if (rival_quiet()) {
        aimed = 0;
        rival_arrow(player,frame,0);
        arrow_nock(player,frame,0);
        return;
    }
    int duel = lonk_kind == LONK_DUEL ? 1 : coop_active ? 2 : 0;
    int release = aimed && aimed == duel && serial==volley.serial && volley.mode==duel &&
                  duel_bow==GAIT_BOW_SHOOT && lonk_gait==GAIT_BOW_SHOOT;
    if (release) lonk_say("[survey] %s: release frame=%llu\n",duel == 2 ? "coop" : "duel",(unsigned long long)frame);
    rival_arrow(player,frame,release);
    aimed = drawing && duel_bow == GAIT_BOW_AIM && (duel == 2 || melee_friendly()) ? duel : 0;
    serial=volley.serial;
    if (!duel) {
        arrow_step(player,frame,drawing);
        drawing=drawing && mirror_armed;
    }
    else drawing = aimed != 0;
    arrow_nock(player, frame, lonk_twin && drawing);
}

/* PouchPlayer lacks Player_Tgt. Order contacts along the segment,
   then retire only a confirmed in-flight projectile via its shooter. */
static float duel_entry(const float from[3], const float to[3], const float center[3], float radius) {
    float v2 = 0, dot = 0, gap = -radius*radius;
    for (int k = 0; k < 3; k++) {
        float v = to[k]-from[k], d = from[k]-center[k];
        v2 += v*v; dot += v*d; gap += d*d;
    }
    if (gap <= 0) return 0;
    float disc = dot*dot-v2*gap;
    if (dot >= 0 || disc < 0 || v2 < 1e-8f) return 2;
    return (-dot-sqrtf(disc))/v2;
}

static int duel_contact(const float from[3], const float to[3], const float a[3], const float *shield, float width) {
    float body = 2;
    for (int k = 0; k < 4; k++) {
        float center[] = {a[0], a[1]+.32f+.38f*k, a[2]};
        body = fminf(body, duel_entry(from,to,center,width+(k == 3 ? .23f : .32f)));
    }
    float block = shield ? duel_entry(from,to,shield,.48f+width) : 2;
    return block <= 1 && block <= body ? 1 : body <= 1 ? 2 : 0;
}

struct blade_sample { float hand[3], tip[3]; int valid; };
static int duel_blade_sweep(uintptr_t weapon, const float target[3], const float *shield, float reach,
                            struct blade_sample *last, int consecutive, const float *before, int *crossed) {
    float h[3], rot[9], tip[3];
    consecutive=consecutive && last->valid;
    last->valid=0;
    if (!weapon || !read_mem(weapon+ACTOR_POS,h,sizeof h) || !valid_xyz(h) ||
        !read_mem(weapon+ACTOR_ROT,rot,sizeof rot)) return 0;
    float axis=rot[2]*rot[2]+rot[5]*rot[5]+rot[8]*rot[8];
    if (!(axis>.5f && axis<1.5f)) return 0;
    for (int k = 0; k < 3; k++) tip[k] = h[k]+reach*rot[3*k+2];
    if (!valid_xyz(tip)) return 0;
    /* Sweep fast arcs between consecutive samples of the same blade.
       Reject a gear change or a jump in the hand position. */
    int hit = 0;
    if (before) *crossed=duel_contact(h,tip,before,NULL,.09f)!=0;
    if (consecutive && arrow_distance(last->hand,h) < 1.2f) {
        float *prev = last->tip, *hand = last->hand;
        int steps = (int)fminf(12, ceilf(arrow_distance(prev,tip)/.16f));
        for (int i = 1; !hit && i < steps; i++) {
            float x[3], y[3], t = (float)i/steps;
            for (int k = 0; k < 3; k++) {
                x[k] = hand[k]+(h[k]-hand[k])*t;
                y[k] = prev[k]+(tip[k]-prev[k])*t;
            }
            hit = duel_contact(x,y,target,shield,.09f);
            if (before && duel_contact(x,y,before,NULL,.09f)) *crossed=1;
        }
    }
    memcpy(last->hand,h,sizeof h);
    memcpy(last->tip,tip,sizeof tip);
    last->valid=1;
    return hit ? hit : duel_contact(h,tip,target,shield,.09f);
}

static int duel_blade(uintptr_t owner, const float target[3], const float *shield, float reach,
                      uint64_t frame, int returning, const float *before, int *crossed) {
    static struct { uintptr_t weapon; uint64_t frame; struct blade_sample sample; } last[2];
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(last);
#endif
    uintptr_t eu = pouch_eu(owner), weapon = eu ? eu_link_actor(eu,0) : 0;
    int same = last[returning].weapon == weapon && last[returning].frame+1 == frame;
    last[returning].weapon = weapon;
    last[returning].frame = frame;
    return duel_blade_sweep(weapon,target,shield,reach,&last[returning].sample,same,before,crossed);
}

static int duel_incoming(uintptr_t player, uint64_t frame, const char *cmd, const float a[3],
                         const float *shield, int *arrow, int reset) {
    static struct { uintptr_t actor; uint32_t id; uint64_t frame; float pos[3]; int spent; } flight[64];
    static char swing[32];
    static int spent;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(flight);
    GUEST_CACHE(swing);
    GUEST_CACHE(spent);
#endif
    if (reset) { memset(flight, 0, sizeof flight); swing[0] = 0; spent = 0; }
    size_t len = strcspn(cmd, "|");
    if (len != strlen(swing) || strncmp(cmd,swing,len)) {
        int dropping = !strcmp(swing,"CutJumpEd");
        snprintf(swing,sizeof swing,"%.*s",(int)len,cmd);
        if (!dropping || strcmp(swing,"CutJumpLand")) spent = 0;
    }
    *arrow = 0;
    int combo = !strcmp(swing,"CutS1") || !strcmp(swing,"CutS2") ||
                !strcmp(swing,"CutS3") || !strcmp(swing,"CutSF");
    if (!spent && (combo || !strcmp(swing,"CutDash") || !strcmp(swing,"CutJumpEd") ||
        !strcmp(swing,"CutJumpLand") || !strcmp(swing,"ChargeAttack") || !strcmp(swing,"ChargeLSwordSpin"))) {
        float reach = !strcmp(lonk_arm_kind,"Lsword") ? 1.55f : !strcmp(lonk_arm_kind,"Spear") ? 2 : 1.05f;
        int hit = duel_blade(player,a,shield,reach,frame,0,NULL,NULL);
        if (hit) { spent = 1; return hit; }
    }
    static uintptr_t previous;
    static uint32_t sequence;
    static uint64_t sampled;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(previous);
    GUEST_CACHE(sequence);
    GUEST_CACHE(sampled);
#endif
    uintptr_t shooter;
    unsigned count;
    uintptr_t pool = arrow_pool(player,&shooter,&count);
    uint32_t current = 0;
    if (!pool || !read_mem(shooter+0x6c,&current,4)) return 0;
    int released = !reset && previous == shooter && sampled+1 == frame && current && current != sequence;
    previous = shooter; sequence = current; sampled = frame;
    int result = 0;
    for (unsigned i = 0; i < count; i++) {
        uintptr_t slot = pool+i*0xf8, actor = eu_link_actor(slot,0);
        uint32_t id;
        float pos[3];
        if (!actor || !read_mem(slot+0xd4,&id,4) || !id ||
            !read_mem(actor+ACTOR_POS,pos,sizeof pos) || !valid_xyz(pos)) continue;
        int same = flight[i].actor == actor && flight[i].id == id;
        /* A close shot can cross his shield on its first frame. */
        float origin[3];
        const float *start = same && flight[i].frame+1 == frame ? flight[i].pos : NULL;
        if (released && id == current && read_mem(slot+0xa0,origin,12) && valid_xyz(origin))
            start = origin;
        float travel = start ? arrow_distance(pos,start) : 0;
        if (!same) flight[i].spent = 0;
        int hit = !flight[i].spent && travel > .05f && travel < 12 &&
                  arrow_state(slot) == 2 ? duel_contact(start,pos,a,shield,.03f) : 0;
        flight[i].actor = actor; flight[i].id = id; flight[i].frame = frame;
        memcpy(flight[i].pos,pos,sizeof pos);
        if (hit) {
            /* Reject a stale link, nock, pickup or pending transition.
               Do not detach the fuse or run the inventory cancellation path. */
            char name[64];
            uint32_t check;
            unsigned char state[3];
            if (eu_link_actor(slot,0) != actor || !actor_name_at(actor,name) || strcmp(name,"NormalArrow") ||
                !read_mem(slot+0xd4,&check,4) || check != id ||
                !read_mem(slot+0xde,state,3) || state[0] != 2 || state[2]) continue;
            int fused = arrow_material(arrow_component(actor)) != 0;
            int retired = arrow_return(shooter,slot);
            lonk_plat_log("[survey] duel: shot=%u fused=%d retired=%d frame=%llu\n",
                    id, fused, retired, (unsigned long long)frame);
            flight[i].spent = 1;
            *arrow = 1;
            if (!result || hit == 2) result = hit;
        }
    }
    return result;
}

static void twin_watch(uintptr_t player, int resumed) {
    static const uint32_t w_equip[] = {0xd10383ff, 0xa9087bfd, 0xa9096ffc, 0xa90a67fa, 0xa90b5ff8, 0xa90c57f6};
    void (*equip)(uintptr_t, uint32_t, const char **, int32_t, bool, bool) =
        (void (*)(uintptr_t, uint32_t, const char **, int32_t, bool, bool))game_fn(0x1b6cd78, w_equip, 6);
    static const unsigned links[6] = {0, 3, 4, 8, 9, 10}, slots[6] = {0, 7, 8, 9, 10, 11};
    static unsigned fast, slow;
    static int changed;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(fast); GUEST_CACHE(slow);
    GUEST_CACHE(changed);
#endif
    if (lonk_paused) return;
    slow+=lonk_ticks;
    fast+=lonk_ticks;
    if (fast<3 && slow<60 && !lonk_recopy && !resumed) return;
    fast%=3;
    uintptr_t pe=pouch_eu(player), eu=0;
    for (unsigned i=0;i<stalker_count;i++) {
        if (!is_lonk_name(stalkers[i].name)) continue;
        if (eu || !stalker_live(i)) return;
        eu=pouch_eu(stalkers[i].actor);
    }
    if (!equip || !pe || !eu || eu==pe) return;
    int detailed=1;
    for (unsigned k=0;k<6;k++) {
        if (k>=3 && lonk_outfit) continue;
        TwinItem now;
        if (!twin_item(k,&now)) {
            now=(TwinItem){0};
            eu_link_name(pe,links[k],now.name);
            if (k==0 || k==2) detailed=0;
            if (!now.name[0]) continue;
        }
        if ((k==0 || k==2) && !now.detail) detailed=0;
        uint32_t state;
        if (!read_mem(eu+0x43a8+8*slots[k],&state,4) ||
            !twin_confirm(&twin_items[k],now,state==1)) continue;
        if (k<3) changed=1;
        if (!now.name[0]) continue;
        twin_equip(equip,eu,pe,slots[k]);
        if (!dress_watch) dress_watch=300;
        lonk_plat_log("[survey] twins: copied slot %u %s dye=%x part=%s\n",slots[k],now.name,now.dye,now.part);
    }
    /* Keep expensive tree checks and combat repair on their slow clock. */
    if (slow<60 && !lonk_recopy) return;
    slow%=60;
    /* A native hit can consume the twin's copy without changing the
       player's equipment name. Repair just that slot, with a grace
       period for asynchronous equipment swaps and a bounded retry rate. */
    static int missing_weapon;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(missing_weapon);
#endif
    /* The last hit can break the copy after the target has disappeared. */
    if (changed || !eu_link_actor(pe,0) || eu_link_actor(eu,0)) missing_weapon=0;
    else if (++missing_weapon>=2) {
        twin_equip(equip,eu,pe,0);
        if (!dress_watch) dress_watch=300;
        missing_weapon=-2;
        lonk_say("[survey] twins: replacing lost weapon copy\n");
    }
    if (detailed && !lonk_recopy) { changed=0; return; }
    /* fusing keeps the weapon's name, so what's fused on yours is watched too (all three re-copied: the equip copies the fuse) */
    /* (names sorted and once each; "Weapon_" ones left out: mid-swap your new weapon showed up as a part for a second, and he
       re-copied everything over and over; and a change counts once it's held for two checks) */
    static char seen_names[256], was_names[256];
    static int fused_watching, names_held;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(seen_names); GUEST_CACHE(was_names);
    GUEST_CACHE(fused_watching); GUEST_CACHE(names_held);
#endif
    char fused[256] = "", names[4][64];
    uintptr_t parts[4];
    unsigned np = fuse_parts(pe, parts, 3), nn = 0;
    for (unsigned i = 0; i < np; i++) {
        char name[64];
        if (!actor_name_at(parts[i], name) || !strncmp(name, "Weapon_", 7)) continue;
        unsigned at = 0, dup = 0;
        for (unsigned j = 0; j < nn; j++) { dup |= !strcmp(names[j], name); at += strcmp(names[j], name) < 0; }
        if (dup) continue;
        for (unsigned j = nn; j > at; j--) memcpy(names[j], names[j - 1], sizeof names[0]);
        snprintf(names[at], sizeof names[0], "%s", name); nn++;
    }
    for (unsigned i = 0; i < nn; i++) { size_t l = strlen(fused); snprintf(fused + l, sizeof fused - l, "%s%s", l ? "," : "", names[i]); }
    /* fusing in the field makes the part long after the weapon (not numbered next to it): your Link's own "fused" flags,
       which are about what's in your hands: only read with it out (put away, it read 0 and he re-copied everything) */
    static const uint32_t w_drawn[] = {0xd101c3ff, 0xa9017bfd, 0xf90013fb, 0xa90367fa, 0xa9045ff8, 0xa90557f6};
    bool (*drawn)(uintptr_t, uint32_t) = (bool (*)(uintptr_t, uint32_t))game_fn(0x3e322c, w_drawn, 6);
    static int flag_w = -9, flag_s = -9, seen_w = -9, seen_s = -9, was_w = -9, was_s = -9;   /* (-9: not seen out yet) */
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE_VAL(int, flag_w, -9); GUEST_CACHE_VAL(int, flag_s, -9);
    GUEST_CACHE_VAL(int, seen_w, -9); GUEST_CACHE_VAL(int, seen_s, -9);
    GUEST_CACHE_VAL(int, was_w, -9); GUEST_CACHE_VAL(int, was_s, -9);
#endif
    if (drawn && drawn(pe, 0)) { int v = bb_bool(player, "IsAttachedWeapon"); if (v == 0 || v == 1) flag_w = v; }
    if (drawn && drawn(pe, 4)) { int v = bb_bool(player, "IsAttachedShield"); if (v == 0 || v == 1) flag_s = v; }
    /* A change counts once it has held: the part names for three checks (around a draw or the menu the list misses a part
       for a second, and he re-copied his fused shield over the old one: a second horn floated on him, tested), a flag for
       two; a flag's first look is where it starts, not a change (that was a re-copy too); nothing while the game's paused */
    if (lonk_paused) return;
    names_held = !strcmp(fused, was_names) ? names_held + 1 : 0;
    int flags_held = flag_w == was_w && flag_s == was_s;
    snprintf(was_names, sizeof was_names, "%s", fused); was_w = flag_w; was_s = flag_s;
    static unsigned settle;   /* (you just put something on and he copied it, fuse and all: let it settle) */
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(settle);
#endif
    if (changed) settle = 3;
    changed=0;
    if (seen_w == -9) seen_w = flag_w;
    if (seen_s == -9) seen_s = flag_s;
    if ((!fused_watching || settle) && !lonk_recopy) {
        snprintf(seen_names, sizeof seen_names, "%s", fused); seen_w = flag_w; seen_s = flag_s;
        if (settle) settle--;
        fused_watching = 1;
        return;
    }
    /* (the names: one of yours he doesn't have; his having more is fine: your list misses a part now and then, and a part
       fused in the field isn't numbered next to your weapon, so it's on his list after a copy and never on yours) */
    int missing = 0;
    int check_names = nn && names_held >= 2 && strcmp(fused, seen_names);
    for (unsigned i = 0; check_names && i < stalker_count; i++) {
        if (!is_lonk_name(stalkers[i].name)) continue;
        uintptr_t his[4];
        unsigned nh = fuse_parts(pouch_eu(stalkers[i].actor), his, 3);
        for (unsigned j = 0; j < nn; j++) {
            int has = 0;
            char name[64];
            for (unsigned h = 0; h < nh; h++) has |= actor_name_at(his[h], name) && !strcmp(name, names[j]);
            missing |= !has;
        }
    }
    int names_moved = missing, flags_moved = flags_held && (flag_w != seen_w || flag_s != seen_s);
    if (names_moved || flags_moved || lonk_recopy) {
        lonk_recopy = 0;
        for (unsigned i = 0; i < stalker_count; i++) {
            if (!is_lonk_name(stalkers[i].name)) continue;
            uintptr_t eu = pouch_eu(stalkers[i].actor);
            if (eu && eu!=pe) {
                for (unsigned w=0;w<3;w++) twin_equip(equip,eu,pe,(unsigned[]){0,7,8}[w]);
                if (!dress_watch) dress_watch=300;
            }
        }
        lonk_plat_log("[survey] twins: you fused something (%s w%d s%d), so does he\n", fused[0] ? fused : "nothing", flag_w, flag_s);
        snprintf(seen_names, sizeof seen_names, "%s", fused); seen_w = flag_w; seen_s = flag_s;
    }
}
#endif
/* One frame of Lonk: the behaviour moves the anchor (yaw only; local Z = facing, as spawn_request reads it), then every live
   body piece is put there. A piece whose name no longer reads back is dropped. */
#if defined(TOTK_GAME_V143)
/* idle, walk, run or dash from his speed (no walk, at first: keeping your walking pace, his run looked like running
   while holding back, I said). The bands overlap by 0.3 m/s each side. Between moving gaits a new one holds for 12 frames (your sprint dips, and he'd flicker); to start
   or stop, 2: that used to be 12 too, on a speed smoothed over 20 more, so he ran on the spot for half a second after
   every stop (and slid off in his idle pose at every start). Braking to a stop (stopping), he goes to the idle right away,
   the way Link's brake starts as soon as you let go: its 10-frame fade then ends about when he does. Called every frame,
   emotes or not, so a gait from before an emote doesn't come back after it (it did: 12 frames of running on the spot). */
static int lonk_move_gait(float v, int stopping, int quick) {   /* quick: v only jumps between gaits (beside you), no hold */
    static const float edge[3] = {0.4f, 4.0f, 7.3f};   /* idle | walk | run | dash (Link's walk fades into his run from 2.9 to 5.6 m/s) */
    static int g = GAIT_IDLE;
    static unsigned held;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE_VAL(int, g, GAIT_IDLE);
    GUEST_CACHE(held);
#endif
    int want = g;
    while (want < GAIT_DASH && v > edge[want] + 0.3f) want++;
    while (want > GAIT_IDLE && v < edge[want - 1] - 0.3f) want--;
    if (stopping) want = GAIT_IDLE;
    held = want == g ? 0 : held + 1;
    if (held >= (want == GAIT_IDLE || g == GAIT_IDLE || quick ? 2u : 12u)) { g = want; held = 0; }
    return g;
}
#endif
static unsigned lonk_stat_detour, lonk_stat_boxed, lonk_stat_stuck, lonk_stat_lost, lonk_blocked;
static unsigned lonk_no_gain;   /* frames he's been following you without getting any closer */
static int ray_blocked(const float at[3], float dx, float dz, float reach);
static float lonk_jump_to[2];   /* where a ledge jump lands: a metre past the wall, straight over it */
static int lonk_jump_aimed;
static unsigned lonk_jump_tries;
/* right at the foot of the ledge: the wall is within 1.2 m of him, your way (a jump from further back lands short).
   Picks the landing spot: straight across the wall (its normal), a metre past its face, wherever you're standing (aimed
   at you, he landed short of you or got pushed back off by keeping his distance from you). */
/* the way up to you is stairs or a slope he can walk: a floor every quarter metre, never more than a step above the last,
   and climbing as he goes (a ray started inside a ledge finds the floor at its foot: that doesn't climb). Behind you on
   stairs he's 0.6 m lower and jumped up to you, again and again (tested) */
static int lonk_walk_up(const float a[3], const float p[3]) {
    float dx = p[0] - a[0], dz = p[2] - a[2], d = hypotf(dx, dz);
    if (d < 0.3f || !isfinite(a[1])) return 0;
    dx /= d; dz /= d;
    float reach = fminf(d, 2.5f), y = a[1], h;
    for (float s = 0.25f; s <= reach + 0.01f; s += 0.25f) {
        if (!ray_height(a[0] + dx * s, a[2] + dz * s, y + 0.5f, y - 0.5f, &h) || h - y > 0.45f) return 0;
        y = h;
    }
    return y - a[1] > (p[1] - a[1]) * reach / d - 0.3f;
}
static int lonk_at_edge(const float a[3], const float p[3]) {
    float dx = p[0] - a[0], dz = p[2] - a[2], d = hypotf(dx, dz);
    if (d < 0.1f || !ray_blocked(a, dx / d, dz / d, 1.2f)) return 0;
    float st[3] = {a[0], a[1] + 0.6f, a[2]}, en[3] = {a[0] + dx / d * 1.5f, a[1] + 0.6f, a[2] + dz / d * 1.5f}, hit[3], n[3];
    float jx = dx / d, jz = dz / d, hx = a[0] + jx * 0.5f, hz = a[2] + jz * 0.5f;
    if (ray_cast(st, en, hit, n)) {
        float nl = hypotf(n[0], n[2]);
        if (nl > 0.3f) { jx = -n[0] / nl; jz = -n[2] / nl; }
        hx = hit[0]; hz = hit[2];
    }
    lonk_jump_to[0] = hx + jx * 1.0f; lonk_jump_to[1] = hz + jz * 1.0f;
    return 1;
}
static float lonk_jump;   /* a jump waiting for its clip to start (its upward speed, m/s); then his feet leave the ground */
/* in the air (my rule): he keeps the way and speed he took off with and forgets about you till he lands (lonk_air, above) */
static KEEP unsigned lonk_falling;   /* frames he's been coming down (a jump past its top, or off a ledge) */
static char lonk_src_now[12];   /* (where his floor came from, this frame: for the recorder) */
static unsigned lonk_buried;   /* (the last frame's buried count, of 6: see rec_take) */
static unsigned lonk_parts_inside;   /* (his body parts inside something on the last frame the alarms checked: see "inside something") */
static float lonk_last_solid[3] = {NAN, NAN, NAN};   /* (where he last stood on a walkable floor: back there if he walks into the ground) */
static KEEP float lonk_air_vel[2];   /* m/s, sideways */
static float lonk_buddy_side = 1;   /* which side of you he walks on in buddy mode (1 right, -1 left) */
static unsigned lonk_buddy_round;   /* swapped for a wall: going round you to the other side, don't swap him back */
static float lonk_enemy[3], lonk_flee_from[3];   /* the enemy he last saw; what the next flee runs from (else you) */
static unsigned lonk_enemy_left, lonk_fight_cooldown;
static int lonk_flee_from_set;
#if defined(TOTK_GAME_V143)
/* Only complete roots own a fight. In particular, the duel camera sender
   is never an enemy, even if a recycled handle still looks alive. */
enum coop_kind { C_NONE, C_NORMAL, C_LYNEL, C_HINOX, C_TALUS, C_FLUX, C_DRAKE, C_FROX,
                 C_PHANTOM, C_KING, C_BOSS, C_FLY };
struct coop_profile { float body, limit, ring, close, aim; };
static const struct coop_profile spacing[] = {
    [C_NORMAL]  = {0,1.18f,3.65f,1.68f,1},
    [C_LYNEL]   = {.6f,2.2f,4.6f,2.9f,1.6f},
    [C_HINOX]   = {3.2f,4.2f,13,0,6},
    [C_TALUS]   = {3,5,13,0,5},
    [C_FLUX]    = {4.8f,6,15,0,6},
    [C_DRAKE]   = {5,7,18,0,5},
    [C_FROX]    = {5,7,16,0,5},
    [C_PHANTOM] = {.75f,1.5f,3.6f,1.95f,1.5f},
    [C_KING]    = {.75f,1.7f,4,2.15f,1.5f},
    [C_BOSS]    = {1.3f,2.1f,4.2f,2.75f,2},
    [C_FLY]     = {0,1.18f,8,0,.3f}
};
static enum coop_kind coop_class(const char *name) {
    if (!name || strncmp(name,"Enemy_",6) || !name[6] || strlen(name)>=63 ||
        !strcmp(name,"Enemy_Drake_Attention") || !strcmp(name,"Enemy_Giant_Attention")) return C_NONE;
    for (const char *s=name+6; *s; ++s)
        if (!isalnum((unsigned char)*s) && *s!='_') return C_NONE;
    static const struct { const char *family, *suffixes; enum coop_kind kind; } roots[] = {
        {"Toby","|_Junior|_Junior_Sky|_Junior_Terminal",C_FLY},
        {"Keese","|_AllDay|_Electric|_Electric_AllDay|_Fire|_Fire_AllDay|_Ice|_Ice_AllDay|_Ice_Army",C_FLY},
        {"Wizzrobe","_Fire|_Fire_Senior|_Ice|_Ice_Senior|_Electric|_Electric_Senior",C_FLY},
        {"Lynel","_Junior|_Middle|_Senior|_Dark|_Boss|_Boss_Middle|_Boss_Senior|_Boss_Dark",C_LYNEL},
        {"Giant","_Junior|_Junior_KeyCrystal|_Middle|_Senior|_Bone|_Bone_AllDay",C_HINOX},
        {"Golem","_Junior|_Junior_KeyCrystal|_Middle|_Senior|_Fire|_Fire_KeyCrystal|_Ice|_Ice_KeyCrystal|_Fort_A|_Fort_A_Wander",C_TALUS},
        {"Golem","_Little|_Little_Fire|_Little_Ice",C_NORMAL},
        {"Zonau_BlockMaster","_Junior|_Junior_Beginning|_Middle|_Senior",C_FLUX},
        {"Zonau_Golem","_Junior|_Junior_ForFirstSmallDungeon|_Middle|_Senior|_Dark",C_NORMAL},
        {"Drake","|_Electric|_Fire|_Ice|_Mix",C_DRAKE},
        {"Mogurudo","_Junior|_Middle|_Senior",C_FROX},
        {"Mogurudo","_Baby_Junior",C_NORMAL},
        {"PhantomGanon","",C_PHANTOM}, {"Ganondorf","|_Miasma",C_KING},
        {"Bokoblin_Boss","_Junior|_Middle|_Senior|_Senior_NoOrder|_Dark",C_BOSS}
    };
    int scoped=0;
    for (unsigned i=0;i<sizeof roots/sizeof *roots;i++) {
        size_t n=strlen(roots[i].family);
        if (strncmp(name+6,roots[i].family,n)) continue;
        scoped=1;
        const char *suffix=name+6+n, *s=roots[i].suffixes;
        for (;;) {
            size_t len=strcspn(s,"|");
            if (strlen(suffix)==len && !strncmp(suffix,s,len)) return roots[i].kind;
            if (!s[len]) break;
            s+=len+1;
        }
    }
    return scoped || strstr(name,"Attention") || strstr(name,"Manager") || strstr(name,"EventStarter") ||
           strstr(name,"Projectile") || strstr(name,"Dummy") || strstr(name,"_Head") ||
           strstr(name,"WeakPoint") ? C_NONE : C_NORMAL;
}

static int coop_ranged(enum coop_kind kind, float d, float dy, int ranged) {
    return !spacing[kind].close || d>15 || fabsf(dy)>1.6f || (ranged && fabsf(dy)>=1.2f);
}
static int coop_bow(enum coop_kind kind,float d,float dy,int ranged,float pressure,float blocked) {
    return !spacing[kind].close || fabsf(dy)>1.6f ||
           (pressure>3 && (coop_ranged(kind,d,dy,ranged) || blocked>=.45f));
}
static int coop_peel(int quiet, int hurt, int armed, int closing, float gap, float dy) {
    return !quiet && fabsf(dy)<2.5f && ((hurt && gap<5) || (armed && closing>=2 && gap<4));
}

/* Never cut a chord through a body. If already overlapped, only leave. */
static int coop_clear(const float *a, const float *b, const float *c, float r) {
    float x=a[0]-c[0], z=a[2]-c[2], dx=b[0]-a[0], dz=b[2]-a[2];
    float dot=x*dx+z*dz, d2=dx*dx+dz*dz;
    if (x*x+z*z<r*r) return dot>=0 && d2>0;
    float t=d2>0 ? fminf(1,fmaxf(0,-dot/d2)) : 0;
    return hypotf(x+dx*t,z+dz*t)>=r;
}
static void coop_arc(const float *a, const float *p, const float *c, float limit,
                     float radius, int bow, int side, float *out) {
    float x=a[0]-c[0], z=a[2]-c[2], d=hypotf(x,z);
    if (d<.001f) { x=1; z=0; } else { x/=d; z/=d; }
    float px=p[0]-c[0], pz=p[2]-c[2];
    float angle=atan2f(x*pz-z*px,x*px+z*pz)+side*(bow ? 2.0944f : 2.7053f);
    angle=atan2f(sinf(angle),cosf(angle));
    if (d<limit+.35f || hypotf(px,pz)<.01f) angle=0;
    angle=fmaxf(-.436f,fminf(.436f,angle));
    float r=fmaxf(d-2.5f,fmaxf(limit+.35f,radius)), co=cosf(angle), si=sinf(angle);
    out[0]=c[0]+r*(x*co-z*si); out[1]=a[1]; out[2]=c[2]+r*(x*si+z*co);
}

static uintptr_t melee_enemy;
static uintptr_t camp_hits[16];
static int camp_hit_count;
static float camp_hit_age;
static uint32_t enemy_id;
static int melee_life(uintptr_t actor);
static uintptr_t duel_proxy(void);
static int duel_locked(void);
struct coop_track {
    uintptr_t actor;
    uint32_t id;
    char name[64];
    enum coop_kind kind;
    float pos[3], sample[3], gap, age, intent;
    int closing, focused, seen, engaged, targeting, life;
    float knocked;
};
static struct {
    struct coop_track tracks[8], *selected;
    uintptr_t player, twin;
    uint32_t player_id, draw_id;
    float scan, quiet, hurt, celebration, hold, side_left, peel_left;
    uint32_t peel_id, challenger_id;
    uintptr_t challenger;
    int hunt;
    float blocked;
    unsigned serial;
    int armed, busy, side, ranged, clear_scans, boss, overflow;
} team;

static int coop_id(uintptr_t who, uint32_t id) {
    uint32_t now;
    return who && id && id!=UINT32_MAX && read_mem(who+0x10,&now,4) && now==id;
}

/* Slot zero is an ActorLink at Target+28+8. GameBalance compares an
   additional ID at +ac. Observe only until verified against live camps. */
static int coop_targeting(uintptr_t who, uint32_t id, uintptr_t player, uint32_t pid) {
    if (!coop_id(who,id) || !coop_id(player,pid)) return -1;
    uintptr_t table=read_ptr(who+0x228), target=table ? read_ptr(table+0x4b0) : 0;
    unsigned char kind;
    uint32_t link, check;
    if (!target || read_ptr(target+0x18)!=who || !read_mem(target+0x10a,&kind,1) || kind!=2 ||
        !read_mem(target+0x40,&link,4) || !link || link==UINT32_MAX ||
        !read_mem(target+0xac,&check,4) || check!=link) return -1;
    uintptr_t handle=read_ptr(target+0x38), actor=handle ? read_ptr(handle+0x40) : 0;
    if (!coop_id(actor,link) || !read_mem(handle+0x48,&check,4) || check!=link ||
        read_ptr(handle+0x40)!=actor || read_ptr(target+0x38)!=handle ||
        !read_mem(target+0x40,&check,4) || check!=link || !read_mem(target+0x10a,&kind,1) || kind!=2 ||
        read_ptr(table+0x4b0)!=target || read_ptr(who+0x228)!=table ||
        !coop_id(who,id) || !coop_id(player,pid)) return -1;
    return actor==player && link==pid;
}
static int coop_read(const struct coop_track *t, float pos[3]) {
    char name[64];
    if (!t || !t->actor || t->actor==duel_proxy() || !coop_id(t->actor,t->id) || !actor_name_at(t->actor,name) ||
        !coop_class(name) || strcmp(t->name,name) ||
        !read_mem(t->actor+ACTOR_POS,pos,12) || !valid_xyz(pos)) return -1;
    int life=melee_life(t->actor);
    return coop_id(t->actor,t->id) ? life : -1;
}
static void coop_select(struct coop_track *t) {
    if (team.selected!=t || enemy_id!=(t ? t->id : 0)) {
        team.side=team.ranged=team.draw_id=0;
        team.challenger=team.challenger_id=0;
        team.blocked=0;
        team.hold=.8f;
    }
    team.selected=t;
    melee_enemy=t ? t->actor : 0;
    enemy_id=t ? t->id : 0;
}
static void coop_drop(struct coop_track *t, int life) {
    if (life<0 && t->engaged) team.celebration=0;
    if (!life && t->engaged && t->kind!=C_KING) {
        team.celebration=4;
        team.boss |= t->kind!=C_NORMAL && t->kind!=C_FLY;
        team.clear_scans=0;
    }
    if (team.peel_id==t->id) { team.peel_id=0; team.peel_left=0; }
    if (team.selected==t) coop_select(NULL);
    memset(t,0,sizeof *t);
}

/* A first hit on a part, another combatant or a wall is not a lane. */
static int coop_lane(const float *start, const float *pos, struct coop_track *t, float *hit) {
    float end[]={pos[0],pos[1]+spacing[t->kind].aim,pos[2]};
    uint64_t keep=ray_layers;
    ray_layers=0xfffcffff00000003ull;
    int ok=ray_cast(start,end,hit,NULL) && ray_hit_actor()==t->actor && valid_xyz(hit);
    ray_layers=keep;
    return ok;
}
static int coop_release(const float *start, float *aim) {
    float pos[3];
    struct coop_track *t=team.selected;
    if (!t || team.quiet || !team.draw_id || t->id!=team.draw_id || t->age>.35f || coop_read(t,pos)<=0) return 0;
    float d=hypotf(start[0]-pos[0],start[2]-pos[2]);
    return d>=4 && d<=35 && coop_lane(start,pos,t,aim) && coop_id(t->actor,t->id);
}

static void coop_observe(uintptr_t who, const float *a, const float *p, int focus) {
    char name[64];
    uint32_t id;
    if (!who || who==duel_proxy() || !actor_name_at(who,name)) return;
    enum coop_kind kind=coop_class(name);
    if (!kind || !read_mem(who+0x10,&id,4) || !id || id==UINT32_MAX) return;
    struct coop_track *t=NULL;
    for (unsigned i=0;i<8;i++) {
        struct coop_track *q=&team.tracks[i];
        if (!q->actor && !t) t=q;
        if (q->actor==who && q->id==id && !strcmp(q->name,name)) { t=q; break; }
    }
    if (!t) { team.overflow=1; return; }
    if (t->seen) { t->focused|=focus; return; }
    float pos[3];
    if (!read_mem(who+ACTOR_POS,pos,12) || !valid_xyz(pos) ||
        fabsf(pos[1]-a[1])>(kind==C_NORMAL ? 6 : 24)) return;
    int life=melee_life(who);
    if (life<=0 || !coop_id(who,id)) return;
    /* A hit alone needn't end a combo. If the victim also moved out of
       reach, give a closer opponent a chance to win the next two scans. */
    if (t==team.selected && t->engaged && t->age<=.4f && life<t->life && kind==C_NORMAL &&
        hypotf(pos[0]-a[0],pos[2]-a[2])>2.65f &&
        hypotf(pos[0]-t->sample[0],pos[2]-t->sample[2])>.75f) t->knocked=.85f;
    t->life=life;
    float gap=hypotf(pos[0]-p[0],pos[2]-p[2])-spacing[kind].body;
    float was=hypotf(t->sample[0]-p[0],t->sample[2]-p[2])-spacing[kind].body;
    t->closing=t->actor && t->age<=.4f && t->gap-gap>.5f*t->age && was-gap>.5f*t->age ? t->closing+1 : 0;
    t->actor=who; t->id=id; t->kind=kind; t->gap=gap; t->age=0; t->seen=1; t->focused=focus;
    memcpy(t->pos,pos,sizeof pos);
    memcpy(t->sample,pos,sizeof pos);
    strcpy(t->name,name);
    int targeting=coop_targeting(who,id,team.player,team.player_id);
    if (targeting==1 && t->targeting!=1) lonk_say("[survey] coop: slot0 %s id=%u\n",name,id);
    t->targeting=targeting;
}
/* Only voluntary changes need two consecutive wins. An urgent threat
   can interrupt a draw but never redirect a committed blade. */
static struct coop_track *coop_confirm(struct coop_track *winner, int urgent) {
    struct coop_track *held=team.selected;
    int change=held && held->seen && winner && winner!=held && !team.quiet;
    if (change && !urgent && (team.challenger!=winner->actor || team.challenger_id!=winner->id)) {
        team.challenger=winner->actor;
        team.challenger_id=winner->id;
        return held;
    }
    team.challenger=team.challenger_id=0;
    return winner;
}
/* Keep a pinned rescue ahead of opportunistic finishes. Within a
   threat tier, a wounded enemy can beat a slightly shorter approach. */
static float coop_score(const struct coop_track *t,float d,int pinned,int peel,int crowd) {
    float priority=pinned ? 110 : peel ? 100 : crowd ? 75 : t->focused ? 50 : t->intent ? 25 : 0;
    float finish=t->life>0 && t->life<=20 ? 6.f-.2f*t->life : 0;
    return .55f*d+.45f*t->gap-priority-finish;
}
static int lonk_look_enemy(const float a[3], const float p[3], float fx, float fz, int focus, uint64_t serial, float out[3], char name[64]) {
    uint64_t keep=ray_layers;
    team.overflow=0;
    int checks=0;
    for (unsigned i=0;i<8;i++) {
        struct coop_track *t=&team.tracks[i];
        if (!t->actor) continue;
        float pos[3], hit[3];
        int life=coop_read(t,pos);
        if (life<=0 || t->age>3) { coop_drop(t,life); continue; }
        t->seen=t->focused=0;
        if (t==team.selected || t->actor==team.challenger ||
            ((team.hunt || t->engaged || t->gap<9) && checks++<3)) {
            float start[]={a[0],a[1]+1.2f,a[2]};
            if (coop_lane(start,pos,t,hit)) coop_observe(t->actor,a,p,0);
        }
    }
    /* World-life scans run on their own clock. Replace the borrowed rays
       only when a fresh sweep starts, including sweeps that find nothing. */
    camp_hit_count=0;
    camp_hit_age=0;
    ray_layers=0xfffcffff00000003ull;
    float radius=team.hunt ? 32 : 18, near=team.hunt ? 14 : 8;
    int rays=team.hunt ? 24 : 16;
    for (int k=focus ? -7 : 0;k<rays+4;k++) {
        float r=(k+(serial%4)*.25f)*6.2832f/rays, dx=cosf(r), dz=sinf(r), hit[3];
        float st[]={a[0]+dx*.5f,a[1]+1,a[2]+dz*.5f}, en[]={a[0]+dx*radius,a[1]+1,a[2]+dz*radius};
        if (k<0) {
            float slope=k==-7 ? .85f : k==-6 ? .55f : (k+3)*.16f;
            st[0]=p[0]+fx*.45f; st[1]=p[1]+.9f; st[2]=p[2]+fz*.45f;
            en[0]=p[0]+fx*34; en[1]=st[1]+34*slope; en[2]=p[2]+fz*34;
        } else if (k>=rays) {
            r=((k-rays)*4+serial%4)*6.2832f/16;
            dx=cosf(r); dz=sinf(r);
            st[0]=p[0]+dx*.45f; st[1]=p[1]+1; st[2]=p[2]+dz*.45f;
            en[0]=p[0]+dx*near; en[1]=st[1]; en[2]=p[2]+dz*near;
        }
        if (!ray_cast(st,en,hit,NULL)) continue;
        uintptr_t who=ray_hit_actor();
        if (who && who!=duel_proxy() && k>=0 && k<rays && camp_hit_count<16)
            camp_hits[camp_hit_count++]=who;
        coop_observe(who,a,p,k<0);
    }
    ray_layers=keep;
    float best=1e9f;
    struct coop_track *winner=NULL;
    int survivors=team.overflow, urgent=0, pin=0;
    for (unsigned i=0;i<8;i++) {
        struct coop_track *t=&team.tracks[i];
        if (!t->actor) continue;
        survivors++;
        if (!t->seen || (team.hunt && t->gap+spacing[t->kind].body>=54)) continue;
        float d=hypotf(t->pos[0]-a[0],t->pos[2]-a[2]);
        int known=t->kind!=C_NORMAL || !strncmp(t->name,"Enemy_Bokoblin_",15) ||
                  !strncmp(t->name,"Enemy_Moriblin_",15) || !strncmp(t->name,"Enemy_Lizalfos_",15) ||
                  !strncmp(t->name,"Enemy_Zonau_Golem_",18);
        int peel=(!team.quiet && t->gap<3 && fabsf(t->pos[1]-p[1])<2.5f) ||
                 (known && coop_peel(team.quiet>0,team.hurt>0,team.armed,t->closing,t->gap,t->pos[1]-p[1]));
        int crowd=!team.quiet && spacing[t->kind].close && fabsf(t->pos[1]-a[1])<2 &&
                  (d-spacing[t->kind].body<2.2f || t->gap<2.2f);
        if (!team.quiet && (peel || crowd || t->focused)) t->intent=2;
        int pinned=team.peel_left && t->id==team.peel_id && !team.quiet && !t->knocked;
        float score=coop_score(t,d,pinned,peel,crowd);
        if (t==team.selected) score-=team.busy && !team.draw_id ? 500 : team.hold ? 15 : 3;
        else if (team.selected && team.selected->knocked && spacing[t->kind].close &&
                 d<4 && fabsf(t->pos[1]-a[1])<1.6f) score-=70;
        if (score<best || (score==best && winner && t->id<winner->id)) {
            best=score; winner=t; urgent=peel || pinned || crowd; pin=peel;
        }
    }
    winner=coop_confirm(winner,urgent);
    if (winner && pin && !team.peel_left && !team.quiet) {
        team.peel_id=winner->id;
        team.peel_left=1.75f;
    }
    team.clear_scans=survivors ? 0 : team.clear_scans+1;
    coop_select(winner);
    if (!winner) return 0;
    memcpy(out,winner->pos,12);
    strcpy(name,winner->name);
    return 1;
}

static float coop_pressure(const float *a) {
    float gap=100;
    for (unsigned i=0;i<8;i++) {
        struct coop_track *t=&team.tracks[i];
        if (t->actor && t->seen && t->age<=.35f && fabsf(a[1]-t->pos[1])<2.5f)
            gap=fminf(gap,hypotf(a[0]-t->pos[0],a[2]-t->pos[2])-spacing[t->kind].body);
    }
    return gap;
}
struct pack_read {
    int nearby, tight, flanked;
    float x,z;
};
static struct pack_read coop_pack(const float *a) {
    struct pack_read pack={0};
    float x[8],z[8];
    for (int i=0;i<8;i++) {
        const struct coop_track *t=&team.tracks[i];
        if (!t->actor || !t->seen || t->life<=0 || t->age>.35f || !spacing[t->kind].close ||
            fabsf(t->pos[1]-a[1])>1.6f) continue;
        float dx=t->pos[0]-a[0],dz=t->pos[2]-a[2],d=hypotf(dx,dz);
        if (d>3.2f) continue;
        if (d<=2.8f) pack.tight++;
        pack.x-=dx; pack.z-=dz;
        for (int j=0;j<pack.nearby;j++)
            if (x[j]*dx+z[j]*dz<-.5f*d) pack.flanked=1;
        x[pack.nearby]=dx/fmaxf(.01f,d);
        z[pack.nearby++]=dz/fmaxf(.01f,d);
    }
    return pack;
}
/* Read the last sweep only. Return an index so the caller can pass the
   winner through coop_select without changing any track here. */
static int coop_live_track(const struct coop_track *t) {
    return t->actor && t->seen && t->life>0 && t->age<=.35f && t->kind>C_NONE && t->kind<=C_FLY;
}

static int __attribute__((unused)) coop_overwatch_rusher(const float *p, float fx, float fz, float bow_hold) {
    float gaze=hypotf(fx,fz), best=INFINITY;
    if (bow_hold<=.35f || gaze<.001f) return -1;
    int pick=-1;
    for (int i=0;i<8;i++) {
        const struct coop_track *t=&team.tracks[i];
        if (!coop_live_track(t) || !spacing[t->kind].close || fabsf(t->pos[1]-p[1])>1.6f) continue;
        float x=t->pos[0]-p[0], z=t->pos[2]-p[2], d=hypotf(x,z);
        /* Leave the narrow cone around the shot to Link unless the foe is rushing him. */
        if (d>8 || d>=best || (!t->closing && x*fx+z*fz>=.95f*d*gaze)) continue;
        best=d;
        pick=i;
    }
    return pick;
}

static int __attribute__((unused)) coop_pack_split(const float *p, float fx, float fz, int focus) {
    float gaze=hypotf(fx,fz), best=INFINITY;
    if (!focus || gaze<.001f) return -1;
    int locked=0, pick=-1;
    for (int i=0;i<8;i++) {
        const struct coop_track *t=&team.tracks[i];
        if (!coop_live_track(t)) continue;
        /* Only split off if a focus ray actually found a live opponent. */
        if (t->focused) { locked=1; continue; }
        float x=t->pos[0]-p[0], z=t->pos[2]-p[2], d=hypotf(x,z);
        if (d>9 || d>=best || x*fx+z*fz>=.25f*d*gaze) continue;
        best=d;
        pick=i;
    }
    return locked ? pick : -1;
}

/* These are destinations. The caller still checks the route and can take
   an arc around a body instead of walking through it. */
static int __attribute__((unused)) coop_pincer_point(const float *enemy_pos, const float *link_pos,
                                                     float standoff_radius, float *out) {
    float x=enemy_pos[0]-link_pos[0], z=enemy_pos[2]-link_pos[2], d=hypotf(x,z);
    if (d<.001f || standoff_radius<=0) return 0;
    out[0]=enemy_pos[0]+standoff_radius*x/d;
    out[1]=enemy_pos[1];
    out[2]=enemy_pos[2]+standoff_radius*z/d;
    return 1;
}

static int __attribute__((unused)) coop_rescue_chord(const float *p, const float *e, float *out) {
    float x=e[0]-p[0], z=e[2]-p[2], d=hypotf(x,z);
    if (d<1.2f) return 0;  /* No room to step between them. */
    float t=fminf(2.2f,fmaxf(1.2f,d*.5f))/d;
    out[0]=p[0]+t*x;
    out[1]=p[1]+t*(e[1]-p[1]);
    out[2]=p[2]+t*z;
    return 1;
}

/* Spin wins if both windows overlap. A throw just stops the approach,
   leaving the weapon choice alone. On a miss neither output changes. */
static int __attribute__((unused)) coop_hazard_hold(const float *a, const float *p, const float *target,
                                                   int link_spin, float throw_hold, float tx, float tz,
                                                   float *out, int *want_bow) {
    if (link_spin) {
        float x=a[0]-p[0], z=a[2]-p[2], d=hypotf(x,z);
        if (d<.001f) { x=1; z=0; d=1; }
        float r=fmaxf(4,d);
        out[0]=p[0]+r*x/d;
        out[1]=a[1];
        out[2]=p[2]+r*z/d;
        *want_bow=1;
        return 1;
    }
    if (throw_hold<=0) return 0;
    float x=target[0]-p[0], z=target[2]-p[2], len=hypotf(tx,tz);
    if (len<.001f || hypotf(x,z)>9 || x*tx+z*tz<=.5f*len || fabsf(x*tz-z*tx)>2.6f*len) return 0;
    memmove(out,a,3*sizeof(float));
    return 1;
}

static int coop_segment(const float *a, const float *b, const float *p) {
    if (!coop_clear(a,b,p,1.4f)) return 0;
    for (unsigned i=0;i<8;i++) {
        struct coop_track *t=&team.tracks[i];
        if (t->actor && t->age<.75f && !coop_clear(a,b,t->pos,spacing[t->kind].limit)) return 0;
    }
    return 1;
}
static int coop_route(const float *a, float *b, const float *p) {
    float x=b[0]-a[0], z=b[2]-a[2], d=hypotf(x,z), y,up,water;
    if (d<.05f) return 1;
    float len=fminf(d,2.5f);
    b[0]=a[0]+len*x/d; b[2]=a[2]+len*z/d;
    return coop_segment(a,b,p) && !way_blocked(a,x/d,z/d) && path_free(a,x/d,z/d,len)>=len &&
           ray_floor(b[0],b[2],a[1]+.65f,a[1]-.8f,&y,&up) && up>.6f &&
           !water_surface(b[0],b[2],y+1,y,&water);
}
static void coop_steer(const float *a, const float *p, const float *c, float *target,
                       float radius, int retreat) {
    float x=a[0]-c[0], z=a[2]-c[2], best=-100;
    if (!team.side || team.side_left<=0) {
        team.side=((p[0]-c[0])*z-(p[2]-c[2])*x)<0 ? -1 : 1;
        team.side_left=1.2f;
    }
    memcpy(target,a,12);
    /* Rush straight into reach when possible. Keep the two flank
       options for an obstructed line or a ranged firing position. */
    float d=hypotf(x,z);
    struct pack_read pack=coop_pack(a);
    if (pack.flanked && d>.01f) {
        /* Exit across the pinching line if the centroid is symmetric.
           Both shoulders still have to pass the ordinary route checks. */
        float len=hypotf(pack.x,pack.z);
        int side=len<.2f ? team.side : pack.x*z-pack.z*x>=0 ? 1 : -1;
        for (int i=0;i<3;i++) {
            if (!i && len<.2f) continue;
            float dx=i ? side*z/d : pack.x/len, dz=i ? -side*x/d : pack.z/len;
            float b[]={a[0]+1.6f*dx,a[1],a[2]+1.6f*dz};
            if (coop_route(a,b,p)) { memcpy(target,b,12); return; }
            if (i) side=-side;
        }
    }
    if (!retreat && !team.ranged && d>.01f) {
        float b[]={c[0]+radius*x/d,a[1],c[2]+radius*z/d};
        if (coop_route(a,b,p)) { memcpy(target,b,12); return; }
    }
    for (int i=0;i<(retreat ? 5 : 2);i++) {
        float b[3]={a[0],a[1],a[2]};
        if (retreat) {
            float angle=atan2f(z,x)+(i%2 ? 1 : -1)*((i+1)/2)*.85f;
            b[0]+=2.5f*cosf(angle); b[2]+=2.5f*sinf(angle);
        } else {
            coop_arc(a,p,c,spacing[team.selected->kind].limit,radius,team.ranged,i ? -team.side : team.side,b);
        }
        if (!coop_route(a,b,p)) continue;
        if (!retreat) {
            if (i) { team.side=-team.side; team.side_left=1.2f; }
            memcpy(target,b,12);
            return;
        }
        float gap=coop_pressure(b);
        if (gap>best) { best=gap; memcpy(target,b,12); }
    }
}
#endif
#if defined(TOTK_GAME_V143)
/* Enemy observations are local to this encounter. No equipment getters,
   sensor manipulation or projectile retirement on enemy-owned objects. */
struct pve_threat {
    int hit, arrow, damage, heavy;
    uint32_t warning;
    float direction[2];
};
struct pve_flight {
    uintptr_t slot, actor;
    uint64_t frame;
    uint32_t enemy, shot;
    float pos[3];
    int spent;
};
struct pve_blade {
    struct blade_sample sample;
    uint64_t frame;
    uint32_t enemy, weapon, attack;
};
static struct {
    struct { uint32_t enemy, attack; } ring[8];
    unsigned next;
    struct pve_blade blades[8][4];
    struct pve_flight flights[8][64];  /* arrow_pool caps each pool at 64 */
} pve;

static int pve_power(enum coop_kind kind) {
    if (kind==C_NORMAL || kind==C_FLY) return 4;
    return kind==C_KING || kind==C_DRAKE || kind==C_PHANTOM ? 12 : 8;
}

static void pve_melee(struct pve_threat *out, const struct coop_track *t, const float pos[3],
                      uintptr_t owner, uintptr_t table, struct pve_blade *blade,
                      uint64_t frame, const float a[3], const float *shield) {
    uintptr_t sh=table ? read_ptr(table+0x428) : 0;
    if (!sh || !survey_main || read_ptr(sh)!=survey_main+0x367c398 || read_ptr(sh+0x18)!=owner) return;
    uintptr_t atk=read_ptr(sh+0x68);
    uint32_t id;
    if (!atk || !read_mem(atk+0x178,&id,4) || !id) return;
    for (unsigned i=0;i<8;i++)
        if (pve.ring[i].enemy==t->id && pve.ring[i].attack==id) return;
    int hit;
    if (blade) {
        uint32_t weapon, state;
        char name[64];
        if (!read_mem(owner+0x10,&weapon,4) || !weapon || weapon==UINT32_MAX ||
            !read_mem(owner+0x24,&state,4) || state!=4 || !actor_name_at(owner,name) ||
            strncmp(name,"Weapon_",7)) return;
        float reach=strstr(name,"Spear") ? 2 : strstr(name,"Lsword") ? 1.55f : 1.05f;
        int same=blade->frame+1==frame && blade->enemy==t->id && blade->weapon==weapon && blade->attack==id;
        hit=duel_blade_sweep(owner,a,shield,reach,&blade->sample,same,NULL,NULL);
        blade->frame=frame; blade->enemy=t->id; blade->weapon=weapon; blade->attack=id;
        if (!coop_id(owner,weapon)) return;
    } else {
        float center[]={pos[0],pos[1]+(t->kind==C_FLY ? 0 : .95f),pos[2]};
        hit=duel_contact(center,center,a,shield,spacing[t->kind].body+1.25f);
    }
    int32_t power;
    uint32_t check;
    if (!hit || !read_mem(atk+0x130,&power,4) || !read_mem(atk+0x178,&check,4) || check!=id ||
        read_ptr(sh+0x68)!=atk || read_ptr(sh+0x18)!=owner || read_ptr(table+0x428)!=sh ||
        read_ptr(owner+0x228)!=table || !coop_id(t->actor,t->id)) return;
    unsigned index=pve.next++%8;
    pve.ring[index].enemy=t->id; pve.ring[index].attack=id;
    int base=pve_power(t->kind);
    int damage=power<=0 ? base : power>40 ? 40 : power;
    /* Simultaneous contacts share a reaction. A flank beats a block. */
    if (hit>out->hit || (hit==out->hit && damage>out->damage))
        *out=(struct pve_threat){.hit=hit,.damage=damage,.heavy=base>=8 || damage>=8};
}

static void pve_arrows(struct pve_threat *out, const struct coop_track *t, struct pve_flight *flight,
                       uint64_t frame, const float a[3], const float face[2], const float *shield) {
    uintptr_t shooter;
    unsigned count;
    uintptr_t pool=arrow_pool(t->actor,&shooter,&count);
    if (!pool || count>64) return;
    /* Most slots are idle. One bounded read covers a twelve-slot pool.
       Recheck candidate states individually, including pending transitions. */
    enum { batch=16 };
    unsigned char states[(batch-1)*0xf8+3];
    for (unsigned i=0;i<count;i++) {
        uintptr_t slot=pool+i*0xf8;
        struct pve_flight *f=&flight[i];
        if (i%batch==0) {
            unsigned n=count-i<batch ? count-i : batch;
            if (!read_mem(slot+0xde,states,(n-1)*0xf8+3)) return;
        }
        const unsigned char *sample=states+(i%batch)*0xf8;
        int state=(sample[0]==2 || sample[1]==2) ? arrow_state(slot) : 0;
        if (state!=2) {
            if (state>=0) f->shot=0;
            continue;
        }
        uint32_t shot;
        float pos[3];
        uintptr_t actor=eu_link_actor(slot,0);
        if (!actor || !read_mem(slot+0xd4,&shot,4) || !shot || shot==UINT32_MAX ||
            !read_mem(actor+ACTOR_POS,pos,sizeof pos) || !valid_xyz(pos)) continue;
        if (f->enemy!=t->id || f->slot!=slot || f->actor!=actor || f->shot!=shot) {
            *f=(struct pve_flight){.slot=slot,.actor=actor,.enemy=t->id,.shot=shot};
        } else if (!f->spent && f->frame+1==frame) {
            float travel=arrow_distance(f->pos,pos);
            float toward=(f->pos[0]-pos[0])*face[0]+(f->pos[2]-pos[2])*face[1];
            int hit=travel>.01f && travel<12 ?
                duel_contact(f->pos,pos,a,toward>.3f*travel ? shield : NULL,.05f) : 0;
            char name[64];
            uint32_t check;
            if (hit && actor_name_at(actor,name) && !strcmp(name,"NormalArrow") &&
                read_ptr(shooter+0x18)==t->actor &&
                arrow_state(slot)==2 && eu_link_actor(slot,0)==actor &&
                read_mem(slot+0xd4,&check,4) && check==shot && coop_id(t->actor,t->id)) {
                f->spent=1;
                if (hit>out->hit) *out=(struct pve_threat){.hit=hit,.arrow=1,.damage=4};
            }
        }
        f->frame=frame;
        memcpy(f->pos,pos,sizeof pos);
    }
}

static struct pve_threat pve_incoming(const float a[3], const float face[2], int guarding, uint64_t frame) {
    struct pve_threat out={0};
    float center[]={a[0]+.48f*face[0],a[1]+1,a[2]+.48f*face[1]};
    const float *shield=guarding ? center : NULL;
    struct { const struct coop_track *t; float dist, x, z; } near[2]={{.dist=6.5f},{.dist=6.5f}};
    for (unsigned i=0;i<8;i++) {
        const struct coop_track *t=&team.tracks[i];
        float pos[3];
        uint32_t state;
        if (!t->actor || t->life<=0 || t->age>.35f || t->kind<=C_NONE || t->kind>C_FLY ||
            arrow_distance(t->pos,a)>19 || !read_mem(t->actor+0x24,&state,4) || state!=4 ||
            coop_read(t,pos)<=0) continue;
        float dist=arrow_distance(pos,a);
        if (dist>18) continue;
        uintptr_t table=read_ptr(t->actor+0x228);
        if (!table) continue;
        pve_arrows(&out,t,pve.flights[i],frame,a,face,shield);
        if (dist>9) continue;
        float x=pos[0]-a[0], z=pos[2]-a[2], len=hypotf(x,z);
        const float *cover=x*face[0]+z*face[1]>.3f*len ? shield : NULL;
        pve_melee(&out,t,pos,t->actor,table,NULL,frame,a,cover);
        uintptr_t eu=read_ptr(table+0x230);
        if (eu && read_ptr(eu+0x18)==t->actor) for (unsigned k=0;k<4;k++) {
            uintptr_t weapon=eu_link_actor(eu,k);
            if (weapon && weapon!=t->actor)
                pve_melee(&out,t,pos,weapon,read_ptr(weapon+0x228),&pve.blades[i][k],frame,a,cover);
        }
        if (dist<near[1].dist && len>.01f) {
            int n=dist<near[0].dist ? 0 : 1;
            if (!n) near[1]=near[0];
            near[n].t=t; near[n].dist=dist; near[n].x=x/len; near[n].z=z/len;
        }
    }
    static const char *const tells[]={"Attack","Swing","Charge","Blow","Thrust","Slash","Bow","Shoot","Slam"};
    for (int i=0;i<2 && !out.hit && near[i].t;i++) {
        const struct coop_track *t=near[i].t;
        char cmds[192];
        anim_cmds(t->actor,cmds,sizeof cmds);
        for (unsigned j=0;j<sizeof tells/sizeof *tells;j++) {
            if (!strstr(cmds,tells[j]) || !coop_id(t->actor,t->id)) continue;
            out.warning=t->id;
            out.heavy=pve_power(t->kind)>=8 || strstr(cmds,"JumpAttack") || strstr(cmds,"Slam");
            out.direction[0]=near[i].x; out.direction[1]=near[i].z;
            return out;
        }
    }
    return out;
}
#endif

/* how long each emote lasts (frames); a jump lasts till he lands (this is just in case he never does) */
static unsigned emote_serial;
static int lonk_emote_start(int gait) {   /* (1: it started) */
    /* (in 60ths of a second; the clip's own end usually comes first now: these are in case it never does, except the
       party, which holds its last pose till this runs out, and the jump, which ends when he lands) */
    static const unsigned frames[GAITS] = {[GAIT_LOOK] = 480, [GAIT_SURPRISE] = 480, [GAIT_EAT] = 480, [GAIT_MEAL] = 480, [GAIT_YUCK] = 480,
                                           [GAIT_JUMP] = 120, [GAIT_SULK] = 600, [GAIT_LOOKUP] = 480, [GAIT_PARTY] = 150, [GAIT_EQUIP] = 90};
    if (lonk_air && gait != GAIT_JUMP) return 0;   /* in the air he's busy (a mood change used to start one mid-jump) */
    if ((lonk_swim || lonk_climb) && gait != GAIT_JUMP) return 0;   /* (and swimming, climbing: a snack treading water stood him still, and he stopped following, seen) */
    if (lonk_armed && gait != GAIT_JUMP && gait != GAIT_EQUIP) return 0;   /* weapons out, no emotes: Link doesn't, and the menu's clips put his sword and shield through him (the user) */
    ++emote_serial;
    lonk_emote = gait; lonk_emote_left = frames[gait] ? frames[gait] : 120; lonk_emote_late = 0;
    lonk_say("[survey] lonk: emote %s\n", gait_names[gait]);
    return 1;
}
/* A wander goes somewhere he can actually get to: the best of 8 random directions (your way, if he's over 15 m off), 4
   to 10 m, stopping short of walls and ledges. */
static void lonk_pick_wander(const float a[3], const float p[3]) {
    float d = frand(4, 10), way[2] = {1, 0}, offs[8], home = atan2f(p[2] - a[2], p[0] - a[0]);
    int far = hypotf(p[0] - a[0], p[2] - a[2]) > 15;   /* far from you, he wanders back your way */
    for (int i = 0; i < 8; i++) offs[i] = far ? home + frand(-1, 1) : frand(0, 6.2832f);
#if defined(TOTK_GAME_V143)
    if (ground_mode == GROUND_TERRAIN && isfinite(a[1])) {
        float f = best_way(a, 0, offs, 8, d, way);
        d = fminf(d, fmaxf(f - 0.6f, 0.5f));
    } else
#endif
    { way[0] = cosf(offs[0]); way[1] = sinf(offs[0]); }
    lonk_wander[0] = a[0] + way[0] * d; lonk_wander[2] = a[2] + way[1] * d;
}
/* Away from you, the clearest way near "straight away" (up to 120 degrees off); stuck, the way he was going counts
   as blocked and the sides come first. */
static void lonk_pick_flee(const float a[3], const float p[3], int stuck) {
    float ax = a[0] - p[0], az = a[2] - p[2], l = hypotf(ax, az);
    if (l < 0.01f) { ax = 1; az = 0; l = 1; }
    float base = stuck ? atan2f(lonk_flee[1], lonk_flee[0]) : atan2f(az, ax), way[2] = {ax / l, az / l};
    static const float near[] = {0, 0.52f, -0.52f, 1.05f, -1.05f, 1.57f, -1.57f, 2.09f, -2.09f};
    static const float sides[] = {1.57f, -1.57f, 1.05f, -1.05f, 2.09f, -2.09f, 2.62f, -2.62f, 3.14f};
#if defined(TOTK_GAME_V143)
    if (ground_mode == GROUND_TERRAIN && isfinite(a[1])) best_way(a, base, stuck ? sides : near, 9, 8, way);
#endif
    lonk_flee[0] = way[0]; lonk_flee[1] = way[1];
}
/* Hide and seek: somewhere 6 to 14 m away he can run to in a straight line, but you can't see (a ray from your eyes to
   his chest there hits something first). Returns 0 if there's nowhere. */
static int lonk_pick_hide(const float a[3], const float p[3], float out[2]) {
#if defined(TOTK_GAME_V143)
    float base = frand(0, 6.2832f);
    unsigned no_path = 0, no_floor = 0, seen = 0;
    for (int k = 0; k < 24; k++) {
        float r = base + k * 6.2832f / 24, dx = cosf(r), dz = sinf(r), d = frand(6, 14);
        float free = path_free(a, dx, dz, d);
        if (free < 6) { no_path++; continue; }
        d = fminf(d, free - 0.5f);
        float spot[3] = {a[0] + dx * d, a[1], a[2] + dz * d}, h;
        if (!ray_height(spot[0], spot[2], a[1] + 2, a[1] - 3, &h) || fabsf(h - a[1]) > 0.8f) { no_floor++; continue; }   /* (below a ledge: he won't step off, and ran up and down its edge) */
        float eye[3] = {p[0], p[1] + 1.6f, p[2]}, chest[3] = {spot[0], h + 1.0f, spot[2]}, hit[3];
        if (!ray_cast(eye, chest, hit, NULL) || hypotf(hit[0] - chest[0], hit[2] - chest[2]) < 0.8f) { seen++; continue; }   /* in plain sight */
        out[0] = spot[0]; out[1] = spot[2];
        return 1;
    }
    lonk_say("[survey] lonk: nowhere to hide (%u blocked, %u no floor, %u in sight)\n", no_path, no_floor, seen);
#endif
    (void)a; (void)p; (void)out;
    return 0;
}
static uint64_t lonk_parts_frame;
static float vy, water_at, sink, was_sink;
static unsigned water_look, out_wait, sink_wait, lost, inside_ticks;
static unsigned whistle_left, whistle_debounce;
static unsigned jump_rest, detour_left, blocked_run, watch_frames, watch_wanted, stuck_seconds, busy_seconds;
static float climb_top, climb_in;
static unsigned climb_open;
static void lonk_reset_motion(void) {
    lonk_air = lonk_dive = lonk_swim = lonk_climb = lonk_climb_test = 0;
    lonk_jump = vy = climb_vy = climb_side_v = lonk_v = 0;
    climb_jump_t = -1;
    grabbing = grab_samples = 0;
    grab_time = regrab_delay = swim_burst = 0;
    shore_samples = dry_samples = 0;
    dry_weight = 1;
    fit_frame = 0;
    climb_open = climb_side = lonk_climb_dir = 0;
    climb_top = climb_in = climb_tilt = climb_yaw = climb_fit_d = climb_fit_t = 0;
    climb_fit_age = 999;
    jump_rest = detour_left = blocked_run = watch_frames = watch_wanted = stuck_seconds = busy_seconds = 0;
    lonk_jump_aimed = lonk_jump_tries = lonk_falling = climb_left = 0;
    lonk_jump_to[0] = lonk_jump_to[1] = lonk_air_vel[0] = lonk_air_vel[1] = 0;
    plunge_time = plunge_depth = plunge_start = 0;
    water_at = sink = was_sink = lonk_swim_sink = 0;
    water_look = out_wait = sink_wait = 0;
    lonk_swim_gait = -1;
    lost = inside_ticks = lonk_parts_inside = lonk_blocked = lonk_no_gain = lonk_you_moved = 0;
    for (int k = 0; k < 3; k++) { lonk_last_solid[k] = NAN; lonk_pop[k] = 0; }
#if defined(TOTK_GAME_V143)
    edge.gait=-1;
    plant=(struct guard_foot){0};
    guard_motion=(struct guard_motion){0};
    contact = drawn_contact = (struct contact_pose){0};
    fik_drop = fik_dy[0] = fik_dy[1] = 0;
    for (int i = 0; i < 2; i++) { fik_n[i][0] = fik_n[i][2] = 0; fik_n[i][1] = 1; }
#endif
}
static void lonk_body_lost(void) {
    lonk_reset_motion();
    lonk_body = 0;
    lonk_anchored = lonk_emote_left = lonk_emote_late = 0;
    lonk_gait = -1;
    whistle_left = whistle_debounce = 0;
#if defined(TOTK_GAME_V143)
    camp_hit_count=0;
    twin_reset();
#endif
}
/* Forgets bodies the game has taken apart (a death, a fast travel), before anything else touches them this frame: it runs
   while the game is paused for a load too (lonk_step doesn't), since his gear and weapon code call into his body every frame,
   and that crashed the game once the body's memory was reused. */
static void stalkers_check(void) {
    static const uint32_t w_body[] = {0xf9411408, 0xb4000168, 0xf9400500, 0xb4000100, 0xf9400008};
    uintptr_t (*get_model)(uintptr_t) = (uintptr_t (*)(uintptr_t))game_fn(0xba8854, w_body, 5);
    static KEEP uintptr_t had_model;   /* his body once it's had a model */
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(had_model);
#endif
    for (unsigned i = 0; i < stalker_count;) {
        uintptr_t actor = stalkers[i].actor;
        int live = stalker_live(i);
        /* a death or a fast travel: the game takes his body apart (model and gear go first, the name much later). Writing
           into it meanwhile (his animation slot goes with it) crashed the game on the second fast travel: so a body that's
           lost its model is gone */
        int pouch = is_lonk_name(stalkers[i].name), modeled = live && pouch && get_model && get_model(actor);
        if (modeled) had_model = actor;
        if (!live || (pouch && !modeled && had_model == actor)) {
            if (had_model == actor) had_model = 0;
            lonk_say("[survey] lonk: dropped %s (%#llx)\n", stalkers[i].name, (unsigned long long)actor);
            /* he comes back with a mood running, brain or not (with the brain off he used to stay gone after a death or a
               loading zone), and nothing of the old body carries over: its animation slot (freed with it), a jump, an emote */
            if (is_lonk_name(stalkers[i].name)) {
                lonk_respawn_left = 120;
                lonk_body_lost();
            }
            stalkers[i] = stalkers[--stalker_count];
            stalker_id[i] = stalker_id[stalker_count];
            continue;
        }
        ++i;
    }
}
#if defined(TOTK_GAME_V143)
static void wall_begin(const float n[3], float y) {
    float length = hypotf(n[0], n[2]);
    climb_n[0] = n[0] / length;
    climb_n[1] = n[2] / length;
    lonk_climb = grabbing = 1;
    climb_left = 900;
    climb_from = y;
    climb_in = grab_time = climb_vy = climb_side_v = lonk_v = lonk_climb_speed = 0;
    climb_open = grab_samples = climb_side = lonk_climb_dir = 0;
    climb_tilt = climb_fit_d = climb_fit_t = climb_yaw = 0;
    climb_fit_age = 999;
    fit_frame = 0;
    climb_jump_t = -1;
    lonk_climb_clip = CLIMB_STILL;
}
static int grip_ready(float gap_error, float yaw_error) {
    grab_time += lonk_dt;
    grab_samples = fabsf(gap_error) < .08f && fabsf(yaw_error) < .20944f ? grab_samples + 1 : 0;
    return grab_samples >= 2 ? 1 : grab_time >= .6f ? -1 : 0;
}
/* Require two walkable contacts and clearance across the lip and above the landing. */
static int wall_landing(const float a[3], const float n[2], float *top) {
    float y = 0;
    for (int i = 0; i < 2; ++i) {
        float d = i ? .8f : 1.f, h, up;
        if (!ray_floor(a[0]-n[0]*d, a[2]-n[1]*d, a[1]+1.8f, a[1]-.25f, &h, &up) ||
            !isfinite(h) || !(up > .6f) || (i && fabsf(y-h) > .18f)) return 0;
        if (!i) y = h;
    }
    float from[3] = {a[0], fmaxf(y,a[1])+.25f, a[2]}, hit[3];
    float to[3] = {a[0]-n[0], from[1], a[2]-n[1]};
    if (ray_cast(from, to, hit, NULL)) return 0;
    from[0] = to[0]; from[2] = to[2]; to[1] += 1.7f;
    if (ray_cast(from, to, hit, NULL)) return 0;
    *top = fmaxf(y, a[1]);
    return 1;
}
#endif
static int resume_world;
static int shore_state(int current, int wet, float depth, int diving) {
    int want = wet && (current ? depth >= 1.50f : depth > 1.65f);
    if (want == current || (diving && want) || ++shore_samples >= 2) {
        shore_samples = 0;
        return want;
    }
    return current;
}
static float swim_limit(float speed, float dt) {
    float target = isfinite(speed) && speed < 12 ? fminf(6, fmaxf(LONK_SWIM, speed)) : LONK_SWIM;
    float base = fmaxf(LONK_SWIM, swim_burst);
    swim_burst = target + (base-target)*expf(-dt/(target > base ? .08f : .25f));
    return swim_burst;
}
static float swim_heading(float yaw, float target, float dt) {
    float limit = 4.18879f * dt;
    return yaw + fminf(limit, fmaxf(-limit, remainderf(target-yaw, 6.2831853f)));
}
static void clear_water_offset(void) {
    sink = was_sink = lonk_swim_sink = 0;
    sink_wait = out_wait = 0;
}
/* Recorded Land and Brake commands reach their lowest stance about 60 and
   200 ms after contact. Compress quickly, then rise more slowly. Keep the
   ground position and navigation independent from the rendered weight shift. */
static float contact_curve(float age, float peak, float end) {
    if (age >= end) return 0;
    float u = age <= peak ? age/peak : (end-age)/(end-peak);
    return u*u*(3 - 2*u);
}
static void contact_step(float impact, float speed_before, int stopping, int grounded,
                         float fx, float fz, uint64_t frame, const float a[3]) {
    static float land_age, land_power, brake_age, brake_power, approach;
    static int lead;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(land_age); GUEST_CACHE(land_power); GUEST_CACHE(brake_age);
    GUEST_CACHE(brake_power); GUEST_CACHE(approach);
    GUEST_CACHE(lead);
#endif
    drawn_contact = contact;
    contact = (struct contact_pose){0};
    if (!grounded || lonk_air || lonk_swim || lonk_climb || lonk_dive || foot_ik_off ||
        lonk_pose >= 0 || (lonk_body_emote && lonk_emote != GAIT_JUMP)) {
        land_power = brake_power = approach = 0;
        return;
    }
    if (impact >= 4.5f) {
        land_age = 0;
        land_power = fminf(1, 0.52f + (impact - 4.5f)*0.045f);
        brake_power = approach = 0;
        lonk_say("[survey] lonk: lands at %.1f m/s\n", impact);
    }
    /* Remember the approach while slowing down; don't skid on stride noise
       beside a moving player or on a pause after a small sidestep. */
    if (!stopping) approach = lonk_v;
    if (stopping && approach >= 4.5f && lonk_v < speed_before && !land_power && !brake_power) {
        brake_age = 0;
        brake_power = fminf(1, approach / 8.0f);
        float l[3], r[3], cell[3]; int from;
        for (int j=0; j<3; j++) cell[j] = 10*floorf(a[j]/10);
        if (body_bone(1,6,cell,frame,l,&from) && body_bone(1,7,cell,frame,r,&from))
            lead = (l[0]-r[0])*fx + (l[2]-r[2])*fz < 0;
        lonk_say("[survey] lonk: brakes from %.1f m/s, %s foot forward\n", approach, lead ? "right" : "left");
        approach = 0;
    }
    if (lonk_v < 0.3f) approach = 0;
    land_age += lonk_dt; brake_age += lonk_dt;
    float land = land_power * contact_curve(land_age, 0.085f, 0.27f + 0.17f*land_power);
    float stop = brake_power * contact_curve(brake_age, 0.16f, 0.46f);
    if (land <= 0) land_power = 0;
    if (stop <= 0) brake_power = 0;
    if (!stopping && lonk_v > 1) brake_power *= 1-ease(0.35f);
    if (land + stop <= 0) return;
    float moving = fminf(1, lonk_v / 4);
    float drop = land*(0.32f-0.13f*moving) + stop*0.145f;
    float lean = land*(0.24f-0.16f*moving) + stop*0.12f;
    float brace = stop + 0.38f*land*(1-moving);
    contact = (struct contact_pose){drop, lean, 0.85f*sinf(lean) + stop*0.055f,
                                     brace, fx, fz, fminf(1, 3*land + 3*stop), lead};
}
#if defined(TOTK_GAME_V143)
/* The flip needs the rotating root, which also adds its own rise on top
   of the physical jump. Remove only that extra height by clip phase. */
static float flip_offset(float phase) {
    static const float at[] = {0,.03f,.12f,.15f,.24f,.30f,.38f,.50f,.64f,.80f};
    static const float dy[] = {-.10f,.04f,.21f,.10f,-.46f,-.68f,-.77f,-.61f,-.15f,.02f};
    for (int i = 1; i < 10; i++) {
        if (phase > at[i]) continue;
        float t = fmaxf(0, (phase-at[i-1])/(at[i]-at[i-1]));
        return dy[i-1] + t*(dy[i]-dy[i-1]);
    }
    return 0;
}
static float step_drop(float phase) {
    /* Relative to the standing waist (0.98 m). The command can blend
       back into a moving crouch at .48 or finish at rest around .80. */
    static const float at[] = {0, .06f, .15f, .22f, .32f, .47f, .72f};
    static const float drop[] = {.31f, .30f, .135f, .135f, .345f, .31f, .22f};
    for (int i = 1; i < 7; i++) {
        if (phase > at[i]) continue;
        float u = fmaxf(0, (phase-at[i-1])/(at[i]-at[i-1]));
        return drop[i-1] + (drop[i]-drop[i-1])*u*u*(3-2*u);
    }
    return drop[6];
}
/* A low lintel, measured from the feet. Sample the path you took rather
   than guessing which side of a narrow entrance has room. */
static int low_roof(const float at[3], float height) {
    float lo[3] = {at[0], at[1]+0.45f, at[2]}, hi[3] = {at[0], at[1]+height, at[2]}, hit[3], n[3];
    return ray_cast(lo, hi, hit, n) && n[1] < -0.25f;
}
static float low_remaining;
static int roof_footprint(const float a[3],float height) {
    for (int i=0;i<5;i++) {
        float q[]={a[0]+(i==1 ? .25f : i==2 ? -.25f : 0),a[1],
                   a[2]+(i==3 ? .25f : i==4 ? -.25f : 0)};
        if (low_roof(q,height)) return 1;
    }
    return 0;
}
static int sneak_path(const float p[3], const float a[3], int crouch, float target[3]) {
    static unsigned next, left, check, clear, recent, head, pending;
    static int tunnel;
# ifdef LONK_TARGET_GUEST
    GUEST_CACHE(next); GUEST_CACHE(left); GUEST_CACHE(check); GUEST_CACHE(clear);
    GUEST_CACHE(recent); GUEST_CACHE(head); GUEST_CACHE(pending); GUEST_CACHE(tunnel);
# endif
    low_remaining=0;
    if (crouch<0 || lonk_you_moved || !trail_count || !isfinite(a[1])) {
        tunnel = left = check = clear = recent = pending = 0;
        head=trail_head;
        return 0;
    }
    if (tunnel) {
        pending+=(trail_head+TRAIL_MAX-head)%TRAIL_MAX;
        if (pending>trail_count) tunnel=0;
    }
    head=trail_head;
    recent = crouch ? 30 : tick_down(recent);
    check = tick_down(check);
    if (!check && (recent || tunnel || left)) {
        check = 4;
        int under = (recent && roof_footprint(p,1.85f)) || roof_footprint(a,1.85f);
        if ((under || left) && !tunnel) {
            /* Start just outside the entrance, at the closest recent footstep. */
            float best = 36;
            for (unsigned k = 0; k < trail_count && k < 24; k++) {
                unsigned i = (trail_head + TRAIL_MAX - 1 - k) % TRAIL_MAX;
                float d = hypotf(trail[i][0]-a[0], trail[i][2]-a[2]);
                if (fabsf(trail[i][1]-a[1]) < 1.5f && d < best) { best = d; next = i; pending=k+1; tunnel = 1; }
            }
        }
        if (under) { left=1; clear=15; }
    }
    if (!left) return 0;
    if (!tunnel) { target[0]=a[0]; target[2]=a[2]; return 1; }
    while (pending) {
        float *q=trail[next];
        float d=hypotf(q[0]-a[0],q[2]-a[2]);
        if (d>6 || fabsf(q[1]-a[1])>2) {
            tunnel=check=clear=0;
            target[0]=a[0]; target[2]=a[2];
            return 1;
        }
        if (d>.012f) break;
        next=(next+1)%TRAIL_MAX;
        --pending;
    }
    const float *goal=pending ? trail[next] : p;
    target[0]=goal[0]; target[2]=goal[2];
    const float *prev=a;
    for (unsigned k=0;k<=pending;k++) {
        const float *q=k==pending ? p : trail[(next+k)%TRAIL_MAX];
        low_remaining+=hypotf(q[0]-prev[0],q[2]-prev[2]);
        prev=q;
    }
    if (crouch || low_remaining>2.2f || roof_footprint(a,1.85f) || roof_footprint(goal,1.85f)) clear=15;
    else if (!(clear=tick_down(clear))) { left=tunnel=0; return 0; }
    return 1;
}
#endif

#if defined(TOTK_GAME_V143)
static KEEP int melee_ff;
static int melee_friendly(void) { return melee_ff > 0 || (!melee_ff && lonk_kind == LONK_DUEL); }
static KEEP uintptr_t melee_weapon;
static KEEP int melee_gait;
static KEEP struct {
    uintptr_t sensor, body;
    unsigned layer, disabled;
    int mood, friendly;
    uint64_t start;
    float clock;
} melee;
static KEEP uint32_t melee_weapon_id;
static unsigned melee_contacts;

static void melee_forget_weapon(void) {
    melee_weapon = 0;
    melee_weapon_id = 0;
}

static int melee_life(uintptr_t actor) {
    uintptr_t table = actor ? read_ptr(actor + 0x228) : 0;
    uintptr_t life = table ? read_ptr(table + 0x2f8) : 0;
    uintptr_t gauge = life ? read_ptr(life + 0x1830) : 0;
    int value;
    return gauge && read_mem(gauge + 8, &value, sizeof value) ? value : -1;
}

/* Half-open ranges in 30 Hz animation frames. Landing belongs to the
   preceding jump, so it must not mint a second attack ID. */
static int melee_window(int g, float t) {
    switch (g) {
    case GAIT_SWING: return t >= 2 && t < 13;
    case GAIT_CUT1: return t >= 1 && t < 10;
    case GAIT_CUT2: return t >= 2 && t < 11;
    case GAIT_CUT3: return t >= 2 && t < 12;
    case GAIT_FINISH: return t >= 4 && t < 16;
    case GAIT_DASH_CUT: return t >= 3 && t < 14;
    case GAIT_JUMP_CUT: return t >= 9 && t < 20;
    case GAIT_SPIN: case GAIT_SPIN_L: return t >= 2 && t < 17;
    case GAIT_HEAVY_SPIN: return t >= 1 && t < 16;
    case GAIT_HEAVY_SLAM: return t >= 8 && t < 22;
    case GAIT_HEAVY_CUT: return t >= 4 && t < 17;
    case GAIT_HEAVY_FINISH: return t >= 6 && t < 21;
    case GAIT_HEAVY_DASH: return t >= 4 && t < 16;
    case GAIT_HEAVY_JUMP: return t >= 15 && t < 25;
    default: return 0;
    }
}

/* The menu twin has a separate weapon. Its Atk body normally stays masked
   even after SensorHit starts. Queue the native filter change and mirror
   the weapon transform until first contact or the end of the strike. */
static int weapon_rotation_valid(const float r[9]) {
    for (int i = 0; i < 9; ++i)
        if (!isfinite(r[i]) || fabsf(r[i]) > 1.01f) return 0;
    return 1;
}
static void melee_update(uintptr_t player, uint64_t frame) {
    static const uint32_t stop_sig[] = {0xa9bc7bfd,0xf9000bf7,0xa90257f6,0xa9034ff4,0x910003fd};
    static const uint32_t body_sig[] = {0xd10183ff,0xa9017bfd,0xa90267fa,0xa9035ff8,0xa90457f6};
    static const uint32_t layer_sig[] = {0xd10103ff,0xa9017bfd,0xa90257f6,0xa9034ff4,0x910043fd};
    static const uint32_t mask_sig[] = {0xa9bb7bfd,0xf9000bf9,0xa9025ff8,0xa90357f6,0xa9044ff4};
    static const uint32_t move_sig[] = {0xa9bc7bfd,0xf9000bfc,0x910003fd,0xa90257f6,0xa9034ff4};
    static const uint32_t on_sig[] = {0xd101c3ff,0xa9017bfd,0xf90013fb,0xa90367fa,0xa9045ff8};
    static const uint32_t enable_sig[] = {0xa9bd7bfd,0xf9000bf5,0xa9024ff4,0x910003fd,0x9101e013};
    int g = lonk_gait, ff = melee_friendly();
    int swing = (g == GAIT_SWING && lonk_sparring) || (g >= GAIT_CUT1 && g <= GAIT_CUT_LAND) ||
                g == GAIT_SPIN || g == GAIT_SPIN_L || (g >= GAIT_HEAVY_SPIN && g <= GAIT_HEAVY_LAND);
    float clock = -1;
    melee_contacts = 0;
    /* Keep a consumed swing latched through pause and equipment changes.
       Only a new animation or a loop wrap can issue another attack ID. */
    /* A small correction step can put idle/run between two samples of
       the same spar pass. Stop the sensor but retain the consumed ID. */
    int correcting = lonk_kind == LONK_SPAR && melee_gait == GAIT_SWING && g <= GAIT_DASH;
    if ((!swing || g != melee_gait) && !correcting) melee_gait = 0;
    int window = !rival_quiet() && swing && player && stalk_left && !lonk_paused && lonk_twin && lonk_armed &&
                 !test_impact && !test_combo && !lonk_fake_enemy && lonk_pose < 0 && lonk_body &&
                 read_mem(lonk_body + 0x1ec, &clock, sizeof clock) && isfinite(clock);
    /* Spar loops can restart without resetting the body clock. Use the
       normalized strike phase there (21 animation frames per pass). */
    if (window && g == GAIT_SWING) {
        float phase;
        window = read_mem(lonk_body + 0x1e0, &phase, sizeof phase) && phase >= 0 && phase <= 1;
        if (window) clock = phase * 21;
    }
    if (window) {
        if (clock < melee.clock - .5f && g < GAIT_HEAVY_SPIN) melee_gait = 0;
        melee.clock = clock;
        window = melee_window(g, clock);
    }
    if (!melee_weapon && (!window || melee_gait)) return;

    uintptr_t (*body)(uintptr_t,unsigned) = game_fn(0x28d400,body_sig,5);
    void (*stop)(uintptr_t,unsigned) = game_fn(0x2833dc,stop_sig,5);
    void (*layer)(uintptr_t,unsigned,unsigned) = game_fn(0x1bf372c,layer_sig,5);
    void (*disable)(uintptr_t,unsigned) = game_fn(0x3cd100,mask_sig,5);
    void (*move)(uintptr_t,const float *) = game_fn(0x25a450,move_sig,5);
    void (*enable)(uintptr_t,unsigned) = game_fn(0x283560,enable_sig,5);
    void (*prep)(uintptr_t,void*,int) = game_fn(0x1b68da4,stop_sig,5);
    void (*on)(uintptr_t,void*) = game_fn(0x1bf327c,on_sig,5);
    if (!body || !stop || !layer || !disable) return;
    uintptr_t owner = 0;
    for (unsigned i = 0; i < stalker_count; i++)
        if (is_lonk_name(stalkers[i].name)) owner = stalkers[i].actor;
    uintptr_t eu = owner ? pouch_eu(owner) : 0, pe = player ? pouch_eu(player) : 0;
    uintptr_t current = eu && pe && eu != pe ? eu_link_actor(eu,0) : 0;
    uintptr_t w = melee_weapon ? melee_weapon : current;
    /* A broken weapon's address can be reused before the strike ends.
       Never restore filters through a recycled or retiring actor. */
    uint32_t wid, state;
    if (!w || !read_mem(w + 0x10, &wid, sizeof wid) || !wid ||
        (melee_weapon && wid != melee_weapon_id) ||
        !read_mem(w + 0x24, &state, sizeof state) || state != 4) {
        melee_forget_weapon();
        return;
    }
    uintptr_t c = read_ptr(w + 0x228);
    uintptr_t sh = c ? read_ptr(c + 0x428) : 0, wc = c ? read_ptr(c + 0x508) : 0;
    if (!sh || !wc || (pe && w == eu_link_actor(pe,0)) ||
        read_ptr(sh + 0x18) != w || read_ptr(wc + 0x18) != w ||
        read_ptr(wc) != survey_main + 0x367f250 || read_ptr(sh) != survey_main + 0x367c398 ||
        !read_ptr(sh + 0x68) || (melee_weapon && sh != melee.sensor)) {
        melee_forget_weapon();
        return;
    }
    uintptr_t rb = body(sh,0);
    if (!rb || (melee_weapon && rb != melee.body)) { melee_forget_weapon(); return; }
    float r[9], p[3];
    int valid = window && w == current && move && enable && prep && on &&
                read_mem(w + ACTOR_ROT,r,sizeof r) && weapon_rotation_valid(r) &&
                read_mem(w + ACTOR_POS,p,sizeof p) && valid_xyz(p);
    if (melee_weapon) {
        uintptr_t coll = read_ptr(rb + 0x150);
        if (coll) melee_contacts = (unsigned)read_ptr(coll + 8);
        /* A prop or ground overlap can precede the actual hit. Retain one
           native attack ID for the entire PvE window, including spins. */
        int sweep=coop_active || (!melee.friendly && (g==GAIT_SPIN || g==GAIT_SPIN_L || g==GAIT_HEAVY_SPIN));
        int consumed = melee_contacts && !sweep && !(melee.mood == LONK_DUEL && melee.friendly);
        if (!valid || consumed || melee_gait != g || melee.mood != lonk_kind ||
            melee.friendly != ff || frame - melee.start >= 30) {
            stop(sh,0);
            if (melee.friendly) layer(sh,0,melee.layer);
            disable(rb,melee.disabled);
            melee_forget_weapon();
            return;
        }
    }
    if (!valid) return;
    float m[12] = {r[0],r[1],r[2],p[0],r[3],r[4],r[5],p[1],r[6],r[7],r[8],p[2]};
    move(rb,m);
    if (melee_weapon) {
        /* PouchPlayer can put Atk back to sleep after one physics step. */
        enable(rb,1);
        return;
    }
    uintptr_t filter = read_ptr(rb + 0x148);
    unsigned original = filter ? read_ptr(filter + 8) & 63 : 0;
    /* Fail closed if this is not the standard player weapon Atk layer. */
    if (original != 9) return;
    melee.layer = original;
    melee.disabled = (read_ptr(rb + 0x68) >> 11) & 1;
    melee.sensor = sh;
    melee.body = rb;
    melee.mood = lonk_kind;
    melee.friendly = ff;
    melee.start = frame;
    /* Weapon attack defaults. Let the native builder supply power and ID.
       Leave the one-frame auto-off flag at zero. */
    uint32_t arg[82] __attribute__((aligned(16))) = {2,32};
    arg[9] = 0x3f800000; arg[11] = 1; arg[13] = UINT32_MAX; arg[15] = 0x7fc00000;
    for (int i = 18; i < 76; i++) arg[i] = 0xbf800000;
    prep(wc,arg,0);
    arg[6] |= 1;
    on(sh,arg);
    if (ff) layer(sh,0,14);   /* includes PlayerTgt */
    disable(rb,0);
    melee_weapon = w;
    melee_weapon_id = wid;
    melee_gait = g;
}
#endif

#if defined(TOTK_GAME_V143)
#ifdef KEEP_REG
KEEP_REG(melee_ff); KEEP_REG(melee_weapon); KEEP_REG(melee_gait);
KEEP_REG(melee); KEEP_REG(melee_weapon_id);
#endif

/* ELink uses the first of two handles. Mode zero never emits sound.
   Only the native stop routine resolves retained handles on cancellation. */
typedef struct { int8_t pool; uint8_t pad; int16_t slot; uint32_t generation; } VfxHandle;
_Static_assert(sizeof(VfxHandle) == 8, "XLink handle");
/* Slot zero follows the weapon. The remaining slots hold either a spin
   or the ring, dust and flash from one floor contact. */
enum { VFX_TRAIL = 1, VFX_BURST = 2 };
static KEEP struct {
    VfxHandle handles[4];
    unsigned active, teleports;
    uintptr_t owner, weapon;
    uint32_t owner_id, weapon_id;
    int gait, fired;
    float clock;
    uint64_t frame;
} vfx;

/* A separate handle, never a fifth member of the weapon/ground mask.
   Observe native attachment activity by default. Only opt in after
   checking the promoted part on the current game build. */
static KEEP struct {
    VfxHandle handle;
    uintptr_t part;
    uint32_t key;
    int enabled,owned,kind,consumed,native;
    uint64_t observed;
} element;
static const char *element_status="idle";
static const char *const element_key[]={"none","ScraBuild_Fire","ScraBuild_Ice","ScraBuild_Electric"};

/* Handles survive a plugin reload, native entry points never do. */
static int vfx_loaded;
static struct {
    bool (*valid)(const VfxHandle *,uint32_t);
    void (*sleep_user)(uintptr_t, unsigned, int);
    void (*emit)(uintptr_t, const char **, VfxHandle *, int);
    void (*position)(VfxHandle *, const float *);
    uintptr_t (*data)(VfxHandle *);
    void (*link)(uintptr_t, uintptr_t, int);
    void (*stop)(VfxHandle *);
    void (*up)(float *,const float *,const float *);
    void (*matrix)(VfxHandle *,const float *);
} fx;

static int vfx_ready(void) {
    static int checked;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(checked);
#endif
    if (!checked) {
        checked = 1;
        fx.valid=game_fn(0x481914,(uint32_t[]){0x350002c1,0x79800408,0xb100051f,0x54000061,0x2a1f03e0},5);
        fx.sleep_user = game_fn(0x2eaf8c,(uint32_t[]){0xa9ba7bfd,0xa9016ffc,0xa90267fa,0xa9035ff8,0xa90457f6},5);
        fx.emit = game_fn(0x6d24a4,(uint32_t[]){0xa9bd7bfd,0xa90157f6,0xa9024ff4,0x910003fd,0xaa0303f6},5);
        fx.position = game_fn(0x6d25f4,(uint32_t[]){0x79800408,0xb100051f,0x54000380,0xb0019469,0xb001946b},5);
        fx.data = game_fn(0x1c1d84c,(uint32_t[]){0x79800408,0xb100051f,0x54000061,0xaa1f03e0,0xd65f03c0},5);
        fx.link = game_fn(0x155ec,(uint32_t[]){0x39405008,0x340010e8,0xa9bc7bfd,0xf9000bf7,0xa90257f6},5);
        fx.stop = game_fn(0xc89fb4,(uint32_t[]){0x79800408,0xb100051f,0x54000041,0xd65f03c0,0xd00166a9},5);
        fx.up = game_fn(0x18d9764,(uint32_t[]){0xd10143ff,0xa9027bfd,0xf9001bf5,0xa9044ff4,0x910083fd},5);
        fx.matrix = game_fn(0x18d91ac,(uint32_t[]){0x79800408,0xb100051f,0x540003c0,0xd0010429,0xd001042b},5);
    }
    return fx.emit && fx.position && fx.data && fx.link && fx.stop && fx.up && fx.matrix;
}

static uintptr_t vfx_xlink(uintptr_t actor, uintptr_t *user) {
    uintptr_t t = actor ? read_ptr(actor+0x228) : 0;
    uintptr_t x = t ? read_ptr(t+0x68) : 0;
    if (!x || read_ptr(x) != survey_main+0x3956b78 || read_ptr(x+0x10) != actor) return 0;
    uintptr_t u = read_ptr(x+0x70);
    if (!u || read_ptr(u) != survey_main+0x3917e88) return 0;
    if (user) *user = u;
    return x;
}

static void element_stop(void) {
    if (element.owned) fx.stop(&element.handle);
    element.owned=0;
    element.observed=0;
}
static void vfx_stop(unsigned mask) {
    if (mask & VFX_TRAIL) {
        if (element.owned) element_status="stopped";
        element_stop();
    }
    for (unsigned i=0; i<4; i++) {
        unsigned bit = 1u<<i;
        if (!(mask & vfx.active & bit)) continue;
        fx.stop(&vfx.handles[i]);
        vfx.active &= ~bit;
    }
}

static int vfx_handle(uintptr_t x,const char *key,VfxHandle *out) {
    if (!x) return 0;
    VfxHandle pair[2] = {{-1,0,-1,0},{-1,0,-1,0}};
    fx.emit(x,&key,pair,0);
    if (pair[0].pool != 0 || pair[0].slot < 0) return 0;
    *out=pair[0];
    return 1;
}
static int vfx_emit(uintptr_t x, const char *key, unsigned i) {
    if (i>=4 || !vfx_handle(x,key,&vfx.handles[i])) return 0;
    vfx.active |= 1u<<i;
    return 1;
}

static int vfx_window(int g, float t) {
    switch (g) {
    case GAIT_SWING: case GAIT_CUT1: case GAIT_CUT2: return t < 5;
    case GAIT_CUT3: return t < 4;
    case GAIT_FINISH: return lonk_arm_blunt ? t >= 10 && t < 17 : t >= 8 && t < 15;
    case GAIT_DASH_CUT: return t < 8;
    case GAIT_JUMP_CUT: return t >= 12 && t < 35;
    case GAIT_CUT_LAND: case GAIT_HEAVY_LAND: return t < 3;
    case GAIT_HEAVY_CUT: return t >= 15 && t < 22;
    case GAIT_HEAVY_FINISH: return t >= 10 && t < 20;
    case GAIT_HEAVY_DASH: case GAIT_HEAVY_SLAM: return t < 15;
    case GAIT_HEAVY_JUMP: return t >= 17 && t < 39;
    case GAIT_HEAVY_DROP: return t < 24;
    default: return 0;
    }
}

static int vfx_impact(uintptr_t owner, uintptr_t w, const float p[3]) {
    float r[9], feet[3], hit[3], n[3], m[12];
    if (!read_mem(owner+ACTOR_POS,feet,sizeof feet) || !valid_xyz(feet) ||
        !read_mem(w+ACTOR_ROT,r,sizeof r)) return 0;
    float reach = !strcmp(lonk_arm_kind,"Lsword") ? 1.55f : 1.05f;
    /* A clip window alone can fire overhead. Require both a low blade
       tip and walkable terrain directly below its measured position. */
    float x = p[0]+reach*r[2], y = p[1]+reach*r[5], z = p[2]+reach*r[8];
    if (lonk_air || !isfinite(y) || fabsf(y-feet[1]) > .5f) return 0;
    if (!isfinite(x) || !isfinite(z) || hypotf(x-feet[0],z-feet[2]) > 3 ||
        !ray_cast((float[]){x,feet[1]+.75f,z},(float[]){x,feet[1]-.75f,z},hit,n) ||
        !walkable_n(n) || !valid_xyz(hit) || fabsf(y-hit[1])>.55f) return 0;
    float len = sqrtf(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);
    if (!isfinite(len) || len < .001f) return 0;
    for (unsigned k=0;k<3;k++) n[k] /= len;
    fx.up(m,n,hit);
    static const char *const keys[] = {"大_衝撃波","大_煙","大_火花とヒット"};
    uintptr_t xlink = vfx_xlink(owner,NULL);
    if (!xlink) return 0;
    for (unsigned i=0;i<3;i++)
        if (vfx_emit(xlink,keys[i],i+1)) fx.matrix(&vfx.handles[i+1],m);
    return 1;
}

static void vfx_trail(uintptr_t owner, uintptr_t w, const float p[3]) {
    uintptr_t components = read_ptr(owner+0x228);
    uintptr_t blur = components ? read_ptr(components+0x4a8) : 0;
    if (!blur || !read_ptr(components+0x218) || !read_ptr(blur+0xc0)) return;

    uintptr_t u = 0, x = vfx_xlink(w,&u);
    uint32_t flags, mask;
    if (!x || !u || !read_mem(u+0x18,&flags,4) || !read_mem(u+0x1c,&mask,4)) return;
    /* A freshly equipped weapon can still be asleep with no outstanding
       sleep request. Cycle our bit only when no other system owns one. */
    if ((flags & 16) || mask) return;
    if (flags & 8) {
        if (!fx.sleep_user || !read_ptr(u+0x30)) return;
        fx.sleep_user(u,1,1);
        fx.sleep_user(u,1,0);
    }
    if (!vfx_emit(x,"Blur_Default",0)) return;
    fx.position(vfx.handles,p);
    uintptr_t data = fx.data(vfx.handles);
    if (data) fx.link(data+8,owner,0);
    else vfx_stop(VFX_TRAIL);
}

static int dragon_kind(const char *name) {
    static const char *const names[][5]={
        {"Item_Enemy_38","Item_Enemy_39","Item_Enemy_47","Item_Enemy_211","Item_Enemy_228"},
        {"Item_Enemy_49","Item_Enemy_50","Item_Enemy_51","Item_Enemy_212","Item_Enemy_229"},
        {"Item_Enemy_53","Item_Enemy_54","Item_Enemy_55","Item_Enemy_213","Item_Enemy_230"}
    };
    for (int i=0;i<3;i++) for (int j=0;j<5;j++) if (!strcmp(name,names[i][j])) return i+1;
    return 0;
}
static void element_update(uintptr_t owner,uintptr_t eu,uintptr_t pe,uintptr_t blade,uint64_t frame) {
    int kind=dragon_kind(twin_items[0].copied.part);
    uintptr_t attachment=0;
    uint32_t key=0;
    uintptr_t part=kind ? fuse_blade(owner,eu,pe,blade,&attachment,&key) : 0;
    element.native=0;
    if (part!=element.part || key!=element.key || kind!=element.kind) {
        element_stop();
        element.part=part; element.key=key; element.kind=kind;
    }
    element_status=kind ? "unverified" : "ordinary";
    if (!part) goto skip;
    uintptr_t table=read_ptr(blade+0x228), state=table ? read_ptr(table+0x208) : 0;
    uint16_t bits;
    static const unsigned flags[]={0,1,4,2};
    element_status="inactive";
    if (!state || read_ptr(state+0x18)!=blade || !read_mem(state+0x500,&bits,2) ||
        !(bits&flags[kind])) goto skip;
    VfxHandle pair[2];
    element_status="unknown";
    if (!fx.valid || !read_mem(attachment+0x4e8+16*(kind-1),pair,sizeof pair)) goto skip;
    if (pair[0].slot>=0) {
        if (pair[0].pool==0 && pair[0].generation && fx.valid(pair,0)) {
            element.native=element.consumed=1;
            element_status="native";
        }
        goto skip;
    }
    if (pair[0].slot!=-1 || pair[0].pool!=-1) goto skip;
    uintptr_t user=0,x=vfx_xlink(part,&user);
    uint32_t sleep,mask;
    element_status="asleep";
    if (!x || !read_mem(user+0x18,&sleep,4) || !read_mem(user+0x1c,&mask,4) ||
        (sleep&0x18) || mask) goto skip;
    if (!element.enabled) { element_status="missing"; goto skip; }
    if (element.owned) { element_status="owned"; return; }
    if (element.consumed) { element_status="spent"; return; }
    if (!element.observed) { element.observed=frame; element_status="observing"; return; }
    element.consumed=1;
    element.owned=vfx_handle(x,element_key[kind],&element.handle);
    element_status=element.owned ? "owned" : "failed";
    return;
skip:
    element_stop();
}
static void vfx_update(uintptr_t player, uint64_t frame) {
    if (!vfx_ready()) {
        if (fx.stop) vfx_stop(~0u);
        return;
    }
    if (!vfx_loaded) {
        vfx_loaded = 1;
        vfx_stop(~0u);
    }
    int g = lonk_gait;
    int attack = (g == GAIT_SWING && lonk_sparring) || (g >= GAIT_CUT1 && g <= GAIT_CUT_LAND) ||
                 g == GAIT_SPIN || g == GAIT_SPIN_L || (g >= GAIT_HEAVY_SPIN && g <= GAIT_HEAVY_LAND);
    float t;
    if (!attack) vfx.gait = 0;
    if (!player || !stalk_left || !lonk_twin || lonk_paused || !lonk_armed || lonk_bow ||
        !lonk_body || lonk_pose >= 0 || !attack ||
        (strcmp(lonk_arm_kind,"Sword") && strcmp(lonk_arm_kind,"Lsword") && strcmp(lonk_arm_kind,"Spear")) ||
        !read_mem(lonk_body+0x1ec,&t,sizeof t) || !isfinite(t) || t < 0) goto cancel;
    if (g == GAIT_SWING) {
        if (!read_mem(lonk_body+0x1e0,&t,sizeof t) || !(t >= 0 && t <= 1)) goto cancel;
        t *= 21;
    }
    uintptr_t owner=0;
    for (unsigned i=0; i<stalker_count; i++)
        if (is_lonk_name(stalkers[i].name)) owner=stalkers[i].actor;
    if (!owner || owner == player) goto cancel;
    uintptr_t eu = pouch_eu(owner), pe = pouch_eu(player);
    uintptr_t w = eu && pe && eu != pe ? eu_link_actor(eu,0) : 0;
    uintptr_t c = w ? read_ptr(w+0x228) : 0, wc = c ? read_ptr(c+0x508) : 0;
    uint32_t oid, wid, state;
    float p[3];
    if (!wc || w == player || w == owner || w == eu_link_actor(pe,0) || read_ptr(wc) != survey_main+0x367f250 ||
        read_ptr(wc+0x18) != w || !read_mem(w+0x24,&state,4) || state != 4 ||
        !read_mem(owner+0x10,&oid,4) || !read_mem(w+0x10,&wid,4) ||
        !read_mem(w+ACTOR_POS,p,sizeof p) || !valid_xyz(p)) goto cancel;
    if (owner != vfx.owner || w != vfx.weapon || oid != vfx.owner_id || wid != vfx.weapon_id ||
        frame != vfx.frame+1 || lonk_teleports != vfx.teleports) {
        vfx_stop(~0u);
        vfx.owner=owner; vfx.weapon=w; vfx.owner_id=oid; vfx.weapon_id=wid;
        vfx.teleports=lonk_teleports;
    }
    if (g != vfx.gait || t < vfx.clock-.5f) {
        vfx_stop(~0u);
        vfx.gait=g; vfx.fired=0; element.consumed=0;
    }
    vfx.clock=t; vfx.frame=frame;
    if (!vfx_window(g,t)) vfx_stop(VFX_TRAIL);
    else if (!(vfx.fired & VFX_TRAIL)) {
        vfx.fired |= VFX_TRAIL;
        vfx_trail(owner,w,p);
    }
    if (vfx_window(g,t)) element_update(owner,eu,pe,w,frame);
    if (!(vfx.fired & VFX_BURST) && (g==GAIT_SPIN || g==GAIT_SPIN_L) && t>=1 && t<7) {
        vfx.fired |= VFX_BURST;
        vfx_emit(vfx_xlink(owner,NULL),g==GAIT_SPIN ? "Kaitengiri_1" : "Kaitengiri_1_L",1);
    }
    if (!(vfx.fired & VFX_BURST) && ((g==GAIT_HEAVY_SLAM && t>=13 && t<18) ||
        ((g==GAIT_HEAVY_LAND || g==GAIT_CUT_LAND) && t>=1 && t<6))) {
        if (vfx_impact(owner,w,p)) vfx.fired |= VFX_BURST;
    }
    return;
cancel:
    /* Retain the consumed pass through pauses, gear changes and reloads.
       Only leaving the attack or wrapping the clip rearms it. */
    vfx_stop(~0u);
}
#endif

#if defined(TOTK_GAME_V143)
/* SLink owns the second half of a mode-one result. Keep handles, never
   resolved event addresses or pointers into a previous plugin image. */
typedef struct { VfxHandle effect, sound; } SoundPair;
_Static_assert(sizeof(SoundPair)==16 && offsetof(SoundPair,sound)==8, "SLink pair");
enum { S_SWING, S_BOW, S_VOICE, S_COUNT };
typedef struct {
    SoundPair pair;
    uintptr_t manager, pool, user, actor, model;
    uint32_t id;
    unsigned left;
} SoundSlot;
static KEEP struct {
    SoundSlot slots[S_COUNT];
    unsigned cooldown[S_COUNT], teleports, starts, positions, stops, ended;
    uint64_t frame;
    int mute, gait, swung, air, aiming;
    float clock;
} sfx;

/* Player and M_Col_Static are resident. GuardJust (650) uses the same
   metal clang as a block (651), pitched up in the overlay. */
enum { BANK_PLAYER=1, BANK_REACTION=2, BANK_MCOL=4 };
enum { S_JUST=650, S_GUARD, S_ARROW_GUARD, S_SWIM, S_CALL, S_SCRAPE, S_HOP,
       S_METAL, S_WOOD, S_STONE, S_END };
typedef struct {
    const char *key;
    unsigned id, bank, duration, cooldown, priority;
} SoundSpec;
static const SoundSpec sound_specs[]={
    {"GuardJust",S_JUST,BANK_MCOL,110,12,7},
    {"ガード",S_GUARD,BANK_MCOL,60,10,6},
    {"ガード(矢)_00",S_ARROW_GUARD,BANK_MCOL,60,8,5},
    {"Swim_Start",S_SWIM,BANK_PLAYER,110,30,4},
    {"ComeHere",S_CALL,BANK_PLAYER,90,90,3},
    {"SurfBrake_01",S_SCRAPE,BANK_PLAYER,30,12,1},
    {"SurfJumpAttack",S_HOP,BANK_PLAYER,60,15,4},
    {"SurfLand_Shield_Metal",S_METAL,BANK_MCOL,60,12,4},
    {"SurfLand_Shield_Wood",S_WOOD,BANK_MCOL,60,12,4},
    {"SurfLand_Shield_Stone",S_STONE,BANK_MCOL,60,12,4}
};
typedef struct { unsigned cd, req, starts, stops, busy, bank; } SoundStats;
static struct {
    SoundStats stats[S_END-S_JUST];
    uint64_t frame, scrape_frame;
    unsigned cue, active, whistle_wait, bank_mask, calls;
} sfx_ext={.bank_mask=BANK_PLAYER|BANK_MCOL};
static const SoundSpec *sound_spec(unsigned id) {
    return id>=S_JUST && id<S_END ? &sound_specs[id-S_JUST] : NULL;
}
static const SoundSpec *sound_lookup(const char *key) {
    if (key) for (unsigned i=0;i<S_END-S_JUST;i++)
        if (!strcmp(key,sound_specs[i].key)) return &sound_specs[i];
    return NULL;
}
static void sound_cue(unsigned id,uint64_t frame) {
    const SoundSpec *spec=sound_spec(id);
    if (!spec || sfx.mute) return;
    SoundStats *stats=&sfx_ext.stats[id-S_JUST];
    if (stats->cd) return;
    ++stats->req;
    if (!(sfx_ext.bank_mask & spec->bank)) { ++stats->bank; return; }
    const SoundSpec *pending=sound_spec(sfx_ext.cue);
    if (pending && sfx_ext.frame==frame && pending->priority>=spec->priority) { ++stats->busy; return; }
    sfx_ext.frame=frame;
    sfx_ext.cue=id;
}
static void sound_reply(int accepted) {
    sfx_ext.whistle_wait=accepted && !sfx.mute ? 15 : 0;
}
static unsigned sound_landing(uintptr_t shield) {
    const TwinWatch *watch=&twin_items[2];
    if (!shield || !watch->seeded || watch->waiting || watch->manual ||
        !watch->copied.detail || watch->copied.part[0]) return 0;
    uintptr_t t=read_ptr(shield+0x228), x=t ? read_ptr(t+0x68) : 0;
    uintptr_t u=x ? read_ptr(x+0x78) : 0, d=u ? read_ptr(u+0x58) : 0;
    char name[64];
    if (!d || read_ptr(x)!=survey_main+0x3956b78 || read_ptr(x+0x10)!=shield ||
        read_ptr(u)!=survey_main+0x3918138 || !pouch_string(read_ptr(d+0x10),name)) return 0;
    if (!strcmp(name,"Weapon_Shield_Metal")) return S_METAL;
    if (!strcmp(name,"Weapon_Shield_Wood")) return S_WOOD;
    /* These numbered SLink users have stone Phive bodies in v143. */
    if (!strcmp(name,"Weapon_Shield_101") || !strcmp(name,"Weapon_Shield_102") ||
        !strcmp(name,"Weapon_Shield_103")) return S_STONE;
    return 0;
}
static void sound_board(uint64_t frame,int pose,int launch,int event,float speed) {
    if (surf.forced>=BOARD_ON || pose==BOARD_ON || pose==BOARD_MOVING || pose==BOARD_HIT || pose==BOARD_OFF) return;
    if (launch || event==BOARD_JUMP) sound_cue(S_HOP,frame);
    if (event==BOARD_LAND) sound_cue(sound_landing(surf.shield),frame);
    float threshold=sfx_ext.active==S_SCRAPE ? 1.5f : pose==BOARD_BRAKE ? 2.f : 3.f;
    if (!surf.airborne && speed>=threshold) sfx_ext.scrape_frame=frame;
}
static struct {
    void (*emit)(uintptr_t,const char **,SoundPair *,uint32_t);
    bool (*valid)(const SoundPair *,uint32_t);
    void (*position)(VfxHandle *,const float *);
    void (*stop)(VfxHandle *,int32_t);
    uintptr_t (*model)(uintptr_t);
    bool (*drawn)(uintptr_t,uint32_t);
} sound;
static int sound_ready(void) {
    static int checked;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(checked);
#endif
    if (!checked) {
        checked=1;
        sound.emit=game_fn(0x6d24a4,(uint32_t[]){0xa9bd7bfd,0xa90157f6,0xa9024ff4,0x910003fd,0xaa0303f6},5);
        sound.valid=game_fn(0x481914,(uint32_t[]){0x350002c1,0x79800408,0xb100051f,0x54000061,0x2a1f03e0},5);
        sound.position=game_fn(0x2b859c,(uint32_t[]){0x79800408,0xb100051f,0x54000340,0xf001b529,0xf001b52b},5);
        sound.stop=game_fn(0xab5b6c,(uint32_t[]){0xd10143ff,0xa9017bfd,0xa9025ff8,0xa90357f6,0xa9044ff4},5);
        sound.model=game_fn(0xba8854,(uint32_t[]){0xf9411408,0xb4000168,0xf9400500,0xb4000100,0xf9400008},5);
        sound.drawn=game_fn(0x3e322c,(uint32_t[]){0xd101c3ff,0xa9017bfd,0xf90013fb,0xa90367fa,0xa9045ff8},5);
    }
    return sound.emit && sound.valid && sound.position && sound.stop && sound.model && sound.drawn;
}

static unsigned sound_pool(uintptr_t manager, uintptr_t pool) {
    uint32_t count, stride;
    uint8_t ready;
    if (!manager || !pool || read_ptr(survey_main+0x3acf090)!=manager ||
        !read_mem(manager+0x8c,&ready,1) || !ready || !read_mem(manager+0x2c,&count,4) ||
        count>32768 || read_ptr(survey_main+0x3acf108)!=pool ||
        !read_mem(survey_main+0x3acf118,&stride,4) || stride!=0x110 ||
        pool>UINTPTR_MAX-count*stride) return 0;
    return count;
}
static int sound_owned(const SoundSlot *s) {
    VfxHandle h=s->pair.sound;
    if (!s->user || s->pair.effect.slot!=-1 || h.pool!=1 || h.slot<0 || !h.generation ||
        (unsigned)h.slot>=sound_pool(s->manager,s->pool)) return 0;
    uintptr_t event=s->pool+0x110*h.slot;
    uint32_t gen;
    return read_mem(event+0x20,&gen,4) && gen==h.generation &&
           read_ptr(event+0x28)==s->user && sound.valid(&s->pair,1);
}

/* Resolve only unique, non-reusing calls in the current bank. */
static int sound_key(uintptr_t u, int kind, const char *key) {
    char name[64];
    uint32_t flags, bank, n;
    uint8_t ready;
    uintptr_t d=read_ptr(u+0x58), r=d ? read_ptr(d+0x18) : 0;
    if (!r || !pouch_string(read_ptr(d+0x10),name) || !read_mem(u+0x18,&flags,4) ||
        (flags&0x80a) || !read_mem(r+0x18,&bank,4)) return 0;
    uintptr_t b=read_ptr(r+0x20+(bank==1 ? 8 : 0)), info=b ? read_ptr(b+8) : 0;
    if (!info || !read_mem(b+0xb0,&ready,1) || !ready || !read_mem(info+8,&n,4)) return 0;
    const SoundSpec *spec=NULL;
    if (kind==S_VOICE) {
        if (strcmp(name,"PauseMenuPlayer") || (n!=650 && n!=660)) return 0;
        spec=sound_lookup(key);
        if (spec ? n!=660 || !(sfx_ext.bank_mask & spec->bank) :
            strcmp(key,"PV405") && strcmp(key,"PV001")) return 0;
    } else if (kind==S_BOW) {
        if ((strcmp(name,"Weapon_Bow_Wood") || n!=43) && (strcmp(name,"Weapon_Bow_Metal") || n!=42)) return 0;
    } else {
        static const char *const users[]={"Weapon_Direct_Sword_Metal","Weapon_Direct_Sword_Wood",
            "Weapon_Direct_Sword_Stone","Weapon_Direct_Lsword_Metal","Weapon_Direct_Lsword_Wood","Weapon_Direct_Lsword_Stone"};
        unsigned i=0;
        while (i<6 && strcmp(name,users[i])) ++i;
        if (i==6 || n!=((i==0 || i==2) ? 271u : 267u)) return 0;
    }
    uintptr_t index=read_ptr(b+0x20), calls=read_ptr(b+0x28);
    if (!index || !calls) return 0;
    unsigned lo=0, hi=n;
    while (lo<hi) {
        unsigned mid=(lo+hi)/2;
        uint16_t id, bits;
        char text[128];
        if (!read_mem(index+2*mid,&id,2) || id>=n) return 0;
        uintptr_t call=calls+0x30*id;
        if (!read_mem(read_ptr(call),text,sizeof text) || !memchr(text,0,sizeof text)) return 0;
        int cmp=strcmp(text,key);
        if (cmp<0) lo=mid+1;
        else if (cmp>0) hi=mid;
        else {
            uint16_t matched_id=id;
            if (!read_mem(call+10,&bits,2) || (bits&8)) return 0;
            for (unsigned j=mid ? mid-1 : mid+1;j<n && j<=mid+1;j+=2) {
                if (!read_mem(index+2*j,&id,2) || id>=n ||
                    !read_mem(read_ptr(calls+0x30*id),text,sizeof text) ||
                    !memchr(text,0,sizeof text) || !strcmp(text,key)) return 0;
            }
            if (spec && matched_id!=spec->id) return 0;
            if (kind==S_VOICE && sfx_ext.calls!=n) {
                sfx_ext.calls=n;
                lonk_plat_log("[survey] sfx: PauseMenuPlayer calls=%u bank_mask=%u\n",n,sfx_ext.bank_mask);
            }
            return 1;
        }
    }
    return 0;
}

/* On action edges only. Leave authored AS/Skl playback alone, including
   the native one-hand bite. Never adopt or cancel those events. */
static int sound_busy(const SoundSlot *s, unsigned count, const SoundSlot *old) {
    int replacing=old->left && old->pool==s->pool && sound_owned(old);
    struct { uint8_t pad[32]; uint32_t gen, unused; uintptr_t user; uint8_t rest[224]; } events[32];
    _Static_assert(sizeof events[0]==0x110,"event stride");
    for (unsigned i=0;i<count;i+=32) {
        unsigned n=count-i<32 ? count-i : 32;
        if (!read_mem(s->pool+0x110*i,events,n*sizeof events[0])) return 1;
        for (unsigned j=0;j<n;j++) {
            if (!events[j].gen || events[j].user!=s->user) continue;
            if (replacing && (unsigned)old->pair.sound.slot==i+j && old->pair.sound.generation==events[j].gen) continue;
            return 1;
        }
    }
    return 0;
}
static void sound_clear(SoundSlot *s) {
    if (!s->left) return;
    if (s==&sfx.slots[S_VOICE] && sfx_ext.active) {
        ++sfx_ext.stats[sfx_ext.active-S_JUST].stops;
        sfx_ext.active=0;
    }
    if (sound_owned(s)) { sound.stop(&s->pair.sound,0); ++sfx.stops; }
    else ++sfx.ended;
    *s=(SoundSlot){0};
}
static int sound_visible(uintptr_t model, uintptr_t world) {
    uint32_t count, mask;
    uint16_t limit;
    uintptr_t array=model ? read_ptr(model+0x18) : 0;
    if (!array || !world || read_ptr(model+0x60)!=world || !read_mem(model+16,&count,4) ||
        !read_mem(model+0x248,&limit,2)) return 0;
    if (count>limit) count=limit;
    for (unsigned i=0;i<count && i<32;i++)
        if (read_mem(read_ptr(array+0x38*i)+8,&mask,4) && mask) return 1;
    return 0;
}
static void sound_tick(unsigned kind, uintptr_t player, uintptr_t owner, const char *key) {
    SoundSlot *s=&sfx.slots[kind];
    const SoundSpec *spec=kind==S_VOICE ? sound_lookup(key) : NULL;
    SoundStats *stats=spec ? &sfx_ext.stats[spec->id-S_JUST] : NULL;
    int probe=kind==S_VOICE && !sfx_ext.calls && !key;
    if (!probe && !s->left && (!key || (stats ? stats->cd : sfx.cooldown[kind]))) return;
    uintptr_t actor=owner, pm=sound.model(player), world=pm ? read_ptr(pm+0x60) : 0;
    uintptr_t model=owner && owner!=player ? sound.model(owner) : 0;
    if (model==pm || !sound_visible(model,world)) goto cancel;
    if (kind!=S_VOICE) {
        unsigned link=kind==S_BOW ? 3 : 0;
        uintptr_t eu=pouch_eu(owner), pe=pouch_eu(player);
        if (!lonk_twin || !eu || !pe || eu==pe || !sound.drawn(eu,link)) goto cancel;
        actor=eu_link_actor(eu,link);
        char name[ACTOR_NAME_CAP];
        if (!actor || actor==player || actor==owner || !actor_name_at(actor,name)) goto cancel;
        for (unsigned i=0;i<3;i++) if (actor==eu_link_actor(pe,(unsigned[]){0,3,4}[i])) goto cancel;
        if (kind==S_BOW) {
            if (strncmp(name,"Weapon_Bow_",11)) goto cancel;
        } else {
            uintptr_t wc=read_ptr(read_ptr(actor+0x228)+0x508);
            if ((strncmp(name,"Weapon_Sword_",13) && strncmp(name,"Weapon_Lsword_",14)) ||
                !wc || read_ptr(wc)!=survey_main+0x367f250 || read_ptr(wc+0x18)!=actor) goto cancel;
        }
        model=sound.model(actor);
        if (model==pm || !sound_visible(model,world)) goto cancel;
    }
    uintptr_t table=read_ptr(actor+0x228), x=table ? read_ptr(table+0x68) : 0;
    uintptr_t u=x ? read_ptr(x+0x78) : 0;
    uint32_t id, state;
    float p[3];
    if (!u || read_ptr(x)!=survey_main+0x3956b78 || read_ptr(x+0x10)!=actor ||
        read_ptr(u)!=survey_main+0x3918138 || !read_mem(actor+0x10,&id,4) || !id ||
        !read_mem(actor+0x24,&state,4) || state!=4 ||
        !read_mem(actor+ACTOR_POS,p,sizeof p) || !valid_xyz(p)) goto cancel;
    if (s->left && (actor!=s->actor || id!=s->id || u!=s->user || model!=s->model)) goto cancel;
    if (s->left && (lonk_ticks>=s->left || !sound_owned(s))) sound_clear(s);
    if (s->left) {
        s->left-=lonk_ticks;
        if (kind==S_VOICE) {
            const SoundSpec *active=sound_spec(sfx_ext.active);
            if (sfx_ext.active==S_SCRAPE) s->left=30;
            if (key && (active ? active->priority : 2)>(spec ? spec->priority : 2)) {
                if (stats) ++stats->busy;
                key=NULL;
            }
        }
    }
    float you[3];
    if (!read_mem(player+ACTOR_POS,you,sizeof you) || !valid_xyz(you) ||
        arrow_distance(you,p)>(kind==S_VOICE ? 8.f : 40.f)) goto cancel;
    /* On a quiet start validate the table without emitting a sound. */
    if (probe) sound_key(u,S_VOICE,"PV405");
    if (key && !(stats ? stats->cd : sfx.cooldown[kind])) {
        SoundSlot next={.pair={{-1,0,-1,0},{-1,0,-1,0}},.manager=read_ptr(survey_main+0x3acf090),
            .pool=read_ptr(survey_main+0x3acf108),.actor=actor,.id=id,.user=u,.model=model,.left=spec ? spec->duration : kind==S_VOICE ? 90 : 45};
        unsigned count=sound_pool(next.manager,next.pool);
        if (!count || !sound_key(u,kind,key) || sound_busy(&next,count,s) || read_ptr(x+0x78)!=u) {
            if (stats) { ++stats->busy; stats->cd=spec->cooldown; }
            goto position;
        }
        sound_clear(s);
        sound.emit(x,&key,&next.pair,1);
        if (!sound_owned(&next)) return;
        *s=next;
        ++sfx.starts;
        if (spec) {
            sfx_ext.active=spec->id;
            stats->cd=spec->cooldown;
            ++stats->starts;
        } else sfx.cooldown[kind]=kind==S_VOICE ? 180 : kind==S_BOW ? 3 : 9;
    }
position:
    if (!s->left || !sound_owned(s)) goto cancel;
    sound.position(&s->pair.sound,p);
    ++sfx.positions;
    return;
cancel:
    sound_clear(s);
}
static void sound_update(uintptr_t player, uint64_t frame) {
    static int loaded;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(loaded);
#endif
    if (!sound_ready()) return;
    int reset=!loaded || !player || !stalk_left || lonk_paused || sfx.mute || lonk_pose>=0 ||
        frame<sfx.frame || frame>sfx.frame+3 || lonk_teleports!=sfx.teleports;
    loaded=1;
    sfx.frame=frame; sfx.teleports=lonk_teleports;
    for (unsigned i=0;i<S_COUNT;i++) {
        if (reset) sound_clear(&sfx.slots[i]);
        if (!lonk_paused) sfx.cooldown[i]=tick_down(sfx.cooldown[i]);
    }
    int g=lonk_gait, aiming=g==GAIT_BOW_AIM || g==GAIT_BOW_AIR_AIM;
    const char *cue[S_COUNT]={0};
    if (lonk_air && !sfx.air && vy>0 && g==GAIT_JUMP) cue[S_VOICE]="PV405";
    sfx.air=lonk_air;
    /* Leave one callback for the bow's authored Draw before fallback. */
    if (shot_frame==frame && frame) {
        shot_frame=0;
        cue[S_BOW]="Release1";
        sfx.cooldown[S_BOW]=0;   /* a short draw must not swallow the shot */
    }
    else if (aiming && sfx.aiming==1 && lonk_bow) cue[S_BOW]="Draw";
    else if (!aiming && sfx.aiming) sound_clear(&sfx.slots[S_BOW]);
    sfx.aiming=aiming ? (sfx.aiming ? 2 : 1) : 0;
    if (g!=sfx.gait || (vfx.gait==g && vfx.clock<sfx.clock-.5f)) sfx.swung=0;
    sfx.gait=g; sfx.clock=vfx.clock;
    if (!sfx.swung && vfx.frame==frame && vfx.gait==g &&
        (vfx_window(g,vfx.clock) || ((g==GAIT_SPIN || g==GAIT_SPIN_L || g==GAIT_HEAVY_SPIN) && vfx.clock<8))) {
        sfx.swung=1;
        cue[S_SWING]="AttackSwing";
        if (g==GAIT_FINISH || g==GAIT_HEAVY_FINISH) cue[S_VOICE]="PV001";
    }
    for (unsigned i=0;i<S_END-S_JUST;i++)
        if (!lonk_paused) sfx_ext.stats[i].cd=tick_down(sfx_ext.stats[i].cd);
    if (reset || !stalker_count) {
        if (!stalker_count) for (unsigned i=0;i<S_COUNT;i++) sound_clear(&sfx.slots[i]);
        sfx_ext.cue=sfx_ext.whistle_wait=0;
        sfx_ext.scrape_frame=0;
        return;
    }
    if (sfx_ext.whistle_wait && !(sfx_ext.whistle_wait=tick_down(sfx_ext.whistle_wait)))
        sound_cue(S_CALL,frame);
    int scrape=frame && sfx_ext.scrape_frame==frame && surf.pose && !surf.airborne;
    if (sfx_ext.active==S_SCRAPE && !scrape) sound_clear(&sfx.slots[S_VOICE]);
    if (scrape && !sfx.slots[S_VOICE].left && (!cue[S_VOICE] || sfx.cooldown[S_VOICE]))
        sound_cue(S_SCRAPE,frame);
    const SoundSpec *pending=sfx_ext.frame==frame ? sound_spec(sfx_ext.cue) : NULL;
    if (pending) cue[S_VOICE]=pending->key;
    sfx_ext.cue=0;
    uintptr_t owner=0;
    int probe=!sfx_ext.calls && frame%30==0;
    for (unsigned i=0;i<S_COUNT;i++) if (cue[i] || sfx.slots[i].left || (probe && i==S_VOICE)) {
        if (!owner) for (unsigned j=0;j<stalker_count;j++) {
            if (!is_lonk_name(stalkers[j].name)) continue;
            if (owner || !stalker_live(j)) { owner=0; break; }
            owner=stalkers[j].actor;
        }
        if (!owner) sfx_ext.whistle_wait=0;
        sound_tick(i,player,owner,cue[i]);
    }
}
#endif
