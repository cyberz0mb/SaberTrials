// The view selects nearby lamps only. Their stationary six-face maps stay
// cached as the camera moves, while visible and off-camera animated casters
// share the Ghoul2 pose snapshots already used by sunlight.
#include <map>
#include "st_ray_scene.h"
#include "st_ray_gpu.inc"
namespace {
#include "st_fixture_cube.inc"
#include "st_ray_bounce.inc"
constexpr int FixtureCount = 16;
constexpr int BounceCount = 8;
constexpr int FixtureStaticSize = 128;
constexpr int FixtureMovingSize = 64;
struct FixtureSelection {
    int id;
    stFixtureLight_t light;
    float radius, score, fade;
};
struct FixtureSlot {
    int id = -1;
    float radius = 0, fade = 0;
    stFixtureLight_t light{};
    image_t *stationary = nullptr, *moving = nullptr;
    bool selected = false, staticValid = false, movingValid = false;
    uint64_t movingKey = 0;
    std::vector<const SunSurface *> receivers;
};
struct FixtureActorPart {
    size_t first, end;
    vec3_t mins, maxs;
    uint64_t poseKey;
};
struct FixtureBrush {
    const bmodel_t *model;
    vec3_t origin, axis[3], mins, maxs;
    uint64_t poseKey;
};
FixtureSlot fixtureSlots[FixtureCount+BounceCount];
std::vector<FixtureSelection> fixtureChoices;
std::vector<int> fixtureClusters;
std::vector<FixtureActorPart> fixtureActorParts;
std::vector<ActorVertex> fixtureActorVertices;
std::vector<unsigned> fixtureActorIndices;
std::vector<FixtureBrush> fixtureBrushes;
FixtureCube fixtureScratch;
unsigned fixtureViewStamp;
bool fixtureRequest, fixtureActive, bounceView;
float fixtureIntensity, fixtureIndirect;

static uint64_t FixtureHash(uint64_t key, uint32_t part) {
    return (key ^ part)*1099511628211ull;
}

static uint64_t FixturePoseHash(uint64_t key, const float *point) {
    for (int j=0;j<3;++j) {
        uint32_t bits;
        Com_Memcpy(&bits,point+j,sizeof(bits));
        key = FixtureHash(key,bits);
    }
    return key;
}

static bool FixtureTouches(const vec3_t source, float radius, const vec3_t mins, const vec3_t maxs) {
    float distance = 0.f;
    for (int j = 0; j < 3; ++j) {
        const float gap = std::max({0.f, mins[j]-source[j], source[j]-maxs[j]});
        distance += gap*gap;
    }
    return distance < radius*radius;
}

static void FixtureBrushPoint(const FixtureBrush &brush, const float *local, vec3_t world) {
    VectorCopy(brush.origin,world);
    for (int j=0; j<3; ++j) VectorMA(world,local[j],brush.axis[j],world);
}

static void CollectFixtureBrushes() {
    fixtureBrushes.clear();
    for (int i = 0; i < tr.refdef.num_entities; ++i) {
        const auto &e = tr.refdef.entities[i].e;
        if (e.reType != RT_MODEL || !e.hModel || (e.renderfx & (RF_NOSHADOW|RF_DEPTHHACK|RF_FORCE_ENT_ALPHA))) continue;
        const auto *model = R_GetModelByHandle(e.hModel);
        if (!model || model->type != MOD_BRUSH || !model->data.bmodel) continue;
        FixtureBrush b{};
        b.model = model->data.bmodel;
        VectorCopy(e.origin,b.origin);
        b.poseKey = FixturePoseHash(e.hModel,b.origin);
        for (int j=0;j<3;++j) {
            VectorCopy(e.axis[j],b.axis[j]);
            b.poseKey = FixturePoseHash(b.poseKey,b.axis[j]);
        }
        ClearBounds(b.mins,b.maxs);
        for (int mask=0;mask<8;++mask) {
            vec3_t corner, world;
            for (int j=0;j<3;++j) corner[j] = b.model->bounds[(mask >> j) & 1][j];
            FixtureBrushPoint(b,corner,world);
            AddPointToBounds(world,b.mins,b.maxs);
        }
        for (const auto &choice : fixtureChoices)
            if (FixtureTouches(choice.light.origin,choice.radius,b.mins,b.maxs)) { fixtureBrushes.push_back(b); break; }
    }
}

// Brush models (doors, lifts) carry their own entity transform. Their local
// BSP surfaces must never be burned into the stationary world cube.
static void RasterFixtureBrush(const FixtureBrush &brush, FixtureSlot &slot, FixtureCube &cube) {
    for (int i=0; i<brush.model->numSurfaces; ++i) {
        const auto &ms = brush.model->firstSurface[i];
        if (!ms.data || !ms.shader || ms.shader->isSky || ms.shader->useDistortion || ms.shader->numDeforms ||
            !ms.shader->stages[0] || (ms.shader->surfaceFlags & (SURF_NODRAW|SURF_SKY))) continue;
        const auto &stage = *ms.shader->stages[0];
        const unsigned test = stage.stateBits & GLS_ATEST_BITS;
        const SunCutout *mask = test ? GetSunCutout(stage) : nullptr;
        if ((test && !mask) || (!test && ms.shader->sort != SS_OPAQUE)) continue;
        auto triangle = [&](const float *a,const float *b,const float *c,
                            const float *stA,const float *stB,const float *stC) {
            vec3_t wa,wb,wc;
            FixtureBrushPoint(brush,a,wa); FixtureBrushPoint(brush,b,wb); FixtureBrushPoint(brush,c,wc);
            const SunTexcoords uv = {{{stA[0],stA[1]},{stB[0],stB[1]},{stC[0],stC[1]}}};
            RasterFixtureTriangle(cube,slot.light.origin,wa,wb,wc,mask,test,&uv);
        };
        if (*ms.data == SF_FACE) {
            const auto &s = *reinterpret_cast<const srfSurfaceFace_t *>(ms.data);
            const auto *indices = reinterpret_cast<const int *>(reinterpret_cast<const byte *>(&s) + s.ofsIndices);
            for (int j=0;j+2<s.numIndices;j+=3) {
                const auto *a=s.points[indices[j]], *b=s.points[indices[j+1]], *c=s.points[indices[j+2]];
                triangle(a,b,c,a+3,b+3,c+3);
            }
        } else if (*ms.data == SF_TRIANGLES) {
            const auto &s = *reinterpret_cast<const srfTriangles_t *>(ms.data);
            for (int j=0;j+2<s.numIndexes;j+=3) {
                const auto &a=s.verts[s.indexes[j]], &b=s.verts[s.indexes[j+1]], &c=s.verts[s.indexes[j+2]];
                triangle(a.xyz,b.xyz,c.xyz,a.st,b.st,c.st);
            }
        } else if (*ms.data == SF_GRID) {
            const auto &s = *reinterpret_cast<const srfGridMesh_t *>(ms.data);
            for (int y=1;y<s.height;++y) for (int x=1;x<s.width;++x) {
                const auto *v=s.verts+(y-1)*s.width+x-1;
                triangle(v[0].xyz,v[1].xyz,v[s.width].xyz,v[0].st,v[1].st,v[s.width].st);
                triangle(v[1].xyz,v[s.width+1].xyz,v[s.width].xyz,v[1].st,v[s.width+1].st,v[s.width].st);
            }
        }
    }
}

static void BuildFixtureSlot(FixtureSlot &slot, int index, bool shadows) {
    slot.receivers.clear();
    if (shadows) fixtureScratch.clear(index<FixtureCount ? FixtureStaticSize : 64,slot.radius);
    for (const auto &entry : sunSurfaces) {
        const auto &s = entry.second;
        if (!FixtureTouches(slot.light.origin,slot.radius,s.mins,s.maxs)) continue;
        if (s.fixtureMaterial) slot.receivers.push_back(&s);
        if (shadows) for (size_t j=0; j<s.count; ++j) {
            const auto &tri = sunTriangles[s.first+j];
            const auto *st = s.cutout ? &sunCutoutCoords[s.firstUV+j] : nullptr;
            RasterFixtureTriangle(fixtureScratch,slot.light.origin,tri.p[0],tri.p[1],tri.p[2],s.cutout,s.alphaTest,st);
        }
    }
    std::sort(slot.receivers.begin(),slot.receivers.end(),[](const SunSurface *a,const SunSurface *b) {
        if (a->fixtureMaterial != b->fixtureMaterial)
            return std::less<const textureBundle_t *>()(a->fixtureMaterial,b->fixtureMaterial);
        return a->alphaTest < b->alphaTest;
    });
    if (shadows) UploadFixtureCube(fixtureScratch,slot.stationary,va("*stFixtureStatic%i",index));
    slot.staticValid = shadows;
}

static void UpdateFixtureActors(FixtureSlot &slot, int index) {
    uint64_t key = 1469598103934665603ull;
    bool any = false;
    auto include = [&](uint64_t value) {
        key = FixtureHash(FixtureHash(key,uint32_t(value)),uint32_t(value>>32));
        any = true;
    };
    for (const auto &part : fixtureActorParts)
        if (FixtureTouches(slot.light.origin,slot.radius,part.mins,part.maxs)) include(part.poseKey);
    for (const auto &brush : fixtureBrushes)
        if (FixtureTouches(slot.light.origin,slot.radius,brush.mins,brush.maxs)) include(brush.poseKey);
    if (!any) { slot.movingValid=false; return; }
    if (slot.movingValid && slot.movingKey == key) return;
    fixtureScratch.clear(FixtureMovingSize,slot.radius);
    for (const auto &part : fixtureActorParts) {
        if (!FixtureTouches(slot.light.origin,slot.radius,part.mins,part.maxs)) continue;
        for (size_t j=part.first; j<part.end; j+=3) {
            RasterFixtureTriangle(fixtureScratch,slot.light.origin,fixtureActorVertices[fixtureActorIndices[j]].xyz,
                                  fixtureActorVertices[fixtureActorIndices[j+1]].xyz,
                                  fixtureActorVertices[fixtureActorIndices[j+2]].xyz);
        }
    }
    for (const auto &brush : fixtureBrushes) {
        if (!FixtureTouches(slot.light.origin,slot.radius,brush.mins,brush.maxs)) continue;
        RasterFixtureBrush(brush,slot,fixtureScratch);
    }
    UploadFixtureCube(fixtureScratch,slot.moving,va("*stFixtureMoving%i",index));
    slot.movingKey = key;
    slot.movingValid = true;
}

static bool LightingScene() {
    return tr.world && !backEnd.projection2D && !backEnd.isGlowPass &&
           !backEnd.refractionFill && vk.renderPassIndex == RENDER_PASS_MAIN &&
           !(backEnd.refdef.rdflags & (RDF_NOWORLDMODEL|RDF_SKYBOXPORTAL|RDF_AUTOMAP|RDF_HYPERSPACE));
}
static bool FixtureScene() { return fixtureActive && LightingScene(); }

static void BindFixture(const FixtureSlot &slot, int alphaTest, const float *tint, bool blade=false) {
    const bool reflected=slot.id < -1;
    const bool shadows = slot.staticValid && (reflected || R_STLampShadowsEnabled());
    vk_select_texture(1); vk_bind(shadows ? slot.stationary : tr.whiteImage);
    vk_select_texture(2); vk_bind(shadows && slot.movingValid ? slot.moving : tr.whiteImage);
    vk_select_texture(0);
    const float strength = (blade ? 1.f : reflected ? fixtureIndirect : fixtureIntensity) * slot.fade;
    const float light[16] = {
        slot.light.origin[0],slot.light.origin[1],slot.light.origin[2],slot.radius,
        slot.light.color[0]*strength*tint[0],slot.light.color[1]*strength*tint[1],
        slot.light.color[2]*strength*tint[2],shadows ? (slot.movingValid ? 2.f : 1.f) : 0.f,
        slot.light.normal[0],slot.light.normal[1],slot.light.normal[2],0,
        reflected ? 0.f : blade ? .5f : fixtureIndirect,float(alphaTest),reflected || R_STFFA3Lighting() ? R_STShadowSoftness() : 0.f,reflected ? 1.f : 0.f
    };
    qvkCmdPushConstants(vk.cmd->command_buffer,vk.pipeline_layout,VK_SHADER_STAGE_FRAGMENT_BIT,64,sizeof(light),light);
}

static void FlushFixtureWorld() {
    if (!tess.numIndexes) return;
    tess.svars.texcoordPtr[0] = tess.texCoords[0];
    vk_bind_pipeline(vk.std_pipeline.fixture_world);
    vk_bind_index();
    vk_bind_geometry(TESS_XYZ|TESS_NNN|TESS_ST0);
    vk_draw_geometry(DEPTH_RANGE_NORMAL,qtrue);
    tess.numVertexes = tess.numIndexes = 0;
}

static void DrawFixtureWorld(drawSurf_t *surfaces, int count) {
    if (!FixtureScene()) return;
    ++fixtureViewStamp;
    for (int i=0; i<count; ++i) {
        const auto it = sunSurfaces.find(surfaces[i].surface);
        if (it != sunSurfaces.end()) it->second.fixtureViewStamp = fixtureViewStamp;
    }
    VBO_UnBind();
    tess.vbo_model = nullptr; tess.ibo_model = nullptr;
    tess.multiDrawPrimitives = tess.numVertexes = tess.numIndexes = 0;
    shader_t *saved = tess.shader;
    tess.shader = tr.whiteShader;
    Com_Memcpy(vk_world.modelview_transform,backEnd.viewParms.world.modelViewMatrix,64);
    vk_update_mvp(nullptr);
    const vec3_t white = {1,1,1};
    for (const auto &slot : fixtureSlots) {
        if (!slot.selected || slot.fade <= 0.f) continue;
        const textureBundle_t *material = nullptr;
        int alpha = -1;
        for (const auto *surface : slot.receivers) {
            if (surface->fixtureViewStamp != fixtureViewStamp) continue;
            const int test = ST_FixtureAlphaTest(surface->alphaTest);
            if (material != surface->fixtureMaterial || alpha != test) {
                FlushFixtureWorld();
                material = surface->fixtureMaterial;
                alpha = test;
                BindFixture(slot,alpha,white);
                R_BindAnimatedImage(material);
            }
            for (size_t i=0;i<surface->count;++i) {
                const auto &tri = sunTriangles[surface->first+i];
                const auto &uv = fixtureWorldCoords[surface->firstFixtureUV+i];
                if (tess.numVertexes+3>=SHADER_MAX_VERTEXES || tess.numIndexes+3>=SHADER_MAX_INDEXES)
                    FlushFixtureWorld();
                for (int k=0;k<3;++k) {
                    const int j = tess.numVertexes++;
                    VectorCopy(tri.p[k],tess.xyz[j]); tess.xyz[j][3]=1.f;
                    VectorCopy(tri.normal,tess.normal[j]); tess.normal[j][3]=0.f;
                    tess.texCoords[0][j][0]=uv.st[k][0]; tess.texCoords[0][j][1]=uv.st[k][1];
                    tess.indexes[tess.numIndexes++]=j;
                }
            }
        }
        FlushFixtureWorld();
    }
    tess.shader = saved;
}
} // namespace

