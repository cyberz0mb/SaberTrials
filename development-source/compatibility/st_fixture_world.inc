// Read world-space emitting patches at map load. The original lightmaps and
// animated fixture materials continue to render through their normal passes.
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <tuple>
#include <vector>

namespace {
constexpr int FixtureMaskSize = 32;
struct FixtureMask {
    struct Pixel { float rgb[3] = {}; int count = 0; };
    Pixel pixels[FixtureMaskSize][FixtureMaskSize] = {};
    void load(const image_t &image) {
        byte *rgba = nullptr;
        int w = 0, h = 0;
        R_LoadImage(image.imgName, &rgba, &w, &h);
        if (!rgba) return;
        // Limit map-load work for 4K material packs. Every tile has samples
        // even when the original texture is smaller than the mask.
        for (int y=0; y<FixtureMaskSize; ++y) for (int x=0; x<FixtureMaskSize; ++x) {
            auto &p = pixels[y][x];
            const int samplesX = Com_Clampi(1,8,w/FixtureMaskSize);
            const int samplesY = Com_Clampi(1,8,h/FixtureMaskSize);
            for (int b=0;b<samplesY;++b) for (int a=0;a<samplesX;++a) {
                const int sy = (int)((y+(b+.5f)/samplesY)*h/FixtureMaskSize);
                const int sx = (int)((x+(a+.5f)/samplesX)*w/FixtureMaskSize);
                const byte *texel = rgba + 4 * (size_t(sy)*w+sx);
                for (int c=0;c<3;++c) {
                    const float value=texel[c]/255.f;
                    p.rgb[c] += value*value;
                }
                ++p.count;
            }
            VectorScale(p.rgb,1.f/p.count,p.rgb);
        }
        ri.Z_Free(rgba);
    }
    const float *sample(float s,float t,bool clamp) const {
        auto coord=[clamp](float v) {
            return Com_Clampi(0,FixtureMaskSize-1,(int)((clamp ? Com_Clamp(0.f,1.f,v) : v-std::floor(v))*FixtureMaskSize));
        };
        return pixels[coord(t)][coord(s)].rgb;
    }
};
struct FixturePatch {
    vec3_t position{}, direction{}, radiance{};
    float weight=0.f, area=0.f, watts=0.f;
    void sample(const float *pos, const float *normal, const float *rgb, float surfaceArea, float power) {
        const float weightHere=surfaceArea*std::max(rgb[0],std::max(rgb[1],rgb[2]));
        VectorMA(position,weightHere,pos,position);
        VectorMA(direction,weightHere,normal,direction);
        VectorMA(radiance,surfaceArea,rgb,radiance);
        weight+=weightHere; area+=surfaceArea; watts=std::max(watts,power);
    }
};
using FixtureKey=std::tuple<int,int,int,int,int,int,int>;
struct FixtureBuilder {
    std::map<const image_t *,FixtureMask> masks;
    std::map<FixtureKey,size_t> cells;
    std::vector<FixturePatch> patches;
    void triangle(const drawVert_t &a,const drawVert_t &b,const drawVert_t &c, const shader_t &material) {
        vec3_t ab,ac,normal,facing;
        VectorSubtract(b.xyz,a.xyz,ab); VectorSubtract(c.xyz,a.xyz,ac);
        CrossProduct(ab,ac,normal);
        const float area=.5f*VectorNormalize(normal);
        if (!std::isfinite(area) || area<.002f) return;
        VectorAdd(a.normal,b.normal,facing); VectorAdd(facing,c.normal,facing);
        if (DotProduct(normal,facing)<0.f) VectorInverse(normal);
        const auto entry=masks.emplace(std::piecewise_construct,std::forward_as_tuple(material.stLampImage),std::forward_as_tuple());
        FixtureMask &mask=entry.first->second;
        if (entry.second) mask.load(*material.stLampImage);
        const float longest=std::max(Distance(a.xyz,b.xyz),std::max(Distance(a.xyz,c.xyz),Distance(b.xyz,c.xyz)));
        const int steps=Com_Clampi(4,32,(int)std::ceil(std::min(longest,1024.f)/24.f));
        const float da=area/(steps*steps);
        const bool clamp=(material.stLampImage->flags & IMGFLAG_CLAMPTOEDGE)!=0;
        auto visit=[&](float u,float v) {
            const float s=a.st[0]+u*(b.st[0]-a.st[0])+v*(c.st[0]-a.st[0]);
            const float t=a.st[1]+u*(b.st[1]-a.st[1])+v*(c.st[1]-a.st[1]);
            if (!std::isfinite(s) || !std::isfinite(t)) return;
            const float *pixel=mask.sample(s,t,clamp);
            vec3_t p,rgb;
            for (int k=0;k<3;++k) {
                rgb[k]=pixel[k]*material.stLampTint[k];
                p[k]=a.xyz[k]+u*ab[k]+v*ac[k];
                if (!std::isfinite(p[k]) || std::fabs(p[k])>8388608.f) return;
            }
            if (std::max(rgb[0],std::max(rgb[1],rgb[2]))<.015f) return;
            // World cells keep a long glowing strip distributed along the wall.
            // Facing and material prevent nearby opposite sides from collapsing.
            const FixtureKey key{(int)std::floor(p[0]/80.f),(int)std::floor(p[1]/80.f),(int)std::floor(p[2]/80.f),
                (int)std::round(normal[0]*2),(int)std::round(normal[1]*2),(int)std::round(normal[2]*2),material.index};
            auto it=cells.emplace(key,patches.size());
            if (it.second) patches.emplace_back();
            patches[it.first->second].sample(p,normal,rgb,da,material.stLampWatts);
        };
        // Equal-area stratification captures UV-atlased bulbs without treating
        // dark metal housing or unused atlas texels as part of the emitter.
        for (int y=0;y<steps;++y) for (int x=0;x<steps-y;++x) {
            visit((x+1.f/3.f)/steps,(y+1.f/3.f)/steps);
            if (x+y+1<steps) visit((x+2.f/3.f)/steps,(y+2.f/3.f)/steps);
        }
    }
};
std::vector<stFixtureLight_t> mapFixtures;
bool ffa3Lighting = false;
void ST_BuildMapFixtures(world_t &world,const dheader_t &header,const byte *raw) {
    ffa3Lighting = !Q_stricmp(world.name, "maps/mp/ffa3.bsp");
    mapFixtures.clear();
    FixtureBuilder builder;
    const auto &models=header.lumps[LUMP_MODELS];
    if (!models.filelen) return;
    const auto model=st_bsp::Record<dmodel_t>(raw+models.fileofs,0);
    const auto *surfaces=raw+header.lumps[LUMP_SURFACES].fileofs;
    const auto *vertices=raw+header.lumps[LUMP_DRAWVERTS].fileofs;
    const auto *indices=raw+header.lumps[LUMP_DRAWINDEXES].fileofs;
    for (int n=0;n<model.numSurfaces;++n) {
        const int index=model.firstSurface+n;
        const auto face=st_bsp::Record<dsurface_t>(surfaces,index);
        if (face.surfaceType==MST_FLARE) {
            stFixtureLight_t light{};
            VectorCopy(face.lightmapVecs[2],light.normal);
            VectorNormalize(light.normal);
            VectorMA(face.lightmapOrigin,3.f,light.normal,light.origin);
            const float peak=std::max(face.lightmapVecs[0][0],std::max(face.lightmapVecs[0][1],face.lightmapVecs[0][2]));
            if (!(peak>0.f) || !std::isfinite(peak)) continue;
            VectorScale(face.lightmapVecs[0],.55f/peak,light.color);
            light.radius=94.f;
            mapFixtures.push_back(light);
            continue;
        }
        const shader_t *material=world.surfaces[index].shader;
        if (!material || !material->stLampImage || material->isSky || (material->surfaceFlags & (SURF_SKY|SURF_NODRAW))) continue;
        auto vertex=[&](int j){return st_bsp::Record<drawVert_t>(vertices,face.firstVert+j);};
        if (face.surfaceType==MST_PATCH) {
            for (int y=1;y<face.patchHeight;++y) for(int x=1;x<face.patchWidth;++x) {
                const int i=(y-1)*face.patchWidth+x-1;
                const auto a=vertex(i), b=vertex(i+1), c=vertex(i+face.patchWidth), d=vertex(i+face.patchWidth+1);
                builder.triangle(a,b,c,*material); builder.triangle(b,d,c,*material);
            }
        } else if (face.surfaceType==MST_PLANAR || face.surfaceType==MST_TRIANGLE_SOUP) {
            for (int i=0;i+2<face.numIndexes;i+=3) {
                const int first=face.firstIndex+i;
                const auto a=vertex(st_bsp::Record<int>(indices,first)), b=vertex(st_bsp::Record<int>(indices,first+1));
                builder.triangle(a,b,vertex(st_bsp::Record<int>(indices,first+2)),*material);
            }
        }
    }
    for (const auto &p:builder.patches) {
        if (p.weight<.4f || p.area<=0.f) continue;
        stFixtureLight_t light{};
        VectorScale(p.position,1.f/p.weight,light.origin);
        VectorCopy(p.direction,light.normal); VectorNormalize(light.normal);
        VectorMA(light.origin,3.f,light.normal,light.origin);
        const float mean=p.weight/p.area;
        const float scale=Com_Clamp(.3f,1.f,.3f+.8f*std::sqrt(mean));
        VectorScale(p.radiance,scale/p.weight,light.color);
        const float authored=p.watts>0.f ? Com_Clamp(.82f,1.45f,std::pow(p.watts/750.f,.14f)) : .85f;
        light.radius=Com_Clamp(42.f,320.f,(33.f+4.7f*std::sqrt(p.weight))*authored);
        mapFixtures.push_back(light);
    }
    ri.Printf(PRINT_DEVELOPER,"Map fixtures: %d sources from %d emission textures\n",(int)mapFixtures.size(),(int)builder.masks.size());
}
}
bool R_STFFA3Lighting() {
    return tr.world && ffa3Lighting;
}
int R_STFixtureLights(const stFixtureLight_t **lights) {
    *lights=mapFixtures.data();
    return tr.world ? (int)mapFixtures.size() : 0;
}

