// Material receivers belong to the loaded world. Their positions, visibility
// clusters and exposure never depend on the camera. The collision BSP is read
// only while building the field. Movers still block the airborne particles.
namespace stReceivers {
struct Sample {
    vec3_t point{}, normal{}, light{};
    float sky{}, basin{}, ridgeX{}, ridgeY{};
};
struct Face {
    Sample corners[3];
    vec3_t center{};
    float radius{}, retention{};
    int cluster{}, fog{};
    bool wall{};
};
struct Batch {
    size_t begin,end;
    vec3_t center{},mins{},maxs{};
    float radius{};
};
struct Submission {
    srfPoly_t poly{};
    float amount=-1.f, windX{},windY{};
    uint64_t lighting{};
};
struct Layer { std::vector<polyVert_t> vertices; std::vector<Submission> draws; };
struct DrawFrame {
    Layer snow,water;
};
std::vector<Face> faces;
std::vector<Batch> batches;
DrawFrame frames[2];
bool available=false;

float basinAt(const vec3_t p) {
    // Several world-space wavelengths avoid repeating the receiver tiling.
    return .48f + .23f*std::sin(.014f*p[0]+.007f*p[1]) +
           .16f*std::sin(.023f*p[1]-.004f*p[0]) + .12f*std::cos(.041f*p[0]+.031f*p[1]);
}
int materialFor(const shader_t &shader) {
    const int material=shader.surfaceFlags&MATERIAL_MASK;
    if (material) return material;
    const char *name=shader.name;
    if (std::strstr(name,"sandfloor") || !Q_stricmp(name,"textures/danger/sand")) return MATERIAL_SAND;
    if (std::strstr(name,"metal") || std::strstr(name,"cat_floor")) return MATERIAL_SOLIDMETAL;
    if (std::strstr(name,"rock") || std::strstr(name,"sandstone")) return MATERIAL_ROCK;
    return material;
}
struct Vertex { vec3_t point{},normal{}; };
// Sample the same map-space field for both triangles that share flat sand.
// Cells at different floor heights must remain separate under an overhang.
std::map<std::array<int,3>,bool> sandSky;
float sandExposure(const vec3_t point) {
    constexpr float cell=48.f;
    auto open=[&](int x,int y,int z) {
        const std::array<int,3> key{{x,y,z}};
        auto result=sandSky.emplace(key,false);
        if (result.second) {
            const vec3_t point={x*cell,y*cell,z*.125f+1.75f};
            result.first->second=WeatherStaticSkyAt(point,nullptr);
        }
        return result.first->second ? 1.f : 0.f;
    };
    const float x=point[0]/cell, y=point[1]/cell;
    const int ix=(int)std::floor(x), iy=(int)std::floor(y), z=(int)std::round(point[2]*8.f);
    const float u=x-ix, v=y-iy;
    const float lower=(1.f-u)*open(ix,iy,z)+u*open(ix+1,iy,z);
    const float upper=(1.f-u)*open(ix,iy+1,z)+u*open(ix+1,iy+1,z);
    return (1.f-v)*lower+v*upper;
}
Vertex vertex(const float *point,const float *normal) {
    Vertex v; VectorCopy(point,v.point); VectorCopy(normal,v.normal); return v;
}
Vertex middle(const Vertex &a,const Vertex &b) {
    Vertex v; VectorAdd(a.point,b.point,v.point); VectorScale(v.point,.5f,v.point);
    VectorAdd(a.normal,b.normal,v.normal); VectorNormalize(v.normal); return v;
}
void triangle(Vertex a,Vertex b,Vertex c,int fog,int material,int level=0) {
    constexpr size_t limit=64000;
    if (faces.size()>=limit || std::max(a.normal[2],std::max(b.normal[2],c.normal[2]))<-.15f) return;
    const float ab=DistanceSquared(a.point,b.point),bc=DistanceSquared(b.point,c.point),ca=DistanceSquared(c.point,a.point);
    const float longest=std::max(ab,std::max(bc,ca));
    const bool wall=a.normal[2]+b.normal[2]+c.normal[2]<.80f;
    const float spacing=wall ? 100.f : 76.f;
    if (longest>spacing*spacing && level<14) {
        if (bc==longest) { const Vertex save=a; a=b; b=c; c=save; }
        else if (ca==longest) { const Vertex save=c; c=b; b=a; a=save; }
        const auto m=middle(a,b);
        triangle(a,m,c,fog,material,level+1); triangle(m,b,c,fog,material,level+1);
        return;
    }
    Face face{}; face.retention=MaterialRetention(material); face.fog=fog; face.wall=wall;
    const Vertex vertices[3]={a,b,c}; vec3_t normal{};
    for (const auto &v:vertices) { VectorMA(face.center,1.f/3.f,v.point,face.center); VectorAdd(normal,v.normal,normal); }
    if (VectorNormalize(normal)<.01f || normal[2]<-.15f) return;
    vec3_t above; VectorMA(face.center,1.75f,normal,above);
    face.cluster=ri.CM_LeafCluster(ri.CM_PointLeafnum(above));
    if (face.cluster<0) return;
    const bool centerOpen=WeatherStaticSkyAt(above,nullptr);
    bool any=false;
    for (int i=0;i<3;++i) {
        auto &s=face.corners[i]; const auto &v=vertices[i];
        VectorCopy(v.point,s.point); VectorCopy(v.normal,s.normal);
        if (VectorNormalize(s.normal)<.01f) VectorCopy(normal,s.normal);
        // A corner on a brush seam is queried just inside this triangle.
        vec3_t probe; VectorSubtract(face.center,s.point,probe); VectorMA(s.point,.016f,probe,probe);
        VectorMA(probe,1.75f,s.normal,probe);
        if (material==MATERIAL_SAND && s.normal[2]>=.9999f) {
            s.sky=sandExposure(s.point);
        } else {
            const bool open=WeatherStaticSkyAt(probe,nullptr);
            s.sky=open ? (centerOpen ? 1.f : .58f) : (centerOpen ? .13f : 0.f);
        }
        any|=s.sky>0.f;
        s.basin=basinAt(s.point);
        s.ridgeX=std::sin(.034f*s.point[1]+.65f*std::sin(.013f*s.point[0]));
        s.ridgeY=std::sin(.029f*s.point[0]+.58f*std::cos(.012f*s.point[1]));
        vec3_t ambient,direct,dir;
        if (R_LightForPoint(probe,ambient,direct,dir)) {
            const float lambert=std::max(0.f,DotProduct(s.normal,dir));
            for (int k=0;k<3;++k) s.light[k]=Com_Clamp(.10f,1.20f,(ambient[k]+direct[k]*lambert)/195.f);
        } else VectorSet(s.light,.62f,.65f,.68f);
        face.radius=std::max(face.radius,Distance(s.point,face.center));
    }
    if (any || centerOpen) faces.push_back(face);
}
void addSurface(const msurface_t &surface) {
    const auto *shader=surface.shader;
    if (!shader || !surface.data || shader->isSky || shader->sort>SS_OPAQUE ||
        (shader->surfaceFlags&(SURF_NODRAW|SURF_SKY|SURF_FORCEFIELD|SURF_FORCESIGHT)) ||
        (shader->contentFlags&(CONTENTS_WATER|CONTENTS_LAVA|CONTENTS_SLIME))) return;
    const int m=materialFor(*shader),fog=surface.fogIndex;
    if (m==MATERIAL_GLASS || m==MATERIAL_WATER) return;
#ifdef ST_WEATHER_REND2
    if (*surface.data!=SF_FACE && *surface.data!=SF_TRIANGLES && *surface.data!=SF_GRID) return;
    const auto *s=(const srfBspSurface_t *)surface.data;
    if (!s->verts || !s->indexes) return;
    auto get=[&](int i){ const auto &v=s->verts[s->indexes[i]]; return vertex(v.xyz,v.normal); };
    for (int i=0;i+2<s->numIndexes;i+=3) triangle(get(i),get(i+1),get(i+2),fog,m);
#else
    if (*surface.data==SF_FACE) {
        const auto *s=(const srfSurfaceFace_t *)surface.data;
        const auto *index=(const int *)((const byte *)s+s->ofsIndices);
        auto get=[&](int i){ return vertex(s->points[index[i]],s->plane.normal); };
        for (int i=0;i+2<s->numIndices;i+=3) triangle(get(i),get(i+1),get(i+2),fog,m);
    } else if (*surface.data==SF_TRIANGLES) {
        const auto *s=(const srfTriangles_t *)surface.data;
        auto get=[&](int i){ const auto &v=s->verts[s->indexes[i]]; return vertex(v.xyz,v.normal); };
        for (int i=0;i+2<s->numIndexes;i+=3) triangle(get(i),get(i+1),get(i+2),fog,m);
    } else if (*surface.data==SF_GRID) {
        const auto *s=(const srfGridMesh_t *)surface.data;
        auto get=[&](int i){ return vertex(s->verts[i].xyz,s->verts[i].normal); };
        for (int y=0;y<s->height-1;++y) for (int x=0;x<s->width-1;++x) {
            const int a=y*s->width+x,b=a+1,c=a+s->width,d=c+1;
            triangle(get(a),get(c),get(b),fog,m); triangle(get(b),get(c),get(d),fog,m);
        }
    }
#endif
}
void mapLoaded() {
    faces.clear(); batches.clear(); for (auto &f:frames) f=DrawFrame{};
    available=false;
    if (!weatherBenchmarkMap || !weatherMapHasSky || !tr.world->bmodels) return;
    const auto &world=tr.world->bmodels[0];
#ifdef ST_WEATHER_REND2
    const msurface_t *first=tr.world->surfaces+world.firstSurface;
#else
    const msurface_t *first=world.firstSurface;
#endif
    for (int i=0;i<world.numSurfaces;++i) addSurface(first[i]);
    sandSky.clear();
    if (faces.empty() || faces.size()>=64000) { faces.clear(); return; }
    std::sort(faces.begin(),faces.end(),[](const Face &a,const Face &b) {
        if (a.cluster!=b.cluster) return a.cluster<b.cluster;
        if (a.fog!=b.fog) return a.fog<b.fog;
        if (a.wall!=b.wall) return a.wall<b.wall;
        const int ax=(int)std::floor(a.center[0]/256.f), bx=(int)std::floor(b.center[0]/256.f);
        if (ax!=bx) return ax<bx;
        return a.center[1]<b.center[1];
    });
    for (size_t i=0;i<faces.size();) {
        // A batch fits the smallest native tessellator and keeps the same
        // visibility, fog and material state for all its constituent faces.
        size_t end=i+1;
        while (end<faces.size() && end-i<72 && faces[end].cluster==faces[i].cluster &&
               faces[end].fog==faces[i].fog && faces[end].wall==faces[i].wall) ++end;
        Batch batch{i,end};
        ClearBounds(batch.mins,batch.maxs);
        for (size_t j=i;j<end;++j) VectorAdd(batch.center,faces[j].center,batch.center);
        VectorScale(batch.center,1.f/(end-i),batch.center);
        for (size_t j=i;j<end;++j) {
            batch.radius=std::max(batch.radius,Distance(batch.center,faces[j].center)+faces[j].radius);
            for (const auto &s:faces[j].corners) AddPointToBounds(s.point,batch.mins,batch.maxs);
        }
        batches.push_back(batch); i=end;
    }
    if (batches.size()>4096) { batches.clear(); faces.clear(); return; }
    for (auto &frame:frames) for (Layer *layer:{&frame.snow,&frame.water}) {
        layer->draws.resize(batches.size()); layer->vertices.resize(3*faces.size());
        for (size_t i=0;i<batches.size();++i) {
            const auto &b=batches[i]; auto &p=layer->draws[i].poly;
            p.surfaceType=SF_POLY; p.triangleList=true; p.fogIndex=faces[b.begin].fog;
            p.numVerts=(int)(3*(b.end-b.begin)); p.verts=&layer->vertices[3*b.begin];
        }
    }
    available=true;
    ri.Printf(PRINT_DEVELOPER,"Saber Trials weather: %d exposed world triangles in %d visibility batches on mp/ffa3\n",(int)faces.size(),(int)batches.size());
}
// Borrow only lights already selected for this view. The batch signature lets
// inactive and stationary patches retain their cached colours between frames.
struct Light { stFixtureLight_t source; uint64_t key; };
constexpr int maxLights=MAX_DLIGHTS+16;
int sceneLights(Light *out) {
    if (!r_dynamiclight->integer) return 0;
    int n=0;
    for (int i=0;i<std::min((int)MAX_DLIGHTS,tr.refdef.num_dlights);++i) {
        const auto &dl=tr.refdef.dlights[i];
        if (!(dl.radius>1.f)) continue;
        auto &s=out[n++].source;
        VectorCopy(dl.origin,s.origin); VectorCopy(dl.color,s.color);
        s.radius=dl.radius;
#ifdef ST_WEATHER_REND2
        if (dl.stFixture) VectorCopy(dl.stFixtureNormal,s.normal);
#endif
    }
#ifndef ST_WEATHER_REND2
    stFixtureLight_t lamps[16];
    const int selected=R_STCopyActiveWeatherFixtures(lamps,16);
    for (int i=0;i<selected;++i) out[n++].source=lamps[i];
#endif
    for (int i=0;i<n;++i) {
        auto &l=out[i]; const auto &s=l.source;
        uint64_t hash=1469598103934665603ULL;
        auto mix=[&](float x){ hash=(hash^(unsigned)(int)std::floor(x))*1099511628211ULL; };
        for (int k=0;k<3;++k) { mix(s.origin[k]*.25f); mix(s.color[k]*64.f); mix(s.normal[k]*16.f); }
        mix(s.radius*.125f); l.key=hash;
    }
    return n;
}
struct NearbyLights {
    const stFixtureLight_t *list[maxLights]{};
    int count{};
    uint64_t key{};
};
NearbyLights touching(const Batch &batch,const Light *lights,int count) {
    NearbyLights nearby;
    for (int i=0;i<count;++i) {
        const auto &l=lights[i]; float d2=0.f;
        for(int k=0;k<3;++k) {
            const float gap=std::max(0.f,std::max(batch.mins[k]-l.source.origin[k],l.source.origin[k]-batch.maxs[k]));
            d2+=gap*gap;
        }
        if (d2>=l.source.radius*l.source.radius) continue;
        nearby.list[nearby.count++]=&l.source; nearby.key=(nearby.key^l.key)*1099511628211ULL;
    }
    return nearby;
}
void directLight(const Face &f,const NearbyLights &nearby,vec3_t (&rgb)[3]) {
    for(int i=0;i<nearby.count;++i) {
        const auto &l=*nearby.list[i];
        const float reach=l.radius+f.radius;
        if (DistanceSquared(f.center,l.origin)>=reach*reach) continue;
        float weights[3]{}; int strongest=0;
        for(int j=0;j<3;++j) {
            const auto &s=f.corners[j]; vec3_t delta;
            VectorSubtract(l.origin,s.point,delta); const float d2=VectorLengthSquared(delta);
            const float x=d2/(l.radius*l.radius);
            if (x>=1.f || d2<.01f || s.sky<=0.f) continue;
            VectorScale(delta,1.f/std::sqrt(d2),delta);
            const float cosine=std::max(0.f,DotProduct(s.normal,delta));
            float facing=1.f;
            if (DotProduct(l.normal,l.normal)>.25f)
                facing=stcloud::smooth((.55f-DotProduct(l.normal,delta))/.9f);
            weights[j]=cosine*facing*(1.f-x)*(1.f-x)/(1.f+1.35f*x);
            if (weights[j]>weights[strongest]) strongest=j;
        }
        if (weights[strongest]<.004f) continue;
        // Reuse the corner that actually receives the most light. A centroid
        // far outside a narrow pool can be inside a different room or brush.
        const auto &s=f.corners[strongest]; vec3_t probe,zero{};
        VectorMA(s.point,1.5f,s.normal,probe);
        for(int k=0;k<3;++k) probe[k]+=.02f*(f.center[k]-s.point[k]);
        trace_t hit{}; ri.CM_BoxTrace(&hit,l.origin,probe,zero,zero,0,CONTENTS_SOLID|CONTENTS_TERRAIN,0);
        if (hit.startsolid || hit.allsolid || hit.fraction<.999f) continue;
        for(int j=0;j<3;++j) VectorMA(rgb[j],weights[j],l.color,rgb[j]);
    }
}
void fill(polyVert_t *vertices,const Face &f,bool ice,bool runoff,float amount,float windX,float windY,const NearbyLights &nearby) {
    vec3_t direct[3]{};
    directLight(f,nearby,direct);
    for (int j=0;j<3;++j) {
        const auto &s=f.corners[j]; auto &v=vertices[j];
        const float slope=stcloud::smooth((s.normal[2]-.30f)/.62f);
        const float drift=.11f*(windX*s.ridgeX+windY*s.ridgeY);
        const float deposit=Com_Clamp(0.f,1.f,amount*(.82f+.42f*s.basin+drift));
        const float coverage=ice ? stcloud::smooth((deposit-.145f*(1.f-s.basin))/.90f)*slope : amount*(.70f+.30f*s.basin);
        VectorMA(s.point,.11f+(ice ? .80f*deposit*s.sky*slope : 0.f),s.normal,v.xyz);
        v.st[0]=s.point[0]*.0128f+s.point[1]*.0037f; v.st[1]=s.point[1]*.0128f-s.point[0]*.0037f;
        if (runoff) {
            v.st[0]=(-s.normal[1]*s.point[0]+s.normal[0]*s.point[1])/56.f;
            v.st[1]=s.point[2]/144.f;
        }
        for (int k=0;k<3;++k) {
            float value=ice ? (197.f+8.f*k)*s.light[k]*(.94f+.09f*s.basin) :
                        (runoff ? 108.f+12.f*k : 11.f+4.f*k)*s.light[k];
            v.modulate[k]=(byte)Com_Clamp(0.f,255.f,value+(ice ? 158.f : 85.f)*direct[j][k]);
        }
        const float wallWet=f.wall ? .57f+.30f*std::max(0.f,-s.normal[0]*windX-s.normal[1]*windY) : 1.f;
        v.modulate[3]=(byte)(255.f*s.sky*coverage*(ice ? .92f : wallWet*(runoff ? .72f : .47f-.16f*f.retention)));
    }
}
void submit() {
    if (!available || !ST_WeatherFrame().source || !r_drawworld->integer ||
        (tr.refdef.rdflags&(RDF_NOWORLDMODEL|RDF_SKYBOXPORTAL|RDF_AUTOMAP|RDF_HYPERSPACE))) return;
#ifdef ST_WEATHER_REND2
    if (tr.viewParms.flags&(VPF_DEPTHSHADOW|VPF_POINTSHADOW|VPF_SHADOWCASCADES)) return;
#endif
    float snow=SurfaceSetting(SnowCover) ? surfaceFilm.snow : 0.f;
    float wet=SurfaceSetting(WetSurfaces) ? stcloud::saturate(surfaceFilm.wet*.01f*SurfaceSetting(WetStrength)) : 0.f;
    if (snow<.003f && wet<.005f) return;
    const auto &weather=ST_WeatherFrame();
    const float angle=weather.windDegrees*.01745329252f;
    const float wind=stcloud::saturate(weather.wind*.01f),windX=wind*std::cos(angle),windY=wind*std::sin(angle);
    const int from=ri.CM_LeafCluster(ri.CM_PointLeafnum(tr.viewParms.ori.origin));
    const byte *pvs=from<0 ? nullptr : ri.CM_ClusterPVS(from);
    auto &frame=frames[(unsigned)tr.frameCount%2];
    const bool raining=weather.source==stwx::Map ? R_MapRainMode()!=0 :
                       weather.state==stwx::Rainfall || weather.state==stwx::Thunderstorm;
    const bool runoff=raining && SurfaceSetting(Runoff) && weatherWallFilm;
    Light lights[maxLights]{};
    const int lightCount=sceneLights(lights);
    for (size_t i=0;i<batches.size();++i) {
        const auto &group=batches[i]; const auto &f=faces[group.begin];
        if ((f.wall && wet<.005f) || (pvs && !(pvs[f.cluster>>3]&(1<<(f.cluster&7)))) ||
            R_CullPointAndRadius(group.center,group.radius)==CULL_OUT) continue;
        const auto nearby=touching(group,lights,lightCount);
        for (int layer=0;layer<2;++layer) {
            const bool ice=layer==1;
            const float amount=ice ? snow : wet;
            if (amount<.005f || (f.wall && ice)) continue;
            auto &buffer=ice ? frame.snow : frame.water;
            auto &sub=buffer.draws[i];
            const bool streams=runoff && f.wall;
            const auto shader=streams ? weatherWallFilm : surfaceMaterials[ice ? IceMat : WetMat];
            if (sub.poly.hShader!=shader || sub.lighting!=nearby.key || std::fabs(sub.amount-amount)>.0015f ||
                std::fabs(sub.windX-windX)>.0015f || std::fabs(sub.windY-windY)>.0015f) {
                sub.amount=amount; sub.windX=windX; sub.windY=windY; sub.poly.hShader=shader; sub.lighting=nearby.key;
                for (size_t j=group.begin;j<group.end;++j)
                    fill(&buffer.vertices[3*j],faces[j],ice,streams,amount,windX,windY,nearby);
            }
            auto *sh=R_GetShaderByHandle(sub.poly.hShader);
#ifdef ST_WEATHER_REND2
            R_AddDrawSurf((surfaceType_t *)&sub.poly,REFENTITYNUM_WORLD,sh,f.fog,qfalse,qfalse,0);
#else
            R_AddDrawSurf((surfaceType_t *)&sub.poly,sh,f.fog,qfalse);
#endif
        }
    }
}
} // namespace stReceivers
