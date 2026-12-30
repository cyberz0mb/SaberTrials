#include "st_body_draw.inc"

// Limited independently of the server's entity count.
static stBody_t stBodies[24];
static unsigned stBodySerial;

static int ST_BodyVariable(const char *name,int fallback) {
    char value[32]; trap->Cvar_VariableStringBuffer(name,value,sizeof(value));
    return value[0]?atoi(value):fallback;
}
static stBodyOptions_t ST_BodySettings(void) {
    stBodyOptions_t o;
#define ST_READ(field,name,def,low,high) o.field=(int)ST_BodyBound((float)name.integer,low,high);
    ST_BODY_CONTROLS(ST_READ)
#undef ST_READ
    return o;
}
static qboolean ST_BodyVisible(const centity_t *cent,const refEntity_t *ent) {
    const entityState_t *state=&cent->currentState;
    if (!cg.snap || !ent->ghoul2 || state->eFlags&EF_NODRAW ||
        state->powerups&(1<<PW_CLOAKED) || ent->renderfx&(RF_FIRST_PERSON|RF_SHADOW_ONLY|RF_DEPTHHACK)) return qfalse;
    if ((ent->renderfx&RF_THIRD_PERSON) && !cg.renderingThirdPerson) return qfalse;
    return !CG_IsMindTricked(state->trickedentindex,state->trickedentindex2,state->trickedentindex3,
                             state->trickedentindex4,cg.snap->ps.clientNum);
}
static qboolean ST_BodyLineOfSight(const vec3_t point,int id) {
    trace_t tr;
    CG_Trace(&tr,cg.refdef.vieworg,NULL,NULL,point,id,CONTENTS_SOLID|CONTENTS_TERRAIN);
    return tr.fraction>=.999f && !tr.allsolid;
}
static qboolean ST_EnhancedBody(centity_t *cent,refEntity_t *ent,int start,int normalFade) {
    if (st_disintegrateStyle.integer<=0 || !ST_BodyVisible(cent,ent)) return qfalse;
    stBodyOptions_t o=ST_BodySettings();
    int id=cent->currentState.number;
    stBody_t *s=&stBodies[0];
    for (int k=0;k<(int)ARRAY_LEN(stBodies);++k) {
        stBody_t *b=&stBodies[k];
        if (b->model==ent->ghoul2 && b->id==id && b->start==start) { s=b; break; }
        if (!b->model || b->lastDraw<s->lastDraw) s=b;
    }
    if (s->model!=ent->ghoul2 || s->id!=id || s->start!=start || cg.time<s->lastDraw)
        ST_BodyStart(s,ent->ghoul2,id,start,o.Style,++stBodySerial);
    if (o.Style!=10) s->style=o.Style;
    const float dist=DistanceSquared(cg.refdef.vieworg,ent->origin);
    int budget=ST_BodyVariable("st_wxBudget",100);
    if (dist>720.f*720.f) budget/=2;
    if (dist>1700.f*1700.f) budget=0;
    vec3_t wind={0,0,0}, illumination={1,1,1};
    const int api=ST_BodyVariable("st_bodySurfaceAPI",0);
    if (!ST_BodyLineOfSight(ent->origin,id)) {
        // The native skin still receives ordinary renderer depth testing.
        // Secondary lights and fragments cannot disclose an occluded actor.
        o.Density=o.Lights=0; s->count=s->next=0;
    }
    if (o.Environment && o.Density && budget) {
        const float direction=DEG2RAD(ST_BodyVariable("st_wxWindDirection",0));
        const float speed=.17f*ST_BodyVariable("st_wxWind",0);
        vec3_t ambient,directed,normal;
        wind[0]=cosf(direction)*speed; wind[1]=sinf(direction)*speed;
        if (trap->R_LightForPoint(ent->origin,ambient,directed,normal))
            for (int ch=0;ch<3;++ch) illumination[ch]=(ambient[ch]+.45f*directed[ch])/150.f;
    }
    ST_BodyRender(s,&o,ent,cg.time,normalFade,budget,api,wind,illumination,cg.refdef.viewaxis[1],cg.refdef.viewaxis[2]);
    return qtrue;
}

void ST_FinishBodyParticles(void) {
    if (st_disintegrateStyle.integer<=0 || !cg.snap || cg.snap->ps.duelInProgress) return;
    stBodyOptions_t o=ST_BodySettings();
    for (int k=0;k<(int)ARRAY_LEN(stBodies);++k) {
        stBody_t *s=&stBodies[k];
        if (!s->model || !s->count || s->lastDraw==cg.time) continue;
        if (cg.time<s->lastDraw || cg.time-s->lastDraw>1500) {s->model=NULL; continue;}
        // Only previously emitted, world-fixed pieces may outlive their model.
        // Never sample a removed entity or a newly reused entity slot.
        if (s->id<0 || s->id>=MAX_GENTITIES) continue;
        const centity_t *cent=&cg_entities[s->id];
        if (cent->currentValid && ((cent->currentState.eFlags&EF_NODRAW) ||
            (cent->currentState.powerups&(1<<PW_CLOAKED)) ||
            CG_IsMindTricked(cent->currentState.trickedentindex,cent->currentState.trickedentindex2,
                cent->currentState.trickedentindex3,cent->currentState.trickedentindex4,cg.snap->ps.clientNum))) continue;
        if (!ST_BodyLineOfSight(s->parts[(s->next+ST_BODY_FRAGMENTS-1)%ST_BODY_FRAGMENTS].base,s->id)) continue;
        ST_BodyFragments(s,&o,cg.time,cg.refdef.viewaxis[1],cg.refdef.viewaxis[2]);
    }
}
void ST_ClearBodyParticles(void) { memset(stBodies,0,sizeof(stBodies)); stBodySerial=0; }