void R_ResetFixtureWorld(bool images) {
    fixtureActive = fixtureRequest = false;
    bounceView=false;
    bounce::clear();
    fixtureChoices.clear(); fixtureActorParts.clear(); fixtureBrushes.clear(); fixtureWorldCoords.clear();
    fixtureClusters.clear();
    fixtureActorVertices.clear(); fixtureActorIndices.clear();
    if (images) sunGeometryReady=false;
    for (auto &slot : fixtureSlots) {
        slot.selected = slot.staticValid = slot.movingValid = false;
        slot.id = -1;
        slot.receivers.clear();
        if (images) slot.stationary = slot.moving = nullptr;
    }
}

void R_RequestFixtures(const vec3_t eye) {
    fixtureRequest = true;
    fixtureChoices.clear(); fixtureActorParts.clear(); fixtureBrushes.clear();
    fixtureActorVertices.clear(); fixtureActorIndices.clear();
    bounceView=r_dynamiclight->integer && !r_lightmap->integer && R_STRayBounceEnabled() &&
        !(tr.refdef.rdflags & (RDF_NOWORLDMODEL|RDF_SKYBOXPORTAL|RDF_AUTOMAP|RDF_HYPERSPACE));
    if (!tr.world || !r_dynamiclight->integer || !R_STLampsEnabled() || R_STEmissionStrength() <= 0.f ||
        (tr.refdef.rdflags & (RDF_NOWORLDMODEL|RDF_SKYBOXPORTAL|RDF_AUTOMAP|RDF_HYPERSPACE))) return;
    const float reach = .25f * R_STLampReach();
    if (reach <= 0.f) return;
    const stFixtureLight_t *lights = nullptr;
    const int count = R_STFixtureLights(&lights);
    if (fixtureClusters.size() != size_t(count)) {
        fixtureClusters.resize(count);
        for (int i=0;i<count;++i) fixtureClusters[i]=ri.CM_LeafCluster(ri.CM_PointLeafnum(lights[i].origin));
    }
    const auto &world = *tr.world;
    const int viewCluster = ri.CM_LeafCluster(ri.CM_PointLeafnum(eye));
    const byte *pvs = world.vis && viewCluster>=0 && viewCluster<world.numClusters
        ? world.vis+size_t(viewCluster)*world.clusterBytes : nullptr;
    const float tanX=std::tan(Com_Clamp(5.f,85.f,tr.refdef.fov_x*.5f)*(.01745329252f));
    const float tanY=std::tan(Com_Clamp(5.f,85.f,tr.refdef.fov_y*.5f)*(.01745329252f));
    for (int i=0;i<count;++i) {
        const auto &l = lights[i];
        const float radius = l.radius*reach;
        vec3_t offset; VectorSubtract(l.origin,eye,offset);
        const float distance = VectorLength(offset);
        const float edge = std::max(0.f,distance-radius*.45f);
        if (radius < 1.f || edge >= 1536.f) continue;
        const float fade = Com_Clamp(0.f,1.f,(1536.f-edge)/224.f);
        float score=edge;
        // Lamps behind the eye still illuminate the player and foreground.
        // Beyond their reach, prioritize visible rooms over the far side of
        // a wall, and onscreen pools over distant sources behind the camera.
        if (distance > radius+96.f) {
            const int cluster=fixtureClusters[i];
            if (pvs && cluster>=0 && cluster<world.numClusters && !(pvs[cluster>>3] & (1<<(cluster&7))))
                score+=512.f;
            const float z=DotProduct(offset,tr.refdef.viewaxis[0]);
            const float x=std::fabs(DotProduct(offset,tr.refdef.viewaxis[1]));
            const float y=std::fabs(DotProduct(offset,tr.refdef.viewaxis[2]));
            const float outside=std::max({0.f,-z-radius,x-z*tanX-radius*(1.f+tanX),y-z*tanY-radius*(1.f+tanY)});
            score+=std::min(outside,768.f);
        }
        fixtureChoices.push_back({i,l,radius,score,fade});
    }
    auto before = [](const FixtureSelection &a,const FixtureSelection &b) {
        return a.score == b.score ? a.id < b.id : a.score < b.score;
    };
    if (fixtureChoices.size() > FixtureCount) {
        std::partial_sort(fixtureChoices.begin(),fixtureChoices.begin()+FixtureCount+1,fixtureChoices.end(),before);
        const float cutoff = fixtureChoices[FixtureCount].score;
        fixtureChoices.resize(FixtureCount);
        for (auto &item : fixtureChoices) if (item.score > 256.f)
            item.fade *= Com_Clamp(.04f,1.f,(cutoff-item.score)/std::max(32.f,cutoff*.12f));
    }
    if (R_STLampShadowsEnabled() && !fixtureChoices.empty()) CollectFixtureBrushes();
}

