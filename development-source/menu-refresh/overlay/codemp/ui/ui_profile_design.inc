/* Native profile instruments, shared virtual canvas and hit rectangles. */
static float pixelAspect(){return uiInfo.uiDC.yscale/uiInfo.uiDC.xscale;}
static void instrument(const char *asset,float x,float y,float w,float h){
    float a=pixelAspect(),edge=std::min(w*.18f,10.f*a),top=std::min(h*.24f,9.f);
    float xs[]={x,x+edge,x+w-edge,x+w},ys[]={y,y+top,y+h-top,y+h};
    float u[]={0,.13f,.86f,1},v[]={0,.24f,.76f,1};
    qhandle_t shader=STPlateArt(asset);trap->R_SetColor(NULL);
    for(int j=0;j<3;j++)for(int i=0;i<3;i++)
        STPlateQuad(shader,xs[i],ys[j],xs[i+1]-xs[i],ys[j+1]-ys[j],u[i],v[j],u[i+1],v[j+1],NULL);
}
static void plateButton(int id,float x,float y,float w,float h,const char *caption,const char *glyph,bool on=false){
    bool hot=hit(id,x,y,w,h);instrument(on?"gfx/st_profile/gold_button":"gfx/st_profile/tab",x,y,w,h);
    const float *ink=on?smGold:hot?smCyan:smWhite;
    float gh=h*.52f,gw=gh*pixelAspect();
    if(glyph)SMUI_Icon(va("gfx/st_profile/icon_%s",glyph),x+8+gw/2,y+(h-gh)/2,gh,ink);
    float start=glyph?13+gw:4;
    label(x+start,y,w-start-4,h,caption,ink,.69f,glyph?ITEM_ALIGN_LEFT:ITEM_ALIGN_CENTER);
}
static void cosmeticMark(unsigned id,float centerX,float centerY,float height,unsigned rgb){
    STPlateMark(STEmblemAvailable(id,STPlateLocalPack()),centerX,centerY-height*.5f,height,pixelAspect(),rgb,1,height<32);
    trap->R_SetColor(NULL);
}
static int previewSample=1;
static const int previewDistances[]={160,600,1024};
static const float *previewTeamColor(){
    uiClientState_t state;
    char info[MAX_INFO_STRING];
    trap->GetClientState(&state);
    if(state.connState!=CA_ACTIVE || state.clientNum<0 || state.clientNum>=MAX_CLIENTS ||
       !trap->GetConfigString(CS_SERVERINFO,info,sizeof(info)))return NULL;
    int gametype=atoi(Info_ValueForKey(info,"g_gametype"));
    if(!trap->GetConfigString(CS_PLAYERS+state.clientNum,info,sizeof(info)))return NULL;
    return STPlateTeamColor(gametype,atoi(Info_ValueForKey(info,"t")));
}
static void preview(float center,float bottom,float h,float limit,bool sample=false){
    int v[STP_COUNT];STPlateValues(v);
    if(!v[STP_MODE]){label(center-limit/2,bottom-h,limit,h,"Nameplates off",muted,.64f,ITEM_ALIGN_CENTER);return;}
    float fade=1.f;
    if(sample){
        int distance=previewDistances[previewSample];
        fade=STPlateDistanceAlpha(v,(float)distance);
        if(fade<=0){label(center-limit/2,97,limit,18,"Beyond visibility distance",muted,.58f,ITEM_ALIGN_CENTER);return;}
        h*=STPlateDistanceScale(v,(float)distance);
    }
    // Represent the head gap in the miniature player card and settings well.
    bottom-=(v[STP_OFFSET]-6)*(sample?.36f:.23f);
    qhandle_t texture=portraitImage(draft.portrait);unsigned char rgb[768];
    const unsigned char *thumbnail=!texture&&STFaceDecode(draft.face.c_str(),rgb)?rgb:NULL;
    STPlatePaint(center,bottom,h,pixelAspect(),limit,fade,v,draft.name.c_str(),texture,thumbnail,draft.card.badge,draft.card.rgb,previewTeamColor());
}
static void profileTitle(const char *title){
    SMUI_Icon("ui/assets/sabertrials/main/emblem",29,30,24,smCyan);
    label(44,28,111,17,"SABER TRIALS",smWhite,.68f);label(44,44,110,12,"MOTU INTERACTIVE",muted,.46f);
    if(!strcmp(title,"Player Profile")&&!strcmp(title,STML_Translate(title))&&STPlateLocalPack()){
        float w=std::min(233.f,212.f*pixelAspect());
        SMUI_Image(ST_EMBLEM_LOCAL_TITLE,158,41-w/(16*pixelAspect()),w,w/(8*pixelAspect()),smWhite);
    }else label(161,22,288,37,title,smWhite,1.13f);
    line(16,63,608);
}
static void profileShell(){
    profileTitle("Player Profile");
    plateButton(OpenIdentity,15,84,94,29,"Identity","identity",page==Identity);
    plateButton(OpenDetails,15,119,94,29,"Player Card","card",page==Details);
    plateButton(Appearance,15,154,94,29,"Appearance","appearance");
    instrument("gfx/st_profile/panel",115,74,337,317);
    ST_ProfileStagePanel(459,74,167,316);
    plateButton(Back,18,404,82,29,"Back",NULL);
    plateButton(ShowSlots,275,404,105,29,"Load Profile","load");
    plateButton(StoreSlots,495,403,128,30,"Save Profile","save",true);
}
static void avatarPanel(){
    label(124,87,107,15,"AVATAR",muted,.60f);
    float w=107,h=std::min(117.f,w/pixelAspect());
    instrument("gfx/st_profile/panel",122,106,110,124);
    picture(draft.portrait,126,108+(120-h)/2,102,h,draft.face);
    plateButton(Pick,123,238,108,25,"Choose Image","image");
    if(!draft.portrait.empty())button(ClearAvatar,135,268,84,18,"Restore default");
    line(123,295,106);label(123,301,108,17,"NAMEPLATE PREVIEW",muted,.53f);
    preview(177,354,31,105);
}
static void compactField(int id,float x,float y,float w,const char *title,const std::string &value){
    label(x,y,w,15,title,muted,.59f);
    bool hot=hit(id,x,y+17,w,25);RUI_Control(x,y+17,w,25,"field",editing==id,hot);
    std::string text=value;if(editing==id&&((uiInfo.uiDC.realTime/500)&1)==0)text+="|";
    label(x+6,y+17,w-12,25,text.empty()?"Optional":text.c_str(),text.empty()?muted:smWhite,.68f);
}
static void identity(){
    profileShell();avatarPanel();const float x=241,w=200;
    compactField(EditName,x,84,w,"DISPLAY NAME",draft.name);
    label(x,134,w,15,"NAME EMBLEM",muted,.59f);
    const stEmblemDef *e=STEmblemAvailable(draft.card.badge,STPlateLocalPack());
    bool hot=hit(ChooseMark,x,152,w,28);RUI_Control(x,152,w,28,"field",false,hot);
    if(e&&e->id)cosmeticMark(e->id,x+15,166,20,draft.card.rgb);
    label(x+(e&&e->id?31:7),152,w-47,28,e?e->name:"Choose emblem",smWhite,.66f);
    label(x+w-22,152,18,28,">",smCyan,.73f,ITEM_ALIGN_CENTER);
    label(x,186,w,15,"COUNTRY / REGION",muted,.59f);
    int region=STRegionIndex(draft.card.region);
    hot=hit(ChooseRegion,x,204,w,25);RUI_Control(x,204,w,25,"field",false,hot);
    if(region>=0)flag(region,x+8,210,13);
    label(x+(region>=0?32:8),204,w-42,25,region<0?"Choose region":stRegions[region].name,smWhite,.67f);
    label(x,236,w,15,"PREFERRED SABER STYLE",muted,.59f);
    const char *styles[]={"Single","Dual","Staff","All"},*art[]={"single","dual","staff"};
    for(int i=0;i<4;i++){float sx=x+50*i;bool on=i==3?draft.card.styles==7:(draft.card.styles&(1<<i))&&draft.card.styles!=7;
        bool hover=hit(i==3?AllStyles:Single+i,sx,255,47,51);
        instrument(on?"gfx/st_profile/gold_button":"gfx/st_profile/tab",sx,255,47,51);
        if(i<3)icon(art[i],sx+23.5f,260,23,on?smGold:smCyan);
        else for(int j=0;j<3;j++)icon(art[j],sx+12+j*11,265,14,on?smGold:smCyan);
        label(sx+2,285,43,18,styles[i],on?smGold:hover?smCyan:smWhite,.57f,ITEM_ALIGN_CENTER);
    }
    compactField(EditTagline,x,315,w,"TAGLINE",draft.tagline);
}
static void details(){
    profileShell();avatarPanel();const float x=241,w=200;
    compactField(EditClan,x,84,w,"CLAN",draft.card.clan);compactField(EditTeam,x,133,w,"TEAM",draft.card.team);
    label(x,185,w,15,"DOMINANT HAND",muted,.59f);
    button(Hand,x,201,w,25,draft.card.left?"Left-handed":"Right-handed");
    label(x,239,w,15,"MULTIPLAYER",muted,.59f);
    button(Share,x,256,w,27,draft.share?"Share my player card: On":"Share my player card: Off",draft.share);
    label(x,286,w,17,"Shares your emblem, portrait and card details.",muted,.50f);
    plateButton(ChoosePlate,x,330,w,31,"Nameplate settings","plate");
}
struct Rail {int id;float x,y,w;int low,high;};static std::vector<Rail> rails;
static void slideValue(int id,int val){
    if(id==CropZoom){zoom=val*.01f;return;}
    if(id>=TintFirst&&id<TintFirst+3){int bits=(2-id+TintFirst)*8;draft.card.rgb=(draft.card.rgb&~(255u<<bits))|((unsigned)val<<bits);return;}
    int k=id-PlateFirst;if(k>=0&&k<STP_COUNT)trap->Cvar_Set(stPlateSettings[k].key,va("%d",STPlateClamp(k,val)));
}
static void slider(int id,float x,float y,float w,const char *title,int value,int lo,int hi,const char *suffix){
    label(x,y,w*.54f,17,title,muted,.60f);
    label(x+w*.54f,y,w*.46f,17,va("%d%s",value,suffix),smWhite,.58f,ITEM_ALIGN_RIGHT);
    float l=x+4,r=x+w-4,at=l+(r-l)*(value-lo)/(float)(hi-lo);
    if(sliding==id){
        int pos=(int)floorf(lo+Com_Clamp(0.f,1.f,(uiInfo.uiDC.cursorx-l)/(r-l))*(hi-lo)+.5f);
        if(pos!=value)slideValue(id,pos);
    }
    bool hot=hit(id,x,y+15,w,14);rails.push_back({id,l,y+15,r-l,lo,hi});
    if(!themeClassic){shell::track(l,y+22,r-l,(at-l)/(r-l),hot||sliding==id);return;}
    UI_FillRect(l,y+20,r-l,2,rule);UI_FillRect(l,y+20,std::max(0.f,at-l),2,smCyan);
    UI_FillRect(at-1.65f*pixelAspect(),y+16,3.3f*pixelAspect(),10,hot||sliding==id?smGold:smWhite);
}
static void filterMarks(){
    markMatches.clear();std::string q=markQuery;for(char &c:q)if(c>='A'&&c<='Z')c+=32;
    for(int i=0;i<ST_EMBLEM_COUNT;i++){const stEmblemDef &e=stEmblems[i];
        if(!STEmblemAvailable(e.id,STPlateLocalPack()) || (markCategory>=0 && e.id && (int)e.category!=markCategory))continue;
        std::string s=e.name;for(char &c:s)if(c>='A'&&c<='Z')c+=32;
        if(s.find(q)!=std::string::npos)markMatches.push_back(i);
    }
    markFirst=0;
}
static void emblems(){
    profileTitle("Name Emblems");ST_ProfileStagePanel(459,74,167,316);instrument("gfx/st_profile/panel",17,73,292,318);
    compactField(EmblemQuery,25,83,142,"SEARCH",markQuery);
    button(EmblemCategory,173,100,125,25,markCategory<0?"All categories":stEmblemCategoryNames[markCategory]);
    const int cols=5,visible=20;
    for(int i=0;i<visible&&markFirst+i<(int)markMatches.size();i++){
        const stEmblemDef &e=stEmblems[markMatches[markFirst+i]];
        float x=25+(i%cols)*55,y=141+(i/cols)*57;
        bool hot=hit(GalleryFirst+i,x,y,52,51);instrument(e.id==draft.card.badge?"gfx/st_profile/gold_button":"gfx/st_profile/tab",x,y,52,51);
        if(e.id)cosmeticMark(e.id,x+26,y+20,28,draft.card.rgb);
        label(x+2,e.id?y+36:y+12,48,e.id?13:25,e.name,e.id==draft.card.badge?smGold:hot?smCyan:smWhite,.49f,ITEM_ALIGN_CENTER);
    }
    if(markFirst>0)button(EmblemUp,24,366,62,18,"Previous");
    if(markFirst+visible<(int)markMatches.size())button(EmblemDown,237,366,62,18,"Next");
    label(87,366,145,18,va("%d / %d",markMatches.empty()?0:markFirst/20+1,(int)(markMatches.size()+19)/20),muted,.54f,ITEM_ALIGN_CENTER);
    instrument("gfx/st_profile/panel",314,73,138,318);
    const stEmblemDef *e=STEmblemAvailable(draft.card.badge,STPlateLocalPack());
    if(e&&e->id)cosmeticMark(e->id,383,147,83,draft.card.rgb);
    label(319,202,128,24,e?e->name:"Off",smGold,.77f,ITEM_ALIGN_CENTER);
    const char *colors[]={"Red","Green","Blue"};
    for(int i=0;i<3;i++)slider(TintFirst+i,326,238+i*34,114,colors[i],(draft.card.rgb>>(16-8*i))&255,0,255,"");
    button(ResetTint,326,345,116,26,"Reset color");
    plateButton(GalleryDone,486,401,133,30,"Done",NULL,true);
}
static void plates(){
    int v[STP_COUNT];STPlateValues(v);profileTitle("Nameplates");ST_ProfileStagePanel(459,74,167,316);
    instrument("gfx/st_profile/panel",18,72,432,60);
    button(PreviewDistance,28,90,107,25,va("%d units",previewDistances[previewSample]));
    preview(291,128,26,230,true);instrument("gfx/st_profile/panel",18,140,432,253);
    const char *modes[]={"Off","Always visible","On aim only"};
    button(PlateFirst+STP_MODE,27,150,116,26,modes[v[STP_MODE]]);
    button(PlateFirst+STP_STYLE,150,150,143,26,v[STP_STYLE]?"Enhanced Saber Trials":"Classic JKA");
    if(RUI_Connected())button(PreviewWorld,299,150,143,26,"Live preview");
    const char *units[]={"%","%","%","%","%"," units"," px"};
    for(int i=0;i<7;i++){
        int k=STP_SIZE+i;const stPlateSetting &s=stPlateSettings[k];
        slider(PlateFirst+k,27+((i%2)*134),186+(i/2)*49,123,s.label,v[k],s.low,s.high,units[i]);
        int j=STP_AV+i;
        button(PlateFirst+j,299,184+i*28,143,23,va("%s: %s",stPlateSettings[j].label,v[j]?"On":"Off"),v[j]!=0);
    }
    plateButton(Back,19,404,93,29,"Back",NULL);
}
