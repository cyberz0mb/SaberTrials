#include "st_status.h"
static qhandle_t stStatusJedi, stStatusSith, stStatusGlyphs, stStatusEnergy;
static int stStatusFrame, stLocalActivity, stClassicStatus;
static int ST_StatusCvar(const char *name) {
    char value[16];
    trap->Cvar_VariableStringBuffer(name,value,sizeof(value));
    return atoi(value);
}
static struct {
    stActivity_t state;
    stActivity_t reported;
    char appearance[MAX_INFO_STRING];
    int since;
    vec3_t origin, angles;
    qboolean returned;
} stPlayersStatus[MAX_CLIENTS];

/* A status-only configstring must not reload the model, its portrait, or its
 * animations. All other player info still follows the ordinary update path. */
qboolean ST_UpdatePlayerActivity(int id, const char *info) {
    char appearance[MAX_INFO_STRING], color[MAX_INFO_STRING];
    static const char *const fields[] = {"c1", "c2"};
    stActivity_t reported = ST_PRESENT;
    qboolean same;
    int i;
    if (!info[0]) {
        memset(&stPlayersStatus[id], 0, sizeof(stPlayersStatus[id]));
        return qfalse;
    }
    if (strlen(info) >= sizeof(appearance)) {
        stPlayersStatus[id].appearance[0] = 0;
        stPlayersStatus[id].reported = ST_PRESENT;
        return qfalse;
    }
    Q_strncpyz(appearance, info, sizeof(appearance));
    for (i = 0; i < 2; ++i) {
        stActivity_t activity;
        Q_strncpyz(color, Info_ValueForKey(info, fields[i]), sizeof(color));
        activity = ST_ReadActivity(color);
        if (activity != ST_PRESENT) {
            char *marker = strchr(color, '~');
            memmove(marker, marker + 2, strlen(marker + 2) + 1);
            reported = activity;
        }
        Info_SetValueForKey(appearance, fields[i], color);
    }
    same = (qboolean)(cgs.clientinfo[id].infoValid && !strcmp(stPlayersStatus[id].appearance, appearance));
    Q_strncpyz(stPlayersStatus[id].appearance, appearance, sizeof(stPlayersStatus[id].appearance));
    stPlayersStatus[id].reported = reported;
    return same;
}

void ST_RegisterPlayerStatus(void) {
    memset(stPlayersStatus, 0, sizeof(stPlayersStatus));
    stStatusFrame=-1;
    stStatusJedi = trap->R_RegisterShaderNoMip("gfx/st_status/jedi.png");
    stStatusSith = trap->R_RegisterShaderNoMip("gfx/st_status/sith.png");
    stStatusGlyphs = trap->R_RegisterShaderNoMip("gfx/st_status/aurebesh.png");
    stStatusEnergy = trap->R_RegisterShaderNoMip("gfx/st_status/energy.png");
}

static float ST_StatusEase(float x) {
    x = Com_Clamp(0,1,x);
    return x*x*(3-2*x);
}

/* Camera-facing quads keep words and symbols legible from either side of a
 * player. World depth still occludes them at walls and behind characters. */
static void ST_StatusQuad(qhandle_t art, int cols, int rows, int frame,
                          const vec3_t center, float w, float h, float tilt, float alpha) {
    polyVert_t verts[4];
    static const float corners[4][2] = {{1,1},{-1,1},{-1,-1},{1,-1}};
    float c = cosf(tilt), s = sinf(tilt);
    float u = (float)(frame%cols), v = (float)(frame/cols);
    int i;
    if (!art || alpha<=.005f) return;
    for (i=0; i<4; ++i) {
        float x=corners[i][0]*w*.5f, y=corners[i][1]*h*.5f;
        VectorMA(center,x*c-y*s,cg.refdef.viewaxis[1],verts[i].xyz);
        VectorMA(verts[i].xyz,x*s+y*c,cg.refdef.viewaxis[2],verts[i].xyz);
        verts[i].st[0]=(u+(1-corners[i][0])*.5f)/cols;
        verts[i].st[1]=(v+(1-corners[i][1])*.5f)/rows;
        verts[i].modulate[0]=verts[i].modulate[1]=verts[i].modulate[2]=255;
        verts[i].modulate[3]=(byte)(255*Com_Clamp(0,1,alpha));
    }
    trap->R_AddPolysToScene(art,4,verts,1);
}

static void ST_TypingGlyphs(const vec3_t head, int elapsed, int id) {
    int i;
    for (i=0;i<4;i++) {
        int tick=elapsed-i*160;
        unsigned seed;
        float phase, fade, x;
        vec3_t pos;
        if (tick<0) continue;
        phase=(tick%2500)/2500.f;
        fade=ST_StatusEase(phase/.19f)*ST_StatusEase((.92f-phase)/.26f);
        seed=2166136261u ^ ((unsigned)id*571u+(unsigned)(tick/2500)*397u+(unsigned)i*769u);
        seed=(seed^(seed>>16))*2246822519u;
        x=(1.5f-i)*4.8f;
        VectorMA(head,x,cg.refdef.viewaxis[1],pos);
        pos[2]+=2.f-.024f*x*x+(1.f-fade)*1.5f;
        ST_StatusQuad(stStatusGlyphs,8,4,(int)((seed^(seed>>13))%26u),pos,5.4f,5.4f,0,fade);
    }
}

