/* Saber Trials head portrait. Included by cg_draw.c. GPL-2.0-or-later.
 * Own the preview instance: never change surfaces or bones on a world player.
 */
#include "ghoul2/G2.h"
typedef struct {
    void *model, *source;
    int client, mode, headBolt, eyeLeft, eyeRight, faceBolt, time;
    qhandle_t skin;
    qboolean attempted, ready, fitted, splitHelmet, trackingLook;
    vec3_t center, previousLook;
    float yaw, pitch, kick, distance, offset, widthFraction;
} stPortrait_t;
static stPortrait_t st_portrait;

void ST_PortraitClear(void) {
    if (st_portrait.model) trap->G2API_CleanGhoul2Models(&st_portrait.model);
    memset(&st_portrait, 0, sizeof(st_portrait));
    st_portrait.client = -1;
}

void ST_PortraitInvalidate(int clientNum) {
    if (st_portrait.client == clientNum) ST_PortraitClear();
}

static qboolean ST_PortraitClient(int n) {
    return n >= 0 && n < MAX_CLIENTS && cgs.clientinfo[n].infoValid;
}

static int ST_PortraitOpponent(void) {
    int self = cg.clientNum;
    if (!cg.snap || cg.snap->ps.clientNum != self ||
        !ST_PortraitClient(self) || cgs.clientinfo[self].team == TEAM_SPECTATOR) return -1;
    if (cg.snap->ps.duelInProgress && ST_PortraitClient(cg.snap->ps.duelIndex) &&
        cg.snap->ps.duelIndex != self) return cg.snap->ps.duelIndex;
    if (cgs.gametype == GT_DUEL) {
        int other = self == cgs.duelist1 ? cgs.duelist2 : self == cgs.duelist2 ? cgs.duelist1 : -1;
        if (ST_PortraitClient(other) && other != self) return other;
    }
    // Power Duel and team fights do not have one unambiguous opponent.
    return -1;
}

static int ST_PortraitTarget(const char **label) {
    int other = ST_PortraitOpponent();
    if (st_portraitTarget.integer == 1) { *label = "Your character"; return cg.clientNum; }
    if (other >= 0) { *label = "Opponent"; return other; }
    if (st_portraitTarget.integer == 2) { *label = "You / no duel opponent"; return cg.clientNum; }
    if (cgs.gametype == GT_JEDIMASTER && ST_PortraitClient(cgs.jediMaster)) {
        *label = "Jedi Master"; return cgs.jediMaster;
    }
    if (cgs.gametype >= GT_TEAM || cgs.gametype == GT_DUEL || cgs.gametype == GT_POWERDUEL) {
        int i, best = -1, score = -999999;
        // Team modes don't publish CS_CLIENT_DUELWINNER; in Duel it describes
        // the last winner. Use public scores for spectators and team matches.
        for (i = 0; i < cg.numScores; i++) {
            int n = cg.scores[i].client;
            if (ST_PortraitClient(n) && cgs.clientinfo[n].team != TEAM_SPECTATOR && cg.scores[i].score > score) {
                best = n; score = cg.scores[i].score;
            }
        }
        if (best >= 0) { *label = "Score leader"; return best; }
    }
    if (ST_PortraitClient(cgs.duelWinner) && cgs.clientinfo[cgs.duelWinner].team != TEAM_SPECTATOR) {
        *label = "Leader"; return cgs.duelWinner;
    }
    *label = "Your character";
    return cg.clientNum;
}

static float ST_PortraitClamp(float n, float low, float high) {
    if (n != n) return low;
    return n < low ? low : n > high ? high : n;
}

static void ST_PortraitFreeze(const char *bone, int anim) {
    const animation_t *a = &bgHumanoidAnimations[anim];
    if (a->numFrames > 0) trap->G2API_SetBoneAnim(st_portrait.model, 0, bone,
        a->firstFrame, a->firstFrame + 1, BONE_ANIM_OVERRIDE_FREEZE,
        1, cg.time, -1, 0);
}

