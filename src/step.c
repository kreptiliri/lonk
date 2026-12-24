#if defined(TOTK_GAME_V143)
/* Traversal observations are body slots, never face/voice substrings. */
enum { THROW_NONE, THROW_CHARGE, THROW_RELEASE, THROW_CATCH };
struct travel_input {
    int sail, ride, foot, quiet, air_bow, jump, empty_upper, throwing, whistle, missing;
};
static int slot_is(const char *s, const char *name) {
    size_t n=strcspn(s,"|");
    return strlen(name)==n && !memcmp(s,name,n);
}
static struct travel_input travel_read(const char *s) {
    struct travel_input t={0};
    t.missing=!*s || *s=='|';
    t.sail=slot_is(s,"ParasailGlide");
    t.foot=slot_is(s,"Wait") || slot_is(s,"Move");
    t.jump=slot_is(s,"Jump");
    t.air_bow=t.jump || slot_is(s,"BowGlideLower");
    t.quiet=slot_is(s,"Crouch") || slot_is(s,"CrouchMove") || slot_is(s,"CrouchLockOnMove") ||
            slot_is(s,"CrouchBowTurn") || slot_is(s,"CrouchBowWait") || slot_is(s,"FrontRoll");
    for (int i=0;i<4 && s;i++) {
        if (i==1) {
            t.empty_upper=!*s || *s=='|';
            t.quiet |= slot_is(s,"CrouchUpper") || slot_is(s,"CrouchMoveUpper");
        }
        if (slot_is(s,"HorseCall") || slot_is(s,"CallComeon")) t.whistle=1;
        if (slot_is(s,"RideonWaitHorse") || slot_is(s,"RideonAboveHorse") || slot_is(s,"RideonRunHorse") ||
            slot_is(s,"HorseWait") || slot_is(s,"HorseRun_Back") || slot_is(s,"HorseRun_Gear1") ||
            slot_is(s,"HorseRun_Gear2") || slot_is(s,"HorseRun_Gear3") || slot_is(s,"HorseRun_Gear4") ||
            slot_is(s,"HorseRun_GearTop") || slot_is(s,"Horse_Move_Gear_0_Go") ||
            slot_is(s,"Horse_Move_Gear_1_Go") || slot_is(s,"Horse_Move_Gear_2_Go") ||
            slot_is(s,"Horse_Move_Gear_3_Go") || slot_is(s,"Horse_Move_Gear_Top") ||
            slot_is(s,"Horse_Courbette") || slot_is(s,"JumpHorseRide") || slot_is(s,"JumpWaitHorseRide")) t.ride=1;
        if (slot_is(s,"VehicleRideon") || slot_is(s,"VehicleDrive")) t.ride=2;
        if (i<2) {
            if (slot_is(s,"WeaponThrowCatch") || slot_is(s,"WeaponThrowCatchLower")) t.throwing=THROW_CATCH;
            else if (t.throwing<THROW_RELEASE && (slot_is(s,"WeaponThrow") || slot_is(s,"WeaponThrowLower")))
                t.throwing=THROW_RELEASE;
            else if (!t.throwing && (slot_is(s,"WeaponThrowCharge") || slot_is(s,"WeaponThrowChargeLower") ||
                     slot_is(s,"WeaponThrowChargeLoop") || slot_is(s,"WeaponThrowChargeLowerLoop"))) t.throwing=THROW_CHARGE;
        }
        s=strchr(s,'|');
        if (s) ++s;
    }
    return t;
}
struct throw_watch { int last, material; float left; };
static int throw_watch(struct throw_watch *w,int phase,int material,int safe,float dt) {
    int edge=phase==THROW_RELEASE && w->last!=phase;
    w->last=phase;
    w->left=fmaxf(0,w->left-dt);
    if (phase==THROW_CHARGE || edge) w->material=material;
    if (!safe || phase==THROW_CATCH || phase==THROW_CHARGE) w->left=0;
    else if (edge) w->left=.35f;
    return safe && (phase==THROW_CHARGE || w->left>0);
}
struct air_draw { int pose,tail; float gap; };
static int air_pose(struct air_draw *d,int air,int shot,int blank,float dt) {
    if (air && !shot && blank && d->pose && (d->gap+=dt)<=.100001f) return d->pose;
    if (air && !shot && blank && d->tail) { --d->tail; return GAIT_BOW_AIR_SHOOT; }
    d->tail=air && shot==GAIT_BOW_AIR_SHOOT ? 2 : 0;
    d->pose=air && shot==GAIT_BOW_AIR_AIM ? shot : 0;
    d->gap=0;
    return shot;
}

/* Fit curvature in local coordinates. Orthogonalize t² against 1 and t
   so a high world origin or a short sample window doesn't dominate. */
struct ascent { double t[24], y[24]; int n; float age; };
static float jump_fit(const struct ascent *s) {
    int n=s->n;
    if (n<4 || s->t[n-1]<.099999) return 0;
    double mt=0, my=0, mt2=0, tt=0, ty=0, tt2=0, rr=0, ry=0;
    for (int i=0;i<n;i++) {
        double t=s->t[i], y=s->y[i]-s->y[0];
        if (!isfinite(t+y) || (i && (t<=s->t[i-1] || s->y[i]<=s->y[i-1]))) return 0;
        mt+=t/n; my+=y/n; mt2+=t*t/n;
    }
    for (int i=0;i<n;i++) {
        double t=s->t[i], x=t-mt;
        tt+=x*x; ty+=x*(s->y[i]-s->y[0]); tt2+=x*t*t;
    }
    if (tt<1e-9) return 0;
    for (int i=0;i<n;i++) {
        double t=s->t[i], r=t*t-mt2-(t-mt)*tt2/tt;
        rr+=r*r; ry+=r*(s->y[i]-s->y[0]);
    }
    if (rr<1e-12) return 0;
    double q=ry/rr,g=-2*q,b=(ty-q*tt2)/tt,c=my-b*mt-q*mt2;
    int k=n-1;
    double v0=(s->y[1]-s->y[0])/(s->t[1]-s->t[0]);
    double v1=(s->y[k]-s->y[k-1])/(s->t[k]-s->t[k-1]);
    double check=2*(v0-v1)/(s->t[k]+s->t[k-1]-s->t[1]-s->t[0]);
    if (!(g>=5 && g<=13 && b>=3 && b<=11 && b>g*s->t[k] &&
          fabs(check-g)<=2 && s->y[k]-s->y[0]>=.25)) return 0;
    for (int i=0;i<n;i++) {
        double t=s->t[i];
        if (fabs(s->y[i]-s->y[0]-c-t*(b+t*q))>.003) return 0;
    }
    return (float)g;
}
struct jump_arc { double y; float gravity, age; };
static float jump_height(struct jump_arc *j,float feet,float *v,float dt) {
    if (j->gravity && (j->age+=dt)<=4) {
        j->y+=dt*(*v-.5*j->gravity*dt);
        *v-=j->gravity*dt;
        return (float)j->y;
    }
    j->gravity=0;
    *v-=LONK_GRAVITY*dt;
    return feet+*v*dt;
}
struct flight {
    float side, fx, fz, px, pz, vx, vz, lift, bank, missing;
};
static void cap_speed(float *x,float *z,float limit) {
    float len=hypotf(*x,*z);
    if (len>limit) { *x*=limit/len; *z*=limit/len; }
}
static void sail_move(struct flight *f,float x,float z,float px,float pz,float dt) {
    float weight=1-expf(-dt/.15f);
    f->px+=(px-f->px)*weight; f->pz+=(pz-f->pz)*weight;
    float speed=hypotf(f->px,f->pz);
    if (speed>.5f) { f->fx=f->px/speed; f->fz=f->pz/speed; }
    if (!f->side) f->side=x*f->fz-z*f->fx<0 ? -1 : 1;
    float dx=1.4f*(3.5f*f->side*f->fz-1.5f*f->fx-x);
    float dz=1.4f*(-3.5f*f->side*f->fx-1.5f*f->fz-z);
    cap_speed(&dx,&dz,4);
    float r=hypotf(x,z), inward=dx*x+dz*z;
    if (r>.01f && inward<0 && r+.4f*inward/r<2) {
        dx-=inward*x/(r*r); dz-=inward*z/(r*r);
    }
    dx+=f->px; dz+=f->pz;
    cap_speed(&dx,&dz,14);
    dx-=f->vx; dz-=f->vz;
    cap_speed(&dx,&dz,12*dt);
    f->vx+=dx; f->vz+=dz;
}
static float sail_sink(struct flight *f,float v,float climb,float error,int fake,float dt) {
    f->lift=climb>.5f ? f->lift+dt : 0;
    float goal=fake ? -1.6f : fmaxf(-6,fminf(f->lift>=.15f ? 6 : -1.5f,climb+fmaxf(-2,fminf(2,.6f*error))));
    v=fmaxf(-6,fminf(6,v));
    return v+fmaxf(-18*dt,fminf(18*dt,goal-v));
}
static int sail_descent(struct flight *f,float feet,float floor,float v,float dt,float *y) {
    *y=feet+v*dt;
    if (*y>floor || v>0) return 0;
    *y=floor;
    *f=(struct flight){0};
    return 1;
}
static float sail_turn(struct flight *f,float angle,float clearance,float dt) {
    float rate=fmaxf(-2.094395f,fminf(2.094395f,angle/dt));
    f->bank+=(rate*.1f*fminf(1,fmaxf(0,clearance-1))-f->bank)*(1-expf(-dt/.18f));
    return rate*dt;
}
static void sail_roll(float m[12],float roll) {
    float c=cosf(roll),s=sinf(roll);
    for (int i=0;i<12;i+=4) {
        float right=m[i],up=m[i+1];
        m[i]=c*right+s*up;
        m[i+1]=c*up-s*right;
        m[i+3]+=.9f*(up-m[i+1]);
    }
}
static int sail_floor(float x,float z,float feet,float *h) {
    for (int k=0;k<4;k++) {
        float top=feet+.7f-59*k,from[]={x,top,z},to[]={x,top-60,z},hit[3],n[3];
        if (!ray_cast(from,to,hit,n)) continue;
        if (!walkable_n(n) || hit[1]>top-.02f || hit[1]<to[1]-.01f) return 0;
        *h=hit[1];
        return 1;
    }
    return 0;
}
/* Shared footprint probes. Saddle and deck heights never enter either trail. */
static int dry_point(float x,float z,float y,float depth,float *floor) {
    float from[]={x,y+.65f,z},to[]={x,y-depth,z},hit[3],n[3],water;
    if (!ray_cast(from,to,hit,n) || !walkable_n(n) || hit[1]>y+.6f || hit[1]<to[1] ||
        ray_hit_actor() || (water_surface(x,z,y+.8f,hit[1]-.1f,&water) && water>=hit[1])) return 0;
    *floor=hit[1];
    return 1;
}
static int route_clear(const float a[3],float dx,float dz,int low) {
    float d=hypotf(dx,dz), y=a[1];
    if (!isfinite(d) || !isfinite(y)) return 0;
    if (d<.0001f) return 1;
    int count=(int)ceilf(d/(low ? .12f : .30f));
    if (count>48) return 0;
    for (int k=1;k<=count;k++) {
        float centre=y;
        for (int side=-1;side<=1;side++) {
            float x=a[0]+dx*k/count+.24f*side*dz/d,z=a[2]+dz*k/count-.24f*side*dx/d,h;
            if (!dry_point(x,z,y,low ? .31f : .6f,&h) || fabsf(h-y)>(low ? .30f : .6f)) return 0;
            if (!side) centre=h;
            for (int rail=0;rail<(low ? 2 : 3);rail++) {
                float height=.60f+.48f*rail;
                float from[]={x-dx/count,y+height,z-dz/count};
                float to[]={x+.24f*dx/d,h+height,z+.24f*dz/d},hit[3];
                if (ray_cast(from,to,hit,NULL)) return 0;
            }
        }
        y=centre;
    }
    return 1;
}
struct ride_state {
    int kind,parked;
    float dry,unsafe,stable,check;
    unsigned count,head;
    float trail[96][3];
};
static int ride_tick(struct ride_state *r,int kind,int safe,int foot,float gap,float dt) {
    if (kind) r->kind=kind;
    if (!r->kind) return 0;
    r->stable=!kind && foot ? r->stable+dt : 0;
    r->dry=kind && safe ? r->dry+dt : 0;
    r->unsafe=r->dry ? 0 : r->unsafe+dt;
    if (gap>24 || r->unsafe>=.35f) r->parked=1;
    r->check=fmaxf(0,r->check-dt);
    if (r->stable>=.499999f && !r->check) { r->check=.25f; return 2; }
    return !r->parked && r->dry>=.199999f;
}
static int ride_ground(const float p[3],float fx,float fz,float depth,float *h) {
    float l,r;
    /* Cast outside the mount. A rider-centred ray often hits the saddle. */
    if (depth>1) {
        if (!dry_point(p[0]+2*fz,p[2]-2*fx,p[1],depth,&l) ||
            !dry_point(p[0]-2*fz,p[2]+2*fx,p[1],depth,&r) || fabsf(l-r)>.8f) return 0;
        *h=(l+r)*.5f;
        return 1;
    }
    return dry_point(p[0],p[2],p[1],depth,h) && fabsf(*h-p[1])<=depth &&
           dry_point(p[0]+2*fz,p[2]-2*fx,*h,1,&l) && fabsf(l-*h)<.8f &&
           dry_point(p[0]-2*fz,p[2]+2*fx,*h,1,&r) && fabsf(r-*h)<.8f;
}
static int ride_landing(const float p[3],float dx,float dz,float out[3]) {
    out[0]=p[0]+dx; out[2]=p[2]+dz;
    if (!route_clear(p,dx,dz,0) || !dry_point(out[0],out[2],p[1],.6f,&out[1])) return 0;
    for (int i=0;i<5;i++) {
        float x=out[0]+(i==1 ? .3f : i==2 ? -.3f : 0),z=out[2]+(i==3 ? .3f : i==4 ? -.3f : 0),h;
        if (!dry_point(x,z,out[1],.3f,&h) || fabsf(h-out[1])>.3f || low_roof((float[]){x,h,z},2)) return 0;
    }
    return 1;
}
static int ride_return(const float p[3],float fx,float fz,float out[3]) {
    for (int side=-1;side<=1;side+=2) {
        float dx=-2.8f*fx+1.6f*side*fz,dz=-2.8f*fz-1.6f*side*fx;
        if (ride_landing(p,dx,dz,out)) return 1;
    }
    return 0;
}
static void ride_record(struct ride_state *r,const float p[3],float floor) {
    float *q=r->trail[(r->head+95)%96];
    if (r->count && hypotf(q[0]-p[0],q[2]-p[2])<.25f) return;
    q=r->trail[r->head];
    q[0]=p[0]; q[1]=floor; q[2]=p[2];
    r->head=(r->head+1)%96;
    if (r->count<96) ++r->count;
}
static float ride_move(const struct ride_state *r,float a[3],float pace,float speed,float dt) {
    if (r->count<2 || !isfinite(a[1])) return 0;
    float lag=3.5f+fminf(1.5f,.1f*pace);
    const float *q=r->trail[(r->head+95)%96];
    for (unsigned i=2;i<=r->count;i++) {
        const float *b=r->trail[(r->head+96-i)%96];
        float x=b[0]-q[0],z=b[2]-q[2],d=hypotf(x,z);
        if (d>=lag && d>.001f) {
            float dx=q[0]+x*lag/d-a[0],dz=q[2]+z*lag/d-a[2],dist=hypotf(dx,dz);
            if (dist<.025f || (dist<.25f && pace<.3f)) return 0;
            float goal=fminf(18,pace+1.8f*dist);
            float step=fminf(.95f,fminf(dist,dt*fminf(goal,speed+60*dt)));
            float look=fminf(dist,step+step*step/(90*dt*dt));
            if (!route_clear(a,dx*look/dist,dz*look/dist,0)) return 0;
            a[0]+=dx*step/dist; a[2]+=dz*step/dist;
            return step/dt;
        }
        lag-=d; q=b;
    }
    return 0;
}
static float passage_move(float a[3],float dx,float dz,float remaining,float speed,float dt) {
    float leg=hypotf(dx,dz),room=fminf(leg,fmaxf(0,remaining-1.45f));
    if (room<.001f) return 0;
    float step=fminf(room,dt*fminf(3.6f,fminf(speed+60*dt,sqrtf(90*(remaining-1.45f)))));
    if (!route_clear(a,dx*step/leg,dz*step/leg,1)) return 0;
    a[0]+=dx*step/leg; a[2]+=dz*step/leg;
    return step/dt;
}
/* End traversal helpers. */
static struct ride_state ride;
/* Keep only the trip guard across reload. Rebuild the route from observations. */
static KEEP struct { unsigned kind, owner; } trip_v1;
static KEEP int lonk_pillion = 1;
KEEP_REG(lonk_pillion);
static struct flight sail;
static struct jump_arc arc;
static int dodge;
static struct ascent ascent;
static struct air_draw draw;
static struct throw_watch watching;

/* Companion observations. Clocks use simulation ticks. No state survives a plugin reload. */
enum { WL_NONE, WL_COOK, WL_ASCEND, WL_RECALL, WL_GATE, WL_BUILD, WL_SCOPE,
       WL_CAMP, WL_CLIMATE, WL_VIEW, WL_IDLE, WL_COUNT };
static const char *const wl_names[] = {"cancel","badcook","ascend","recall","gate","build","scope","camp","cold","overlook","idle"};
static const unsigned wl_seconds[] = {0,20,30,30,30,24,45,90,120,150,12};
struct wl_input { unsigned bits; int gait[WL_COUNT], camera, low, busy, hand; };
static struct wl_input wl_read(const char *s) {
    static const struct { const char *name; int family, gait; } cues[] = {
        {"GetCookingBad",WL_COOK,GAIT_YUCK}, {"GetCookingGood",WL_COOK,GAIT_EAT},
        {"GetCookingVeryGood",WL_COOK,GAIT_MEAL},
        {"WarpHeightIn",WL_ASCEND,GAIT_LOOKUP}, {"WarpHeightInJump",WL_ASCEND,GAIT_LOOKUP},
        {"ModorecoStart",WL_RECALL,GAIT_SURPRISE}, {"ModorecoStartLower",WL_RECALL,GAIT_SURPRISE},
        {"OpenCDungeonGate",WL_GATE,GAIT_LOOKUP}, {"OpenTreasureBox",WL_GATE,GAIT_LOOK},
        {"OpenTreasureBoxWithKick",WL_GATE,GAIT_LOOK}, {"OpenTreasureBoxWithZonau",WL_GATE,GAIT_LOOK},
        {"OpenTreasureBoxWithPainfulKick",WL_GATE,GAIT_SURPRISE},
        {"UltraHandStart",WL_BUILD,GAIT_LOOK}, {"UltraHandStartLower",WL_BUILD,GAIT_LOOK},
        {"AutoBuilderStart",WL_BUILD,GAIT_LOOK}, {"AutoBuilderStartLower",WL_BUILD,GAIT_LOOK},
        {"ItemScopeReady",WL_SCOPE,GAIT_LOOK}, {"MapOpenLookAround",WL_SCOPE,GAIT_LOOK}
    };
    struct wl_input in = {0};
    for (int i=0; i<4 && s; ++i) {
        size_t n = strcspn(s,"|");
        char cmd[48];
        if (n >= sizeof cmd-1) in.busy = 1;
        else {
            memcpy(cmd,s,n); cmd[n]=0;
            for (unsigned j=0; j<sizeof cues/sizeof *cues; ++j)
                if (!strcmp(cmd,cues[j].name)) {
                    int f=cues[j].family;
                    in.bits |= 1u<<f;
                    in.gait[f]=cues[j].gait;
                }
            if (!strcmp(cmd,"SelfCameraPose")) in.camera=2;
            if (!strcmp(cmd,"LookPad") && !in.camera) in.camera=1;
            if (!strncmp(cmd,"Crouch",6) || !strcmp(cmd,"FrontRoll")) in.low=1;
            if (!strncmp(cmd,"UltraHand",9) || !strncmp(cmd,"AutoBuilder",11)) in.hand=1;
            static const char *const busy[] = {"Damage","Swim","Surfing","Fall","Jump","Land","Climb","Glide",
                "Parasail","Horse","CallComeon","Cut","Guard","LockOn","Bow","Charge","Dead","Freeze","Ladder","WaterDive"};
            for (unsigned j=0; j<sizeof busy/sizeof *busy; ++j)
                if (!strncmp(cmd,busy[j],strlen(busy[j]))) in.busy=1;
        }
        s=s[n] ? s+n+1 : NULL;
    }
    if (in.camera==1 && (in.bits & (1u<<WL_SCOPE))) in.camera=0;
    return in;
}

struct wl_prop { uint32_t key,id; int type; float at[3]; };
static const char *const wl_props[] = {"","FireWood","FireWoodFromBundle","Item_CookSet","Item_CookSet_C",
                                       "Item_CookSetOnFire","Item_CookSetOnFire_C"};
static struct {
    unsigned previous, absent[WL_COUNT], cool[WL_COUNT], gap, get, age, serial, scan, still, sample, neutral;
    int primed, active, gait, request, fake, climate, streak, used, view, low;
    float anchor[3], vista[3];
    struct wl_prop prop;
    unsigned sightings, away;
    uint32_t visited;
} wl;

static float wl_dist(const float *a,const float *b) { return hypotf(a[0]-b[0],a[2]-b[2]); }
static unsigned wl_edges(unsigned bits) {
    unsigned edges=0;
    for (int i=1; i<WL_COUNT; ++i) {
        unsigned b=1u<<i;
        if (bits & b) {
            if (wl.primed && !(wl.previous & b) && wl.absent[i]>=30) edges |= b;
            wl.absent[i]=0;
        } else if (!wl.primed) wl.absent[i]=30;
        else if (wl.absent[i]<30) wl.absent[i]+=lonk_ticks;
        wl.cool[i]=tick_down(wl.cool[i]);
    }
    wl.primed=1;
    wl.previous=bits;
    wl.gap=tick_down(wl.gap);
    wl.get=(bits & (1u<<WL_GATE)) ? 300 : tick_down(wl.get);
    return edges;
}
static void wl_weather(int bits) {
    if (bits!=1 && bits!=2) {
        if (bits==0) wl.neutral+=60; else wl.neutral=0;
        if (wl.neutral>=600) { wl.neutral=600; wl.used=0; }
        wl.climate=wl.streak=0;
        return;
    }
    wl.neutral=0;
    if (wl.climate!=bits) wl.streak=0;
    wl.climate=bits;
    if (wl.streak<3) ++wl.streak;
}
static int wl_clear(const float *a,const float *b,const float *c) {
    float x=b[0]-a[0],z=b[2]-a[2],d=x*x+z*z;
    float t=d>0 ? fminf(1,fmaxf(0,((c[0]-a[0])*x+(c[2]-a[2])*z)/d)) : 0;
    float near=hypotf(a[0]+t*x-c[0],a[2]+t*z-c[2]);
    return near>=1.75f || (t==0 && wl_dist(b,c)>wl_dist(a,c));
}
static int wl_allowed(int rival,int combat,int travel,int stealth,int busy) {
    return !rival && !combat && !travel && !stealth && !busy;
}
static int wl_drop(float y,float h1,float h2) { return y-h1>=3 && y-h2>=3 && isfinite(h1) && isfinite(h2); }
static int wl_type(const char *s) {
    for (unsigned i=1; i<sizeof wl_props/sizeof *wl_props; ++i) if (!strcmp(s,wl_props[i])) return (int)i;
    return 0;
}
/* End of pure observations. */

static int wl_resolve(uintptr_t player,struct wl_prop *q) {
    if (!q->key) return 0;
    uintptr_t actor=fuse_lookup(player+0x390,q->key);
    char name[64];
    float pos[3];
    uint32_t id;
    return actor && read_mem(actor+0x10,&id,4) && id==q->id && actor_name_at(actor,name) &&
           wl_type(name)==q->type && read_mem(actor+ACTOR_POS,pos,sizeof pos) && valid_xyz(pos) &&
           wl_dist(pos,q->at)<.1f && fabsf(pos[1]-q->at[1])<.1f;
}
static void wl_scan(uintptr_t player,const float *a,const float *p) {
    static unsigned turn;
# ifdef LONK_TARGET_GUEST
    GUEST_CACHE(turn);
# endif
    struct wl_prop best={0};
    uint64_t saved=ray_layers;
    ray_layers=0xfffcffff00000003ull;
    for (int i=-4; i<camp_hit_count; ++i) {
        uintptr_t actor;
        if (i<0) {
            float r=(turn++%16)*.39269908f,hit[3],from[3]={p[0],p[1]+.35f,p[2]};
            float to[3]={p[0]+4.5f*cosf(r),from[1],p[2]+4.5f*sinf(r)};
            if (!ray_cast(from,to,hit,NULL)) continue;
            actor=ray_hit_actor();
        } else actor=camp_hits[i];
        char name[64];
        struct wl_prop q={0};
        if (!actor || !actor_name_at(actor,name) || !(q.type=wl_type(name)) ||
            !read_mem(actor+ACTOR_POS,q.at,sizeof q.at) || !valid_xyz(q.at) ||
            wl_dist(q.at,p)>4 || wl_dist(q.at,a)>5 || fabsf(q.at[1]-a[1])>.6f || fabsf(q.at[1]-p[1])>.6f) continue;
        q.key=fuse_key(actor+0x390);
        if (!q.key || fuse_lookup(player+0x390,q.key)!=actor || !read_mem(actor+0x10,&q.id,4)) continue;
        if (!best.key || wl_dist(q.at,p)<wl_dist(best.at,p)) best=q;
    }
    ray_layers=saved;
    if (!best.key) return;
    if (wl.prop.key==best.key && wl.prop.id==best.id && wl.prop.type==best.type) wl.sightings=2;
    else { wl.prop=best; wl.sightings=1; }
}
static int wl_overlook(const float *a,float fx,float fz) {
    float h1,h2;
    return !ray_blocked(a,fx,fz,5) &&
           ray_floor(a[0]+3*fx,a[2]+3*fz,a[1]+1,a[1]-80,&h1,NULL) &&
           ray_floor(a[0]+5*fx,a[2]+5*fz,a[1]+1,a[1]-80,&h2,NULL) && wl_drop(a[1],h1,h2);
}
static int wl_owned(void) {
    return wl.active && wl.serial==emote_serial && wl.gait==lonk_emote && lonk_emote_left;
}
static void wl_stop(void) {
    if (wl_owned()) lonk_emote_left=0;
    if (wl.active) lonk_say("[survey] worldlife: end %s ticks=%u\n",wl_names[wl.active],wl.age);
    wl.active=wl.low=wl.fake=wl.gait=0;
    wl.age=wl.serial=0;
}
static void wl_tick(uintptr_t player,const float *a,const float *p,float fx,float fz,
                    struct wl_input in,unsigned edges,int allow,int staged_idle,int aligned) {
    int req=wl.request, hot=req==WL_COUNT;
    wl.request=0;
    float d=wl_dist(a,p);
    if (wl.prop.key && (d>10 || wl_dist(a,wl.prop.at)>7 || !wl_resolve(player,&wl.prop))) {
        wl.prop.key=wl.sightings=0;
        if (wl.active==WL_CAMP && !wl.fake) wl_stop();
    }
    if (wl.active==WL_CAMP && !wl.fake && (wl_dist(a,wl.prop.at)<1.75f || wl_dist(a,wl.prop.at)>2.2f)) wl_stop();
    if (wl.view && wl_dist(p,wl.vista)>=5) wl.view=0;
    if (wl.visited && (!wl.prop.key || wl_dist(p,wl.prop.at)>6)) {
        if ((wl.away+=lonk_ticks)>=300) wl.visited=0;
    } else wl.away=0;
    if (!allow || !isfinite(d) || d>7 || (lonk_emote_left && !wl_owned()) || (wl.active && wl_dist(p,wl.anchor)>.45f)) {
        wl_stop(); wl.still=0;
        if (req) lonk_say("[survey] worldlife: veto request=%d allow=%d distance=%.2f emote=%u\n",req,allow,d,lonk_emote_left);
        return;
    }
    if (wl.still<600) wl.still+=lonk_ticks;
    if (req<0) {
        if (wl.fake) {
            wl.cool[wl.active]=0;
            wl_stop();
        }
        return;
    }
    if (req) {
        if (req==WL_COUNT) req=WL_CLIMATE;
        edges=1u<<req;
        static const int fake_gait[]={0,GAIT_YUCK,GAIT_LOOKUP,GAIT_SURPRISE,GAIT_LOOKUP,GAIT_LOOK,GAIT_LOOK,0,0,GAIT_LOOKUP};
        in.gait[req]=fake_gait[req];
    }
    int override=wl.active==WL_CAMP && !wl.gait && (edges & (1u<<WL_COOK)) && !wl.cool[WL_COOK];
    if (override) wl_stop();
    if (wl.active) {
        if (!wl.fake && ((in.hand && wl.active!=WL_BUILD) || (in.bits & ~(1u<<wl.active)))) {
            wl_stop();
            return;
        }
        if (req) lonk_say("[survey] worldlife: occupied %s\n",wl_names[wl.active]);
        wl.age+=lonk_ticks;
        if (wl.gait) {
            if (!wl_owned() || wl.age>=(wl.active==WL_BUILD ? 120u : 180u)) wl_stop();
        } else if (wl.active==WL_CAMP) {
            wl.low=wl.age>=60 && wl.age<210;
            if (wl.age>=228) {
                wl.gait=wl.fake || wl.prop.type>=3 ? GAIT_EAT : GAIT_LOOK;
                if (lonk_emote_start(wl.gait)) { wl.serial=emote_serial; wl.age=0; }
                else wl_stop();
            }
        } else if (wl.age>=120) wl_stop();
        return;
    }
    if (wl.gap && !override) {
        if (req) lonk_say("[survey] worldlife: gap=%u\n",wl.gap);
        return;
    }
    int f=0;
    for (int i=1; i<WL_COUNT; ++i) if (edges & (1u<<i)) { f=i; break; }
    /* Keep out of the work area. Test cues only exercise the stationary pose. */
    if (!req && f==WL_BUILD && (d<2.5f || (a[0]-p[0])*fx+(a[2]-p[2])*fz>.5f*d)) return;
    if (!f && (in.bits || in.hand)) return;
    if (!f && wl.still>=120) {
        wl.scan=tick_down(wl.scan);
        if (!wl.scan) {
            wl.scan=15;
            wl_scan(player,a,p);
            /* No approach until the prop pivots have been measured. Rest only on the near ring. */
            if (!staged_idle && wl.sightings>=2 && wl.prop.key!=wl.visited && !wl.cool[WL_CAMP] &&
                wl_dist(a,wl.prop.at)>=1.8f && wl_dist(a,wl.prop.at)<=2.1f && wl_dist(p,wl.prop.at)<=4 &&
                !ray_blocked(a,(wl.prop.at[0]-a[0])/wl_dist(a,wl.prop.at),(wl.prop.at[2]-a[2])/wl_dist(a,wl.prop.at),1.4f))
                f=WL_CAMP;
            else if (wl.still>=600 && aligned && !wl.view && !wl.cool[WL_VIEW] && wl_overlook(a,fx,fz)) f=WL_VIEW;
        }
        if (!f && wl.streak==3 && !wl.used && !wl.cool[WL_CLIMATE]) f=WL_CLIMATE;
    }
    if (!f || wl.cool[f]) {
        if (req) lonk_say("[survey] worldlife: cooldown=%u\n",wl.cool[f]);
        return;
    }
    int gait=in.gait[f];
    if (f==WL_CLIMATE) gait=hot || (wl.climate==2 && !req) ? GAIT_EAT : 0;
    if (f==WL_VIEW) gait=GAIT_LOOKUP;
    if (gait && !lonk_emote_start(gait)) return;
    wl.active=f; wl.fake=req!=0; wl.gait=gait; wl.low=f==WL_CLIMATE && !gait;
    wl.serial=gait ? emote_serial : 0;
    memcpy(wl.anchor,p,sizeof wl.anchor);
    wl.cool[f]=60*wl_seconds[f]; wl.gap=720;
    if (!req && f==WL_CLIMATE) wl.used=1;
    if (!req && f==WL_CAMP) wl.visited=wl.prop.key;
    if (!req && f==WL_VIEW) { wl.view=1; memcpy(wl.vista,p,sizeof wl.vista); }
    lonk_say("[survey] worldlife: start %s gait=%d fake=%d distance=%.2f\n",wl_names[f],gait,wl.fake,d);
}
#endif

#if defined(TOTK_GAME_V143)
/* v143 PouchActorInfo.HitPointRecover, in quarter-hearts. These are
   stockable EatFood actors with their own packs and no recipe payload. */
static const char *medic_food(int hp) {
    static const char *const critical[]={
        "Item_Roast_45", "Item_Roast_46", "Item_RoastFish_04", "Item_Roast_19" /* 18,18,18,24 */
    };
    static const char *const regular[]={
        "Item_Roast_40", "Item_Roast_41", "Item_RoastFish_02", "Item_Roast_59" /* 9,9,12,9 */
    };
    return hp<=6 ? critical[lonk_plat_rand_u32(sizeof critical/sizeof *critical)] :
                   regular[lonk_plat_rand_u32(sizeof regular/sizeof *regular)];
}
static int gift_floor(float x,float y,float z,float *floor_y,float n[3]) {
    float from[]={x,y+.4f,z}, to[]={x,y-.5f,z}, hit[3], water;
    if (!ray_cast(from,to,hit,n) || !valid_xyz(hit) || hit[1]>y+.25f || hit[1]<y-.5f) return 0;
    float len=hypotf(n[1],hypotf(n[0],n[2]));
    if (!(len>.5f && len<1.5f && n[1]/len>=.94f) || water_surface(x,z,y+1,hit[1]-.02f,&water)) return 0;
    n[1]/=len;
    *floor_y=hit[1];
    return 1;
}
static int gift_place(const float *p,float fx,float fz,float drop[3]) {
    const float offsets[][2]={{.55f,.32f},{.55f,-.32f},{0,.60f},{0,-.60f}};
    float base,n[3],best=0,delta=1;
    if (!gift_floor(p[0],p[1],p[2],&base,n) || fabsf(p[1]-base)>.25f) return 0;
    for (int i=0;i<4;i++) {
        float f=offsets[i][0], s=offsets[i][1], dx=f*fx-s*fz, dz=f*fz+s*fx;
        float x=p[0]+dx,z=p[2]+dz,y,next,normal[3],hit[3];
        if (!gift_floor(x,base,z,&y,n) || fabsf(base-y)>.18f ||
            n[1]<best || (n[1]==best && fabsf(base-y)>=delta)) continue;
        float from[]={p[0],base+.32f,p[2]}, to[]={x,y+.18f,z};
        if (ray_cast(from,to,hit,NULL)) continue;
        float slope=hypotf(n[0],n[2]);
        if (slope>.001f) { dx=n[0]; dz=n[2]; }
        float k=.30f/hypotf(dx,dz);
        if (!gift_floor(x+dx*k,y,z+dz*k,&next,normal) || fabsf(next-y)>.12f) continue;
        best=n[1]; delta=fabsf(base-y);
        drop[0]=f; drop[1]=s; drop[2]=y+.18f-p[1];
    }
    return best>0;
}
static unsigned gift_retry;
static int gift_submit(uintptr_t player,const float *p,uint64_t frame,const char *item) {
    if (gift_retry || spawn_left || request.kind) return 0;
    float rot[9],drop[3];
    gift_retry=12;
    if (!read_mem(player+ACTOR_ROT,rot,sizeof rot)) return 0;
    float len=hypotf(rot[2],rot[8]);
    if (!isfinite(len) || len<.1f) return 0;
    uint64_t keep=ray_layers;
    ray_layers=0xfffcffff00000001ull;
    int safe=gift_place(p,rot[2]/len,rot[8]/len,drop);
    ray_layers=keep;
    if (!safe) return 0;
    spawn_body=0;
    spawn_request("gift",item,drop,frame,player);
    gift_retry=spawn_left ? 0 : 15;
    return spawn_left!=0;
}
#endif

/* Keep the decision at the command boundary. Recorded heavy sweeps
   pass centre around clip frames 9 and 13, well inside the body windows. */
static int heavy_miss(float elapsed, int outside, int *decided) {
    if (*decided || elapsed<.36f+.80f) return 0;
    *decided=1;
    return outside;
}

/* One dodge edge, one owned blade and one continuous sweep. A delayed
   hit or guard wins before granting the unguarded recovery. */
struct missed_swing {
    int prior, step, escaped, hp, gait;
    unsigned sequence;
    uint64_t frame;
    float before[3], fx, fz, age, delay;
};
static int duel_escape(struct missed_swing *m, int step, int eligible, int hp,
                       unsigned sequence, uint64_t frame, const float *p, float fx, float fz,
                       int active, int gait, int crossed, float dt) {
    int edge=step && !m->prior && frame==m->frame+1;
    m->prior=step;
    if (!eligible || hp<=0 || frame!=m->frame+1 || (m->step && (m->hp!=hp || sequence!=m->sequence)))
        m->step=0;
    m->frame=frame;
    if (!eligible || hp<=0) return 0;
    if (edge && !m->step) {
        m->step=step; m->sequence=sequence; m->hp=hp;
        for (int k=0;k<3;k++) m->before[k]=p[k];
        m->fx=fx; m->fz=fz;
        m->age=m->delay=0;
        m->escaped=m->gait=0;
    }
    if (!m->step) return 0;
    float x=p[0]-m->before[0], z=p[2]-m->before[2];
    float side=fabsf(x*m->fz-z*m->fx), back=-x*m->fx-z*m->fz;
    if (hypotf(x,z)>1+11*m->age || (active && m->gait && gait!=m->gait)) {
        m->step=0;
        return 0;
    }
    if (active) m->gait=gait;
    if (!m->escaped && m->age>.16f) m->step=0;
    if (m->step && active && crossed && (m->step==2 ? back>.25f : side>.25f && side>fabsf(back)))
        m->escaped=1;
    m->age+=dt;
    if (m->escaped && !active && (m->delay+=dt)>=.05f) {
        m->step=0;
        return 1;
    }
    return 0;
}

enum { RIVAL_COMBO, RIVAL_DASH, RIVAL_JUMP, RIVAL_SPIN, RIVAL_MOVES };
/* Pick by completed attacks. A planned close cut must be allowed to
   approach through dash range without turning back into another dash. */
static int coop_move(unsigned sequence,float range,int execute,int crowd) {
    if (execute) return RIVAL_COMBO;
    if (crowd) return RIVAL_SPIN;
    if (sequence%3==2) return RIVAL_JUMP;
    return sequence%3==0 && range>2.05f ? RIVAL_DASH : RIVAL_COMBO;
}
static int facing_foe(const float face[2],const float *a,const float *foe,float range) {
    return (foe[0]-a[0])*face[0]+(foe[2]-a[2])*face[1]>=.573576f*range;
}
static const char *rival_move(int move, int heavy, float t) {
    if (move == RIVAL_SPIN) {
        if (heavy) return t < 2.8f ? "ChargeLSwordSpin" : t < 3.9f ? "ChargeAttack" : "";
        return t < .95f ? "ChargeWait" : t < 1.9f ? "ChargeAttack" : "";
    }
    t -= .36f;
    if (t < 0) return heavy ? "ChargeLSwordSpin" : "ChargeWait";
    if (move == RIVAL_DASH) return t < .8f ? "CutDash" : "";
    if (move == RIVAL_JUMP)
        return t < (heavy ? .42f : .30f) ? "CutJumpSt" : t < .62f ? "CutJumpEd" :
               t < 1.25f ? "CutJumpLand" : "";
    if (heavy) return t < .8f ? "CutS1" : t < 1.95f ? "CutSF" : "";
    return t < .28f ? "CutS1" : t < .40f ? "ChargeWait" : t < .70f ? "CutS2" :
           t < .82f ? "ChargeWait" : t < 1.14f ? "CutS3" : t < 1.28f ? "ChargeWait" :
           t < 2.02f ? "CutSF" : "";
}

/* Distance along the committed heading, independent of target movement.
   The first two steps match recorded CutS1/S2 travel. */
static float rival_travel(int move, int heavy, float t) {
    t -= .36f;
    float first = fminf(1, fmaxf(0,t/.16f));
    if (move == RIVAL_DASH) return 1.05f*fminf(1,fmaxf(0,t/.28f));
    if (move != RIVAL_COMBO) return 0;
    if (heavy) return .24f*first;
    return .19f*first + .10f*fminf(1,fmaxf(0,(t-.40f)/.16f));
}

struct rival_health { int hp, max, retreat; float elapsed; int apples; };
static void rival_damage(struct rival_health *h, int damage) {
    if (!h->max || h->retreat) return;
    h->hp = damage >= h->hp ? 0 : h->hp-damage;
    if (h->apples && (h->hp || h->apples < 0) && h->hp <= h->max/10) { h->retreat = 1; h->elapsed = 0; }
}

static void rival_heal(struct rival_health *h, float distance, int grounded, float dt) {
    if (!h->retreat) return;
    h->elapsed += dt;
    if (h->retreat == 1 && grounded && (distance >= 7 || h->elapsed >= 2.5f)) {
        if (h->apples > 0) --h->apples;  /* negative means unlimited buddy recovery */
        h->retreat = 2;
        h->elapsed = 0;
    } else if (h->retreat == 2 && h->elapsed >= 1.6f) {
        h->hp = h->max;
        h->retreat = 0;
    }
}

#if defined(TOTK_GAME_V143)
enum { RV_IDLE, RV_WARN, RV_HIDE, RV_PEEK, RV_BEHIND, RV_ACTIVE, RV_LOST, RV_WON, RV_REST };
static const char *const rv_names[] = {"idle","warn","hide","peek","behind","active","lost","won","rest"};
struct rival_session {
    /* Zero is idle. Match health survives motor resets, rest and hot reload. */
    int phase, hiding, nemesis, disguise, emote, reward, bursts, moves, shot, blocked, cleanup;
    int kind, home, brain, outfit, twin, gifted, emoted;
    unsigned left;
    float speed, stop, elapsed, total, away, unsafe, cooldown, strike, debounce, goal[2], last[3];
    uintptr_t player, body;
    uint32_t pid, bid;
    struct rival_health health;
};
static struct rival_session *rival_state(void);
#define rv (*rival_state())
static int rival_quiet(void) { return rv.cleanup || (rv.phase && (rv.phase != RV_ACTIVE || rv.blocked)); }

static void rival_look(int menace) {
    int outfit = menace ? 1300 : rv.outfit, twin = menace || rv.twin;
    if (lonk_outfit == outfit && lonk_twin == twin) return;
    lonk_outfit = outfit;
    lonk_twin = twin;
    if (!twin) twin_reset();
    dress_slot = -1;
    dress_left = 1;
}

static void rival_save(void) {
    rv.kind = lonk_kind;
    rv.home = lonk_home;
    rv.brain = lonk_brain;
    rv.left = lonk_phase_left;
    rv.gifted = lonk_gifted;
    rv.emoted = lonk_emoted;
    rv.speed = stalk_speed;
    rv.stop = stalk_stop;
    rv.twin = lonk_twin;
    rv.outfit = lonk_outfit;
    if (!stalk_left || rv.kind == LONK_DUEL || rv.kind == LONK_MAD) {
        rv.kind = rv.home = LONK_BUDDY;
        rv.brain = 0;
    }
}

static void rival_transition(int phase) {
    rv.phase = phase;
    rv.elapsed = 0;
    rv.hiding = rv.emote = rv.moves = 0;
    duel_bow = lonk_emote_left = test_impact = 0;
    lonk_brain = 0;
    lonk_home = -1;
    int mood = phase == RV_ACTIVE ? LONK_DUEL : phase == RV_BEHIND ? LONK_BEHIND :
               phase == RV_REST ? LONK_BUDDY : phase == RV_HIDE ? LONK_HIDE : LONK_STAY;
    lonk_enter(mood, 216000000);
    if (phase == RV_LOST) rv.reward = 1;
    if (phase == RV_REST || phase == RV_LOST || phase == RV_WON || phase == RV_WARN) sheathe_request = 1;
    if (rv.disguise) rival_look(phase != RV_REST);
    lonk_say("[survey] lonk: rival: %s hp=%d apples=%d\n",rv_names[phase],rv.health.hp,rv.health.apples);
}

static void rival_end(void) {
    rv.strike = 0;
    if (!rv.phase) return;
    if (rv.reward) lonk_say("[survey] lonk: rival reward cancelled before spawn\n");
    if (rv.disguise) rival_look(0);
    lonk_brain = rv.brain;
    lonk_home = rv.home;
    stalk_speed = rv.speed;
    stalk_stop = rv.stop;
    lonk_enter(rv.kind,rv.left);
    lonk_gifted = rv.gifted;
    lonk_emoted = rv.emoted;
    duel_bow = lonk_emote_left = test_impact = 0;
    rv = (struct rival_session){.cooldown=10, .cleanup=1};
    lonk_say("[survey] lonk: rival: end\n");
}

/* Read all four body slots before advancing a rivalry or handling cuts.
   Leave normal slot history updates to the command pass below. */
static int rival_recall(const char *cmd,char history[4][48]) {
    for (int i=0;i<4 && cmd;i++) {
        if (!slot_is(cmd,history[i]) && (slot_is(cmd,"HorseCall") || slot_is(cmd,"CallComeon"))) {
            rv.strike=0;
            if (rv.phase) {
                sound_reply(0);
                rival_end();
                whistle_left=0; whistle_debounce=10;
            } else if (!whistle_debounce) {
                whistle_debounce=10;
                int twice=lonk_kind==LONK_BUDDY && whistle_left;
                sound_reply(!twice);
                whistle_left=twice ? 0 : 300;
                if (twice) lonk_enter(LONK_STAY,216000000);
                else if (lonk_kind!=LONK_BUDDY) lonk_enter(LONK_BUDDY,900);
            }
            rv.cleanup=1;
            return 1;
        }
        cmd=strchr(cmd,'|');
        if (cmd) ++cmd;
    }
    return 0;
}

static void rival_begin(int phase) {
    /* WARN inherits the snapshot taken before the first prank. */
    if (phase != RV_WARN) rival_save();
    rv.strike = 0;
    rv.nemesis = phase == RV_HIDE;
    rv.disguise = phase != RV_ACTIVE || !rv.twin;
    rv.health = (struct rival_health){.apples=2};
    coop_active = 0;
    rival_transition(phase);
}

static int rival_provoke(void) {
    if (rv.phase || rv.debounce || rv.cooldown || dress_left) return 0;
    rv.debounce=.25f;
    if (rv.strike) { rival_begin(RV_WARN); return 0; }
    rival_save();
    rv.strike=4;
    return 1;
}

/* Check identity even with frozen animation clocks. */
static void rival_validate(uintptr_t player) {
    if (!rv.phase) return;
    uintptr_t body = 0;
    for (unsigned i=0; i<stalker_count; ++i)
        if (is_lonk_name(stalkers[i].name)) body = stalkers[i].actor;
    if (!rv.body && !body && stalk_left && (spawn_left || request.kind || lonk_respawn_left)) return;
    uint32_t pid, bid;
    if (!player || !body || !stalk_left || !read_mem(player+16,&pid,4) || !read_mem(body+16,&bid,4) ||
        (rv.body && (rv.player != player || rv.body != body || rv.pid != pid || rv.bid != bid))) {
        rival_end();
        return;
    }
    int life = melee_life(player);
    if (!life && rv.phase != RV_WON) {
        if (rv.phase == RV_ACTIVE && rv.health.max) rival_transition(RV_WON);
        else rival_end();
    } else if (rv.phase == RV_WON && life > 0) rival_end();
    else if (life < 0 && rv.phase != RV_WON) rival_end();
}

static int rival_clear(const float *a,const float *p) {
    float from[]={a[0],a[1]+1.4f,a[2]}, to[]={p[0],p[1]+1,p[2]};
    return bow_terrain(from,to);
}

static int rival_peek(const float *a,const float *p) {
    float best = -INFINITY;
    for (int i=0; i<16; ++i) {
        float d = i<8 ? 1.5f : 3, dx = cosf(i*.78539816f), dz = sinf(i*.78539816f);
        float b[3]={a[0]+dx*d,0,a[2]+dz*d}, range=hypotf(b[0]-p[0],b[2]-p[2]);
        if (range<7 || range>18 || path_free(a,dx,dz,d)<d ||
            !ray_height(b[0],b[2],a[1]+2,a[1]-3,&b[1]) || fabsf(b[1]-a[1])>.8f ||
            b[1]<=best || !rival_clear(b,p)) continue;
        best=b[1]; rv.goal[0]=b[0]; rv.goal[1]=b[2];
    }
    return isfinite(best);
}

static void rival_tick(uintptr_t player,const float *p,const float *a,uint64_t frame) {
    rv.cooldown = fmaxf(0,rv.cooldown-lonk_dt);
    rv.strike = fmaxf(0,rv.strike-lonk_dt);
    rv.debounce = fmaxf(0,rv.debounce-lonk_dt);
    if (!rv.phase) return;
    float off=hypotf(a[0]-p[0],a[2]-p[2]);
    if (!rv.body) {
        for (unsigned i=0;i<stalker_count;i++)
            if (is_lonk_name(stalkers[i].name)) rv.body=stalkers[i].actor;
        rv.player=player;
        if (!rv.body || !read_mem(player+16,&rv.pid,4) || !read_mem(rv.body+16,&rv.bid,4)) { rival_end(); return; }
        rv.health.hp=rv.health.max=melee_life(player);
        if (rv.health.hp<=0) { rival_end(); return; }
    } else if (arrow_distance(rv.last,p)>20) { rival_end(); return; }
    memcpy(rv.last,p,sizeof rv.last);
    rv.elapsed += lonk_dt;
    rv.total += lonk_dt;
    rv.away = off>35 ? rv.away+lonk_dt : 0;
    rv.unsafe = lonk_swim || lonk_climb || lonk_air ? rv.unsafe+lonk_dt : 0;
    rv.blocked = off>35;
    int result = rv.phase == RV_LOST || rv.phase == RV_WON;
    if (rv.away >= 3 || rv.unsafe >= 4 || (!result && (rv.total >= 90 || (rv.nemesis && lonk_enemy_left)))) {
        rival_end();
        return;
    }
    float dist=hypotf(a[0]-rv.goal[0],a[2]-rv.goal[1]);
    switch (rv.phase) {
    case RV_WARN: case RV_LOST: case RV_WON:
        if (!rv.emote) rv.emote=lonk_emote_start(rv.phase==RV_WARN ? GAIT_SURPRISE : rv.phase==RV_LOST ? GAIT_SULK : GAIT_LOOKUP);
        if (rv.reward && gift_submit(player,p,frame,"Item_Fruit_A")) rv.reward=0;
        if (rv.phase==RV_WARN && rv.elapsed>=.9f) rival_transition(RV_ACTIVE);
        else if (rv.phase!=RV_WARN && rv.elapsed >= (rv.phase==RV_LOST ? 2.5f : 1.25f)) rival_end();
        break;
    case RV_HIDE:
        if (!rv.hiding && (rv.hiding=lonk_pick_hide(a,p,rv.goal))) break;
        if (!rv.hiding || dist<.8f || rv.elapsed>=6)
            rival_transition(melee_ff>=0 && rival_peek(a,p) ? RV_PEEK : RV_BEHIND);
        break;
    case RV_PEEK: {
        uintptr_t eu=pouch_eu(player);
        if (off<4 || !eu || !eu_link_actor(eu,3) || melee_ff<0) rival_transition(RV_BEHIND);
        else if (dist<.6f || rv.elapsed>=2) {
            rv.shot=0;
            rival_transition(off>=6 && off<=35 && rival_clear(a,p) ? RV_ACTIVE : RV_BEHIND);
        }
        break;
    }
    case RV_BEHIND:
        if (off<3 || rv.elapsed>=3) { rv.shot=1; rival_transition(RV_ACTIVE); }
        break;
    case RV_ACTIVE:
        if (rv.nemesis && (rv.elapsed>=18 || rv.moves>=2)) {
            rv.health.retreat=0;
            if (++rv.bursts>=2) rival_end();
            else rival_transition(RV_REST);
        }
        break;
    case RV_REST:
        if (rv.elapsed>=30) {
            if (off<=20) rival_transition(RV_HIDE);
            else rival_end();
        }
        break;
    }
}
#endif

static void lonk_step(uint64_t frame, uintptr_t player);

/* Persistent motion and combat history shared by several phases. Like the
   phase-local timers, these reset on reload. */
static float player_speed, player_pace, player_climb, lonk_speed, mv[2];
static float face[2] = {0, 1};
static int player_sprinting, to_goto;
static struct missed_swing miss;
static float dodge_age, recover, launch[2];
static unsigned match_serial;
static float match_g;
static int deep_fall;
static unsigned pushed_left;   /* While being shoved, use actual speed for gait. */

/* Shared by targeting, reactions, contact and gait selection. */
    static struct {
        float clock, recovery, duration, recoil[2], pressure, chain, read_charge, counter, guard_age;
        int reverse, reaction, hits, tagged, committed, move, evade, dead;
        struct rival_health health;
        float cooldown, opening, heading[2], travel;
        float spin_wait, brace, after_burst, last_gap;
        int disengage, heavy, finish, punished;
        unsigned sequence;
        uintptr_t owner, twin;
        uint32_t target_id, warned;
        float guard_dir[2], riposte, parry_cd;
    } duel;

/* These observations are local to a single encounter. Keep the blast axis
   fixed at release even if Link immediately turns to the next opponent. */
static struct {
    float bow_hold, blast, origin[3], tx, tz;
    int released, spin, rescue, pincer, flanking, intercept, hold;
    uint32_t rescued, flank_id;
    uint64_t flank_frame;
    unsigned flank_misses;
} coop_plan;

#if defined(TOTK_GAME_V143)
static struct rival_health ally_health;
#endif

/* Scratch for one tick. The player sample and command buffer stay valid
   through placement, including pointers to individual attack commands. */
struct step_ctx {
    uint64_t frame;
    uintptr_t player;
    uint32_t id;
    float p[3], fx, fz, bow_dy, moved_p, across, along, pvx, pvz;
    int player_changed, changed, discontinuity;
    char all[400];
    struct travel_input travel;
    char (*your_cmds)[48];
    int escort, ride_run, crouch, follower, whistle_consumed, quiet;

    /* Intent and team observations. */
    float low_target[3], target[3], lens[2];
    float speed, stop, off, ready, range_to_foe;
    int coop, medic, passage, silent, camera, lens_ok, roll, hp, combat_mood, reset_team, focus;
    int face_player, buddy_face, entering, relocated, execute, hp_loss, victory, soul_gait, look_away;
    struct wl_input cues;
    unsigned edges;
    struct coop_track *foe_track;
    struct pack_read pack;
    const struct coop_profile *profile;
    const float *foe;

    /* Reactions, motion and support for the selected pose. */
    const char *attack;
    int follows_low, follows_lock, bow_time, companion_clip, grounded_low, side_step, flip;
    int dueling, cut, heavy;
    int airborne_cut, bow, air_bow, shot, locking, safe, watch_throw;
    int planted, launch_dive, flying, touchdown, stopping, braking, settling, lift_cut;
    float speed_before, dx, dz, want_v, room, floor_y, flight_y, mx, mz, moved;
    float hx, hz, prior_yaw, ground;
    const char *ground_src;
};

static int step_clock_and_player(struct step_ctx *ctx) {
    uint64_t frame = ctx->frame;
    uintptr_t player = ctx->player;

    {
        static uint64_t last_ns;
        static float last_clock = -1;
        static uintptr_t last_body;
#ifdef LONK_TARGET_GUEST
        GUEST_CACHE_VAL(float, last_clock, -1);
        GUEST_CACHE(last_body); GUEST_CACHE(last_ns);
#endif
        if (resume_world) {
            last_ns = last_body = 0;
            last_clock = -1;
            bow_clock_scale = 1;
            lonk_body = 0;   /* pouch_gait reacquires the slot without restarting the gait */
            swim_burst = 0;
            fit_frame = 0;
        }
        uint64_t now_ns = lonk_step_time_ns();
#ifdef LONK_TARGET_GUEST
        /* A failed adapter sample switches to the frame-number epoch. */
        if (guest_clock_rebase) last_ns = 0;
        guest_clock_rebase = 0;
#endif
        float wall = last_ns && now_ns > last_ns ? (float)((now_ns - last_ns) / 1e9) : 1 / 60.0f, dt = wall, clock = -1;
        last_ns = now_ns;
        if (lonk_body) read_mem(lonk_body + 0x1ec, &clock, sizeof clock);
        static int bridged;
        GUEST_CACHE(bridged);
        if (lonk_body && lonk_body == last_body && last_clock >= 0 && clock > last_clock) {   /* (a new clip starts its clock over) */
            bridged=0;
            float anim = (clock - last_clock) / 30;
            bow_clock_scale = anim > 0 && anim < wall * .4f ? fminf(24.f, wall / anim) : 1.f;
            if (anim > lonk_dt * 0.5f && anim < lonk_dt * 2) dt = anim;
        }
        else if (lonk_body && lonk_body==last_body && clock>=0 && wall<=1.f/15 &&
                 lonk_gait==GAIT_BOW_AIR_AIM && !bridged) bridged=1;
        else bow_clock_scale=1;
        last_clock = clock;
        last_body = lonk_body;
        lonk_dt = fminf(fmaxf(dt, 1 / 120.0f), 1 / 15.0f);   /* (a hitch doesn't fling him) */
        lonk_dt_wall = wall;
        static float carry;
#ifdef LONK_TARGET_GUEST
        GUEST_CACHE(carry);
#endif
        carry += lonk_dt * 60;
        lonk_ticks = (unsigned)carry; carry -= (float)lonk_ticks;
    }
    float *p = ctx->p, rot[9];
    if (!read_mem(player + ACTOR_POS, p, sizeof ctx->p) || !read_mem(player + ACTOR_ROT, rot, sizeof rot)) return 0;
    float fx = rot[2], fz = rot[8], flen = sqrtf(fx * fx + fz * fz);
    if (!isfinite(flen) || flen < 0.1f) { fx = 0; fz = 1; } else { fx /= flen; fz /= flen; }
    /* the player's speed (m/s, smoothed), for walking beside him */
    static float last_p[3];
    static unsigned fast_for;
    static uintptr_t last_player;
    static uint32_t last_id;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(last_p);
    GUEST_CACHE(fast_for);
    GUEST_CACHE(last_player);
    GUEST_CACHE(last_id);
#endif
    uint32_t id;
    if (!valid_xyz(p) || !read_mem(player + 0x10, &id, sizeof id)) return 0;
    int player_changed=last_player!=player || last_id!=id;
    int changed=resume_world || player_changed;
    if (resume_world) memset(&miss,0,sizeof miss);
    if (changed) {
        resume_world = 0;
        memcpy(last_p, p, sizeof last_p);
        last_player = player;
        last_id = id;
        player_speed = player_pace = player_climb = lonk_speed = mv[0] = mv[1] = 0;
        fast_for = player_sprinting = 0;
        lonk_you_moved = whistle_left = whistle_debounce = 0;
#if defined(TOTK_GAME_V143)
        rv.strike = 0;
        wl_stop();
        wl.primed=wl.prop.key=wl.sightings=wl.still=wl.request=0;
#endif
    }
    float bow_dy = p[1] - last_p[1];
    float moved_p = hypotf(p[0] - last_p[0], p[2] - last_p[2]);
    /* you jumped 15 m in a frame: a respawn after dying (an autosave can be far off) or a load. He'd sprinted over from
       where you died (tested: pop next to me) */
    if (moved_p > 15) lonk_you_moved = 30;
#if defined(TOTK_GAME_V143)
    if (moved_p > 15 || fabsf(bow_dy) > 15) {
        rv.strike = 0;
        whistle_left = whistle_debounce = 0;
    }
#endif
    player_speed += ((moved_p > 2 ? 0 : moved_p / lonk_dt) - player_speed) * ease(0.2f);
    if (lonk_fake_run) { lonk_fake_run = tick_down(lonk_fake_run); player_speed = fmaxf(player_speed, 8.0f); }   /* (a test: you count as running) */
    /* for copying your run or sprint beside you: your speed over about half a second, and a wide gap between the two,
       or every dip in your sprint flipped his clip (and each flip restarts it) */
    player_pace += (player_speed - player_pace) * ease(0.04f);
    /* how fast you climb, over half a second (a jump's up and down cancel out): up stairs your run was 4.3 m/s along the
       ground and your sprint 6.5, under the sprint line, so he ran on beside your sprint (tested). Counted climbing, both
       come out as on the flat (run 5.7, sprint ~8.6) */
    player_climb += ((moved_p > 2 ? 0 : (p[1] - last_p[1]) / lonk_dt) - player_climb) * ease(0.04f);
    float sprint_speed = player_speed * (1 + 0.65f * fminf(fmaxf(player_climb / fmaxf(player_speed, 1), 0), 0.8f));
    lonk_pace += (player_speed - lonk_pace) * ease(0.01f);
    lonk_still = player_speed < 0.3f ? lonk_still + lonk_ticks : 0;
#if defined(TOTK_GAME_V143)
    if (!(wl.sample=tick_down(wl.sample))) {
        wl.sample=60;
        uintptr_t global = read_ptr(survey_main + 0x395ea40), state = global ? read_ptr(global) : 0;
        uint64_t flags = 0;
        int bits=state && read_mem(state + 0x658, &flags, sizeof flags) ? (int)(flags >> 39 & 3) : -1;
        lonk_climate=bits>0;
        wl_weather(bits);
    }
#endif
    /* your sprint counts from a tenth of a second of sprint speed, not from your half-second pace (that left him a second
       in his run clip at nearly double speed, tested); a dip in your sprint still needs your pace down too */
    /* (your sprint here was 7.0 to 7.4, under the old 7.6 line: beside you he ran his run clip at sprint speed, seen. Your
       run is 5.7, 6.1 with a speed dish) */
    fast_for = sprint_speed > 6.7f ? fast_for + lonk_ticks : 0;
    if (player_pace > 6.7f || fast_for >= 6) player_sprinting = 1;
    else if (player_pace < 6.2f && sprint_speed < 6.4f) player_sprinting = 0;
#if defined(TOTK_GAME_V143)
    float across = fx*(p[2]-last_p[2]) - fz*(p[0]-last_p[0]);
    float along = fx*(p[0]-last_p[0]) + fz*(p[2]-last_p[2]);
#endif
    char *all = ctx->all;
    anim_cmds(player,all,sizeof ctx->all);
    struct travel_input travel=travel_read(all);
    float pvx=(p[0]-last_p[0])/lonk_dt,pvz=(p[2]-last_p[2])/lonk_dt;
    static uint64_t last_frame;
    GUEST_CACHE(last_frame);
    int discontinuity=changed || frame!=last_frame+1 || moved_p>2 || fabsf(bow_dy)>2 ||
                      lonk_dt_wall>1.f/15 || !isfinite(lonk_dt_wall);
    last_frame=frame;
    memcpy(last_p, p, sizeof last_p);

    ctx->fx = fx; ctx->fz = fz; ctx->id = id; ctx->player_changed = player_changed;
    ctx->changed = changed; ctx->bow_dy = bow_dy; ctx->moved_p = moved_p;
    ctx->across = across; ctx->along = along; ctx->travel = travel; ctx->pvx = pvx;
    ctx->pvz = pvz; ctx->discontinuity = discontinuity;
    return 1;
}

enum soul_event { SOUL_NONE, SOUL_CALL, SOUL_ACK, SOUL_MISHAP, SOUL_POKE, SOUL_WIN, SOUL_STOLEN };
static struct {
    enum soul_event event;
    unsigned left, call_cd, mishap_cd, poke_cd, idle, snacks, wait;
    int whistle, camera, photo, snack, hop, poke_stowed;
    float anchor[3];
} soul;

static void soul_interrupt(void) {
    soul.event=SOUL_NONE;
    soul.left=soul.idle=0;
}

static int is_horse_name(const char *name) {
    return !strncmp(name,"GameRomHorse",12) ||
           (!strncmp(name,"Horse_",6) && strncmp(name,"Horse_Link_Mane",15));
}

static int pillion_track(const struct step_ctx *ctx,uintptr_t mount,uint32_t id) {
    const float *p=ctx->p;
    float pos[3], rot[9], up[3], fwd[3];
    if (!read_mem(mount+ACTOR_POS,pos,sizeof pos) || !valid_xyz(pos) ||
        wl_dist(pos,p)>2 || fabsf(pos[1]-p[1])>3 || p[1]-pos[1]<1.2f ||
        !read_mem(mount+ACTOR_ROT,rot,sizeof rot) || !pillion_basis(rot,up,fwd) ||
        !coop_id(mount,id)) return 0;

    float yaw=atan2f(fwd[0],fwd[2]), yaw_rate=0, step[3]={0};
    int continuous=pillion.active && pillion.has_prev;
    if (continuous) {
        for (int i=0;i<3;i++) step[i]=p[i]-pillion.mount_prev[i];
        if (hypotf(hypotf(step[0],step[1]),step[2])>3.0f) {
            continuous=0;
            step[0]=step[1]=step[2]=0;
        }
    }
    /* Lead by one full rendered frame (survey_force lands on frame+1), even across
       wall-clock stutters where the game still advances one fixed horse step. */
    float dt_lead=fminf(lonk_dt,.05f);
    float dt_speed=fminf(lonk_dt,1.f/28);
    if (continuous) yaw_rate=remainderf(yaw-atan2f(face[0],face[1]),6.2831853f)/dt_speed;
    for (int i=0;i<3;i++) {
        pillion.mount_vel[i]=continuous ? step[i]/dt_lead : 0;
        pillion.mount_prev[i]=p[i];
    }
    float speed=continuous ? hypotf(step[0],step[2])/dt_speed : 0;
    pillion_classify_motion(speed,yaw_rate,&pillion.gear,&pillion.curve);
    /* Anchor to Link's live saddle root (ctx->p) along the horse's basis and
       lift slightly onto the croup while moving so hips clear the horse's back. */
    float up_off=pillion.gear ? .10f : .04f;
    pillion_saddle_pose(p,rot,pillion.mount_vel,dt_lead,.60f,up_off,lonk_anchor,&yaw);
    face[0]=sinf(yaw); face[1]=cosf(yaw);
    pillion.mount=mount; pillion.mount_id=id;
    pillion.miss=0;
    pillion.has_prev=pillion.active=1;
    return 1;
}

/* Check the cached generation before reading the transform and again
   after it. Even on the first frame past grace, try the direct read first. */
enum { PILLION_GRACE=6 };
static int pillion_sample(const struct step_ctx *ctx) {
    if (pillion.active) {
        if (pillion.mount!=ctx->player && coop_id(pillion.mount,pillion.mount_id) &&
            pillion_track(ctx,pillion.mount,pillion.mount_id)) return 1;
        if (pillion.miss<PILLION_GRACE) return 0;
    }
    const float *p=ctx->p;
    float from[]={p[0],p[1]+.4f,p[2]}, to[]={p[0],p[1]-2,p[2]}, hit[3];
    uint64_t saved=ray_layers;
    ray_layers=0xfffcffff00000003ull;
    uintptr_t mount=ray_cast(from,to,hit,NULL) ? ray_hit_actor() : 0;
    ray_layers=saved;
    uint32_t id=0;
    char name[64];
    if (mount && mount!=ctx->player && read_mem(mount+0x10,&id,sizeof id) && id &&
        actor_name_at(mount,name) && is_horse_name(name) && pillion_track(ctx,mount,id))
        return 1;
#ifndef LONK_TEST_HOST
    /* Raycasts can miss or hit Link's own mane proxy. Fall back to the live
       actor tree once every few frames while looking for a mount. */
    static uint64_t last_tree;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(last_tree);
#endif
    if (ctx->frame >= last_tree + 6 || ctx->frame < last_tree) {
        last_tree = ctx->frame;
        uintptr_t root = fuse_root(ctx->player + 0x390), stack[256], best = 0;
        uint32_t best_id = 0;
        float best_d = 2.0f;
        unsigned sp = 0, seen = 0;
        if (root) stack[sp++] = root;
        while (sp && seen < 30000) {
            uintptr_t nd = stack[--sp]; seen++;
            uintptr_t c0 = fuse_node_ok(read_ptr(nd)), c1 = fuse_node_ok(read_ptr(nd + 8));
            if (c0 && sp < 255) stack[sp++] = c0;
            if (c1 && sp < 255) stack[sp++] = c1;
            uintptr_t a = nd - 0x390;
            float q[3];
            uint32_t aid = 0;
            if (a == ctx->player || !read_mem(a + ACTOR_POS, q, sizeof q) || !valid_xyz(q)) continue;
            float d = wl_dist(q, p);
            if (d > best_d || fabsf(q[1] - p[1]) > 3.0f) continue;
            if (!actor_name_at(a, name) || !is_horse_name(name) || !read_mem(a + 0x10, &aid, sizeof aid) || !aid) continue;
            best = a; best_id = aid; best_d = d;
        }
        if (best && pillion_track(ctx, best, best_id)) return 1;
    }
#endif
    return 0;
}

static int pillion_step(const struct step_ctx *ctx,int allowed) {
    static float landing[3];
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(landing);
#endif
    int horse=ctx->travel.ride==1;
    uintptr_t him=0;
    for (unsigned i=0;i<stalker_count;i++)
        if (is_lonk_name(stalkers[i].name)) him=stalkers[i].actor;
    if (!allowed || !him || him==ctx->player || !survey_force || ctx->travel.ride==2) {
        pillion=(struct pillion_state){0};
        return 0;
    }
    int mounted=pillion.active;
    int sample=!pillion.dismount && horse && lonk_pillion && pillion_sample(ctx);
    if (!sample && mounted && horse && lonk_pillion && pillion.miss<PILLION_GRACE) {
        /* Hold the last safe seat. A gap is not a single velocity sample. */
        pillion.miss++;
        pillion.has_prev=0;
    } else if (sample) {
        if (!mounted) {
            lonk_reset_motion();
            if (lonk_twin && (lonk_armed || lonk_bow || lonk_shield)) sheathe_request=1;
            ride=(struct ride_state){.kind=1};
            trip_v1.kind=1; trip_v1.owner=ctx->id;
            trail_count=0;
            wl_stop();
            soul_interrupt();
            bow_cancel();
            coop_active=lonk_enemy_left=duel.committed=dodge=lonk_sneak=0;
            memset(&coop_plan,0,sizeof coop_plan);
            memset(&team,0,sizeof team);
            whistle_left=whistle_debounce=0;
            coop_select(NULL);
        }
    } else if (mounted) {
        /* While Link is still up on the saddle, start the dry route at
           floor height. Never use the saddle itself as a landing site. */
        float origin[3];
        memcpy(origin,ctx->p,sizeof origin);
        int dry=horse && ride_ground(ctx->p,face[0],face[1],2.8f,&origin[1]);
        int side=3, drop=0;
        if (ride_return(origin,face[0],face[1],landing)) {
            float right=(landing[0]-origin[0])*(-face[1])+(landing[2]-origin[2])*face[0];
            side=right>0 ? 2 : 1;
        } else if (!ride_landing(origin,-2.8f*face[0],-2.8f*face[1],landing)) {
            if (!dry) dry=dry_point(origin[0],origin[2],origin[1],2.8f,&origin[1]);
            drop=!dry;
            memcpy(landing,dry ? origin : lonk_anchor,sizeof landing);
            ride.parked=0;
        }
        pillion=(struct pillion_state){.dismount=side,.dismount_left=.45f,.drop=drop};
        lonk_reset_motion();
    } else if (!pillion.dismount) return 0;

    if (pillion.dismount) {
        float t=fminf(1,lonk_dt/pillion.dismount_left);
        for (int i=0;i<3;i++) lonk_anchor[i]+=t*(landing[i]-lonk_anchor[i]);
        pillion.dismount_left-=lonk_dt;
        if (pillion.dismount_left<=0) {
            pillion.dismount=0;
            if (pillion.drop) { lonk_air=1; vy=0; }
            if (!horse && !ride.parked) { trip_v1.kind=0; ride=(struct ride_state){0}; }
            return 0;
        }
    }
    ride_stowed=1;
    lonk_emote_left=0;
    lonk_v=lonk_speed=mv[0]=mv[1]=0;
    pouch_gait(GAIT_IDLE,0,ctx->frame);
    float x=face[0],z=face[1];
    float matrix[]={z,0,x,lonk_anchor[0], 0,1,0,lonk_anchor[1], -x,0,z,lonk_anchor[2]};
    survey_force((void *)him,matrix,!mounted && pillion.active ? 0 : 1);
    return 1;
}

static int step_ride_and_surf(struct step_ctx *ctx) {
    uint64_t frame = ctx->frame;
    uintptr_t player = ctx->player;
    float *p = ctx->p;
    float fx = ctx->fx, fz = ctx->fz;
    uint32_t id = ctx->id;
    int player_changed = ctx->player_changed;
    float bow_dy = ctx->bow_dy, moved_p = ctx->moved_p;
    char *all = ctx->all;
    struct travel_input travel = ctx->travel;
    float pvx = ctx->pvx, pvz = ctx->pvz;
    int discontinuity = ctx->discontinuity;

    int escort=0, ride_run=0;
    static float stealth;
    GUEST_CACHE(stealth);
    int crouch=travel.quiet || test_step || test_sneak;
    if (lonk_brain && !rv.phase && (crouch || travel.ride) &&
        (lonk_kind==LONK_FIGHT || lonk_kind==LONK_SPAR)) lonk_enter(LONK_BUDDY,120);
    int follower=lonk_kind==LONK_BUDDY || (lonk_kind==LONK_FIGHT && (!coop_active || travel.ride==1)) || lonk_kind==LONK_STALK || lonk_kind==LONK_BEHIND;
    if (crouch) stealth=.30f;
    else if (!travel.missing) stealth=fmaxf(0,stealth-lonk_dt);
    if (discontinuity) {
        ride.stable=ride.dry=0;
        ascent=(struct ascent){0}; arc.gravity=0;
        sail=(struct flight){0}; draw=(struct air_draw){0}; watching=(struct throw_watch){0};
        ride.count=ride.head=0;
        if (moved_p>2 || fabsf(bow_dy)>2) trail_count=0;
    }
    if (ctx->changed || moved_p>2 || fabsf(bow_dy)>2) {
        pillion=(struct pillion_state){0};
        memset(&soul,0,sizeof soul);
        memset(&coop_plan,0,sizeof coop_plan);
    }
    if (trip_v1.kind && trip_v1.owner!=id) {
        ride=(struct ride_state){0};
        trip_v1.kind=0;
    }
    stalkers_check();
    for (unsigned i = 0; i < stalker_count;) {
        float pos[3];
        if (!read_mem(stalkers[i].actor + ACTOR_POS, pos, sizeof pos) || !valid_xyz(pos)) { ++i; continue; }
        if (!lonk_anchored) { memcpy(lonk_anchor, pos, sizeof pos); lonk_anchored = 1; }
        ++i;
    }
    if (!stalker_count || !lonk_anchored) {
        pillion=(struct pillion_state){0};
        return 0;
    }
#if defined(TOTK_GAME_V143)
    if ((travel.ride==1 || pillion.active || pillion.dismount) &&
        pillion_step(ctx,ground_mode==GROUND_TERRAIN && follower && !rv.phase && !test_lock &&
                     !test_combo && !surf.pose && lonk_pose<0)) return 0;
#endif
    /* Mount handling runs before recording footsteps or dispatching surf. */
    if (ground_mode==GROUND_TERRAIN && follower && !rv.phase && !test_lock && !test_combo &&
        (travel.ride || trip_v1.kind)) {
        if (!ride.kind && trip_v1.kind) { ride.kind=trip_v1.kind; ride.parked=1; }
        float h=0,gap=hypotf(lonk_anchor[0]-p[0],lonk_anchor[2]-p[2]);
        int dry=!discontinuity && (travel.ride || travel.foot) &&
                ride_ground(p,fx,fz,travel.ride ? 2.8f : .35f,&h);
        int foot=dry && travel.foot && fabsf(bow_dy)<lonk_dt && player_speed<9;
        int action=ride_tick(&ride,travel.ride,dry,foot,gap,lonk_dt);
        trip_v1.kind=ride.kind; trip_v1.owner=id;
        escort=1;
        ride_run=action==1;
        if (travel.ride && dry && !ride.parked) ride_record(&ride,p,h);
        if (action==2 && !lonk_air && !lonk_climb && !lonk_swim) {
            float site[3];
            int close=gap<=12 && fabsf(lonk_anchor[1]-h)<1 &&
                      route_clear(lonk_anchor,p[0]-lonk_anchor[0],p[2]-lonk_anchor[2],0);
            if (close || ride_return(p,fx,fz,site)) {
                lonk_reset_motion();
                if (!close) memcpy(lonk_anchor,site,sizeof site);
                ride=(struct ride_state){0}; trip_v1.kind=0;
                trail_count=0; lonk_speed=mv[0]=mv[1]=0;
                lonk_say("[survey] lonk: ride ended, %s\n",close ? "jog back" : "reunited");
            }
        }
        lonk_jump_aimed=lonk_jump_tries=0;
        if (!lonk_air) lonk_jump=lonk_emote_left=0;
    } else if (!follower || ground_mode!=GROUND_TERRAIN) {
        ride=(struct ride_state){0}; trip_v1.kind=0;
    }
    /* footsteps: a new one every 25 cm the player moves */
    unsigned last = (trail_head + TRAIL_MAX - 1) % TRAIL_MAX;
    if (!escort && (!trail_count || hypotf(p[0] - trail[last][0], p[2] - trail[last][2]) > (crouch ? .12f : .25f))) {
        memcpy(trail[trail_head], p, sizeof ctx->p); trail_head = (trail_head + 1) % TRAIL_MAX;
        if (trail_count < TRAIL_MAX) trail_count++;
    }
#if defined(TOTK_GAME_V143)
    int recalling_rival=rv.phase || lonk_kind==LONK_DUEL || coop_active;
    /* A photo whistle advances the pose without changing the mood. */
    if (lonk_kind==LONK_PHOTO && !rv.phase) travel.whistle=0;
    static char your_cmds[4][48];
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(your_cmds);
#endif
    whistle_left=tick_down(whistle_left);
    whistle_debounce=tick_down(whistle_debounce);
    gift_retry=tick_down(gift_retry);
    int whistle_consumed=travel.whistle && rival_recall(all,your_cmds);
    if (whistle_consumed) bow_cancel();
    float travel_speed=hypotf(pvx,pvz);
    if (whistle_consumed && wl_dist(p,lonk_anchor)<4.5f) {
        sound_reply(0);  /* the near reply owns its own delay and cooldown */
        if (recalling_rival) soul.whistle=1;
    }
    int track=travel_speed>2 && travel_speed<40 && !surf.forced && !surf.request;
    if (board_step(frame,player,all,p,track?pvx/travel_speed:fx,track?pvz/travel_speed:fz,travel_speed,player_changed || moved_p>2 || fabsf(bow_dy)>2 || lonk_test_land>0 || escort || travel.sail || travel.ride ||
                   rv.phase || travel.whistle || ground_mode!=GROUND_TERRAIN)) {
        soul_interrupt();
        face[0]=sinf(surf.yaw);
        face[1]=cosf(surf.yaw);
        lonk_v=lonk_speed=mv[0]=mv[1]=0;
        return 0;
    }
    if (!whistle_consumed) rival_tick(player,p,lonk_anchor,frame);
#endif
    ctx->quiet = stealth > 0;

    ctx->escort = escort; ctx->ride_run = ride_run; ctx->crouch = crouch;
    ctx->follower = follower; ctx->whistle_consumed = whistle_consumed;
    ctx->your_cmds = your_cmds;
    return 1;
}

static void coop_orders(const struct step_ctx *ctx,int focus,int hp,int enabled) {
    if (!enabled || team.quiet) {
        memset(&coop_plan,0,sizeof coop_plan);
        return;
    }
    const float *p=ctx->p;
    float fx=ctx->fx,fz=ctx->fz;
    coop_plan.bow_hold=bow_pose(ctx->all,0)==GAIT_BOW_AIM ? coop_plan.bow_hold+lonk_dt : 0;
    coop_plan.spin=slot_is(ctx->all,"ChargeLSwordSpin");
    coop_plan.blast=fmaxf(0,coop_plan.blast-lonk_dt);
    int released=ctx->travel.throwing==THROW_RELEASE;
    if (released && !coop_plan.released) {
        coop_plan.blast=.7f;
        memcpy(coop_plan.origin,p,sizeof coop_plan.origin);
        coop_plan.tx=fx; coop_plan.tz=fz;
    }
    coop_plan.released=released;
    coop_plan.flanking=coop_plan.hold=coop_plan.intercept=coop_plan.pincer=coop_plan.rescue=0;
    int hurt=team.hurt || (hp>0 && hp<=8) || strstr(ctx->all,"Damage") || strstr(ctx->all,"Ragdoll");
    int count=0, attacker=-1;
    float best=INFINITY;
    for (int i=0;i<8;i++) {
        const struct coop_track *t=&team.tracks[i];
        if (!coop_live_track(t)) continue;
        ++count;
        float gap=wl_dist(t->pos,p)-spacing[t->kind].body;
        if (!hurt || gap>8 || !spacing[t->kind].close || fabsf(t->pos[1]-p[1])>2.5f) continue;
        float score=gap-(t->targeting==1 ? 10 : t->closing ? 2 : 0);
        if (score<best) { best=score; attacker=i; }
    }
    int pick=attacker;
    if (pick<0 && coop_plan.bow_hold>.35f) {
        pick=coop_overwatch_rusher(p,fx,fz,coop_plan.bow_hold);
        coop_plan.intercept=pick>=0;
    }
    int locked=focus && !strncmp(ctx->all,"LockOn",6);
    if (pick<0 && locked && count>=2) pick=coop_pack_split(p,fx,fz,focus);
    /* Never turn a swing already in flight toward a different enemy. */
    if (pick>=0 && !(coop_active && duel.committed)) {
        struct coop_track *t=&team.tracks[pick];
        if (team.selected!=t) bow_cancel();
        coop_select(t);
        t->intent=fmaxf(t->intent,.5f);
    }
    struct coop_track *t=team.selected;
    if (!t) return;
    coop_plan.rescue=attacker>=0 && t==&team.tracks[attacker];
    if (!coop_plan.rescue) coop_plan.rescued=0;
    coop_plan.pincer=!hurt && locked && count==1 && coop_live_track(t) && t->kind!=C_FLY &&
                   (t->kind!=C_NORMAL || t->life>20);
}

/* A direct chord can run through a body. Try the two shoulders before
   handing an obstructed arc back to ordinary camp steering. */
static int coop_position(const float *a,const float *p,const float *foe,float radius,float *target) {
    float b[3];
    if (coop_plan.rescue && coop_plan.rescued!=enemy_id && coop_rescue_chord(p,foe,b)) {
        if (wl_dist(a,b)<.45f) coop_plan.rescued=enemy_id;
        else if (coop_route(a,b,p)) { memcpy(target,b,sizeof b); return 1; }
    }
    if (!coop_plan.pincer || !coop_pincer_point(foe,p,radius,b)) return 0;
    float limit=spacing[team.selected->kind].limit;
    if (coop_clear(a,b,foe,limit) && coop_route(a,b,p)) { memcpy(target,b,sizeof b); return 1; }
    if (!team.side) team.side=1;
    for (int i=0;i<2;i++) {
        coop_arc(a,p,foe,limit,radius,0,i ? -team.side : team.side,b);
        if (coop_route(a,b,p)) {
            if (i) team.side=-team.side;
            memcpy(target,b,sizeof b);
            return 1;
        }
    }
    return 0;
}

static int coop_clearance(const float *a,const float *p,const float *foe,float *target) {
    float b[3];
    int bow=0;
    const float *origin=coop_plan.spin ? p : coop_plan.origin;
    if (!coop_hazard_hold(a,origin,target,coop_plan.spin,coop_plan.blast,coop_plan.tx,coop_plan.tz,b,&bow) &&
        !coop_hazard_hold(a,origin,foe,0,coop_plan.blast,coop_plan.tx,coop_plan.tz,b,&bow)) return 0;
    if (bow) team.ranged=1;
    if (bow && !coop_route(a,b,p)) memcpy(b,a,sizeof b);
    memcpy(target,b,sizeof b);
    coop_plan.hold=1;
    return 1;
}

/* Sensor contacts do not carry a killer ID. Correlate a zero-life read
   with this target's swing/contact or a successfully released arrow. */
static struct {
    uint32_t id;
    unsigned fired;
    float swing, contact, flight;
    int lonk_got_last_kill, link_stole_kill;
} finish;

static void coop_finish_watch(const struct coop_track *t) {
    if (!t || !coop_active || team.quiet || t->id!=duel.target_id) {
        finish.id=0;
        return;
    }
    if (finish.id!=t->id) {
        finish.id=t->id;
        finish.swing=finish.contact=finish.flight=0;
    }
    finish.swing=fmaxf(0,finish.swing-lonk_dt);
    finish.contact=fmaxf(0,finish.contact-lonk_dt);
    finish.flight=fmaxf(0,finish.flight-lonk_dt);
    if (duel.committed && ((lonk_gait>=GAIT_CUT1 && lonk_gait<=GAIT_JUMP_CUT) ||
        lonk_gait==GAIT_SPIN || lonk_gait==GAIT_SPIN_L ||
        (lonk_gait>=GAIT_HEAVY_SPIN && lonk_gait<=GAIT_HEAVY_JUMP))) finish.swing=.45f;
    if (finish.swing && melee_contacts && melee_gait && melee_gait==lonk_gait &&
        wl_dist(lonk_anchor,t->pos)<spacing[t->kind].body+3.5f) finish.contact=.10f;
    if (volley.fired && volley.fired!=finish.fired && volley.fired==volley.serial && volley.mode==2)
        finish.flight=.15f+wl_dist(lonk_anchor,t->pos)/40;
    finish.fired=volley.fired;
}

static void coop_finish_read(const struct coop_track *t,int life) {
    if (life || !t->engaged || t->id!=finish.id) return;
    finish.lonk_got_last_kill=finish.contact>0 || (finish.flight>0 && finish.flight<=.22f);
    finish.link_stole_kill=!finish.lonk_got_last_kill && finish.swing>0;
}

static void step_choose_target(struct step_ctx *ctx) {
    uint64_t frame = ctx->frame;
    uintptr_t player = ctx->player;
    int coop = 0, medic = 0;
    float *p = ctx->p;
    float fx = ctx->fx, fz = ctx->fz;
    uint32_t id = ctx->id;
    int changed = ctx->changed;
    float bow_dy = ctx->bow_dy, moved_p = ctx->moved_p;
    char *all = ctx->all;
    struct travel_input travel = ctx->travel;
    int discontinuity = ctx->discontinuity, escort = ctx->escort, passage = 0;
    int crouch = ctx->crouch, follower = ctx->follower, whistle_consumed = ctx->whistle_consumed;

    /* PouchPlayer puts itself at 0,0,0: an anchor taken from there (or left far behind) starts 4 m in front of the player */
    if (!escort && hypotf(lonk_anchor[0] - p[0], lonk_anchor[2] - p[2]) > 100) {
        lonk_reset_motion();
        lonk_anchor[0] = p[0] + fx * 4; lonk_anchor[1] = p[1]; lonk_anchor[2] = p[2] + fz * 4;
    }
    float *low_target = ctx->low_target;
    memcpy(low_target, p, sizeof ctx->low_target);
    if (discontinuity || escort || !follower) sneak_path(p,lonk_anchor,-1,low_target);
    if (!escort && follower && !lonk_air && !lonk_swim && !lonk_climb && !lonk_falling && !lonk_jump &&
        ground_mode==GROUND_TERRAIN) passage=sneak_path(p,lonk_anchor,crouch,low_target);
    int silent=escort || passage || ctx->quiet;
    ride_stowed=escort;
    int hold_mood=silent || travel.whistle || (follower && travel.sail);
    if (!hold_mood && lonk_brain && !lonk_phase_left) lonk_roll();
    /* (gift as your mood: 20 s with you between gifts, not a new one every 9 s piling up at your feet) */
    else if (!hold_mood && !lonk_brain && !lonk_phase_left && lonk_home == LONK_GIFT && lonk_kind == LONK_FLEE) lonk_enter(LONK_STALK, 1200);
    else if (!hold_mood && !lonk_brain && !lonk_phase_left && lonk_home >= 0 && lonk_kind != lonk_home && stalk_left > 1) lonk_enter(lonk_home, stalk_left - 1);
    if (!hold_mood) lonk_phase_left = tick_down(lonk_phase_left);
#if defined(TOTK_GAME_V143)

    struct wl_input cues=wl_read(all);
    if (moved_p>2 || fabsf(bow_dy)>2) {
        wl_stop();
        wl.primed=wl.prop.key=wl.sightings=wl.still=wl.request=0;
    }
    unsigned edges=wl_edges(cues.bits);
    if (!*all) wl.primed=0;
    int camera=cues.camera;
    float *lens = ctx->lens;
    lens[0] = lens[1] = 0;
    int lens_ok = 0;
    int roll = slot_is(all,"FrontRoll") || test_step;
    uintptr_t buddy=0;
    uint32_t buddy_id=0;
    for (unsigned i=0;i<stalker_count;i++)
        if (is_lonk_name(stalkers[i].name)) { buddy=stalkers[i].actor; buddy_id=stalker_id[i]; }
    static float pressure_delay, clear_time;
    static int last_life, last_mode;
    static int previous_hp;
    static unsigned aid_left, aid_cooldown;
    static uintptr_t patient;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(pressure_delay); GUEST_CACHE(clear_time);
    GUEST_CACHE(last_life); GUEST_CACHE(last_mode);
    GUEST_CACHE(previous_hp);
    GUEST_CACHE(patient); GUEST_CACHE(aid_left); GUEST_CACHE(aid_cooldown);
#endif
    int hp = melee_life(player);
    int support = !rv.phase && lonk_kind != LONK_DUEL && lonk_kind != LONK_MAD && lonk_kind != LONK_STAY &&
                  !melee_friendly() && !lonk_fake_enemy && !test_combo && !test_lock;
    aid_left = tick_down(aid_left);
    aid_cooldown = tick_down(aid_cooldown);
    if (patient != player || !support || hp <= 0 || hp > 16) aid_left = 0;
    else if (previous_hp > hp && !aid_cooldown && !aid_left) {
        aid_left = 600;
        lonk_say("[survey] medic: coming hp=%d frame=%llu\n",hp,(unsigned long long)frame);
    }
    patient = player;
    previous_hp = hp;
    medic = aid_left != 0;
    int combat_mood = !rv.phase && (lonk_kind == LONK_BUDDY || lonk_kind == LONK_SPAR || lonk_kind == LONK_FIGHT);

    if (silent) aid_left=medic=0;
    int reset_team=player!=team.player || id!=team.player_id || buddy!=team.twin ||
                   moved_p>15 || fabsf(bow_dy)>15 || hp==0 || (last_mode==LONK_DUEL)!=(lonk_kind==LONK_DUEL);
    static uint32_t camp_buddy_id;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(camp_buddy_id);
#endif
    if (camp_hit_count) camp_hit_age+=lonk_dt_wall;
    if (changed || reset_team || !buddy || buddy_id!=camp_buddy_id || camp_hit_age>1)
        camp_hit_count=0;
    camp_buddy_id=buddy_id;
    if (reset_team) {
        aid_left=medic=0;
        memset(&team,0,sizeof team);
        memset(&pve,0,sizeof pve);
        team.player=player; team.player_id=id; team.twin=buddy;
        coop_select(NULL);
        lonk_enemy_left=0;
        memset(&ally_health,0,sizeof ally_health);
        memset(&volley,0,sizeof volley);
        pressure_delay=clear_time=0;
        last_life=hp;
    }
    last_mode=lonk_kind;
    int recall=travel.whistle;
    int quiet=silent || travel.sail || sail.side || recall || lonk_kind==LONK_STAY || !buddy || hp<=0 ||
              test_combo || test_lock || lonk_fake_enemy || lonk_swim || lonk_climb || lonk_you_moved;
    team.quiet=quiet ? (recall ? 2 : .5f) : fmaxf(0,team.quiet-lonk_dt);
    ctx->hp_loss=hp>0 && last_life>hp && strstr(all,"Damage");
    team.hurt=!team.quiet && ctx->hp_loss ?
              .6f : fmaxf(0,team.hurt-lonk_dt);
    last_life=hp;
    team.armed=player_drawn;
    team.hold=fmaxf(0,team.hold-lonk_dt);
    team.peel_left=team.quiet ? 0 : fmaxf(0,team.peel_left-lonk_dt);
    if (!team.peel_left) team.peel_id=0;
    team.side_left=fmaxf(0,team.side_left-lonk_dt);
    pressure_delay=fmaxf(0,pressure_delay-lonk_dt);
    volley.reload=fmaxf(0,volley.reload-lonk_dt);
    volley.retry=fmaxf(0,volley.retry-lonk_dt);
    team.hunt=lonk_kind==LONK_FIGHT;
    if (team.quiet) team.challenger=team.challenger_id=0;
    for (unsigned i=0;i<8;i++) {
        struct coop_track *t=&team.tracks[i];
        if (!t->actor) continue;
        t->age+=lonk_dt;
        t->knocked=team.quiet ? 0 : fmaxf(0,t->knocked-lonk_dt);
        t->intent=team.quiet ? 0 : fmaxf(0,t->intent-lonk_dt);
        if (team.quiet) t->closing=t->engaged=0;
        if (team.peel_left && t->engaged && t->kind>C_NORMAL && t->kind!=C_FLY && t->id!=team.peel_id)
            t->intent=fmaxf(t->intent,team.peel_left+.5f);
    }
    int focus = !strncmp(all,"LockOn",6) || strstr(all,"Bow") || !strncmp(all,"Cut",3);
    /* he keeps an eye out: an enemy seen in the last 3 s, and (with his brain on, once every 25 s) he picks a fight, or
       one time in three hides behind you */
    lonk_fight_cooldown = tick_down(lonk_fight_cooldown);
    lonk_enemy_left = tick_down(lonk_enemy_left);
    if (lonk_fake_enemy) { lonk_fake_enemy = tick_down(lonk_fake_enemy); memcpy(lonk_enemy, lonk_fake_at, sizeof lonk_enemy); lonk_enemy_left = 180; }
    ctx->victory=0;
    if (reset_team || changed) memset(&finish,0,sizeof finish);
    coop_finish_watch(team.selected);
    team.scan-=lonk_dt;
    if (!silent && !travel.sail && !sail.side && team.scan<=0 && !lonk_fake_enemy && ground_mode==GROUND_TERRAIN && isfinite(lonk_anchor[1])) {
        team.scan=fmaxf(0,team.scan+.25f);
        /* The sweep can retire the selected slot before the normal read. */
        if (team.selected && finish.id) {
            float pos[3];
            coop_finish_read(team.selected,coop_read(team.selected,pos));
        }
        char seen[64];
        float e[3];
        if (lonk_look_enemy(lonk_anchor, p, fx, fz, focus, ++team.serial, e, seen)) {
            if (!lonk_enemy_left) lonk_say("[survey] lonk: spotted %s, %.1f m away\n", seen, hypotf(e[0] - lonk_anchor[0], e[2] - lonk_anchor[2]));
            memcpy(lonk_enemy, e, sizeof e); lonk_enemy_left = 180;
        }
    }
    if (lonk_enemy_left) {
        rv.strike = 0;
        if (rv.nemesis && rv.phase != RV_LOST && rv.phase != RV_WON) rival_end();
    }
    if (!team.quiet && team.selected && team.selected->intent && lonk_brain && !coop_active && lonk_kind != LONK_DUEL && lonk_enemy_left && !lonk_fight_cooldown && lonk_kind != LONK_FIGHT && lonk_kind != LONK_GIFT &&
        lonk_kind != LONK_PARTY && lonk_kind != LONK_FLEE && lonk_kind != LONK_SPAR && lonk_kind != LONK_STAY) {
        if (lonk_plat_rand_u32(3) == 0) {   /* or not: sometimes he hides behind you instead */
            lonk_say("[survey] lonk: hides behind you\n");
            lonk_enter(LONK_BEHIND, 300); lonk_emote_start(GAIT_SURPRISE); lonk_fight_cooldown = 900;
        } else {
            lonk_say("[survey] lonk: picks a fight\n");
            lonk_enter(LONK_FIGHT, 600);
        }
    }
#endif
    float *a = lonk_anchor, *target = ctx->target, speed = stalk_speed, stop = stalk_stop;
    memcpy(target, p, sizeof ctx->target);
    int face_player = 1, buddy_face = 0, entering = !lonk_entered;
    int relocated = 0;
    /* stalking you or behind you, he sprints when you do, or when he's fallen behind (more than 8 m off, till he's within 4).
       Behind only had his run: you sprinted off at 8 m/s and he jogged after you at 5.7 (tested) */
    static int stalk_dash;
    GUEST_CACHE(stalk_dash);
    float off = hypotf(p[0] - a[0], p[2] - a[2]);
    stalk_dash = player_sprinting || off > 8 || (stalk_dash && off > 4);
    if ((lonk_kind == LONK_STALK || lonk_kind == LONK_BEHIND) && stalk_dash) speed = LONK_SPRINT;
#if defined(TOTK_GAME_V143)
    int execute=0;
    coop_orders(ctx,focus,hp,lonk_kind==LONK_BUDDY || lonk_kind==LONK_FIGHT);
    struct coop_track *foe_track=team.selected;
    float pressure=coop_pressure(a);
    struct pack_read pack=coop_pack(a);
    if (coop_plan.rescue || coop_plan.spin) medic=0;
    static float aid_wait;
#ifdef LONK_TARGET_GUEST
    GUEST_CACHE(aid_wait);
#endif
    if (!medic || !coop_active || !duel.committed) aid_wait=0;
    else aid_wait+=lonk_dt;
    if (team.quiet || ally_health.retreat || (coop_active && duel.recovery) ||
        lonk_air || lonk_falling || lonk_jump || travel.ride || ground_mode!=GROUND_TERRAIN ||
        (hp>4 && coop_active && duel.committed && aid_wait<.30f)) medic=0;
    if (foe_track && lonk_enemy_left && !team.quiet && combat_mood && foe_track->age<=.35f) {
        int life=coop_read(foe_track,lonk_enemy);
        if (life<=0) {
            coop_finish_read(foe_track,life);
            coop_drop(foe_track,life);
            team.scan=0;
        } else {
            float range=hypotf(lonk_enemy[0]-p[0],lonk_enemy[2]-p[2]);
            float leash=lonk_kind==LONK_FIGHT ? 54 : 24;
            coop=!medic && off<leash && range<leash &&
                 (foe_track->intent>0 || lonk_kind==LONK_FIGHT || range<9 || pressure<4 ||
                  (coop_active && (foe_track->engaged || pressure<9)));
            if (coop) {
                execute=life<=4;
                if (!foe_track->engaged) foe_track->intent=fmaxf(foe_track->intent,3);
                foe_track->engaged=1;
                memcpy(foe_track->pos,lonk_enemy,12);
            }
        }
    }
    if (coop || medic || !combat_mood || team.quiet || team.selected || lonk_air || lonk_falling)
        team.celebration=0;
    if (!team.celebration) finish.lonk_got_last_kill=finish.link_stole_kill=0;
    if (team.celebration>0) {
        team.celebration=fmaxf(0,team.celebration-lonk_dt);
        if (team.clear_scans>=2 && team.celebration<=(team.boss ? 2.5f : 3.3f)) {
            if (finish.lonk_got_last_kill) ctx->victory=SOUL_WIN;
            else if (finish.link_stole_kill) ctx->victory=SOUL_STOLEN;
            else if (lonk_armed) {
                if (!low_roof(a,3) && lonk_emote_start(GAIT_JUMP)) lonk_jump=LONK_JUMP;
            } else if (lonk_emote_start(GAIT_PARTY)) lonk_emote_left=team.boss ? 110 : 65;
            team.celebration=0;
        }
    }
    if (!team.celebration) team.boss=0;
    if (team.quiet || !combat_mood) team.busy=0;
    clear_time=coop || team.selected || ally_health.retreat ? 0 : clear_time+lonk_dt;
    if (clear_time>=3) memset(&ally_health,0,sizeof ally_health);
    if (!coop && ally_health.retreat && combat_mood && !team.quiet && !lonk_air && !lonk_falling && pressure>3)
        rival_heal(&ally_health,pressure,1,lonk_dt);
    if (whistle_consumed) {
        duel.committed=duel.disengage=duel.tagged=0;
        duel.clock=duel.counter=0;
        team.busy=0;
    }
    if (reset_team) entering=1;
    int mode=coop ? 2 : lonk_kind==LONK_DUEL ? 1 : 0;
    if (volley.mode!=mode || !mode || rival_quiet()) {
        bow_cancel();
        if (mode==1 || volley.mode==1) volley.reload=volley.retry=0;
        volley.mode=mode;
    }
    if (coop != coop_active) {
        entering = 1;
        lonk_say("[survey] coop: %s frame=%llu\n",coop ? "engage" : "end",(unsigned long long)frame);
    }
    coop_active = coop;
    if (coop) lonk_sparring=0;
    else team.draw_id=0;
    const struct coop_profile *profile=&spacing[coop ? foe_track->kind : C_NORMAL];
#endif
    /* Keep the duel orbit and its tell. In a camp the same .36 s tell
       starts as soon as the short approach timer and reach permit. */
    float ready=coop ? .12f : 2.6f;
    const float *foe = coop ? lonk_enemy : p;
    float range_to_foe = coop ? hypotf(foe[0]-a[0],foe[2]-a[2]) : off;
    if (!medic) lonk_entered = 1;
    switch (escort ? -2 : medic ? -1 : coop ? LONK_DUEL : lonk_kind) {
#if defined(TOTK_GAME_V143)
    case -1: {
        speed = LONK_SPRINT;
        stop = 1.6f;
        if (off < 2.4f && fabsf(a[1]-p[1]) < 1.8f && !spawn_left && !lonk_air && !lonk_swim && !lonk_climb) {
            const char *meal=medic_food(hp);
            if (gift_submit(player,p,frame,meal)) {
                aid_left = 0;
                aid_cooldown = 2700;
                lonk_say("[survey] medic: accepted %s hp=%d frame=%llu\n",meal,hp,(unsigned long long)frame);
            }
        }
        break;
    }
#endif
    case LONK_BLOCK: {   /* gets 2.5 m in front of you, facing you, and stays in your way */
        static unsigned look_left;   /* 4 times a second: how much floor is there in front of you? */
        static float room = 2.5f;
        static int in_front;   /* 1.5 m ahead of you counts as in front, under 0.3 as not any more */
        GUEST_CACHE(look_left);
        GUEST_CACHE_VAL(float, room, 2.5f);
        GUEST_CACHE(in_front);
        if (entering) { look_left = 0; room = 2.5f; in_front = 0; }
#if defined(TOTK_GAME_V143)
        /* at a cliff edge his spot was out over the drop: he sprinted back and forth along the edge (tested). So his spot
           is inside the floor in front of you, and with no room there he stays where he is and watches you */
        look_left = tick_down(look_left);
        if (!look_left && isfinite(p[1])) {
            look_left = 15;
            float from[3] = {p[0] + fx * 0.5f, p[1], p[2] + fz * 0.5f};
            room = 0.5f + path_free(from, fx, fz, 2.3f);
        }
#endif
        float want = fminf(2.5f, room - 0.4f);
        float rx = a[0] - p[0], rz = a[2] - p[2], ahead = rx * fx + rz * fz, lat = rx * -fz + rz * fx;
        speed = LONK_SPRINT; stop = 0.2f;
        in_front = in_front ? ahead > 0.3f : ahead > 1.5f;
        if (want < 1.4f) { target[0] = a[0]; target[2] = a[2]; }
        else if (!in_front) {
            /* not in front of you yet: round you, 2.5 m out on his side, then in front. Straight at his spot, behind you
               going away from him, he ran into you and sprinted along glued to your back (tested). Overtaking he goes
               faster than you, even your sprint */
            float side = lat >= 0 ? 1 : -1, by = fmaxf(ahead, 0) + 1.5f;
            target[0] = p[0] - fz * 2.5f * side + fx * by; target[2] = p[2] + fx * 2.5f * side + fz * by;
            speed = fmaxf(LONK_SPRINT, player_speed + 2.5f); stop = 0;
        } else {
            /* and the boost till he's on his spot: 1 m ahead of your sprint, he dropped to a sprint and headed in at a
               slant, so he stayed level with you, flicking between the two (tested) */
            target[0] = p[0] + fx * want; target[2] = p[2] + fz * want;
            if (hypotf(target[0] - a[0], target[2] - a[2]) > 0.8f && player_speed > 1) speed = fmaxf(LONK_SPRINT, player_speed + 2.5f);
        }
        break;
    }
    case LONK_RACE: {   /* "race you!": a finish 45 m ahead of you, he sprints past you to it; first there, he hops for joy, beaten, he sulks */
        static float finish[2], best;
        static unsigned stalled;
        static int done, ready;
        static unsigned wait_left;
        GUEST_CACHE(finish); GUEST_CACHE(best);
        GUEST_CACHE(stalled);
        GUEST_CACHE(done); GUEST_CACHE(ready);
        GUEST_CACHE(wait_left);
        /* set from the panel you're standing at your mouse, not running ("no race" every time, seen): he waits beside you,
           up to 10 s, and the race starts when you set off */
        if (entering) {
            ready = player_speed < 3; wait_left = 600;
            if (ready) lonk_say("[survey] lonk: race you! run when you're ready\n");
            if (!lonk_brain && lonk_home == LONK_RACE) lonk_home = LONK_STALK;   /* (set as a mood: one race, then he follows you; it started over after every finish) */
        }
        if (ready) {
            wait_left = tick_down(wait_left);
            if (player_speed < 3) {
                target[0] = p[0] - fz * 1.6f; target[2] = p[2] + fx * 1.6f; stop = 0.2f;
                if (!wait_left) { lonk_say("[survey] lonk: no race (you never ran)\n"); lonk_enter(LONK_STALK, 300); }
                break;
            }
            ready = 0; entering = 1;
        }
        if (entering) {
            done = 0;
            float d = 0;
#if defined(TOTK_GAME_V143)
            if (isfinite(p[1])) d = path_free(p, fx, fz, 45);   /* a clear run (no wall, no drop on the way) */
#endif
            if (player_speed < 3 || d < 20) {
                lonk_say("[survey] lonk: no race (%s)\n", player_speed < 3 ? "you're not running" : "no clear run ahead of you");
                lonk_enter(LONK_STALK, 300); target[0] = a[0]; target[2] = a[2]; break;
            }
            d -= 1;
            best = d;
            stalled = 0;
            unsigned budget = (unsigned)ceilf(60.f * (d / LONK_RUN + 4.f));
            if (lonk_brain && lonk_phase_left < budget) lonk_phase_left = budget;
            finish[0] = p[0] + fx * d; finish[1] = p[2] + fz * d;
            lonk_say("[survey] lonk: race you! (to %.0f m ahead)\n", d);
        }
        float him = hypotf(finish[0] - a[0], finish[1] - a[2]), you = hypotf(finish[0] - p[0], finish[1] - p[2]);
        if (you <= best - .25f) { best = you; stalled = 0; }
        else stalled += lonk_ticks;
        target[0] = finish[0]; target[2] = finish[1]; stop = 0.3f; face_player = 0;
        speed = fmaxf(LONK_RUN, player_speed + 0.6f);   /* about your pace: at block's overtaking boost (+2.5) he won every time (seen) */
        if (!done && him < 0.8f) {
            done = 1;
            lonk_say("[survey] lonk: wins the race\n");
            lonk_enter(LONK_STALK, 300); lonk_emote_start(GAIT_JUMP);
        } else if (!done && you < 1.5f) {   /* you got there first */
            done = 1;
            lonk_say("[survey] lonk: you won the race\n");
            lonk_enter(LONK_STALK, 300); lonk_emote_start(GAIT_SULK);
        } else if (lonk_phase_left <= 1 || you > best + 6 || stalled >= 240) lonk_enter(LONK_STALK, 300);   /* (you ran off elsewhere) */
        break;
    }
    case LONK_PHOTO: {
#if defined(TOTK_GAME_V143)
        static float spot[2], side;
        static unsigned after, plan_left, blocked;
        static int have_spot;
        GUEST_CACHE(spot); GUEST_CACHE(side);
        GUEST_CACHE(after); GUEST_CACHE(plan_left); GUEST_CACHE(blocked);
        GUEST_CACHE(have_spot);
        if (entering) {
            side = lonk_plat_rand_u32(2) ? .8f : -.8f;
            lonk_photo_there = have_spot = 0;
            after = plan_left = blocked = 0;
            if (!lonk_brain && lonk_home == LONK_PHOTO) lonk_home = LONK_STALK;
        }
        plan_left = tick_down(plan_left);
        int plan = entering || (camera && (camera != lonk_you_camera || !plan_left));
        struct photo_view view;
        float c[9];
        int live = (plan || have_spot) && lonk_read_camera(player, lonk_step_time_ns(), c) &&
                   photo_basis(c, p, &view);
        if (plan) {
            plan_left = 12;
            if (!live || !lonk_photo_there || camera != lonk_you_camera || !photo_visible(&view,a))
                have_spot = photo_plan(live ? &view : NULL, p, a, fx, fz, camera == 2, &side, spot);
            if (entering) lonk_say("[survey] lonk: photo %s, %s\n", live ? "camera" : "player facing",
                                   have_spot ? "approaching" : "no safe spot");
        }
        blocked = have_spot ? 0 : blocked + lonk_ticks;
        target[0] = have_spot ? spot[0] : a[0];
        target[2] = have_spot ? spot[1] : a[2];
        speed = LONK_SPRINT; stop = .2f;
        float distance = hypotf(target[0]-a[0], target[2]-a[2]);
        face_player = distance < 1;
        lens_ok = live && have_spot && distance < .4f && lonk_v < .3f && photo_visible(&view,a);
        if (lens_ok) {
            lens[0] = view.eye[0]; lens[1] = view.eye[2];
            if (!lonk_photo_there) lonk_say("[survey] lonk: in your shot\n");
        }
        lonk_photo_there = lens_ok;
        after = camera ? 0 : after + lonk_ticks;
        if (after > 120 || blocked >= 90) lonk_phase_left = 0;
#endif
        break;
    }
    case LONK_DUEL: {
        /* Orbit within reach. Close for a telegraphed cut, then step out.
           Keep knockback on the normal terrain and wall movement path. */
        float ux = range_to_foe > .01f ? (a[0]-foe[0])/range_to_foe : fx;
        float uz = range_to_foe > .01f ? (a[2]-foe[2])/range_to_foe : fz;
#if defined(TOTK_GAME_V143)
        int life = hp;
        uintptr_t twin = 0;
        for (unsigned i = 0; i < stalker_count; i++)
            if (is_lonk_name(stalkers[i].name)) twin = stalkers[i].actor;
        if (entering || duel.owner != player || duel.twin != twin || (duel.dead && life > 0)) {
            entering = 1;
            bow_cancel();
            memset(&duel, 0, sizeof duel);
            duel.owner = player;
            duel.twin = twin;
            lonk_emote_left = 0;
        }
        if (coop && duel.target_id != enemy_id) {
            duel.target_id = enemy_id;
            duel.committed = duel.tagged = duel_bow = 0;
            bow_cancel();
            duel.clock = duel.travel = duel.opening = 0;
            duel.move=RIVAL_COMBO;
            duel.disengage=duel.finish=0;
            duel.after_burst=duel.brace=duel.riposte=0;
            duel.warned=0;
        }
        if (!coop) duel.health = rv.health;
        else {
            duel.health=ally_health;
            duel.health.apples=-1;
            duel.riposte=fmaxf(0,duel.riposte-lonk_dt);
            if (duel.riposte && !duel.committed) execute=1;
            float dy=foe[1]-a[1];
            team.ranged=coop_bow(foe_track->kind,range_to_foe,dy,team.ranged,pressure,team.blocked);
            if (coop_plan.rescue || coop_plan.intercept) team.ranged=0;
            if (coop_plan.spin) team.ranged=1;
            duel.spin_wait=fmaxf(0,duel.spin_wait-lonk_dt);
            duel.after_burst=fmaxf(0,duel.after_burst-lonk_dt);
            duel.brace=fmaxf(0,duel.brace-lonk_dt);
            if (!duel.committed && !team.ranged) {
                int sword=lonk_armed && (!strcmp(lonk_arm_kind,"Sword") || !strcmp(lonk_arm_kind,"Lsword"));
                duel.move=coop_plan.rescue ? RIVAL_DASH :
                    coop_move(duel.sequence,range_to_foe,execute,pack.tight>=2 && sword && !duel.spin_wait);
            }
        }
        duel.dead = life == 0 || (duel.dead && life < 0);
        if (!duel.health.max && life > 0) duel.health.hp = duel.health.max = life;
        duel_bow = 0;
        duel.opening = fmaxf(0,duel.opening-lonk_dt);
        duel.cooldown = fmaxf(0,duel.cooldown-lonk_dt);
        if (duel.dead) { bow_cancel(); duel.committed = 0; speed = 0; break; }
#endif
        duel.recovery = fmaxf(0, duel.recovery-lonk_dt);
        duel.pressure = fmaxf(0, duel.pressure-lonk_dt);
        duel.chain = fmaxf(0, duel.chain-lonk_dt);
        /* Stay outside sword reach until the approach. A dodge or a
           retreat after a burst creates space before the next approach. */
        if (!duel.recovery && !duel.health.retreat &&
            (duel.committed || (!duel.pressure && !duel.counter && duel.read_charge < .12f)))
            duel.clock += lonk_dt;
        if (!duel.committed) duel.clock = fminf(duel.clock,ready);
        float beat = duel.clock;
        float side = beat > .65f && beat < 2.12f && range_to_foe > 1.7f && range_to_foe < 4.5f ?
                     (duel.reverse ? -1.1f : 1.1f) : 0;
        float radius = beat < .65f ? 3.65f : beat < 2.12f ? 3.05f :
                       duel.move == RIVAL_DASH ? 2.7f : 1.68f;
        if (duel.pressure || duel.read_charge > .12f) { side = 0; radius = 2.35f; }
#if defined(TOTK_GAME_V143)
        /* Resolve against the stance he actually had before this tick.
           A tell cannot retroactively block contact on the same frame. */
        int grounded=!lonk_air && !lonk_falling && !lonk_jump;
        int shield_ready=lonk_shield && strcmp(lonk_arm_kind,"Lsword") && strcmp(lonk_arm_kind,"Spear");
        int guarding=shield_ready && grounded && !duel.committed && !duel.opening && !volley.elapsed &&
            (!duel.recovery || duel.reaction==GAIT_SHIELD_HIT) &&
            (duel.brace || lonk_gait==GAIT_SHIELD_HIT || (lonk_gait>=GAIT_LOCK && lonk_gait<=GAIT_RIGHT));
        struct pve_threat threat={0};
        unsigned contact=pve.next;
        if (coop && !duel.health.retreat) {
            duel.parry_cd=fmaxf(0,duel.parry_cd-lonk_dt);
            duel.guard_age=duel.brace ? duel.guard_age+lonk_dt : 0;
            threat=pve_incoming(a,face,guarding,frame);
            if (!threat.warning && !threat.hit) duel.warned=0;
        }
        int alert=threat.warning && threat.warning!=duel.warned;
        /* Take one defensive beat after a burst. Arm the counter before
           moving so a blocked escape never strands him in recovery. */
        int rush=duel.after_burst && pressure<1.8f && duel.last_gap>=1.8f;
        duel.last_gap=pressure;
        if (coop && !duel.brace && !duel.riposte && !team.ranged && range_to_foe<4.2f &&
            !duel.committed && !duel.cooldown && !duel.recovery &&
            !duel.health.retreat && !lonk_air && !lonk_jump && !lonk_falling &&
            (rush || (pack.tight>=2 && duel.move!=RIVAL_SPIN))) {
            duel.opening=duel.after_burst=0;
            duel.clock=ready;
            pressure_delay=.8f;
            bow_cancel();
            if (lonk_shield && !pack.flanked) {
                duel.brace=.32f;
                duel.cooldown=1.35f;
            } else duel.disengage=1;
        }
        if (!coop || pressure_delay || duel.recovery || duel.committed || !grounded || duel.riposte) alert=0;
        if (threat.hit) {
            int block=threat.hit==1;
            if (!duel.chain) duel.hits=0;
            int melee_guard=block && !threat.arrow && duel.brace && duel.guard_age>0;
            int parry=melee_guard && duel.guard_age<=.22f;
            /* A single melee contact has an unambiguous attacker and attack
               serial in the dedup ring. Never guess on a simultaneous hit. */
            if (melee_guard && !duel.hits && !duel.parry_cd && duel.guard_age>=.34999f &&
                duel.guard_age<=.60001f && pve.next==contact+1 && !(pve.ring[contact%8].attack%3)) {
                for (int i=0;i<8;i++) {
                    const struct coop_track *t=&team.tracks[i];
                    if (t->id!=pve.ring[contact%8].enemy) continue;
                    float x=t->pos[0]-a[0], z=t->pos[2]-a[2];
                    parry=x*face[0]+z*face[1]>.85f*hypotf(x,z);
                    break;
                }
            }
            int broken=block && !parry && (threat.heavy || ++duel.hits>=3);
            if (parry) {
                duel.parry_cd=2.f;
                sound_cue(S_JUST,frame);
            }
            /* The lower-priority clang covers a missing or cooling just cue. */
            if (block) sound_cue(threat.arrow ? S_ARROW_GUARD : S_GUARD,frame);
            else {
                rival_damage(&duel.health,threat.damage);
                if (duel.health.hp<=duel.health.max/4) duel.health.retreat=1;
            }
            duel.chain=block && !broken && !parry ? 1.35f : 0;
            duel.reaction=!block ? GAIT_HURT : broken ? GAIT_BREAK : parry ? GAIT_PARRY : GAIT_SHIELD_HIT;
            duel.duration=duel.recovery=!block ? .48f : broken ? .85f : parry ? .22f : .27f;
            duel.committed=duel.disengage=duel.tagged=0;
            duel.brace=duel.opening=duel.after_burst=duel.travel=0;
            duel.riposte=parry ? .65f : 0;
            duel.clock=parry ? ready : 0;
            duel.recoil[0]=a[0];
            duel.recoil[1]=a[2];
            bow_cancel();
            lonk_say("[survey] coop: %s %s hp=%d frame=%llu\n",threat.arrow ? "arrow" : "melee",
                     gait_names[duel.reaction],duel.health.hp,(unsigned long long)frame);
        } else if (alert && ((shield_ready && !threat.heavy) || !duel.cooldown)) {
            duel.warned=threat.warning;
            memcpy(duel.guard_dir,threat.direction,sizeof duel.guard_dir);
            duel.opening=0;
            duel.clock=ready;
            pressure_delay=.35f;
            bow_cancel();
            if (shield_ready && !threat.heavy) {
                duel.brace=.72f;
                duel.disengage=0;
            } else {
                duel.brace=0;
                duel.disengage=2;
            }
        }
        /* Hold the bow and approach until the dodge has a safe landing. */
        if (coop && (duel.brace || duel.disengage==2)) {
            memcpy(target,a,12);
            speed=0;
            break;
        }
#endif
        if (duel.recovery) {
            /* Recoil relative to the contact point, never chase a
               retreating opponent while staggered. */
            target[0] = duel.recoil[0];
            target[2] = duel.recoil[1];
            speed = 4;
            stop = .06f;
            break;
        }
#if defined(TOTK_GAME_V143)
        if (duel.health.retreat) {
            int before = duel.health.retreat;
            if (coop && (pressure<=3 || lonk_air || lonk_falling)) {
                duel.health.retreat=1; duel.health.elapsed=0;
            } else rival_heal(&duel.health,coop ? pressure : range_to_foe,!lonk_air && !lonk_swim && !lonk_climb,lonk_dt);
            if (before != duel.health.retreat)
                lonk_say("[survey] duel: apple %s hp=%d frame=%llu\n",duel.health.retreat ? "eat" : "done",
                         duel.health.hp,(unsigned long long)frame);
            if (duel.health.retreat) {
                float run = duel.health.retreat == 1 ? 5 : 0;
                target[0] = a[0]+ux*run; target[2] = a[2]+uz*run;
                speed = LONK_SPRINT; stop = .05f;
                break;
            }
            duel.clock = 2.15f;
            volley.reload = fmaxf(volley.reload,3);
        }
        int ambush = !coop && rv.nemesis;
        float origin[]={a[0],a[1]+1.2f,a[2]}, aim[3], direction[3];
        int lane=(coop ? team.ranged : range_to_foe>=5) && !duel.opening && !duel.pressure &&
                 !duel.committed && volley.reload<=.12f && !volley.retry &&
                 !lonk_air && !lonk_falling && !lonk_jump && lonk_twin && !rival_quiet() &&
                 range_to_foe<=35 && twin_bow_ready(pouch_eu(player),twin);
        if (coop) {
            lane=lane && foe_track->age<=.35f &&
                 range_to_foe>=fmaxf(4,profile->close ? profile->limit+1 : profile->ring*.75f) &&
                 coop_lane(origin,foe,foe_track,aim) && rival_aim(direction,origin,aim,1) && arrow_clear(origin,direction,p);
        } else {
            aim[0]=p[0]; aim[1]=p[1]+1; aim[2]=p[2];
            lane=lane && melee_friendly() && (range_to_foe>6 ||
                 ((volley.clear || volley.elapsed) && range_to_foe>=5)) &&
                 (!ambush || (!rv.shot && rv.elapsed<=2)) &&
                 rival_aim(direction,origin,aim,1) && bow_terrain(origin,aim);
        }
        if (coop && coop_plan.pincer && !coop_plan.spin && !duel.committed) {
            float dot=(p[0]-foe[0])*(a[0]-foe[0])+(p[2]-foe[2])*(a[2]-foe[2]);
            coop_plan.flanking=dot>-.707f*wl_dist(p,foe)*range_to_foe;
            if (coop_plan.flanking) lane=0;
        }
        if (coop && coop_plan.spin && off<3.8f) lane=0;
        int drawing=volley.elapsed>0;
        duel_bow=bow_tick(lane,lonk_dt);
        if (ambush && drawing && duel_bow!=GAIT_BOW_AIM) rv.shot=1;
        if (duel_bow) {
            if (coop) team.draw_id=enemy_id;
            target[0]=a[0]; target[2]=a[2]; stop=.1f;
            break;
        }
        if (coop) {
            float ring=!profile->close ? profile->ring :
                       team.ranged && fabsf(a[1]-foe[1])>1.2f ? 9 : profile->close;
            int positioned=coop_position(a,p,foe,ring,target);
            if (positioned || !coop_plan.flanking) coop_plan.flank_misses=0;
            else {
                if (coop_plan.flank_id!=enemy_id || coop_plan.flank_frame+1!=frame)
                    coop_plan.flank_misses=0;
                coop_plan.flank_id=enemy_id;
                coop_plan.flank_frame=frame;
                if (++coop_plan.flank_misses>=6) coop_plan.flanking=0;
            }
            if (!positioned) {
                coop_steer(a,p,foe,target,ring,0);
            }
            int blocked=range_to_foe>4 && hypotf(target[0]-a[0],target[2]-a[2])<.05f;
            team.blocked=blocked ? team.blocked+lonk_dt : 0;
            speed=coop_plan.rescue || range_to_foe>4 ? LONK_SPRINT : LONK_RUN;
            stop=.09f;
            break;
        }
#endif
        target[0] = foe[0]+ux*radius-uz*side;
        target[2] = foe[2]+uz*radius+ux*side;
        /* LockOnMove sustained full strides, measured over 12 frames. */
        speed = range_to_foe > 4 ? LONK_RUN : side ? 3.3f : radius > range_to_foe ? 4.7f : 5.2f;
        stop = .09f;
        break;
    }
    case LONK_STAY:
#if defined(TOTK_GAME_V143)
        if (rv.phase == RV_PEEK) {
            target[0]=rv.goal[0]; target[2]=rv.goal[1]; speed=LONK_RUN; stop=.3f;
            break;
        }
#endif
        /* you whistled twice: he stays where he is, watching you, till you whistle again */
        target[0] = a[0]; target[2] = a[2];
        break;
    case LONK_SPAR: {   /* you're fighting something he's seen: he runs up to it (1.6 m short, from where he is) and swings at it
                           till it's out of his sight for 3 s or you haven't swung for 5 s */
        /* Only the training dummy still uses the looping practice swing. */
        if (!lonk_fake_enemy) {
            lonk_sparring = 0;
            if (!lonk_brain && (lonk_home < 0 || lonk_home == LONK_SPAR)) lonk_home = LONK_BUDDY;
            lonk_phase_left = 0;
            break;
        }
        lonk_you_swung += lonk_ticks;
        float ex = lonk_enemy[0] - a[0], ez = lonk_enemy[2] - a[2], el = fmaxf(hypotf(ex, ez), 0.01f);
        target[0] = lonk_enemy[0] - ex / el * 1.6f; target[2] = lonk_enemy[2] - ez / el * 1.6f;
        speed = LONK_SPRINT; stop = 0.2f; face_player = 0;
        lonk_sparring = el < 2.4f;
        if ((!lonk_enemy_left || lonk_you_swung > 300) && lonk_phase_left > 1) { lonk_phase_left = 1; lonk_sparring = 0; lonk_say("[survey] lonk: done fighting\n"); }
        break;
    }
    case LONK_BEHIND:
#if defined(TOTK_GAME_V143)
        if (rv.phase == RV_BEHIND) {
            target[0]=p[0]-fx*1.5f; target[2]=p[2]-fz*1.5f; stop=.3f;
            break;
        }
#endif
        if (entering && ((a[0] - p[0]) * fx + (a[2] - p[2]) * fz < 0 || hypotf(a[0] - p[0], a[2] - p[2]) < 3)) {   /* he was always there */
            /* (only while he's out of your sight already, behind you or right next to you: in front of you, the pop
               looked like a teleport, so then he just runs round to you) */
            float at[2] = {p[0] - fx * 1.5f, p[2] - fz * 1.5f};
#if defined(TOTK_GAME_V143)
            if (ground_mode == GROUND_TERRAIN) spot_near(p, fx, fz, at);
#endif
            relocated = a[0] != at[0] || a[2] != at[1];
            if (relocated) lonk_reset_motion();
            a[0] = at[0]; a[2] = at[1];
        }
        speed = stalk_dash ? LONK_SPRINT : LONK_RUN; stop = 1.2f; break;
    case LONK_WANDER: {
        /* after a wander and its emote, a couple of seconds' rest and he's off somewhere else (with the brain off, a
           wander used to be one trip, then standing there for the rest of the hour); a "goto" stays put */
        static unsigned rest, rest_goal;
        GUEST_CACHE(rest); GUEST_CACHE(rest_goal);
        if (entering && lonk_goto_set) {   /* right of the player is (-fz, fx) */
            lonk_wander[0] = p[0] - fz * lonk_goto[0] + fx * lonk_goto[1]; lonk_wander[2] = p[2] + fx * lonk_goto[0] + fz * lonk_goto[1];
            lonk_goto_set = 0; to_goto = 1;
            lonk_emoted = 1;   /* the test course must not randomly eat or look up at a waypoint */
        } else if (entering) { lonk_pick_wander(a, p); to_goto = 0; }
        static float pace;   /* a stroll, one trip in three a jog (always running there looked like an errand) */
        GUEST_CACHE(pace);
        if (entering && !to_goto) pace = lonk_plat_rand_u32(3) ? LONK_WALK : LONK_RUN;
        if (entering && !to_goto) { rest = 0; rest_goal = 120 + lonk_plat_rand_u32(120); }
        int there = hypotf(lonk_wander[0] - a[0], lonk_wander[2] - a[2]) <= 0.35f;
        if (!to_goto && there && lonk_emoted && !lonk_emote_left && (rest += lonk_ticks) >= rest_goal) {
            rest_goal = 120 + lonk_plat_rand_u32(120);
            lonk_pick_wander(a, p); lonk_emoted = 0; rest = 0; pace = lonk_plat_rand_u32(3) ? LONK_WALK : LONK_RUN;
        }
        target[0] = lonk_wander[0]; target[2] = lonk_wander[2]; speed = to_goto ? lonk_goto_speed : pace ? pace : LONK_WALK; stop = 0.3f; face_player = 0; break;
    }
    case LONK_GIFT:
        speed = LONK_RUN; stop = 2;
        if (!lonk_gifted && hypotf(p[0] - a[0], p[2] - a[2]) < 2.4f && !spawn_left) {
            float off[3] = {1.2f, frand(-1, 1), 1.0f};
            spawn_body = 0;
            /* mostly an apple; sometimes a fish, a monster part or a bomb barrel. Freezing, a spicy pepper; too hot, a
               hydromelon (the player's cold and hot flags, bits 39 and 40 of [[main+0x395ea40]]+0x658, as the menu reads them;
               +0x6ec is the temperature where you are, in degrees) */
            static const char *const gifts[] = {"Item_Fruit_A", "Item_Fruit_A", "Item_Fruit_A", "Item_FishGet_A", "Item_Enemy_01", "BarrelBomb", "BarrelBomb"};
            const char *gift = gifts[lonk_plat_rand_u32(sizeof gifts / sizeof *gifts)];
#if defined(TOTK_GAME_V143)
            uintptr_t global = read_ptr(survey_main + 0x395ea40), state = global ? read_ptr(global) : 0;   /* a GOT slot: twice */
            uint64_t flags = 0;
            if (state && read_mem(state + 0x658, &flags, sizeof flags) && lonk_plat_rand_u32(4)) {
                if (flags >> 39 & 1) gift = "Item_Fruit_I";
                else if (flags >> 40 & 1) gift = "Item_Fruit_F";
            }
#endif
            spawn_request("gift", gift, off, frame, player);
            lonk_enter(LONK_FLEE, 240); lonk_emote_start(GAIT_JUMP);   /* a happy hop, then he runs */
            lonk_gifted = 1;
        }
        break;
    case LONK_FIGHT:    /* Follow between sightings without changing the selected mood. */
    case LONK_BUDDY: {   /* walks beside you, a step to one side, at your pace, looking where you look */
        static unsigned look_left;   /* 4 times a second: is there room for him on his side of you? */
        static int squeezed;         /* no room either side (a corridor): he walks behind you */
        static float buddy_room = 9;   /* (how much room his side has, the last look) */
        static unsigned buddy_swap_hold;
        GUEST_CACHE(look_left);
        GUEST_CACHE(squeezed);
        GUEST_CACHE_VAL(float, buddy_room, 9);
        GUEST_CACHE(buddy_swap_hold);
        float side = lonk_buddy_side;
        if (entering) { side = lonk_buddy_side = lonk_plat_rand_u32(2) ? 1 : -1; look_left = 0; squeezed = 0; lonk_buddy_round = 0; }
        /* you turn round: he stays on the side he's on and turns with you, instead of crossing over to his old side */
        buddy_swap_hold = entering ? 0 : tick_down(buddy_swap_hold);
        lonk_buddy_round = tick_down(lonk_buddy_round);
        float lat = (a[0] - p[0]) * -fz + (a[2] - p[2]) * fx;   /* his offset to your right (side 1) */
        if (!lonk_buddy_round && !squeezed && fabsf(lat) > 0.8f && (lat > 0) != (side > 0)) {
            side = lonk_buddy_side = lat > 0 ? 1 : -1;
            look_left = 0;   /* room there? look now */
        }
#if defined(TOTK_GAME_V143)
        /* he only swapped sides once he'd been stuck a whole second, and sliding along the wall didn't count: he kept
           trying to get round it (tested). So look from you (half a metre out, not from inside your body) for his spot */
        look_left = tick_down(look_left);
        if (!look_left && isfinite(p[1])) {
            look_left = 15;
            float sx = -fz * side, sz = fx * side;
            float from_here[3] = {p[0] + sx * 0.5f, p[1], p[2] + sz * 0.5f}, from_there[3] = {p[0] - sx * 0.5f, p[1], p[2] - sz * 0.5f};
            float here, there;
            if (you_swimming(p)) {   /* swimming: only a wall takes his room (no floor under the water there isn't a ledge: he swam behind you every time, the user) */
                here = ray_blocked(from_here, sx, sz, 1.4f) ? 0.5f : 1.4f;
                there = ray_blocked(from_there, -sx, -sz, 1.4f) ? 0.5f : 1.4f;
            } else { here = path_free(from_here, sx, sz, 1.4f); there = path_free(from_there, -sx, -sz, 1.4f); }
            buddy_room = here;
            /* (once he's swapped, he stays 2 s: on a narrow steep top neither side had room, and he swapped every quarter
               second, running round you in circles for 7 s: the recorder, 2026-11-06) */
            if (here < 1.0f && there > here + 0.4f && !buddy_swap_hold) {
                side = lonk_buddy_side = -side; lonk_buddy_round = 150; buddy_swap_hold = 120; buddy_room = there;
                lonk_say("[survey] lonk: buddy: no room on that side (%.1f m), the other side\n", here);
            }
            int was = squeezed;
            squeezed = here < 1.0f && there < 1.0f;
            if (squeezed != was) lonk_say("[survey] lonk: buddy: %s\n", squeezed ? "no room either side, behind you" : "room beside you again");
        }
#endif
        /* a step ahead of you only once you're moving: standing, after you turned round he was 0.6 m off his spot and
           stepped to it, facing the step and then you again, quick snaps (tested) */
        float lead = 0.3f * fminf(player_speed / 2, 1);
        if (squeezed) { target[0] = p[0] - fx * 1.6f; target[2] = p[2] - fz * 1.6f; }
        else { target[0] = p[0] - fz * 1.6f * side + fx * lead; target[2] = p[2] + fx * 1.6f * side + fz * lead; }
        /* far off (coming to your whistle), he heads straight for you: his spot beside you swings round as you turn, and
           he swung with it, copying your turns instead of sprinting to you (seen) */
        float bx = a[0] - p[0], bz = a[2] - p[2], bl = hypotf(bx, bz);
        if (bl > 6) { target[0] = p[0] + bx / bl * 1.6f; target[2] = p[2] + bz / bl * 1.6f; }
        /* you standing, him already near you and no room at his spot: he stays where he is (he ran for spots that
           weren't there, round and round you, seen) */
        if (player_speed < 0.5f && bl < 2.5f && fabsf(a[1] - p[1]) < 1.0f && buddy_room < 1.0f) { target[0] = a[0]; target[2] = a[2]; }   /* (at your height: from the top 7.5 m over you he stayed up there, seen) */
        /* you turning on the spot: he stays put and turns with you. He used to set off for his side in the first frames of
           your turn, and halfway round you he no longer counted as being on your other side, so he walked all the way (tested) */
        static float last_yaw;
        static unsigned turn_hold;
        GUEST_CACHE(last_yaw);
        GUEST_CACHE(turn_hold);
        float yaw = atan2f(fx, fz), turn_rate = fabsf(remainderf(yaw - last_yaw, 6.2832f)) / fmaxf(lonk_dt, 0.001f);
        last_yaw = yaw;
        turn_hold = tick_down(turn_hold);
        if (player_speed < 0.5f && turn_rate > 1.5f && !entering) turn_hold = 12;
        if (turn_hold && player_speed < 0.5f && bl <= 6) { target[0] = a[0]; target[2] = a[2]; }   /* (you walk off: he comes at once; far off, he keeps coming: he stopped at every turn of yours, seen) */
        float off = hypotf(target[0] - a[0], target[2] - a[2]);
        speed = fminf(fmaxf(player_speed * 1.05f + off * 2, 1.0f), LONK_SPRINT + 1); stop = 0.15f;
        /* (going to his spot he faces the way there, not you: he faced you till his smoothed speed passed 0.8, then swung
           25-30 deg a frame the other way round to his path, the running "flicks", 3 a minute, measured: lens compare turns) */
        face_player = 0;
        if (off < 0.6f) buddy_face = 1;
        break;
    }
    case LONK_HIDE: {
#if defined(TOTK_GAME_V143)
        if (rv.phase == RV_HIDE) {
            target[0]=rv.goal[0]; target[2]=rv.goal[1]; speed=LONK_RUN; stop=.3f;
            break;
        }
#endif
          /* runs off to hide; found (you within 3 m), he jumps out and runs; not found in 25 s, he comes back */
        static float spot[2], closest;
        static int found, tries;
        static unsigned left, no_gain;   /* (his own 25 s: with the brain off the mood's own count is an hour) */
        GUEST_CACHE(spot); GUEST_CACHE(closest);
        GUEST_CACHE(found); GUEST_CACHE(tries);
        GUEST_CACHE(left); GUEST_CACHE(no_gain);
        if (entering) { found = 0; tries = 0; left = 1500; }
        float to_spot = hypotf(spot[0] - a[0], spot[1] - a[2]);
        /* not getting any closer for 2 s (a wall, an edge on the way): somewhere else, three tries */
        if (!entering && !found) {
            if (to_spot < closest - 0.3f || to_spot < 1) { closest = to_spot; no_gain = 0; } else no_gain += lonk_ticks;
        }
        if (entering || (!found && no_gain > 120)) {
            if (++tries > 3 || !lonk_pick_hide(a, p, spot)) { lonk_enter(LONK_WANDER, 400); target[0] = a[0]; target[2] = a[2]; break; }
            closest = hypotf(spot[0] - a[0], spot[1] - a[2]); no_gain = 0;
            lonk_say("[survey] lonk: hides (%.1f m away)%s\n", closest, tries > 1 ? ", somewhere else" : "");
        }
        left = tick_down(left);
        target[0] = spot[0]; target[2] = spot[1]; speed = LONK_RUN; stop = 0.3f; face_player = hypotf(spot[0] - a[0], spot[1] - a[2]) < 0.5f;
        /* found: you're within 3 m once he's in his spot (counted from the start, he was "found" on the spot every time:
           he picks hiding from right beside you) */
        if (!found && hypotf(spot[0] - a[0], spot[1] - a[2]) < 1 && hypotf(p[0] - a[0], p[2] - a[2]) < 3) {
            found = 1;
            lonk_say("[survey] lonk: found!\n");
            lonk_enter(LONK_FLEE, 200); lonk_emote_start(GAIT_SURPRISE);
        } else if (!found && (lonk_phase_left <= 1 || !left)) { lonk_say("[survey] lonk: you didn't find him\n"); lonk_enter(LONK_STALK, 300); }
        break;
    }
    case LONK_PARTY:   /* (his dance is gone, it looked broken: a hop where he stands, facing you; a gift's ends in a run) */
        if (entering) lonk_emote_start(GAIT_JUMP);
        target[0] = a[0]; target[2] = a[2];
        if (lonk_gifted && lonk_phase_left <= 1) lonk_enter(LONK_FLEE, 240);
        break;
    case LONK_MAD: {   /* you hit him: after his startle he walks 2.5 m off (less if there's no room: a wall, a ledge), turns
                          round and gets his own back: drops something nasty at your feet, has a snack, or something silly; then back
                          to his mood. (Squaring up to you, a dash and hops then a stare-down, was cut: goofy, then too much) */
        static float spot[2];
        static int step, how;
        static unsigned left;
        GUEST_CACHE(spot);
        GUEST_CACHE(step); GUEST_CACHE(how);
        GUEST_CACHE(left);
        if (entering) {
            float way[2] = {0, 0}, free = 0;
#if defined(TOTK_GAME_V143)
            static const float near[] = {0, 0.52f, -0.52f, 1.05f, -1.05f};
            if (ground_mode == GROUND_TERRAIN && isfinite(a[1])) free = fminf(best_way(a, atan2f(a[2] - p[2], a[0] - p[0]), near, 5, 2.5f, way), 2.5f);
#endif
            if (free < 0.8f) free = 0;   /* boxed in: he stays where he is */
            spot[0] = a[0] + way[0] * free; spot[1] = a[2] + way[1] * free;
            how = lonk_mad_force >= 0 ? lonk_mad_force : (int)lonk_plat_rand_u32(MAD_KINDS);
            lonk_mad_force = -1; step = 0; left = 240;
            lonk_say("[survey] lonk: mad, steps back %.1f m, then %s\n", free, mad_names[how]);
        }
        target[0] = a[0]; target[2] = a[2];
        if (step == 0) {   /* stepping back (his back to you), a 4 s limit (the startle doesn't count) */
            target[0] = spot[0]; target[2] = spot[1]; speed = 2.8f; stop = 0.1f; face_player = 0;   /* a brisk walk (tested: a little faster than 2) */
            if (!lonk_emote_left) left = tick_down(left);
            if (hypotf(spot[0] - a[0], spot[1] - a[2]) < 0.3f || !left) { step = 1; left = 30; }
        } else if (step == 1) {   /* turns round to you, a beat */
            if (!(left = tick_down(left)) && !spawn_left) {
                step = 2; left = 90;
                if (how == MAD_GIFT) {   /* monster bits, or (one time in five) a bomb barrel (cooked food isn't an actor of its
                                            own: Item_Cook_O_01/02, dubious and rock-hard food, never spawned) */
                    static const char *const bad[] = {"Item_Enemy_01", "Item_Enemy_02", "Item_Enemy_02", "Item_Enemy_04", "BarrelBomb"};
                    float lx = a[0] - p[0], lz = a[2] - p[2], ll = fmaxf(hypotf(lx, lz), 0.01f);
                    float at[3] = {p[0] + lx / ll * 0.9f, p[1] + 0.8f, p[2] + lz / ll * 0.9f}, off[3] = {0};
                    spawn_body = 0; spawn_where = at;
                    spawn_request("mad", bad[lonk_plat_rand_u32(sizeof bad / sizeof *bad)], off, frame, player);
                    spawn_where = NULL;
                } else {
                    /* a snack; or ew, or a victory dance (looking up, "wasn't me", was cut: a 0.8 s glance up, it read
                       as nothing at all: he backed off, looked at you and came back) */
                    lonk_emote_start(how == MAD_EAT ? GAIT_EAT : lonk_plat_rand_u32(2) ? GAIT_YUCK : GAIT_JUMP);
                    left = 1;
                }
            }
        } else if (step == 2) {   /* his reaction plays; done, back to his mood */
            int done = !(left = tick_down(left)) && !lonk_emote_left;
            if (done) { step = 3; lonk_phase_left = 1; lonk_say("[survey] lonk: not mad any more\n"); }
        }
        break;
    }
    case LONK_FLEE: {   /* away from you, one way (it turns when he gets stuck, below) */
        /* 25 m off, he stops and watches you; come within 12 m, he's off again. As a set mood he ran on till he was lost,
           popped back behind you, and ran again (seen) */
        static int watching;
        GUEST_CACHE(watching);
        float off = hypotf(a[0] - p[0], a[2] - p[2]);
        if (entering) { lonk_pick_flee(a, lonk_flee_from_set ? lonk_flee_from : p, 0); lonk_flee_from_set = 0; watching = 0; }
        else if (watching && off < 12) { watching = 0; lonk_pick_flee(a, p, 0); }
        else if (!watching && off > 25) watching = 1;
        if (watching) { target[0] = a[0]; target[2] = a[2]; stop = 0.3f; break; }
        target[0] = a[0] + lonk_flee[0] * 5; target[2] = a[2] + lonk_flee[1] * 5; speed = LONK_SPRINT; stop = 0; face_player = 0; break;
    }
    default: break;
    }
    /* emotes: arrived somewhere on a wander, he looks around; creeping up behind you and you turn round, he startles */
    /* behind you, out of your sight (behind your back) for 3 s: you can catch him again. Once a mood, he startled once
       at the start of a long behind and never again (tested) */
    static unsigned unseen;
    GUEST_CACHE(unseen);
    unseen = lonk_kind == LONK_BEHIND && (a[0] - p[0]) * fx + (a[2] - p[2]) * fz < 0 ? unseen + lonk_ticks : 0;
    if (unseen > 180 && lonk_emoted && !lonk_emote_left) lonk_emoted = 0;
    /* arrived somewhere on a wander: looks around, looks up, or has a snack (which is sometimes gross) */
    if (!lonk_emoted && !lonk_emote_left) {
        float lx = a[0] - p[0], lz = a[2] - p[2], ll = hypotf(lx, lz);
        if (!medic && lonk_kind == LONK_WANDER && lonk_v < 0.3f && contact.drop <= 0 && hypotf(target[0] - a[0], target[2] - a[2]) <= stop + 0.05f) {
            static const int pick[] = {GAIT_LOOK, GAIT_LOOK, GAIT_LOOK, GAIT_LOOKUP, GAIT_LOOKUP, GAIT_EAT, GAIT_EAT, GAIT_MEAL};
            if (lonk_armed) lonk_emoted = 1;
            else lonk_emote_start(pick[lonk_plat_rand_u32(sizeof pick / sizeof *pick)]);
        } else if (lonk_kind == LONK_BEHIND && (lonk_brain || lonk_home != -1) && !entering && ll > 0.5f && ll < 4 && (fx * lx + fz * lz) / ll > 0.8f) lonk_emote_start(GAIT_SURPRISE);
        if (lonk_emote_left) lonk_emoted = 1;
    }
#if defined(TOTK_GAME_V143)
    if (coop) {
        ally_health=duel.health;
        if (!duel.recovery && !duel.health.retreat && (coop_plan.spin || coop_plan.blast>0) &&
            coop_clearance(a,p,foe,target)) {
            speed=LONK_SPRINT; stop=.08f;
        }
        if (!volley.elapsed) team.draw_id=0;
        if ((duel.recovery && duel.reaction!=GAIT_PARRY) || duel.health.retreat==1) coop_steer(a,p,foe,target,0,1);
    } else if (combat_mood && ally_health.retreat==2 && !team.quiet) {
        memcpy(target,a,12);
        speed=0;
    }
#endif

    ctx->coop = coop; ctx->medic = medic; ctx->passage = passage; ctx->silent = silent;
    ctx->cues = cues; ctx->edges = edges; ctx->camera = camera; ctx->lens_ok = lens_ok;
    ctx->roll = roll; ctx->hp = hp; ctx->combat_mood = combat_mood;
    ctx->reset_team = reset_team; ctx->focus = focus; ctx->speed = speed; ctx->stop = stop;
    ctx->face_player = face_player; ctx->buddy_face = buddy_face; ctx->entering = entering;
    ctx->relocated = relocated; ctx->off = off; ctx->execute = execute;
    ctx->foe_track = foe_track; ctx->pack = pack; ctx->profile = profile; ctx->ready = ready;
    ctx->foe = foe; ctx->range_to_foe = range_to_foe;
}

static void step_player_actions(struct step_ctx *ctx) {
    uint64_t frame = ctx->frame;
    uintptr_t player = ctx->player;
    int coop = ctx->coop, medic = ctx->medic;
    float *p = ctx->p;
    float fx = ctx->fx, fz = ctx->fz;
    int bow_time = 0;
    float moved_p = ctx->moved_p, across = ctx->across, along = ctx->along;
    char *all = ctx->all;
    struct travel_input travel = ctx->travel;
    int escort = ctx->escort, passage = ctx->passage;
    int crouch = ctx->crouch, whistle_consumed = ctx->whistle_consumed;
    float *low_target = ctx->low_target;
    int silent = ctx->silent;
    int roll = ctx->roll;
    float *a = lonk_anchor;
    float *target = ctx->target;
    float speed = ctx->speed, stop = ctx->stop;
    int face_player = ctx->face_player, buddy_face = ctx->buddy_face;
    int execute = ctx->execute;
    struct coop_track *foe_track = ctx->foe_track;
    struct pack_read pack = ctx->pack;
    const struct coop_profile *profile = ctx->profile;
    float ready = ctx->ready;
    const float *foe = ctx->foe;
    float range_to_foe = ctx->range_to_foe;

#if defined(TOTK_GAME_V143)
    int follows_low = !escort && !coop && !medic && (lonk_kind == LONK_BUDDY || lonk_kind == LONK_STALK || lonk_kind == LONK_BEHIND);
    test_step = tick_down(test_step);
    test_sneak = tick_down(test_sneak);
    /* A dodge launches in the same tick it is selected. If a block or
       flinch won that tick, discard its unspent impulse before testing
       footing. Keep real jump emotes and aimed ledge jumps intact. */
    if ((lonk_kind == LONK_DUEL || whistle_consumed) && !lonk_air && lonk_jump > 0 && !lonk_jump_aimed &&
        !(lonk_emote_left && lonk_emote == GAIT_JUMP)) {
        lonk_say("[survey] duel: interrupted takeoff %.2f frame=%llu\n",lonk_jump,(unsigned long long)frame);
        lonk_jump = 0;
    }
    int grounded_low = !lonk_air && !lonk_swim && !lonk_climb && !lonk_falling && !lonk_jump && isfinite(a[1]);
    passage=passage && follows_low && grounded_low;
    if (passage) memcpy(target,low_target,sizeof ctx->target);
    lonk_sneak = grounded_low && ((follows_low && crouch) || passage || test_sneak || test_step);
    /* FrontRoll is a low step. The feet lift inside the clip, while the
       player's ground point travels about 3.7 m without a ballistic jump. */
    if (roll && lonk_sneak && (passage || roof_footprint(a,1.40f))) roll = 0;
    step_age = roll && lonk_sneak ? step_age + lonk_dt : 0;
    if (lonk_sneak) {
        if (lonk_emote != GAIT_JUMP) lonk_emote_left = 0;
        if (passage) {
            stop=0;
            face_player = 0;
            buddy_face = hypotf(a[0]-p[0], a[2]-p[2]) < 1.65f;
            speed = 3.6f;
        }
    }
    /* A dodge keeps its take-off direction, even if you release targeting
       mid-jump. SideStep includes forward jumps: wait for travel to tell. */
    static int last_step, was_side;
    static float lock_left;
    GUEST_CACHE(last_step); GUEST_CACHE(was_side);
    GUEST_CACHE(lock_left);
    int side_step = !strncmp(all, "SideStep|", 9) || !strcmp(all, "SideStep");
    int flip = !strncmp(all, "BackFlip|", 9) || !strcmp(all, "BackFlip");
    int step = flip ? 2 : side_step;
    int dueling = coop || lonk_kind == LONK_DUEL;
    if (!dueling) duel_bow = 0;
    if (dueling || silent) step = 0;
    int follows_lock = dueling || (!silent && follows_low && hypotf(p[0]-a[0],p[2]-a[2]) < 6) || test_lock;
    if (!lonk_air || lonk_dive || lonk_swim || lonk_climb) dodge = 0;
    if (dodge) dodge_age += lonk_dt;
    recover = fmaxf(0, recover-lonk_dt);
    /* Test only his own sword, then leave a second in guard. */
    const char *attack = all;
    if (dueling) {
        attack = "";
        float reach=range_to_foe;
        if (coop && !team.ranged && (duel.committed || duel.clock>=ready)) {
            float start[]={a[0],a[1]+1,a[2]}, hit[3];
            if (!coop_lane(start,foe,foe_track,hit) || fabsf(hit[1]-a[1])>=2) reach=100;
            else if (foe_track->kind!=C_NORMAL) reach=hypotf(hit[0]-a[0],hit[2]-a[2]);
        }
        int charging = !coop && (!strncmp(all,"ChargeWait",10) || !strncmp(all,"ChargeMove",10));
        duel.read_charge = charging && range_to_foe < 3.5f ? duel.read_charge+lonk_dt : 0;
        /* Read a held wind-up, then parry the release. Quick combo
           links never arm the counter. Commit once to each return. */
        duel.counter = duel.read_charge >= .55f ? .32f : fmaxf(0,duel.counter-lonk_dt);
        if (!duel.recovery && !duel.pressure && !duel.health.retreat && !duel.dead &&
            !dodge && !recover && grounded_low && !duel_bow && !duel.committed &&
            (!coop || (!coop_plan.hold && !coop_plan.flanking && !duel.brace && !duel.disengage)) && duel.clock >= ready &&
            !duel.opening && (!coop || (!team.ranged && range_to_foe>=profile->limit)) &&
            range_to_foe > .1f && reach < (duel.move == RIVAL_DASH ? 3.05f : coop && duel.move==RIVAL_SPIN ? 2.81f : 2.05f) &&
            !duel.counter && !duel.read_charge && lonk_armed && facing_foe(face,a,foe,range_to_foe)) {
            duel.committed = 1;
            if (coop && (execute || coop_plan.rescue)) duel.clock=ready+.36f+lonk_dt;  /* skip the wind-up */
            if (coop && duel.move==RIVAL_SPIN) duel.spin_wait=5.5f;
            duel.finish = 0;
            ++duel.sequence;
            duel.heavy = !strcmp(lonk_arm_kind,"Lsword");
            duel.travel = 0;
            duel.heading[0] = (foe[0]-a[0])/range_to_foe;
            duel.heading[1] = (foe[2]-a[2])/range_to_foe;
        }
        if (duel.committed) {
            float t = duel.clock-ready;
            attack = rival_move(duel.move,duel.heavy,t);
            /* Cancel only between combo links. Never drag an active
               blade after a retreating opponent. */
            int outside=reach>2.65f || (foe[0]-a[0])*duel.heading[0]+(foe[2]-a[2])*duel.heading[1]<.35f*range_to_foe;
            int whiff=duel.move==RIVAL_COMBO && (duel.heavy ? heavy_miss(t,outside,&duel.finish) :
                      t>.6f && outside && !strcmp(attack,"ChargeWait"));
            if (!*attack || whiff || !lonk_armed || duel.heavy != !strcmp(lonk_arm_kind,"Lsword")) {
                attack = "";
                duel.disengage = !coop && range_to_foe < 3.1f;
                if (coop) duel.after_burst=.55f;
                duel.committed = 0;
                duel.opening = coop ? .16f : duel.move == RIVAL_SPIN ? (duel.heavy ? .9f : .8f) :
                               duel.heavy && whiff ? .65f : .45f;
                if (!coop && rv.nemesis) ++rv.moves;
                if (!coop) duel.move=(duel.move+1)%RIVAL_MOVES;
                duel.clock = 0;
                duel.reverse ^= 1;
            }
        }
    }
    if (test_combo) {
        unsigned elapsed = 240 - test_combo;
        attack = elapsed < 36 ? "" : elapsed < 43 ? "ChargeWait" : elapsed < 57 ? "CutS1" :
                 elapsed < 63 ? "ChargeWait" : elapsed < 79 ? "CutS2" :
                 elapsed < 85 ? "ChargeWait" : elapsed < 101 ? "CutS3" :
                 elapsed < 108 ? "ChargeWait" : elapsed < 169 ? "CutSF" : "";
        if (test_jump_cut) {
            if (elapsed >= 36 && elapsed < 48 && grounded_low && !lonk_emote_left && !lonk_jump)
                lonk_test_land = .64f;
            attack = elapsed < 48 ? "" : elapsed < (!strcmp(lonk_arm_kind, "Lsword") ? 73 : 66) ? "CutJumpSt" :
                     elapsed < 84 ? "CutJumpEd" : elapsed < 120 ? "CutJumpLand" : "";
        }
        if (test_charge)
            attack = elapsed < 36 ? "" : elapsed < 95 ? "ChargeWait" :
                     elapsed < 144 ? "ChargeMove" : elapsed < 207 ? "ChargeAttack" : "";
        if (!test_jump_cut && !strcmp(lonk_arm_kind, "Lsword")) {
            if (test_charge) attack = elapsed < 12 ? "" : elapsed < 158 ? "ChargeLSwordSpin" : elapsed < 230 ? "ChargeAttack" : "";
            else attack = elapsed < 24 ? "" : elapsed < 42 ? "ChargeLSwordSpin" : elapsed < 90 ? "CutS1" :
                          elapsed < 165 ? "CutSF" : elapsed < 220 ? "CutDash" : "";
        }
        test_combo = tick_down(test_combo);
    }
    /* Sprint sheathes the sword. CutDash begins one frame before the
       drawn flag changes, with the weapon already high on the right. */
    int dash_start = !strncmp(attack, "CutDash", 7) && (!attack[7] || attack[7] == '|');
    int mirror = follows_lock && lonk_twin && (lonk_armed || dash_start) &&
                 !lonk_sneak && !lonk_swim && !lonk_climb && !lonk_you_moved;
    int cut = sword_cut(mirror && (!strcmp(lonk_arm_kind, "Sword") || !strcmp(lonk_arm_kind, "Spear")) ? attack : "");
    int heavy = heavy_cut(mirror && !strcmp(lonk_arm_kind, "Lsword") ? attack : "", lonk_dt);
    /* CutJumpSt plays through frame 16 at 30 Hz. CutJumpEd resumes
       the same swing at 17, using the falling loop only on long drops. */
    static float raised, descending, landed;
    GUEST_CACHE(raised); GUEST_CACHE(descending); GUEST_CACHE(landed);
    if (heavy == GAIT_HEAVY_JUMP) raised += lonk_dt;
    heavy_jump_rate = 1.f;
    if (heavy == GAIT_HEAVY_DROP) {
        if (!descending && raised > 0)
            heavy_jump_rate += fmaxf(0, 17.f / 30 - raised) / lonk_dt;
        descending += lonk_dt;
        if (descending < .7f && raised > 0) heavy = GAIT_HEAVY_JUMP;
    } else {
        descending = 0;
        if (heavy != GAIT_HEAVY_JUMP) raised = 0;
        if (raised > 16.f / 30) heavy_jump_rate = 0;
    }
    landed = heavy == GAIT_HEAVY_LAND ? landed + lonk_dt : 0;
    if (landed > 1.f) heavy = 0;
    if (heavy) cut = heavy;
    int airborne_cut = cut == GAIT_JUMP_CUT || cut == GAIT_HEAVY_JUMP || cut == GAIT_HEAVY_DROP;
    /* Taps use the same preparation. Switch to the looping hold
       once the blade reaches the back of the wind-up. */
    lonk_winding = cut >= GAIT_WINDUP && cut <= GAIT_WINDUP_3 ? lonk_winding + lonk_dt : 0;
    if (lonk_winding >= .65f) cut = cut == GAIT_WINDUP_L ? GAIT_CHARGE_L : GAIT_CHARGE;
    if (cut) {
        if (lonk_emote == GAIT_EQUIP || lonk_emote == GAIT_LOOK || lonk_emote == GAIT_LOOKUP ||
            (airborne_cut && lonk_emote == GAIT_JUMP)) lonk_emote_left = 0;
    }
    int bow_out=lonk_bow;
    if (!dueling && follows_lock && lonk_twin && travel.air_bow && lonk_air) bow_out=player_bow_out(player);
    int bow = follows_lock && lonk_twin && bow_out && !lonk_sneak && !lonk_swim && !lonk_climb &&
              !lonk_dive && !lonk_you_moved && !cut && !dodge;
    int air_bow = bow && !dueling && lonk_air && travel.air_bow;
    int shot = bow ? (dueling ? duel_bow : bow_pose(all, air_bow)) : 0;
    /* Between aerial shots the upper slot briefly clears. Keep following
       the player's slowed travel until the bow goes away or we land. */
    shot=air_pose(&draw,air_bow,shot,travel.empty_upper,fminf(lonk_dt_wall,1.f/15));
    bow_time=air_bow && shot;
    if (bow) {
        if (lonk_emote == GAIT_EQUIP || lonk_emote == GAIT_LOOK || lonk_emote == GAIT_LOOKUP ||
            (air_bow && shot && lonk_emote == GAIT_JUMP)) lonk_emote_left = 0;
    }
    int targeting = dueling || !strncmp(all, "LockOn", 6) || step || !strncmp(all,"SideStepLand",12) ||
                    !strncmp(all,"BackFlipLand",12) || test_lock;
    lock_left = !follows_lock || lonk_sneak || lonk_swim || lonk_climb || lonk_you_moved ? 0 :
                targeting ? .14f : fmaxf(0,lock_left-lonk_dt);
    /* Keep the stride over short drops, just as ordinary walking does.
       A dodge still needs solid footing at take-off. */
    int locking = lock_left > 0 && (dodge || (!lonk_air && !lonk_jump && lonk_falling <= 12 && isfinite(a[1])));
    /* Keep the combat stride through the short PvE recovery. Dropping
       lock here selected idle for one frame before the approach resumed. */
    if (dueling && (duel.health.retreat || (!coop && duel.opening))) {
        locking = 0;
        if (duel.health.retreat == 1) face_player = 0;
    }
    if (locking) {
        if (lonk_emote == GAIT_LOOK || lonk_emote == GAIT_LOOKUP || lonk_emote == GAIT_EAT) lonk_emote_left = 0;
    }
    int incoming_cut = !coop && (!strncmp(all,"Cut",3) || !strncmp(all,"ChargeAttack",12));
    int reset_hop = duel.disengage && !duel.opening && duel.clock < 1.35f;
    if (coop && duel.disengage==2) reset_hop=2;
    if (coop) duel.disengage=0;
    int evade = dueling && !duel.opening && !duel.cooldown && !duel.recovery && !duel.health.retreat &&
                !duel.committed && !duel.dead && !duel_bow && !recover && grounded_low &&
                ((duel.pressure && range_to_foe < 2.8f) || (incoming_cut && range_to_foe < 3.2f) ||
                 (reset_hop && (reset_hop==2 || range_to_foe < 4.2f)));
    if (locking && grounded_low && !lonk_emote_left && (evade || test_dodge || (step && step != last_step))) {
        int dir = test_dodge == 3 ? 0 : test_dodge ? test_dodge : flip ? 2 : fabsf(across) > fabsf(along) ? (across > 0 ? 1 : -1) : 0;
        if (evade) {
            int back = coop ? !pack.flanked && range_to_foe<1.6f :
                       range_to_foe < 1.6f || (reset_hop && duel.reverse) || duel.pressure;
            dir = back ? 2 : (++duel.evade % 2 ? 1 : -1);
            if (coop && pack.flanked && fabsf(pack.x)+fabsf(pack.z)>.2f)
                dir=pack.x*(a[2]-foe[2])+pack.z*(foe[0]-a[0])>=0 ? 1 : -1;
            duel.disengage = 0;
            duel.cooldown = 1.65f;
            if (incoming_cut && !duel.pressure) duel.clock = 2.05f;
        }
        if (evade || test_dodge || flip || (was_side && moved_p > .005f)) {
            last_step = step;
            recover = 0;
            float ux = dir == 2 ? -fx : dir ? -fz*dir : fx;
            float uz = dir == 2 ? -fz : dir ? fx*dir : fz;
            if (evade && reset_hop==2) {
                ux=dir==2 ? -duel.guard_dir[0] : -duel.guard_dir[1]*dir;
                uz=dir==2 ? -duel.guard_dir[1] : duel.guard_dir[0]*dir;
            } else if (evade && range_to_foe > .01f) {
                ux = dir == 2 ? (a[0]-foe[0])/range_to_foe : (a[2]-foe[2])*dir/range_to_foe;
                uz = dir == 2 ? (a[2]-foe[2])/range_to_foe : (foe[0]-a[0])*dir/range_to_foe;
            }
            float landing[]={a[0]+ux*2.5f,a[1],a[2]+uz*2.5f};
            float floor_y,up,water;
            int safe_land=!dueling || (coop ? coop_route(a,landing,p) :
                ray_floor(landing[0],landing[2],a[1]+.65f,a[1]-.8f,&floor_y,&up) && up>.6f &&
                !water_surface(landing[0],landing[2],floor_y+1,floor_y,&water));
            if (safe_land && !low_roof(a, 2.85f) && !ray_blocked(a, ux, uz, .65f)) {
                dodge = dir == 2 ? GAIT_FLIP : dir < 0 ? GAIT_HOP_L : dir > 0 ? GAIT_HOP_R : GAIT_HOP_F;
                float pace = dir == 2 ? 4.6f : 5.55f;
                launch[0] = ux*pace; launch[1] = uz*pace;
                dodge_age = 0;
                lonk_jump = dir == 2 ? 8.8f : dir ? 7.55f : 8.2f;
            }
        }
    } else if (!step || !grounded_low || !locking) last_step = step;
    was_side = side_step;
    test_dodge = 0;
    test_lock = tick_down(test_lock);
    lonk_fake_glide = tick_down(lonk_fake_glide);
    if (lonk_test_land > 0) {
        float height = lonk_test_land, hit[3];
        lonk_test_land = 0;
        float start[3] = {a[0], a[1]+0.2f, a[2]}, end[3] = {a[0], a[1]+height+2.0f, a[2]};
        if (!lonk_air && !lonk_swim && !lonk_climb && !lonk_falling && !lonk_jump && lonk_v < 0.1f &&
            isfinite(a[1]) && ground_mode == GROUND_TERRAIN && !ray_cast(start,end,hit,NULL)) {
            lonk_emote_start(GAIT_JUMP);
            lonk_jump = sqrtf(2*LONK_GRAVITY*height);
            lonk_say("[survey] lonk: test landing from %.1f m\n", height);
        } else lonk_say("[survey] lonk: test landing skipped (moving or no headroom)\n");
    }
    sail.missing=travel.missing ? sail.missing+lonk_dt : 0;
    lonk_you_glide = (travel.sail || lonk_fake_glide || (sail.side && travel.missing && sail.missing<=.1f)) &&
                     !silent && !dueling && !shot && !cut && !dodge && !lonk_dive && !lonk_swim && !lonk_climb &&
                     !lonk_you_moved && ground_mode==GROUND_TERRAIN && follows_low;
    lonk_fake_climb = tick_down(lonk_fake_climb);
    lonk_you_climb = strstr(all, "Climb") != NULL || lonk_fake_climb;
    lonk_fake_climbjump = tick_down(lonk_fake_climbjump);
    lonk_you_climbjump = strstr(all, "ClimbJump") != NULL || lonk_fake_climbjump;
    if (lonk_you_glide && lonk_emote==GAIT_LOOKUP) lonk_emote_left=0;
#endif

    ctx->bow_time = bow_time; ctx->passage = passage; ctx->roll = roll; ctx->speed = speed;
    ctx->stop = stop; ctx->face_player = face_player; ctx->buddy_face = buddy_face;
    ctx->grounded_low = grounded_low;
    ctx->side_step = side_step; ctx->flip = flip; ctx->dueling = dueling;
    ctx->attack = attack; ctx->cut = cut; ctx->heavy = heavy;
    ctx->airborne_cut = airborne_cut; ctx->bow = bow; ctx->air_bow = air_bow;
    ctx->shot = shot; ctx->locking = locking;
    ctx->follows_low = follows_low; ctx->follows_lock = follows_lock;
}

static int soul_hostile(const float *p) {
    for (unsigned i=0;i<8;i++) {
        const struct coop_track *t=&team.tracks[i];
        if (t->actor && t->life>0 && t->age<.75f && wl_dist(t->pos,p)<=8) return 1;
    }
    return lonk_enemy_left && wl_dist(lonk_enemy,p)<=8;
}

static int soul_photo(int camera,int whistle) {
    /* The stationary lock gait carries the equipped guard layers. */
    static const int poses[]={GAIT_PARTY,GAIT_LOCK,GAIT_SURPRISE};
    if (!soul.photo) soul.photo=1;
    else if ((camera && !soul.camera) || (whistle && !soul.whistle)) soul.photo=soul.photo%3+1;
    return poses[soul.photo-1];
}

static int soul_idle(struct step_ctx *ctx,int available) {
    if (!available || player_speed>=.2f || ctx->moved_p>.3f || fabsf(ctx->bow_dy)>.3f ||
        (soul.idle && hypotf(wl_dist(ctx->p,soul.anchor),ctx->p[1]-soul.anchor[1])>.3f)) {
        soul.idle=0;
        return 0;
    }
    if (!soul.idle) memcpy(soul.anchor,ctx->p,sizeof soul.anchor);
    unsigned before=soul.idle;
    if (soul.idle<1080) soul.idle+=lonk_ticks;
    if (soul.idle<360) return 0;
    if (soul.idle<450) return GAIT_LOOK;
    if (soul.idle<900) return 0;
    if (before<900) {
        unsigned n=soul.snacks++;
        soul.snack=(n*7+3)%20<3 ? GAIT_YUCK : n%2 ? GAIT_MEAL : GAIT_EAT;
    }
    if (wl.prop.key && wl_dist(lonk_anchor,wl.prop.at)<4 && wl_dist(ctx->p,wl.prop.at)<5)
        return GAIT_LOW;
    return soul.idle<1080 ? soul.snack : 0;
}

static void soul_start(enum soul_event event,unsigned ticks) {
    soul.event=event; soul.left=ticks; soul.wait=0;
    soul.poke_stowed=0;
    soul.idle=0;
}

static void soul_victory_voice(uintptr_t player) {
    if (!player || sfx.mute || lonk_paused || !sound_ready()) return;
    uintptr_t owner=0;
    for (unsigned i=0;i<stalker_count;i++) {
        if (!is_lonk_name(stalkers[i].name)) continue;
        if (owner || !stalker_live(i)) return;
        owner=stalkers[i].actor;
    }
    if (!owner || owner==player) return;
    /* A finisher can still have the voice on cooldown at camp clear. */
    sfx.cooldown[S_VOICE]=0;
    sound_tick(S_VOICE,player,owner,"PV001");
}

static void soul_tick(struct step_ctx *ctx,int companion,int available,int poke) {
    int whistle=ctx->travel.whistle;
    int call=whistle && !soul.whistle && ctx->off<4.5f && lonk_kind==LONK_BUDDY;
    int photo=lonk_kind==LONK_PHOTO;
    int pose=photo ? soul_photo(ctx->camera,whistle) : 0;
    soul.whistle=whistle;
    soul.camera=ctx->camera;
    soul.call_cd=tick_down(soul.call_cd);
    soul.poke_cd=tick_down(soul.poke_cd);
    soul.mishap_cd=tick_down(soul.mishap_cd);
    ctx->soul_gait=ctx->look_away=0;
    if (ctx->dueling || coop_active || rv.phase || ctx->hp<=0 || ctx->silent || ctx->travel.ride ||
        strstr(ctx->all,"Swim") || strstr(ctx->all,"Surfing") ||
        ctx->travel.sail || surf.pose || lonk_climb || lonk_swim || lonk_air || !ctx->grounded_low ||
        lonk_you_climb || lonk_you_glide || lonk_pose>=0 || test_lock || test_combo ||
        ground_mode!=GROUND_TERRAIN || ctx->changed || ctx->moved_p>2 || fabsf(ctx->bow_dy)>2) {
        soul_interrupt();
        return;
    }
    if (photo) {
        soul_interrupt();
        if (!ctx->lens_ok || ctx->cut || ctx->shot || dodge) return;
        ctx->soul_gait=pose;
        ctx->look_away=pose==GAIT_SURPRISE;
    } else {
        int near=(call || ctx->hp_loss || soul.event==SOUL_CALL) && soul_hostile(ctx->p);
        if (soul.event && !(soul.event==SOUL_WIN && lonk_gait!=GAIT_PARTY && soul.wait<60))
            soul.left=tick_down(soul.left);
        else if (soul.event==SOUL_WIN) soul.wait+=lonk_ticks;
        if (ctx->victory) {
            soul_start(ctx->victory,ctx->victory==SOUL_WIN ? 72 : 60);
            if (ctx->victory==SOUL_WIN) soul_victory_voice(ctx->player);
        } else if (poke && !soul.poke_cd) {
            soul_start(SOUL_POKE,75);
            soul.poke_cd=300;
            sound_cue(S_GUARD,ctx->frame);
        } else if (ctx->hp_loss && companion && !near && !soul.mishap_cd && ctx->off<20) {
            soul_start(SOUL_MISHAP,120);
            soul.mishap_cd=360;
        } else if (call && !near && !soul.call_cd && !ctx->medic) {
            soul_start(SOUL_CALL,18);
            soul.hop=lonk_armed || lonk_v>.3f;
            soul.call_cd=330;
        }
        if (soul.event==SOUL_CALL && (near || ctx->off>=4.5f || lonk_kind!=LONK_BUDDY)) soul_interrupt();
        if (soul.event==SOUL_CALL && !soul.left) {
            sound_cue(S_CALL,ctx->frame);
            if ((soul.hop || lonk_armed || lonk_v>.3f) && !low_roof(lonk_anchor,3) && lonk_emote_start(GAIT_JUMP)) {
                lonk_jump=LONK_JUMP;
                soul_interrupt();
                return;
            }
            soul_start(SOUL_ACK,72);
        }
        if (!soul.left) soul.event=SOUL_NONE;
        switch (soul.event) {
        case SOUL_CALL: break;  /* turn first */
        case SOUL_ACK: case SOUL_WIN: ctx->soul_gait=GAIT_PARTY; break;
        case SOUL_MISHAP: ctx->soul_gait=soul.left>72 ? GAIT_SURPRISE : GAIT_SULK; break;
        case SOUL_POKE: ctx->soul_gait=soul.left>60 ? GAIT_SHIELD_HIT : GAIT_SULK; break;
        case SOUL_STOLEN: ctx->soul_gait=GAIT_SULK; break;
        default:
            ctx->soul_gait=soul_idle(ctx,available && !wl.active && !lonk_emote_left);
            if (!ctx->soul_gait) return;
        }
    }
    if (wl.active) wl_stop();
    if (ctx->soul_gait && ctx->soul_gait!=GAIT_LOCK && ctx->soul_gait!=GAIT_SHIELD_HIT) {
        if (lonk_twin && (lonk_armed || lonk_bow || lonk_shield) &&
            (soul.event!=SOUL_POKE || !soul.poke_stowed)) {
            if (!sheathe_request) sheathe_request=1;
            if (soul.event==SOUL_POKE) soul.poke_stowed=1;
        }
        ride_stowed=1;
    }
    lonk_emote_left=0;
    ctx->cut=ctx->heavy=ctx->locking=ctx->bow=ctx->shot=0;
    ctx->buddy_face=0;
    ctx->face_player=1;
    memcpy(ctx->target,lonk_anchor,sizeof ctx->target);
}

static void step_world_life_and_soul(struct step_ctx *ctx) {
    uintptr_t player = ctx->player;
    float *p = ctx->p, *a = lonk_anchor, *target = ctx->target;
    float fx = ctx->fx, fz = ctx->fz, off = ctx->off;
    float bow_dy = ctx->bow_dy, moved_p = ctx->moved_p;
    char *all = ctx->all, *cur = all;
    char (*your_cmds)[48] = ctx->your_cmds;
    struct travel_input travel = ctx->travel;
    struct wl_input cues = ctx->cues;
    unsigned edges = ctx->edges;
    int camera = ctx->camera, hp = ctx->hp, focus = ctx->focus;
    int escort = ctx->escort, passage = ctx->passage, crouch = ctx->crouch, silent = ctx->silent;
    int whistle_consumed = ctx->whistle_consumed, discontinuity = ctx->discontinuity;
    int follows_low = ctx->follows_low, follows_lock = ctx->follows_lock;
    int coop = ctx->coop, medic = ctx->medic, grounded_low = ctx->grounded_low;
    int dueling = ctx->dueling, cut = ctx->cut, shot = ctx->shot, locking = ctx->locking;

    /* he watches what you do (your body slot's command, when it changes): you jump (or flip, or roll), he jumps a beat
       later; you get hit (frozen, eaten), he startles; you swing at him, he's mad (LONK_MAD); you whistle, he comes; you open a chest,
       get something or cook something great, he celebrates; you cook something bad, yuck; you climb or glide, he looks up
       at you; you start Ultrahand, look around or talk to someone, he looks around too */
    int companion=lonk_kind==LONK_BUDDY || (lonk_brain && lonk_kind==LONK_STALK && !lonk_no_buddy);
    int safe=!silent && wl_allowed(rv.phase || dueling, coop_active || medic || lonk_enemy_left || cut || shot ||
                        locking || dodge || focus || lonk_armed || hp<=0,
                        !grounded_low || lonk_you_climb || lonk_you_glide || cues.busy,
                        lonk_sneak || crouch || cues.low || passage || (sneak_release>0 && !wl.active && soul.idle<900),
                        lonk_pose>=0 || !*all || ground_mode!=GROUND_TERRAIN);
    {   /* your camera comes out (the pad up, or a selfie): he photobombs it */
        if (safe && lonk_kind != LONK_PHOTO &&
            !(lonk_kind == LONK_WANDER && to_goto) && camera && !lonk_you_camera && hypotf(p[0] - a[0], p[2] - a[2]) < 30 && lonk_kind != LONK_FIGHT && lonk_kind != LONK_MAD &&
            lonk_kind != LONK_STAY && lonk_kind != LONK_SPAR &&   /* (staying means staying) */
            !lonk_air && !lonk_swim && !lonk_climb) {
            lonk_say("[survey] lonk: your camera! photobombs it\n");
            lonk_you_camera = camera;
            lonk_enter(LONK_PHOTO, 1200);
        }
        lonk_you_camera = camera;
    }
    static int supported;
    GUEST_CACHE(supported);
    int ordinary=follows_low && !rv.phase && !lonk_enemy_left && !test_lock && !test_combo && grounded_low && !silent && !discontinuity && !locking && !shot && !cut &&
                 !lonk_emote_left && !lonk_you_moved && !travel.throwing && off<20 && ground_mode==GROUND_TERRAIN;
    int observe=ordinary && travel.jump && travel.empty_upper && !cues.hand && !cues.bits;
    if (!observe) ascent=(struct ascent){0};
    if (discontinuity || !lonk_jump || match_serial!=emote_serial || lonk_jump_aimed) match_g=0;
    if (observe && supported && strcmp(your_cmds[0],"Jump")) ascent.age=lonk_dt;
    supported=0;
    if (ordinary && travel.foot && fabsf(bow_dy)<lonk_dt) {
        float h,up;
        supported=ray_floor(p[0],p[2],p[1]+.25f,p[1]-.18f,&h,&up) && up>.6f && fabsf(h-p[1])<.18f;
    }
    if (escort) {
        for (int i=0;i<4 && cur;i++) {
            size_t len=strcspn(cur,"|");
            snprintf(your_cmds[i],sizeof your_cmds[i],"%.*s",(int)len,cur);
            cur=cur[len] ? cur+len+1 : NULL;
        }
        cur=NULL;
    }
    /* Consume only the relevant command edges. Keep ordinary provocations
       in auto mode and leave the other animation slots independent. */
    int poke=0;
    if (!escort && !dueling && !rv.phase && companion) {
        int friendly=lonk_kind==LONK_BUDDY && melee_ff<0 && !lonk_enemy_left && !team.selected &&
                     off>.1f && off<=2 && (fx*(a[0]-p[0])+fz*(a[2]-p[2]))>.5f*off;
        const char *cmd=all;
        for (int i=0;i<4 && cmd;i++) {
            int sword=friendly && (!strncmp(cmd,"CutS",4) || slot_is(cmd,"CutDash"));
            if (sword || (!strncmp(cmd,"Damage",6) && (ctx->hp_loss || soul.mishap_cd))) {
                if (sword && !slot_is(cmd,your_cmds[i])) poke=1;
                snprintf(your_cmds[i],sizeof your_cmds[i],"%.*s",(int)strcspn(cmd,"|"),cmd);
            }
            cmd=strchr(cmd,'|');
            if (cmd) ++cmd;
        }
    }
    for (int slot = 0; slot < 4 && !escort; slot++) {
        if (!cur) { your_cmds[slot][0]=0; continue; }
        char *bar = strchr(cur, '|'), cmd[48];
        snprintf(cmd, sizeof cmd, "%.*s", bar ? (int)(bar - cur) : (int)strlen(cur), cur);
        cur = bar ? bar + 1 : NULL;
        if (!strcmp(cmd, your_cmds[slot])) continue;
        snprintf(your_cmds[slot], sizeof your_cmds[0], "%s", cmd);
        if (whistle_consumed || travel.whistle || rv.phase || !cmd[0] || dueling || medic) continue;
        int react = -1, near = hypotf(p[0] - a[0], p[2] - a[2]) < 20 && lonk_kind != LONK_PARTY && lonk_kind != LONK_FIGHT;
        float lx = a[0] - p[0], lz = a[2] - p[2], ll = hypotf(lx, lz);
        int facing_him = ll > 0.1f && (fx * lx + fz * lz) / ll > 0.5f;
        if (!strcmp(cmd, "Jump") || (!follows_lock && (!strcmp(cmd, "BackFlip") || !strcmp(cmd, "SideStep")))) react = GAIT_JUMP;
        else if (!strncmp(cmd, "Damage", 6) || !strcmp(cmd, "Freeze") || !strcmp(cmd, "Eaten")) react = GAIT_SURPRISE;
        else if ((!strncmp(cmd, "CutS", 4) || !strcmp(cmd, "CutDash") || !strncmp(cmd, "ChargeAttack", 12) || !strcmp(cmd, "ChargeLSwordSpin")) &&
                 ll < 3 && facing_him && !lonk_enemy_left && !test_combo && !test_lock && !lonk_fake_enemy && hp>0 && lonk_kind!=LONK_SPAR && lonk_kind!=LONK_FIGHT) {   /* swinging at him: he's mad (running off for good got lost on
                                                                    cliffs and in water; now he only steps back) */
            if (!rival_provoke()) continue;
            lonk_say("[survey] lonk: you swung at him (%s)\n", cmd);
            lonk_enter(LONK_MAD, 600); lonk_emote_start(GAIT_SURPRISE);
        } else if ((!strncmp(cmd, "CutS", 4) || !strcmp(cmd, "CutDash") || !strncmp(cmd, "ChargeAttack", 12) || !strcmp(cmd, "ChargeLSwordSpin")) &&
                   !team.quiet && !coop && lonk_enemy_left && lonk_kind != LONK_MAD) {   /* you're fighting something he's seen: he joins in */
            lonk_you_swung = 0;
            if (lonk_kind != LONK_SPAR && lonk_kind != LONK_FIGHT) { lonk_say("[survey] lonk: fights beside you\n"); lonk_enter(LONK_SPAR, 1800); }
        } else if (!strcmp(cmd, "UltraHandStart") || !strncmp(cmd, "LookAround", 10) || !strcmp(cmd, "Talk") || !strcmp(cmd, "TalkHello")) react = GAIT_LOOK;
        else if (!strncmp(cmd, "OpenTreasureBox", 15) || !strcmp(cmd, "Get") || !strcmp(cmd, "GetCookingVeryGood") || !strcmp(cmd, "GetCookingGood")) react = GAIT_JUMP;
        else if (!strcmp(cmd, "GetCookingBad")) react = GAIT_YUCK;
        else if (!strncmp(cmd, "Climb", 5) || !strcmp(cmd, "Glide")) react = GAIT_LOOKUP;
        if (companion && (!strcmp(cmd,"UltraHandStart") || !strncmp(cmd,"OpenTreasureBox",15) ||
            !strncmp(cmd,"GetCooking",10) || (!strcmp(cmd,"Get") && (wl.get || wl.gap || cues.bits)))) continue;
        if (companion && (react==GAIT_LOOK || !strcmp(cmd,"Get")) && (!safe || wl.gap || cues.bits || wl.active)) continue;
        int jumping = lonk_emote_left && lonk_emote == GAIT_JUMP;
        if (react == GAIT_JUMP && (jumping || lonk_jump > 0)) react = -1;   /* one jump per jump of yours: the slots report it more than once */
        if (lonk_sneak && (passage || react != GAIT_JUMP || roof_footprint(a,2.7f))) react = -1;
        if (!strcmp(cmd,"Jump") && (ascent.age || (slot && travel.jump))) continue;
        if (lonk_air) react = -1;   /* in the air he's busy */
        if (react >= 0 && near && (!lonk_emote_left || react == GAIT_SURPRISE)) {
            lonk_say("[survey] lonk: you %s\n", cmd);
            if (lonk_emote_start(react)) {
                if (companion && react==GAIT_LOOK) wl.gap=720;
                if (react == GAIT_JUMP) lonk_jump = LONK_JUMP;
                if (react == GAIT_PARTY) lonk_emote_left = 150;
            }
        }
    }
    if (ascent.age) {
        int n=ascent.n;
        float slope=bow_dy/lonk_dt;
        if (slope>2 && slope<12 && n<24) {
            ascent.y[n]=p[1];
            ascent.t[n]=n ? ascent.t[n-1]+lonk_dt : 0;
            ++ascent.n;
        }
        if ((n && ascent.n==n) || ascent.age>=.179999f ||
            (ascent.n>=4 && ascent.t[ascent.n-1]>=.099999)) {
            if (ordinary && !lonk_jump && slope>0 && lonk_emote_start(GAIT_JUMP)) {
                lonk_jump=LONK_JUMP;
                match_serial=emote_serial;
                match_g=jump_fit(&ascent);
                lonk_say("[survey] jump: samples=%d delay=%.3f gravity=%.2f\n",ascent.n,ascent.age,match_g ? match_g : LONK_GRAVITY);
            }
            ascent=(struct ascent){0};
        } else ascent.age+=lonk_dt;
    }
    int material=travel.throwing==THROW_CHARGE || travel.throwing==THROW_RELEASE ?
                 bb_bool(player,"IsThrowMaterial") : -1;
    int watch_throw=throw_watch(&watching,travel.throwing,material,
                    (travel.throwing || watching.left) && safe && companion && off<6 && !lonk_emote_left && !lonk_jump && lonk_pose<0 &&
                    !discontinuity && lonk_v<.3f && !low_roof(a,1.85f),lonk_dt);
    int available=!watch_throw && safe && companion && (lonk_kind==LONK_BUDDY || lonk_kind==LONK_STALK) &&
                  !rv.phase && !camera && !whistle_consumed && player_speed<.3f && lonk_speed<.2f &&
                  !strstr(all,"Swim") && moved_p<.1f && fabsf(bow_dy)<.1f && !lonk_jump && !lonk_you_moved;
    wl_tick(player,a,p,fx,fz,cues,edges,available,
            companion, face[0]*fx+face[1]*fz>.81915f);
    soul_tick(ctx,companion,available,poke);
    ctx->companion_clip = wl_owned();
    if (wl.active) {
        target[0]=a[0]; target[2]=a[2];
        ctx->buddy_face=0; ctx->face_player=1;
    }

    ctx->safe = safe;
    ctx->watch_throw = watch_throw;
}

static void step_duel_contact(struct step_ctx *ctx) {
    uint64_t frame = ctx->frame;
    uintptr_t player = ctx->player;
    int coop = ctx->coop;
    float *p = ctx->p;
    float fx = ctx->fx, fz = ctx->fz, moved_p = ctx->moved_p;
    char *all = ctx->all;
    int hp = ctx->hp;
    float *a = lonk_anchor;
    float *target = ctx->target;
    float speed = ctx->speed;
    int entering = ctx->entering;
    float off = ctx->off;
    int grounded_low = ctx->grounded_low, side_step = ctx->side_step, flip = ctx->flip;
    int dueling = ctx->dueling, cut = ctx->cut, shot = ctx->shot, locking = ctx->locking;

    /* you keep shoving him (in his 1.1 m, moving): he sulks */
    static unsigned shoved;
    GUEST_CACHE(shoved);
    if (hypotf(p[0] - a[0], p[2] - a[2]) < 1.2f && player_speed > 1) shoved += lonk_ticks;
    else shoved = tick_down(shoved);
    if (!rv.phase && lonk_kind != LONK_DUEL && shoved > 90 && !lonk_emote_left) { lonk_emote_start(GAIT_SULK); shoved = 0; }

#if defined(TOTK_GAME_V143)
    int practice_finish = 0;
    if (coop || !dueling || entering) test_impact = 0;
    if (!coop && dueling && grounded_low && !duel.dead && !duel.health.retreat) {
        float center[3], *shield = NULL;
        int guarding = (lonk_gait >= GAIT_LOCK && lonk_gait <= GAIT_RIGHT) ||
                       (lonk_gait >= GAIT_BLOCK && lonk_gait <= GAIT_PARRY);
        if (guarding && !duel.opening && lonk_shield && (p[0]-a[0])*face[0]+(p[2]-a[2])*face[1] > .3f*off) {
            for (unsigned i = 0; i < stalker_count; i++) {
                if (!is_lonk_name(stalkers[i].name)) continue;
                uintptr_t eu = pouch_eu(stalkers[i].actor), gear = eu ? eu_link_actor(eu,4) : 0;
                if (gear && read_mem(gear+ACTOR_POS,center,sizeof center) && valid_xyz(center) &&
                    (center[0]-a[0])*face[0]+(center[2]-a[2])*face[1] > .1f) shield = center;
            }
        }
        /* Track visual touches independently of native contacts. A timed guard can
           interrupt him. Never call Player damage or durability code. */
        /* The course supplies only a virtual defender, never Player input. */
        int mock = test_impact && test_impact < 76 && lonk_gait == GAIT_CUT1;
        const char *defense = mock ? "GuardJust" : all;
        int guarding_now=0;
        for (int i=0;i<4 && defense;i++) {
            guarding_now |= slot_is(defense,"GuardJust");
            defense=strchr(defense,'|');
            if (defense) ++defense;
        }
        duel.guard_age = guarding_now ? duel.guard_age+lonk_dt : 0;
        float strike_clock;
        int striking = mock || (lonk_body && read_mem(lonk_body+0x1ec,&strike_clock,4) &&
                                melee_window(lonk_gait,strike_clock));
        if (!striking) duel.tagged = 0;
        int crossed=0;
        int clean=duel.committed && !rv.nemesis && !test_combo && !test_impact && !test_lock &&
                  !lonk_fake_enemy && !guarding_now && !strstr(all,"Damage") && !duel.recovery &&
                  !duel.tagged && !melee_contacts && lonk_armed && moved_p<1 &&
                  (duel.move==RIVAL_COMBO || duel.move==RIVAL_DASH) && duel_locked();
        int native_guard = melee_weapon && melee_gait == lonk_gait && melee_contacts &&
                           melee.friendly && guarding_now && duel.guard_age <= .24f;
        if (striking && (duel.tagged != lonk_gait || native_guard)) {
            uintptr_t eu = pouch_eu(player), gear = eu ? eu_link_actor(eu,4) : 0;
            float guard[3], *cover = NULL;
            int just = guarding_now && duel.guard_age <= .24f;
            if ((just || !strncmp(all,"LockOn",6)) && gear && read_mem(gear+ACTOR_POS,guard,sizeof guard) &&
                valid_xyz(guard) && (guard[0]-p[0])*fx+(guard[2]-p[2])*fz > .1f) cover = guard;
            if (mock) {
                guard[0] = p[0]-.45f*face[0]; guard[1] = p[1]+1; guard[2] = p[2]-.45f*face[1];
                cover = guard;
            }
            for (unsigned i = 0; i < stalker_count; i++) {
                if (!is_lonk_name(stalkers[i].name)) continue;
                int touch = duel_blade(stalkers[i].actor,p,cover,!strcmp(lonk_arm_kind,"Lsword") ? 1.55f : 1.05f,frame,1,miss.step ? miss.before : NULL,&crossed);
                if (native_guard) touch = 1;
                if (!touch) break;
                duel.tagged = lonk_gait;
                if (touch == 1 && just && (duel.committed || mock) && !duel.opening) {
                    duel.reaction = GAIT_BREAK;
                    duel.duration = duel.recovery = duel.opening = .85f;
                    duel.recoil[0] = a[0]-.85f*face[0];
                    duel.recoil[1] = a[2]-.85f*face[1];
                    duel.committed = 0;
                    duel.clock = 1.5f;
                    cut = 0;
                }
                lonk_say("[survey] duel: %sreturn %s frame=%llu\n", mock ? "test-" : "", touch == 2 ? "touch" :
                         just ? "parried" : "blocked", (unsigned long long)frame);
                break;
            }
        }
        int arrow, hit = duel_incoming(player,frame,all,a,shield,&arrow,entering);
        if (duel_escape(&miss,flip ? 2 : side_step,clean && !hit && !duel.tagged &&
                        (!crossed || !melee_friendly() || (melee_weapon && melee.friendly && melee_gait==lonk_gait)),
                        hp,duel.sequence,frame,p,fx,fz,striking,lonk_gait,crossed,lonk_dt)) {
            duel.committed=duel_bow=cut=locking=0;
            duel.clock=duel.counter=0; bow_cancel();
            duel.duration=duel.recovery=duel.opening=.75f;
            duel.reaction=GAIT_BREAK;
            duel.punished=1;
            duel.recoil[0]=a[0]; duel.recoil[1]=a[2];
            lonk_say("[survey] duel: missed swing frame=%llu\n",(unsigned long long)frame);
        }
        /* Course on Lonk alone. No spawned weapon or projectile. */
        int simulated = 0;
        if (test_impact) {
            unsigned before = test_impact;
            test_impact = tick_down(before);
            /* Repeating the virtual course spends both apples, then
               demonstrates surrender without awarding a real prop. */
            if (!test_impact && !melee_friendly()) {
                duel.health.max = 40;
                duel.health.hp = 40;
                practice_finish = !duel.health.apples;
                rival_damage(&duel.health,practice_finish ? 40 : 36);
                duel.committed = 0;
                cut = 0;
            }
            const unsigned marks[] = {300, 270, 240, 126, 78};
            for (int i = 0; !hit && i < 5; i++) {
                if (before <= marks[i] || test_impact > marks[i]) continue;
                float y = i == 3 ? a[1]+.10f : shield ? shield[1] : a[1]+1.03f;
                float from[] = {a[0]+face[0]*2,y,a[2]+face[1]*2};
                float to[] = {a[0],y,a[2]};
                if (i == 4) duel.counter = .2f;
                arrow = i == 1;
                hit = duel_contact(from,to,a,shield,arrow ? .03f : .09f);
                simulated = 1;
            }
        }
        if (hit && (!duel.recovery || (duel.reaction != GAIT_PARRY && duel.recovery <= duel.duration-.10f))) {
            if (!duel.chain) duel.hits = 0;
            int parry = hit == 1 && lonk_armed && !arrow && duel.counter > 0 && !duel.hits;
            int broken = hit == 1 && !parry && ++duel.hits >= 3;
            if (!simulated && hit==1 && !broken)
                sound_cue(parry ? S_JUST : arrow ? S_ARROW_GUARD : S_GUARD,frame);
            if (!simulated && (hit == 2 || broken)) {
                int damage = arrow ? 2 : broken || !strncmp(all,"CutSF",5) ||
                             !strncmp(all,"Charge",6) || !strncmp(all,"CutJump",7) ? 6 : 4;
                rival_damage(&duel.health,damage);
                lonk_say("[survey] duel: hp=%d/%d frame=%llu\n",duel.health.hp,duel.health.max,(unsigned long long)frame);
            }
            duel.punished=0;
            bow_cancel();
            duel.chain = hit == 1 && !broken && !parry ? 1.35f : 0;
            duel.pressure = duel.chain ? .55f : 0;
            duel.reaction = hit == 2 ? GAIT_HURT : broken ? GAIT_BREAK : parry ? GAIT_PARRY :
                            lonk_armed ? GAIT_BLOCK : GAIT_SHIELD_HIT;
            duel.duration = duel.recovery = broken ? .85f : hit == 2 ? .48f : parry ? .4f : .27f;
            float push = (parry ? 0 : hit == 2 || broken ? .85f : .34f)/fmaxf(off,.1f);
            duel.recoil[0] = a[0]+push*(a[0]-p[0]);
            duel.recoil[1] = a[2]+push*(a[2]-p[2]);
            duel.clock = parry ? 1.74f : 1.35f;
            duel.counter = 0;
            duel.committed = 0;
            cut = 0;
            lonk_say("[survey] duel: %s %s frame=%llu\n", simulated ? (arrow ? "test-arrow" : "test-blade") : arrow ? "arrow" : "blade", gait_names[duel.reaction], (unsigned long long)frame);
        }
    }
    else memset(&miss,0,sizeof miss);
    if (!duel.recovery) duel.punished=0;
    if (!coop && rv.phase==RV_ACTIVE) {
        rv.health=duel.health;
        if (rv.health.max && !rv.health.hp) {
            rival_transition(RV_LOST);
            if (practice_finish) rv.reward = 0;
        }
    }
    if (rival_quiet()) {
        dueling = duel.committed = duel_bow = cut = shot = locking = 0;
        if (rv.phase==RV_LOST || rv.phase==RV_WARN || rv.phase==RV_WON) { target[0]=a[0]; target[2]=a[2]; speed=0; }
    }
#endif

    ctx->speed = speed; ctx->dueling = dueling; ctx->cut = cut; ctx->shot = shot;
    ctx->locking = locking;
}

static void step_steer(struct step_ctx *ctx) {
    uint64_t frame = ctx->frame;
    int coop = ctx->coop, medic = ctx->medic;
    float *p = ctx->p;
    float fx = ctx->fx, fz = ctx->fz;
    int bow_time = ctx->bow_time;
    float moved_p = ctx->moved_p;
    char *all = ctx->all;
    struct travel_input travel = ctx->travel;
    float pvx = ctx->pvx, pvz = ctx->pvz;
    int discontinuity = ctx->discontinuity, escort = ctx->escort, ride_run = ctx->ride_run;
    int passage = ctx->passage, roll = ctx->roll;
    float *a = lonk_anchor;
    float *target = ctx->target;
    float speed = ctx->speed, stop = ctx->stop;
    int face_player = ctx->face_player, buddy_face = ctx->buddy_face, relocated = ctx->relocated;
    const struct coop_profile *profile = ctx->profile;
    float ready = ctx->ready, range_to_foe = ctx->range_to_foe;
    int companion_clip = ctx->companion_clip, grounded_low = ctx->grounded_low;
    int side_step = ctx->side_step, dueling = ctx->dueling, safe = ctx->safe;

    if (lonk_emote_left) {
        /* an emote's time counts once it plays (waiting for his loop to come round ate up to 40 of its frames), or after
           a second of waiting anyway; a jump's always counts (it's only there in case he never lands) */
        int playing = lonk_gait == lonk_emote || lonk_emote == GAIT_JUMP || lonk_emote_late >= 60;
        if (!playing) lonk_emote_late += lonk_ticks;
        /* its clip is done when the game has faded him back to PauseMenuWait (not the take-off: that one ends when he
           lands); before, he held the clip's last pose until the timer ran out (look around: a second of clip, three of
           standing there) */
        static unsigned back_frames, end_frames;
        GUEST_CACHE(back_frames); GUEST_CACHE(end_frames);
        back_frames = lonk_gait == lonk_emote && lonk_emote != GAIT_JUMP && lonk_emote != GAIT_PARTY && !lonk_body_emote ? back_frames + 1 : 0;
        if (back_frames >= 2 && lonk_emote_left > 1) lonk_emote_left = 1;
        /* or when its clip sits at its last frame: since the mod's bone blender is over UseItem too, its other side (a
           standing loop) never ends, so the game never fades him back by itself, and he held the last pose (a startle:
           0.7 s of clip, 5.5 s of standing there; tested: "he does that for too long") */
        float emote_loop = 0;
        if (lonk_body_emote && lonk_body) read_mem(lonk_body + 0x1e0, &emote_loop, sizeof emote_loop);
        end_frames = lonk_gait == lonk_emote && lonk_emote != GAIT_JUMP && lonk_emote != GAIT_PARTY && lonk_body_emote && emote_loop >= 0.999f ? end_frames + 1 : 0;
        if (end_frames >= 2 && lonk_emote_left > 1) lonk_emote_left = 1;
        if (playing && lonk_ticks && !(lonk_emote_left = tick_down(lonk_emote_left))) {
            lonk_jump = 0;   /* a jump that never took off doesn't go off later */
            if (lonk_jump_aimed) {   /* a ledge jump: made it, or one more failed try (two, and he pops over to you) */
                lonk_jump_aimed = 0;
                if (p[1] - a[1] > 0.6f && ++lonk_jump_tries >= 2) {
                    float at[2];
                    lonk_say("[survey] lonk: couldn't jump up, comes to you\n");
                    spot_near(p, fx, fz, at); a[0] = at[0]; a[2] = at[1]; a[1] = p[1]; lonk_jump_tries = 0;
                } else if (p[1] - a[1] <= 0.6f) lonk_jump_tries = 0;
            }
            if (lonk_emote == GAIT_EAT && !companion_clip && lonk_plat_rand_u32(3) == 0) lonk_emote_start(GAIT_YUCK);   /* ew */
        }
        if (lonk_emote != GAIT_JUMP) { target[0] = a[0]; target[2] = a[2]; }   /* he jumps on the go */
        else if (lonk_jump_aimed) { target[0] = lonk_jump_to[0]; target[2] = lonk_jump_to[1]; stop = 0; }   /* up a ledge: straight over */
    }
    /* told to stay where he is (an emote, a party, a mood that gave up) while still moving: he brakes to a stop a little
       way on, the way he was going, instead of in one frame */
    static float brake_to[2];   /* (picked once: picked every frame, it ran ahead of him and he never stopped) */
    static int brake_set;
    GUEST_CACHE(brake_to);
    GUEST_CACHE(brake_set);
    if (hypotf(target[0] - a[0], target[2] - a[2]) < 0.01f && (lonk_v > 0.3f || brake_set) && !lonk_air) {
        if (!brake_set) {
            float brake = lonk_v * lonk_v / (2 * LONK_BRAKE);
            brake_to[0] = a[0] + face[0] * brake; brake_to[1] = a[2] + face[1] * brake; brake_set = 1;
        }
        target[0] = brake_to[0]; target[2] = brake_to[1]; stop = 0;
    } else brake_set = 0;
    /* on a wall only his climb moves him (below). Walking to his spot beside you went on too: from a standing start each
       frame (the climb stops him), 60 m/s/s got him to 1 m/s at once, 1/60 m a frame, as fast as he slid along the wall
       the other way: his climb left played on the spot, swinging 0.3 m back and forth (the recorder, 2026-11-06) */
#if defined(TOTK_GAME_V143)
    if (recover > 0 && grounded_low && moved_p < .025f) {
        target[0] = a[0]; target[2] = a[2]; lonk_v = 0; brake_set = 0;
    }
#endif
    /* Set both feet before turning back toward a follower target below the lip. */
    int planted = !lonk_climb && regrab_delay > 0 && climb_in >= .999f && !lonk_air && !relocated;
    if (lonk_climb || planted) { target[0] = a[0]; target[2] = a[2]; brake_set = 0; }
    float before[2] = {a[0], a[2]}, speed_before = lonk_v;
    int wanted = 0;   /* he's trying to get somewhere this frame */
    /* following you, you're below: he steps off ledges (and falls) instead of stopping at them */
    int follows = !escort && !passage && !coop && (lonk_kind == LONK_FIGHT || lonk_kind == LONK_STALK || lonk_kind == LONK_BUDDY || lonk_kind == LONK_BLOCK || lonk_kind == LONK_BEHIND || lonk_kind == LONK_GIFT);
    lonk_drop_ok = follows && isfinite(a[1]) && p[1] < a[1] - 1.5f && p[1] > a[1] - 25;   /* (12 m: you went 19 m down off a ledge, he paced up there 13 s till "lost") */
    /* you're swimming below him: water's a soft landing, he goes in after you from any height (on a lily pad, you 1.5 m
       below in the water, he ran round its edge and never came down: the user) */
    if (lonk_you_glide && travel.sail && p[1]<=a[1]-25 && !lonk_air) {
        float x=target[0]-a[0],z=target[2]-a[2],d=hypotf(x,z),floor;
        if (d>.1f && !ray_blocked(a,x/d,z/d,1.3f) &&
            sail_floor(a[0]+x/d*.8f,a[2]+z/d*.8f,a[1],&floor) &&
            sail_floor(a[0]+x/d*1.4f,a[2]+z/d*1.4f,a[1],&floor)) lonk_drop_ok=1;
    }
    if (!lonk_swim) swim_burst = 0;
    int you_swim = follows && lonk_kind == LONK_BUDDY ? you_swimming(p) : 0;
    /* you're in the water (swimming, or standing in it on a lily pad your weight sinks) and not above him: water's no
       cliff, he steps in after you (from one lily pad to yours, the gap of water was a ledge: he ran back and forth along
       its edge, the user) */
    {
        float ws;
        int you_wet = you_swim || (follows && lonk_kind == LONK_BUDDY && water_surface(p[0], p[2], p[1] + 1.5f, p[1] - 0.5f, &ws) && ws > p[1] - 0.2f);
        if (follows && !lonk_drop_ok && isfinite(a[1]) && p[1] < a[1] + 1.0f && p[1] > a[1] - 25 && you_wet) lonk_drop_ok = 1;
    }
    /* he swims, you stand on something in the water (a lily pad, sunk under you): he makes for you, not the spot beside you,
       which was open water (he trod water there 2.5 min, 1.7 m off, you 1 m up: the user); over its floor he steps out */
    if (lonk_swim && follows && !lonk_climb && !lonk_you_climb && isfinite(a[1]) && p[1] > a[1] + 0.3f && p[1] < a[1] + 2.5f && !you_swim &&   /* (not while you climb out up a wall: it pulled him under you, off his spot beside you where he joins your climb; he swam there 3-5 s till you were up top, measured) */
        hypotf(p[0] - a[0], p[2] - a[2]) < 12) {
        float tx = p[0] - a[0], tz = p[2] - a[2], tl = hypotf(tx, tz);
        if (tl > 0.9f) { target[0] = p[0] - tx / tl * 0.8f; target[2] = p[2] - tz / tl * 0.8f; }
        static uint64_t said;
        GUEST_CACHE(said);
        if (frame - said > 300) { lonk_say("[survey] lonk: swims to you (you're %.1f m up, out of the water)\n", p[1] - a[1]); said = frame; }
    }
#if defined(TOTK_GAME_V143)
    if (dueling && duel.punished) {
        memcpy(target,a,12);
        brake_set=0;
        speed=lonk_v=0;
    }
    if (coop && coop_plan.hold) {
        brake_set=0;
        if (!coop_plan.spin || wl_dist(target,a)<.01f) {
            memcpy(target,a,12);
            lonk_v=speed=0;
        }
    } else if (dueling && duel.committed && !lonk_air) {
        float travel = rival_travel(duel.move,duel.heavy,duel.clock-ready);
        float stride = fminf(fmaxf(0,travel-duel.travel),fmaxf(0,range_to_foe-profile->limit));
        duel.travel = travel;
        brake_set = 0;
        lonk_v = 0;
        if (stride && way_blocked(a,duel.heading[0],duel.heading[1])) stride = 0;
        target[0] = a[0]+stride*duel.heading[0];
        target[2] = a[2]+stride*duel.heading[1];
        stop = 0;
        speed = lonk_v = stride/fmaxf(.001f,lonk_dt);
    }
#endif
    float dx = target[0] - a[0], dz = target[2] - a[2], dist = hypotf(dx, dz), want_v = 0, room = 0;
#if defined(TOTK_GAME_V143)
    static int was_diving;
    GUEST_CACHE(was_diving);
    int diving = strstr(all, "WaterDiveJump") != NULL;
    int launch_dive = diving && !was_diving && follows && ground_mode == GROUND_TERRAIN &&
        !lonk_air && !lonk_swim && !lonk_climb && !lonk_jump && lonk_falling <= 12 &&
        fabsf(a[1]-p[1]) < 2 && hypotf(a[0]-p[0], a[2]-p[2]) < 5 &&
        dive_path(a, fx, fz, lonk_air_vel);
    was_diving = diving;
    if (launch_dive) {
        plunge_time = 0;
        lonk_dive = lonk_air = 1;
        lonk_emote_left = 0;
        lonk_say("[survey] lonk: dives with you at %.2f m/s\n", hypotf(lonk_air_vel[0], lonk_air_vel[1]));
    }
#endif
    float floor_y=0,flight_y=0;
    int flying=0,touchdown=0;
    if (!lonk_air || lonk_dive || lonk_swim || lonk_climb || relocated) deep_fall=0;
    if (!discontinuity && lonk_you_glide && !diving && !plunge_time && !relocated && isfinite(a[1]) &&
        (sail.side || (vy<0 && (lonk_air || lonk_falling>12))) &&
        sail_floor(a[0],a[2],a[1],&floor_y) && (sail.side || a[1]-floor_y>.6f)) {
        if (!sail.side) {
            sail=(struct flight){.fx=fx,.fz=fz,.vx=mv[0],.vz=mv[1]};
            cap_speed(&sail.vx,&sail.vz,14);
            fik_drop=fik_dy[0]=fik_dy[1]=0;
        }
        deep_fall=flying=lonk_air=1;
        lonk_emote_left=lonk_jump=0;
        arc.gravity=0;
    } else sail=(struct flight){0};
    if (escort || passage || flying) {
        brake_set=detour_left=blocked_run=watch_wanted=stuck_seconds=busy_seconds=0;
        face_player=buddy_face=0;
    }
    if (plunge_time > 0) {
        /* Drag slows the entry. Keep the takeoff direction instead of steering
           back toward a player who hasn't hit the water yet. */
        float drag = expf(-7.0f * plunge_time);
        float v = hypotf(lonk_air_vel[0], lonk_air_vel[1]);
        if (v > 0.01f && !ray_blocked(a, lonk_air_vel[0]/v, lonk_air_vel[1]/v, 0.45f)) {
            a[0] += lonk_air_vel[0]*drag*lonk_dt;
            a[2] += lonk_air_vel[1]*drag*lonk_dt;
        }
        dx = lonk_air_vel[0]; dz = lonk_air_vel[1]; face_player = buddy_face = 0;
        lonk_v = v*drag; dist = 0;
    } else if (flying) {
        if (!lonk_fake_glide) sail_move(&sail,a[0]-p[0],a[2]-p[2],pvx,pvz,lonk_dt);
        else sail.side=1;
        float v=hypotf(sail.vx,sail.vz),x=a[0]+sail.vx*lonk_dt,z=a[2]+sail.vz*lonk_dt,h;
        if (v>.01f && !ray_blocked(a,sail.vx/v,sail.vz/v,v*lonk_dt+.35f) &&
            sail_floor(x,z,a[1],&h) && h<=a[1]+.05f) {
            a[0]=x; a[2]=z; floor_y=h;
        } else sail.vx=sail.vz=v=0;
        dx=lonk_air_vel[0]=sail.vx; dz=lonk_air_vel[1]=sail.vz;
        lonk_v=v;
        vy=sail_sink(&sail,vy,player_climb,p[1]-a[1],lonk_fake_glide,lonk_dt);
        if (vy>0 && roof_footprint(a,1.85f+vy*lonk_dt)) vy=0;
        touchdown=sail_descent(&sail,a[1],floor_y,vy,lonk_dt,&flight_y);
    } else if (escort && !lonk_air) {
        lonk_v=ride_run && !lonk_swim && !lonk_climb && !lonk_falling ?
               ride_move(&ride,a,player_speed,lonk_v,lonk_dt) : 0;
        if (!lonk_v) face_player=1;
    } else if (passage) {
        lonk_v=passage_move(a,dx,dz,low_remaining,lonk_v,lonk_dt);
    } else if (lonk_air) {   /* on his take-off's way, unless that's into a wall (a wall only: the ledge check stopped him dead
                         mid-air over any drop, and he came straight down) */
#if defined(TOTK_GAME_V143)
        /* Circling a close target curves a side hop with your facing. */
        if (!dueling && side_step && (dodge == GAIT_HOP_L || dodge == GAIT_HOP_R)) {
            float side_v = dodge == GAIT_HOP_R ? 5.55f : -5.55f;
            lonk_air_vel[0] = -fz*side_v; lonk_air_vel[1] = fx*side_v;
        }
#endif
        float v = hypotf(lonk_air_vel[0], lonk_air_vel[1]);
#if defined(TOTK_GAME_V143)
        if (!lonk_dive && v > 0.01f && isfinite(a[1]) && ray_blocked(a, lonk_air_vel[0] / v, lonk_air_vel[1] / v, 1.0f)) v = 0;
#endif
        if (v > 0) {
            float dt = bow_time ? fminf(lonk_dt, moved_p / v) : lonk_dt;
            a[0] += lonk_air_vel[0] * dt; a[2] += lonk_air_vel[1] * dt;
            v *= dt / lonk_dt;
        }
        lonk_v = v;   /* (he lands with it) */
        dist = 0;
    } else if (dist > 0.01f || (dueling && duel.committed && dist > .0001f)) {
        /* he only has a run, and slower than Link's own run it plays as slow motion (at 4 m/s it played at 0.8), so he
           moves at a run or not at all, except beside you, where he keeps your pace; but he gets up to speed and brakes
           the way Link does, braking in time to stop at the stop distance (v*v = 2 * brake * the room left) */
        if (lonk_kind != LONK_BUDDY && lonk_kind != LONK_MAD && lonk_kind != LONK_WANDER && !dueling) speed = fmaxf(speed, LONK_RUN);   /* (stepping back from you, or strolling, he walks) */
        /* following you with a speed dish on, your run is faster than his (6.1 vs 5.7): he keeps up. Never slower than
           his own run, so without a dish nothing changes; the smaller of your two speeds, so the tail of a sprint doesn't count */
        if ((lonk_kind == LONK_STALK || lonk_kind == LONK_BEHIND) && !player_sprinting && speed < LONK_SPRINT)
            speed = fmaxf(speed, fminf(fminf(player_pace, player_speed), LONK_RUN * 1.3f));
        if (lonk_swim) speed = fminf(speed, swim_limit(you_swim ? player_speed : 0, lonk_dt));   /* (your swim dash: he keeps up, at a fast swim) */
#if defined(TOTK_GAME_V143)
        if (lonk_sneak) {
            if (roll) speed = step_age < 0.16f ? 10.f : fmaxf(1.5f, 9.f - 16.f*(step_age-0.16f));
            else speed = fminf(speed, 3.8f);
        }
#endif
        /* Give the dismount a planted step before he accelerates back to the lane. */
        if (surf.recover>0) speed=fminf(speed,1.5f+fmaxf(0,.13f-surf.recover)*25);
        room = fmaxf(dist - stop, 0.0f);
        want_v = fminf(speed, sqrtf(2 * LONK_BRAKE * room));
        lonk_v = want_v > lonk_v ? fminf(want_v, lonk_v + LONK_ACCEL * lonk_dt) : fmaxf(want_v, lonk_v - LONK_BRAKE * lonk_dt);
        /* (swimming, his speed surges with each stroke, as yours does: smooth, he glided along, seen) */
        float stroke = 0;
        if (lonk_swim && lonk_swim_gait == GAIT_SWIM && lonk_body) read_mem(lonk_body + 0x1e0, &stroke, sizeof stroke);
        float surge = lonk_swim && lonk_swim_gait == GAIT_SWIM && isfinite(stroke) ? 1 + lonk_swim_push * sinf(6.2832f * stroke) : 1;
        if (lonk_swim) surge = 1 + (surge - 1) * fmaxf(0, (6 - lonk_v)/(6 - LONK_SWIM));
        float velocity = lonk_swim ? fminf(6, lonk_v * surge) : lonk_v;
        float step = fminf(velocity * lonk_dt, room), ux = dx / dist, uz = dz / dist;
#if defined(TOTK_GAME_V143)
        /* around rocks, walls and trees: if the way ahead is blocked, try 30, 45, 90 then 120 degrees off to one side (the side
           that worked last time first, so he doesn't dither), then the other; boxed in, he stands still */
        static int steer = 1;
        static float detour[2];
        GUEST_CACHE_VAL(int, steer, 1);
        GUEST_CACHE(detour);
        wanted = step > 0.001f;
        int straight_blocked = wanted && isfinite(a[1]) && way_blocked(a, ux, uz);
        if (straight_blocked && detour_left && !way_blocked(a, detour[0], detour[1])) {
            ux = detour[0]; uz = detour[1]; detour_left = tick_down(detour_left);
        } else if (straight_blocked && ++blocked_run >= 2) {   /* (2 frames running: a one-frame "blocked" jerked him aside and back) */
            static const float turns[] = {0.524f, 0.785f, 1.571f, 2.094f};
            int found = 0;
            for (int side = 0; side < 2 && !found; side++, steer = -steer)
                for (int t = 0; t < 4 && !found; t++) {
                    float r = turns[t] * steer, cx = ux * cosf(r) - uz * sinf(r), cz = ux * sinf(r) + uz * cosf(r);
                    if (!way_blocked(a, cx, cz)) { ux = cx; uz = cz; found = 1; }
                }
            if (found) { steer = -steer; detour[0] = ux; detour[1] = uz; detour_left = 20; lonk_stat_detour++; }   /* undo the flip the loop did after the side that worked */
            else { step = 0; detour_left = 0; lonk_stat_boxed++; lonk_v = 0; }
        } else { detour_left = 0; if (!straight_blocked) blocked_run = 0; }
#endif
#if defined(TOTK_GAME_V143)
        float next[]={a[0]+ux*step,a[1],a[2]+uz*step};
        if (coop && step && !coop_segment(a,next,p)) step=lonk_v=0;
#endif
        a[0] += ux * step; a[2] += uz * step;
    } else lonk_v = 0;
    /* braking to a stop (or stopped), but only for a spot that stays put: right behind you on the run he's always within
       his braking distance, and counted as stopping he slid along after you in his idle pose (tested) */
    static float last_target[2];
    GUEST_CACHE(last_target);
    float target_v = hypotf(target[0] - last_target[0], target[2] - last_target[1]) / fmaxf(lonk_dt, 0.001f);
    last_target[0] = target[0]; last_target[1] = target[2];
    int stopping = !lonk_air && target_v < 1.0f && room < lonk_v * lonk_v / (2 * LONK_BRAKE) + 0.02f;
    int braking = stopping || (!lonk_air && target_v < 1.0f && lonk_v < speed_before &&
                               room <= speed_before*speed_before / (2*LONK_BRAKE) + 0.02f);
    /* steering stats, every 10 s: frames he wanted to move, frames he got anywhere, detours, boxed in, stuck, lost */
    int got_on = hypotf(a[0] - before[0], a[2] - before[1]) > 0.02f;
#ifndef LONK_TARGET_GUEST
    static unsigned st_want, st_moved, st_frames;
    if (wanted) { st_want++; if (got_on) st_moved++; }
#endif
    lonk_blocked = wanted && !got_on ? lonk_blocked + lonk_ticks : 0;   /* frames in a row he's tried and not moved */
    /* you're up on a ledge (more than a step, 0.6 to 7 m above, within 20 m) and he's been stuck at its foot or sliding
       along it: he jumps, just high enough, and carries on towards you in the air (my trick: jumping made him copy
       the jump and that got him over) */
    float rise = p[1] - a[1], gap = hypotf(target[0] - a[0], target[2] - a[2]);
    static float closest;   /* not getting any closer (sliding along the ledge's foot counts as stuck too) */
    GUEST_CACHE(closest);
    unsigned no_gain = lonk_no_gain;
    if (gap < closest - 0.3f || gap > closest + 3 || gap < stop + 0.5f) { closest = gap; no_gain = 0; } else no_gain += lonk_ticks;
    lonk_no_gain = follows && !sail.side ? no_gain : 0;
    jump_rest = tick_down(jump_rest);
#if defined(TOTK_GAME_V143)
    {   /* how far off the wall Link climbs (at his chest and knees, as his are measured), once a second: his to match */
        static unsigned gap_look;
        GUEST_CACHE(gap_look);
        if (lonk_you_climb && !lonk_fake_climb && !(gap_look = tick_down(gap_look))) {
            gap_look = 60;
            float gaps[2];
            for (int k = 0; k < 2; k++) {
                float up = k ? 0.4f : 1.4f, gf[3] = {p[0], p[1] + up, p[2]}, gt[3] = {p[0] + fx * 2, p[1] + up, p[2] + fz * 2}, gh[3];
                gaps[k] = ray_cast(gf, gt, gh, NULL) ? hypotf(gh[0] - p[0], gh[2] - p[2]) : -1;
            }
            float sx = -climb_n[1], sz = climb_n[0];
            lonk_say("[survey] lonk: you climb %.2f m off the wall at your chest, %.2f at your knees (him: %s, %.2f m to your side, %.2f below, %.2f apart)\n",
                    gaps[0], gaps[1], lonk_climb ? "on it" : "not on it", (a[0] - p[0]) * sx + (a[2] - p[2]) * sz, p[1] - a[1], hypotf(a[0] - p[0], a[2] - p[2]));
        }
    }
    regrab_delay = fmaxf(0, regrab_delay - lonk_dt);
    if (lonk_climb_test == 1 && isfinite(a[1])) {   /* (the test: onto the nearest wall; again each time it's asked for) */
        float best = 1e9f, bn[3] = {0}, bh[3] = {0};
        /* (from you, all round: off screen his pose isn't kept up (seen), so turn the camera onto him for the body log) */
        float yaw = atan2f(fz, fx), base = 0;
        for (int k = 0; k < 96; k++) {
            float r = yaw + k * (6.2831853f / 96), x = cosf(r), z = sinf(r);
            float from[3] = {p[0],p[1]+2.5f,p[2]}, to[3] = {p[0]+x*22,from[1],p[2]+z*22};
            float hit[3], n[3], h, up;
            if (!ray_cast(from,to,hit,n) || !isfinite(n[1]) || fabsf(n[1]) >= .7f) continue;
            float d = hypotf(hit[0]-p[0],hit[2]-p[2]), l = hypotf(n[0],n[2]);
            if (d >= best || !(l > .1f) || !(x*n[0]+z*n[2] < -.5f*l)) continue;
            float bx = hit[0]+lonk_climb_gap*n[0]/l, bz = hit[2]+lonk_climb_gap*n[2]/l;
            if (!ray_floor(bx,bz,from[1]+.25f,p[1]-2,&h,&up) || !(up > .6f)) continue;
            int tall = 1;
            for (int y=1; y<=4 && tall; ++y) {
                float start[3] = {bx,h+y,bz}, end[3] = {bx-1.6f*n[0]/l,h+y,bz-1.6f*n[2]/l};
                float point[3], normal[3];
                tall = ray_cast(start,end,point,normal) && fabsf(normal[1]) < .8f &&
                       normal[0]*n[0]+normal[2]*n[2] > .4f;
            }
            if (tall) {
                best = d; base = h;
                memcpy(bn,n,sizeof bn);
                memcpy(bh,hit,sizeof bh);
            }
        }
        if (best < 1e8f) {
            wall_begin(bn, base);
            lonk_climb_test = 2;
            a[0] = bh[0] + climb_n[0] * lonk_climb_gap;
            a[1] = base;
            a[2] = bh[2] + climb_n[1] * lonk_climb_gap;
            memcpy(climb_test_at, a, sizeof climb_test_at);
            lonk_teleports++;   /* (the recorder: ours, not a snap) */
            lonk_say("[survey] lonk: test climb on a wall %.1f m from you (out %.2f,%.2f)\n", best, climb_n[0], climb_n[1]);
        } else { lonk_climb_test = 0; lonk_say("[survey] lonk: test climb: no supported wall 4 m high within 22 m of you\n"); }
    }
    /* you're climbing, 1 m above him or more: he climbs after you, up the wall you're on (the one in front of your chest)
       or the one between you. Only a wall: there at 1 m and 1.8 m up (a step at the foot of one started a climb, then a
       hop up the step and a snap back, seen), and within 1.6 m: he slides onto it (it was a snap). Waiting for him to be
       stuck at the foot of it first made him slow to join you (seen) */
    /* (looking up at you as you climb doesn't keep him off the wall: he stood there looking while you went up, seen) */
    if (!regrab_delay && follows && !lonk_climb && !lonk_air && !lonk_swim && lonk_you_climb && rise > 1.0f &&
        hypotf(p[0] - a[0], p[2] - a[2]) < 12 && (!lonk_emote_left || lonk_emote == GAIT_LOOKUP) && isfinite(a[1])) {
        float ways[2][2], yf[3] = {p[0], p[1] + 1.0f, p[2]}, yt[3] = {p[0] + fx * 1.5f, p[1] + 1.0f, p[2] + fz * 1.5f}, yh[3], yn[3];
        int nw = 0, ways_yours = 0;
        if (ray_cast(yf, yt, yh, yn) && hypotf(yn[0], yn[2]) > 0.1f) {
            float l = hypotf(yn[0], yn[2]);
            ways[nw][0] = -yn[0] / l; ways[nw][1] = -yn[2] / l; nw++; ways_yours = 1;
        }
        float gx = p[0] - a[0], gz = p[2] - a[2], gl = hypotf(gx, gz);
        if (gl > 0.3f) { ways[nw][0] = gx / gl; ways[nw][1] = gz / gl; nw++; }
        for (int k = 0; k < nw; k++) {
            float f1[3] = {a[0], a[1] + 1.0f, a[2]}, t1[3] = {a[0] + ways[k][0] * 1.6f, a[1] + 1.0f, a[2] + ways[k][1] * 1.6f};
            float f2[3] = {a[0], a[1] + 1.8f, a[2]}, t2[3] = {a[0] + ways[k][0] * 2.2f, a[1] + 1.8f, a[2] + ways[k][1] * 2.2f};
            float hit[3], n[3], hit2[3], n2[3];
            if (!ray_cast(f1, t1, hit, n) || fabsf(n[1]) > 0.7f || hypotf(n[0], n[2]) < 0.1f || !ray_cast(f2, t2, hit2, n2) || fabsf(n2[1]) > 0.85f || n[0]*n2[0]+n[2]*n2[2] <= 0) continue;
            wall_begin(n, a[1]);
            if (lonk_emote_left > 1) lonk_emote_left = 1;   /* (the look up ends) */
            lonk_say("[survey] lonk: climbs after you (%.1f m up, the wall %.1f m off, %s)\n", rise, hypotf(hit[0] - a[0], hit[2] - a[2]), ways_yours && !k ? "yours" : "between you");
            break;
        }
    }
#endif
    /* (why he isn't climbing up to you, once a second while you're over 1.2 m above him: for the recorder) */
    if (follows && !lonk_climb && !lonk_you_climb && rise > 1.2f && rise < 25) {
        static unsigned why_left;
        GUEST_CACHE(why_left);
        if (!(why_left = tick_down(why_left))) {
            why_left = 60;
            int edge = lonk_at_edge(a, p), walk = lonk_walk_up(a, p);
            if (!((lonk_blocked > 8 || no_gain > 10) && hypotf(p[0] - a[0], p[2] - a[2]) < 20 && !lonk_emote_left && lonk_jump == 0 && !jump_rest && edge && !walk))
                lonk_say("[survey] lonk: below you %.1f m, not climbing up: blocked %d no_gain %d far %.1f emote %d jump %d rest %d at_edge %d walk_up %d\n", rise,
                         (int)lonk_blocked, (int)no_gain, hypotf(p[0] - a[0], p[2] - a[2]), (int)lonk_emote_left, lonk_jump != 0, (int)jump_rest, edge, walk);
        }
    }
    /* (not while you're on a wall: he climbs after you, above; a 1 to 2 m hop at it as you started up looked like a jump) */
    if (!regrab_delay && follows && !lonk_sneak && !lonk_air && !lonk_climb && !lonk_you_climb && (lonk_blocked > 8 || no_gain > 10) && rise > 1.2f && rise < 25 && hypotf(p[0] - a[0], p[2] - a[2]) < 20 &&
        !lonk_emote_left && lonk_jump == 0 && !jump_rest && lonk_at_edge(a, p) && !lonk_walk_up(a, p)) {
        /* higher than a hop: he climbs it, the way you'd get up there (he jumped up to 7 m, 6 m in a sixth of a second
           once, seen; your Link's jump is 0.6 m). The wall between you, there at 1 m up (and at 1.8 m, past 2 m of it);
           with you up top and off the wall his climb goes on up after you and over the top. No wall there: no jump either
           (if he gets nowhere, he's lost in 3 to 4 s and back next to you) */
        float gx = p[0] - a[0], gz = p[2] - a[2], gl = hypotf(gx, gz), hit[3], n[3], hit2[3], n2[3];
        jump_rest = 90;
        if (gl > 0.3f) {
            gx /= gl; gz /= gl;
            float f1[3] = {a[0], a[1] + 1.0f, a[2]}, t1[3] = {a[0] + gx * 1.6f, a[1] + 1.0f, a[2] + gz * 1.6f};
            float f2[3] = {a[0], a[1] + 1.8f, a[2]}, t2[3] = {a[0] + gx * 2.2f, a[1] + 1.8f, a[2] + gz * 2.2f};
            if (ray_cast(f1, t1, hit, n) && fabsf(n[1]) < 0.7f && hypotf(n[0], n[2]) > 0.1f && (rise < 2 || (ray_cast(f2, t2, hit2, n2) && fabsf(n2[1]) < 0.85f && n[0]*n2[0]+n[2]*n2[2] > 0))) {
                wall_begin(n, a[1]);
                lonk_no_gain = 0;
                lonk_say("[survey] lonk: climbs up to you (%.1f m up, the wall %.1f m off)\n", rise, hypotf(hit[0] - a[0], hit[2] - a[2]));
            } else lonk_say("[survey] lonk: can't get up to you (%.1f m up, no wall to climb toward you)\n", rise);
        }
    }
    if (!regrab_delay && follows && !lonk_sneak && !lonk_air && !lonk_climb && !lonk_you_climb && (lonk_blocked > 8 || no_gain > 10) && rise > 0.6f && rise <= 1.2f && hypotf(p[0] - a[0], p[2] - a[2]) < 20 &&
        !lonk_emote_left && lonk_jump == 0 && !jump_rest && lonk_at_edge(a, p) && !lonk_walk_up(a, p)) {
        lonk_no_gain = 0; jump_rest = 90; lonk_jump_aimed = 1;
        lonk_jump = sqrtf(2 * LONK_GRAVITY * (rise + 0.6f));
        lonk_emote_start(GAIT_JUMP);
        lonk_say("[survey] lonk: jumps up to you (%.1f m)\n", rise);
    }
#ifndef LONK_TARGET_GUEST
    if (++st_frames >= 600) {
        double n_ = tick_n ? tick_n * 1e6 : 1;
        lonk_plat_log("[survey] lonk stats: wanted %u moved %u (%.0f%%) detours %u boxed %u stuck %u lost %u, %.3f ms a frame (max %.2f; step %.2f check %.2f draw %.2f dress %.2f combat %.2f body %.2f rec %.2f)\n",
                st_want, st_moved, st_want ? 100.0f * st_moved / st_want : 100.0f, lonk_stat_detour, lonk_stat_boxed, lonk_stat_stuck, lonk_stat_lost,
                tick_n ? tick_ns_sum / 1e6 / tick_n : 0.0, tick_ns_max / 1e6,
                part_ns[0] / n_, part_ns[1] / n_, part_ns[2] / n_, part_ns[3] / n_, part_ns[4] / n_, part_ns[5] / n_, part_ns[6] / n_);
        tick_ns_sum = tick_ns_max = 0; tick_n = 0; memset(part_ns, 0, sizeof part_ns);
        st_want = st_moved = st_frames = lonk_stat_detour = lonk_stat_boxed = lonk_stat_stuck = lonk_stat_lost = 0;
    }
#endif
    /* a second of trying to get somewhere without getting 0.4 m further: a wander picks somewhere else, a flee turns,
       anything else counts as stuck (three such seconds and he pops back next to you, below) */
    static float watch_from[2];
    GUEST_CACHE(watch_from);
    if (wanted) watch_wanted += lonk_ticks;
    if ((watch_frames += lonk_ticks) >= 60) {
        int stuck = watch_wanted > 40 && hypotf(a[0] - watch_from[0], a[2] - watch_from[1]) < 0.4f && !lonk_climb;
        /* or pacing: 3 s of running somewhere still far off and ending up within 1.5 m of where he was (he ran up and down
           a ledge's edge at full speed for 15 s, getting 0.4 m further every second, tested) */
        static float was_at[3][2];
        GUEST_CACHE(was_at);
        int busy = watch_wanted > 40 && hypotf(target[0] - a[0], target[2] - a[2]) > stop + 2;
        busy_seconds = busy ? busy_seconds + 1 : 0;
        if (!stuck && !lonk_climb && busy_seconds >= 3 && hypotf(a[0] - was_at[1][0], a[2] - was_at[1][1]) < 1.5f) {
            stuck = 1; busy_seconds = 0;
            lonk_say("[survey] lonk: pacing up and down, counts as stuck\n");
        }
        memmove(was_at[1], was_at[0], sizeof was_at[0] * 2); was_at[0][0] = watch_from[0]; was_at[0][1] = watch_from[1];
        if (stuck && !medic && (lonk_kind == LONK_PHOTO || lonk_kind == LONK_RACE)) {
            lonk_enter(LONK_STALK, 300);
            stuck = 0;
        }
        if (stuck && !medic && lonk_kind == LONK_WANDER && !to_goto) {
            lonk_pick_wander(a, p);
            lonk_say("[survey] lonk: stuck, wandering somewhere else\n");
        } else if (stuck && lonk_kind == LONK_FLEE) {
            lonk_pick_flee(a, p, 1);
            lonk_say("[survey] lonk: stuck, fleeing another way\n");
        }
        if (stuck) lonk_stat_stuck++;
        if (stuck && lonk_kind == LONK_BUDDY) {   /* that side of you is a wall: the other side, then */
            lonk_buddy_side = -lonk_buddy_side; lonk_buddy_round = 150;
            stuck = 0;
        }
        if (stuck && lonk_kind == LONK_BLOCK) {   /* can't get in front of you (a wall there): he tags along for 5 s, then tries
                                                     again (for the rest of the mood, it was the rest of the hour; tested) */
            lonk_say("[survey] lonk: can't get in front of you, follows instead\n");
            lonk_enter(LONK_STALK, 300);
            stuck = 0;
        }
        stuck_seconds = stuck && lonk_kind != LONK_WANDER && lonk_kind != LONK_FLEE ? stuck_seconds + 1 : 0;
        watch_frames = watch_wanted = 0; watch_from[0] = a[0]; watch_from[1] = a[2];
    }
    /* Never through the player: overlapping Link reads as a low ceiling and forces a crouch, so keep 1.1 m and slide round */
    float ox = a[0] - p[0], oz = a[2] - p[2], od = hypotf(ox, oz);
    pushed_left = tick_down(pushed_left);
    /* beside you he keeps 1.4 m: running round you in circles he cut in to 1.1 and it looked too close (tested) */
    float keep = lonk_kind == LONK_BUDDY ? 1.4f : 1.1f;
    if (!passage && !escort && od < keep && !lonk_jump_aimed && !lonk_air && !lonk_climb) {   /* (not while jumping up a ledge: it pushed him back off; not on a wall: off it) */
        if (od < 0.01f) { ox = -fx; oz = -fz; od = 1; }
        int pushable = 1;
#if defined(TOTK_GAME_V143)
        if (ground_mode == GROUND_TERRAIN && isfinite(a[1])) pushable = !way_blocked(a, ox / od, oz / od);   /* not into a wall or off a ledge */
#endif
        if (pushable) {
            float shove = keep - od;
            /* out to 1.4 m at most 8 m/s (faster than you sprint into him): landing from a jump 0.6 m from you, the whole
               shove in one frame popped his body 0.73 m sideways (S1 01:30:39, a body-snap alarm) */
            float to = od + fminf(shove, lonk_push_speed * lonk_dt);
            a[0] = p[0] + ox / od * to; a[2] = p[2] + oz / od * to; pushed_left = 10;
            /* shoved in the middle of an emote, he lets it go and steps out of your way, instead of sliding along in its
               pose (tested: you could push him around frozen in his startle) */
            if (shove > 0.02f && lonk_emote_left > 1 && lonk_emote != GAIT_JUMP) lonk_emote_left = 1;
        }
    }
#if defined(TOTK_GAME_V143)
    /* Keep the first buddy step back from the fire, including side corrections. */
    if (wl.prop.key && safe && lonk_kind==LONK_BUDDY && !lonk_air && !lonk_jump && !pushed_left &&
        fabsf(a[1]-wl.prop.at[1])<.8f && !wl_clear((float[3]){before[0],a[1],before[1]},a,wl.prop.at)) {
        a[0]=before[0]; a[2]=before[1]; lonk_v=0;
    }
#endif
    /* Beside a stopping player the 30 cm lead shrinks back through his
       position. That's a correction to his spot, not a command to turn back.
       Smoothed speed takes several more frames to catch up with still feet. */
    int settling = buddy_face && !lonk_air && !lonk_climb && !lonk_swim && !pushed_left &&
                   (room <= 0.02f || (lonk_v < speed_before && moved_p < 2.0f*lonk_dt));
    if (settling && lonk_v < speed_before) braking = 1;
    /* his speed (m/s, smoothed; a teleport counts as standing still) picks the gait, and moving he faces where he goes */
    float mx = a[0] - before[0], mz = a[2] - before[1], moved = hypotf(mx, mz);
    lonk_speed += ((moved > 2 ? 0 : moved / lonk_dt) - lonk_speed) * ease(0.2f);
    /* (the way he goes, eased: a single frame's move pointed sideways or back whenever a shove out of your way or a
       sidestep came in, and he turned 30-40 degrees toward it for a frame and back: the shake meter's facing flicks) */
    if (moved < 2) { mv[0] += (mx / lonk_dt - mv[0]) * ease(0.25f); mv[1] += (mz / lonk_dt - mv[1]) * ease(0.25f); }
    if (lonk_speed > 0.8f && moved > 0.001f && hypotf(mv[0], mv[1]) > 0.3f) { face_player = 0; dx = mv[0]; dz = mv[1]; }

    ctx->face_player = face_player; ctx->buddy_face = buddy_face; ctx->planted = planted;
    ctx->speed_before = speed_before; ctx->dx = dx; ctx->dz = dz; ctx->want_v = want_v;
    ctx->room = room; ctx->launch_dive = launch_dive; ctx->floor_y = floor_y;
    ctx->flight_y = flight_y; ctx->flying = flying; ctx->touchdown = touchdown;
    ctx->stopping = stopping; ctx->braking = braking; ctx->settling = settling; ctx->mx = mx;
    ctx->mz = mz; ctx->moved = moved;
}

static void step_sample_water(const struct step_ctx *ctx) {
    float *a = lonk_anchor;
    const float *p = ctx->p;
    int relocated = ctx->relocated;
    uint64_t frame = ctx->frame;
    if (ground_mode == GROUND_TERRAIN) {
        float feet = relocated || !isfinite(a[1]) ? p[1] : a[1];
        if (relocated) { clear_water_offset(); water_look = shore_samples = lonk_swim = 0; }
        if (lonk_climb) {
            lonk_swim = water_look = shore_samples = 0;
            plunge_time = 0;
            clear_water_offset();
        }
        else if (lonk_dive || plunge_time > 0 || shore_samples || out_wait || !(water_look = tick_down(water_look))) {
            float wh = water_at, fh = 0;
            water_look = 4;
            int wet = water_surface(a[0], a[2], feet + (plunge_time > 0 ? 4.0f : 2.5f), feet - 4, &wh), bottom = wet && ray_floor(a[0], a[2], wh + 0.5f, wh - 60, &fh, NULL);
            /* (and the surface at his feet to get in: it's looked for down to 4 m under them, and on a bridge over a river
               he'd have counted as swimming and dropped to it) */
            int deep = shore_state(lonk_swim, wet && (lonk_swim || wh > feet - .3f),
                                   bottom ? wh - fh : 61.f, lonk_dive && vy < 0);
            if (wet && bottom && fabsf(wh-fh-1.6f) < .5f) water_look = 0;
            if (deep != lonk_swim) lonk_say("[survey] lonk: %s (surface %.2f, floor %s%.2f, feet %.2f)\n", deep ? "in the water, swims" : "out of the water",
                                           wet ? wh : 0.0f, bottom ? "" : "none ", bottom ? fh : 0.0f, feet);
            if (lonk_swim && !deep) {
                sink_wait = 0;
                if (lonk_swim_sink < 0) out_wait = (unsigned)lonk_out_frames;
                if (!out_wait) { a[1] += lonk_swim_sink; clear_water_offset(); }
            }
            if (deep && !lonk_swim) {
                if (out_wait) { a[1] += lonk_swim_sink; feet = a[1]; }
                clear_water_offset();
            }
            /* into the water from a jump: the jump's over (it ends on landing, and water isn't one: he swam along in his
               take-off pose 1.4 s, off a lily pad, the user) */
            if (deep && !lonk_swim && lonk_emote_left > 1 && lonk_emote == GAIT_JUMP) lonk_emote_left = 1;
            if (deep && lonk_dive && !lonk_swim && vy < 0) {
                /* A previous swim may have left the 1.5 m stroke offset set.
                   Both the held dive and tread use the unshifted anchor. */
                clear_water_offset();
                plunge_start = feet - wh;
                plunge_depth = 3.1f;
                plunge_time = 0.00001f;
            }
            if (plunge_time > 0) {
                if (!deep) { plunge_time = 0; lonk_air = lonk_dive = 0; }
                else if (bottom) plunge_depth = fminf(plunge_depth, fmaxf(1.4f, wh - fh - 0.35f));
            }
            if (deep && !lonk_swim && !relocated && !lonk_climb) sound_cue(S_SWIM,frame);
            lonk_swim = deep;
            if (deep && wet) water_at = wh;
        }
    }
}

static void step_gait_and_facing(struct step_ctx *ctx) {
    uint64_t frame = ctx->frame;
    int coop = ctx->coop;
    float *p = ctx->p;
    float fx = ctx->fx, fz = ctx->fz;
    int bow_time = ctx->bow_time;
    char *all = ctx->all;
    struct travel_input travel = ctx->travel;
    int discontinuity = ctx->discontinuity;
    float *lens = ctx->lens;
    int lens_ok = ctx->lens_ok, roll = ctx->roll, combat_mood = ctx->combat_mood;
    int reset_team = ctx->reset_team;
    float *a = lonk_anchor;
    int face_player = ctx->face_player, buddy_face = ctx->buddy_face, relocated = ctx->relocated;
    const float *foe = ctx->foe;
    float range_to_foe = ctx->range_to_foe;
    int grounded_low = ctx->grounded_low, dueling = ctx->dueling;
    const char *attack = ctx->attack;
    int cut = ctx->cut, heavy = ctx->heavy, airborne_cut = ctx->airborne_cut, bow = ctx->bow;
    int air_bow = ctx->air_bow, shot = ctx->shot, locking = ctx->locking;
    int watch_throw = ctx->watch_throw, planted = ctx->planted;
    float dx = ctx->dx, dz = ctx->dz, want_v = ctx->want_v, room = ctx->room;
    float floor_y = ctx->floor_y, flight_y = ctx->flight_y;
    int flying = ctx->flying, touchdown = ctx->touchdown, stopping = ctx->stopping;
    int settling = ctx->settling;
    float mx = ctx->mx, mz = ctx->mz, moved = ctx->moved;

#if defined(TOTK_GAME_V143)
    /* coming down: his fall (a jump past its top, or more than a fifth of a second off a ledge; a step down he just walks off) */
    /* the gait from the speed he means to go (lonk_v, not smoothed: that lagged 20 frames behind every stop), beside you
       your run or sprint (not his catching up), shoved along by you how fast he really goes */
    float gait_v = lonk_kind == LONK_BUDDY && lonk_v > 0.8f && player_pace > 1 ? (player_sprinting ? LONK_SPRINT : LONK_RUN) :
                   stopping ? lonk_v : fmaxf(lonk_v, want_v);   /* (getting up to a sprint: the sprint, not 12 frames of a run at rate 2.4) */
    if (pushed_left) gait_v = fmaxf(gait_v, lonk_speed);
    /* Don't briefly re-enter walk as his target recedes inside the stop radius. */
    int at_rest = stopping || (settling && (lonk_v < 2.5f || room <= 0.02f));
    int move_gait = lonk_move_gait(gait_v, at_rest && !pushed_left, lonk_kind == LONK_BUDDY && lonk_v > 0.8f && player_pace > 1 && !pushed_left);
    if (lonk_sneak && !lonk_jump) {
        /* A one-frame correction to his spot shouldn't restart the stride. */
        static int low_move, candidate;
        static float held;
        GUEST_CACHE(low_move); GUEST_CACHE(candidate);
        GUEST_CACHE(held);
        float pace = moved / lonk_dt;
        int want = pace < .18f ? GAIT_LOW :
                   pace > 2.15f || (low_move == GAIT_SCURRY && pace > 1.75f) ? GAIT_SCURRY : GAIT_CREEP;
        if (lonk_gait < GAIT_LOW || lonk_gait >= GAIT_STEP) low_move = want;
        held = want == low_move ? 0 : (candidate == want ? held : 0) + lonk_dt;
        candidate = want;
        if (held >= .065f) low_move = want;
        move_gait = roll ? GAIT_STEP : low_move;
    }
    float aim_x = fx, aim_z = fz;
    static float seen[3], visible, probe;
    GUEST_CACHE(seen); GUEST_CACHE(visible); GUEST_CACHE(probe);
    if (reset_team || dueling || team.quiet) visible=probe=0;
    if (!dueling && (locking || dodge)) {
        /* Only converge on a recently sighted enemy on your sightline.
           Otherwise stay parallel, including when you hold ZL in the open. */

        visible -= lonk_dt; probe -= lonk_dt;
        if (probe <= 0 || (!dodge && lonk_gait < GAIT_LOCK)) {
            probe = .08f;
            float start[3] = {p[0]+fx*.45f,p[1]+.9f,p[2]+fz*.45f};
            float end[3] = {p[0]+fx*22,p[1]+.9f,p[2]+fz*22}, hit[3], pos[3];
            uint64_t keep = ray_layers;
            ray_layers = 0xfffcffff00000003ull;
            uintptr_t who = ray_cast(start,end,hit,NULL) ? ray_hit_actor() : 0;
            ray_layers = keep;
            char name[64];
            if (who && who!=duel_proxy() && actor_name_at(who,name) && coop_class(name) && melee_life(who)>0 &&
                read_mem(who+ACTOR_POS,pos,sizeof pos) && valid_xyz(pos)) {
                memcpy(seen,pos,sizeof seen);
                visible = .30f;
            }
        }
        const float *enemy = visible > 0 ? seen : lonk_enemy;
        float ex = enemy[0]-p[0], ez = enemy[2]-p[2];
        if ((visible > 0 || (team.selected && lonk_enemy_left > 150)) && ex*fx+ez*fz > .4f && fabsf(ez*fx-ex*fz) < .8f) {
            float tx = enemy[0]-a[0], tz = enemy[2]-a[2], len = hypotf(tx,tz);
            if (len > .4f) { aim_x = tx/len; aim_z = tz/len; }
        }
    }
    if (dueling && range_to_foe > .01f) {
        aim_x = (foe[0]-a[0])/range_to_foe;
        aim_z = (foe[2]-a[2])/range_to_foe;
    }
    if (coop && duel.brace && duel.warned) { aim_x=duel.guard_dir[0]; aim_z=duel.guard_dir[1]; }
    if (dueling && (duel.committed || duel.punished)) { aim_x = duel.heading[0]; aim_z = duel.heading[1]; }
    int charge_walk = cut == GAIT_CHARGE_FWD || cut == GAIT_CHARGE_L_FWD;
    if ((locking || charge_walk) && !dodge) {
        if (lonk_gait >= GAIT_HOP_L && moved < 2) { mv[0] = mx/lonk_dt; mv[1] = mz/lonk_dt; }
        float forward = mv[0]*aim_x + mv[1]*aim_z, right = mv[1]*aim_x - mv[0]*aim_z;
        static int stride, pending;
        static float held;
#ifdef LONK_TARGET_GUEST
        GUEST_CACHE(stride); GUEST_CACHE(pending); GUEST_CACHE(held);
#endif
        int want = moved < .001f || moved > 2 || hypotf(forward,right) < .2f ? GAIT_LOCK :
                   fabsf(right) > fabsf(forward) ? (right > 0 ? GAIT_RIGHT : GAIT_LEFT) :
                   forward > 0 ? GAIT_ADVANCE : GAIT_RETREAT;
        if (charge_walk && want == GAIT_LOCK)
            want = lonk_gait >= GAIT_CHARGE_FWD && stride ? stride : GAIT_ADVANCE;
        if (!stride || (charge_walk ? lonk_gait < GAIT_CHARGE_FWD :
                        lonk_gait < GAIT_LOCK || lonk_gait > GAIT_RIGHT)) stride = want;
        held = want == stride ? 0 : (pending == want ? held : 0) + lonk_dt;
        pending = want;
        if (held >= .05f) stride = want;
        if (charge_walk) cut += stride - GAIT_ADVANCE;
        else move_gait = stride;
    }
    /* Query once at the steered position. Gait and vertical motion consume the same water sample. */
    step_sample_water(ctx);
    if (lonk_swim || lonk_dive || lonk_climb || plunge_time) {
        flying=touchdown=0;
        sail=(struct flight){0};
    }
    int falls = lonk_falling > (lonk_air ? 0 : 12) || lonk_dive;   /* (his dive at once: it shows only in his fall) */
    if (lonk_kind != LONK_PHOTO) lonk_photo_there = 0;
    /* a pose is a look at the loop, 5 s: it used to stay on till "off", and he walked about in his climb (seen) */
    if (lonk_pose >= 0 && !(lonk_pose_left = tick_down(lonk_pose_left))) { lonk_pose = -1; lonk_cling = 0; }
    /* in the water: tread, swim, fast swim, each held a third of a second, with a gap between their speeds. At one line
       (0.3 m/s) beside you he flipped between swim and tread every few frames, each flip restarted the clip, and he
       looked frozen (seen) */
    int swim_g = lonk_swim_gait >= 0 ? lonk_swim_gait : GAIT_TREAD;
    static unsigned swim_held;
    GUEST_CACHE(swim_held);
    /* (no fast swim: its clip lunges forward by itself, and with its own root bones he shot ahead and snapped back, seen;
       the swim plays faster instead) */
    /* (and while you swim, he swims: beside you he caught up, slowed, caught up, and flipped between swim and tread, each
       flip his height too, so he bobbed up and down, seen; treading water only after 3/4 s of stopping) */
    int swim_want = lonk_v > (swim_g == GAIT_TREAD ? 0.8f : 0.2f) || (player_speed > 0.8f && lonk_v > 0.05f) ? GAIT_SWIM : GAIT_TREAD;
    swim_held = swim_want == swim_g ? 0 : swim_held + lonk_ticks;
    if (!lonk_swim || swim_held >= (swim_want == GAIT_TREAD ? 45u : 20u)) { swim_g = lonk_swim ? swim_want : GAIT_TREAD; swim_held = 0; }
    if (plunge_time > 0) { swim_g = GAIT_TREAD; swim_held = 0; }
    lonk_swim_gait = swim_g;
    /* (his jump out of the water before the swim: it only takes off once his gait is the jump, and in the water it never
       was, so he never got out, seen) */
    int special = dodge && dodge_age < .73f ? dodge :
                  recover > 0 && grounded_low && !lonk_sneak && !lonk_emote_left ? GAIT_FLIP_LAND : -1;
    /* CutJumpSt adds a second upward impulse even at the top of
       a stationary jump. Apply once, never on the descent command. */
    static int was_jump_cut;
    GUEST_CACHE(was_jump_cut);
    int jump_cut = airborne_cut && !strncmp(attack, "CutJumpSt", 9);
    /* On uneven ground he can touch down a frame before the
       attack arrives. Allow the same impulse from his own floor. */
    int lift_cut = jump_cut && !was_jump_cut && (lonk_air || grounded_low) && !dodge && !lonk_dive && !lonk_climb && !lonk_swim;
    was_jump_cut = jump_cut;
    if (cut && !dodge && !lonk_emote_left && !lonk_climb && !lonk_swim &&
        (airborne_cut || (!lonk_air && !lonk_jump && !falls))) special = cut;
    if (dueling && grounded_low && duel.recovery) {
        if (dodge) { dodge = 0; lonk_jump = 0; }
        special = duel.reaction;
    }
    if (coop && duel.brace && grounded_low && lonk_shield) special=GAIT_BLOCK;
    team.busy=coop && (duel.committed || volley.elapsed || duel.recovery || duel.brace);
    if (!dueling && combat_mood && !team.quiet && grounded_low && ally_health.retreat==2) special=GAIT_EAT;
    if (dueling && grounded_low && duel.health.retreat == 2) special = GAIT_EAT;
    if (bow && special < 0 && !lonk_emote_left && !dodge && !lonk_climb && !lonk_swim) {
        if (air_bow && shot) special = shot;
        else if (shot && !air_bow && !strncmp(all, "SideStepLand|", 13)) {
            bow_legs = GAIT_LOCK;
            special = shot;
        }
        else if (!lonk_air && !lonk_jump && !falls) {
            bow_legs = move_gait >= GAIT_LOCK && move_gait <= GAIT_RIGHT ? move_gait :
                       move_gait == GAIT_DASH ? GAIT_RUN : move_gait == GAIT_WALK || move_gait == GAIT_RUN ? move_gait : GAIT_IDLE;
            special = shot ? shot : locking ? GAIT_BOW_READY : GAIT_BOW_CARRY;
        }
    }
    if ((lonk_pose == GAIT_BOW_CARRY || lonk_pose == GAIT_BOW_AIM || lonk_pose == GAIT_BOW_AIR_AIM) &&
        (special < 0 || special == GAIT_BOW_CARRY) && grounded_low && !lonk_emote_left) {
        special = lonk_pose;
        bow_legs = lonk_pose == GAIT_BOW_CARRY ? GAIT_IDLE : lonk_pose_left > 150 ? GAIT_ADVANCE : GAIT_LEFT;
    }
    if (surf.recover>0) {
        surf.recover=fmaxf(0,surf.recover-lonk_dt);
        if (grounded_low && special<0 && !lonk_sneak)
            move_gait=lonk_v<.3f?GAIT_IDLE:GAIT_WALK;
    }
    if (wl.low && special<0 && !pushed_left && !lonk_emote_left && grounded_low && !lonk_sneak) move_gait=GAIT_LOW;
    /* A selector change reaches the drawn feet two updates later. Lead only
       the pose, leaving contact, velocity and IK on the actual crossing. */
    glide_target=move_gait>=GAIT_IDLE && move_gait<=GAIT_DASH ? move_gait : GAIT_IDLE;
    glide_remaining=flying && vy<0 && !touchdown ? fmaxf(0,(flight_y-floor_y)/-vy) : -1;
    int feet_ready=touchdown || (flying && vy<0 && flight_y-floor_y<=-2*vy*lonk_dt);
    int requested = flying ? (feet_ready ? move_gait : GAIT_GLIDE) : special >= 0 ? special : lonk_climb == 3 ? GAIT_FALL : lonk_climb ? GAIT_CLIMB : falls ? GAIT_FALL : lonk_swim && !(lonk_emote_left && lonk_emote == GAIT_JUMP) ? swim_g :
               lonk_emote_left ? lonk_emote : lonk_pose >= 0 ? lonk_pose : lonk_sparring && lonk_armed && lonk_v < 0.5f ? GAIT_SWING :
               move_gait;
    if (ctx->soul_gait && !flying && !falls && !lonk_swim && !lonk_climb && !dodge)
        requested=ctx->soul_gait;
    float playback = pushed_left ? fmaxf(lonk_v, lonk_speed) : lonk_v;
    if (!relocated && !discontinuity && !pushed_left)
        playback=guard_stride(frame,&requested,mx,mz,aim_x,aim_z,playback);
    else guard_motion=(struct guard_motion){0};
    pouch_gait(requested,playback,frame);
#endif
    int match_facing = buddy_face && (lonk_speed < 0.8f || settling ||
                                     (moved <= 0.001f && !lonk_air && !lonk_climb && !lonk_swim));
    if (match_facing) { dx = fx; dz = fz; }   /* standing beside you: same way you face */
#if defined(TOTK_GAME_V143)
    if ((dueling && (duel.committed || duel.punished)) || locking || dodge || cut >= GAIT_CHARGE) { face_player = 0; dx = aim_x; dz = aim_z; }
#endif
    if (lonk_kind != LONK_SPAR) lonk_sparring = 0;
    if (lonk_sparring) { face_player = 0; dx = lonk_enemy[0] - a[0]; dz = lonk_enemy[2] - a[2]; }   /* (facing what he swings at) */
    float hx = face_player ? p[0] - a[0] : dx, hz = face_player ? p[2] - a[2] : dz;
#if defined(TOTK_GAME_V143)
    if (wl.active==WL_CAMP && !wl.fake) { hx=wl.prop.at[0]-a[0]; hz=wl.prop.at[2]-a[2]; }
    else if (wl.active==WL_VIEW || wl.active==WL_SCOPE || wl.active==WL_CAMP) { hx=fx; hz=fz; }
    if (lens_ok && lonk_kind == LONK_PHOTO && !locking && !dodge && !cut && !shot && !heavy && grounded_low) {
        hx = lens[0] - a[0]; hz = lens[1] - a[2];
        if (ctx->look_away) { float x=hx; hx=hz; hz=-x; }
    }
#endif
    if (ctx->soul_gait==GAIT_LOW && wl.prop.key) {
        hx=wl.prop.at[0]-a[0]; hz=wl.prop.at[2]-a[2];
    }
    if (watch_throw) {
        hx=fx; hz=fz;
        /* Turn toward the hand during material selection, then follow the release. */
        if (travel.throwing==THROW_CHARGE && watching.material==1) { hx=p[0]-a[0]; hz=p[2]-a[2]; }
    }
    if (feet_ready) sail.bank=0;
    if (flying && !feet_ready) {
        float now=atan2f(face[1],face[0]);
        float d=lonk_v<.5f ? 0 : remainderf(atan2f(hz,hx)-now,6.2831853f);
        float angle=now+sail_turn(&sail,d,a[1]-floor_y,lonk_dt);
        face[0]=hx=cosf(angle); face[1]=hz=sinf(angle);
    }
    float hl = hypotf(hx, hz);
    if (surf.recover>0 && hl>=.01f && !relocated) {
        float now=atan2f(face[1],face[0]);
        float d=remainderf(atan2f(hz,hx)-now,6.2831853f);
        float aim=now+fmaxf(-.65f,fminf(.65f,d));
        hx=cosf(aim); hz=sinf(aim); hl=1;
    }
    if (hl < 0.01f) { hx = face[0]; hz = face[1]; hl = 1; }   /* nowhere to look: on as he was (it was "your way back", a spin) */
    hx /= hl; hz /= hl;
    /* turn toward that over a few frames instead of snapping; a teleport (behind) snaps */
    if (!relocated) {   /* by angle: blending the two directions got stuck on a U-turn */
        float now = atan2f(face[1], face[0]), want = atan2f(hz, hx), d = remainderf(want - now, 6.2832f);
        lonk_want_off = d * 57.2958f; lonk_want_why = face_player ? 1 : match_facing ? 2 : lonk_sparring ? 3 : 0;
        float turn = d * ease(0.18f), least = 0.03f * lonk_dt * 60;
        if (fabsf(turn) < least) turn = fabsf(d) < least ? d : copysignf(least, d);
        hx = cosf(now + turn); hz = sinf(now + turn);
    }
#if defined(TOTK_GAME_V143)
    /* At full speed the heavy blade turns over twice a second.
       Normal follow smoothing loses most of a quarter turn. */
    if (!dueling && (heavy || shot || bow_time) && !test_lock) { hx = fx; hz = fz; }
#endif
#if defined(TOTK_GAME_V143)
    if (planted) { hx = face[0]; hz = face[1]; }
    float prior_yaw = atan2f(face[1], face[0]);
    if (lonk_swim && !relocated && !lonk_air) {
        float yaw = swim_g == GAIT_TREAD && lonk_v < .05f ? prior_yaw : swim_heading(prior_yaw, atan2f(hz,hx), lonk_dt);
        hx = cosf(yaw); hz = sinf(yaw);
    }
#endif
    face[0] = hx; face[1] = hz;

    ctx->cut = cut; ctx->flying = flying; ctx->touchdown = touchdown;
    ctx->lift_cut = lift_cut; ctx->hx = hx; ctx->hz = hz; ctx->prior_yaw = prior_yaw;
}

static void step_climb(struct step_ctx *ctx) {
    uint64_t frame = ctx->frame;
    float *p = ctx->p;
    float *a = lonk_anchor;
    float hx = ctx->hx, hz = ctx->hz, prior_yaw = ctx->prior_yaw;

    /* on the wall: lonk_climb_gap off it (a ray 1.4 m up finds it each frame and follows its turns, eased in: he slides
       onto it), sliding sideways towards you at up to 1 m/s, facing it. Up and down with you, 1 m below your feet (he went
       on up past you when you stopped, and stayed up when you climbed down, walking down the wall's face, seen); the ray
       finds no wall for 3 frames: his chest is over the top, he pulls himself up and steps 1 m in onto it, both eased.
       You let go (or 15 s): he drops too, down along the wall's face to the floor, so a wall leaning back doesn't catch
       him (he fell straight into one and stuck in it, seen). lonk_climb 1 on the wall, 2 over the top, 3 dropping */
    int on_wall = lonk_climb;
    int fresh_fit = !grabbing && fit_frame && fit_frame + 1 == frame;
    if (!fresh_fit) climb_fit_age = 999;
    if (lonk_climb != 1) { grabbing = 0; lonk_climb_dir = 0; climb_jump_t = -1; }
    if (lonk_climb != 1) { climb_tilt -= climb_tilt * ease(0.15f); if (fabsf(climb_tilt) < 0.001f) climb_tilt = 0; }   /* (off the wall, or over the top: upright again) */
    if (lonk_climb == 2 && climb_in == 0 && a[1] >= climb_top - .01f &&
        !wall_landing(a, climb_n, &climb_top)) lonk_climb = 0;
    if (lonk_climb == 2) {   /* over the top: up the last bit at the wall, quickly, then a step in onto it */
        climb_yaw -= climb_yaw * ease(0.15f);   /* (square to it again, eased) */
        float yc = cosf(-climb_yaw), ys = sinf(-climb_yaw);
        face[0] = -climb_n[0] * yc + climb_n[1] * ys; face[1] = -climb_n[0] * ys - climb_n[1] * yc;
        hx = face[0]; hz = face[1];
        lonk_v = 0; lonk_blocked = 0; climb_vy = 0;
        if (a[1] < climb_top - 0.01f) { a[1] = fminf(a[1] + 3.0f * lonk_dt, climb_top); climb_in = 0; }
        else {
            float in = fminf(fminf(3.f, sqrtf(24.f * (1-climb_in))) * lonk_dt, 1.f - climb_in);
            a[0] -= climb_n[0] * in; a[2] -= climb_n[1] * in; climb_in += in;
            if (climb_in >= 0.999f) { lonk_climb = 0; lonk_say("[survey] lonk: climbs over the top\n"); }
        }
    } else if (lonk_climb) {
        climb_side_v = 0;
        if (lonk_climb == 1 && !grabbing) {   /* beside you, 1.5 m off to the side he's on (right under you, then 1 m, was too close, seen), where the wall goes on */
            float sx = -climb_n[1], sz = climb_n[0], side = (p[0] - a[0]) * sx + (p[2] - a[2]) * sz;
            if (!climb_side) climb_side = side >= 0 ? 1 : -1;
            float off = lonk_you_climb ? side - climb_side * 1.5f : side;   /* (you're over the top: straight after you) */
            if (lonk_climb_test) off = climb_test_side ? climb_test_side - ((a[0] - climb_test_at[0]) * sx + (a[2] - climb_test_at[2]) * sz) : 0;   /* (0: no sliding) */
            /* (only once he's 0.4 m off, then all the way: while you hung still, your sway had him shuffle left and right,
               each step a climb sideways, seen) */
            static int sliding;
            GUEST_CACHE(sliding);
            sliding = fabsf(off) > (sliding ? 0.1f : 0.4f);
            if (!sliding) off = 0;
            float slide = fminf(fmaxf(off * 2, -1.0f), 1.0f) * lonk_dt;
            float lf[3] = {a[0] + sx * copysignf(0.5f, slide), a[1] + 1.4f, a[2] + sz * copysignf(0.5f, slide)};
            float lt[3] = {lf[0] - climb_n[0] * 2.5f, lf[1], lf[2] - climb_n[1] * 2.5f}, lh[3];   /* (2.5 m: a curved wall falls away) */
            if (fabsf(off) > 0.1f && ray_cast(lf, lt, lh, NULL)) { a[0] += sx * slide; a[2] += sz * slide; climb_side_v = fabsf(slide) / fmaxf(lonk_dt, 1e-4f); climb_side_dir = slide > 0 ? 1 : -1; }
            else if (fabsf(off) > 0.1f && lonk_you_climb && fabsf(side) < 0.75f) climb_side = -climb_side;   /* the wall ends that way: your other side */
            else if (lonk_climb_test) { climb_test_side -= off; sliding = 0; }   /* (the test: the wall ends that way, he stays) */
        }
        float from[3] = {a[0], a[1] + 1.4f, a[2]}, to[3] = {a[0] - climb_n[0] * 1.8f, a[1] + 1.4f, a[2] - climb_n[1] * 1.8f}, hit[3], n[3];
        int wall = ray_cast(from, to, hit, n) && fabsf(n[1]) < .85f &&
                   n[0]*climb_n[0] + n[2]*climb_n[1] > .1f;
        /* hanging still with you he holds still: the wall's hits wobble from frame to frame, and turning to face each one
           shook him, his hands most (seen); he moves again once the wall is 5 cm off where he holds */
        int still = !grabbing && lonk_climb == 1 && lonk_climb_clip == CLIMB_STILL && !climb_vy && climb_side_v == 0;
        /* which way the wall faces: across his body (rays 0.35 m to his left and right, at his chest and his knees: the
           line between their hits), not the slope of the one spot the middle ray hits: on a carved wall that pointed
           anywhere, and hanging still he kept whichever it was (his right hand and toe 0.35 m off a rounded pillar, his
           left ones on it: the recorder, 2026-11-06). Across him it's steady, so hanging still he keeps turning to it, slowly */
        float across[2] = {0, 0};
        for (int k = 0; k < 2 && wall; k++) {
            float y = a[1] + (k ? 0.6f : 1.4f), sx = -climb_n[1], sz = climb_n[0], pts[2][3];
            int got = 0;
            for (int e = 0; e < 2; e++) {
                float side = e ? -0.35f : 0.35f, f2[3] = {a[0] + sx * side, y, a[2] + sz * side}, t2[3] = {f2[0] - climb_n[0] * 2.5f, y, f2[2] - climb_n[1] * 2.5f};
                got += ray_cast(f2, t2, pts[e], NULL);
            }
            if (got != 2) continue;
            float cx = pts[0][0] - pts[1][0], cz = pts[0][2] - pts[1][2], cl = hypotf(cx, cz);   /* (from his right to his left) */
            if (cl > 0.3f) { across[0] += cz / cl; across[1] -= cx / cl; }
        }
        if (wall) {
            float nl = hypotf(n[0], n[2]), want[2] = {n[0] / nl, n[2] / nl}, al = hypotf(across[0], across[1]);
            if (al > 0.5f && (across[0] * climb_n[0] + across[1] * climb_n[1]) / al > 0.5f) { want[0] = across[0] / al; want[1] = across[1] / al; }
            else if (still) want[0] = climb_n[0], want[1] = climb_n[1];   /* (no line across him: still, as before) */
            float rate = ease(still ? 0.03f : 0.08f);
            climb_n[0] += (want[0] - climb_n[0]) * rate; climb_n[1] += (want[1] - climb_n[1]) * rate;
            nl = fmaxf(hypotf(climb_n[0], climb_n[1]), 0.01f); climb_n[0] /= nl; climb_n[1] /= nl;
            /* Link leans with the wall and puts his hands and feet on it; he can't bend them, so he leans with it too: by
               the wall at his knees (0.4 m up) and at his hands (1.9 m), how far it leans back. Upright he had a hand
               through a wall leaning back and his feet off it, and on curved ones hands and feet in it (seen) */
            static const float heights[2] = {1.9f, 0.4f};
            float dist[2] = {NAN, NAN};
            for (int k = 0; k < 2; k++) {
                float hf[3] = {a[0], a[1] + heights[k], a[2]}, ht[3] = {a[0] - climb_n[0] * 2.5f, a[1] + heights[k], a[2] - climb_n[1] * 2.5f}, hh[3];
                if (ray_cast(hf, ht, hh, NULL)) dist[k] = (a[0] - hh[0]) * climb_n[0] + (a[2] - hh[2]) * climb_n[1];
            }
            if (isfinite(dist[0]) && isfinite(dist[1]) && !still && lonk_climb == 1)
                climb_tilt += ((lonk_climb_upright ? fminf(fmaxf(atanf((dist[0] - dist[1]) / 1.5f), -0.5f), 0.7f) : 0) - climb_tilt) * ease(0.1f);   /* (upright only: his own hips lean with his climb) */
            /* the fit: his hands and toes just on the wall (5 cm off), from where the game drew them: nearer by the toes' gap,
               leaning in by what the hands have more over his height (1.5 m); quickly out of it, slowly into it (a hand
               leaves the wall each move). He can't bend them onto it as Link does; standing off and leaning as one, at a
               fixed gap (and leaning with the wall), his hands went in it, or 0.5 m off, and his feet too (measured) */
            if (fresh_fit && lonk_climb == 1 && !lonk_climb_upright && (isfinite(climb_c_hand) || isfinite(climb_c_foot))) {
                float eh = climb_c_hand - 0.05f, ef = climb_c_foot - 0.05f;
                /* A lifted limb is not a request to move into the face. */
                if (eh > .20f) eh = NAN;
                if (ef > .20f) ef = NAN;
                float gh = ease(eh < 0 ? .25f : .06f), gf = ease(ef < 0 ? .25f : .06f);
                float move = isfinite(ef) ? ef * gf : isfinite(eh) ? eh * gh : 0;
                if (eh < 0) move = fminf(move, eh * gh);
                float tip = isfinite(eh) && isfinite(ef) ? (eh * gh - ef * gf) / 1.5f : 0;
                /* Bound inward drift while the preceding correction is still being drawn. */
                move = fminf(move, .25f * lonk_dt);
                tip = fminf(.6f * lonk_dt, fmaxf(-.6f * lonk_dt, tip));
                climb_fit_d = fminf(fmaxf(climb_fit_d + move, -.7f), .20f);
                climb_fit_t = fminf(fmaxf(climb_fit_t + tip, -0.4f), 0.6f);
            }
            if (!lonk_climb_upright) climb_tilt = climb_fit_t;
            float lean = tanf(climb_tilt);
            /* at his chest lonk_climb_gap off it, then out more where his hands or knees would be closer (leaning, his
               body at a height h is h * tan(lean) further in than his feet). (Link: 0.5 m at his chest, 0.4 at his knees,
               measured; 0.6 looked right on a straight wall) */
            float gap = lonk_climb_gap - (lonk_climb_upright ? 0 : climb_fit_d);
            float tx = hit[0] + climb_n[0] * (gap + 1.4f * lean), tz = hit[2] + climb_n[1] * (gap + 1.4f * lean);
            float out = 0;
            for (int k = 0; k < 2; k++) {
                float need = (k ? gap - 0.1f : gap) + heights[k] * lean;
                if (!lonk_climb_upright && climb_fit_age < 10) need = -1;   /* (fitting: his own hands and feet say where the wall is; unseen, as before) */
                float hf[3] = {tx, a[1] + heights[k], tz}, ht[3] = {tx - climb_n[0] * (need + 0.5f), a[1] + heights[k], tz - climb_n[1] * (need + 0.5f)}, hh[3];
                if (ray_cast(hf, ht, hh, NULL)) out = fmaxf(out, need - ((tx - hh[0]) * climb_n[0] + (tz - hh[2]) * climb_n[1]));
            }
            if (grabbing) out = 0;   /* first seat the chest, then fit limbs */
            tx += climb_n[0] * out; tz += climb_n[1] * out;
            /* eased (a rough wall's hits jump about from frame to frame); not dropping: he fell faster than he eased off a
               wall leaning back, into it (seen) */
            float e = lonk_climb == 3 ? 1.0f : ease(0.15f);
            if (fresh_fit && (climb_c_hand < 0 || climb_c_foot < 0)) e = ease(.35f);
            if (grabbing) e = fminf(e, 3.f * lonk_dt / fmaxf(.001f, hypotf(tx-a[0],tz-a[2])));
            if (!still || hypotf(tx - a[0], tz - a[2]) > 0.05f) { a[0] += (tx - a[0]) * e; a[2] += (tz - a[2]) * e; }
        }
        /* turned to the wall by his own hands and toes: whichever side's further off it, he turns that side in (his hand and
           toe on one side touched, the other side's 0.3 to 0.5 m off, either side: the recorder, 2026-11-06). Slowly
           while he climbs (each hand leaves the wall in turn), quicker hanging still */
        if (fresh_fit && lonk_climb == 1 && !lonk_climb_upright) {
            float turn = 0;
            int pairs = 0;
            for (int k = 0; k < 4; k += 2) {
                float span = climb_c_lat[k] - climb_c_lat[k + 1];   /* (left minus right: his left is + along the wall) */
                if (!isfinite(climb_c_part[k]) || !isfinite(climb_c_part[k + 1]) || fabsf(span) < 0.15f) continue;
                turn += atan2f(climb_c_part[k + 1] - climb_c_part[k], fabsf(span)); pairs++;
            }
            if (pairs) climb_yaw = fminf(fmaxf(climb_yaw + turn / pairs * ease(still ? 0.1f : 0.02f), -0.6f), 0.6f);
        } else climb_yaw -= climb_yaw * ease(0.15f);
        {
            float c = cosf(-climb_yaw), sn = sinf(-climb_yaw);
            face[0] = -climb_n[0] * c + climb_n[1] * sn; face[1] = -climb_n[0] * sn - climb_n[1] * c;
            /* (and drawn that way: the heading drawn was worked out above, last frame's turned 18% toward you, and with
               you right behind him that turned left one frame, right the next: he flickered 65 degrees, seen) */
            hx = face[0]; hz = face[1];
        }
        lonk_v = 0; lonk_blocked = 0;
        climb_open = wall ? 0 : climb_open + lonk_ticks;
        if (grabbing) {
            float delta = remainderf(atan2f(hz,hx) - prior_yaw, 6.2831853f);
            float turn = fmaxf(-6*lonk_dt, fminf(6*lonk_dt, delta));
            hx = face[0] = cosf(prior_yaw + turn);
            hz = face[1] = sinf(prior_yaw + turn);
            float gap = wall ? (a[0]-hit[0])*climb_n[0] + (a[2]-hit[2])*climb_n[1] : NAN;
            int lock = grip_ready(gap - lonk_climb_gap, delta - turn);
            if (lock) {
                grabbing = 0;
                lonk_say("[survey] lonk: wall %s after %.2f s, gap %.3f m, yaw %.1f deg\n",
                         lock > 0 ? "gripped" : "missed", grab_time, gap, (delta-turn)*57.2958f);
            }
            if (lock < 0) lonk_climb = lonk_climb_test = 0;
        }
        /* you've stepped off the wall onto a slope you can walk (partway up, "WallOff"): so does he, onto it, once it's
           that slope in front of him (to him it was still wall, steeper than 58 degrees counts: he climbed on past you,
           leaning all he can, and let go, 3 times at 7 m, seen) */
        /* ...but only where the floor he'd stand on, half a metre into the wall from his feet, is one his walk takes (the
           walk calls steeper than 53 degrees a wall's face): off onto 62 degrees, he walked into the slope, his floor ray
           began inside the rock and went through, and he fell 6 m into the hill and ran about in there for 35 s (seen).
           Steeper, he keeps sliding over to you (you're standing on something walkable) */
        float off_h, off_up = 0;
        /* (and only with you about his height: you'd gone over the top 2.5 m above him, he let go there onto 44 degrees,
           went down the rock's face and into the rock, seen) */
        if (lonk_climb == 1 && !grabbing && wall && !lonk_you_climb && !lonk_climb_test && n[1] > 0.45f && p[1] > a[1] - 1.0f && p[1] < a[1] + 1.0f &&
            ray_floor(a[0] - climb_n[0] * 0.5f, a[2] - climb_n[1] * 0.5f, a[1] + 1.5f, a[1] - 1.0f, &off_h, &off_up) && off_up > 0.6f) {
            lonk_climb = 0; climb_vy = 0;
            lonk_say("[survey] lonk: steps off the wall onto the slope (%.0f degrees in front, %.0f where he stands), as you did\n",
                    acosf(fminf(n[1], 1)) * 57.3f, acosf(fminf(off_up, 1)) * 57.3f);
        }
        if (grabbing || !lonk_climb) climb_vy = 0;
        else if (lonk_climb == 1) {
            float v = 1.2f;   /* (Link's climb, about) */
            /* you let go: for a third of a second (your climb flickered off for a frame high up, and he dropped 15 m, seen),
               or you're 2 m below him, falling */
            static unsigned you_off;
            GUEST_CACHE(you_off);
            you_off = lonk_you_climb ? 0 : you_off + lonk_ticks;
            int you_on = lonk_you_climb || (you_off <= 20 && p[1] > a[1] - 2) || lonk_climb_test;
            /* you're off the wall, at most 1 m below him: over the top (you're above: up after you), or stepped off it onto
               a slope partway up ("WallOff", then walking): he keeps to your height and slides over to you along the wall
               (off sideways, above) till that slope's in front of him, then steps off onto it (below). Up after you
               whatever, he climbed on past you, and let go (the recorder, 2026-11-06) */
            int you_near = !lonk_you_climb && !lonk_climb_test && p[1] > a[1] - 1.0f;
            if (you_near && p[1] > a[1] + 0.5f) lonk_climb_dir = 1;
            else if (you_on || you_near) {   /* 0.4 m lower than you: faster the further off he is, smoothly (he went in fits and starts), still near it */
                float err = lonk_climb_test ? climb_test_at[1] + climb_test_up - a[1] : p[1] - 0.4f - a[1];
                v = fminf(fmaxf(err * 2.5f, -1.2f), 1.2f);
                if (fabsf(err) < (climb_vy != 0 ? 0.05f : 0.25f)) v = 0;
                lonk_climb_dir = v > 0 ? 1 : v < 0 ? -1 : 0;
            } else lonk_climb_dir = -2;   /* down off the wall: he drops */
            if (!lonk_you_climb && !lonk_climb_test) climb_left = tick_down(climb_left);   /* (15 s off the wall without you: with you, up a tall one, he let go at 11 m, seen) */
            if (lonk_climb_dir == -2 || !climb_left) {
                lonk_climb = 3; lonk_climb_dir = 0; climb_vy = 0;
                lonk_say("[survey] lonk: drops off the wall (%.1f m up; %s, you %.1f m above him, off the wall %u ticks)\n", a[1] - climb_from,
                        !climb_left ? "15 s without you" : lonk_you_climb ? "you climb" : "you're off it", p[1] - a[1], you_off);
            } else climb_vy = lonk_climb_dir ? copysignf(fabsf(v), (float)lonk_climb_dir) : 0;
            /* you climb-jump (on a wall: up 4 m in under a second): so does he, the way yours goes (measured from yours: a
               0.13 s crouch, then 3.9 m in 0.4 s, 6 cm back, held to 0.95 s); he climbed on at 1.2 m/s and was 4 m behind */
            static int you_jumped;
            GUEST_CACHE(you_jumped);
            if (lonk_you_climbjump && !you_jumped && climb_jump_t < 0 && lonk_climb == 1 && (p[1] > a[1] - 1.0f || lonk_climb_test)) { climb_jump_t = 0; climb_jump_y0 = a[1]; }
            you_jumped = lonk_you_climbjump;
            if (climb_jump_t >= 0 && lonk_climb == 1) {
                static const float at[] = {0, 0.067f, 0.133f, 0.2f, 0.267f, 0.333f, 0.4f, 0.467f, 0.533f, 0.6f, 0.667f, 0.95f};
                static const float up[] = {0, 0.10f, 0.25f, 0.62f, 1.51f, 2.35f, 3.15f, 3.71f, 4.01f, 4.08f, 4.02f, 3.98f};
                climb_jump_t += lonk_dt;
                int k = 0;
                while (k < 10 && climb_jump_t > at[k + 1]) k++;
                float u = fminf((climb_jump_t - at[k]) / (at[k + 1] - at[k]), 1.0f), want = climb_jump_y0 + up[k] + (up[k + 1] - up[k]) * u;
                climb_vy = (want - a[1]) / fmaxf(lonk_dt, 1e-4f);
                if (climb_jump_t >= 0.95f) climb_jump_t = -1;
            } else climb_jump_t = -1;
        } else climb_vy = fmaxf(climb_vy - LONK_GRAVITY * lonk_dt, -20.0f);
        {   /* which climb he plays: the way he goes most (up and down over sideways), still under 0.15 m/s; a new one only
               once it's held for 6 frames (speeds near the line flipped them) */
            static int want_was, want_for;
            GUEST_CACHE(want_was); GUEST_CACHE(want_for);
            if (grabbing) want_was = want_for = 0;
            float up_v = fabsf(climb_vy), side_v = climb_side_v;
            /* (going both ways at once, the one he's in keeps on till the other is half as fast again: they flipped every
               few frames, up, right, up, right, and looked like no climb at all, seen) */
            int sideways = lonk_climb_clip == CLIMB_LEFT || lonk_climb_clip == CLIMB_RIGHT;
            int side_wins = sideways ? side_v * 1.5f > up_v : side_v > up_v * 1.5f;
            int want = lonk_climb != 1 ? CLIMB_UP : up_v < 0.15f && side_v < 0.2f ? CLIMB_STILL : !side_wins ? (climb_vy > 0 ? CLIMB_UP : CLIMB_DOWN) :
                       (climb_side_dir > 0) != (lonk_climb_flip != 0) ? CLIMB_LEFT : CLIMB_RIGHT;
            want_for = want == want_was ? want_for + (int)lonk_ticks : 0;
            want_was = want;
            /* held a quarter of a second before it switches (from hanging still: at once, nearly) */
            if (want != lonk_climb_clip && (want_for >= (lonk_climb_clip == CLIMB_STILL ? 4 : 15) || lonk_climb != 1)) {
                static const char *const ways[] = {"hanging still", "up", "down", "left", "right"};
                lonk_climb_clip = want;
                lonk_say("[survey] lonk: climbs %s (%.2f m/s up, %.2f sideways, leaning %.0f deg)\n", ways[want], climb_vy, climb_side_v * climb_side_dir, climb_tilt * 57.3f);
            }
            lonk_climb_speed = lonk_climb_clip == CLIMB_LEFT || lonk_climb_clip == CLIMB_RIGHT ? side_v : up_v;
        }
        float step = climb_vy * lonk_dt;
        /* (climbing down, or dropping: not the 6 cm his climb jump settles back at its end, which found a ledge 18 m up and
           stood him on it, stuck there when you went down: the log, 2026-11-06) */
        if (step < 0 && (lonk_climb == 3 || lonk_climb_dir < 0) && climb_jump_t < 0) {   /* going down: the floor under his feet (flat: the wall's own face doesn't count) */
            float ff[3] = {a[0], a[1] + 0.5f, a[2]}, ft[3] = {a[0], a[1] + step - 0.05f, a[2]}, fh[3], fn[3];
            if (ray_cast(ff, ft, fh, fn) && fn[1] > 0.6f) {
                a[1] = fh[1]; climb_vy = 0; lonk_climb = 0;
                lonk_say("[survey] lonk: down off the wall, on the floor\n");
            }
        }
        if (lonk_climb == 1 && !grabbing && !wall) {
            if (climb_jump_t < 0) climb_vy = 0;
            if (climb_open >= 3 && climb_jump_t < 0 && lonk_climb_dir >= 0 &&
                a[1] > climb_from + .5f && wall_landing(a, climb_n, &climb_top)) {
                lonk_climb = 2;
                climb_in = 0;
            } else if (climb_open >= 10 && climb_jump_t < 0) {
                lonk_climb = lonk_climb_test = 0;
            }
        }
    }
    if (on_wall && !lonk_climb) {
        grabbing = lonk_climb_test = 0;
        climb_vy = climb_side_v = climb_fit_d = climb_fit_t = 0;
        regrab_delay = .35f;
    }
    if (lonk_climb) { lonk_no_gain = 0; }   /* (waiting below you on the wall isn't "no way to you") */

    ctx->hx = hx; ctx->hz = hz;
}

/* Apply pitch after contact has established the support correction. */
static void step_bow_pitch(const struct step_ctx *ctx) {
    int shot = ctx->shot;
    uint64_t frame = ctx->frame;
    const float *p = ctx->p;
    float hx = ctx->hx, hz = ctx->hz;
    /* Once the string is taut, the line between the player's wrists
       follows the shot. Pivot around his hips and use the existing
       contact correction to keep both feet under the moving torso. */
    static float bow_pitch;
    GUEST_CACHE(bow_pitch);
    int drawing = shot == GAIT_BOW_AIM || shot == GAIT_BOW_AIR_AIM;
    int releasing = shot == GAIT_BOW_SHOOT || shot == GAIT_BOW_AIR_SHOOT;
    float pitch = releasing ? bow_pitch : 0;
    if (drawing) {
        float cell[3], l[3], r[3];
        int src;
        for (int j = 0; j < 3; j++) cell[j] = 10 * floorf(p[j] / 10);
        if (body_bone(0, 1, cell, frame, l, &src) && body_bone(0, 4, cell, frame, r, &src)) {
            float span = hypotf(l[0]-r[0], l[2]-r[2]);
            float height = r[1]-l[1], length = hypotf(span, height);
            if (length > .68f && length < .92f && isfinite(span))
                pitch = fminf(.26f, fmaxf(-.22f, atan2f(height, span) - .025f));
        } else pitch = bow_pitch;
    }
    bow_pitch += (pitch - bow_pitch) * ease(.23f);
    if ((!shot && lonk_gait != GAIT_BOW_READY && lonk_gait != GAIT_BOW_CARRY) || lonk_swim || lonk_climb)
        bow_pitch = 0;
    if (fabsf(bow_pitch) > .004f && !foot_ik_off && contact.plant == 0) {
        contact.lean += bow_pitch;
        contact.back += .88f * sinf(bow_pitch);
        contact.drop += .88f * (1 - cosf(bow_pitch));
        contact.fx = hx;
        contact.fz = hz;
    }
}

static void step_water_and_ground(struct step_ctx *ctx) {
    uint64_t frame = ctx->frame;
    int coop = ctx->coop;
    float *p = ctx->p;
    float fx = ctx->fx, fz = ctx->fz, bow_dy = ctx->bow_dy;
    int bow_time = ctx->bow_time, escort = ctx->escort;
    float *a = lonk_anchor;
    int relocated = ctx->relocated, cut = ctx->cut;
    float speed_before = ctx->speed_before;
    int launch_dive = ctx->launch_dive;
    float floor_y = ctx->floor_y, flight_y = ctx->flight_y;
    int flying = ctx->flying, touchdown = ctx->touchdown, braking = ctx->braking;
    float mx = ctx->mx, mz = ctx->mz, moved = ctx->moved;
    int lift_cut = ctx->lift_cut;
    float hx = ctx->hx, hz = ctx->hz;

    float ground = ground_mode == GROUND_TRAIL || ground_mode == GROUND_TERRAIN ? trail_height(a[0], a[2], p[1]) : p[1];
    const char *ground_src = "footsteps";
#if defined(TOTK_GAME_V143)
    int feet_mode = 0;
    if (ground_mode == GROUND_TERRAIN) {
        /* He has feet: the floor is looked for from a step (0.7 m) above them down, so a cave roof or a boulder beside him
           doesn't count. Lower floor and he falls; none within 60 m and he stays put (and gets lost, below). */
        int snap = relocated || !isfinite(a[1]);
        float feet = snap ? p[1] : a[1], h, up = 0;
        feet_mode = 1;
        float incoming = vy;
        if (snap || !lonk_air || bow_time || lift_cut || lonk_dive || lonk_swim || lonk_climb || dodge || cut || escort)
            arc.gravity=0;
        if (snap) vy = 0;
        else if (lift_cut) {
            float start[3] = {a[0], feet + 1.4f, a[2]}, end[3] = {a[0], feet + 2.75f, a[2]}, hit[3];
            if (!ray_cast(start, end, hit, NULL)) {
                if (!lonk_air) {
                    lonk_air_vel[0] = lonk_air_vel[1] = 0;
                    lonk_air = 1;
                }
                vy = 8.2f + .5f*LONK_GRAVITY*lonk_dt;
            }
        }
        if (launch_dive) vy = LONK_DIVE_UP + 0.5f*LONK_GRAVITY*lonk_dt;
        if (lonk_jump > 0 && !lonk_air && (lonk_gait == GAIT_JUMP || (dodge && lonk_gait == dodge))) {   /* up he goes, the way he was going */
            vy = lonk_jump; feet += 0.06f; lonk_jump = 0; lonk_air = 1;
            int going = moved < 2 && lonk_speed > 0.8f;   /* standing, he jumps on the spot (one step at take-off flew him past you) */
            lonk_air_vel[0] = going ? mx / lonk_dt : 0; lonk_air_vel[1] = going ? mz / lonk_dt : 0;
            /* on the go Link jumps higher (traced, yours: 0.64 m standing, 1.04 m running 5.6 m/s, 1.21 m sprinting 8 m/s,
               same gravity): the take-off speed rises with his ground speed, 6.4 -> 8.2 -> 8.8 m/s */
            if (dodge) {
                lonk_air_vel[0] = launch[0]; lonk_air_vel[1] = launch[1];
                vy += .5f*LONK_GRAVITY*lonk_dt;
            }
            if (!lonk_jump_aimed && vy == LONK_JUMP) {
                float gv = hypotf(lonk_air_vel[0], lonk_air_vel[1]);
                vy = gv < 5.6f ? LONK_JUMP + (8.16f - LONK_JUMP) * gv / 5.6f : fminf(8.16f + (8.8f - 8.16f) * (gv - 5.6f) / 2.4f, 8.8f);
            }
            if (match_g && match_serial==emote_serial && !lift_cut && !bow_time && !dodge && !lonk_jump_aimed &&
                !roof_footprint(a,2.06f+vy*vy/(2*match_g))) {
                arc=(struct jump_arc){.y=feet,.gravity=match_g};
                unsigned ticks=(unsigned)ceilf(60*(2*vy/match_g+.4f));
                if (ticks>lonk_emote_left) lonk_emote_left=ticks>240 ? 240 : ticks;
            }
            match_g=0;
            if (lonk_jump_aimed) {   /* up a ledge: straight over it, at a run */
                float jx = lonk_jump_to[0] - a[0], jz = lonk_jump_to[1] - a[2], jl = fmaxf(hypotf(jx, jz), 0.01f);
                lonk_air_vel[0] = jx / jl * LONK_RUN; lonk_air_vel[1] = jz / jl * LONK_RUN;
            }
        }
        /* Hold the stroke anchor until the dry clip takes over, even when no floor is in range. */
        if (out_wait && !--out_wait) {
            feet += lonk_swim_sink;
            clear_water_offset();
        }
        if (out_wait) { h = feet; vy = 0; ground_src = "shore"; }
        else if (lonk_climb) { feet += lonk_climb == 2 ? 0 : climb_vy * lonk_dt; vy = 0; lonk_air = 0; ground_src = "climbing"; h = feet; up = 1; }   /* (Link's climb, about) */
        /* (a jump out of the water flies till he comes down into it again: from its top the swim pulled him back down, and
           he never got out onto the bank; and not on the way up, where his feet start 1.4 m under the surface, seen) */
        else if (plunge_time > 0) {
            plunge_time += lonk_dt;
            feet = water_at + plunge_y(plunge_time, plunge_start, plunge_depth);
            if (plunge_time >= PLUNGE_DOWN) lonk_dive = 0;
            if (plunge_time >= PLUNGE_END) { plunge_time = 0; lonk_air = 0; }
            vy = 0; ground_src = "water"; h = feet; up = 1;
        }
        else if (lonk_swim && (lonk_dive || !lonk_air || (vy <= 0 && feet < water_at - 0.3f))) {
            /* swimming, 0.5 m lower: his tree takes the root bone from a standing clip (so his runs don't drift), and the swim
               clip's root is what puts the body in the water: at your height he swam in the air above it (seen) */
            /* swimming, higher: his tree plays the swim clip's own root bones (the mod), which already put his body down in
               it; at the tread's height he swam under the surface, 0.5 m higher still too low, 1.65 too high (seen) */
            float want_sink = lonk_gait == GAIT_SWIM ? -lonk_swim_lift : -lonk_tread_lift;
            /* (from swim to tread and back the clip's root bones switch at once, so his height jumps too, when the game
               shows the new clip: lonk_swim_delay frames after the switch is written. Eased, he sat at the wrong height
               for a third of a second, seen; in the same frame, a quicker snap, seen) */
            if (want_sink == sink) sink_wait = 0;
            if (want_sink != sink && !sink_wait) sink_wait = lonk_swim_delay + 1;
            if (sink_wait && !--sink_wait) sink = want_sink;
            if (sink != was_sink && fabsf(feet - (water_at - 1.4f - was_sink)) < 0.3f) feet -= sink - was_sink;
            was_sink = sink; lonk_swim_sink = sink;
            feet += (water_at - 1.4f - sink - feet) * ease(0.1f); vy = 0; lonk_air = 0; ground_src = "water"; h = feet; up = 1;
        } else if (flying) {
            h=floor_y; up=1;
            feet=touchdown ? h : flight_y;
            ground_src=touchdown ? "ray" : "falling";
            if (touchdown) {
                vy=0;
                lonk_say("[survey] glide: touchdown %.2f m/s\n",-incoming);
            }
        } else if (lonk_dive && vy > -55 && !ray_floor(a[0], a[2], feet + 0.7f, feet - 60, &h, &up)) {
            /* A deep lake may have no bottom in range. */
            vy -= LONK_GRAVITY * lonk_dt; feet += vy * lonk_dt;
            ground_src = "falling"; h = feet; up = 0;
        } else if (((deep_fall || lonk_you_glide) && sail_floor(a[0],a[2],feet,&h) && (up=1)) ||
                   ray_floor(a[0], a[2], feet + 0.7f, feet - 60, &h, &up)) {
            if (up<=.6f) arc.gravity=0;
            ground_src = "ray";
            /* walking, he follows the floor's average over 80 cm along his way: up stairs, easing onto each step on its
               own, he went up in jerks (10 cm, then almost nothing, 7 times a second) and looked like he ran at a low
               frame rate (tested). Averaged, a staircase is a ramp; a drop of more than half a metre still isn't */
            float hs = h;
            int glide = 0;
            if (!lonk_air && lonk_speed > 0.5f && moved > 0.001f && moved < 2) {
                /* only where the floor keeps going one way (stairs, a hill): over a rock (up, then down) the average
                   sank his feet into it */
                float ux = mx / moved, uz = mz / moved, hk[5], sum = 0;
                int ok = 1, rises = 1, falls = 1;
                for (int k = -2; k <= 2 && ok; k++) {
                    if (!k) hk[2] = h;
                    else ok = ray_height(a[0] + ux * 0.2f * k, a[2] + uz * 0.2f * k, h + 0.5f, h - 0.5f, &hk[k + 2]);
                }
                for (int k = 0; k < 5 && ok; k++) {
                    sum += hk[k];
                    if (k && hk[k] < hk[k - 1] - 0.03f) rises = 0;
                    if (k && hk[k] > hk[k - 1] + 0.03f) falls = 0;
                }
                if (ok && (rises || falls)) hs = sum / 5;
                glide = ok && (rises || falls) && fabsf(hs - feet) < 0.5f && fabsf(h - feet) < 0.5f;
            }
            if (glide) { feet += (hs - feet) * ease(0.3f); vy = 0; ground_src = "stairs"; }
            else if (arc.gravity || h < feet - 0.05f || (lonk_air && vy > 0)) {   /* (going up, uphill, his feet are near the ground but he's flying) */
                /* is there a floor at his feet that the ray (from 0.7 m up) missed because it began inside the ground (he'd
                   walked into a steep face)? Then he doesn't fall through it: back to the last place he stood (he fell 6 m
                   into a hill that way, seen) */
                float h_over, up_over;
                if (!lonk_air && vy == 0 && isfinite(lonk_last_solid[0]) && ray_floor(a[0], a[2], feet + 1.5f, h + 0.3f, &h_over, &up_over) && h_over > feet - 0.6f && h_over < feet + 1.2f) {   /* (not a roof over his head) */
                    static uint64_t said;
                    GUEST_CACHE(said);
                    if (frame - said > 120) lonk_say("[survey] lonk: into the ground (a floor %.2f m above his feet, his ray missed it), back to where he stood\n", h_over - feet);
                    said = frame;
                    a[0] = lonk_last_solid[0]; a[2] = lonk_last_solid[2]; feet = lonk_last_solid[1]; h = feet;
                    lonk_reset_motion();
                    ground_src = "back out";
                } else {
                    float next=jump_height(&arc,feet,&vy,lonk_dt);
                    if (arc.gravity && next>feet && roof_footprint(a,1.85f+next-feet)) {
                        next=feet; arc.y=feet; vy=0;
                    }
                    if (bow_time && isfinite(bow_dy)) {
                        vy=fmaxf(-20.f,fminf(8.f,bow_dy/lonk_dt));
                        next=feet+vy*lonk_dt;
                    }
                    feet=fmaxf(next,h); ground_src="falling";
                    if (feet==h && (!arc.gravity || vy<=0)) { vy=0; ground_src="ray"; }
                }
            }
            else if (up < 0.6f) { ground_src = "steep"; vy = 0; }   /* a wall's face isn't a step: he doesn't climb it */
            else { feet += (h - feet) * ease(0.3f); vy = 0; }
        } else if (ray_floor(a[0], a[2], feet + 3, feet - 0.5f, &h, &up) && up > 0.6f) { feet = h; vy = 0; ground_src = "step up"; }   /* feet just under a mound */
        else { ground_src = "none"; vy = 0; }
        if (strcmp(ground_src,"falling")) arc.gravity=0;
        shore_support(lonk_swim || shore_samples || out_wait || plunge_time > 0,
                      !lonk_air && !lonk_climb && !vy && up > .6f);
        if (!lonk_air && vy == 0 && up > 0.6f && (!strcmp(ground_src, "ray") || !strcmp(ground_src, "stairs") || !strcmp(ground_src, "step up"))) {
            lonk_last_solid[0] = a[0]; lonk_last_solid[1] = feet; lonk_last_solid[2] = a[2];
        }
        snprintf(lonk_src_now, sizeof lonk_src_now, "%s", ground_src);
        lonk_falling = !strcmp(ground_src, "falling") && vy < 0 ? lonk_falling + (lonk_ticks ? lonk_ticks : 1) : 0;   /* (counts at least 1: in the air, > 0 means past the top) */
        if (plunge_time <= 0 && (lonk_climb || lonk_swim || (vy == 0 && strcmp(ground_src, "falling")))) lonk_dive = 0;
        /* landed: the jump's over, back to you. On the frame his feet touch (that frame used to count as still falling, so
           the next one went back to his take-off clip for a frame: "fall, jump, run" in the log after every jump) */
        if (lonk_air && plunge_time <= 0 && vy == 0 && strcmp(ground_src, "falling")) {
            lonk_air = 0;
            if (dodge == GAIT_FLIP) recover = coop ? .06f : .24f;
            if (dodge) { lonk_v = 0; mv[0] = mv[1] = 0; }
            if (lonk_emote_left && lonk_emote == GAIT_JUMP) lonk_emote_left = 1;
        }
        int grounded = vy == 0 && (!strcmp(ground_src, "ray") || !strcmp(ground_src, "stairs") ||
                                  !strcmp(ground_src, "step up")) && up > 0.45f;
        contact_step(snap ? 0 : -incoming, speed_before, braking && !pushed_left, grounded && dry_weight >= 1 && !lonk_sneak, hx, hz, frame, a);
#if defined(TOTK_GAME_V143)
        step_bow_pitch(ctx);
#endif
        ground = feet;
        /* lost for 3 s (5 m above or below you or 30 m away and not getting anywhere, 60 m away, stuck against something, or
           nothing under him): he's back behind you. Up a staircase or off on a run of his own is fine. */
        float far = hypotf(p[0] - a[0], p[2] - a[2]);
        const char *why = fabsf(feet - p[1]) > 5 && lonk_blocked > 30 ? "height" : (far > 30 && lonk_blocked > 30) || (far > 60 && lonk_kind != LONK_STAY) ? "far" : lonk_no_gain > 240 ? "no way to you" : !strcmp(ground_src, "none") ? "no floor" :
                          stuck_seconds ? "stuck" : !lonk_air && feet < p[1] - 8 && !lonk_you_glide && player_climb > -2 ? "fell below you" : NULL;
        lost = why ? lost + lonk_ticks : 0;
        /* inside something: 5 or more of his body parts in it for half a second, off any wall and out of the water (in a
           rock, his rays don't stop him: he ran about in one for 13 s and jumped 6 m out of its top, seen). Your Link never
           had 5 in for even a third of a second */
        inside_ticks = frame == lonk_parts_frame + 1 && lonk_parts_inside >= 5 && !lonk_climb && !lonk_swim ? inside_ticks + lonk_ticks : 0;   /* (lonk_buried: measured only, not trusted yet: it missed him in the slab, 2026-11-06) */
        if (inside_ticks > 30) { lost = 999; why = "inside something"; inside_ticks = 0; }
        if (lonk_you_moved && far > 10) { lost = 999; why = "you teleported"; }
        if (lonk_you_moved) lonk_you_moved--;
        if (escort) lost=inside_ticks=0;
        if (lost > 180) {
            rival_end();
            lonk_say("[survey] lonk: lost (%s), back behind you\n", why);
            lonk_stat_lost++;
            float at[2];
            spot_near(p, fx, fz, at);
            lonk_reset_motion();
            a[0] = at[0]; a[2] = at[1]; ground = p[1];
        }
    }
#endif
    /* ease toward the new height (no pops when the nearest footstep changes); a teleport snaps */
    if (!feet_mode && !relocated && isfinite(a[1]) && fabsf(ground - a[1]) < 30) ground = a[1] + (ground - a[1]) * 0.15f;

    ctx->ground = ground; ctx->ground_src = ground_src;
}

static void step_pose_and_transform(struct step_ctx *ctx) {
    uint64_t frame = ctx->frame;
    uintptr_t player = ctx->player;
    float *p = ctx->p;
    float fx = ctx->fx, fz = ctx->fz;
    float *a = lonk_anchor;
    float hx = ctx->hx, hz = ctx->hz, ground = ctx->ground;
    const char *ground_src = ctx->ground_src;

    for (unsigned i = 0; i < stalker_count; i++) {
        float y = ground;
#if defined(TOTK_GAME_V143)
        if ((lonk_gait == GAIT_RUN || lonk_gait == GAIT_WALK) && !lonk_air && lonk_body && !lonk_body_emote) {
            float bob_loop = 0;
            read_mem(lonk_body + 0x1e0, &bob_loop, sizeof bob_loop);
            if (isfinite(bob_loop) && bob_loop >= 0 && bob_loop <= 1)
                y += lonk_bob[0] * (lonk_gait == GAIT_WALK ? 0.5f : 1.0f) * (lonk_armed ? 1.25f : 1.0f) * fminf(lonk_speed / LONK_WALK, 1.0f) *
                     -cosf(4 * 3.14159f * (bob_loop - lonk_bob[1]));
        }
#endif
        if (lonk_trace && i == 0 && frame % 3 == 0) {   /* where the game has him (before we move him) vs where we put him */
            float was[3] = {NAN, NAN, NAN};
            read_mem(stalkers[i].actor + ACTOR_POS, was, sizeof was);
            float loop = NAN, w = NAN, p_loop = NAN, p_rate = NAN;
            uint32_t switches = 0;
#if defined(TOTK_GAME_V143)
            if (lonk_body) { read_mem(lonk_body + 0x1e0, &loop, 4); read_mem(lonk_body + 0x184, &w, 4); read_mem(lonk_body + 0xbc, &switches, 4); }
            /* and your own body's Move slot: its rate and loop, to set his walk by yours */
            uintptr_t pas = anim_state(player), ptable = pas ? read_ptr(pas + 0x20) : 0;
            uint32_t pslots = 0;
            if (pas) read_mem(pas + 0x18, &pslots, 4);
            for (uint32_t k = 0; k < pslots && k < 4 && ptable; k++) {
                uintptr_t slot = read_ptr(ptable + k * 0x48);
                char cmd[16] = {0};
                if (slot && read_mem(read_ptr(slot + 0x10), cmd, sizeof cmd - 1) && !strcmp(cmd, "Move")) {
                    read_mem(slot + 0x1e0, &p_loop, 4); read_mem(slot + 0xd0, &p_rate, 4); break;
                }
            }
#endif
            lonk_plat_log("[survey] trace: f=%llu %s gait=%d v=%.2f want=%.2f anchor=%.2f,%.2f,%.2f actor=%.2f,%.2f,%.2f player=%.2f,%.2f,%.2f loop=%.3f rate=%.2f sw=%x w=%.2f air=%d dt=%.1f/%.1f side=%.0f face=%.0f you: v=%.2f loop=%.3f rate=%.2f face=%.0f\n",
                    (unsigned long long)frame, lonk_names[lonk_kind], lonk_gait, lonk_speed, lonk_v, a[0], ground, a[2], was[0], was[1], was[2], p[0], p[1], p[2], loop, lonk_rate,
                    switches >> 16, w, lonk_air, lonk_dt * 1000, lonk_dt_wall * 1000, lonk_buddy_side,
                    atan2f(face[0], face[1]) * 57.3f, player_speed, p_loop, p_rate, atan2f(fx, fz) * 57.3f);   /* faces: degrees, 0 = +z */
        }
#if defined(TOTK_GAME_V143) && !defined(LONK_TARGET_GUEST)
        if (lonk_trace && i == 0) {   /* raw, every frame, to lonk_trace.bin next to the log: his body animation slot and his model */
            static FILE *bin;
            if (!bin) {
                char path[512];
                snprintf(path, sizeof path, "%s/Library/Logs/MacNativeGames/lonk_trace.bin", getenv("HOME") ? getenv("HOME") : "/tmp");
                bin = fopen(path, "wb");
            }
            static const uint32_t w_model[] = {0xf9411408, 0xb4000168, 0xf9400500, 0xb4000100, 0xf9400008};
            uintptr_t (*get_model)(uintptr_t) = (uintptr_t (*)(uintptr_t))game_fn(0xba8854, w_model, 5);
            uintptr_t as = anim_state(stalkers[i].actor), table = as ? read_ptr(as + 0x20) : 0, body = 0;
            uint32_t slots = 0;
            if (as) read_mem(as + 0x18, &slots, 4);
            for (uint32_t k = 0; k < slots && k < 8 && table && !body; k++) {
                uintptr_t slot = read_ptr(table + k * 0x48);
                char cmd[16] = {0};
                if (slot && read_mem(read_ptr(slot + 0x10), cmd, sizeof cmd - 1) && (!strcmp(cmd, "PauseMenuWait") || !strcmp(cmd, "UseItem"))) body = slot;
            }
            uintptr_t model = get_model ? get_model(stalkers[i].actor) : 0;
            struct { uint64_t frame; float anchor[3], actor[3], player[3]; uint8_t slot[0x200], model[0x300]; } rec;
            memset(&rec, 0, sizeof rec);
            rec.frame = frame;
            memcpy(rec.anchor, (float[3]){a[0], ground, a[2]}, 12);
            read_mem(stalkers[i].actor + ACTOR_POS, rec.actor, 12);
            memcpy(rec.player, p, 12);
            if (body) read_mem(body, rec.slot, sizeof rec.slot);
            if (model) read_mem(model, rec.model, sizeof rec.model);
            if (bin) { fwrite(&rec, sizeof rec, 1, bin); fflush(bin); }
        }
#endif
        if (ground_mode == GROUND_PHYSICS) read_mem(stalkers[i].actor + ACTOR_POS + 4, &y, sizeof y);   /* keep its own height */
        /* swimming, tilted head up (about his right side), eased in and out */
        static float tilt;
        GUEST_CACHE(tilt);
        /* (and on a wall, leaning in with it: head forward, so the other way) */
        tilt += ((lonk_swim && lonk_swim_gait == GAIT_SWIM ? lonk_swim_pitch * 0.01745f : 0) - tilt) * ease(0.1f);
        if (lonk_climb || fabsf(climb_tilt) > 0.001f) tilt = -climb_tilt;
        float tc = cosf(tilt - contact.lean), ts = sinf(tilt - contact.lean);
        /* clip cuts onto and off a wall: the climb clips sit in another branch of his tree than the ground ones, so the game
           cuts between them (no blend) and his body jumped on his actor: onto a wall his waist dropped 0.31 m and 0.20 m
           back, every time (16 of 16, `lens.py switches`); off it up to 0.3 m up/forward. On the frame the new clip shows
           (2 after the switch), he's drawn that much the other way, and it eases out in ~0.2 s: no pop. The waist's place
           on his actor in each clip: climbing (-0.06 right, 0.67 up, -0.11 forward), standing (0, 0.98, 0.09); before the
           cut it's read off his drawn body (the frame before, so the old clip's for sure) */
        {
            static int pop_gait = -1, pop_wait, pop_into;
            static uint32_t pop_owner;
            static uintptr_t pop_model;
            static float pop_rel[2][3]; static uint64_t pop_rel_at[2];
#ifdef LONK_TARGET_GUEST
            GUEST_CACHE_VAL(int, pop_gait, -1); GUEST_CACHE(pop_wait); GUEST_CACHE(pop_into);
            GUEST_CACHE(pop_owner);
            GUEST_CACHE(pop_model);
            GUEST_CACHE(pop_rel); GUEST_CACHE(pop_rel_at);
#endif
            float wb[3], ap[3], cl[3]; int from;
            if (pop_owner!=edge.id || pop_rel_at[1]+1!=frame) {
                pop_wait=0;
                pop_gait=-1;
                pop_rel_at[1]=0;
                pop_owner=edge.id;
            }
            if (read_mem(stalkers[i].actor + ACTOR_POS, ap, sizeof ap)) {
                for (int r = 0; r < 3; r++) cl[r] = 10 * floorf(ap[r] / 10);
                if (body_bone(1, 12, cl, frame, wb, &from) && body_models[1][from].changed+1==frame && edge.actor==stalkers[i].actor) {
                    if (pop_model!=body_models[1][from].model) {
                        pop_rel_at[1]=0; pop_wait=0; pop_gait=-1;
                        pop_model=body_models[1][from].model;
                    }
                    memcpy(pop_rel[0], pop_rel[1], sizeof pop_rel[0]); pop_rel_at[0] = pop_rel_at[1];
                    for (int r = 0; r < 3; r++) pop_rel[1][r] = wb[r] - ap[r];
                    pop_rel_at[1] = frame;
                }
            }
            int climbing = lonk_gait == GAIT_CLIMB;
            if (pop_gait >= 0 && (pop_gait == GAIT_CLIMB) != climbing && lonk_pop_frames >= 0) { pop_wait = lonk_pop_frames; pop_into = climbing;   /* (counted from here: measured, +1 was a frame late) */ }
            /* A supported exit already blends the root in the body slot. */
            if (pop_gait==GAIT_CLIMB && !climbing && edge.fading) pop_wait=0;
            pop_gait = lonk_gait;
            const float *pr = pop_rel[0];
            if (pop_wait && !--pop_wait && pop_rel_at[1]==frame && pop_rel_at[0]+1==frame && hypotf(pr[0], pr[2]) < 0.5f && pr[1] > 0.4f && pr[1] < 1.2f) {   /* (a sane read: on his actor, not from before a jump) */
                static const float rel_of[2][3] = {{0, 0.98f, 0.09f}, {-0.06f, 0.67f, -0.11f}};   /* (standing, climbing: right, up, forward) */
                const float *q = rel_of[pop_into];
                float after[3] = {q[0] * hz + q[2] * hx, q[1], -q[0] * hx + q[2] * hz};
                for (int r = 0; r < 3; r++) lonk_pop[r] += pop_rel[0][r] - after[r];
                lonk_say("[survey] lonk: clip cut %s a wall, drawn %+.2f %+.2f %+.2f m off (waist was %+.2f %+.2f %+.2f on him), easing out\n", pop_into ? "onto" : "off", lonk_pop[0], lonk_pop[1], lonk_pop[2], pr[0], pr[1], pr[2]);
            }
            if (fabsf(lonk_pop[0]) + fabsf(lonk_pop[1]) + fabsf(lonk_pop[2]) > 1.0f) lonk_pop[0] = lonk_pop[1] = lonk_pop[2] = 0;   /* (never a big one: a wrong read) */
        }
        float matrix[12] = {hz,  -hx * ts, hx * tc, a[0] + lonk_pop[0],
                            0,   tc,       ts,      y - fik_drop + lonk_pop[1],   /* (lowered on slopes: foot IK) */
                            -hx, -hz * ts, hz * tc, a[2] + lonk_pop[2]};
        if (lonk_gait == GAIT_FLIP) {
            float phase = 0;
            if (lonk_body && read_mem(lonk_body+0x1e0, &phase, 4) && isfinite(phase))
                matrix[7] += flip_offset(dodge_age > .01f ? phase + lonk_dt*1.6f : 0);
        }
        matrix[3] -= hx*contact.back;
        matrix[7] -= contact.drop;
        /* The standing root removes horizontal clip travel (over 3 m on
           Squat_Step_F) but also its vertical motion. Restore the height
           from the legs as the poses blend. Leave the anchor on the floor. */
        static float squat_drop, last_fit, hop_blend;
        GUEST_CACHE(squat_drop); GUEST_CACHE(last_fit); GUEST_CACHE(hop_blend);
        if ((lonk_gait >= GAIT_LOW && lonk_gait <= GAIT_RIGHT) || lonk_gait == GAIT_FLIP_LAND) sneak_release = .32f;
        else sneak_release = fmaxf(0, sneak_release-lonk_dt);
        if (sneak_release > 0 && !lonk_air && !lonk_climb && !lonk_swim) {
            float fit = frame - sneak_fit_frame <= 3 ? sneak_fit :
                        lonk_gait == GAIT_LOW ? .54f : lonk_gait >= GAIT_LOW && lonk_gait <= GAIT_STEP ? .31f : 0;
            float delta = fminf(.055f, fmaxf(-.065f, fit-last_fit));
            last_fit = fit;
            float limit = 4.8f * lonk_dt;
            float next = fmaxf(0, fminf(.55f, fit+delta));
            if (lonk_gait >= GAIT_LOCK && lonk_gait <= GAIT_RIGHT) {
                /* Guard roots already lower the waist (shield about 6 cm,
                   sword and shield 15 cm). Follow the stance, not each
                   passing foot as the legs trade places. */
                float lowered = lonk_twin && lonk_shield ? (lonk_armed ? .15f : .06f) : 0;
                next = squat_drop + ease(.18f)*(fmaxf(0, fit-lowered)-squat_drop);
                limit = 1.35f*lonk_dt;
            } else if (lonk_gait == GAIT_STEP) {
                /* Both toes leave the floor and trade places. Inferring height
                   from the lower one gave him two false peaks on take-off.
                   Use the step's clock and a single rise, float and landing. */
                float phase = 0;
                if (!lonk_body || !read_mem(lonk_body+0x1e0, &phase, 4) || !isfinite(phase) || step_age < .04f)
                    phase = 0;
                next = step_drop(phase);
                limit = 2.55f * lonk_dt;
                hop_blend = .12f;
            } else if (hop_blend > 0) {
                hop_blend -= lonk_dt;
                limit = 1.6f * lonk_dt;
            }
            squat_drop += fminf(limit, fmaxf(-limit, next-squat_drop));
            matrix[7] -= squat_drop * fminf(1, sneak_release/.10f);
        } else squat_drop = last_fit = hop_blend = 0;
        /* The stationary bow root removes stride travel, including the
           rise between footfalls. Follow his ankle separation, not the
           arm clock, which loops independently once the string is taut. */
        static float rise, sway, previous_split;
        static uint64_t split_frame;
        GUEST_CACHE(rise); GUEST_CACHE(sway); GUEST_CACHE(previous_split);
        GUEST_CACHE(split_frame);
        float up_step = 0, side_step = 0;
        if (lonk_gait >= GAIT_BOW_CARRY && lonk_gait <= GAIT_BOW_SHOOT &&
            (bow_legs == GAIT_WALK || bow_legs == GAIT_RUN ||
             (bow_legs >= GAIT_ADVANCE && bow_legs <= GAIT_RIGHT)) && !lonk_air) {
            /* Both ankles share a cell. Subtract in cell-local space to
               preserve the small split even at high world elevations. */
            const float local_origin[3] = {0};
            float l[3], r[3];
            int src;
            if (body_bone(1, 8, local_origin, frame, l, &src) && body_bone(1, 9, local_origin, frame, r, &src)) {
                float split = l[1] - r[1];
                float lead = frame == split_frame + 1 ? fminf(.10f, fmaxf(-.10f, split-previous_split)) : 0;
                previous_split = split;
                split_frame = frame;
                int lateral = bow_legs == GAIT_LEFT || bow_legs == GAIT_RIGHT;
                float phase = fminf(1, fmaxf(-1, (split + lead) / (lateral ? .185f : .405f)));
                float weight = bow_legs == GAIT_WALK ? .45f : 1;
                up_step = weight * (lateral ? .102f - .079f * phase * phase : .089f - .134f * phase * phase);
                side_step = weight * .013f * phase;
            }
        }
        rise += fminf(1.55f*lonk_dt, fmaxf(-1.55f*lonk_dt, up_step-rise));
        sway += (side_step-sway)*ease(.55f);
        matrix[7] += rise;
        matrix[3] += hz*sway;
        matrix[11] -= hx*sway;
        if (sail.bank && lonk_air) sail_roll(matrix,sail.bank);
        for (int r = 0; r < 3; r++) lonk_pop[r] *= 1 - ease(0.2f);
        /* forceSetMatrix's flags: with 0 the game takes every frame as a teleport and resets his cloth, so his ponytail hung
           still (tested: "mine bounces"); with 1 it moves with him. A real jump (over a metre in a frame: popping back
           behind you, a respawn) still goes as a teleport, or his hair would whip across with him. (The menu's own
           set-transform, 0x2ba758, didn't put him where asked: he stood on a boulder metres away.) */
        /* First placement after load or slot replacement sets the baseline. */
        static struct { uint32_t id; float x, z; } placed[STALK_MAX];
#ifdef LONK_TARGET_GUEST
        GUEST_CACHE(placed);
#endif
        int jumped = placed[i].id && placed[i].id == stalker_id[i] &&
                     hypotf(a[0] - placed[i].x, a[2] - placed[i].z) > 1.0f;
        placed[i].id = stalker_id[i];
        placed[i].x = a[0]; placed[i].z = a[2];
        if (jumped) lonk_teleports++;
        survey_force((void *)stalkers[i].actor, matrix, jumped ? 0 : 1);
    }
    a[1] = ground;
    if (frame % 60 == 0) {
        float rh = NAN, th = NAN;
#if defined(TOTK_GAME_V143)
        ray_height(a[0], a[2], p[1] + 10, p[1] - 50, &rh); terrain_height(a[0], a[2], p[1] + 2, &th);
#endif
        lonk_say("[survey] lonk: frame=%llu %s ground=%s (%s) dist=%.2f y=%.2f player_y=%.2f ray=%.2f terrain=%.2f at %.2f,%.2f brain=%d\n",
                (unsigned long long)frame, lonk_names[lonk_kind], ground_names[ground_mode], ground_src, hypotf(p[0] - a[0], p[2] - a[2]), ground,
                p[1], rh, th, a[0], a[2], !!lonk_brain);
    }
}

static void lonk_step(uint64_t frame, uintptr_t player) {
    struct step_ctx ctx;
    ctx.frame = frame;
    ctx.player = player;
    if (!step_clock_and_player(&ctx)) return;
    if (!step_ride_and_surf(&ctx)) return;
    step_choose_target(&ctx);
    step_player_actions(&ctx);
    step_world_life_and_soul(&ctx);
    step_duel_contact(&ctx);
    step_steer(&ctx);
    step_gait_and_facing(&ctx);
    step_climb(&ctx);
    step_water_and_ground(&ctx);
    step_pose_and_transform(&ctx);
}

#if defined(TOTK_GAME_V143)
/* Board motion uses the same world casts as walking. Keep the last tangent
   across a crest, then reacquire the floor only on a descending crossing. */
static int board_floor(const float *a, float *h, float *n) {
    float from[]={a[0],a[1]+.65f,a[2]}, to[]={a[0],a[1]-3,a[2]}, hit[3];
    if (!ray_cast(from,to,hit,n)) return 0;
    *h=hit[1];
    return 1;
}
static int board_move(struct surf_state *s,float *a,float dt,float turn) {
    int steps=(int)ceilf(dt*100);
    if (steps<=0) return 0;
    float d=dt/steps;
    int event=0;
    for (int j=0;j<steps;j++) {
        float *v=s->v,*n=s->up;
        if (!s->airborne) {
            float dot=v[0]*n[0]+v[1]*n[1]+v[2]*n[2];
            for (int k=0;k<3;k++) v[k]+=(28.5f*d*n[1]-dot)*n[k];
            v[1]-=28.5f*d;
            float speed=hypotf(hypotf(v[0],v[2]),v[1]);
            float scale=fminf(24,fmaxf(0,speed-d*(1+.025f*speed*speed)))/fmaxf(speed,.001f);
            float c=cosf(turn*d),b=sinf(turn*d),x=v[0];
            v[0]=scale*(x*c+v[2]*b);
            v[2]=scale*(v[2]*c-x*b);
            v[1]*=scale;
        } else v[1]-=29*d;
        float q[]={a[0]+d*v[0],a[1]+d*v[1],a[2]+d*v[2]}, hit[3], normal[3], h, water;
        for (int k=0;k<2;k++) {
            float from[]={a[0],a[1]+.48f+.8f*k,a[2]},to[]={q[0],q[1]+.48f+.8f*k,q[2]};
            if (ray_cast(from,to,hit,normal)) return BOARD_HIT;
        }
        float probe[]={q[0],a[1],q[2]};
        int found=board_floor(probe,&h,normal);
        if (water_surface(q[0],q[2],a[1]+.6f,q[1]-1,&water) && water>q[1]-.05f && (!found || water>h+.1f)) return -1;
        if (found && (!s->airborne || (v[1]<=0 && q[1]<=h))) {
            float rise=h-q[1];
            if (normal[1]<.55f || rise>.41f) return BOARD_HIT;
            if (rise>.14f && !s->airborne) {
                s->airborne=1;
                v[1]=4.2f;
                return BOARD_JUMP;
            }
            if (rise<-.09f || (!s->airborne && v[0]*normal[0]+v[1]*normal[1]+v[2]*normal[2]>2))
                s->airborne=1;
            else {
                int landed=s->airborne;
                s->airborne=0;
                memcpy(n,normal,3*sizeof(float));
                q[1]=h;
                if (landed) event=BOARD_LAND;
            }
        } else s->airborne=1;
        memcpy(a,q,sizeof q);
    }
    return event;
}
static int board_owned(const struct surf_state *s,uintptr_t owner,uintptr_t shield,uintptr_t player_shield) {
    return owner && shield && player_shield && shield!=player_shield &&
           (!s->pose || (s->owner==owner && s->shield==shield));
}
static int board_command(const char *all) {
    int cmd=0;
    for (int i=0;i<4 && all;i++) {
        if ((!cmd || cmd==BOARD_LOOP) && (slot_is(all,"SurfingOn") || slot_is(all,"SurfingOnFall"))) cmd=BOARD_ON;
        if ((!cmd || cmd==BOARD_LOOP) && slot_is(all,"SurfingSlide")) cmd=BOARD_GO;
        if (slot_is(all,"SurfingJump")) cmd=BOARD_JUMP;
        if (slot_is(all,"CutShieldRide")) cmd=BOARD_SPIN;
        if (!cmd && (slot_is(all,"SurfingAir") || slot_is(all,"SurfingLand"))) cmd=BOARD_LOOP;
        if (slot_is(all,"SurfingOff") || slot_is(all,"SurfingNG")) cmd=BOARD_OFF;
        if (slot_is(all,"SurfingStagger") || slot_is(all,"SurfingSlippingDown") ||
            slot_is(all,"SurfingGroundStagger")) cmd=BOARD_HIT;
        if (cmd==BOARD_HIT || cmd==BOARD_OFF) break;
        all=strchr(all,'|');
        if (all) all++;
    }
    return cmd;
}
static void board_pace(struct surf_state *s,float lead,float link_speed,float dt) {
    float sp=hypotf(hypotf(s->v[0],s->v[2]),s->v[1]);
    if (s->forced || s->airborne || sp<=.5f || fabsf(lead)<=1) return;
    float next;
    if (lead>1) {
        float cap=fminf(24,fmaxf(10,link_speed+4));
        if (sp>=cap || (s->up[1]>=.996f && sp>=fminf(18,link_speed+3))) return;
        next=fminf(cap,sp+dt*fminf(12,(lead-1)*2.2f));
    } else next=fmaxf(0,sp+dt*fmaxf(-10,(lead+1)*2.5f));
    for (int k=0;k<3;k++) s->v[k]*=next/sp;
}
static int board_step(uint64_t frame,uintptr_t player,const char *all,const float *p,float fx,float fz,
                      float link_speed,int cancel) {
    int request=surf.request;
    surf.request=0;
    int cmd=board_command(all);
    if (!cmd && !surf.pose) surf.blocked=0;
    int air_entry=cmd==BOARD_ON && lonk_air && !lonk_dive && !lonk_swim && !lonk_climb &&
                  (dodge==GAIT_HOP_F || dodge==GAIT_HOP_L || dodge==GAIT_HOP_R || (!lonk_falling && vy>0));
    if (!surf.pose && request<=0 && ((cmd!=BOARD_GO && cmd!=BOARD_ON) || surf.blocked ||
        (lonk_air && !air_entry))) return 0;
    float *a=lonk_anchor;
    uintptr_t him=0;
    for (unsigned i=0;i<stalker_count;i++) if (is_lonk_name(stalkers[i].name)) him=stalkers[i].actor;
    uintptr_t eu=him?pouch_eu(him):0,pe=pouch_eu(player);
    uintptr_t shield=eu?eu_link_actor(eu,4):0;
    int manual_stop=request<0 && surf.pose && !surf.airborne;
    if (manual_stop) {
        surf.forced=0;
        cmd=BOARD_OFF;
        request=0;
    }
    uintptr_t yours=pe?eu_link_actor(pe,4):0;
    uint32_t owner_id=him?fuse_key(him+0x390):0, shield_id=shield?fuse_key(shield+0x390):0;
    uint32_t player_id=yours?fuse_key(yours+0x390):0;
    float dist=hypotf(a[0]-p[0],a[2]-p[2]);
    surf.absent=twin_absent(4) || twin_items[2].waiting ? surf.absent+lonk_dt : 0;
    if (request<0 || cancel || (surf.pose && surf.blocked) || him==player || eu==pe || !isfinite(a[1]) || !lonk_twin || !survey_force || lonk_kind!=LONK_BUDDY ||
        lonk_swim || lonk_climb || (!surf.pose && !air_entry && lonk_air) || lonk_pose>=0 || !pe ||
        !board_owned(&surf,him,shield,yours) || !twin_usable(eu,pe,2) || !owner_id || !shield_id || !player_id ||
        (surf.pose && (surf.owner_id!=owner_id || surf.shield_id!=shield_id || surf.player_id!=player_id)) ||
        surf.absent>(surf.pose?.85f:0) || coop_active || dist>50) goto stop;
    if (!surf.pose || request>0) {
        float h,n[3];
        int entry=cmd==BOARD_ON && !request && !low_roof(a,2.85f);
        if ((air_entry && !entry) || !board_floor(a,&h,n) || n[1]<.55f ||
            fabsf(a[1]-h)>(air_entry?1.8f:.6f)) goto stop;
        if (!air_entry) a[1]=h;
        float speed=request>=BOARD_ON?0:request?4.f:fminf(20,fmaxf(entry?7.5f:7,fmaxf(lonk_v,lonk_pace)));
        float vy0=!entry?0:!air_entry?7.8f:vy>3?fmaxf(vy,7.8f):vy;
        int start=request>=BOARD_ON?request:cmd==BOARD_ON || request?(lonk_v<.1f?BOARD_ON:BOARD_MOVING):BOARD_GO;
        surf=(struct surf_state){.pose=start,.forced=request,.entry=entry,.airborne=entry,
            .owner=him,.shield=shield,.owner_id=owner_id,.shield_id=shield_id,.player_id=player_id,
            .yaw=atan2f(fx,fz),.up={n[0],n[1],n[2]},.plane={n[0],n[1],n[2]},
            .v={fx*speed,vy0,fz*speed},.writes=fik_writes,.gap=NAN};
        if (entry) { lonk_air=dodge=0; arc.gravity=0; }
        lonk_emote_left=0;
        lonk_jump=0;
        contact=drawn_contact=(struct contact_pose){0};
    }
    float dt=lonk_dt;
    surf.time+=dt;
    surf.age+=dt;
    surf.missing=cmd?0:surf.missing+dt;
    int pose=surf.pose;
    surf.off_wait=cmd==BOARD_OFF ? surf.off_wait+dt : 0;
    if (pose==BOARD_OFF && cmd && cmd!=BOARD_OFF && cmd!=BOARD_HIT && surf.previous!=cmd) {
        pose=BOARD_GO;
        surf.stall=0;
    }
    if (surf.forced>=BOARD_ON) {
        if (surf.time>45) { surf.forced=0; pose=BOARD_OFF; }
    } else if (pose==BOARD_OFF || pose==BOARD_HIT) {
        if (surf.age>=(pose==BOARD_OFF?.39f:.65f)) goto stop;
        if (pose==BOARD_OFF) {
            float sp=hypotf(hypotf(surf.v[0],surf.v[2]),surf.v[1]);
            float scale=fmaxf(0,sp-4*dt)/fmaxf(sp,.001f);
            for (int k=0;k<3;k++) surf.v[k]*=scale;
            int event=board_move(&surf,a,dt,0);
            if (event<0) goto stop;
            if (event==BOARD_HIT) pose=BOARD_HIT;
        }
    } else {
        float dx=p[0]+fx+fz*2.4f*lonk_buddy_side-a[0],dz=p[2]+fz-fx*2.4f*lonk_buddy_side-a[2];
        float lead=dx*fx+dz*fz;
        board_pace(&surf,lead,link_speed,dt);
        /* Keep a forward steering target when level with or ahead of Link. */
        dx+=fx*fmaxf(0,4-lead);
        dz+=fz*fmaxf(0,4-lead);
        float turn=surf.forced?0:remainderf(atan2f(dx,dz)-surf.yaw,6.2831853f);
        turn=fmaxf(-1.7f,fminf(1.7f,turn*2));
        surf.lean+=(turn-surf.lean)*fminf(1,dt*7);
        int launch=cmd==BOARD_JUMP && cmd!=surf.previous && !surf.airborne;
        if (launch) {
            surf.v[1]=7.8f;
            surf.airborne=1;
            pose=BOARD_JUMP;
        }
        int event=board_move(&surf,a,dt,turn);
        float speed=hypotf(surf.v[0],surf.v[2]);
        if (speed>.1f) surf.yaw=atan2f(surf.v[0],surf.v[2]);
        surf.stall=speed<1?surf.stall+dt:0;
        if (event<0 || a[1]<p[1]-20) goto stop;
        if (event==BOARD_HIT || (!surf.forced && cmd==BOARD_HIT)) pose=BOARD_HIT;
        else if ((surf.stall>.6f && pose!=BOARD_ON && pose!=BOARD_MOVING) ||
                 (surf.forced ? surf.time>5 : manual_stop ||
                  (cmd==BOARD_OFF && (link_speed<3 || speed<5 || surf.up[1]>=.985f || surf.off_wait>=.35f)) ||
                  surf.missing>(speed>6.5f && surf.up[1]<.97f && dist<18?1.10f:.85f))) pose=BOARD_OFF;
        else if (event) pose=event;
        else if (cmd==BOARD_SPIN && surf.previous!=cmd) pose=BOARD_SPIN;
        else if (pose==surf.pose && surf.age>=(pose==BOARD_ON || pose==BOARD_MOVING?.45f:pose==BOARD_SPIN?1.7f:
                 pose==BOARD_JUMP?.32f:pose==BOARD_LAND?.35f:pose==BOARD_FALL?.3f:.1f)) {
            if (surf.airborne) pose=pose==BOARD_LOOP || pose==BOARD_FALL?BOARD_LOOP:BOARD_FALL;
            else if (!surf.forced && lead<-1) pose=BOARD_BRAKE;
            else {
                float threshold=pose==BOARD_LEFT || pose==BOARD_RIGHT?.40f:.65f;
                if (fabsf(surf.lean)>threshold) pose=surf.lean>0?BOARD_RIGHT:BOARD_LEFT;
                else pose=speed>(pose==BOARD_GO?2.8f:3.2f)?BOARD_GO:BOARD_WAIT;
            }
        }
        sound_board(frame,pose,launch,event,speed);
    }
    if (surf.airborne && (pose==BOARD_OFF || pose==BOARD_HIT)) goto stop;
    if (pose!=BOARD_ON && pose!=BOARD_MOVING) surf.entry=0;
    surf.previous=cmd;
    if (pose!=surf.pose) surf.age=0;
    surf.pose=pose;
    pouch_gait(GAIT_SURF,0,frame);
    /* Smooth the support frame independently of collision impulses. */
    float *n=surf.plane;
    for (int k=0;k<3;k++) n[k]+=(surf.up[k]-n[k])*fminf(1,dt*12);
    float mag=hypotf(n[1],hypotf(n[0],n[2]));
    for (int k=0;k<3;k++) n[k]/=mag;
    float x=sinf(surf.yaw),z=cosf(surf.yaw);
    float y=-(x*n[0]+z*n[2])/n[1],len=hypotf(1,y);
    x/=len; y/=len; z/=len;
    /* The stock extreme curves expect the rider rolled around his
       direction of travel. Bring the soles back over the running edge. */
    float tilt=pose==BOARD_RIGHT?.54f:pose==BOARD_LEFT?-.48f:0;
    surf.roll+=(tilt-surf.roll)*fminf(1,dt*16);
    float lift=(.12f+.16f*fabsf(surf.roll))*fminf(1,surf.time/.24f);
    /* The OFF clip begins crouched, 23 cm lower than Wait. Its first
       sample is visible two updates after the selector switch. */
    if (pose==BOARD_OFF) {
        lift*=fmaxf(0,1-surf.age/.39f);
        if (surf.age>0) lift+=.14f*fmaxf(0,1-(surf.age-dt)/.16f);
    }
    float mat[]={n[1]*z-n[2]*y,n[0],x,a[0], n[2]*x-n[0]*z,n[1],y,a[1]+lift, n[0]*y-n[1]*x,n[2],z,a[2]};
    float c=cosf(surf.roll),b=sinf(surf.roll);
    for (int k=0;k<3;k++) {
        float r=mat[4*k];
        mat[4*k]=c*r+b*n[k];
        mat[4*k+1]=c*n[k]-b*r;
    }
    survey_force((void *)him,mat,1);
    return 1;
stop:
    if (surf.pose && surf.airborne && !cancel) {
        lonk_air=1; vy=surf.v[1]; lonk_air_vel[0]=surf.v[0]; lonk_air_vel[1]=surf.v[2];
    }
    int dismount=surf.pose && !cancel && !lonk_air;
    float exit_v=hypotf(surf.v[0],surf.v[2]);
    if (dismount) lonk_v=fminf(LONK_SPRINT,exit_v);
    surf=(struct surf_state){.blocked=!!cmd,.restore=!!surf.pose,.recover=dismount && exit_v<3?.25f:0};
    return 0;
}
#endif

/* The photo reaction and duel camera share the recorder's camera lookup. */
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
        if (actor_name_at(nd - 0x390, nm) && !strcmp(nm, "PlayerCamera")) { obs_cam_actor = nd - 0x390; obs_cam_vt = 0; lonk_plat_log("[obs] camera: PlayerCamera %#llx\n", (unsigned long long)obs_cam_actor); return; }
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
