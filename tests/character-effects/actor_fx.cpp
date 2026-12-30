#include <array>
#include <cstddef>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
using byte=unsigned char;
using vec2_t=float[2]; using vec3_t=float[3]; using qhandle_t=int;
struct polyVert_t { vec3_t xyz; vec2_t st; byte modulate[4]; };
#define VectorCopy(a,b) do{for(int v_=0;v_<3;++v_) (b)[v_]=(a)[v_];}while(0)
#define VectorSubtract(a,b,c) do{for(int v_=0;v_<3;++v_) (c)[v_]=(a)[v_]-(b)[v_];}while(0)
#define VectorScale(a,n,b) do{for(int v_=0;v_<3;++v_) (b)[v_]=(a)[v_]*(n);}while(0)
#define VectorMA(a,n,b,c) do{for(int v_=0;v_<3;++v_) (c)[v_]=(a)[v_]+(b)[v_]*(n);}while(0)
#define DotProduct(a,b) ((a)[0]*(b)[0]+(a)[1]*(b)[1]+(a)[2]*(b)[2])
static float VectorLength(const vec3_t v){return std::sqrt(DotProduct(v,v));}
static float VectorNormalize(vec3_t v){float n=VectorLength(v);if(n) VectorScale(v,1.f/n,v);return n;}
static void CrossProduct(const vec3_t a,const vec3_t b,vec3_t c){
    c[0]=a[1]*b[2]-a[2]*b[1];c[1]=a[2]*b[0]-a[0]*b[2];c[2]=a[0]*b[1]-a[1]*b[0];
}
static bool check(bool pass,const char *message){if(!pass){std::fprintf(stderr,"%s\n",message);std::exit(1);}return pass;}
#include "st_trail_draw.h"
#include "st_element_impact.h"
#include "st_body_sample.h"
constexpr int RF_THIRD_PERSON=2,RF_FORCE_ENT_ALPHA=0x400,RF_RGB_TINT=0x800,RF_DISINTEGRATE1=0x20000,RF_DISINTEGRATE2=0x40000;
struct refEntity_t {void *ghoul2; int renderfx,endTime,customShader; byte shaderRGBA[4]; vec3_t origin,oldorigin,axis[3],modelScale;};
struct CollisionRecord_t {int mEntityNum,mMaterial;vec3_t mCollisionPosition;float mBarycentricI,mBarycentricJ;};
constexpr int MAX_G2_COLLISIONS=16; using G2Trace_t=CollisionRecord_t[MAX_G2_COLLISIONS];
struct mdxaBone_t {float matrix[3][4];};
struct mdxmTriangle_t {int indexes[3];};
struct mdxmVertex_t {vec3_t vertCoords;};
struct mdxmVertexTexCoord_t {vec2_t texCoords;};
struct mdxmSurface_t {int numTriangles,numVerts,ofsTriangles,ofsVerts,ofsBoneReferences,numBoneReferences;};
struct BoneCache {mdxaBone_t bone;const mdxaBone_t &Eval(int i){check(i==0,"invalid bone index");return bone;}};
struct CRenderSurface {bool personalModel,cust_shader;BoneCache *boneCache;int surfaceNum;};
struct shader_t {int index;const char *name;};
struct { const shader_t *defaultShader; } tr;
struct cvar_t {int integer;};
enum {CVAR_ROM=1};
struct {cvar_t cap{};
    cvar_t *Cvar_Get(const char*,const char*,int,const char*){return &cap;}
    void Cvar_Set(const char*,const char*){cap.integer=1;}
} ri;
static int G2_GetVertWeights(const mdxmVertex_t*){return 1;}
static int G2_GetVertBoneIndex(const mdxmVertex_t*,int){return 0;}
static float G2_GetVertBoneWeight(const mdxmVertex_t*,int,float&,int){return 1;}
#include "tr_st_body_samples.inc"
struct Mock {
    int shards=0,glow=0,models=0,lights=0;
    void G2API_CollisionDetect(CollisionRecord_t *out,void *model,const vec3_t,const vec3_t,int now,int ent,
                               vec3_t a,vec3_t,vec3_t,int flag,int,float) {
        check(flag==ST_BODY_SAMPLE_QUERY,"body tried to trace the gameplay world");
        ST_QueryBodySurface(out,model,now,(int)((unsigned)(int)a[1]|((unsigned)(int)a[2]<<16)),(int)a[0],ent);
    }
    int R_RegisterShader(const char*) {return 99;}
    void R_AddPolysToScene(int shader,int n,const polyVert_t *v,int) {
        if (n==3) {check(shader==7,"fragment lost original skin shader");++shards;}
        else ++glow;
        check(std::isfinite(v[0].xyz[0]),"non-finite particle");
    }
    void R_AddRefEntityToScene(const refEntity_t *) {++models;}
    void R_AddLightToScene(const vec3_t,float,float,float,float){++lights;}
} mock;
static Mock *trap=&mock;
#include "st_body_draw.inc"

