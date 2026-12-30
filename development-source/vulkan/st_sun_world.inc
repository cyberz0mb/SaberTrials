// A local orthographic sunlight depth map for the Vulkan fixed-function material
// backend. Stationary BSP geometry casts into the atlas, regardless of camera PVS.
// Only visible BSP receivers run the depth-tested lighting pass. Shader stages,
// model skinning, lightmaps, glow and the HDR presentation pipeline stay native.
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>
#include "game/surfaceflags.h"

namespace {
#include "st_sun_cutout.inc"
int SunMapSize=512;
float SunRadius=1536.f;
struct SunTriangle { vec3_t p[3], normal; };
struct SunSurface {
    size_t first,count;
    vec3_t mins,maxs;
    const SunCutout *cutout;
    image_t *emission;
    uint32_t alphaTest;
    size_t firstUV;
};
struct LightPoint { float x,y,z; };
std::vector<SunTriangle> sunTriangles;
std::unordered_map<const surfaceType_t *,SunSurface> sunSurfaces;
std::vector<SunTexcoords> sunEmissionCoords;
image_t *sunBatchEmission;
std::vector<unsigned short> sunDepth;
std::vector<byte> sunPixels;
vec3_t sunCenter, sunAxis[3];
bool sunGeometryReady, sunAtlasReady, sunRequested;
STDaylight requestedSun;
vec3_t requestedEye;
image_t *sunDepthImage;

void AddSunTriangle(const float *a,const float *b,const float *c,const float *faceNormal,SunSurface &s,
                    const float *stA,const float *stB,const float *stC) {
    vec3_t ba,ca,n;
    VectorSubtract(b,a,ba); VectorSubtract(c,a,ca); CrossProduct(ba,ca,n);
    if (VectorNormalize(n)<.00001f) return;
    if (DotProduct(n,faceNormal)<0.f) VectorInverse(n);
    SunTriangle t;
    VectorCopy(n,t.normal);
    VectorCopy(a,t.p[0]); VectorCopy(b,t.p[1]); VectorCopy(c,t.p[2]);
    for (const auto &p:t.p) AddPointToBounds(p,s.mins,s.maxs);
    sunTriangles.push_back(t);
    if (s.cutout) {
        SunTexcoords uv = {{{stA[0],stA[1]}, {stB[0],stB[1]}, {stC[0],stC[1]}}};
        sunCutoutCoords.push_back(uv);
    } else if (s.emission) {
        sunEmissionCoords.push_back({{{stA[0],stA[1]}, {stB[0],stB[1]}, {stC[0],stC[1]}}});
    }
}

void BuildSunGeometry() {
    sunTriangles.clear(); sunSurfaces.clear(); sunEmissionCoords.clear(); ClearSunCutouts();
    const auto &world=tr.world->bmodels[0];
    for (int i=0;i<world.numSurfaces;++i) {
        const auto &ms=world.firstSurface[i];
        const auto *shader=ms.shader;
        if (!ms.data || !shader || shader->isSky || shader->numDeforms ||
            (shader->surfaceFlags&(SURF_SKY|SURF_NODRAW)) || shader->useDistortion || !shader->numUnfoggedPasses) continue;
        if (!shader->stages[0] || (shader->sort!=SS_OPAQUE && shader->sort!=SS_SEE_THROUGH)) continue;
        SunSurface range{};
        const auto &stage = *shader->stages[0];
        range.alphaTest = stage.stateBits & GLS_ATEST_BITS;
        if (range.alphaTest) {
            range.cutout = GetSunCutout(stage);
            if (!range.cutout) continue;
            range.firstUV = sunCutoutCoords.size();
        } else if (shader->sort!=SS_OPAQUE) continue;
        else if (shader->stEmissionImage) {
            range.emission = shader->stEmissionImage;
            range.firstUV = sunEmissionCoords.size();
        }
        range.first=sunTriangles.size(); ClearBounds(range.mins,range.maxs);
        if (*ms.data==SF_FACE) {
            const auto &s=*reinterpret_cast<const srfSurfaceFace_t*>(ms.data);
            const int *idx=reinterpret_cast<const int*>(reinterpret_cast<const byte*>(&s)+s.ofsIndices);
            for(int k=0;k+2<s.numIndices;k+=3) {
                const float *a=s.points[idx[k]], *b=s.points[idx[k+1]], *c=s.points[idx[k+2]];
                AddSunTriangle(a,b,c,s.plane.normal,range,a+3,b+3,c+3);
            }
        } else if (*ms.data==SF_TRIANGLES) {
            const auto &s=*reinterpret_cast<const srfTriangles_t*>(ms.data);
            for(int k=0;k+2<s.numIndexes;k+=3) {
                const auto &a=s.verts[s.indexes[k]];
                const auto &b=s.verts[s.indexes[k+1]], &c=s.verts[s.indexes[k+2]];
                AddSunTriangle(a.xyz,b.xyz,c.xyz,a.normal,range,a.st,b.st,c.st);
            }
        } else if (*ms.data==SF_GRID) {
            const auto &s=*reinterpret_cast<const srfGridMesh_t*>(ms.data);
            for(int y=1;y<s.height;++y) for(int x=1;x<s.width;++x) {
                const auto *v=s.verts+(y-1)*s.width+x-1;
                AddSunTriangle(v[0].xyz,v[1].xyz,v[s.width].xyz,v[0].normal,range,v[0].st,v[1].st,v[s.width].st);
                AddSunTriangle(v[1].xyz,v[s.width+1].xyz,v[s.width].xyz,v[1].normal,range,v[1].st,v[s.width+1].st,v[s.width].st);
            }
        }
        range.count=sunTriangles.size()-range.first;
        if (range.count) sunSurfaces.emplace(ms.data,range);
    }
    sunGeometryReady=true;
}

LightPoint SunProject(const vec3_t point) {
    vec3_t d; VectorSubtract(point,sunCenter,d);
    return {(.5f+.5f/SunRadius*DotProduct(d,sunAxis[0]))*SunMapSize,
            (.5f+.5f/SunRadius*DotProduct(d,sunAxis[1]))*SunMapSize,
            Com_Clamp(1.f,65534.f,32768.f+DotProduct(d,sunAxis[2]))};
}

void RasterSunTriangle(const SunTriangle &t,const SunCutout *cutout,uint32_t alphaTest,const SunTexcoords *uv) {
    const auto a=SunProject(t.p[0]),b=SunProject(t.p[1]),c=SunProject(t.p[2]);
    const int left=std::max(0,(int)std::floor(std::min({a.x,b.x,c.x})));
    const int top=std::max(0,(int)std::floor(std::min({a.y,b.y,c.y})));
    const int right=std::min(SunMapSize-1,(int)std::floor(std::max({a.x,b.x,c.x})));
    const int bottom=std::min(SunMapSize-1,(int)std::floor(std::max({a.y,b.y,c.y})));
    const float bx=b.x-a.x,by=b.y-a.y,cx=c.x-a.x,cy=c.y-a.y,det=bx*cy-by*cx;
    if (left>right || top>bottom || std::fabs(det)<.0001f) return;
    const float inv=1.f/det,db=b.z-a.z,dc=c.z-a.z;
    for(int y=top;y<=bottom;++y) {
        const float dy=y+.5f-a.y, dx=left+.5f-a.x;
        float u=(dx*cy-dy*cx)*inv,v=(bx*dy-by*dx)*inv;
        for(int x=left;x<=right;++x,u+=cy*inv,v-=by*inv) {
            if (u<0.f || v<0.f || u+v>1.f) continue;
            auto &z=sunDepth[y*SunMapSize+x];
            const auto depth=(unsigned short)Com_Clamp(1.f,65534.f,a.z+u*db+v*dc);
            if (depth>z && (!cutout || SunCutoutCasts(*cutout,alphaTest,*uv,u,v))) z=depth;
        }
    }
}

void UpdateSunAtlas(const STDaylight &sun,const vec3_t eye) {
    if (!sunGeometryReady) BuildSunGeometry();
    const float radius=R_STShadowDistance();
    if (SunRadius!=radius) { SunRadius=radius; sunAtlasReady=false; }
    if (sunAtlasReady && sun.daylight<=0.f) return;
    if (sunAtlasReady && DistanceSquared(sunCenter,eye)<96.f*96.f &&
        DotProduct(sunAxis[2],sun.direction)>.999992f) return;
    VectorCopy(eye,sunCenter); VectorCopy(sun.direction,sunAxis[2]);
    // Use a consistent basis across noon and across the horizon.
    const vec3_t north={0,1,0};
    CrossProduct(north,sunAxis[2],sunAxis[0]); VectorNormalize(sunAxis[0]);
    CrossProduct(sunAxis[2],sunAxis[0],sunAxis[1]);
    for (int i=0;i<2;++i) {
        const float pitch=2.f*SunRadius/SunMapSize, coordinate=DotProduct(sunCenter,sunAxis[i]);
        VectorMA(sunCenter,std::round(coordinate/pitch)*pitch-coordinate,sunAxis[i],sunCenter);
    }
    sunDepth.assign(SunMapSize*SunMapSize,0);
    if (sun.daylight>0.f) for (const auto &entry:sunSurfaces) {
        const auto &s=entry.second;
        vec3_t center,half;
        VectorAdd(s.mins,s.maxs,center); VectorScale(center,.5f,center); VectorSubtract(center,sunCenter,center);
        VectorSubtract(s.maxs,s.mins,half); VectorScale(half,.5f,half);
        bool outside=false;
        for (int a=0;a<2;++a) {
            const float extent=std::fabs(sunAxis[a][0])*half[0]+std::fabs(sunAxis[a][1])*half[1]+std::fabs(sunAxis[a][2])*half[2];
            if (std::fabs(DotProduct(center,sunAxis[a]))>SunRadius+extent) outside=true;
        }
        if (!outside) for (size_t j=0;j<s.count;++j) {
            const auto *uv=s.cutout ? &sunCutoutCoords[s.firstUV+j] : nullptr;
            RasterSunTriangle(sunTriangles[s.first+j],s.cutout,s.alphaTest,uv);
        }
    }
    sunPixels.resize(SunMapSize*SunMapSize*4);
    for (size_t i=0;i<sunDepth.size();++i) {
        sunPixels[i*4]=sunDepth[i]>>8;
        sunPixels[i*4+1]=(byte)sunDepth[i];
        sunPixels[i*4+2]=0; sunPixels[i*4+3]=255;
    }
    if (!sunDepthImage) {
        const auto flags=IMGFLAG_LIGHTMAP|IMGFLAG_CLAMPTOEDGE|IMGFLAG_NO_COMPRESSION|IMGFLAG_NOLIGHTSCALE|IMGFLAG_NOSCALE;
        sunDepthImage=R_CreateImage("*stSunDepth",sunPixels.data(),SunMapSize,SunMapSize,flags);
    } else {
        vk_upload_image_data(sunDepthImage,0,0,SunMapSize,SunMapSize,1,sunPixels.data(),(int)sunPixels.size(),qtrue);
    }
    sunAtlasReady=true;
}

void FlushSunReceivers() {
    if (!tess.numIndexes) return;
    tess.svars.texcoordPtr[0]=tess.texCoords[0];
    if (sunBatchEmission) {
        vk_select_texture(2);
        vk_bind(sunBatchEmission);
        vk_select_texture(0);
        tess.svars.texcoordPtr[1] = tess.texCoords[1];
    }
    vk_bind_pipeline(sunBatchEmission ? vk.std_pipeline.sun_emission : vk.std_pipeline.sun_receiver);
    vk_bind_index(); vk_bind_geometry(TESS_XYZ|TESS_RGBA0|TESS_ST0|(sunBatchEmission ? TESS_ST1 : 0));
    vk_draw_geometry(DEPTH_RANGE_NORMAL,qtrue);
    tess.numVertexes=tess.numIndexes=0;
}

void DrawSunWorld(drawSurf_t *surfs,int count) {
    const auto &sun=backEnd.refdef.stDaylight;
    if (!sun.active || (backEnd.refdef.rdflags & (RDF_NOWORLDMODEL|RDF_SKYBOXPORTAL)) || !tr.world ||
        vk.renderPassIndex!=RENDER_PASS_MAIN || backEnd.refractionFill || backEnd.isGlowPass) return;
    if (!sunAtlasReady || sunSurfaces.empty() || !sunDepthImage) return;
#ifdef USE_VBO
    VBO_UnBind();
    tess.vbo_model=nullptr; tess.ibo_model=nullptr;
#endif
    Com_Memcpy(vk_world.modelview_transform,backEnd.viewParms.world.modelViewMatrix,64);
    vk_update_mvp(nullptr); vk_bind(sunDepthImage);
    sunBatchEmission = nullptr;
    const float light[8]={sun.ambient[0],sun.ambient[1],sun.ambient[2],sun.shadow,
                         sun.direct[0],sun.direct[1],sun.direct[2],sun.daylight};
    qvkCmdPushConstants(vk.cmd->command_buffer,vk.pipeline_layout,VK_SHADER_STAGE_FRAGMENT_BIT,64,sizeof(light),light);
    tess.numVertexes=tess.numIndexes=0;
    for (int i=0;i<count;++i) {
        const auto found=sunSurfaces.find(surfs[i].surface);
        if (found==sunSurfaces.end()) continue;
        const auto &s=found->second;
        // The original shader draws the grate. Repainting it as an opaque
        // receiver could darken a wall visible through its holes.
        if (s.cutout) continue;
        if (s.emission != sunBatchEmission) {
            FlushSunReceivers();
            sunBatchEmission = s.emission;
        }
        for (size_t n=s.first;n<s.first+s.count;++n) {
            const auto &t=sunTriangles[n];
            if (tess.numVertexes+3>=SHADER_MAX_VERTEXES || tess.numIndexes+3>=SHADER_MAX_INDEXES) FlushSunReceivers();
            const byte incidence=(byte)(255.f*Com_Clamp(0.f,1.f,DotProduct(sun.direction,t.normal)));
            for (int corner=0; corner<3; ++corner) {
                const auto &p=t.p[corner];
                const int j=tess.numVertexes++;
                const auto uv=SunProject(p);
                VectorCopy(p,tess.xyz[j]); tess.xyz[j][3]=1.f;
                tess.texCoords[0][j][0]=uv.x/SunMapSize; tess.texCoords[0][j][1]=uv.y/SunMapSize;
                if (s.emission) {
                    const float *st = sunEmissionCoords[s.firstUV+n-s.first].st[corner];
                    tess.texCoords[1][j][0] = st[0];
                    tess.texCoords[1][j][1] = st[1];
                }
                unsigned z=(unsigned)(uv.z+.5f);
                Vector4Set(tess.svars.colors[0][j],z>>8,z&255,incidence,255);
                tess.indexes[tess.numIndexes++]=j;
            }
        }
    }
    FlushSunReceivers();
}
}

void R_SunWorldLoaded() {
    static constexpr int resolutions[]={256,512,768,1024};
    SunMapSize=resolutions[Com_Clampi(0,3,r_stSunShadowQuality->integer)];
    sunRequested=sunGeometryReady=sunAtlasReady=false;
    sunTriangles.clear(); sunSurfaces.clear(); sunEmissionCoords.clear(); ClearSunCutouts();
}
void R_SunImagesReset() { sunDepthImage=nullptr; sunAtlasReady=false; }

void R_RequestSunAtlas(const STDaylight &sun,const vec3_t eye) {
    requestedSun=sun; VectorCopy(eye,requestedEye); sunRequested=sun.active;
}
void RB_PrepareSunAtlas() {
    if(!sunRequested || !tr.world) return;
    // Use the engine's regular texture transfer and semaphore before it begins
    // recording the frame. Starting a second transfer inside a render pass would
    // conflict with concurrent sky, model or map uploads.
    UpdateSunAtlas(requestedSun,requestedEye);
    sunRequested=false;
}