int R_STCopyActiveWeatherFixtures(stFixtureLight_t *lights,int capacity) {
    if (!fixtureRequest || !R_STLampsEnabled() || !r_dynamiclight->integer) return 0;
    const int count=std::min(capacity,(int)fixtureChoices.size());
    const float emission=R_STEmissionStrength();
    for (int i=0;i<count;++i) {
        const auto &choice=fixtureChoices[i];
        lights[i]=choice.light;
        lights[i].radius=choice.radius;
        VectorScale(choice.light.color,choice.fade*emission,lights[i].color);
    }
    return count;
}

bool R_FixtureCasterNear(const trRefEntity_t *ent) {
    if (!ent || !R_STLampShadowsEnabled() || tr.viewParms.portalView != PV_NONE ||
        (tr.refdef.rdflags & (RDF_NOWORLDMODEL|RDF_SKYBOXPORTAL|RDF_AUTOMAP|RDF_HYPERSPACE)) ||
        (ent->e.renderfx & (RF_NOSHADOW|RF_DEPTHHACK|RF_FIRST_PERSON|RF_DISTORTION|RF_FORCE_ENT_ALPHA))) return false;
    for (const auto &s : fixtureChoices) {
        const float reach = s.radius + std::max(96.f,ent->e.radius);
        if (s.fade > 0.f && DistanceSquared(ent->e.origin,s.light.origin) < reach*reach) return true;
    }
    return false;
}

