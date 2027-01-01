/* This menu paints and receives input through the active Jedi Academy renderer. */
#include "profile_card.h"
#include "avatar_thumbnail.h"
#include "regions.h"
#include "avatar_image.h"
#include "lounge_media.h"
#include "qcommon/st_emoji.h"
#include "community_social.h"
#include "profile_slots.h"
#define ST_PROFILE_UI_TEXT
#include "nameplate_draw.h"
#undef ST_PROFILE_UI_TEXT
qboolean UI_IsSaberTwoHanded(const char *saberName);
namespace identityMenu {
enum Page { Closed, Identity, Details, Regions, Crop, Community, Lounge, About, Credits, Confirm, Emblems, Plates, Slots, LivePlate };
enum Action { Back=1, OpenIdentity, OpenDetails, Appearance, OpenLounge, OpenAbout, OpenCredits, Site,
              Discord, EditName, EditClan, EditTeam, ChooseRegion, Search, Prev, Next, Single, Dual, Staff,
              Hand, Share, Save, Pick, ClearAvatar, ZoomOut, ZoomIn, Center, UseCrop, CancelCrop,
              Discard, Keep, Nameplates, AimCards, NoRegion, Connect, Compose, Send, LinkChannel, Giphy, PickEmoji, Languages, GifQuery, RunQuery, ChatGIFs, CatalogGIFs, BrowseGiphy, SearchPrev, SearchNext, LangToggle, LangFrom, LangTo, ShowOriginal, CloseTools, RegionStart=100, ChooseMark=140,EditTagline,AllStyles,ChoosePlate,ShowSlots,StoreSlots,PreviewWorld,
              EmblemQuery,EmblemCategory,EmblemUp,EmblemDown,ResetTint,GalleryDone,PreviewDistance,
              PlateFirst=300,TintFirst=340,CropZoom=350,GalleryFirst=400,EmojiFirst=500,EmojiPrev=524,EmojiNext,GifFirst=550,LangFirst=570 };
struct Hit {int id;float x,y,w,h;};
struct Profile {
    stProfileCard card={}; std::string name, portrait, face, tagline; bool share=false;
    bool operator==(const Profile& o) const {
        return tagline==o.tagline && card.rgb==o.card.rgb && name==o.name && portrait==o.portrait && face==o.face && share==o.share &&
               card.left==o.card.left && card.styles==o.card.styles && card.badge==o.card.badge &&
               !strcmp(card.region,o.card.region) && !strcmp(card.clan,o.card.clan) && !strcmp(card.team,o.card.team);
    }
};
static const vec4_t surface={.013f,.055f,.078f,.96f}, shadow={.008f,.023f,.035f,.92f},
    muted={.62f,.76f,.80f,1},rule={.12f,.39f,.46f,.85f};
static Page regionsReturn=Identity,plateReturn=Details;
static Page page=Closed,returnPage=Identity;
static bool gallery=false,profileOwner=false,keyboard=false,replaceText=false,drag=false;
static int sliding=-1,markCategory=0,markFirst=0;
static std::string markQuery;
static std::vector<int> markMatches;
static int focus=0,editing=0,regionFirst=0,opened=0;
static float zoom=1,cx=.5f,cy=.5f,dragX,dragY;
static std::string lastMenu,query,status;
static std::vector<Hit> hits;
static std::vector<int> matches;

static std::string messageDraft,pendingMessage;
static void resetLoungeView();
static Profile saved,draft;
static STAvatarImage source;
static qhandle_t cropShader;
static std::string get(const char *name){char value[1024];trap->Cvar_VariableStringBuffer(name,value,sizeof(value));return value;}
static void slotsOpen(bool saving);static void slotPaint();static bool slotAction(int);static bool slotKey(int,qboolean);
static void setup(){
    trap->Cvar_Create("st_profileTagline","",CVAR_ARCHIVE);
    for(int k=0;k<STP_COUNT;k++){
        int initial=stPlateSettings[k].initial;
        if(k==STP_MODE && !get("st_playerNameplates").empty() && !trap->Cvar_VariableValue("st_playerNameplates"))
            initial=trap->Cvar_VariableValue("st_playerAimCards")?2:0;
        trap->Cvar_Create(stPlateSettings[k].key,va("%d",initial),CVAR_ARCHIVE);
    }
    trap->Cvar_Create("st_identitySaved","",CVAR_ARCHIVE);
    trap->Cvar_Create("st_identityPicture","",CVAR_ARCHIVE);
    trap->Cvar_Create("st_identityThumbnail","",CVAR_ARCHIVE);
    trap->Cvar_Create("st_identityShared","0",CVAR_ARCHIVE);
    trap->Cvar_Create("stpc","",CVAR_ARCHIVE|CVAR_USERINFO);
    trap->Cvar_Create("stpa","",CVAR_ARCHIVE|CVAR_USERINFO);
    trap->Cvar_Create("st_playerNameplates","1",CVAR_ARCHIVE);
    trap->Cvar_Create("st_playerAimCards","1",CVAR_ARCHIVE);
}
static void readProfile(){
    setup();saved=Profile();saved.card.rgb=ST_CARD_GOLD;saved.tagline=get("st_profileTagline");STCardRead(get("st_identitySaved").c_str(),&saved.card);
    saved.name=get("name");saved.card.left=trap->Cvar_VariableValue("saberHand")==1;
    saved.portrait=get("st_identityPicture");saved.face=get("st_identityThumbnail");
    saved.share=trap->Cvar_VariableValue("st_identityShared")!=0;draft=saved;
}
// Pages with a higher number lie further to the right.
static int depth(Page p){return p==Identity?1:p==Details?2:p==Community||p==Lounge?1:p==About?2:p==Credits?3:4;}
static void change(Page p){
    if(p!=page && (p==Lounge||p==Community||page==Lounge||page==Community))
        trap->Cvar_Set("ui_stLoungeOpen",p==Lounge||p==Community?"1":"0");
    if(page==Crop&&p!=Crop){source=STAvatarImage();cropShader=0;}
    if((page==Lounge||page==Community)&&p!=Lounge&&p!=Community){resetLoungeView();STLoungeClearGIF();if(auto a=STCommunityAdapter())a->open(false);}
    if(p!=Closed&&page!=Closed&&p!=page)refresh::turn(depth(p)>depth(page)?1.f:-1.f);
    sliding=-1;page=p;editing=0;drag=false;focus=0;hits.clear();opened=uiInfo.uiDC.realTime;status.clear();
}
static void enterProfile(){readProfile();profileOwner=true;change(Identity);}
static bool script(const char *name){
    if(Q_stricmp(name,"stCommunity"))return false;
    profileOwner=false;change(Community);return true;
}
static void frame(){
    const menuDef_t *m=Menu_GetFocused();std::string name=m&&m->window.name?m->window.name:"";
    if(!(trap->Key_GetCatcher()&KEYCATCH_UI)||name.empty()){change(Closed);lastMenu.clear();gallery=false;return;}
    bool isProfile=!Q_stricmp(name.c_str(),"playerMenu")||!Q_stricmp(name.c_str(),"ingame_player");
    bool wasProfile=!Q_stricmp(lastMenu.c_str(),"playerMenu")||!Q_stricmp(lastMenu.c_str(),"ingame_player");
    if(name!=lastMenu){
        bool root=SMUI_IsRoot(Menu_GetFocused())||!Q_stricmp(name.c_str(),"ingame")||!Q_stricmp(name.c_str(),"ingameMainMenu");
        if(isProfile&&!gallery&&!ST_ClassicLayout()&&(!RUI_Connected()||!lastMenu.empty()))enterProfile();
        else if(gallery&&wasProfile&&root&&!ST_ClassicLayout()){
            gallery=false; enterProfile();profileOwner=false;
        }else if(page!=Closed)change(Closed);
        if(root&&!wasProfile)gallery=false;
        lastMenu=name;
    }
}
static bool over(float x,float y,float w,float h){
    return uiInfo.uiDC.cursorx>=x&&uiInfo.uiDC.cursorx<x+w&&uiInfo.uiDC.cursory>=y&&uiInfo.uiDC.cursory<y+h;
}
static void label(float x,float y,float w,float h,const char *s,const float *c=smWhite,float scale=.71f,int align=ITEM_ALIGN_LEFT){
    RUI_ButtonLabel(x,y,w,h,scale,s,c,align,2);
}
enum ModernAction { LeftHand=700, RightHand };
static float cropMid=234, cropTop=94;
static int lit=0;
static bool hit(int id,float x,float y,float w,float h){hits.push_back({id,x,y,w,h});const bool on=keyboard?focus==id:over(x,y,w,h);if(on)lit=id;return on;}
static void modernButton(int id,float x,float y,float w,float h,const char *s,bool selected);
static void input(int id,float x,float y,float w,const char *title,const std::string &value,const char *empty,float h);
static void communityRail(const char *title);
static bool modernPaint();
static void button(int id,float x,float y,float w,float h,const char *s,bool selected=false,const char *kind="button"){
    if(!themeClassic){modernButton(id,x,y,w,h,s,selected);return;}
    bool lit=hit(id,x,y,w,h);RUI_Control(x,y,w,h,kind,selected,lit);
    RUI_ButtonLabel(x,y,w,h,.73f,s,selected?smGold:lit?smCyan:smWhite);
}
static void line(float x,float y,float w){UI_FillRect(x,y,w,.7f,rule);}
static void icon(const char *name,float x,float y,float h,const float *c=smWhite){
    if(name&&*name) SMUI_Icon(va("gfx/st_identity/%s.tga",name),x,y,h,c);
}
static void flag(int index,float x,float y,float h){
    if(index<0)return;
    float w=h*(56.f/42.f)*uiInfo.uiDC.yscale/uiInfo.uiDC.xscale;
    float sx=float((index%16)*64+4),sy=float((index/16)*64+11);
    trap->R_SetColor(NULL);
    trap->R_DrawStretchPic(x,y,w,h,sx/1024,sy/1024,(sx+56)/1024,(sy+42)/1024,trap->R_RegisterShaderNoMip("gfx/st_identity/flags"));
}
static void field(int id,float x,float y,float w,const char *title,const std::string &value){
    if(!themeClassic){input(id,x,y+3,w,title,value,"Optional",30);return;}
    label(x,y,w,20,title,muted,.61f);
    bool lit=hit(id,x,y+21,w,30);RUI_Control(x,y+21,w,30,"field",editing==id,lit);
    std::string text=value;if(editing==id&&((uiInfo.uiDC.realTime/500)&1)==0)text+="|";
    label(x+8,y+21,w-16,30,text.empty()?"Optional":text.c_str(),text.empty()?muted:smWhite);
}
static bool validPortrait(const std::string &name){
    const std::string prefix="profiles/st_identity/avatar_";
    return name.size()==prefix.size()+16+4 && name.compare(0,prefix.size(),prefix)==0 &&
           name.find_first_not_of("0123456789abcdef",prefix.size())==prefix.size()+16 && name.substr(name.size()-4)==".tga";
}
// Prefer the locally cached portrait, then the compact image saved with the card.
static qhandle_t portraitImage(const std::string &path){
    return validPortrait(path)?STPlateArt(path.c_str()):0;
}
static void picture(const std::string &path,float x,float y,float w,float h,const std::string &face={}){
    float a=uiInfo.uiDC.yscale/uiInfo.uiDC.xscale,side=std::min(h,w/a);
    qhandle_t texture=portraitImage(path);unsigned char rgb[768];
    const unsigned char *thumbnail=!texture&&STFaceDecode(face.c_str(),rgb)?rgb:NULL;
    STPlateAvatar(texture,thumbnail,x+(w-side*a)/2,y+(h-side)/2,side*a,side,1,NULL);
}
static void rail(const char *title){
    if(!themeClassic){communityRail(title);return;}
    label(21,31,129,26,"SABER TRIALS",smWhite,.86f);
    label(21,57,130,16,"MOTU INTERACTIVE",muted,.52f);
    label(164,26,362,43,title,smWhite,1.3f);
    line(18,83,604);
    bool identity=page==Identity||page==Details;
    if(identity){
        button(OpenIdentity,20,103,125,34,"Identity",page==Identity);
        button(OpenDetails,20,146,125,34,"Player card",page==Details);
        button(Appearance,20,189,125,34,"Appearance");
    }else{
        button(OpenLounge,20,103,125,34,"Player lounge",page==Lounge);
        button(OpenAbout,20,146,125,34,"About",page==About);
        button(OpenCredits,20,189,125,34,"Credits",page==Credits);
        button(Site,20,232,125,34,"GitHub");
    }
    button(Back,20,387,125,32,"Back");
}
#include "ui_profile_design.inc"
static void filter(){
    matches.clear();std::string term=query;
    for(char &c:term)if(c>='A'&&c<='Z')c+=32;
    for(int i=0;i<(int)(sizeof(stRegions)/sizeof(*stRegions));++i){
        std::string name=std::string(stRegions[i].code)+" "+stRegions[i].name;
        for(char &c:name)if(c>='A'&&c<='Z')c+=32;
        if(name.find(term)!=std::string::npos)matches.push_back(i);
    }
    std::sort(matches.begin(),matches.end(),[](int a,int b){return Q_stricmp(stRegions[a].name,stRegions[b].name)<0;});
    regionFirst=0;
}
static void regions(){
    profileTitle("Country / Region");ST_ProfileStagePanel(459,74,167,316);
    instrument("gfx/st_profile/panel",18,73,432,318);
    field(Search,32,83,273,"Find by name or country code",query);button(NoRegion,319,105,116,29,"No flag");
    for(int i=0;i<7&&regionFirst+i<(int)matches.size();i++){
        int id=matches[regionFirst+i];float y=147+i*30;bool lit=hit(RegionStart+i,32,y,402,27);
        if(lit||!strcmp(stRegions[id].code,draft.card.region))UI_FillRect(32,y,402,27,rule);
        flag(id,41,y+5,17);label(73,y,348,27,stRegions[id].name,smWhite,.72f);
    }
    if(matches.empty())label(32,163,403,24,"No matching regions.",muted);
    button(Back,18,403,95,30,"Back");
    if(regionFirst)button(Prev,119,403,95,30,"Previous");
    if(regionFirst+7<(int)matches.size())button(Next,221,403,95,30,"Next");
}
static unsigned textureExtent(unsigned size){
    unsigned extent=1;while(extent<size)extent*=2;return extent;
}
static void cropBounds(float& x,float& y,float& w,float& h){
    float side=std::min(source.width,source.height)/zoom;
    w=side/source.width;h=side/source.height;
    cx=std::max(w*.5f,std::min(1.f-w*.5f,cx));cy=std::max(h*.5f,std::min(1.f-h*.5f,cy));
    x=cx-w*.5f;y=cy-h*.5f;
}
static void crop(){
    float ratio=uiInfo.uiDC.yscale/uiInfo.uiDC.xscale,h=242,w=h*ratio,x=234-w*.5f,y=94;
    if(drag){
        float a,b,c,d;cropBounds(a,b,c,d);cx-=(uiInfo.uiDC.cursorx-dragX)*c/w;cy-=(uiInfo.uiDC.cursory-dragY)*d/h;
        dragX=uiInfo.uiDC.cursorx;dragY=uiInfo.uiDC.cursory;
    }
    float u,v,uw,vh;cropBounds(u,v,uw,vh);
    profileTitle("Crop Avatar");ST_ProfileStagePanel(459,74,167,316);
    instrument("gfx/st_profile/panel",18,73,432,318);
    float dx=x,dy=y,dw=w,dh=h;trap->R_SetColor(NULL);
    float su=(float)source.width/textureExtent(source.width),sv=(float)source.height/textureExtent(source.height);
    STPlateCircle(cropShader,dx,dy,dw,dh,u*su,v*sv,uw*su,vh*sv,smWhite);
    SMUI_Image("gfx/st_profile/avatar_ring",dx,dy,dw,dh);
    label(30,340,408,22,"Drag to frame your image. Scroll to zoom.",muted,.65f,ITEM_ALIGN_CENTER);
    slider(CropZoom,42,359,250,"Zoom",(int)(zoom*100),100,600,"%");button(Center,314,358,104,27,"Center");
    button(CancelCrop,18,405,115,28,"Cancel");button(UseCrop,486,402,133,28,"Use this crop",true);
}
#include "ui_lounge_feed.inc"
#include "ui_lounge_tools.inc"
static void community(){
    rail(page==About?"About Saber Trials":page==Credits?"Credits":"Player lounge");
    if(page==About){
        label(165,112,442,25,"From cyberzomb",smGold,.84f);
        const char *lines[]={"I made Saber Trials because I want more people to experience","what makes Jedi Academy special. If this is your first duel, I hope",
            "you find people here who make you want to play another. If you","are coming back after years away, I hope you find something new",
            "in a game you already love.","","The Jedi Knight community has kept this game alive. Saber Trials",
            "is my way of giving something back.","","This is the first mod from MOTU Interactive, with more mods","and original games to come."};
        for(int i=0;i<11;i++)label(165,151+i*17,442,17,lines[i],smWhite,.65f);
    }else if(page==Credits){
        label(165,111,438,25,"MOTU Interactive",smGold,.86f);
        const char *lines[]={"Saber Trials was created by cyberzomb.","Jedi Academy was developed by Raven Software.",
            "Built on the work of OpenJK and the Jedi Knight modding community.","Sun JK and DevoJK inspired the Vulkan lighting work.",
            "Country flags by Panayiotis Lipiridis and the flag-icons contributors.",
            "Noto Emoji artwork by Google and the Noto Emoji contributors."};
        for(int i=0;i<int(ARRAY_LEN(lines));i++)label(165,155+i*30,442,24,lines[i],smWhite,.69f);
        button(Site,166,355,181,32,"GitHub");
    }else{
        loungeOptions();
        auto a=STCommunityAdapter();bool online=a&&a->identity();
        if(a)a->open(true);
        int delivered=online?a->takeDelivery():0;
        if(delivered){
            if(delivered>0&&pendingMessage==messageDraft){messageDraft.clear();stickToBottom=true;}
            pendingMessage.clear();
        }
        std::string service=get("ui_stLoungeStatus");
        const char *heading=!online?"Player lounge":(!a->linked()&&!service.empty()?service.c_str():a->status());
        label(164,103,tool==LoungeTool::None?432:353,26,heading,smCyan,.73f);
        if(!online){
            label(164,154,441,24,"Find a sparring partner or arrange a match.",smWhite,.78f);
            label(164,190,441,21,"Connect Discord to join the in-game conversation.",muted,.66f);
            button(Connect,165,242,192,33,"Connect Discord",true);
            button(Discord,368,242,214,33,"Open Discord channel");
            label(165,292,440,23,"The Discord channel also has an emoji and GIF picker.",muted,.63f);
            return;
        }
        collectLounge(a);
        if(tool==LoungeTool::None)drawFeed();
        else{
            if(tool==LoungeTool::GIFs){
                drawPicker();
                button(BrowseGiphy,20,275,125,32,"GIPHY website");
            }else if(tool==LoungeTool::Emoji)drawEmojis();
            else drawLanguages();
            button(CloseTools,526,103,80,23,langMenu?"Back":"Done");
        }
        field(Compose,165,326,337,"Message",messageDraft);if(a->linked())button(Send,509,347,99,30,"Send");
        button(Giphy,165,390,87,28,"GIFs",tool==LoungeTool::GIFs);
        button(PickEmoji,259,390,89,28,"Emoji",tool==LoungeTool::Emoji);
        button(Languages,355,390,133,28,"Languages",tool==LoungeTool::Language);
        button(Discord,495,390,113,28,"Discord");
        if(a->canLinkChannel())button(LinkChannel,20,320,125,30,"Link channel");
    }
}
static void paint(){
    if(page==Closed)return;
    hits.clear();rails.clear();
    if(page==LivePlate){button(Back,210,432,220,28,"Return to nameplates");return;}
    if(modernPaint())return;
    if(!RUI_Connected())SMUI_Image("ui/assets/sabertrials/arena.tga",0,0,640,480);
    const vec4_t veil={.004f,.015f,.026f,.52f},glass={.014f,.043f,.056f,.73f};
    UI_FillRect(0,0,640,480,veil);UI_FillRect(13,19,614,410,glass);
    SMUI_Image(ST_BRAND_FRAME,0,0,640,480);
    if(RUI_Motion())SMUI_Beam(smOuter,stmain::phase(uiInfo.uiDC.realTime,true,9000),23,7,smCyan);
    if(page==Identity)identity();else if(page==Details)details();else if(page==Regions)regions();else if(page==Crop)crop();
    else if(page==Emblems)emblems();else if(page==Plates)plates();else if(page==Slots){slotPaint();ST_ProfileStagePanel(459,74,167,316);}
    else if(page==Confirm){
        ST_ProfileStagePanel(459,74,167,316);instrument("gfx/st_profile/panel",18,73,432,318);
        label(30,153,406,45,"Save profile changes?",smWhite,1.05f,ITEM_ALIGN_CENTER);
        button(Keep,27,240,135,32,"Keep editing");button(Discard,168,240,107,32,"Discard");button(Save,283,240,151,32,"Save and leave",true);
    }else community();
    if(!status.empty())label(160,435,453,23,status.c_str(),smGold,.62f);
    else if(page!=Crop)label(20,435,507,23,"Tab   Browse       Enter   Select       Esc   Back",muted,.57f);
    if(RUI_Motion()){
        float t=1.f-Com_Clamp(0.f,1.f,(uiInfo.uiDC.realTime-opened)/150.f);
        if(t>0){vec4_t fade={.012f,.035f,.047f,.46f*t*t};UI_FillRect(13,20,614,409,fade);}
    }
}
#include "ui_identity_input.inc"
#include "ui_profile_slots.inc"
#include "ui_profile_modern.inc"
}
