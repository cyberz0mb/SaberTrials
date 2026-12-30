// Included after the local weather frontend. Only the explicit Setup sample
// can render the effect without a BSP or collision world.
namespace {
struct DaySetting {
    cvar_t *saved, *preview;
    float value() const { return preview->value < 0.f ? saved->value : preview->value; }
    void init(const char *name, const char *draft, const char *initial, int maximum, bool integer, const char *help) {
        saved = ri.Cvar_Get(name, initial, CVAR_ARCHIVE, help);
        preview = ri.Cvar_Get(draft, "-1", CVAR_ROM | CVAR_TEMP | CVAR_INTERNAL, "Temporary Setup preview");
        ri.Cvar_CheckRange(saved, 0, maximum, integer ? qtrue : qfalse);
        ri.Cvar_CheckRange(preview, -1, maximum, integer ? qtrue : qfalse);
    }
};
DaySetting sunMode, sunHour, shadowStrength, dustDensity;
struct SunClock { int mode = -1, start = 0, previous = -1; float hour = -1.f; };
SunClock sunClocks[2];

void RegisterDaylight() {
    sunMode.init("r_stSunMode","st_setupSunModePreview","0",2,true,"Map, fixed hour, or ten-minute daylight cycle");
    sunHour.init("r_stSunHour","st_setupSunHourPreview","12",24,false,"Local solar hour");
    shadowStrength.init("r_stShadowStrength","st_setupShadowStrengthPreview","60",100,false,"Contrast of local sun-cast shadows");
    dustDensity.init("r_stDust","st_setupDustPreview","0",100,false,"Density of airborne dust motes");
}

STDaylight SceneDaylight(const refdef_t &view, bool sample) {
    STDaylight sun{};
    if (!sunMode.saved || view.time < 0 || (!sample && (!tr.world ||
        (view.rdflags & (RDF_NOWORLDMODEL | RDF_AUTOMAP | RDF_HYPERSPACE))))) return sun;
    sun.dust = .01f * dustDensity.value();
    const int mode = (int)sunMode.value();
    const float startHour = sunHour.value();
    auto &clock = sunClocks[sample ? 1 : 0];
    if (view.time < clock.previous || clock.mode != mode || startHour != clock.hour)
        clock.start = view.time;
    clock.previous = view.time;
    clock.mode = mode;
    clock.hour = startHour;
    if (!mode || (!sample && !weatherMapHasSky)) return sun;
    const float hour = startHour + (mode == 2 ? ((view.time-clock.start) % 600000) / 25000.f : 0.f);
    const float phase = (hour - 6.f) * float(M_PI / 12.0);
    // Tilt the solar path away from the zenith so the cascade's view basis stays stable.
    VectorSet(sun.direction, std::cos(phase), -.45f*std::sin(phase), .89302855f*std::sin(phase));
    const float height = sun.direction[2];
    const float day = Com_Clamp(0.f,1.f,(height+.14f)/.65f);
    const float warm = Com_Clamp(0.f,1.f,1.f-std::fabs(height-.13f)*2.3f);
    sun.active = true;
    sun.daylight = Com_Clamp(0.f,1.f,height/.16f);
    sun.shadow = .01f * shadowStrength.value();
    VectorSet(sun.direct, .55f, .54f-.24f*warm, .51f-.32f*warm);
    VectorScale(sun.direct,R_STSunBrightness(),sun.direct);
    VectorSet(sun.ambient, .36f+.44f*day, .44f+.36f*day, .60f+.21f*day);
    VectorSet(sun.sky, .32f+.68f*day+.17f*warm, .41f+.59f*day-.07f*warm, .63f+.37f*day-.23f*warm);
    return sun;
}

bool OutsideTowardSun(const vec3_t point, const vec3_t direction) {
    const vec3_t zero = {};
    vec3_t end;
    VectorMA(point, 131072.f, direction, end);
    trace_t hit;
    ri.CM_BoxTrace(&hit,point,end,zero,zero,0,CONTENTS_SOLID | CONTENTS_TERRAIN,0);
    return !hit.startsolid && !hit.allsolid && (hit.fraction == 1.f || (hit.surfaceFlags & SURF_SKY));
}

void DrawDust(const refdef_t &view, const STDaylight &sun, bool sample) {
    if (sun.dust <= 0.f) return;
    const qhandle_t shader = RE_RegisterShader("st/weather/mote");
    constexpr float cell = 84.f, range = 220.f;
    const int cx = (int)std::floor(view.vieworg[0]/cell), cy = (int)std::floor(view.vieworg[1]/cell);
    const int cz = (int)std::floor(view.vieworg[2]/cell);
    const float seconds = view.time*.001f;
    for (int z=cz-2; z<=cz+2; ++z) for (int y=cy-3; y<=cy+3; ++y) for (int x=cx-3; x<=cx+3; ++x) {
        const unsigned cellId = (unsigned)x*73856093u ^ (unsigned)y*19349663u ^ (unsigned)z*83492791u;
        for (unsigned n=0; n<5; ++n) {
            const unsigned seed = WeatherHash(cellId + n*2654435761u);
            if (WeatherUnit(seed+8) >= sun.dust) continue;
            const float phase = WeatherUnit(seed+3)*6.283185f;
            vec3_t p = {(x+WeatherUnit(seed))*cell+8.f*std::sin(seconds*.21f+phase),
                        (y+WeatherUnit(seed+1))*cell+7.f*std::cos(seconds*.26f+phase),
                        (z+WeatherUnit(seed+2))*cell+6.f*std::sin(seconds*.32f+phase)};
            vec3_t d, left, up;
            VectorSubtract(p,view.vieworg,d);
            const float depth = DotProduct(d,view.viewaxis[0]), dist2=DotProduct(d,d);
            if (depth < 7.f || dist2 > range*range || std::fabs(DotProduct(d,view.viewaxis[1]))>depth*1.4f ||
                std::fabs(DotProduct(d,view.viewaxis[2]))>depth*1.2f || (sample && p[2]<1.f)) continue;
            if (!sample && (ri.CM_PointContents(p,0) & (CONTENTS_SOLID|CONTENTS_WATER|CONTENTS_LAVA|CONTENTS_SLIME))) continue;
            const float size = .38f+.99f*WeatherUnit(seed+4);
            VectorScale(view.viewaxis[1],size,left);
            VectorScale(view.viewaxis[2],size*(.69f+.23f*std::sin(phase+seconds*.7f)),up);
            const float falloff = Com_Clamp(0.f,1.f,(range-std::sqrt(dist2))/54.f)*Com_Clamp(0.f,1.f,(depth-7.f)/15.f);
            const float glint = .78f+.22f*std::sin(phase+seconds*.8f);
            WeatherQuad(shader,p,left,up,224,208,172,(byte)(falloff*glint*(sun.active ? 64.f+113.f*sun.daylight : 152.f)));
        }
    }
}

// A soft contact silhouette projected along the same world-space sun vector.
// The stationary room has a real z=0 floor but has no collision BSP.
void DrawContactShadows(const refdef_t &view, const STDaylight &sun, bool sample) {
    if (!sun.active || sun.daylight <= 0.f || sun.shadow <= 0.f || !R_STActorSunShadows()) return;
    const qhandle_t material = RE_RegisterShader("st/weather/suncontact");
    const vec3_t zero = {};
    for (int i=0; i<tr.refdef.num_entities; ++i) {
        const auto &e=tr.refdef.entities[i].e;
        if (e.reType != RT_MODEL || !e.ghoul2 || (e.renderfx & (RF_DEPTHHACK|RF_FIRST_PERSON|RF_DISTORTION)) ||
            (!sample && ((e.renderfx & (RF_NOSHADOW|RF_FORCE_ENT_ALPHA)) || DistanceSquared(view.vieworg,e.origin)>950.f*950.f))) continue;
        vec3_t ground={e.origin[0],e.origin[1],0}, normal={0,0,1};
        if (!sample) {
            vec3_t start,end;
            VectorCopy(e.origin,start); start[2]+=4.f;
            if (!OutsideTowardSun(start,sun.direction)) continue;
            VectorCopy(start,end); end[2]-=135.f;
            trace_t hit;
            ri.CM_BoxTrace(&hit,start,end,zero,zero,0,CONTENTS_SOLID|CONTENTS_TERRAIN,0);
            if (hit.startsolid || hit.fraction>=1.f || hit.plane.normal[2]<.70f || (hit.surfaceFlags&(SURF_NOMARKS|SURF_SKY|SURF_NODRAW))) continue;
            VectorCopy(hit.endpos,ground); VectorCopy(hit.plane.normal,normal);
        }
        const float denom=DotProduct(normal,sun.direction);
        if (denom<.09f) continue;
        const float scale=e.modelScale[2] > .05f ? e.modelScale[2] : 1.f;
        vec3_t p0,p1,across,along,center,d;
        VectorCopy(e.origin,p0); p0[2]-=22.f*scale;
        VectorCopy(e.origin,p1); p1[2]+=32.f*scale;
        for (float *point : {p0,p1}) {
            VectorSubtract(point,ground,d);
            VectorMA(point,-DotProduct(d,normal)/denom,sun.direction,point);
            VectorMA(point,.32f,normal,point);
        }
        VectorSubtract(p1,p0,along);
        if (VectorNormalize(along)<.01f) VectorSet(along,1,0,0);
        CrossProduct(normal,along,across); VectorNormalize(across);
        VectorScale(across,16.f*scale,across);
        VectorAdd(p0,p1,center); VectorScale(center,.5f,center);
        VectorScale(along,-(.5f*Distance(p0,p1)+9.f*scale),along);
        WeatherQuad(material,center,across,along,18,17,21,(byte)(190.f*sun.shadow*sun.daylight));
    }
}
}

