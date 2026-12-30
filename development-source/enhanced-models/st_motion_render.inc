// Shared by the Vulkan and Rend2 Ghoul2 skinning paths. Gameplay, attachment
// bolts and collision continue to query the original bone cache.
#include "st_secondary_motion.h"

struct STMotionChain {
    st_motion::Kind kind;
    int count, joint[st_motion::MaxJoints];
    st_motion::Points pivots;
};
struct STModelMotionProfile {
    int count, kinds;
    int frameCount;
    const byte *curl;
    STMotionChain chain[st_motion::MaxChains];
};
static cvar_t *stModelMotion;
static cvar_t *stHairMotion;
void ST_InitModelMotion() {
    stModelMotion = ri.Cvar_Get("r_stModelMotion","3",CVAR_ARCHIVE,"Cosmetic motion: 0 off, 1 tails, 2 cloth, 3 both");
    ri.Cvar_CheckRange(stModelMotion, 0, 3, qtrue);
    stHairMotion = ri.Cvar_Get("r_stHairMotion","1",CVAR_ARCHIVE,"Movement of authored long hair");
    ri.Cvar_CheckRange(stHairMotion, 0, 1, qtrue);
}

static const STModelMotionProfile *ST_LoadModelMotion(const char *name, const mdxaHeader_t *gla, const char *animation) {
    if (!gla || Q_stricmpn(name,"models/players/",15)) return nullptr;
    const char *slash = strrchr(name,'/');
    if (!slash || Q_stricmp(slash,"/model.glm")) return nullptr;
    std::string path(name, size_t(slash-name));
    path += "/st_motion.cfg";
    void *file = nullptr;
    const int size = ri.FS_ReadFile(path.c_str(), &file);
    if (!file) return nullptr;
    std::vector<st_motion::ChainSpec> specs;
    const bool valid = size > 0 && size <= 8192 && st_motion::parse(std::string((const char *)file,size),specs);
    ri.FS_FreeFile(file);
    if (!valid) {
        ri.Printf(PRINT_WARNING,"Invalid model motion profile: %s\n",path.c_str());
        return nullptr;
    }
    STModelMotionProfile profile{};
    const auto *base = (const byte *)gla + sizeof(*gla);
    const auto *offsets = (const mdxaSkelOffsets_t *)base;
    for (const auto &spec : specs) {
        auto &chain = profile.chain[profile.count++];
        chain.kind = spec.kind;
        profile.kinds |= spec.kind;
        for (const auto &bone : spec.bones) {
            int index = 0;
            bool found = false;
            for (; index < gla->numBones; ++index) {
                const auto *joint = (const mdxaSkel_t *)(base+offsets->offsets[index]);
                if (bone != joint->name) continue;
                if (chain.count && joint->parent != chain.joint[chain.count-1]) break;
                chain.joint[chain.count] = index;
                const auto &m = joint->BasePoseMat.matrix;
                chain.pivots[chain.count++] = {m[0][3],m[1][3],m[2][3]};
                found = true;
                break;
            }
            if (!found) {
                ri.Printf(PRINT_WARNING,"Invalid chain at %s in %s\n",bone.c_str(),path.c_str());
                return nullptr;
            }
        }
    }
    if (std::any_of(specs.begin(),specs.end(),[](const st_motion::ChainSpec &s){return s.kind==st_motion::Tail;})) {
        const char *end = (const char *)memchr(animation,'\0',sizeof(gla->name));
        std::string anim = end ? std::string(animation,end) : std::string();
        const auto dir = anim.rfind('/');
        if (anim.compare(0,7,"models/")==0 && dir!=std::string::npos && anim.find("..")==std::string::npos) {
            anim = anim.substr(0,dir)+"/animation.cfg";
            file = nullptr;
            const int bytes = ri.FS_ReadFile(anim.c_str(), &file);
            if (file) {
                if (bytes>0 && bytes<=512*1024) {
                    auto flags=st_motion::curlFrames(std::string((const char *)file,bytes),gla->numFrames);
                    if (!flags.empty()) {
                        auto *frames=(byte *)ri.Hunk_Alloc(flags.size(),h_low);
                        memcpy(frames,flags.data(),flags.size());
                        profile.curl=frames;
                        profile.frameCount=int(flags.size());
                    }
                }
                ri.FS_FreeFile(file);
            }
        }
    }
    auto *result = (STModelMotionProfile *)ri.Hunk_Alloc(sizeof(profile),h_low);
    memcpy(result,&profile,sizeof(profile));
    return result;
}

struct STMotionInstance {
    const STModelMotionProfile *profile;
    const void *actor;
    int last = -1, mask = 0;
    std::vector<st_motion::ChainState> states;
    std::vector<mdxaBone_t> draw;
    std::vector<byte> changed;
    STMotionInstance(const STModelMotionProfile *p, const void *owner, size_t count)
        : profile(p), actor(owner), states(p->count), draw(count), changed(count) {}
};

