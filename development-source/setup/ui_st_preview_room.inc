// Full-screen local sample for the main menu. It draws through the UI scene API
// and never starts a server or replaces a connected map.
#include "st_setup_preview_scene.h"
#include "qcommon/st_hud_layout.h"
namespace setupRoom {
struct Character { std::string name; void *model=nullptr; qhandle_t skin=0; };
static Character player, opponent, portrait;
static int portraitBolt=-1;
static float targetY, cameraY;
static bool following;

static void clear(Character &c) {
    if (c.model) trap->G2API_CleanGhoul2Models(&c.model);
    c=Character{};
}
static void shutdown() { clear(player); clear(opponent); clear(portrait); following=false; }

static void load(Character &c, const std::string &choice) {
    if (c.name==choice && c.model) return;
    clear(c);
    const size_t sep=choice.find('/');
    const std::string folder="models/players/"+choice.substr(0,sep)+"/";
    const std::string variant=sep==std::string::npos ? "default" : choice.substr(sep+1);
    const std::string skin=folder+(variant.find('|')!=std::string::npos ? "|"+variant : "model_"+variant+".skin");
    c.skin=trap->R_RegisterSkin(skin.c_str());
    if (trap->G2API_InitGhoul2Model(&c.model,(folder+"model.glm").c_str(),0,c.skin,0,0,0)<0) {
        if (choice!="kyle/default") load(c,"kyle/default");
    } else {
        trap->G2API_SetSkin(c.model,0,c.skin,c.skin);
        char gla[MAX_QPATH]={};
        trap->G2API_GetGLAName(c.model,0,gla);
        char *slash=strrchr(gla,'/');
        if (slash) {
            *slash=0;
            const std::string path=std::string(gla)+"/animation.cfg";
            const int index=UI_ParseAnimationFile(path.c_str(),nullptr,qfalse);
            if (index>=0) {
                const auto &idle=bgAllAnims[index].anims[BOTH_STAND1];
                if (idle.numFrames>0 && idle.frameLerp)
                    trap->G2API_SetBoneAnim(c.model,0,"model_root",idle.firstFrame,idle.firstFrame+idle.numFrames,
                        BONE_ANIM_OVERRIDE_LOOP,50.f/idle.frameLerp,uiInfo.uiDC.realTime,-1,0);
            }
        }
    }
    c.name=choice;
}

static void model(qhandle_t mesh, const Character *c, float x,float y,float z,float yaw) {
    if (c ? !c->model : !mesh) return;
    refEntity_t e={};
    e.hModel=mesh;
    if (c) { e.ghoul2=c->model; e.customSkin=c->skin; }
    e.renderfx=RF_NOSHADOW|RF_MINLIGHT;
    for (auto &v:e.shaderRGBA) v=255;
    e.radius=128;
    vec3_t angles={0,yaw,0};
    AnglesToAxis(angles,e.axis);
    VectorSet(e.origin,x,y,z);
    VectorCopy(e.origin,e.oldorigin);
    trap->R_AddRefEntityToScene(&e);
}

static float draft(const char *name) {
    for (int i=0;i<SS_COUNT;++i)
        if (!strcmp(ssSettings[i].name,name)) return SSUI_Call(101,i).number;
    return 0;
}

static void drawPortrait() {
    if (draft("st_portraitMode")==0 || draft("cg_draw2D")==0) return;
    const int subject=(int)draft("st_portraitTarget");
    const Character &target=subject==2 ? opponent : player;
    if (portrait.name!=target.name || !portrait.model) {
        load(portrait,target.name);
        portraitBolt=-1;
        if (portrait.model && trap->G2API_SetRootSurface(portrait.model,0,"head"))
            portraitBolt=trap->G2API_AddBolt(portrait.model,0,"cranium");
    }
    const auto &dc=uiInfo.uiDC;
    const float h=ST_HudPortraitSize(draft("st_portraitSize")),w=h*dc.yscale/dc.xscale;
    const bool bottom=draft("st_portraitPosition")!=0;
    const float x=bottom?320-w/2:633-w,y=bottom?446-h:6;
    mdxaBone_t matrix;
    vec3_t angle={0,180,0},zero={},scale={1,1,1};
    if (portraitBolt>=0 && trap->G2API_GetBoltMatrix(portrait.model,0,portraitBolt,&matrix,
        angle,zero,dc.realTime,nullptr,scale)) {
        refdef_t view={};
        view.x=(int)(x*dc.xscale); view.y=(int)(y*dc.yscale);
        view.width=(int)(w*dc.xscale); view.height=(int)(h*dc.yscale);
        view.fov_x=view.fov_y=30; view.time=dc.realTime; view.rdflags=RDF_NOWORLDMODEL;
        AxisClear(view.viewaxis);
        trap->R_ClearScene();
        model(0,&portrait,28-matrix.matrix[0][3],-matrix.matrix[1][3],-matrix.matrix[2][3]-2,180);
        vec3_t light={0,-17,24};
        trap->R_AddLightToScene(light,120,1,.93f,.85f);
        trap->R_RenderScene(&view);
    } else {
        const auto slash=target.name.find('/');
        const auto icon="models/players/"+target.name.substr(0,slash)+"/icon_default";
        UI_DrawHandlePic(x,y,w,h,trap->R_RegisterShaderNoMip(icon.c_str()));
    }
    char name[MAX_QPATH]={};
    if (subject==2) Q_strncpyz(name,"Stormtrooper",sizeof(name));
    else trap->Cvar_VariableStringBuffer("name",name,sizeof(name));
    SCUI_Centered(x-18,y+h, w+36,13,.62f,name,scuText);
    SCUI_Centered(x-18,y+h+12,w+36,12,.53f,subject==2?"Opponent":subject==1?"Your character":"Leader",scuMuted);
}

static void floor() {
    const float extent=2200.f;
    polyVert_t vertices[4]={};
    for (int i=0;i<4;++i) {
        const float x=i==1||i==2 ? extent : -extent, y=i>=2 ? extent : -extent;
        VectorSet(vertices[i].xyz,x,y,0);
        vertices[i].st[0]=x/120.f; vertices[i].st[1]=y/120.f;
        for (int n=0;n<3;++n) vertices[i].modulate[n]=145;
        vertices[i].modulate[3]=255;
    }
    char backend[32];
    trap->Cvar_VariableStringBuffer("st_activeRenderer",backend,sizeof(backend));
    const char *material=!strcmp(backend,"rd-vanilla") ? "textures/imperial/e_concretefloor" : "st/weather/previewfloor";
    trap->R_AddPolysToScene(trap->R_RegisterShaderNoMip(material),4,vertices,1);
}

static void draw() {
    char choice[MAX_QPATH];
    trap->Cvar_VariableStringBuffer("model",choice,sizeof(choice));
    load(player,choice[0]?choice:"kyle/default"); load(opponent,"stormtrooper/default");
    const vec4_t sky={.14f,.18f,.21f,1};
    UI_FillRect(0,0,640,480,sky);
    refdef_t view={};
    view.rdflags=RDF_NOWORLDMODEL|RDF_ST_SETUP_PREVIEW;
    view.time=uiInfo.uiDC.realTime;
    view.width=uiInfo.uiDC.glconfig.vidWidth; view.height=uiInfo.uiDC.glconfig.vidHeight;
    if (!view.height || !view.width) return;
    const bool camera=setupPreview::kind==setupPreview::Kind::Camera;
    const char *setting=ssui.setting>=0 ? ssSettings[ssui.setting].name : "";
    const bool lamps=setupPreview::kind==setupPreview::Kind::World &&
        setupSections::among(setting,{"r_stLampReach","r_stEmissionLight","r_stIndirectLight","r_stAmbientFill"});
    const bool weapon=camera && !strcmp(setting,"cg_fovViewmodel");
    const bool smoothing=camera && strstr(setting,"Damp");
    const float moving=smoothing ? 31.f*sinf(view.time*.0022f) : 0.f;
    if (!following || !smoothing) targetY=cameraY=moving;
    if (smoothing) {
        const float dt=Com_Clamp(0,60,uiInfo.uiDC.frameTime)*.001f;
        targetY+=(moving-targetY)*(1.f-expf(-dt*(2.f+20.f*draft("cg_thirdPersonTargetDamp"))));
        cameraY+=(targetY-cameraY)*(1.f-expf(-dt*(2.f+20.f*draft("cg_thirdPersonCameraDamp"))));
    }
    following=smoothing;
    vec3_t angles={camera?draft("cg_thirdPersonPitchOffset"):5.f,camera?draft("cg_thirdPersonAngle"):5.f,0};
    if (weapon) VectorClear(angles);
    AnglesToAxis(angles,view.viewaxis);
    const float offset=camera?draft("cg_thirdPersonVertOffset"):16.f;
    VectorSet(view.vieworg,0,cameraY,24+offset);
    if (!weapon) {
        VectorMA(view.vieworg,-(camera?draft("cg_thirdPersonRange"):120.f),view.viewaxis[0],view.vieworg);
        VectorMA(view.vieworg,-(camera?draft("st_cameraShoulder"):18.f),view.viewaxis[1],view.vieworg);
        view.vieworg[2]=std::max(4.f,view.vieworg[2]);
    }
    const float fov=Com_Clamp(1,150,camera?draft("cg_fov"):80.f);
    view.fov_y=2.f*atanf(.75f*tanf(fov*M_PI/360.f))*180.f/M_PI;
    view.fov_x=2.f*atanf((float)view.width/view.height*tanf(view.fov_y*M_PI/360.f))*180.f/M_PI;
    trap->R_ClearScene();
    floor();
    const auto arch=trap->R_RegisterModel("models/map_objects/imperial/archway.md3");
    const auto crate=trap->R_RegisterModel("models/map_objects/imperial/crate.md3");
    const auto lamp=trap->R_RegisterModel("models/map_objects/imperial/floorlight.md3");
    for (int i=-2;i<=3;++i) {
        if (i==0) continue;
        model(arch,nullptr,i*220.f,15,0,0);
        model(crate,nullptr,i*220.f-32,-122,0,14);
        model(lamp,nullptr,i*220.f-52,93,0,0);
        vec3_t light={i*220.f-52,93,27};
        trap->R_AddLightToScene(light,115,1,.67f,.32f);
    }
    if (lamps) {
        // A front-end room has no BSP lamp surfaces or light grid. Give the
        // actor a nearby fixture and a broad, warm fill for this sample.
        model(lamp,nullptr,20,30,0,0);
        const float reach=draft("r_stLampReach")*35.f;
        const float emission=draft("r_stEmissionLight");
        if (draft("r_stLampLights") && reach>0.f && emission>0.f) {
            vec3_t light={20,30,24};
            trap->R_AddLightToScene(light,reach,emission,.62f*emission,.32f*emission);
        }
        if (draft("r_stBouncedLight")) {
            const float bounce=draft("r_stIndirectLight");
            vec3_t reflected={-45,-25,22};
            trap->R_AddLightToScene(reflected,95,.28f*bounce,.21f*bounce,.14f*bounce);
            if (setupSections::vulkanSettings(setupNav::renderer) && draft("r_stRayBounce") && draft("r_stLampLights")) {
                vec3_t wall={8,-30,28};
                trap->R_AddLightToScene(wall,78,.09f*bounce*draft("r_stEmissionLight"),.16f*bounce*draft("r_stEmissionLight"),.31f*bounce*draft("r_stEmissionLight"));
            }
        }
    }
    if (!weapon) model(0,&player,0,moving,24,0);
    model(0,&opponent,325,-23,24,180);
    if (weapon && draft("cg_drawGun")!=0) {
        float gunFov=draft("cg_fovViewmodel");
        const float reach=13.f*tanf((gunFov>0?gunFov:fov)*M_PI/360.f)/tanf(fov*M_PI/360.f);
        model(trap->R_RegisterModel("models/weapons2/briar_pistol/briar_pistol.md3"),nullptr,reach,-5,view.vieworg[2]-5,0);
    }
    trap->R_RenderScene(&view);
    if (setupPreview::kind==setupPreview::Kind::Interface && ssui.setting>=0 &&
        (!strcmp(ssSettings[ssui.setting].group,"Portraits") || !strcmp(ssSettings[ssui.setting].group,"HUD"))) drawPortrait();
}
}