void R_RegisterDaylight() { RegisterDaylight(); }

const char *R_DaylightShader(const char *name) {
    if (!Q_stricmp(name,"st/weather/sundisc"))
        return "{\ncull none\nnopicmip\n{\nclampmap gfx/stweather/sundisc\nblendFunc GL_SRC_ALPHA GL_ONE\nrgbGen vertex\nalphaGen vertex\n}\n}";
    if (!Q_stricmp(name,"st/weather/mote"))
        return "{\ncull none\nnopicmip\n{\nclampmap gfx/stweather/mote\nblendFunc blend\nrgbGen vertex\nalphaGen vertex\n}\n}";
    if (!Q_stricmp(name,"st/weather/suncontact"))
        return "{\ncull none\nnopicmip\npolygonOffset\nsort decal\n{\nclampmap gfx/stweather/suncontact\nblendFunc blend\nrgbGen vertex\nalphaGen vertex\n}\n}";
    return nullptr;
}

void R_DaylightEntity(const trRefdef_t *scene, const vec3_t p, vec3_t ambient, vec3_t direct, vec3_t dir) {
    if (tr.world && !(scene->rdflags & (RDF_NOWORLDMODEL|RDF_SKYBOXPORTAL|RDF_AUTOMAP))) {
        const float indirect=R_STIndirectLight(), floor=255.f*R_STAmbientFill();
        for (int i=0;i<3;++i) ambient[i]=std::max(floor,ambient[i]*indirect);
    }
    const auto &sun=scene->stDaylight;
    if (!sun.active) return;
    const bool sample = (scene->rdflags & RDF_ST_SETUP_PREVIEW) != 0;
    const bool clear = sun.daylight>0.f && (sample || OutsideTowardSun(p,sun.direction));
    for (int i=0;i<3;++i) {
        ambient[i]*=sun.ambient[i];
        direct[i]*=.70f+.24f*sun.daylight;
        if (clear) direct[i]+=130.f*sun.daylight*sun.direct[i];
    }
    if (clear) {
        VectorMA(dir,2.4f*sun.daylight,sun.direction,dir);
        VectorNormalize(dir);
    }
}

