// Diffuse one-bounce transport for the Tatooine benchmark. All light origins are
// actual points on map triangles. The same sources illuminate world and model pixels.
namespace bounce {
using namespace stRay;
struct Reflector { Vec point, normal, albedo; float area; };
struct Source { stFixtureLight_t light; int id; };
struct Sample { Vec point{}, normal{}, power{}; float area=0; };
using Cell = std::array<int,7>;
Scene scene;
std::vector<const SunSurface *> faces;
std::unordered_map<const image_t *,Vec> reflectance;
std::vector<Reflector> reflectors;
std::vector<Source> lamps, sun;
bool ready=false, haveSun=false;
bool hardwareRequested=false;
float lastReach=-1;
Vec lastDirection{};

static void clear() {
    R_STResetRayDevice();
    scene=Scene{}; faces.clear(); reflectance.clear(); reflectors.clear();
    lamps.clear(); sun.clear(); ready=haveSun=false; lastReach=-1;
}
static Cell cell(Vec point,Vec normal) {
    return {int(std::floor(point[0]/112.f)),int(std::floor(point[1]/112.f)),
            int(std::floor(point[2]/112.f)),int(std::round(normal[0]*3.f)),
            int(std::round(normal[1]*3.f)),int(std::round(normal[2]*3.f)),
            int(std::floor(dot(point,normal)/24.f))};
}
static Vec diffuse(const SunSurface &face) {
    if (!face.fixtureMaterial) return {};
    auto *image=face.fixtureMaterial->image[0];
    const auto found=reflectance.find(image);
    if (found!=reflectance.end()) return found->second;
    Vec result{};
    if (image && image->imgName && image->imgName[0]!='*') {
        byte *pixels=nullptr;
        int w=0,h=0;
        R_LoadImage(image->imgName,&pixels,&w,&h);
        if (pixels && w>0 && h>0) {
            // Average diffuse reflectance in linear light. A single colored
            // texel should never turn an entire patch into a bright light.
            for(int y=0;y<16;++y) for(int x=0;x<16;++x) {
                const auto *p=pixels+4*(size_t((2*y+1)*h/32)*w+((2*x+1)*w/32));
                for(int k=0;k<3;++k) {
                    const float f=p[k]/255.f;
                    result[k]+=f*f/256.f;
                }
            }
            for(float &c:result) c=std::min(c,.8f);
        }
        if (pixels) ri.Z_Free(pixels);
    }
    reflectance.emplace(image,result);
    return result;
}
static bool coverage(const Triangle &t,float u,float v) {
    if (t.face<0) return true; // An explicitly drawn sky face.
    const auto &s=*faces[t.face];
    return !s.cutout || SunCutoutCasts(*s.cutout,s.alphaTest,sunCutoutCoords[s.firstUV+t.index],u,v);
}
static std::vector<Hit> traceSegments(const std::vector<stRayGPU::Segment> &rays) {
    std::vector<Hit> hits(rays.size());
    if (rays.empty()) return hits;
    auto &device=stRayGPU::device;
    if (hardwareRequested && !device.failed && !device.pipeline && !device.initialize(scene)) {
        device.reset(); device.failed=true;
        ri.Printf(PRINT_WARNING,"Ray tracing: using CPU map traversal after hardware initialization failed.\n");
    }
    bool accelerated=hardwareRequested && device.pipeline;
    if (accelerated) {
        for(size_t i=0;i<rays.size();i+=stRayGPU::capacity) {
            const uint32_t count=uint32_t(std::min<size_t>(stRayGPU::capacity,rays.size()-i));
            if(!device.trace(rays.data()+i,hits.data()+i,count)) {
                device.reset(); device.failed=true; accelerated=false;
                ri.Printf(PRINT_WARNING,"Ray tracing: using CPU map traversal after a hardware query failed.\n");
                break;
            }
        }
    }
    const bool verify=accelerated && ri.Cvar_VariableIntegerValue("r_stRayVerify")!=0;
    size_t masked=0, different=0;
    for(size_t i=0;i<rays.size();++i) {
        const auto &r=rays[i];
        auto &h=hits[i];
        // Hardware returns the closest triangle. For cutout texels, resume
        // using the exact coverage test used by the shadow renderer.
        const bool redo=accelerated && h.triangle>=0 && (size_t(h.triangle)>=scene.triangles.size() ||
                        !coverage(scene.triangles[h.triangle],h.u,h.v));
        if (!accelerated || redo || verify) {
            const Hit reference=scene.trace(r.origin,r.direction,r.limit,coverage);
            if (verify && !redo && (std::fabs(h.distance-reference.distance)>.12f ||
                ((h.triangle<0)!=(reference.triangle<0)))) ++different;
            if (!accelerated || redo) h=reference;
        }
        if (redo) ++masked;
    }
    ri.Printf(PRINT_DEVELOPER,"Ray tracing: %s, %u segments, %u alpha continuations\n",
              accelerated ? "Vulkan hardware queries" : "CPU triangles",unsigned(rays.size()),unsigned(masked));
    if (verify) ri.Printf(PRINT_DEVELOPER,"Ray parity: %u distinct hit distances of %u\n",unsigned(different),unsigned(rays.size()));
    return hits;
}
static void addSky(const surfaceType_t *data) {
    auto emit=[](const float *a,const float *b,const float *c) {
        scene.append(read(a),read(b),read(c),-1,0);
    };
    if (*data==SF_FACE) {
        const auto &s=*reinterpret_cast<const srfSurfaceFace_t *>(data);
        const int *indices=reinterpret_cast<const int *>(reinterpret_cast<const byte *>(&s)+s.ofsIndices);
        for (int i=0;i+2<s.numIndices;i+=3)
            emit(s.points[indices[i]],s.points[indices[i+1]],s.points[indices[i+2]]);
    } else if (*data==SF_TRIANGLES) {
        const auto &s=*reinterpret_cast<const srfTriangles_t *>(data);
        for (int i=0;i+2<s.numIndexes;i+=3)
            emit(s.verts[s.indexes[i]].xyz,s.verts[s.indexes[i+1]].xyz,s.verts[s.indexes[i+2]].xyz);
    } else if (*data==SF_GRID) {
        const auto &s=*reinterpret_cast<const srfGridMesh_t *>(data);
        for (int y=1;y<s.height;++y) for (int x=1;x<s.width;++x) {
            const auto *v=&s.verts[(y-1)*s.width+x-1];
            emit(v[0].xyz,v[1].xyz,v[s.width].xyz); emit(v[1].xyz,v[s.width+1].xyz,v[s.width].xyz);
        }
    }
}
static void build() {
    clear();
    std::map<Cell,Sample> patches;
    const auto &world=tr.world->bmodels[0];
    for(int i=0;i<world.numSurfaces;++i) {
        const auto &surface=world.firstSurface[i];
        if (!surface.data || !surface.shader) continue;
        if (surface.shader->isSky || (surface.shader->surfaceFlags&SURF_SKY)) {
            addSky(surface.data);
            continue;
        }
        const auto it=sunSurfaces.find(surface.data);
        if (it==sunSurfaces.end()) continue;
        const auto &s=it->second;
        const int face=int(faces.size());
        faces.push_back(&s);
        const Vec albedo=diffuse(s);
        for(size_t j=0;j<s.count;++j) {
            const auto &t=sunTriangles[s.first+j];
            scene.append(read(t.p[0]),read(t.p[1]),read(t.p[2]),face,int(j));
            if (s.cutout || dot(albedo,albedo)<.0005f) continue;
            const auto &tri=scene.triangles.back();
            const Vec n=read(t.normal), cr=cross(tri.ab,tri.ac);
            const float area=.5f*std::sqrt(dot(cr,cr));
            if (!(area>=1.f)) continue;
            const int count=std::min(256,1+int(std::min(area,256.f*6000.f)/6000.f));
            for(int k=0;k<count;++k) {
                const float r=std::sqrt((k+.5f)/count);
                const float v=std::fmod(.5f+k*.61803399f,1.f);
                const Vec p=add(tri.a,add(scale(tri.ab,r*(1.f-v)),scale(tri.ac,r*v)));
                auto &patch=patches[cell(p,n)];
                if (!patch.area) { patch.point=p; patch.normal=n; }
                patch.area+=area/count;
                patch.power=add(patch.power,scale(albedo,area/count));
            }
        }
    }
    scene.build();
    for(const auto &entry:patches) {
        const auto &p=entry.second;
        if (p.area>=225.f)
            reflectors.push_back({add(p.point,scale(p.normal,2.f)),p.normal,scale(p.power,1.f/p.area),p.area});
    }
    ready=true;
}
static stFixtureLight_t source(Vec p,Vec n,Vec power,float radius) {
    stFixtureLight_t l{};
    VectorCopy(p.data(),l.origin); VectorCopy(n.data(),l.normal); VectorCopy(power.data(),l.color);
    l.radius=radius;
    return l;
}
static void traceLamps(float reach) {
    const stFixtureLight_t *lights;
    const int count=R_STFixtureLights(&lights);
    constexpr int samples=40;
    std::map<Cell,Sample> patches;
    std::vector<stRayGPU::Segment> rays;
    std::vector<int> emitters;
    for(int i=0;i<count;++i) {
        const auto &l=lights[i];
        const Vec center=read(l.origin);
        Vec normal=unit(read(l.normal));
        const bool omni=dot(normal,normal)<.5f;
        if (omni) normal={0,0,1};
        const Vec axis=unit(cross(normal,std::fabs(normal[2])<.85f ? Vec{0,0,1} : Vec{0,1,0}));
        const Vec side=cross(normal,axis);
        const float radius=l.radius*reach;
        if (radius<1.f) continue;
        for(int k=0;k<samples;++k) {
            const float fraction=(k+.5f)/samples;
            const float z=omni ? 1.f-2.f*fraction : std::sqrt(1.f-fraction);
            const float ring=std::sqrt(std::max(0.f,1.f-z*z));
            const float phi=k*2.39996323f+std::fmod(i*.756f,6.2831853f);
            const Vec dir=add(scale(normal,z),add(scale(axis,ring*std::cos(phi)),scale(side,ring*std::sin(phi))));
            rays.push_back({center,1.5f*radius,dir});
            emitters.push_back(i);
        }
    }
    const auto hits=traceSegments(rays);
    for(size_t j=0;j<hits.size();++j) {
            const auto &hit=hits[j];
            if (hit.triangle<0) continue;
            const auto &l=lights[emitters[j]];
            const Vec dir=rays[j].direction;
            const auto &tri=scene.triangles[hit.triangle];
            if (tri.face<0) continue;
            const auto &s=*faces[tri.face];
            const Vec n=read(sunTriangles[s.first+tri.index].normal);
            const float cosine=-dot(n,dir);
            if (cosine<=.02f || s.cutout) continue;
            const Vec p=add(rays[j].origin,scale(dir,hit.distance));
            const float distance=hit.distance/(l.radius*reach);
            const float weight=(1.f-distance/1.5f)*cosine/(1.f+distance*distance);
            auto &patch=patches[cell(p,n)];
            if (!patch.area) { patch.point=add(p,scale(n,2.f)); patch.normal=n; }
            patch.area+=weight;
            patch.power=add(patch.power,scale(mul(read(l.color),diffuse(s)),weight*6.f/samples));
    }
    lamps.clear();
    for(const auto &entry:patches) {
        const auto &p=entry.second;
        Vec color=p.power;
        const float peak=*std::max_element(color.begin(),color.end());
        if (peak<.002f) continue;
        color=scale(color,1.f/(1.f+peak/.55f)); // bound highlights from clustered or overlapping emitters
        const float radius=std::min(275.f,132.f+23.f*std::sqrt(p.area));
        lamps.push_back({source(p.point,p.normal,color,radius),-2-int(lamps.size())});
    }
    lastReach=reach;
}
static void traceSun(Vec direction) {
    sun.clear();
    std::vector<stRayGPU::Segment> rays;
    std::vector<size_t> candidates;
    for(size_t i=0;i<reflectors.size();++i) {
        const auto &p=reflectors[i];
        if (dot(direction,p.normal)<=.04f) continue;
        rays.push_back({p.point,131072.f,direction});
        candidates.push_back(i);
    }
    const auto hits=traceSegments(rays);
    for(size_t j=0;j<hits.size();++j) {
        const auto &hit=hits[j];
        if (hit.triangle<0 || scene.triangles[hit.triangle].face>=0) continue;
        const size_t i=candidates[j];
        const auto &p=reflectors[i];
        const float facing=dot(direction,p.normal);
        const float fraction=std::min(1.f,p.area/10800.f);
        sun.push_back({source(p.point,p.normal,scale(p.albedo,.48f*facing*fraction),
                             130.f+96.f*std::sqrt(fraction)),-1000000-int(i)});
    }
    lastDirection=direction;
    haveSun=true;
    ri.Printf(PRINT_DEVELOPER,"Ray bounce: %u sunlit reflectors\n",unsigned(sun.size()));
}
} // namespace bounce