static void ST_PortraitProfile(const char *modelName) {
    fileHandle_t file = 0;
    char data[4096];
    const char *p = data, *token;
    int length;
    st_portrait.distance = 40;
    st_portrait.offset = 2;
    length = trap->FS_Open(va("models/players/%s/st_portrait.cfg", modelName), &file, FS_READ);
    if (!file) return;
    if (length <= 0 || length >= sizeof(data)) { trap->FS_Close(file); return; }
    trap->FS_Read(data, length, file); trap->FS_Close(file); data[length] = 0;
    while ((token = COM_ParseExt(&p, qtrue))[0]) {
        if (!Q_stricmp(token, "distance")) {
            st_portrait.distance = ST_PortraitClamp(atof(COM_ParseExt(&p, qtrue)), 24, 90);
        } else if (!Q_stricmp(token, "offset")) {
            st_portrait.offset = ST_PortraitClamp(atof(COM_ParseExt(&p, qtrue)), -10, 20);
        } else if (!Q_stricmp(token, "hide")) {
            token = COM_ParseExt(&p, qtrue);
            if (token[0]) trap->G2API_SetSurfaceOnOff(st_portrait.model, token, 2);
        } else break;
    }
}

#include "cg_st_portrait_fit.inc"

static qboolean ST_PortraitPrepare(int clientNum, int mode) {
    clientInfo_t *ci = &cgs.clientinfo[clientNum];
    if (st_portrait.client != clientNum || st_portrait.source != ci->ghoul2Model ||
        st_portrait.skin != ci->torsoSkin || st_portrait.mode != mode) ST_PortraitClear();
    if (st_portrait.attempted) return st_portrait.ready;
    if (!ci->ghoul2Model || ci->deferred) return qfalse;
    st_portrait.attempted = qtrue;
    st_portrait.client = clientNum;
    st_portrait.source = ci->ghoul2Model;
    st_portrait.skin = ci->torsoSkin;
    st_portrait.mode = mode;
    char path[MAX_QPATH];
    Com_sprintf(path,sizeof(path),"models/players/%s/model.glm",ci->modelName);
    if (trap->G2API_InitGhoul2Model(&st_portrait.model,path,0,ci->torsoSkin,0,0,0)<0 || !st_portrait.model)
        return qfalse;
    trap->G2API_SetSkin(st_portrait.model,0,ci->torsoSkin,ci->torsoSkin);
    int meshSize;
    byte *mesh=ST_PortraitRead(path,64*1024*1024,qfalse,&meshSize);
    if (mesh) ST_PortraitCopySurfaces(mesh,meshSize,ci->ghoul2Model);
    // The Martian glass is split between the head and torso for dismemberment.
    // Keep both surfaces together on the HUD's independent Ghoul2 instance.
    st_portrait.splitHelmet = !Q_stricmp(ci->modelName,"marsattacks") &&
        trap->G2API_GetSurfaceRenderStatus(st_portrait.model,0,"torso_helmet_00") == 0 &&
        trap->G2API_GetSurfaceRenderStatus(st_portrait.model,0,"head_helmet_00") == 0;
    if (!trap->G2API_SetRootSurface(st_portrait.model,0,st_portrait.splitHelmet ? "torso" : "head")) {
        free(mesh);
        trap->G2API_CleanGhoul2Models(&st_portrait.model);
        return qfalse;
    }
    if (st_portrait.splitHelmet) {
        const int hideBranch = G2SURFACEFLAG_OFF | G2SURFACEFLAG_NODESCENDANTS;
        trap->G2API_SetSurfaceOnOff(st_portrait.model,"l_arm",hideBranch);
        trap->G2API_SetSurfaceOnOff(st_portrait.model,"r_arm",hideBranch);
        trap->G2API_SetSurfaceOnOff(st_portrait.model,"torso_body_00",G2SURFACEFLAG_OFF);
        trap->G2API_SetSurfaceOnOff(st_portrait.model,"torso_head_00",G2SURFACEFLAG_OFF);
    }
    ST_PortraitProfile(ci->modelName);
    st_portrait.headBolt = trap->G2API_AddBolt(st_portrait.model, 0, "cranium");
    if (st_portrait.headBolt < 0) {
        free(mesh);
        trap->G2API_CleanGhoul2Models(&st_portrait.model);
        return qfalse;
    }
    st_portrait.faceBolt = trap->G2API_AddBolt(st_portrait.model, 0, "face");
    st_portrait.eyeLeft = trap->G2API_AddBolt(st_portrait.model, 0, "leye");
    st_portrait.eyeRight = trap->G2API_AddBolt(st_portrait.model, 0, "reye");
    ST_PortraitFreeze("model_root", BOTH_STAND1);
    if (st_portrait.faceBolt >= 0) ST_PortraitFreeze("face", FACE_ALERT);
    st_portrait.time = cg.time;
    ST_PortraitFit(mesh,meshSize);
    free(mesh);
    st_portrait.ready = qtrue;
    return qtrue;
}

