// Replay actual packaged GLA pivots through the renderer's production pose
// adapter. No window, game process, installation or user profile is needed.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using byte = unsigned char;
struct mdxaBone_t { float matrix[3][4]; };
struct mdxaHeader_t { int ident,version; char name[64]; float scale; int numFrames,ofsFrames,numBones,ofsPool,ofsSkel,ofsEnd; };
struct mdxaSkelOffsets_t { int offsets[1]; };
struct mdxaSkel_t { char name[64]; int flags,parent; mdxaBone_t BasePoseMat,inverse; int children; };
struct cvar_t { int integer; };
struct refEntity_t { float origin[3]{},axis[3][3]{{1,0,0},{0,1,0},{0,0,1}}; void *ghoul2{}; };
struct trRefEntity_t { refEntity_t e; };
struct trRefdef_t { int time{},rdflags{}; };
struct STModelMotionProfile;
struct model_t { const STModelMotionProfile *stMotion; };
struct STMotionInstance;
using vec3_t=float[3];
enum { CONTENTS_SOLID=1, CONTENTS_TERRAIN=2 };
struct trace_t { float fraction; bool startsolid,allsolid; struct {vec3_t normal;} plane; };
struct { bool world=false; } tr;
struct TestBone : mdxaBone_t { int currentFrame=0; };
struct CBoneCache {
    const model_t *mod;
    std::vector<TestBone> mBones;
    std::shared_ptr<STMotionInstance> stMotionPose;
    const mdxaBone_t &EvalRender(int n) { return mBones.at(n); }
};
enum { CVAR_ARCHIVE, PRINT_WARNING, h_low, qtrue=1, RDF_NOWORLDMODEL=1, RDF_SKYBOXPORTAL=8, RDF_AUTOMAP=32 };
static std::string config;
static std::vector<std::unique_ptr<byte[]>> allocations;
struct Imports {
    cvar_t value{3}, hair{1};
    cvar_t *Cvar_Get(const char *name,const char *,int,const char *) {
        return !strcmp(name,"r_stHairMotion") ? &hair : &value;
    }
    void Cvar_CheckRange(cvar_t *c,int lo,int hi,int) { c->integer=std::max(lo,std::min(c->integer,hi)); }
    int FS_ReadFile(const char *path,void **p) {
        static std::string anim="BOTH_ROLL_F 30 12 -1 30\n";
        auto &data=std::string(path).find("animation.cfg")!=std::string::npos ? anim : config;
        *p = data.empty()?nullptr:&data[0]; return int(data.size());
    }
    void CM_BoxTrace(trace_t *hit,const float *,const float *,const float *,const float *,int,int,int) { hit->fraction=1; }
    void FS_FreeFile(void *) {}
    void Printf(int,const char *,...) {}
    void *Hunk_Alloc(size_t n,int) {
        allocations.emplace_back(new byte[n]);
        return allocations.back().get();
    }
} ri;
#ifdef _WIN32
#define Q_stricmpn _strnicmp
#define Q_stricmp _stricmp
#else
#include <strings.h>
#define Q_stricmpn strncasecmp
#define Q_stricmp strcasecmp
#endif
#include "st_motion_render.inc"
#include "st_glm_validate.h"
#include "../../development-source/vulkan/st_character_light.h"
using namespace st_motion;