bool R_FixtureShadowRoom(int count) {
    return count>0 && fixtureActorVertices.size()+size_t(count)<=131072;
}

void R_AddFixtureActor(const float *positions, int vertices, const int *indices, int triangles) {
    FixtureActorPart p{};
    p.first=fixtureActorIndices.size(); p.end=p.first+3*size_t(triangles);
    ClearBounds(p.mins,p.maxs);
    p.poseKey=uint64_t(vertices);
    const unsigned base=unsigned(fixtureActorVertices.size());
    fixtureActorVertices.resize(base+vertices);
    for (int i=0;i<vertices;++i) {
        const float *point=positions+3*i;
        VectorCopy(point,fixtureActorVertices[base+i].xyz);
        AddPointToBounds(point,p.mins,p.maxs);
        p.poseKey=FixturePoseHash(p.poseKey,point);
    }
    for (int i=0;i<triangles*3;++i) {
        fixtureActorIndices.push_back(base+indices[i]);
        p.poseKey=FixtureHash(p.poseKey,uint32_t(indices[i]));
    }
    fixtureActorParts.push_back(p);
}

static void SelectBounceLights() {
    using stRay::Vec;
    const bool hardware=ri.Cvar_VariableIntegerValue("r_stRayHardware")!=0 && ST_RayDeviceEnabled();
    if (bounce::ready && hardware!=bounce::hardwareRequested) {
        bounce::clear();
        for(int i=FixtureCount;i<FixtureCount+BounceCount;++i) fixtureSlots[i].id=-1;
    }
    if (!bounce::ready) bounce::build();
    bounce::hardwareRequested=hardware;
    const float reach=.25f*R_STLampReach();
    const float emission=R_STLampsEnabled() ? R_STEmissionStrength() : 0.f;
    if (emission>0.f && reach>0.f && reach!=bounce::lastReach) {
        bounce::traceLamps(reach);
        // IDs index the current footprints. Changing lamp reach can move them.
        for (int i=FixtureCount;i<FixtureCount+BounceCount;++i) fixtureSlots[i].id=-1;
        ri.Printf(PRINT_DEVELOPER,"Ray bounce: %d map triangles, %d reflected lamp patches\n",
                  int(bounce::scene.triangles.size()),int(bounce::lamps.size()));
    }
    const bool daylight=requestedSun.active && requestedSun.daylight>.001f;
    if (daylight && (!bounce::haveSun || stRay::dot(bounce::lastDirection,stRay::read(requestedSun.direction))<.9997f))
        bounce::traceSun(stRay::read(requestedSun.direction));
    std::vector<FixtureSelection> choices;
    auto collect=[&](const std::vector<bounce::Source> &sources,Vec gain) {
        for(const auto &s:sources) {
            auto light=s.light;
            const float distance=Distance(requestedEye,light.origin);
            if (distance>light.radius+800.f) continue;
            for(int k=0;k<3;++k) light.color[k]*=gain[k];
            const float peak=std::max({light.color[0],light.color[1],light.color[2]});
            if (peak<.001f) continue;
            vec3_t d;
            VectorSubtract(light.origin,requestedEye,d);
            const float behind=std::max(0.f,-DotProduct(tr.refdef.viewaxis[0],d)-light.radius);
            const float score=peak/(1.f+(distance*distance+3.f*behind*behind)/(light.radius*light.radius));
            choices.push_back({s.id,light,light.radius,score,1.f});
        }
    };
    if (emission>0.f && reach>0.f) collect(bounce::lamps,{emission,emission,emission});
    if (daylight) collect(bounce::sun,stRay::scale(stRay::read(requestedSun.direct),requestedSun.daylight));
    if (choices.size()>BounceCount) {
        std::partial_sort(choices.begin(),choices.begin()+BounceCount+1,choices.end(),
            [](const FixtureSelection &a,const FixtureSelection &b){return a.score==b.score ? a.id<b.id : a.score>b.score;});
        const float threshold=choices[BounceCount].score;
        choices.resize(BounceCount);
        for(auto &item:choices) item.fade=std::min(1.f,(item.score-threshold)/std::max(.0001f,threshold*.32f));
    }
    fixtureChoices.insert(fixtureChoices.end(),choices.begin(),choices.end());
}