static void ST_PortraitFace(centity_t *cent, clientInfo_t *ci, qboolean live) {
    float frame, speed;
    int start, end, flags;
    vec3_t blink = {0, 0, 0};
    if (st_portrait.faceBolt >= 0) {
        if (live && !cent->noFace && trap->G2API_GetBoneAnim(cent->ghoul2, "face", cg.time,
                &frame, &start, &end, &flags, &speed, NULL, 0) && frame >= start && frame < end) {
            // Ghoul2 derives its start time by dividing by animSpeed when
            // setFrame is supplied. Never pass zero speed with an explicit frame.
            if (fabsf(speed) > .0001f)
                trap->G2API_SetBoneAnim(st_portrait.model, 0, "face", start, end,
                    flags & BONE_ANIM_TOTAL, speed, cg.time, frame, 0);
            else trap->G2API_SetBoneAnim(st_portrait.model, 0, "face", (int)frame, (int)frame + 1,
                    BONE_ANIM_OVERRIDE_FREEZE, 1, cg.time, -1, 0);
        } else ST_PortraitFreeze("face", FACE_ALERT);
    }
    if (live && ci->facial_blink < 0 && -ci->facial_blink > cg.time) blink[YAW] = -50;
    if (st_portrait.eyeLeft >= 0) trap->G2API_SetBoneAngles(st_portrait.model, 0, "leye", blink,
        BONE_ANGLES_POSTMULT, POSITIVE_Y, POSITIVE_Z, POSITIVE_X, NULL, 80, cg.time);
    if (st_portrait.eyeRight >= 0) trap->G2API_SetBoneAngles(st_portrait.model, 0, "reye", blink,
        BONE_ANGLES_POSTMULT, POSITIVE_Y, POSITIVE_Z, POSITIVE_X, NULL, 80, cg.time);
}

#include "qcommon/st_hud_layout.h"
static float ST_PortraitSize(float setting) {
    return ST_HudPortraitSize(setting);
}

// The anchor is the first visible pixel at the top, or the last at the bottom.
// A shorter viewport and matching field of view preserve the head's proportions.
static float ST_PortraitFrame(float size, float anchor, qboolean bottom,
                              float lower, float upper, float *y, float *height, float *fov) {
    const float focal = .5f * size / tanf(DEG2RAD(15.f));
    const float radius = fmaxf(fabsf(lower), fabsf(upper)) * focal + 2.f + size*.03f;
    const float chin = bottom ? anchor : anchor + (upper - lower) * focal;
    *y = chin + lower * focal - radius;
    *height = 2.f * radius;
    *fov = RAD2DEG(2.f * atanf(radius / focal));
    return chin;
}