static void R_AddDaylight(const refdef_t &view) {
    const bool sample = (view.rdflags & (RDF_NOWORLDMODEL|RDF_ST_SETUP_PREVIEW))==(RDF_NOWORLDMODEL|RDF_ST_SETUP_PREVIEW);
    auto sun = SceneDaylight(view,sample);
#ifdef ST_WEATHER_REND2
    if (!sample && !r_sunShadows->integer) sun.shadow=0.f;
#endif
    tr.refdef.stDaylight = sun;
#ifndef ST_WEATHER_REND2
    if (!sample && !(view.rdflags&(RDF_NOWORLDMODEL|RDF_SKYBOXPORTAL))) R_RequestSunAtlas(sun,view.vieworg);
#endif
    if (sun.active && !tr.stSunDisc)
        tr.stSunDisc=R_GetShaderByHandle(RE_RegisterShader("st/weather/sundisc"));
    if (sun.active && sample) {
        const auto floor=RE_RegisterShaderNoMip("st/weather/previewfloor");
        for (int i=r_firstScenePoly;i<r_numpolys;++i) {
            auto &poly=backEndData->polys[i];
            if (poly.hShader!=floor) continue;
            for (int j=0;j<poly.numVerts;++j)
                for (int c=0;c<3;++c)
                    poly.verts[j].modulate[c]=(byte)Com_Clamp(0.f,255.f,poly.verts[j].modulate[c]*
                        (sun.ambient[c]+sun.direct[c]*sun.daylight*Q_max(0.f,sun.direction[2])));
        }
    }
#ifdef ST_WEATHER_REND2
    if (sun.active) {
        VectorCopy(sun.direction,tr.refdef.sunDir);
        tr.refdef.colorScale *= .47f+.53f*sun.daylight;
        for (int i=0;i<3;++i) {
            tr.refdef.sunCol[i]=sun.daylight*sun.direct[i];
            tr.refdef.sunAmbCol[i]=1.f-.56f*sun.shadow*sun.daylight;
        }
    }
    if (sample || !r_sunlightMode->integer || !r_depthPrepass->integer)
#endif
        DrawContactShadows(view,sun,sample);
    if (!(view.rdflags & RDF_SKYBOXPORTAL)) DrawDust(view,sun,sample);
}