static st_motion::Vec ST_FromArray(const float *a) { return {a[0],a[1],a[2]}; }
struct STMotionBasis {
    st_motion::Vec origin, axis[3], reciprocal[3];
    float determinant;
    explicit STMotionBasis(const refEntity_t &e) {
        using namespace st_motion;
        origin = ST_FromArray(e.origin);
        for (int j=0;j<3;++j) axis[j] = ST_FromArray(e.axis[j]);
        for (int j=0;j<3;++j) reciprocal[j] = cross(axis[(j+1)%3],axis[(j+2)%3]);
        determinant = dot(axis[0],reciprocal[0]);
        if (std::abs(determinant) > .00001f)
            for (auto &v : reciprocal) v = v*(1/determinant);
    }
    st_motion::Vec world(st_motion::Vec p) const {
        return origin + axis[0]*p.x + axis[1]*p.y + axis[2]*p.z;
    }
    st_motion::Vec local(st_motion::Vec p) const {
        p = p-origin;
        return {dot(p,reciprocal[0]),dot(p,reciprocal[1]),dot(p,reciprocal[2])};
    }
};
static st_motion::Vec ST_Column(const mdxaBone_t &m,int col) {
    return {m.matrix[0][col],m.matrix[1][col],m.matrix[2][col]};
}
static void ST_SetColumn(mdxaBone_t &m,int col,st_motion::Vec v) {
    m.matrix[0][col]=v.x; m.matrix[1][col]=v.y; m.matrix[2][col]=v.z;
}
static bool ST_NearTailWall(const st_motion::Points &p,int count) {
    vec3_t center={p[0].x,p[0].y,p[0].z}, mins={-2,-2,-2},maxs={2,2,2};
    for (int j=1;j<count;++j) {
        const vec3_t point={p[j].x,p[j].y,p[j].z};
        for(int k=0;k<3;++k) {
            mins[k]=std::min(mins[k],point[k]-center[k]-2);
            maxs[k]=std::max(maxs[k],point[k]-center[k]+2);
        }
    }
    trace_t hit{};
    ri.CM_BoxTrace(&hit,center,center,mins,maxs,0,CONTENTS_SOLID|CONTENTS_TERRAIN,0);
    return hit.startsolid || hit.allsolid;
}
static st_motion::WallHit ST_TailSweep(st_motion::Vec a,st_motion::Vec b,float r) {
    const vec3_t start={a.x,a.y,a.z}, end={b.x,b.y,b.z}, mins={-r,-r,-r}, maxs={r,r,r};
    trace_t hit{};
    ri.CM_BoxTrace(&hit,start,end,mins,maxs,0,CONTENTS_SOLID|CONTENTS_TERRAIN,0);
    return {hit.fraction,ST_FromArray(hit.plane.normal),bool(hit.startsolid || hit.allsolid)};
}
static STMotionInstance *ST_VisualPose(CBoneCache *bc,const trRefEntity_t *entity,const trRefdef_t *view) {
    using namespace st_motion;
    if (!bc || !bc->mod || !bc->mod->stMotion || !stModelMotion || !entity || !view ||
        (view->rdflags & (RDF_NOWORLDMODEL | RDF_SKYBOXPORTAL | RDF_AUTOMAP)))
        return nullptr;
    const auto *profile = bc->mod->stMotion;
    const int mask = profile->kinds & ((stModelMotion->integer & (Tail|Cloth)) |
                                      (stHairMotion && stHairMotion->integer ? Hair : 0));
    if (!mask) { bc->stMotionPose.reset(); return nullptr; }
    auto &slot = bc->stMotionPose;
    if (!slot || slot->actor != entity->e.ghoul2 || slot->profile != profile)
        slot = std::make_shared<STMotionInstance>(profile,entity->e.ghoul2,bc->mBones.size());
    auto &instance = *slot;
    if (instance.last == view->time && instance.mask == mask) return &instance;
    const STMotionBasis basis(entity->e);
    if (std::abs(basis.determinant) < .00001f) return nullptr;
    instance.last = view->time;
    instance.mask = mask;
    std::fill(instance.changed.begin(),instance.changed.end(),0);
    for (int k=0;k<profile->count;++k) {
        const STMotionChain &chain = profile->chain[k];
        auto &state = instance.states[k];
        if (!(mask & chain.kind)) { state.lastMs = -1; continue; }
        Points local{},world{},moved{};
        for (int i=0;i<chain.count;++i) {
            const int n=chain.joint[i];
            const auto &m=bc->EvalRender(n);
            instance.draw[n]=m;
            const Vec pivot = chain.pivots[i];
            local[i] = ST_Column(m,3) + ST_Column(m,0)*pivot.x + ST_Column(m,1)*pivot.y + ST_Column(m,2)*pivot.z;
            world[i] = basis.world(local[i]);
        }
        if (chain.kind==Tail) {
            const int frame=bc->mBones[0].currentFrame;
            const Vec up=basis.world(ST_Column(instance.draw[chain.joint[0]],2))-basis.origin;
            state.curlTail(view->time,profile->curl && frame>=0 && frame<profile->frameCount && profile->curl[frame],
                           chain.count,up,world);
            state.step(view->time,chain.count,Tail,world,moved);
            if (tr.world && ST_NearTailWall(moved,chain.count)) foldTail(chain.count,up,moved,ST_TailSweep);
        } else if (chain.kind==Hair) {
            const Vec back=unit(basis.axis[0]*(-1.f));
            state.step(view->time,chain.count,Hair,world,moved,back);
        } else state.step(view->time,chain.count,Cloth,world,moved);
        for (int i=0;i<chain.count;++i) moved[i]=basis.local(moved[i]);
        for (int i=0;i<chain.count;++i) {
            const int segment=std::min(i,chain.count-2), n=chain.joint[i];
            const Turn rotation(local[segment+1]-local[segment],moved[segment+1]-moved[segment]);
            auto &m=instance.draw[n];
            for (int col=0;col<3;++col) ST_SetColumn(m,col,rotation.apply(ST_Column(m,col)));
            ST_SetColumn(m,3,moved[i]+rotation.apply(ST_Column(m,3)-local[i]));
            instance.changed[n]=1;
        }
    }
    return &instance;
}

static const mdxaBone_t &ST_DrawBone(CBoneCache *bc, const STMotionInstance *pose,int n) {
    return pose && pose->changed[n] ? pose->draw[n] : bc->EvalRender(n);
}