static void expect(bool test,const char *what) { if (!test) throw std::runtime_error(what); }
static Vec pivot(const mdxaBone_t &m, Vec p) {
    return ST_Column(m,3)+ST_Column(m,0)*p.x+ST_Column(m,1)*p.y+ST_Column(m,2)*p.z;
}
static bool near(Vec a, Vec b, float eps=.002f) { return length(a-b)<eps; }
static void characterLightChecks() {
    struct Light { float origin[3], origin2[3], color[3], radius; bool linear; };
    const float eye[3]{};
    Light lights[]={
        {{72,0,0},{8,0,0},{1,0,0},40,true},
        {{0,10,0},{},{0,1,0},40,false},
        {{0,180,0},{},{0,0,1},40,false}
    };
    float ambient[3]{},directed[3]{},direction[3]{};
    int traces=0;
    ST_LightCharacter(lights,3,eye,1,ambient,directed,direction,[&](const float *,const float *source,const Light *) {
        ++traces;
        return source[1]==0; // A wall separates the green source from the head.
    });
    expect(traces==2 && directed[0]>0 && ambient[0]>0 && direction[0]>0,"open blade did not light model");
    expect(directed[1]==0 && directed[2]==0,"occluded or out-of-range source leaked light");
    std::vector<Light> crowd(32,lights[0]);
    traces=0;
    ST_LightCharacter(crowd.data(),int(crowd.size()),eye,1,ambient,directed,direction,
        [&](const float *,const float *,const Light *) { ++traces; return true; });
    expect(traces==4,"crowded scene exceeded character visibility budget");
}
static Points atTime(int time,int n) {
    Points p{};
    for (int i=0;i<n;++i) p[i]={float(time)*.12f,float(i)*2.1f,16.f-i*.35f};
    return p;
}