static qboolean ST_PortraitRender(int clientNum, float x, float anchor, float w, float size,
                                  int mode, qboolean bottom, float *chin) {
    refdef_t rd;
    refEntity_t ent;
    mdxaBone_t matrix;
    vec3_t angles = {0, 180, 0}, zero = {0, 0, 0}, scale = {1, 1, 1};
    vec3_t light = {0, -20, 25};
    clientInfo_t *ci = &cgs.clientinfo[clientNum];
    centity_t *cent = &cg_entities[clientNum];
    qboolean live;
    float yaw = 0, pitch = 0, kick = 0;
    float h = size, y = bottom ? anchor - size : anchor;
    int elapsed, pain;
    // The local predicted player is generated from playerState and is not in
    // the entity snapshot list, so currentValid alone excludes our own face.
    live = mode == 1 && (cent->currentValid || (clientNum == cg.predictedPlayerState.clientNum &&
        cg.predictedPlayerState.persistant[PERS_TEAM] != TEAM_SPECTATOR)) &&
        cent->ghoul2 && cent->currentState.eType == ET_PLAYER;
    const int dt = cg.time - st_portrait.time;
    if (live) {
        const float *look = (clientNum==cg.clientNum && clientNum==cg.predictedPlayerState.clientNum)
            ? cg.predictedPlayerState.viewangles : cent->lerpAngles;
        // React to turns, then settle forward even if the player keeps looking up or away.
        if (st_portrait.trackingLook && dt>0 && dt<=250) {
            yaw = ST_PortraitClamp(AngleSubtract(look[YAW],st_portrait.previousLook[YAW])*80.f/dt,-13,13);
            pitch = ST_PortraitClamp(AngleSubtract(look[PITCH],st_portrait.previousLook[PITCH])*70.f/dt,-7,7);
        }
        VectorCopy(look,st_portrait.previousLook);
        if (st_portraitDamage.integer) {
            pain = clientNum == cg.clientNum ? cg.damageTime : cent->pe.painTime;
            elapsed = cg.time - pain;
            if (pain > 0 && elapsed >= 0 && elapsed < 450) kick = 1.0f - elapsed / 450.0f;
        }
    }
    st_portrait.trackingLook=live;
    const float blend = dt<0 || dt>250 ? 1.f : 1.f-expf(-dt/140.f);
    st_portrait.yaw += (yaw - st_portrait.yaw) * blend;
    st_portrait.pitch += (pitch - st_portrait.pitch) * blend;
    st_portrait.time = cg.time;
    st_portrait.kick = kick;
    if (mode == 1) {
        angles[YAW] += st_portrait.yaw;
        angles[PITCH] = st_portrait.pitch - kick * 7;
        angles[ROLL] = kick * 8;
        ST_PortraitFace(cent, ci, live);
    }
    memset(&ent, 0, sizeof(ent));
    memset(&rd, 0, sizeof(rd));
    AnglesToAxis(angles, ent.axis);
    if (st_portrait.fitted) {
        // Rotate around the measured center, independent of scaling, look and recoil.
        for (int i=0; i<3; ++i)
            ent.origin[i] = (i == 0 ? st_portrait.distance : 0)
                - st_portrait.center[0]*ent.axis[0][i] - st_portrait.center[1]*ent.axis[1][i]
                - st_portrait.center[2]*ent.axis[2][i];
    } else {
        if (!trap->G2API_GetBoltMatrix(st_portrait.model, 0, st_portrait.headBolt, &matrix,
                angles, zero, cg.time, cgs.gameModels, scale)) return qfalse;
        ent.origin[0] = st_portrait.distance - matrix.matrix[0][3];
        ent.origin[1] = -matrix.matrix[1][3];
        ent.origin[2] = -matrix.matrix[2][3] - st_portrait.offset;
    }
    VectorCopy(scale, ent.modelScale);
    ent.ghoul2 = st_portrait.model;
    ent.radius = 100;
    ent.customSkin = ci->torsoSkin;
    ent.renderfx = RF_NOSHADOW | RF_MINLIGHT;
    ent.shaderRGBA[0] = ent.shaderRGBA[1] = ent.shaderRGBA[2] = ent.shaderRGBA[3] = 255;
    rd.rdflags = RDF_NOWORLDMODEL | RDF_NOFOG;
    AxisClear(rd.viewaxis);
    rd.fov_x = rd.fov_y = 30;
    if (st_portrait.fitted) {
        float lower, upper;
        ST_PortraitVerticalSlopes(ent.axis, &lower, &upper);
        *chin = ST_PortraitFrame(size, anchor, bottom, lower, upper, &y, &h, &rd.fov_y);
        if (!bottom) {
            // Crop horizontal empty space with a matching lens so the head keeps its size.
            const float fraction = w * cgs.screenXScale / (size * cgs.screenYScale);
            rd.fov_x = RAD2DEG(2.f * atanf(fraction * tanf(DEG2RAD(15.f))));
        }
    }
    x *= cgs.screenXScale; w *= cgs.screenXScale;
    y *= cgs.screenYScale; h *= cgs.screenYScale;
    rd.x = (int)floorf(x+.5f); rd.y = (int)floorf(y+.5f);
    rd.width = (int)floorf(w+.5f); rd.height = (int)floorf(h+.5f);
    rd.time = cg.time;
    trap->R_ClearScene();
    trap->R_AddRefEntityToScene(&ent);
    trap->R_AddLightToScene(light, 200, 1.0f, .93f, .85f);
    trap->R_RenderScene(&rd);
    return qtrue;
}