static void ST_ForceAura(const vec3_t head, const vec3_t body, int elapsed) {
    float seconds=elapsed*.001f, phase=fmodf(seconds,4.4f);
    float pulse=phase<3.8f?0:sinf((phase-3.8f)*5.23599f);
    float gather=ST_StatusEase(seconds/.5f);
    float build=ST_StatusEase((seconds-.5f)/.8f);
    int i;
    for (i=0;i<2;i++) {
        vec3_t pos;
        float wave=seconds*(i?.95f:1.42f)+i*2.2f;
        float width=i?16.f:(28.f+2.f*pulse)*(.65f+.35f*build);
        float height=i?4.8f:8.f;
        float tilt=i?.08f*sinf(wave):.24f*sinf(wave);
        VectorCopy(i?head:body,pos);
        pos[2]+=i?0:4+8*sinf(wave*.59f);
        VectorMA(pos,i?1.f:9.f,cg.refdef.viewaxis[0],pos);
        ST_StatusQuad(stStatusEnergy,2,2,0,pos,width,height,tilt,.64f*build);
        VectorMA(pos,i?-2.f:-18.f,cg.refdef.viewaxis[0],pos);
        ST_StatusQuad(stStatusEnergy,2,2,1,pos,width,height,tilt,build*(.72f+.18f*pulse));
    }
    for (i=0;i<5;++i) {
        float angle=seconds*1.5f+i*1.256637f;
        vec3_t pos;
        VectorCopy(body,pos);
        pos[0]+=12*cosf(angle); pos[1]+=12*sinf(angle);
        pos[2]+=fmodf(seconds*8.f+i*7.f,37.f)-12;
        ST_StatusQuad(stStatusEnergy,2,2,2,pos,2.4f,2.4f,0,gather*(.58f+.24f*sinf(angle)));
    }
    ST_StatusQuad(stStatusEnergy,2,2,3,head,3.8f,6.f,0,ST_StatusEase(seconds/.5f));
}

static void ST_PlayerStatus(centity_t *cent) {
    const int id=cent->currentState.number;
    qboolean local;
    stActivity_t state;
    vec3_t head, body;
    int elapsed, top;
    if (!cg.snap || id<0 || id>=MAX_CLIENTS || cent->currentState.eType!=ET_PLAYER) return;
    if (stStatusFrame!=cg.time) {
        stStatusFrame=cg.time;
        stLocalActivity=ST_StatusCvar("cl_stPlayerStatus");
        stClassicStatus=ST_StatusCvar("st_menuTheme")==0 || ST_StatusCvar("st_chatAppearance")==1;
    }
    if ((cent->currentState.eFlags & (EF_NODRAW|EF_DEAD)) ||
        (cent->currentState.powerups & (1<<PW_CLOAKED))) {
        stPlayersStatus[id].state=ST_PRESENT;
        return;
    }
    local=(qboolean)(id==cg.clientNum && !cg.demoPlayback);
    state=stPlayersStatus[id].reported;
    if (local) state=(stActivity_t)stLocalActivity;
    if (!local && state!=ST_AWAY && !(cent->currentState.eFlags & EF_TALK)) state=ST_PRESENT;
    if (state!=stPlayersStatus[id].state || cg.time<stPlayersStatus[id].since ||
        ((cent->currentState.eFlags ^ cent->nextState.eFlags) & EF_TELEPORT_BIT)) {
        stPlayersStatus[id].state=state;
        stPlayersStatus[id].since=cg.time;
        stPlayersStatus[id].returned=qfalse;
        VectorCopy(cent->lerpOrigin,stPlayersStatus[id].origin);
        VectorCopy(cent->lerpAngles,stPlayersStatus[id].angles);
    }
    if ((state==ST_PRESENT || state==ST_TYPING) && (cent->currentState.eFlags&EF_TALK) && stClassicStatus) {
        CG_PlayerFloatSprite(cent,cgs.media.balloonShader);
        return;
    }
    if (state==ST_PRESENT || (id==cg.snap->ps.clientNum && !cg.renderingThirdPerson)) return;
    elapsed=cg.time-stPlayersStatus[id].since;
    top=(cent->currentState.solid>>16 & 255)-32;
    if (top<8 || top>96) top=32;
    VectorCopy(cent->lerpOrigin,body);
    VectorCopy(body,head);
    head[2]+=top+16;
    if (state==ST_TYPING) ST_TypingGlyphs(head,elapsed,id);
    if (state==ST_PAUSE_JEDI || state==ST_PAUSE_SITH) {
        int period=state==ST_PAUSE_JEDI?3000:2800;
        int frame=32*(elapsed%period)/period;
        head[2]+=1.2f*sinf(elapsed*.0022f);
        ST_StatusQuad(state==ST_PAUSE_JEDI?stStatusJedi:stStatusSith,8,4,frame,head,
                      22,22,0,ST_StatusEase(elapsed/150.f));
    }
    if (state==ST_AWAY) {
        if (!local && (DistanceSquared(body,stPlayersStatus[id].origin)>16 ||
            fabsf(AngleSubtract(cent->lerpAngles[YAW],stPlayersStatus[id].angles[YAW]))>7))
            stPlayersStatus[id].returned=qtrue;
        if (!stPlayersStatus[id].returned) ST_ForceAura(head,body,elapsed);
    }
}
