#include "st_trail_draw.h"
#include "st_trail_owner.h"

namespace stTrailEngine {
static cvar_t *vars[stTrail::Count];
static cvar_t *preview;
static stTrail::Parameters current;
static int readAt,frameBudget,fluidQuads;

static void settings() {
    if (!vars[0]) {
        preview=Cvar_Get("st_trailPreview","",CVAR_TEMP,"Workbench trail preview");
        for (int i=0;i<stTrail::Count;++i) {
            const auto &c=stTrail::controls[i];
            vars[i]=Cvar_Get(c.name,va("%d",c.initial),CVAR_ARCHIVE,"Local saber trail appearance");
        }
        readAt=-1;
    }
    if (readAt==cls.framecount) return;
    readAt=cls.framecount;
    fluidQuads=0;
    for (int i=0;i<stTrail::Count;++i) current.set(i,vars[i]->value);
    if (preview->string[0] && Key_GetCatcher()==KEYCATCH_UI) {
        const char *cursor=preview->string;
        for (int i=0;i<stTrail::Count;++i) {
            char *end=nullptr;
            const long value=strtol(cursor,&end,10);
            if (end==cursor) break;
            current.set(i,(float)value);
            cursor=end;
        }
    }
    const char *budget=Cvar_VariableString("st_wxBudget");
    frameBudget=budget[0]?(int)stTrail::clamp((float)atoi(budget),0,100):100;
}

static bool source(const effectTrailArgStruct_t &fx) {
    // Other effects may submit arbitrary textured quads using this import.
    // Only known saber materials or the stencil layout qualify.
    if (fx.mShader==2) return fx.mVerts[0].ST[1]==1.f && fx.mVerts[1].ST[1]==0.f &&
        fx.mVerts[2].ST[1]==0.f && fx.mVerts[3].ST[1]==1.f;
    if (fx.mShader<=0) return false;
    if (fx.mShader==re->RegisterShader("gfx/effects/sabers/saberBlur") ||
        fx.mShader==re->RegisterShader("gfx/effects/sabers/swordTrail")) return true;
    // JA+ RGB variants use a different material for the very same sweep.
    const int style=current.data[stTrail::StyleOption];
    if (style==stTrail::Water || style==stTrail::Flame || style==stTrail::Electrical || style==stTrail::Lightning)
        for (int i=2;i<=4;++i)
            if (fx.mShader==re->RegisterShader(va("gfx/effects/sabers/RGBtrail%d",i))) return true;
    return false;
}

static int prepare(const effectTrailArgStruct_t &input,CTrail &fx) {
    if (!(input.mSetFlags & ST_FX_LOCAL_SABER_TRAIL)) return input.mKillTime;
    settings();
    if (!current.data[stTrail::StyleOption] || !source(input)) return input.mKillTime;
    fx.stEnhanced=true;
    fx.stBaseLife=input.mKillTime;
    // Stock cgames store the elapsed distance through the previous texture
    // in this coordinate. It also identifies gaps after a pause or missed pose.
    fx.stInterval=(int)stTrail::clamp(input.mVerts[2].ST[0]*input.mKillTime,1.f,200.f);
    fx.stMaterial=re->RegisterShader("gfx/st_crystals/rgbGlow");
    if (!fx.stMaterial) fx.stMaterial=re->RegisterShader("gfx/effects/whiteGlow");
    if (!fx.stMaterial) fx.stMaterial=re->RegisterShader("gfx/effects/white_fire1");
    return stTrail::lifetime(current,fx.stBaseLife);
}

static void draw(CTrail &fx,int born,int now,int end) {
    settings();
    if (!current.data[stTrail::StyleOption] || fx.stInterval>120 || !theFxHelper.refdef) return;
    stTrail::Sweep sweep;
    for (int k=0;k<2;++k) {
        const auto &root=fx.mVerts[k?0:3], &point=fx.mVerts[k?1:2];
        VectorCopy(root.origin,sweep.base[k]);
        vec3_t axis;
        VectorSubtract(point.origin,root.origin,axis);
        const float length=VectorNormalize(axis);
        // The legacy blur extended each tip three units past the drawn blade.
        VectorMA(root.origin,length>3.f?length-3.f:0.f,axis,sweep.tip[k]);
    }
    VectorCopy(fx.mVerts[0].rgb,sweep.bladeRGB);
    const auto &view=*theFxHelper.refdef;
    if (stTrail::distanceSquared(view.vieworg,sweep.base[1])>2600.f*2600.f) return;
    const int budget=stTrail::distanceSquared(view.vieworg,sweep.base[1])>800.f*800.f?frameBudget/2:frameBudget;
    int distortion=0;
    if (current.data[stTrail::StyleOption]==stTrail::Distortion && cls.glconfig.stencilBits>=4 &&
        Cvar_VariableIntegerValue("cg_shadows")!=2) {
        distortion=2;
        re->SetRefractionProperties(1.f,0.f,qtrue,qtrue);
    }
    const int style=current.data[stTrail::StyleOption];
    const bool fluid=style==stTrail::Water || style==stTrail::Flame;
    if (fluid && fluidQuads>=204) return;
    stTrail::draw(sweep,current,now-born,end-born,born,fx.stInterval,budget,fx.stMaterial,distortion,
        [fluid](int shader,const polyVert_t *vertices){
            if (fluid && fluidQuads>=204) return;
            if (fluid) ++fluidQuads;
            re->AddPolyToScene(shader,4,vertices,1);
        });
}
}