static void ST_PortraitCaption(float center, float y, float maxWidth, float scale, const char *text) {
    float width = CG_Text_Width(text,scale,FONT_SMALL2);
    if (width > maxWidth) scale *= maxWidth / width;
    CG_Text_Paint(center - .5f * CG_Text_Width(text,scale,FONT_SMALL2), y, scale,
                  colorWhite, text, 0, 0, 0, FONT_SMALL2);
}

static float ST_PortraitName(const char *name, float maxWidth, char out[MAX_QPATH + 4]) {
    const float scale = .8f;
    Q_strncpyz(out, name, MAX_QPATH);
    const float fullWidth = CG_Text_Width(out, scale, FONT_SMALL2);
    if (fullWidth <= maxWidth) return fullWidth;

    // Only cut after a complete visible character. Color codes stay with the next letter.
    int ends[MAX_QPATH] = {0}, count = 0;
    const int length = (int)strlen(out);
    for (int i = 0; i < length;) {
        if (out[i] == '^' && out[i+1] >= '0' && out[i+1] <= '9') { i += 2; continue; }
        int step = 1;
        unsigned char lead = (unsigned char)out[i];
        if (lead >= 128) {
            trap->R_AnyLanguage_ReadCharFromString(out+i, &step, NULL);
            if (step < 1 || step > length-i) step = 1;
            if (step == 1 && lead >= 0xc2 && lead <= 0xf4) {
                int bytes = lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
                int j = 1;
                while (j < bytes && i+j < length && ((unsigned char)out[i+j] & 0xc0) == 0x80) ++j;
                if (j == bytes) step = bytes;
            }
        }
        i += step;
        if (lead > ' ') ends[++count] = i;
    }
    int low = 0, high = count;
    while (low < high) {
        int mid = (low + high + 1) / 2;
        memcpy(out, name, ends[mid]);
        memcpy(out+ends[mid], "...", 4);
        if (CG_Text_Width(out, scale, FONT_SMALL2) <= maxWidth) low = mid;
        else high = mid-1;
    }
    memcpy(out, name, ends[low]);
    memcpy(out+ends[low], "...", 4);
    return CG_Text_Width(out, scale, FONT_SMALL2);
}

