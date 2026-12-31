// A private Ghoul2 scene shared by the title screen, Identity and the wardrobe.
namespace profileStage {
enum { Orbit=740, Zoom, Auto };
static const float deckRadius=23.f, deckBottom=-4.8f;
static struct Actor {
    std::string choice, folder, wear[2];
    void *g2=nullptr;
    qhandle_t skin=0, pieces[2]={};
    int slot=-1, head=-1, feet[2]={-1,-1}, hands[2]={-1,-1}, back=-1;
    float bottom=-24, top=40, radius=14;
    bool emote=false;
} actor;
static struct Camera {
    bool ready=false, turning=false, rend2=false, vanilla=false;
    float yaw=0, stored=-1, zoom=1;
    bool controlsOpen=false;
    int tick=-1, drag=0;
    float trackX=0, trackW=0, grabX=0, grabYaw=0;
    bool held=false;
} camera;
static struct Materials {
    qhandle_t bay=0, top=0, rim=0, floor=0, shadow=0, exposure=0;
} art;
// The retail species/clothing editor still uses its model item's data in its
// native button handlers. Hide that item's drawing only during the menu paint.
static itemDef_t *editorItem=nullptr;
static std::string completeModel(std::string choice) {
    if(choice.empty())choice="kyle";
    if(choice.find('/')==std::string::npos)choice+="/default";
    return choice;
}

static void shutdown() {
    if(actor.g2) trap->G2API_CleanGhoul2Models(&actor.g2);
    actor=Actor{}; camera=Camera{}; art=Materials{}; editorItem=nullptr;
}
static void setup() {
    const auto renderer=SPUI_Var("st_activeRenderer");
    const bool rend2=!Q_stricmp(renderer.c_str(),"rd-rend2"), vanilla=!Q_stricmp(renderer.c_str(),"rd-vanilla");
    if(camera.ready && camera.rend2==rend2 && camera.vanilla==vanilla)return;
    if(camera.ready)shutdown();
    trap->Cvar_Register(nullptr,"st_profileOrbit","0",CVAR_ARCHIVE);
    trap->Cvar_Register(nullptr,"st_profileZoom","1",CVAR_ARCHIVE);
    trap->Cvar_Register(nullptr,"st_profileAutoRotate","1",CVAR_ARCHIVE);
    camera.rend2=rend2;camera.vanilla=vanilla;
    art.bay=trap->R_RegisterShaderNoMip("gfx/st_profile_stage/chamber");
    art.top=trap->R_RegisterShaderNoMip("st/profile_stage/deck");
    art.rim=trap->R_RegisterShaderNoMip("st/profile_stage/rim");
    art.floor=trap->R_RegisterShaderNoMip("st/profile_stage/reflection");
    art.shadow=trap->R_RegisterShaderNoMip("st/profile_stage/contact");
    art.exposure=trap->R_RegisterShaderNoMip("st/profile_stage/exposure");
    camera.ready=true;
}
static void updateCamera() {
    setup();
    float saved=Com_Clamp(0,360,trap->Cvar_VariableValue("st_profileOrbit"));
    bool turning=trap->Cvar_VariableValue("st_profileAutoRotate")!=0;
    int now=uiInfo.uiDC.realTime;
    if(camera.tick<0 || saved!=camera.stored || turning!=camera.turning)camera.yaw=saved;
    else if(turning && camera.drag!=Orbit && now>=camera.tick)
        camera.yaw=fmodf(camera.yaw+(now-camera.tick)*.008f,360.f);
    camera.tick=now; camera.turning=turning; camera.stored=saved;
    camera.zoom=Com_Clamp(.75f,1.15f,trap->Cvar_VariableValue("st_profileZoom"));
}
static int bolt(const char *preferred,const char *fallback) {
    int index=trap->G2API_AddBolt(actor.g2,0,preferred);
    return index>=0 ? index : trap->G2API_AddBolt(actor.g2,0,fallback);
}
static bool point(int boltIndex,const vec3_t angles,const vec3_t origin,float size,vec3_t out) {
    vec3_t scale={size,size,size}; mdxaBone_t m;
    if(boltIndex<0 || !trap->G2API_GetBoltMatrix(actor.g2,0,boltIndex,&m,angles,origin,
                                                 uiInfo.uiDC.realTime,nullptr,scale))return false;
    for(int i=0;i<3;++i)out[i]=m.matrix[i][3];
    return true;
}
// Stock R_ModelBounds does not return bounds for GLM. Measure the active idle
// mesh at its actual foot/head locations and keep the skeleton as the fallback.
static bool surfaceAt(const vec3_t site,bool fromAbove,float &z) {
    G2Trace_t hits={};
    for(auto &hit:hits)hit.mEntityNum=-1;
    vec3_t zero={},scale={1,1,1},start={site[0],site[1],fromAbove?384.f:-384.f},
           end={site[0],site[1],fromAbove?-384.f:384.f};
    trap->G2API_CollisionDetect(hits,actor.g2,zero,zero,uiInfo.uiDC.realTime,0,start,end,scale,0,0,0);
    if(hits[0].mEntityNum!=0)return false;
    z=hits[0].mCollisionPosition[2];
    return true;
}
static void measure() {
    vec3_t zero={},p={}; float sole=384, crown=-384, side=0, crossing;
    for(int index:actor.feet)if(point(index,zero,zero,1,p)) {
        float height=p[2]-3;
        if(surfaceAt(p,false,crossing))height=crossing;
        sole=std::min(sole,height);
    }
    if(point(actor.head,zero,zero,1,p)) {
        crown=p[2]+3;
        if(surfaceAt(p,true,crossing))crown=std::max(crown,crossing);
    }
    if(sole==384 && surfaceAt(zero,false,crossing))sole=crossing;
    if(crown==-384 && surfaceAt(zero,true,crossing))crown=crossing;
    actor.bottom=sole!=384?sole:-24;
    actor.top=crown>actor.bottom+3?crown:actor.bottom+64;
    for(int index:actor.hands)if(point(index,zero,zero,1,p))side=std::max(side,sqrtf(p[0]*p[0]+p[1]*p[1])+3);
    actor.radius=std::max(side,(actor.top-actor.bottom)*.23f);
}
static void idle() {
    char gla[MAX_QPATH]={};trap->G2API_GetGLAName(actor.g2,0,gla);
    char *slash=strrchr(gla,'/'); if(!slash)return;
    *slash=0;
    int group=UI_ParseAnimationFile((std::string(gla)+"/animation.cfg").c_str(),nullptr,qfalse);
    if(group<0)return;
    for(int anim:{BOTH_STAND1IDLE1,BOTH_STAND2IDLE1,BOTH_STAND1,BOTH_STAND2}) {
        const auto &a=bgAllAnims[group].anims[anim];
        if(a.numFrames<=1 || !a.frameLerp)continue;
        if(trap->G2API_SetBoneAnim(actor.g2,0,"model_root",a.firstFrame,a.firstFrame+a.numFrames,
            BONE_ANIM_OVERRIDE_LOOP,50.f/a.frameLerp,uiInfo.uiDC.realTime,-1,0))return;
    }
}
static void load(const std::string &choice,int slot) {
    if(actor.choice==choice && actor.slot==slot)return;
    if(actor.g2)trap->G2API_CleanGhoul2Models(&actor.g2);
    actor=Actor{};actor.choice=choice;actor.slot=slot;
    trap->Cvar_Set("ui_stProfilePreviewAvailable","0");
    const auto split=choice.find('/');
    actor.folder=choice.substr(0,split);
    const std::string variant=split==std::string::npos?"default":choice.substr(split+1);
    if(!sp::atom(actor.folder) || variant.empty() || variant.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_- |")!=std::string::npos)return;
    const auto root="models/players/"+actor.folder+"/";
    std::string skin=variant.find('|')!=std::string::npos?root+"|"+variant:root+"model_"+variant+".skin";
    char uniform[MAX_QPATH];
    if(slot && !ST_StockModularJedi(actor.folder.c_str()) && ST_StockUniformPath(actor.folder.c_str(),variant.c_str(),ST_TffaTeamAt(slot-1),uniform) && SPUI_Exists(uniform))skin=uniform;
    if(skin.size()>=MAX_QPATH)return;
    actor.skin=trap->R_RegisterSkin(skin.c_str());
    if(!actor.skin || trap->G2API_InitGhoul2Model(&actor.g2,(root+"model.glm").c_str(),0,actor.skin,0,0,0)<0) {
        if(actor.g2)trap->G2API_CleanGhoul2Models(&actor.g2);
        return;
    }
    trap->G2API_SetSkin(actor.g2,0,actor.skin,actor.skin);
    idle();
    actor.head=bolt("*head_top","cranium");actor.back=bolt("*back","thoracic");
    actor.feet[0]=bolt("*l_leg_foot","ltarsal");actor.feet[1]=bolt("*r_leg_foot","rtarsal");
    actor.hands[0]=bolt("*l_hand","lhand");actor.hands[1]=bolt("*r_hand","rhand");
    measure();
    trap->Cvar_Set("ui_stProfilePreviewAvailable","1");
}
static void dress(const std::string &choice,bool outfitDraft) {
    char key[2*MAX_QPATH+16];ST_OutfitKey(choice.c_str(),key,sizeof(key));
    const std::string pair=SPUI_Var(key);const auto comma=pair.find(',');
    for(int i=0;i<2;++i) {
        std::string name;
        if(outfitDraft)name=outfits.picked[i];
        else if(comma!=std::string::npos)name=i?pair.substr(comma+1):pair.substr(0,comma);
        else if(!Q_stricmp(choice.c_str(),completeModel(SPUI_Var("model")).c_str()))name=ST_WearableSuffix(SPUI_Var(i?"color2":"color1").c_str());
        if(!ST_WearableName(name.c_str()))name.clear();
        if(actor.wear[i]==name)continue;
        actor.wear[i]=name;actor.pieces[i]=0;
        if(!name.empty()){
            const std::string file=std::string(i?"capes/":"hats/")+name+".md3";
            actor.pieces[i]=trap->R_RegisterModel(("st_outfits/"+file).c_str());
            if(!actor.pieces[i])actor.pieces[i]=trap->R_RegisterModel(("models/cosmetics/"+file).c_str());
        }
    }
}
static bool attachment(int slot,const vec3_t angles,const vec3_t origin,float size,refEntity_t &piece) {
    // Follow the native wearable convention. The bolt matrix scales its
    // translation but normalizes its three axes; restore the physical size.
    const int index=slot?actor.back:actor.head;
    mdxaBone_t matrix;vec3_t scale={size,size,size};
    if(!actor.pieces[slot] || index<0 || !trap->G2API_GetBoltMatrix(actor.g2,0,index,&matrix,
       angles,origin,uiInfo.uiDC.realTime,nullptr,scale))return false;
    piece.hModel=actor.pieces[slot];piece.renderfx=RF_NOSHADOW|RF_LIGHTING_ORIGIN;
    for(auto &c:piece.shaderRGBA)c=255;
    for(int i=0;i<3;++i){
        for(int j=0;j<3;++j)piece.axis[i][j]=size*matrix.matrix[j][i];
        piece.origin[i]=matrix.matrix[i][3]-2*size*matrix.matrix[i][2];
    }
    piece.nonNormalizedAxes=size!=1?qtrue:qfalse;
    VectorCopy(piece.origin,piece.oldorigin);VectorCopy(piece.origin,piece.lightingOrigin);
    return true;
}
static void vertex(polyVert_t &v,float x,float y,float z,float s,float t,int light=255,int alpha=255) {
    VectorSet(v.xyz,x,y,z);v.st[0]=s;v.st[1]=t;
    for(int c=0;c<3;++c)v.modulate[c]=(byte)light;
    v.modulate[3]=(byte)alpha;
}
static void sheet(qhandle_t shader,float x,float y,float z,float rx,float ry,int alpha=255) {
    polyVert_t p[4];
    vertex(p[0],x-rx,y-ry,z,0,0,255,alpha);vertex(p[1],x+rx,y-ry,z,1,0,255,alpha);
    vertex(p[2],x+rx,y+ry,z,1,1,255,alpha);vertex(p[3],x-rx,y+ry,z,0,1,255,alpha);
    trap->R_AddPolysToScene(shader,4,p,1);
}
static void platform() {
    // One continuous chamfered ring. The atlas carries machined recesses,
    // panel breaks and alternating amber emitters on its real sloping wall.
    enum {segments=64};static polyVert_t top[segments*3],sides[segments*4*4];static bool built=false;
    if(!built) {
        const float radius[]={deckRadius,deckRadius+1,deckRadius+2.7f,deckRadius+3.2f,deckRadius+2.5f};
        const float z[]={0,-.45f,-2.7f,-3.65f,deckBottom},v[]={0,.12f,.67f,.83f,1};
        for(int i=0;i<segments;++i){
            float a=2*M_PI*i/segments,b=2*M_PI*(i+1)/segments;
            float ca=cosf(a),sa=sinf(a),cb=cosf(b),sb=sinf(b);
            polyVert_t *t=top+i*3;
            vertex(t[0],0,0,0,.5f,.5f);vertex(t[1],radius[0]*ca,radius[0]*sa,0,.5f+.5f*ca,.5f+.5f*sa);
            vertex(t[2],radius[0]*cb,radius[0]*sb,0,.5f+.5f*cb,.5f+.5f*sb);
            for(int j=0;j<4;++j){
                polyVert_t *p=sides+(i*4+j)*4;float u=i/4.f,n=(i+1)/4.f;
                int shade=(int)(204-28*ca+15*sa);
                vertex(p[0],radius[j]*ca,radius[j]*sa,z[j],u,v[j],shade);
                vertex(p[1],radius[j+1]*ca,radius[j+1]*sa,z[j+1],u,v[j+1],shade);
                vertex(p[2],radius[j+1]*cb,radius[j+1]*sb,z[j+1],n,v[j+1],shade);
                vertex(p[3],radius[j]*cb,radius[j]*sb,z[j],n,v[j],shade);
            }
        }
        built=true;
    }
    sheet(art.floor,0,0,deckBottom-.1f,63,63);
    trap->R_AddPolysToScene(art.top,3,top,segments);
    trap->R_AddPolysToScene(art.rim,4,sides,segments*4);
}
static void draw(float x,float y,float w,float h,const char *overrideModel,bool open=false) {
    if(w<=2 || h<=2)return;
    updateCamera();
    const bool draft=overrideModel && SPUI_IsMenu();
    const std::string live=completeModel(SPUI_Var("model"));
    std::string choice=overrideModel?overrideModel:live;
#ifdef ST_CONTROLS_QA
    // The existing native QA interface can request a missing skin or model.
    if(draft && !outfits.open)choice=SPUI_Var("ui_stProfileSelection");
#endif
    choice=completeModel(choice);
    const int slot=editorItem?0:ST_UniformSlot(SPUI_Var(draft?"ui_stProfileUniform":"st_uniform").c_str());
    load(choice,slot);
    if(actor.emote && !emui.editing) {
        actor.emote=false;
        if(actor.g2){idle();trap->Cvar_Set("ui_stProfilePreviewAvailable","1");}
    }
    const auto &dc=uiInfo.uiDC;
    refdef_t view={};view.x=(int)(x*dc.xscale);view.y=(int)(y*dc.yscale);
    view.width=(int)((x+w)*dc.xscale)-view.x;view.height=(int)((y+h)*dc.yscale)-view.y;
    if(view.width<=1 || view.height<=1)return;
    const float aspect=(float)view.width/view.height;
    // Preserve the background's native aspect. The edges extend beyond the
    // portrait aperture so ultra-wide displays reveal more of the hangar.
    const float u=std::min(1.f,aspect),v=std::min(1.f,1.f/aspect);
    trap->R_SetColor(nullptr);
    if(!open)trap->R_DrawStretchPic(x,y,w,h,.5f-u*.5f,.5f-v*.5f,.5f+u*.5f,.5f+v*.5f,art.bay);
    if(!actor.g2){SCUI_Centered(x+3,y+h*.42f,w-6,24,.49f,"Preview unavailable",scuMuted);return;}
    dress(choice,draft && outfits.open);
    const float percent=RUI_Connected() && !Q_stricmp(choice.c_str(),live.c_str())?trap->Cvar_VariableValue("ui_stLocalBodyScale"):0;
    const float size=percent>=1 && percent<=1023?percent*.01f:1;
    vec3_t origin={0,0,-actor.bottom*size+.15f},angles={0,180+camera.yaw,0};
    float height=(actor.top-actor.bottom)*size,radius=actor.radius*size;
    // Account for the actual oriented attachment bounds. Capes/large hats can
    // extend beyond the stock head and hand bolts in either dimension.
    refEntity_t attachments[2]={};bool hasPiece[2]={};
    for(int i=0;i<2;++i)if((hasPiece[i]=attachment(i,angles,origin,size,attachments[i]))) {
        vec3_t mins,maxs;
        trap->R_ModelBounds(actor.pieces[i],mins,maxs);
        for(int k=0;k<8;++k){
            vec3_t p={};for(int n=0;n<3;++n){
                p[n]=attachments[i].origin[n];
                for(int j=0;j<3;++j)p[n]+=attachments[i].axis[j][n]*(k&(1<<j)?maxs[j]:mins[j]);
            }
            height=std::max(height,p[2]);radius=std::max(radius,sqrtf(p[0]*p[0]+p[1]*p[1]));
        }
    }
    // The idle head bolt misses tall ornaments mounted behind the helmet.
    height*=1.10f;
    view.rdflags=RDF_NOWORLDMODEL;view.time=dc.realTime;view.fov_y=31.f;
    const float tanY=tanf(view.fov_y*M_PI/360.f),tanX=tanY*aspect;
    view.fov_x=2.f*atanf(tanX)*180.f/M_PI;
    vec3_t pitch={7.5f,0,0};AnglesToAxis(pitch,view.viewaxis);
    const float halfWidth=std::max(deckRadius+3.2f,radius),aim=(height+deckBottom)*.47f;
    const float distance=std::max((height-deckBottom+6)/(1.66f*tanY),
                                  halfWidth/(.92f*tanX)+halfWidth*.24f)/camera.zoom;
    VectorSet(view.vieworg,0,0,aim);VectorMA(view.vieworg,-distance,view.viewaxis[0],view.vieworg);
    trap->R_ClearScene();platform();
    sheet(art.shadow,0,0,.07f,13*size,10*size,116);
    for(int index:actor.feet){vec3_t loc;if(point(index,angles,origin,size,loc))sheet(art.shadow,loc[0],loc[1],.11f,4.7f*size,3.4f*size,202);}
    refEntity_t body={};body.ghoul2=actor.g2;body.customSkin=actor.skin;body.radius=std::max(height,radius)*1.7f;
    // RF_MINLIGHT adds a colored pickup glow in Vulkan. Use the same neutral
    // light for the character and wearables on every page sharing this stage.
    body.renderfx=RF_LIGHTING_ORIGIN|RF_NOSHADOW;
    const float *dye=slot && ST_StockModularJedi(actor.folder.c_str())?ST_UniformDye(ST_TffaTeamAt(slot-1)):nullptr;
    const char *colors[]={editorItem?"ui_char_color_red":"char_color_red",editorItem?"ui_char_color_green":"char_color_green",
                          editorItem?"ui_char_color_blue":"char_color_blue"};
    for(int i=0;i<3;++i)body.shaderRGBA[i]=(byte)(dye?dye[i]*255:Com_Clamp(0,255,trap->Cvar_VariableValue(colors[i])));
    body.shaderRGBA[3]=255;VectorSet(body.modelScale,size,size,size);AnglesToAxis(angles,body.axis);
    if(size!=1){for(auto &axis:body.axis)VectorScale(axis,size,axis);body.nonNormalizedAxes=qtrue;}
    VectorCopy(origin,body.origin);VectorCopy(origin,body.oldorigin);VectorSet(body.lightingOrigin,0,0,height*.53f);
    trap->R_AddRefEntityToScene(&body);
    for(int i=0;i<2;++i)if(hasPiece[i])trap->R_AddRefEntityToScene(&attachments[i]);
    vec3_t key={-39*size,26*size,height*1.25f}, fill={-22*size,-35*size,height*.60f},
           rim={16*size,-24*size,height*.89f};
    trap->R_AddLightToScene(key,132*size,.98f,.86f,.69f);
    trap->R_AddLightToScene(fill,88*size,.29f,.62f,.87f);
    trap->R_AddLightToScene(rim,110*size,.11f,.67f,1.f);
    trap->R_RenderScene(&view);
    trap->R_SetColor(nullptr);
    // The three renderers provide different lighting for scenes without a BSP.
    // Meter this portrait aperture locally. This leaves global exposure,
    // character materials, skin dyes and the UI outside the aperture alone.
    // The center of this additive mask multiplies the image by about 1 + gain.
    const bool perPixel=trap->Cvar_VariableValue("r_dlightMode")==2;
    float gain=camera.rend2 ? .10f : camera.vanilla ? .20f : perPixel ? .04f : .10f;
    // Without a level loaded the renderers light a figure less.
    if(!themeClassic && !RUI_Connected())gain+=.14f;
    const vec4_t exposure={gain,gain,gain,1};
    if(art.exposure){trap->R_SetColor(exposure);UI_DrawHandlePic(x,y,w,h,art.exposure);trap->R_SetColor(nullptr);}
    if(trap->Cvar_VariableValue("developer") && trap->Cvar_VariableValue("ui_stStageSample")) {
        float frame=0,speed=0;int first=0,last=0,flags=0;
        trap->G2API_GetBoneAnim(actor.g2,"model_root",dc.realTime,&frame,&first,&last,&flags,&speed,nullptr,0);
        Com_Printf("ST_STAGE sample=%d model=%s frame=%.1f loop=%d yaw=%.2f zoom=%.3f scale=%.2f bounds=%.1f,%.1f hat=%d cape=%d rgb=%d,%d,%d viewport=%d,%d,%d,%d\n",
            (int)trap->Cvar_VariableValue("ui_stStageSample"),choice.c_str(),frame,(flags&BONE_ANIM_OVERRIDE_LOOP)!=0,
            camera.yaw,camera.zoom,size,actor.bottom,actor.top,hasPiece[0],hasPiece[1],body.shaderRGBA[0],body.shaderRGBA[1],body.shaderRGBA[2],
            view.x,view.y,view.width,view.height);
        trap->Cvar_Set("ui_stStageSample","0");
    }
}
static void persist(int id,float value) {
    if(id==Orbit){camera.yaw=camera.stored=Com_Clamp(0,360,value);trap->Cvar_Set("st_profileOrbit",va("%.2f",camera.yaw));}
    if(id==Zoom){camera.zoom=Com_Clamp(.75f,1.15f,value);trap->Cvar_Set("st_profileZoom",va("%.3f",camera.zoom));}
}
static void move(){
    if(camera.held){
        // The fighter follows the pointer, as if turned by hand.
        persist(Orbit,fmodf(camera.grabYaw+(uiInfo.uiDC.cursorx-camera.grabX)*1.4f+7200.f,360.f));
        return;
    }
    if(!camera.drag || camera.trackW<=0)return;
    float t=Com_Clamp(0,1,(uiInfo.uiDC.cursorx-camera.trackX)/camera.trackW);
    persist(camera.drag,camera.drag==Orbit?t*360:.75f+.4f*t);
}
static void control(float x,float y,float w,int id){
    const bool orbit=id==Orbit;
    const float left=x+35, width=w-65, t=orbit?camera.yaw/360:(camera.zoom-.75f)/.4f;
    bool lit=SPUI_Over(x,y,w,13)||(!spui.mouse && spui.focus==id);
    SCUI_Fit(x,y+2,34,.44f,orbit?"Orbit":"Zoom",lit?scuGold:scuText);
    UI_FillRect(left,y+6,width,1.3f,scuLine);UI_FillRect(left,y+6,width*t,1.3f,scuCyan);
    UI_FillRect(left+width*t-1.1f,y+2,2.2f,9,lit?scuGold:scuCyan);
    SCUI_Fit(x+w-27,y+2,27,.42f,orbit?va("%d",int(camera.yaw+.5f)):va("%d%%",int(100*camera.zoom+.5f)),scuText);
    SPUI_Hit(x,y,w,13,id);
}
static void controls(float x,float y,float w){
    control(x,y,w,Orbit);control(x,y+15,w,Zoom);
    SPUI_Button(x,y+31,w,15,camera.turning?"Auto rotate: On":"Auto rotate: Off",Auto,0,camera.turning);
}
static bool click(int id) {
    if(id==743){camera.controlsOpen=!camera.controlsOpen;camera.drag=0;return true;}
    if(id==Auto) {
        persist(Orbit,camera.yaw);trap->Cvar_Set("st_profileAutoRotate",camera.turning?"0":"1");return true;
    }
    if(id!=Orbit && id!=Zoom)return false;
    if(spui.mouse)for(const auto &hit:spui.hits)if(hit.id==id) {
        camera.drag=id;camera.trackX=hit.x+35;camera.trackW=hit.w-65;move();break;
    }
    return true;
}
static bool key(int key,qboolean down){
    if(!down && key==A_MOUSE1){camera.drag=0;camera.held=false;}
    if(down && !themeClassic && !spui.modal && !spName.active && spui.mouse && !outfits.open &&
       SPUI_Over(256,40,366,400) && (key==A_MOUSE1 || key==A_MWHEELUP || key==A_MWHEELDOWN)) {
        bool free=true;
        for(const auto &hit:spui.hits)if(SPUI_Over(hit.x,hit.y,hit.w,hit.h))free=false;
        if(key!=A_MOUSE1){persist(Zoom,camera.zoom+(key==A_MWHEELUP?.05f:-.05f));return true;}
        if(free){spui.field=0;camera.drag=Orbit;camera.held=true;camera.trackW=0;camera.grabX=uiInfo.uiDC.cursorx;camera.grabYaw=camera.yaw;return true;}
    }
    if(!down || spui.field || spui.modal || (spui.focus!=Orbit && spui.focus!=Zoom))return false;
    int direction=(key==A_CURSOR_RIGHT||key==A_JOY14)?1:(key==A_CURSOR_LEFT||key==A_JOY13)?-1:0;
    if(!direction)return false;
    persist(spui.focus,spui.focus==Orbit?camera.yaw+direction*5:camera.zoom+direction*.025f);return true;
}
}
static void ST_ProfileStage(float x,float y,float w,float h,const char *modelOverride=nullptr) {
    profileStage::draw(x,y,w,h,modelOverride);
}
// The fighter on its lit platform with no backdrop, for the main menu.
static void ST_ProfileStageOpen(float x,float y,float w,float h,const char *model=nullptr) {
    profileStage::draw(x,y,w,h,model,true);
}
static void ST_ProfileStageShutdown(){profileStage::shutdown();}
static void ST_ProfileStageMouse(){if(profileStage::camera.drag)profileStage::move();}
static void ST_ProfileStagePanel(float x,float y,float w,float h,const char *model=nullptr) {
    profileStage::draw(x,y,w,h,model);
    const float sx=uiInfo.uiDC.yscale/uiInfo.uiDC.xscale;
    const vec4_t edge={.06f,.41f,.54f,.74f},glint={.1f,.85f,1,.94f};
    UI_FillRect(x+6*sx,y,w-12*sx,.6f,edge);UI_FillRect(x+6*sx,y+h-.6f,w-12*sx,.6f,edge);
    UI_FillRect(x,y+6,.6f*sx,h-12,edge);UI_FillRect(x+w-.6f*sx,y+6,.6f*sx,h-12,edge);
    for(int i=0;i<4;++i) {
        const float dx=i&1?-1.f:1.f,dy=i&2?-1.f:1.f,cx=i&1?x+w:x,cy=i&2?y+h:y;
        for(int n=0;n<6;++n)UI_FillRect(cx+dx*(6-n)*sx-(dx<0?1.2f*sx:0),cy+n*dy-(dy<0?1.2f:0),1.25f*sx,1.25f,glint);
    }
}
static void ST_ProfileStagePrepareEditor() {
    auto *menu=Menu_GetFocused();
    if(!menu || (Q_stricmp(menu->window.name,"playerMenu2") && Q_stricmp(menu->window.name,"ingame_player2")))return;
    auto *item=Menu_FindItemByName(menu,"character");
    if(!item || !(item->window.flags&WINDOW_VISIBLE))return;
    profileStage::editorItem=item;
    item->window.flags&=~WINDOW_VISIBLE;
}
static bool ST_ProfileStageCharacterEditor() {
    auto *item=profileStage::editorItem;
    if(!item)return false;
    item->window.flags|=WINDOW_VISIBLE;
    auto rect=item->window.rect;
    auto *menu=Menu_GetFocused();
    const auto *well=Menu_FindItemByName(menu,"st_editor_preview");
    if(well) {
        // The modern offline editor already supplies its own framed recess.
        rect=well->window.rect;
        rect.x+=2;rect.y+=2;rect.w-=4;rect.h-=4;
    } else if(!Q_stricmp(menu->window.name,"ingame_player2")) {
        // The retail in-game model well extends over the clothing list and
        // beyond its outer panel. Fit the stage into the available right rail.
        if(const auto *list=Menu_FindItemByName(menu,"headlistbox"))
            rect.x=list->window.rect.x+list->window.rect.w+7;
        rect.w=menu->window.rect.x+menu->window.rect.w-8-rect.x;
    }
    const auto choice=SPUI_Var("ui_char_model")+"/"+SPUI_Var("ui_char_skin_head")+"|"+
                      SPUI_Var("ui_char_skin_torso")+"|"+SPUI_Var("ui_char_skin_legs");
    if(!themeClassic) {
        ST_ProfileStageOpen(306,34,330,404,choice.c_str());
        profileStage::editorItem=nullptr;
        return true;
    }
    if(well)ST_ProfileStage(rect.x,rect.y,rect.w,rect.h,choice.c_str());
    else ST_ProfileStagePanel(rect.x,rect.y,rect.w,rect.h,choice.c_str());
    profileStage::editorItem=nullptr;
    return true;
}
namespace wardrobe { static void emotes(); static void emoteName(); }
static void ST_ProfileStageEmotes() {
    // The editor already implements regular and JA+ playback. Lend it the
    // stage's instance only during its synchronous animation/draw call. The
    // native menu item never acquires ownership and remains hidden.
    const auto &choice=spui.draft.value.model;
    profileStage::load(profileStage::completeModel(choice),ST_UniformSlot(SPUI_Var("ui_stProfileUniform").c_str()));
    auto *item=Menu_FindItemByName(Menu_GetFocused(),"st_profile_preview");
    void *previous=item?item->ghoul2:nullptr;
    if(item)item->ghoul2=profileStage::actor.g2;
    if(!themeClassic)wardrobe::emotes();
    else EM_DrawEditor();
    if(item)item->ghoul2=previous;
    profileStage::actor.emote=true;
    if(!themeClassic){
        refresh::image("hologram",406,40,226,380,refresh::cyan,.20f);
        ST_ProfileStageOpen(410,50,212,352,choice.c_str());
        wardrobe::emoteName();
        return;
    }
    if(emui.field!=1) {
        const bool missing=jaEditor && !emui.clips.empty() && !emui.clips[emui.selected].frames;
        ST_ProfileStagePanel(462,147,156,missing?170:198,choice.c_str());
    }
}