void RB_PrepareFixtures() {
    if (!fixtureRequest) return;
    fixtureRequest = false;
    if (bounceView && tr.world) {
        const bool first=!bounce::ready;
        const int start=first ? ri.Milliseconds() : 0;
        if (!sunGeometryReady) BuildSunGeometry();
        const int geometry=first ? ri.Milliseconds() : 0;
        SelectBounceLights();
        if (first) ri.Printf(PRINT_DEVELOPER,"Ray bounce: ready in %d ms (map geometry %d ms)\n",
                             ri.Milliseconds()-start,geometry-start);
    }
    fixtureActive = !fixtureChoices.empty() && tr.world;
    for (auto &s : fixtureSlots) s.selected = false;
    if (!fixtureActive) return;
    if (!sunGeometryReady) BuildSunGeometry();
    const bool shadows = R_STLampShadowsEnabled();
    fixtureIntensity = R_STEmissionStrength();
    fixtureIndirect = R_STIndirectLight();
    for (const auto &c : fixtureChoices)
        for (auto &s : fixtureSlots) if (s.id == c.id) s.selected = true;
    for (const auto &c : fixtureChoices) {
        const bool reflected=c.id < -1;
        const int first=reflected ? FixtureCount : 0;
        const int end=reflected ? FixtureCount+BounceCount : FixtureCount;
        const bool occlude=shadows || reflected;
        int index=first;
        while (index<end && fixtureSlots[index].id!=c.id) ++index;
        if (index==end) {
            index=first;
            while (index<end && fixtureSlots[index].selected) ++index;
            if (index==end) continue;
        }
        auto &s = fixtureSlots[index];
        const bool rebuild = s.id != c.id || s.radius != c.radius || (occlude && !s.staticValid);
        s.selected = true; s.id=c.id; s.radius=c.radius; s.light=c.light; s.fade=c.fade;
        if (rebuild) { BuildFixtureSlot(s,index,occlude); s.movingValid=false; }
        if (shadows && s.fade>0.f && !reflected) UpdateFixtureActors(s,index);
        else s.movingValid=false;
    }
}