static void tailContactChecks() {
    constexpr int count=20;
    Points neutral{};
    for (int i=0;i<count;++i) neutral[i]={0,float(i)*4.f,25.f};
    expect(near(Turn({0,1,0},{0,-1,0}).apply({0,2,0}),{0,-2,0}),"half turn collapsed a bone");
    expect(near(Turn({0,1,0},{.0002f,-1,0}).apply({0,1,0}),{.0002f,-1,0}),"near half turn lost orientation");
    const auto frames=curlFrames("BOTH_ROLL_F 12 6 -1 30\nBOTH_FLIP_F 30 5 -1 24\n"
                                 "BOTH_FLIP_LAND 36 4 -1 24\nBOTH_STAND1 0 10 0 20\nBOTH_FLIP_F 95 40 -1 24\n",100);
    expect(frames.size()==100 && frames[12] && frames[17] && !frames[18] && frames[32] && !frames[36] && !frames[95],"animation range detection");
    float previousHeight=0;
    for (float wall : {100.f,70.f,55.f,40.f,25.f}) {
        auto draw=neutral;
        auto plane=[wall](Vec a,Vec b,float radius) {
            const float edge=wall-radius;
            if (a.y>edge+.0001f) return WallHit{0,{0,-1,0},true};
            float hit=b.y>edge && b.y>a.y ? std::max(0.f,(edge-a.y)/(b.y-a.y)) : 1.f;
            return WallHit{hit,{0,-1,0},false};
        };
        foldTail(count,{0,0,1},draw,plane);
        expect(near(neutral[0],draw[0]),"wall moved anchor");
        for (int j=1;j<count;++j) {
            expect(draw[j].y<=wall+.001f,"tail passed through wall");
            expect(std::abs(length(draw[j]-draw[j-1])-4.f)<.005f,"single wall stretched tail");
        }
        const float rise=draw[count-1].z-neutral[count-1].z;
        expect(rise>=previousHeight-.05f,"greater wall pressure did not fold more tail");
        previousHeight=rise;
    }
    expect(previousHeight>35,"head-on wall did not fold the tail");
    for (int frequency:{30,60,144}) {
        ChainState state;
        Points pose{},draw{};
        for(int i=0;i<=frequency;++i) {
            int t=int(1000.*i/frequency+.5);
            pose=neutral;
            state.curlTail(t,t>=150 && t<700,count,{0,0,1},pose);
            state.step(t,count,Tail,pose,draw);
            expect(near(draw[0],neutral[0]),"curl moved anchor");
            if (t>=500 && t<550) expect(length(draw[count-1]-draw[0])<45,"roll failed to tuck the visible tail");
        }
        expect(state.curl<.08f && length(draw[count-1]-neutral[count-1])<23,"tail stayed curled after landing");
    }
}
static void solverChecks() {
    const int n=20;
    Points last{};
    for (int hz : {30,60,144,240}) {
        ChainState chain;
        Points pose{},draw{};
        for (int frame=0;frame<=hz;++frame) {
            const int t=int(1000.*frame/hz+.5);
            pose=atTime(t,n);
            chain.step(t,n,Tail,pose,draw);
            expect(near(pose[0],draw[0]),"tail root drift");
            for (int j=1;j<n;++j)
                expect(std::abs(length(draw[j]-draw[j-1])-length(pose[j]-pose[j-1]))<.001f,"link stretched");
        }
        expect(length(draw[n-1]-pose[n-1])>2.f,"moving tail never bends");
        if (hz!=30) expect(near(last[n-1],draw[n-1],.07f),"frame-rate dependent motion");
        last=draw;
        chain.step(1000,n,Tail,pose,draw);
        expect(near(draw[n-1],last[n-1]),"second render pass advanced simulation");
        for (int j=0;j<n;++j) pose[j].x+=400;
        chain.step(1010,n,Tail,pose,draw);
        expect(near(draw[n-1],pose[n-1]),"teleport smear");
        chain.step(860,n,Tail,pose,draw);
        expect(near(draw[n-1],pose[n-1]),"demo seek smear");
    }
    std::vector<ChainSpec> profile;
    expect(parse("ST_MOTION 1\ncloth a b c\n# other panel\ncloth l r\n",profile)&&profile.size()==2,"valid profile");
    expect(!parse("ST_MOTION 1\ntail a b\ncloth b c\n",profile),"overlapping chains");
    expect(!parse("ST_MOTION 2\ntail a b\n",profile),"unsupported format");
    expect(!parse("ST_MOTION 1\ncloth a\n",profile),"single-joint chain");
}
static void hairChecks() {
    constexpr int n=5;
    const Vec back={0,1,0};
    Points rest{};
    for (int i=0;i<n;++i) rest[i]={0,3.f+i*1.2f,62.f-i*6.f};
    std::vector<ChainSpec> profile;
    expect(parse("ST_MOTION 1\nhair a b c\ncloth d e\n",profile) &&
           profile[0].kind==Hair && profile[1].kind==Cloth,"mixed hair and pants");
    Vec reference{};
    for (int hz : {30,60,144}) {
        ChainState chain;
        Points pose{},draw{};
        float rightLag=0,leftLag=0,verticalReaction=0,settled=0;
        for (int frame=0;frame<=hz*4;++frame) {
            int ms=int(1000.*frame/hz+.5);
            const float t=ms*.001f;
            float sideways=t<.4f?0.f:t<.8f?(t-.4f)*75.f:t<1.2f?(1.2f-t)*75.f:0.f;
            const float airtime=t-1.8f;
            float height=airtime>=0.f && airtime<.6f ? 220.f*airtime*(1.f-airtime/.6f) : 0.f;
            pose=rest;
            for (int j=0;j<n;++j) pose[j]=pose[j]+Vec{sideways,0,height};
            chain.step(ms,n,Hair,pose,draw,back);
            expect(near(draw[0],pose[0]),"hair detached at root");
            for (int j=1;j<n;++j) {
                expect(std::abs(length(draw[j]-draw[j-1])-length(pose[j]-pose[j-1]))<.001f,"hair stretched");
                expect(dot(draw[j]-pose[j],back)>-.51f,"hair entered animated back");
            }
            Vec delta=draw[n-1]-pose[n-1];
            if (t>.45f && t<.8f) rightLag=std::max(rightLag,-delta.x);
            if (t>.85f && t<1.2f) leftLag=std::max(leftLag,delta.x);
            if (t>1.8f && t<2.65f) verticalReaction=std::max(verticalReaction,delta.y);
            if (t>3.7f) settled=std::max(settled,length(delta));
            if (ms==1000) {
                if (hz!=30) expect(near(reference,delta,.14f),"hair frame-rate drift");
                reference=delta;
            }
        }
        expect(rightLag>2 && leftLag>2,"side-to-side hair reaction missing");
        expect(verticalReaction>1.f,"hair did not lift on jump and landing");
        expect(settled<.30f,"hair did not settle");
    }
}
static void assetChecks(const char *cfg,const char *glaFile) {
    std::ifstream c(cfg,std::ios::binary),g(glaFile,std::ios::binary);
    expect(c.good()&&g.good(),"missing asset input");
    config.assign(std::istreambuf_iterator<char>(c),{});
    std::vector<char> blob{std::istreambuf_iterator<char>(g),{}};
    expect(blob.size()>=sizeof(mdxaHeader_t),"truncated skeleton");
    auto *gla=reinterpret_cast<mdxaHeader_t*>(blob.data());
    expect(gla->numBones>0&&gla->numBones<=256&&static_cast<size_t>(gla->ofsEnd)==blob.size(),"invalid GLA");
    model_t model{ST_LoadModelMotion("models/players/fixture/model.glm",gla,gla->name)};
    expect(model.stMotion,"unresolved packaged chain");
    ri.value.integer=3;
    ST_InitModelMotion();
    CBoneCache bc{&model,{},{}};
    const mdxaBone_t identity={{{1,0,0,0},{0,1,0,0},{0,0,1,0}}};
    bc.mBones.resize(gla->numBones);
    for (auto &b:bc.mBones) static_cast<mdxaBone_t&>(b)=identity;
    trRefEntity_t ent; ent.e.ghoul2=&bc;
    trRefdef_t view;
    ST_VisualPose(&bc,&ent,&view);
    for (int i=1;i<=60;++i) {
        view.time=int(i*(1000./60)+.5);
        ent.e.origin[0]=float(view.time)*.12f;
        ST_VisualPose(&bc,&ent,&view);
    }
    auto *pose=ST_VisualPose(&bc,&ent,&view);
    expect(pose,"missing skinning pose");
    for (int k=0;k<model.stMotion->count;++k) {
        const auto &ch=model.stMotion->chain[k];
        expect(near(pivot(ST_DrawBone(&bc,pose,ch.joint[0]),ch.pivots[0]),ch.pivots[0]),"disconnected anchor");
        Vec previous=ch.pivots[0];
        for (int j=1;j<ch.count;++j) {
            Vec moved = pivot(ST_DrawBone(&bc,pose,ch.joint[j]),ch.pivots[j]);
            expect(std::abs(length(moved-previous)-length(ch.pivots[j]-ch.pivots[j-1]))<.002f,"broken native link");
            previous=moved;
        }
        std::cout<<(ch.kind==Hair?"hair":ch.kind==Tail?"tail":"cloth")<<" joints "<<ch.count<<" tip displacement "<<length(previous-ch.pivots[ch.count-1])<<"\n";
        expect(length(previous-ch.pivots[ch.count-1])>.05f,"rig has no visible response");
    }
    for (const auto &m:bc.mBones) expect(!memcmp(&m,&identity,sizeof(identity)),"shared attachment/collision matrix changed");
    view.rdflags=RDF_NOWORLDMODEL;
    expect(!ST_VisualPose(&bc,&ent,&view),"HUD inherited world motion");
    view.rdflags=0; ri.value.integer=0;
    pose=ST_VisualPose(&bc,&ent,&view);
    expect(bool(pose)==bool(model.stMotion->kinds & Hair),"hair switch depends on cloth");
    if (pose) {
        for (int k=0;k<model.stMotion->count;++k) {
            const auto &chain=model.stMotion->chain[k];
            expect(bool(pose->changed[chain.joint[0]])==(chain.kind==Hair),"clothing moved with hair-only setting");
        }
    }
    ri.hair.integer=0;
    expect(!ST_VisualPose(&bc,&ent,&view),"disabled motion still active");
    ri.hair.integer=1;
}
int main(int argc,char **argv) {
    try {
        characterLightChecks();
        solverChecks();
        hairChecks();
        tailContactChecks();
        for(int i=1;i<argc;) {
            if (!strcmp(argv[i],"--mesh")) {
                expect(++i<argc,"missing GLM filename");
                std::ifstream file(argv[i++],std::ios::binary);
                std::vector<byte> mesh{std::istreambuf_iterator<char>(file),{}};
                if (const char *reason=st_glm::validate(mesh.data(),mesh.size(),128))
                    throw std::runtime_error(reason);
                std::cout<<"Mesh passed renderer preflight with "<<st_glm::read32(mesh.data()+140)<<" bones\n";
            } else {
                expect(i+1<argc,"expected both profile and skeleton");
                assetChecks(argv[i],argv[i+1]);
                i+=2;
            }
        }
        std::cout<<"Motion checks passed\n";
        return 0;
    } catch(const std::exception &e) { std::cerr<<e.what()<<"\n"; return 1; }
}
