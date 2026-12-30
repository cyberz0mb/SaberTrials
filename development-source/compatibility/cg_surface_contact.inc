// Private renderer callback shared by the Saber Trials, stock-compatible and
// JA+ cgames. All poses refer to the local player's already predicted movement.
static int ST_SurfaceFlag(const char *name) {
    char text[16]; trap->Cvar_VariableStringBuffer(name,text,sizeof(text)); return atoi(text);
}
static qboolean ST_SurfaceEffectsEnabled(void) {
    char backend[48];
    if (!(ST_SurfaceFlag("r_stSnowFootprints") || ST_SurfaceFlag("r_stSurfaceFootprints") ||
          ST_SurfaceFlag("r_stSurfaceDisplacement"))) return qfalse;
    trap->Cvar_VariableStringBuffer("st_activeRenderer",backend,sizeof(backend));
    if (!*backend) trap->Cvar_VariableStringBuffer("cl_renderer",backend,sizeof(backend));
    return (!Q_stricmp(backend,"rd-vulkan") ||
            !Q_stricmp(backend,"rd-rend2")) ? qtrue : qfalse;
}

void ST_SurfaceFootEvent(centity_t *cent,int side,qboolean animation) {
    static int last=-1,lastAnim=-10000,alternate=0;
    vec3_t angles,foot,front,right; mdxaBone_t matrix;
    int bolt=-1; float scale,yaw;
    if (!cg.snap || !cent || cent->currentState.number!=cg.clientNum || cg.snap->ps.clientNum!=cg.clientNum ||
        cg.snap->ps.pm_type==PM_SPECTATOR || (cg.snap->ps.pm_flags & PMF_FOLLOW) ||
        cg.snap->ps.stats[STAT_HEALTH]<=0 || !ST_SurfaceEffectsEnabled()) return;
    if (cg.time<last) { last=-1; lastAnim=-10000; alternate=0; }
    if (animation) lastAnim=cg.time;
    else if (cg.time-lastAnim<650) return;
    if (last>=0 && cg.time-last<85) return;
    last=cg.time;
    if (!animation) { side=alternate; alternate^=1; }
    yaw=cent->pe.legs.yawAngle;
    scale=cent->modelScale[2]>.05f ? cent->modelScale[2] : 1.f;
    VectorSet(angles,0,yaw,0);
    if (cent->ghoul2) bolt=trap->G2API_AddBolt(cent->ghoul2,0,side ? "*r_leg_foot" : "*l_leg_foot");
    if (bolt>=0 && trap->G2API_GetBoltMatrix(cent->ghoul2,0,bolt,&matrix,angles,cent->lerpOrigin,
                                              cg.time,cgs.gameModels,cent->modelScale)) {
        BG_GiveMeVectorFromMatrix(&matrix,ORIGIN,foot);
    } else {
        AngleVectors(angles,front,right,NULL); VectorMA(cent->lerpOrigin,(side ? 4.f : -4.f)*scale,right,foot);
        foot[2]-=17.f*scale;
    }
    trap->R_WorldEffectCommand(va("stfxcontact %d %d %.2f %.3f %.2f %.2f %.2f",
        cg.time,side,yaw,scale,foot[0],foot[1],foot[2]));
}

void ST_SurfaceImpact(const vec3_t point) {
    if (!cg.snap || !ST_SurfaceFlag("r_stSurfaceDisplacement") || !ST_SurfaceEffectsEnabled()) return;
    trap->R_WorldEffectCommand(va("stfxcontact %d 2 0 1 %.2f %.2f %.2f",cg.time,point[0],point[1],point[2]));
}