static float ST_DrawPortrait(float y, qboolean suppressDuelScore, qboolean pollScores) {
    const char *label;
    int client, mode = st_portraitMode.integer;
    float h, w;
    clientInfo_t *ci;
    if (!cg.snap || mode <= 0 || !cg_drawEnemyInfo.integer) {
        ST_PortraitClear();
        return y;
    }
    if (pollScores && st_portraitTarget.integer == 0 &&
        (cgs.gametype >= GT_TEAM || cgs.gametype == GT_DUEL || cgs.gametype == GT_POWERDUEL) &&
        cg.scoresRequestTime + 5000 < cg.time) {
        cg.scoresRequestTime = cg.time;
        trap->SendClientCommand("score");
    }
    client = ST_PortraitTarget(&label);
    if (!ST_PortraitClient(client)) { ST_PortraitClear(); return y; }
    ci = &cgs.clientinfo[client];
    h = ST_PortraitSize(st_portraitSize.value);
    w = h * cgs.screenYScale / cgs.screenXScale;
    const qboolean bottom = st_portraitPosition.integer == 1;
    const float aspect = w / h;
    const float captionWidth = 144.f * aspect;
    const int opponent = ST_PortraitOpponent();
    const qboolean score = cgs.gametype == GT_DUEL && client == opponent && !suppressDuelScore;
    const int healthSlot = cgs.showDuelHealths >= 2 && client == opponent ?
        (client == cgs.duelist1 ? 1 : client == cgs.duelist2 ? 2 : 0) : 0;
    const int renderMode = mode == 2 ? 2 : 1;
    const qboolean ready = ST_PortraitPrepare(client, renderMode);
    char name[MAX_QPATH + 4], scoreText[32];
    const float nameWidth = ST_PortraitName(ci->name, bottom ? captionWidth : 108.f * aspect, name);
    if (score) Com_sprintf(scoreText,sizeof(scoreText),"%i/%i",ci->score,cgs.fraglimit);
    float center = 320.f, viewWidth = w;
    if (!bottom) {
        if (ready && st_portrait.fitted)
            viewWidth = fminf(w, w * st_portrait.widthFraction + (4.f+h*.06f) * aspect);
        float textWidth = fmaxf(nameWidth, CG_Text_Width(label,.7f,FONT_SMALL2));
        if (score) textWidth = fmaxf(textWidth, CG_Text_Width(scoreText,.7f,FONT_SMALL2));
        const float groupWidth = fmaxf(healthSlot ? w : viewWidth, fminf(textWidth,captionWidth));
        center = 633.f - .5f * groupWidth; // Same seven-unit inset as the team overlay.
    }
    const float captionHeight = 26.f + (score ? 13.f : 0.f) + (healthSlot ? 10.f : 0.f);
    const float gap = 3.f;
    // Free spectators have two centered join / queue instructions starting at 420.
    const float captionBottom = cg.snap->ps.persistant[PERS_TEAM] == TEAM_SPECTATOR ? 416.f : 475.f;
    const float anchor = bottom ? captionBottom - captionHeight - gap : y + 5.f;
    float chin = bottom ? anchor : anchor + h;
    const float x = center - viewWidth * .5f;
    if ((!ready || !ST_PortraitRender(client,x,anchor,viewWidth,h,renderMode,bottom,&chin)) && ci->modelIcon)
        CG_DrawPic(x,chin-h,viewWidth,h,ci->modelIcon);
    float line = chin + gap;
    ST_PortraitCaption(center,line,captionWidth,.8f,name); line+=13;
    ST_PortraitCaption(center,line,captionWidth,.7f,label); line+=13;
    if (score) {
        ST_PortraitCaption(center,line,captionWidth,.7f,scoreText); line+=13;
    }
    if (healthSlot) { CG_DrawDuelistHealth(center - .5f*w,line,w,8,healthSlot); line+=10; }
    return bottom ? y : line+3;
}
