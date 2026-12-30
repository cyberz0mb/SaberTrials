// Poses arrive from the local cgame through the existing in-process world
// effect callback. None of these contacts are sent to the multiplayer server.
struct SurfaceContact { vec3_t point{}; float yaw=0.f, scale=1.f; int side=0, time=0; };
struct SurfaceTrack {
    int birth=0,end=0;
    enum Kind { Sand, Powder, Water, Dust } kind=Sand;
    bool impact=false,stamp=false,splash=false;
    float light=1.f;
    vec3_t point{},normal{},front{},side{};
    vec3_t clipped[48]{}; markFragment_t pieces[12]{};
    int count=0; unsigned seed=0;
};
SurfaceContact pendingContacts[24];
SurfaceTrack surfaceTracks[192];
unsigned pendingFirst,pendingCount,nextTrack;
int lastContactTime=-1;
int wetSoleUntil=-1;
void ResetSurfaceWeather(bool manual=false) {
    surfaceFilm=SurfaceFilm{}; surfaceBuildCursor=0;
    if (manual && surfaceTimeline.source>=0) {
        surfaceTimeline.base=SurfaceFilm{};
        surfaceTimeline.resetAt=ST_WeatherFrame().time;
    } else surfaceTimeline=SurfaceTimeline{};
    for (auto &row:surfacePatches) for (auto &p:row) p.valid=false;
    for (auto &a:actorFilms) a=ActorSurfaceFilm{};
    for (auto &mark:surfaceTracks) mark.end=0;
    nextTrack=pendingCount=pendingFirst=0; lastContactTime=wetSoleUntil=-1;
}
bool ReceiveSurfaceContact(const char *command) {
    if (!command || std::strncmp(command,"stfxcontact ",12)) return false;
    SurfaceContact contact; char trailing;
    if (std::sscanf(command+12,"%d %d %f %f %f %f %f %c",&contact.time,&contact.side,&contact.yaw,&contact.scale,
                    &contact.point[0],&contact.point[1],&contact.point[2],&trailing)!=7 ||
        contact.time<0 || contact.side<0 || contact.side>2 || !(contact.scale>=.10f && contact.scale<=5.f) ||
        !std::isfinite(contact.yaw) || std::fabs(contact.yaw)>3600.f) return true;
    for (float p:contact.point) if (!std::isfinite(p) || std::fabs(p)>131072.f) return true;
    if (pendingCount>=ARRAY_LEN(pendingContacts)) return true;
    pendingContacts[(pendingFirst+pendingCount++)%ARRAY_LEN(pendingContacts)]=contact;
    return true;
}
void PlaceSurfaceTrack(const refdef_t &view,const SurfaceContact &c) {
    if (view.time<c.time-50 || view.time-c.time>450) return;
    const bool impact=c.side==2;
    vec3_t start,end;
    VectorCopy(c.point,start); start[2]+=impact ? 5.f : 7.f*c.scale;
    VectorCopy(c.point,end); end[2]-=impact ? 18.f : 30.f*c.scale;
    if (DistanceSquared(view.vieworg,c.point)>(impact ? 720.f*720.f : 220.f*220.f)) return;
    if (impact) {
        vec3_t delta; VectorSubtract(c.point,view.vieworg,delta);
        if (DotProduct(view.viewaxis[0],delta)<.40f*VectorLength(delta) || !FogLightVisible(view,start)) return;
    }
    const vec3_t zero={};
    trace_t hit; ri.CM_BoxTrace(&hit,start,end,zero,zero,0,WeatherCoverMask,0);
    if (hit.fraction>=1.f || hit.startsolid || hit.allsolid || hit.plane.normal[2]<.45f ||
        (hit.surfaceFlags&(SURF_SKY|SURF_NODRAW|SURF_NOMARKS|SURF_FORCESIGHT|SURF_FORCEFIELD)) ||
        (hit.contents&(CONTENTS_SLIME|CONTENTS_LAVA))) return;
    unsigned seed=WeatherHash((unsigned)c.time ^ (unsigned)c.side*197u ^ (unsigned)ST_WeatherFrame().seed);
    if (WeatherUnit(seed+81)>=SurfaceSetting(TraceDensity)*.01f) return;
    vec3_t ground; VectorMA(hit.endpos,1.4f,hit.plane.normal,ground);
    bool outdoor=WeatherSkyAt(ground);
    int material=hit.surfaceFlags&MATERIAL_MASK;
    bool snow=material==MATERIAL_SNOW || (outdoor && SurfaceSetting(SnowCover) && surfaceFilm.snow>.055f);
    bool sand=material==MATERIAL_SAND || material==MATERIAL_MUD;
    bool water=(hit.contents&CONTENTS_WATER) || material==MATERIAL_WATER ||
               (outdoor && surfaceFilm.wet>.18f && (SurfaceSetting(WetSurfaces) || SurfaceSetting(Puddles)));
    bool splash=water;
    if (weatherBenchmarkMap) {
        splash=(hit.contents&CONTENTS_WATER) || material==MATERIAL_WATER ||
               (outdoor && FootInPuddle(hit.endpos,hit.plane.normal,material));
        if (splash && !impact) wetSoleUntil=c.time+3200;
        water=splash || (!impact && c.time<wetSoleUntil);
    }
    bool dust=material==MATERIAL_DIRT || material==MATERIAL_GRAVEL || material==MATERIAL_DRYLEAVES;
    if (!snow && !sand && !water && !dust) return;
    bool stamp=snow ? SurfaceSetting(SnowTracks)!=0.f : (sand||water) && SurfaceSetting(OtherTracks);
    if ((!stamp || impact) && !SurfaceSetting(Displacement)) return;
    // Suppress two reports of the same predicted or animated step.
    if (!impact && lastContactTime>=0 && c.time>=lastContactTime && c.time-lastContactTime<80) return;
    if (!impact) lastContactTime=c.time;
    auto &mark=surfaceTracks[nextTrack++%ARRAY_LEN(surfaceTracks)];
    mark=SurfaceTrack{}; mark.birth=view.time; mark.seed=seed; mark.impact=impact;
    mark.splash=splash;
    mark.kind=snow ? SurfaceTrack::Powder : water ? SurfaceTrack::Water : sand ? SurfaceTrack::Sand : SurfaceTrack::Dust;
    mark.stamp=stamp && !(hit.contents&CONTENTS_WATER);
    mark.end=view.time+(mark.stamp ? (int)(SurfaceSetting(TraceLife)*1000.f) : 690);
    if (weatherBenchmarkMap) {
        const auto &w=ST_WeatherFrame();
        if ((snow && (w.state==stwx::Blizzard || w.state==stwx::Snowfall)) ||
            (sand && w.state==stwx::Sandstorm))
            mark.end=mark.birth+(int)((mark.end-mark.birth)/(1.f+.012f*w.intensity));
        vec3_t ambient,direct,dir;
        if (R_LightForPoint(ground,ambient,direct,dir))
            mark.light=Com_Clamp(.16f,1.f,(ambient[1]+direct[1]*std::max(0.f,DotProduct(hit.plane.normal,dir)))/180.f);
    }
    VectorCopy(hit.endpos,mark.point); VectorCopy(hit.plane.normal,mark.normal);
    float depth=outdoor && SurfaceSetting(SnowCover) ? SurfaceDepth(mark.point,mark.normal,ST_WeatherFrame()) : 0.f;
    VectorMA(mark.point,.16f+depth*(weatherBenchmarkMap ? .86f : 1.86f),mark.normal,mark.point);
    BasisOnSurface(mark.normal,c.yaw*.01745329252f,mark.front,mark.side);
    VectorScale(mark.front,(impact ? 4.f : 5.4f)*c.scale,mark.front);
    VectorScale(mark.side,(c.side ? 1.f : -1.f)*(impact ? 4.f : 2.4f)*c.scale,mark.side);
    if (mark.stamp) mark.count=ClipSurface(hit.endpos,mark.side,mark.front,mark.normal,48,mark.clipped,12,mark.pieces,false);
}
void DrawSurfaceContacts(const refdef_t &view) {
    const auto &w=ST_WeatherFrame();
    if (!w.source || !w.traces || (!SurfaceSetting(SnowTracks) && !SurfaceSetting(OtherTracks) && !SurfaceSetting(Displacement))) {
        pendingCount=0;
        for (auto &m:surfaceTracks) m.end=0;
        return;
    }
    while (pendingCount) {
        PlaceSurfaceTrack(view,pendingContacts[pendingFirst++%ARRAY_LEN(pendingContacts)]); --pendingCount;
    }
    const int particles=(int)(1.f+(2.f+SurfaceSetting(SurfaceQuality))*w.budget);
    for (auto &m:surfaceTracks) {
        if (m.end<=view.time || m.birth>view.time || !WeatherPolyRoom()) continue;
        vec3_t delta; VectorSubtract(m.point,view.vieworg,delta);
        if (DotProduct(delta,view.viewaxis[0])< -6.f || DotProduct(delta,delta)>460.f*460.f) continue;
        float fade=stcloud::saturate((m.end-view.time)/std::min(3000.f,float(m.end-m.birth)));
        const bool powder=m.kind==SurfaceTrack::Powder, water=m.kind==SurfaceTrack::Water;
        byte tint[3]={(byte)(powder ? 53 : water ? 32 : 94),(byte)(powder ? 81 : water ? 44 : 73),(byte)(powder ? 104 : water ? 52 : 48)};
        if (weatherBenchmarkMap && !water) {
            const int surfaceColor[3]={powder ? 206 : 192,powder ? 219 : 154,powder ? 231 : 100};
            for (int j=0;j<3;++j) tint[j]=(byte)(surfaceColor[j]*m.light);
        }
        const auto material = surfaceMaterials[m.impact ? PuddleMat : FootMat];
        if (m.stamp && material && (powder ? SurfaceSetting(SnowTracks) : SurfaceSetting(OtherTracks))) {
            for (int k=0;k<m.count && WeatherPolyRoom();++k) {
                const auto &piece=m.pieces[k]; polyVert_t v[32]{};
                for(int j=0;j<piece.numPoints;++j) {
                    const float *p=m.clipped[piece.firstPoint+j];
                    VectorSubtract(p,m.point,delta);
                    VectorMA(p,.09f-DotProduct(delta,m.normal),m.normal,v[j].xyz);
                    v[j].st[0]=.5f+.5f*DotProduct(delta,m.side)/DotProduct(m.side,m.side);
                    v[j].st[1]=.5f+.5f*DotProduct(delta,m.front)/DotProduct(m.front,m.front);
                    std::copy_n(tint,3,v[j].modulate); v[j].modulate[3]=(byte)(166.f*fade);
                }
                RE_AddPolyToScene(material,piece.numPoints,v,1);
            }
        }
        float t=(view.time-m.birth)/620.f;
        if (t>=1.f || !SurfaceSetting(Displacement) || (water && !m.splash)) continue;
        if (water) {
            vec3_t a,b; VectorScale(m.side,.45f+2.7f*t,a); VectorScale(m.front,.3f+1.5f*t,b);
            WeatherQuad(rippleMaterial,m.point,a,b,175,205,220,(byte)(150.f*(1.f-t)));
        }
        for (int j=0;j<particles && WeatherPolyRoom();++j) {
            float angle=WeatherUnit(m.seed+13*j)*6.2831853f;
            float spread=(m.impact ? 20.f : 12.f)*t*(.3f+WeatherUnit(m.seed+29*j));
            vec3_t p; VectorMA(m.point,25.f*t*(1.f-t),m.normal,p);
            p[0]+=spread*std::cos(angle); p[1]+=spread*std::sin(angle);
            if (water) RainStreak(view,p,m.normal,.50f,.46f,(byte)(165.f*(1.f-t)));
            else if (powder) SnowFlake(view,p,m.seed+j,.80f,(byte)(162.f*(1.f-t)));
            else {
                vec3_t a,b; VectorScale(view.viewaxis[1],.41f+1.7f*t,a); VectorScale(view.viewaxis[2],.38f+1.4f*t,b);
                WeatherQuad(steamMaterial,p,a,b,156,128,93,(byte)(84.f*(1.f-t)));
            }
        }
    }
}