bool RB_FixtureWorldActive() { return FixtureScene(); }

void RB_DrawFixtureModel(const textureBundle_t *material, unsigned stateBits) {
    if (!material || !LightingScene() || !R_STModelPixelLightEnabled() || !backEnd.currentEntity ||
        backEnd.currentEntity==&tr.worldEntity || backEnd.currentEntity==&backEnd.entity2D) return;
    const auto &e=backEnd.currentEntity->e;
    if (e.reType != RT_MODEL || (e.renderfx & (RF_DEPTHHACK|RF_NODEPTH|RF_FORCE_ENT_ALPHA|RF_DISTORTION|
        RF_DISINTEGRATE1|RF_DISINTEGRATE2)) || tess.vbo_world_index || tess.fading) return;
    const float bound = std::max(96.f,e.radius);
    const vec3_t tint = {e.renderfx&RF_RGB_TINT ? e.shaderRGBA[0]/255.f : 1.f,
                         e.renderfx&RF_RGB_TINT ? e.shaderRGBA[1]/255.f : 1.f,
                         e.renderfx&RF_RGB_TINT ? e.shaderRGBA[2]/255.f : 1.f};
    bool boundInputs=false;
    auto draw = [&](const FixtureSlot &slot, bool blade) {
        if (!boundInputs) {
            boundInputs=true;
            // CPU-skinned material stages can use precomputed vertex colors
            // without binding the entity block. This pass always reads it.
            vk_reset_descriptor(VK_DESC_UNIFORM);
            vk_update_descriptor(VK_DESC_UNIFORM,vk.cmd->uniform_descriptor);
            vk_select_texture(0); R_BindAnimatedImage(material);
            const bool ghoul = tess.vbo_model && tess.surfType == SF_MDX;
            const bool mdv = tess.vbo_model && tess.surfType == SF_VBO_MDVMESH;
            vk_bind_pipeline(vk.std_pipeline.fixture_model[ghoul ? 1 : (mdv ? 2 : 0)]);
            tess.svars.texcoordPtr[0]=tess.texCoords[0];
            vk_bind_geometry(TESS_XYZ|TESS_ST0|TESS_NNN);
        }
        BindFixture(slot,ST_FixtureAlphaTest(stateBits),tint,blade);
        vk_draw_geometry(tess.depthRange,qtrue);
    };
    if (fixtureActive) for (const auto &slot : fixtureSlots) {
        const float range = slot.radius+bound;
        if (!slot.selected || !slot.fade || DistanceSquared(e.origin,slot.light.origin) >= range*range) continue;
        draw(slot,false);
    }
    // The lighting pass has already checked line of sight and ranked sources.
    // Reuse the mesh's posed normals, UVs, cutout and depth in the same draw.
    for (int i=0; i<backEnd.currentEntity->stBladeCount; ++i) {
        const auto &light=*backEnd.currentEntity->stBlades[i];
        FixtureSlot slot;
        slot.radius=light.radius;
        slot.fade=.92f;
        VectorCopy(light.origin,slot.light.origin);
        VectorCopy(light.color,slot.light.color);
        draw(slot,true);
    }
}