static void bladeEffects() {
    const vec3_t base={0,0,0},dir={0,0,1},eyes[]={{0,0,100},{100,0,0},{1,3,-55}};
    vec3_t rgb;
    STB_Color(0,0,rgb);
    stBladeLook_t look={};
    look.pSpeed=100;look.pOpacity=80;look.pSync=1;look.pDensity=70;look.pGlow=60;
    stBladeBatch_t b={}, prior={};
    for(int style=0;style<=stTrail::Water;++style) for(int quality=0;quality<=3;++quality) for(const auto& eye:eyes) {
        look.pStyle=style;look.pQuality=quality;
        const bool active=style==4 || style==5 || style==10 || style==stTrail::Water;
        STB_Build(&b,&look,base,dir,eye,rgb,40,40,3,1000,0,.5f,0,0);
        check(!b.count,"Disabled blade glow emitted an aura");
        STB_Build(&prior,&look,base,dir,eye,rgb,40,40,3,1000,0,.5f,0,70);
        check((prior.count>0)==active && prior.count<=STB_MAX_QUADS,"Incorrect blade effect or budget");
        if(!active) continue;
        STB_Build(&b,&look,base,dir,eye,rgb,40,40,3,1220,0,.5f,0,70);
        check(b.count!=prior.count || std::memcmp(b.verts,prior.verts,4*b.count*sizeof(polyVert_t)),"Static aura");
        for(int hit=0;hit<=1;++hit) {
            STB_Build(&b,&look,base,dir,eye,rgb,40,40,3,1330,0,.9f,hit,100);
            check(b.count>0 && b.count<=STB_MAX_QUADS,"Blade budget exceeded");
            for(int i=0;i<4*b.count;++i) {
                const auto& v=b.verts[i];
                for(float x:v.xyz) check(std::isfinite(x) && std::fabs(x)<55,"Blade vertex out of bounds");
                check(std::fabs(DotProduct(v.xyz,b.depth))<.0001f,"Aura crossed in front of black center");
            }
        }
    }
}
static void elemental() {
    const vec3_t origin={0,0,0},up={0,0,1},wall={1,0,0},eye={60,0,10},side={0,1,0},rgb={255,24,30};
    stBladeLook_t look={};
    look.pSpeed=100;look.pOpacity=80;look.pSync=1;look.pDensity=100;look.pGlow=60;
    stImpactPool_t pool={};
    stImpactDraw_t ground={},surface={},person={};
    stBladeBatch_t b={};
    for(int style:{ST_STYLE_FLAME,ST_STYLE_WATER}) for(int q=0;q<=3;++q) for(int flow=0;flow<3;++flow) {
        look.pStyle=style;look.pQuality=q;look.pWaterFlow=flow;
        for (int t=0;t<2000;t+=31) {
            STB_Build(&b,&look,origin,up,eye,rgb,40,40,3,t,2,.5f,0,70);
            bool lower=false,upper=false,tip=false;
            for(int k=0;k<4*b.count;++k) {
                const auto &v=b.verts[k];
                if(v.modulate[0]+v.modulate[1]+v.modulate[2]<50)continue;
                lower|=v.xyz[2]<10;upper|=v.xyz[2]>28;
                tip|=v.xyz[2]>37.8f && v.xyz[2]<42.9f;
            }
            check(lower && upper && tip,"aura stopped short of tip");
            check(b.count<=STB_MAX_QUADS,"excessive blade detail");
        }
        pool={};
        STI_Push(&pool,1000,0,0,origin,up,rgb,&look);
        STI_Push(&pool,1005,0,0,origin,up,rgb,&look);
        STI_Push(&pool,1200,0,0,origin,up,rgb,&look);
        check(pool.head==1,"stationary contact flood");
        STI_Push(&pool,1201,1,0,origin,wall,rgb,&look);
        STI_Push(&pool,1202,0,1,origin,up,rgb,&look);
        check(pool.head==3,"different blade or player contact suppressed");
        for(int t=0;t<470;t+=11) {
            STI_Build(&ground,&pool.hits[0],1000+t,eye,side,up);
            STI_Build(&surface,&pool.hits[1],1201+t,eye,side,up);
            STI_Build(&person,&pool.hits[2],1202+t,eye,side,up);
            if(t==110) {
                check(ground.count>9 && surface.count>9 && person.count>9,"missing impact burst");
                if(style==ST_STYLE_WATER) {
                    check(ground.count>surface.count && ground.count>person.count,"missing floor ripple");
                    const float z=.24f+.12f*pool.hits[0].scale;
                    for (int n=8;n<8+4*(10+2*q);++n)
                        check(std::fabs(ground.verts[n].xyz[2]-z)<.001f,"ripple not parallel to floor");
                }
            }
            for(const auto* draw:{&ground,&surface,&person}) {
                check(draw->count<=STI_QUADS,"impact budget exceeded");
                for(int k=0;k<4*draw->count;++k) for(float x:draw->verts[k].xyz)
                    if (!std::isfinite(x) || std::fabs(x)>=55) {
                        std::fprintf(stderr,"style=%d flow=%d q=%d t=%d vertex=%d value=%.2f\n",style,flow,q,t,k,x);
                        check(false,"unbounded impact");
                    }
            }
            if(t>=297)check(!person.count,"player burst did not expire");
        }
        STI_Build(&ground,&pool.hits[0],1500,eye,side,up);
        check(!ground.count,"permanent impact");
        STI_Push(&pool,15,0,0,origin,up,rgb,&look);
        check(pool.head==1 && !pool.hits[1].life,"map time reset retained a burst");
    }
    vec3_t tint,custom={90,50,10};
    ST_WaterTint(0,rgb,custom,tint);check(tint[2]>tint[1] && tint[1]>tint[0],"default is not aqua");
    ST_WaterTint(7,rgb,custom,tint);check(tint[0]==rgb[0],"water saber tint");
    ST_WaterTint(8,rgb,custom,tint);check(tint[0]==custom[0],"custom water tint");
    look.pOpacity=0;check(!STI_Enabled(&look),"disabled impact");
    look.pOpacity=100;look.pStyle=stTrail::Lightning;check(!STI_Enabled(&look),"impact leaked into lightning");
}
static void trails() {
    bladeEffects();
    elemental();
    stTrail::Sweep s={{{0,0,0},{6,0,0}},{{0,0,36},{6,0,36}},{25,100,200}};
    const auto original=s;
    stTrail::Parameters p;
    p.set(stTrail::WidthOption,std::numeric_limits<float>::quiet_NaN());
    check(p.data[stTrail::WidthOption]==100,"invalid option normalization");
    p.data[stTrail::SyncOption]=0; p.data[stTrail::PrimaryROption]=255; p.data[stTrail::GradientOption]=100;
    unsigned fingerprints[stTrail::Water+1]={}; int counts[stTrail::Water+1]={};
    for(int style=1;style<=stTrail::Water;++style) {
        p.data[stTrail::StyleOption]=style;
        stTrail::draw(s,p,12,125,643,16,100,5,2,[&](int mat,const polyVert_t *q) {
            ++counts[style];
            for(int i=0;i<4;++i) {
                if ((style==stTrail::Water || style==stTrail::Flame) && q[i].xyz[2]>36) {
                    check(q[i].xyz[2]<40 && std::fabs(q[i].xyz[0])<10,"unbounded spray");
                } else check(q[i].xyz[0]>=0 && q[i].xyz[0]<=6 && q[i].xyz[1]==0 && q[i].xyz[2]>=0 && q[i].xyz[2]<=36,"trail left swept blade");
                fingerprints[style]=fingerprints[style]*33u+(unsigned)(q[i].xyz[2]*97.f)+(unsigned)q[i].modulate[3]+mat;
            }
        });
        check(counts[style]>0&&counts[style]<100,"unbounded or empty style");
        for(int n=1;n<style;++n) check(fingerprints[n]!=fingerprints[style],"duplicate trail appearance");
    }
    check(!std::memcmp(&s,&original,sizeof(s)),"trail modified actual blade");
    stTrail::Sweep turn={{{0,0,0},{0,0,0}},{{0,0,36},{0,36,0}},{32,90,255}};
    vec3_t midpoint;
    stTrail::sample(turn,.5f,1.f,midpoint);
    check(std::fabs(VectorLength(midpoint)-36.f)<.001f,"rotating blade tip cut a chord through its swing");
    p.data[stTrail::StyleOption]=stTrail::Smooth;
    stTrail::draw(s,p,99,100,120,16,100,5,0,[&](int,const polyVert_t *q) {
        for (int n=0;n<4;++n)
            check(q[n].modulate[0]<=1 && q[n].modulate[1]<=1 && q[n].modulate[2]<=1,
                  "old additive trail stayed bright after alpha faded");
    });
    int draws=0; p.data[stTrail::OpacityOption]=0;
    stTrail::draw(s,p,10,100,30,10,100,2,0,[&](int,const polyVert_t*){++draws;});
    check(!draws,"zero opacity emitted geometry");
    s.base[0][0]=800;p.data[stTrail::OpacityOption]=100;
    stTrail::draw(s,p,10,100,30,10,100,2,0,[&](int,const polyVert_t*){++draws;});
    check(!draws,"teleport emitted geometry");
    p.set(stTrail::LengthOption,200);p.set(stTrail::PersistenceOption,300);
    check(stTrail::lifetime(p,500)==550,"lifetime exceeds bound");
}
static void bodies() {
    struct Surface {mdxmSurface_t h;mdxmTriangle_t tri;mdxmVertex_t vs[3];mdxmVertexTexCoord_t uv[3];int bone;} mesh={};
    mesh.h={1,3,(int)offsetof(Surface,tri),(int)offsetof(Surface,vs),(int)offsetof(Surface,bone),1};
    mesh.tri={{0,1,2}};mesh.vs[1].vertCoords[0]=3; mesh.vs[2].vertCoords[1]=6;
    mesh.uv[1].texCoords[0]=.91f;mesh.uv[2].texCoords[1]=.73f;
    BoneCache cache={};for(int i=0;i<3;++i)cache.bone.matrix[i][i]=1;cache.bone.matrix[2][3]=5;
    CRenderSurface rs={false,false,&cache,0};shader_t skin={7,"textures/player_skin"};
    refEntity_t e={};e.ghoul2=&mesh;e.renderfx=ST_BODY_CAPTURE_FLAG;e.endTime=900;
    e.origin[0]=10;e.axis[0][1]=2;e.axis[1][0]=-2;e.axis[2][2]=2;
    stBodySamples::begin(e,0,1000);stBodySamples::capture(rs,&mesh.h,&skin);
    CollisionRecord_t out[3]={};
    ST_QueryBodySurface(out,&mesh,1016,900,0,8);
    check(ri.cap.integer&&out[2].mEntityNum==8&&out[2].mMaterial==7,"visible mesh sample missing");
    check(out[1].mCollisionPosition[1]==6&&out[2].mCollisionPosition[0]==-2&&out[0].mCollisionPosition[2]==10,"posed mesh transform wrong");
    check(out[1].mBarycentricI==.91f&&out[2].mBarycentricJ==.73f,"skin UV changed");
    out[0].mMaterial=0;ST_QueryBodySurface(out,&mesh,1290,900,0,8);check(!out[0].mMaterial,"stale pose reused");
    ST_QueryBodySurface(out,&mesh,1016,902,0,8);check(!out[0].mMaterial,"wrong removal event reused");
    stBodyOptions_t opt={};
#define ST_DEFAULT(field,name,def,lo,hi) opt.field=def;
    ST_BODY_CONTROLS(ST_DEFAULT)
#undef ST_DEFAULT
    opt.Style=2; opt.Density=100; opt.Quality=3;
    stBody_t state={};ST_BodyStart(&state,e.ghoul2,8,900,2,0);
    const vec3_t x={1,0,0},y={0,1,0},light={1,1,1},wind={0,5,0};
    ST_BodyRender(&state,&opt,&e,1016,0,100,1,wind,light,x,y);
    check(state.count==4&&mock.shards==4&&mock.models==2&&mock.lights==1,"event particle path failed");
    ST_BodyRender(&state,&opt,&e,1016,0,100,1,wind,light,x,y);check(state.count==4,"duplicate same-frame emission");
    bool styles[10]={};for(int n=0;n<100;++n){ST_BodyStart(&state,e.ghoul2,8,900,10,n);styles[state.style]=true;}
    for(int n=1;n<=9;++n)check(styles[n],"random selector missed a style");
    e.renderfx=0;stBodySamples::begin(e,0,1120);check(stBodySamples::active==nullptr,"captured unmarked living entity");
    e.renderfx=ST_BODY_CAPTURE_FLAG;stBodySamples::begin(e,0,1150);rs.personalModel=true;
    stBodySamples::capture(rs,&mesh.h,&skin);check(stBodySamples::active->seen==0,"captured hidden model");
}
int main(){trails();bodies();std::puts("12 trail styles, pose and UV sampling, body presentation and bounded event state passed");}
