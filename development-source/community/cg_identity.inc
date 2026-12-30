/* Nameplates read authoritative player visibility and use the shared profile painter. */
#include "profile_card.h"
#include "avatar_thumbnail.h"
#include "st_rich_type.h"
#include "qcommon/st_utf8.h"
#include "nameplate_draw.h"
static int STCardSetting(const char *name,int absent){
    char value[16];trap->Cvar_VariableStringBuffer(name,value,sizeof(value));return *value?atoi(value):absent;
}
static int STCardData(int slot,stProfileCard *card,char face[ST_FACE_CHARS]){
    const char *info=CG_ConfigString(CS_PLAYERS+slot);
    const char *wire=Info_ValueForKey(info,"stpc");
    face[0]=0;
    if(STCardRead(wire,card)){
        const char *f=Info_ValueForKey(info,"stpa");if(strlen(f)==ST_FACE_CHARS-1)Q_strncpyz(face,f,ST_FACE_CHARS);return 1;
    }
    /* Same-server presence from the engine is bound to the current configstring name. */
    {
        char bound[MAX_NETNAME],peer[ST_CARD_WIRE];
        trap->Cvar_VariableStringBuffer(va("st_peerName%d",slot),bound,sizeof(bound));
        if(!*bound||strcmp(bound,Info_ValueForKey(info,"n")))return 0;
        trap->Cvar_VariableStringBuffer(va("st_peerCard%d",slot),peer,sizeof(peer));
        if(!STCardRead(peer,card))return 0;
        trap->Cvar_VariableStringBuffer(va("st_peerFace%d",slot),face,ST_FACE_CHARS);return 1;
    }
}

typedef struct { char wire[ST_FACE_CHARS]; unsigned char pixels[768]; int valid; } stPlateFace;
static stPlateFace stPlateFaces[MAX_CLIENTS];
static int STCardRay(const vec3_t point){
    trace_t tr;
    CG_Trace(&tr,cg.refdef.vieworg,NULL,NULL,point,cg.snap->ps.clientNum,CONTENTS_OPAQUE);
    return !tr.startsolid&&!tr.allsolid&&tr.fraction>=1.f;
}
static int STCardAnchor(int slot,const int *v,float *x,float *y,float *distance){
    centity_t *ent=&cg_entities[slot];entityState_t *s=&ent->currentState;clientInfo_t *ci=&cgs.clientinfo[slot];
    float bodyScale,eyeHeight;vec3_t head,delta;mdxaBone_t matrix;
    if(slot==cg.snap->ps.clientNum||!ent->currentValid||!ci->infoValid||ci->team==TEAM_SPECTATOR||
       s->eType!=ET_PLAYER||s->number!=slot||(s->eFlags&(EF_DEAD|EF_NODRAW))||(s->powerups&(1<<PW_CLOAKED)))return 0;
#ifdef ST_CARD_DUEL_FILTER
    if(CG_DuelHideEntity(s))return 0;
#endif
    if(cg.snap->ps.duelInProgress&&cg.snap->ps.duelIndex!=slot)return 0;
    if(CG_IsMindTricked(s->trickedentindex,s->trickedentindex2,s->trickedentindex3,s->trickedentindex4,cg.snap->ps.clientNum))return 0;
    VectorSubtract(ent->lerpOrigin,cg.refdef.vieworg,delta);*distance=VectorLength(delta);
    if(*distance>=v[STP_RANGE]||DotProduct(delta,cg.refdef.viewaxis[0])<=0)return 0;
    bodyScale=ent->modelScale[2]>0?ent->modelScale[2]:1.f;
    /* Players may stand, crouch or wear a differently proportioned skeleton. The
       collision snapshot also carries a bounding-box top when a head bolt is absent. */
    eyeHeight=s->solid && s->solid!=SOLID_BMODEL ? (float)((s->solid>>16)&255)-32.f : DEFAULT_MAXS_2;
    if(eyeHeight<4||eyeHeight>160)eyeHeight=DEFAULT_MAXS_2;
    VectorCopy(ent->lerpOrigin,head);head[2]+=eyeHeight*bodyScale;
    if(ent->ghoul2&&ci->bolt_head>=0&&trap->G2API_GetBoltMatrix(ent->ghoul2,0,ci->bolt_head,&matrix,ent->turAngles,ent->lerpOrigin,cg.time,cgs.gameModels,ent->modelScale)){
        vec3_t bolt;BG_GiveMeVectorFromMatrix(&matrix,ORIGIN,bolt);
        if(fabsf(bolt[2]-ent->lerpOrigin[2])<160*bodyScale && fabsf(bolt[0]-ent->lerpOrigin[0])<56*bodyScale && fabsf(bolt[1]-ent->lerpOrigin[1])<56*bodyScale)
            VectorCopy(bolt,head);
    }
    if((CG_PointContents(head,0)&CONTENTS_FOG)||!STCardRay(head))return 0;
    if(!CG_WorldCoordToScreenCoordFloat(head,x,y))return 0;
    // The head follows the animated skeleton. Keep the gap legible even when the
    // camera is inches from the character and a world-unit offset would blow up.
    *y-=(float)v[STP_OFFSET];
    return *x>0&&*x<640&&*y>3&&*y<480;
}
static int STDrawIdentity(void){
    int i,v[STP_COUNT],target;float aspect;
    const char *restriction;
    if(!cg.snap)return 1;
    STPlateValues(v);
    if(!cg_drawCrosshairNames.integer||cg.showScores||!v[STP_MODE])return 1;
    restriction=Info_ValueForKey(CG_ConfigString(CS_SERVERINFO),"sv_allowNameplates");
    if(*restriction&&!atoi(restriction))return 1;
    if(STCardSetting("st_streamerMode",0) && (!STCardSetting("st_streamerPlayerNames",1)||cg.snap->ps.persistant[PERS_TEAM]==TEAM_SPECTATOR))return 1;
    /* Classic identification uses the engine's own timing, colors and team rules. */
    if(!v[STP_STYLE] && v[STP_MODE]==2)return 0;
    aspect=cgs.screenXScale>0?cgs.screenYScale/cgs.screenXScale:1.f;
    target=cg.crosshairClientTime==cg.time?cg.crosshairClientNum:-1;
    for(i=0;i<cgs.maxclients&&i<MAX_CLIENTS;i++){
        float x,y,d,ratio=1.f,fade=1.f;stProfileCard card={0};char face[ST_FACE_CHARS];
        stPlateFace *cache=&stPlateFaces[i];clientInfo_t *ci=&cgs.clientinfo[i];qhandle_t portrait=0;
        if((v[STP_MODE]==2&&i!=target)||!STCardAnchor(i,v,&x,&y,&d))continue;
        ratio=STPlateDistanceScale(v,d);fade=STPlateDistanceAlpha(v,d);
        STCardData(i,&card,face);
        if(strcmp(cache->wire,face)){Q_strncpyz(cache->wire,face,sizeof(cache->wire));cache->valid=STFaceDecode(face,cache->pixels);}
        if(ci->botSkill>=0&&!cache->valid)portrait=ci->modelIcon;
        STPlatePaint(x,y,23.f*ratio,aspect,195.f*aspect,fade,v,ci->name,portrait,cache->valid?cache->pixels:NULL,card.badge,card.rgb,
                     STPlateTeamColor(cgs.gametype,ci->team));
    }
    return 1;
}
