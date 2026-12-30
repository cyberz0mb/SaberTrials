// Cosmetic only. The caller validates the local owner and visible blade.
#include "st_element_impact.h"

static stImpactPool_t stImpactPool;
static vec3_t stBladeRGB[2*MAX_BLADES];
static int stBladeSeen[2*MAX_BLADES];

static void CG_ST_ReadLook(stBladeLook_t *result) {
    stBladeLook_t look;
#define STB_SAVED(field,name,def,lo,hi) look.p##field=name.integer;
    ST_TRAIL_CONTROLS(STB_SAVED)
#undef STB_SAVED
    if (trap->Key_GetCatcher() & KEYCATCH_UI) {
        char draft[256];
        trap->Cvar_VariableStringBuffer("st_trailPreview",draft,sizeof(draft));
        char *cursor=draft;
#define STB_DRAFT(field,name,def,lo,hi) if (*cursor) { \
        char *end; long v=strtol(cursor,&end,10); \
        if (end!=cursor) {look.p##field=(int)STB_Clamp((float)v,lo,hi);cursor=end;} }
        ST_TRAIL_CONTROLS(STB_DRAFT)
#undef STB_DRAFT
    }
    *result=look;
}

static qhandle_t CG_ST_Material(void) {
    qhandle_t shader=trap->R_RegisterShaderNoMip("gfx/st_crystals/rgbGlow");
    return shader?shader:trap->R_RegisterShaderNoMip("gfx/effects/whiteGlow");
}

static int CG_ST_Hitting(int owner) {
    return cg.snap && owner>=0 && owner<MAX_CLIENTS && owner==cg.clientNum &&
        !cg.demoPlayback && !(cg.snap->ps.pm_flags & PMF_FOLLOW) &&
        cg.snap->ps.persistant[PERS_TEAM]!=TEAM_SPECTATOR &&
        ST_TrailMode(ST_FX_LOCAL_SABER_TRAIL,st_trailMode.integer,cg_saberTrail.integer)!=0;
}

void CG_ST_ClearImpacts(void) {
    memset(&stImpactPool,0,sizeof(stImpactPool));
    memset(stBladeSeen,0,sizeof(stBladeSeen));
}

// Called only inside the stock world contact check. Water replaces just the
// cosmetic hot sparks and scorch mark, preserving the original contact sounds.
static int CG_ST_WallImpact(int id,const vec3_t point,const vec3_t normal,const vec3_t rgb) {
    if (!CG_ST_Hitting(cg.clientNum)) return 0;
    stBladeLook_t look;
    CG_ST_ReadLook(&look);
    if (!STI_Enabled(&look) || !CG_ST_Material()) return 0;
    STI_Push(&stImpactPool,cg.time,id,0,point,normal,rgb,&look);
    return look.pStyle==ST_STYLE_WATER;
}

void CG_ST_PlayerImpact(const entityState_t *event) {
    if (!CG_ST_Hitting(event->otherEntityNum2) || event->weapon<0 || event->weapon>=2 ||
        event->legsAnim<0 || event->legsAnim>=MAX_BLADES) return;
    const int id=event->weapon*MAX_BLADES+event->legsAnim;
    // Ignore anonymous/late effects unless this client's blade was just visible.
    if (!stBladeSeen[id] || cg.time<stBladeSeen[id] || cg.time-stBladeSeen[id]>300) return;
    stBladeLook_t look;
    CG_ST_ReadLook(&look);
    STI_Push(&stImpactPool,cg.time,id,1,event->origin,event->angles,stBladeRGB[id],&look);
}

void CG_ST_DrawImpacts(void) {
    if (cg.time<stImpactPool.lastTime || !CG_ST_Hitting(cg.clientNum)) {
        if (stImpactPool.lastTime) CG_ST_ClearImpacts();
        return;
    }
    if (!stImpactPool.lastTime || cg.time-stImpactPool.lastTime>=465) return;
    stBladeLook_t look;
    CG_ST_ReadLook(&look);
    qhandle_t material=0;
    int remaining=112;
    // New impacts have priority while older rings and spray dissipate.
    for(int i=0;i<STI_POOL && remaining>0;++i) {
        stImpact_t *hit=&stImpactPool.hits[(stImpactPool.head+STI_POOL-1-i)%STI_POOL];
        if (!hit->life) continue;
        if (hit->style!=look.pStyle || !STI_Enabled(&look)) {hit->life=0;continue;}
        stImpactDraw_t draw;
        STI_Build(&draw,hit,cg.time,cg.refdef.vieworg,cg.refdef.viewaxis[1],cg.refdef.viewaxis[2]);
        if (!draw.count) continue;
        if (!material) material=CG_ST_Material();
        if (!material) return;
        if (draw.count>remaining) draw.count=remaining;
        trap->R_AddPolysToScene(material,4,draw.verts,draw.count);
        remaining-=draw.count;
    }
}


static void CG_PersonalBladeFx(const vec3_t org, const vec3_t dir, float length,
    float maxLength, float radius, const vec3_t rgb, int seed, float motion, int contact, int glow)
{
    static int previousTime, remaining;
    if (previousTime != cg.time) {
        previousTime=cg.time;
        remaining=2*STB_MAX_QUADS;
    }
    if (remaining<=0 || glow<=0 || length<.5f) return;
    stBladeLook_t look;
    CG_ST_ReadLook(&look);
    if (!STB_Active(look.pStyle)) return;
    qhandle_t material=CG_ST_Material();
    if (!material) return;
    stBladeBatch_t batch;
    STB_Build(&batch,&look,org,dir,cg.refdef.vieworg,rgb,length,maxLength,radius,
        cg.time,seed,motion,contact,glow);
    if (batch.count>remaining) batch.count=remaining;
    if (batch.count) {
        trap->R_AddPolysToScene(material,4,batch.verts,batch.count);
        remaining-=batch.count;
    }
}
