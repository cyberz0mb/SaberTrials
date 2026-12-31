/* Offers a new release in the main menu, downloads it and restarts the game. */
#include "st_update_core.h"
#include "update_link.h"
namespace updateMenu {
using stupdate::Page;

// Shared with the refreshed menus. Cyan marks structure and focus. Gold is only for the main action.
static const vec4_t modernInk={.008f,.026f,.044f,1}, modernPanel={.032f,.082f,.104f,1}, modernCyan={.03f,.80f,1,1},
    modernGold={1,.75f,.22f,1}, modernText={.89f,.96f,1,1}, modernMuted={.65f,.78f,.81f,1};
static const int openTime=220, closeTime=140, hoverTime=120;
static const struct {const char *name,*fallback;} sounds[]={
    {"sound/st_ui/focus.wav","sound/interface/menuroam.wav"},{"sound/st_ui/confirm.wav","sound/interface/button1.wav"},
    {"sound/st_ui/back.wav","sound/interface/button1.wav"},{"sound/st_ui/open.wav","sound/interface/button1.wav"},
    {"sound/st_ui/complete.wav","sound/interface/button1.wav"}};
enum Sound {Focus,Confirm,Back,Open,Complete};

static const float px=124, py=84, pw=392, ph=312, margin=22;
static stupdate::State state;
static bool begun,shown,closing;
static int seenAt,changedAt,quitAt,focus;
static float hover[2],scroll,barShown;
static Page painted=Page::None;
static std::vector<std::string> lines;
static std::string linesKey;
static float alpha=1;

static const float* tone(const vec4_t modern,const vec4_t classic){return themeClassic?classic:modern;}
#define UP_INK tone(modernInk,classicInk)
#define UP_PANEL tone(modernPanel,classicPanel)
#define UP_CYAN tone(modernCyan,classicTitle)
#define UP_GOLD tone(modernGold,classicGold)
#define UP_TEXT tone(modernText,colorWhite)
#define UP_MUTED tone(modernMuted,classicMuted)

static int now(){return uiInfo.uiDC.realTime;}
static float narrow(){return uiInfo.uiDC.yscale/uiInfo.uiDC.xscale;}
static void play(Sound s){
    fileHandle_t file=0;
    trap->FS_Open(sounds[s].name,&file,FS_READ);
    if(file)trap->FS_Close(file);
    trap->S_StartLocalSound(trap->S_RegisterSound(file?sounds[s].name:sounds[s].fallback),CHAN_LOCAL_SOUND);
}
static void fill(float x,float y,float w,float h,const float* c,float a=1){
    vec4_t color={c[0],c[1],c[2],a*alpha};if(w>0&&h>0&&color[3]>0)UI_FillRect(x,y,w,h,color);
}
static void outline(float x,float y,float w,float h,float a){
    const float side=narrow();
    fill(x,y,w,1,UP_CYAN,a);fill(x,y+h-1,w,1,UP_CYAN,a);
    fill(x,y+1,side,h-2,UP_CYAN,a);fill(x+w-side,y+1,side,h-2,UP_CYAN,a);
}
// A strip that fades out towards its right end.
static void fadeRight(float x,float y,float w,float h,const float* c,float a){
    for(int i=0;i<24;++i)fill(x+w*i/24,y,w/24,h,c,a*(1-i/24.f)*(1-i/24.f));
}
static void text(float x,float y,float size,const std::string& s,const float* c,float a=1){
    vec4_t color={c[0],c[1],c[2],a*alpha};RUI_Text(x,y,size,s.c_str(),color);
}
static void textRight(float x,float y,float size,const std::string& s,const float* c,float a=1){text(x-RUI_Width(s.c_str(),size),y,size,s,c,a);}
static void glow(float cx,float cy,float w,float h,const float* c,float a){
    vec4_t color={c[0],c[1],c[2],a*alpha};RUI_Image("glow",cx-w/2,cy-h/2,w,h,color);
}
static bool inside(float x,float y,float w,float h){
    return uiInfo.uiDC.cursorx>=x&&uiInfo.uiDC.cursorx<x+w&&uiInfo.uiDC.cursory>=y&&uiInfo.uiDC.cursory<y+h;
}

struct Button {float x,y,w,h;const char* label;bool main;};
static int buttons(Button* b){
    const float y=py+ph-52,h=33;
    const Button second={px+margin+204,y,122,h,"Later",false};
    b[0]={px+margin,y,192,h,"Update now",true};b[1]=second;
    switch(state.page){
    case Page::Available: return 2;
    case Page::Error: b[0].label="Try again";b[1].label="Close";if(state.offered)return 2;b[0].label="Close";return 1;
    case Page::Failed: b[0].label="Try again";if(state.offered)return 2;b[0].label="Close";return 1;
    case Page::Installed: b[0].label="Continue";return 1;
    case Page::Downloading: case Page::Permission: b[0]={px+margin,y,122,h,"Cancel",false};return 1;
    default: return 0;
    }
}
static bool allowed(){
    if(dlcMenu::open||identityMenu::page!=identityMenu::Closed)return false;
    auto* m=Menu_GetFocused();if(!SMUI_IsRoot(m))return false;
    uiClientState_t s={};trap->GetClientState(&s);
    return s.connState==CA_DISCONNECTED&&trap->Cvar_VariableValue("sv_running")==0;
}
static bool visible(){return shown&&!closing;}
static void show(){shown=true;closing=false;changedAt=now();focus=0;scroll=0;hover[0]=hover[1]=0;play(Open);}
static void hide(){closing=true;changedAt=now();}
static void later(){
    // Kept until the game closes, so coming back from a match does not ask again.
    if(state.offered)trap->Cvar_Set("ui_stUpdateLater",state.version.c_str());
    play(Back);hide();
}
static void begin(){play(Confirm);barShown=0;stupdate::begin(state,now());updateLink::send("update");focus=0;}
static void press(int index){
    const Page page=state.page;
    if(page==Page::Downloading||page==Page::Permission){play(Back);updateLink::send("cancel");return;}
    if(index==0&&state.offered&&(page==Page::Available||page==Page::Error||page==Page::Failed)){begin();return;}
    if(page==Page::Installed){play(Confirm);hide();return;}
    later();
}
static void setFocus(int index){if(index!=focus){focus=index;play(Focus);}}

static void wrap(float width,float size){
    const std::string key=state.version+va("/%d/%.3f/%d/%d",(int)state.page,narrow(),themeClassic?1:0,(int)state.notes.size());
    if(key==linesKey)return;
    linesKey=key;lines.clear();
    for(const auto& note:state.notes){
        const bool item=note.compare(0,2,"- ")==0;
        std::string row;bool first=true;
        for(const auto& word:stupdate::split(item?note.substr(2):note,' ')){
            const std::string longer=row.empty()?word:row+" "+word;
            if(!row.empty()&&RUI_Width(longer.c_str(),size)>width-12){lines.push_back((item&&first?"-":" ")+row);first=false;row=word;}
            else row=longer;
        }
        lines.push_back((item&&first?"-":" ")+row);
    }
}
static const float listTop=py+118, rowHeight=16.5f;
static const int rowsShown=8;
static int scrollEnd(){return std::max(0,(int)lines.size()-rowsShown);}
static void drawNotes(){
    const float x=px+margin,w=pw-2*margin,size=.66f;
    wrap(w-10,size);
    scroll=std::max(0.f,std::min((float)scrollEnd(),scroll));
    text(x,listTop-18,.56f,"WHAT'S NEW",UP_CYAN);
    const int first=(int)scroll;
    for(int i=0;i<rowsShown&&first+i<(int)lines.size();++i){
        const auto& row=lines[first+i];const float y=listTop+i*rowHeight;
        if(row[0]=='-')fill(x+1,y+7,4*narrow(),4,UP_CYAN);
        text(x+12,y,size,row.substr(1),UP_TEXT);
    }
    if(scrollEnd()){
        const float h=rowsShown*rowHeight,thumb=std::max(14.f,h*rowsShown/lines.size());
        fill(px+pw-margin,listTop,1.5f,h,UP_CYAN,.16f);
        fill(px+pw-margin,listTop+(h-thumb)*first/scrollEnd(),1.5f,thumb,UP_CYAN,.8f);
    }
}
static void drawProgress(){
    const float x=px+margin,w=pw-2*margin,bar=py+186;
    const bool waiting=state.page==Page::Permission,restarting=state.page==Page::Restarting;
    const float target=restarting?1:stupdate::fraction(state);
    barShown+=(target-barShown)*std::min(1.f,uiInfo.uiDC.frameTime/90.f);
    if(!RUI_Motion()||target-barShown<.0005f)barShown=target;
    if(!waiting){
        const std::string number=std::to_string((int)(barShown*100+.001f));
        text(x,py+112,2.5f,number,UP_TEXT);
        text(x+RUI_Width(number.c_str(),2.5f)+4,py+138,1.1f,"%",UP_CYAN);
    }else text(x,py+128,1.2f,"Waiting for Windows",UP_TEXT);
    if(state.page==Page::Downloading&&!state.checked){
        textRight(x+w,py+136,.70f,stupdate::megabytes(state.received)+" of "+stupdate::megabytes(state.size)+" MB",UP_TEXT);
        std::string detail=state.speed>1024?stupdate::megabytes((long long)state.speed)+" MB/s":"";
        const auto left=stupdate::remaining(state);
        if(!left.empty())detail+="   /   "+left;
        textRight(x+w,py+154,.62f,detail,UP_MUTED);
    }
    fill(x,bar,w,7,UP_CYAN,.13f);
    fill(x,bar,w*barShown,7,UP_CYAN,.95f);
    fill(x,bar,w*barShown,1,modernText,.55f);
    if(RUI_Motion()&&barShown>.01f){
        // A highlight runs along the finished part, and the leading edge glows.
        const float t=(now()%1500)/1500.f,length=54,start=w*barShown*t*1.25f-length;
        for(int i=0;i<48;++i){
            const float a=start+length*i/48,b=a+length/48,from=std::max(0.f,a),to=std::min(w*barShown,b);
            fill(x+from,bar,to-from,7,modernText,.55f*(1-fabsf(i-23.5f)/24.f));
        }
        const float beat=.75f+.25f*sinf(now()/260.f);
        glow(x+w*barShown,bar+3.5f,34*narrow(),34,UP_CYAN,.55f*beat);
    }
    const char* steps[]={"Download","Check","Install","Restart"};
    const int step=restarting?3:waiting?2:state.checked?2:state.received>=state.size&&state.size?1:0;
    for(int i=0;i<4;++i){
        const float cell=w/4,left=x+cell*i,dot=6;
        const bool done=i<step,current=i==step;
        fill(left,py+214,cell-8,1.2f,UP_CYAN,done||current?.8f:.18f);
        if(current&&RUI_Motion())glow(left+dot*narrow()/2,py+228,20*narrow(),20,UP_CYAN,.45f+.25f*sinf(now()/220.f));
        fill(left,py+225,dot*narrow(),dot,done||current?UP_CYAN:UP_MUTED,done||current?1:.4f);
        text(left+dot*narrow()+6,py+219.5f,.62f,steps[i],done||current?UP_TEXT:UP_MUTED,done||current?1:.7f);
    }
}
static void drawButton(const Button& b,int index){
    const bool on=focus==index;
    const float step=uiInfo.uiDC.frameTime/(float)hoverTime;
    float& h=hover[index];
    h=!RUI_Motion()?(on?1.f:0.f):std::max(0.f,std::min(1.f,h+(on?step:-step)));
    const float e=stupdate::ease(h);
    if(b.main){
        if(e>0)glow(b.x+b.w/2,b.y+b.h/2,b.w*1.35f,b.h*2.7f,UP_GOLD,.22f*e);
        fill(b.x,b.y,b.w,b.h,UP_GOLD,.86f+.14f*e);
        fill(b.x,b.y,b.w,1,modernText,.55f);
        fill(b.x,b.y+b.h-2,b.w,2,UP_INK,.22f);
        if(on&&RUI_Motion()){
            // One slow sheen, then a rest.
            const float t=(now()%2600)/900.f;
            if(t<1)for(int i=0;i<40;++i){
                const float a=(b.w+40)*t-40+i,from=std::max(0.f,a),to=std::min(b.w,a+1);
                fill(b.x+from,b.y,to-from,b.h,modernText,.34f*(1-fabsf(i-19.5f)/20.f));
            }
        }
    }else{
        fill(b.x,b.y,b.w,b.h,UP_CYAN,.07f+.13f*e);
        outline(b.x,b.y,b.w,b.h,.34f+.6f*e);
    }
    if(on)fill(b.x-5*narrow(),b.y,2.4f*narrow(),b.h,b.main?UP_GOLD:UP_CYAN,e);
    const float* ink=b.main?modernInk:UP_TEXT;
    // One height for every label, so that the two buttons line up whatever letters they use.
    text(b.x+(b.w-RUI_Width(b.label,.86f))/2,RUI_CaptionY(b.y,b.h,"Later",.86f),.86f,b.label,ink);
}
static void panel(){
    const float t=stupdate::ease((now()-changedAt)/(float)(closing?closeTime:openTime));
    alpha=!RUI_Motion()?(closing?0.f:1.f):closing?1-t:t;
    const vec4_t black={0,0,0,1};
    fill(0,0,640,480,black,.70f);
    for(int i=6;i>0;--i)fill(px-i*2,py-i*2+3,pw+i*4,ph+i*4,black,.07f);
    fill(px,py,pw,ph,UP_INK,.985f);
    for(int i=0;i<30;++i)fill(px,py+i*3,pw,3,UP_PANEL,.95f*(1-i/30.f));   // light falls from the top edge
    // The version sits large and faint behind the heading.
    textRight(px+pw-14,py+2,3.6f,state.version,UP_CYAN,.075f);
    outline(px,py,pw,ph,.22f);
    fadeRight(px,py,pw,2,UP_CYAN,1);
    fill(px,py,2.2f*narrow(),58,UP_CYAN);
    const float arm=13;
    fill(px+pw-arm*narrow(),py+ph-1.6f,arm*narrow(),1.6f,UP_CYAN);fill(px+pw-1.6f*narrow(),py+ph-arm,1.6f*narrow(),arm,UP_CYAN);
    if(RUI_Motion()&&alpha>.99f){
        const std::vector<stmain::Point> edge={{px,py},{px+pw,py},{px+pw,py+ph},{px,py+ph},{px,py}};
        RUI_Light(edge,stmain::phase(now(),true,9000),UP_CYAN,4);
    }

    const float x=px+margin;
    const std::string name="Saber Trials "+state.version;
    std::string tag,title,info;
    switch(state.page){
    case Page::Available: tag="UPDATE AVAILABLE";title=name;info=stupdate::megabytes(state.size)+" MB   /   You have "+state.current+"   /   Restarts by itself";break;
    case Page::Downloading: tag="UPDATING";title=name;info=state.checked?"Preparing to install":"Your settings are kept.";break;
    case Page::Permission: tag="UPDATING";title=name;info="Choose Yes when Windows asks to allow the update.";break;
    case Page::Restarting: tag="READY";title=name;info="Restarting to finish. The game opens again by itself.";break;
    case Page::Installed: tag="UPDATE INSTALLED";title=name;info="You're up to date.";break;
    case Page::Failed: tag="UPDATE NOT FINISHED";title="Still on "+state.current;info="The update to "+state.version+" stopped, so your game was left as it was.";break;
    case Page::Error: tag="UPDATE STOPPED";title="Nothing was changed";info="Your game still works as before.";break;
    default: break;
    }
    text(x,py+15,.60f,tag,UP_CYAN);
    text(x,py+30,1.42f,title,UP_TEXT);
    text(x,py+67,.66f,info,UP_MUTED);
    fadeRight(x,py+89,pw-2*margin,1,UP_CYAN,.45f);
    if(state.page==Page::Available||state.page==Page::Installed)drawNotes();
    else if(state.page==Page::Error)text(x,py+112,.76f,state.message,UP_TEXT);
    else if(state.page==Page::Failed)text(x,py+112,.76f,state.offered?"You can try again now, or keep playing.":"You can keep playing.",UP_TEXT);
    else drawProgress();
    Button b[2];const int count=buttons(b);
    for(int i=0;i<count;++i)drawButton(b[i],i);
    if(count&&(state.page==Page::Available||state.page==Page::Installed)&&scrollEnd())
        textRight(px+pw-margin,py+ph-41,.54f,"Scroll for more",UP_MUTED);
    alpha=1;
}
// A reminder on the main menu after choosing Later.
static const float bx=23,by=94,bw=153,bh=26;
static void badge(){
    const bool on=inside(bx,by,bw,bh);
    fill(bx,by,bw,bh,UP_INK,.88f);
    fill(bx,by,bw,bh,UP_CYAN,on?.20f:.08f);
    outline(bx,by,bw,bh,on?.95f:.40f);
    const float beat=RUI_Motion()?.7f+.3f*sinf(now()/420.f):1;
    if(!themeClassic)glow(bx+14,by+bh/2,20*narrow(),20,UP_GOLD,.6f*beat);
    fill(bx+14-2.5f*narrow(),by+bh/2-2.5f,5*narrow(),5,UP_GOLD);
    text(bx+bw-15,by+7,.60f,"U",UP_MUTED);
    RUI_ButtonLabel(bx+24,by,bw-44,bh,.72f,("Update "+state.version+" ready").c_str(),UP_TEXT,ITEM_ALIGN_LEFT,1);
}
static void receive(){
    std::string line;
    while(updateLink::read(line)){
        const Page before=state.page;
        stupdate::message(state,line,now());
        if(state.page==before)continue;
        if(state.page==Page::Restarting){quitAt=now()+1100;play(Complete);}
        focus=0;linesKey.clear();
        if(before==Page::None||!shown){
            char skipped[64];trap->Cvar_VariableStringBuffer("ui_stUpdateLater",skipped,sizeof(skipped));
            if(state.page!=Page::Available||state.version!=skipped)show();
        }
    }
    if(updateLink::ended())stupdate::lost(state);
}
static void paint(){
    const bool ready=allowed();
    if(!begun){
        if(!ready){seenAt=0;return;}
        // Let the main menu arrive first.
        if(!seenAt)seenAt=now();
        if(now()-seenAt<700)return;
        begun=true;updateLink::start();
    }
    receive();
    if(quitAt&&now()>=quitAt){quitAt=0;trap->Cmd_ExecuteText(EXEC_APPEND,"quit\n");}
    if(!ready)return;
    if(closing&&(now()-changedAt>=closeTime||!RUI_Motion())){
        shown=closing=false;
        if(state.page!=Page::None)state.page=state.offered?Page::Available:Page::None;
    }
    if(shown)panel();
    else if(state.offered)badge();
}
static void mouse(){
    Button b[2];const int count=buttons(b);
    for(int i=0;i<count;++i)if(inside(b[i].x,b[i].y,b[i].w,b[i].h))setFocus(i);
}
static bool open(){return visible()&&allowed();}
static bool keyEvent(int key,qboolean down){
    if(!allowed())return false;
    if(!visible()){
        if(!shown&&state.offered&&down&&(key=='u'||key=='U'||(key==A_MOUSE1&&inside(bx,by,bw,bh)))){state.page=Page::Available;show();return true;}
        return false;
    }
    if(!down)return true;
    if(key==A_JOY0||key==A_KP_ENTER)key=A_ENTER;
    if(key==A_JOY1)key=A_ESCAPE;
    if(key==A_JOY11)key=A_CURSOR_UP;
    if(key==A_JOY12)key=A_CURSOR_DOWN;
    if(key==A_JOY13)key=A_CURSOR_LEFT;
    if(key==A_JOY14)key=A_CURSOR_RIGHT;
    Button b[2];const int count=buttons(b);
    if(key==A_CURSOR_UP||key==A_MWHEELUP||key==A_JOY9)scroll-=1;
    else if(key==A_CURSOR_DOWN||key==A_MWHEELDOWN||key==A_JOY10)scroll+=1;
    else if(!count)return true;
    else if(key==A_CURSOR_LEFT||key==A_CURSOR_RIGHT||key==A_TAB)setFocus((focus+1)%count);
    else if(key==A_ENTER)press(focus);
    else if(key==A_ESCAPE)press(count-1);
    else if(key==A_MOUSE1)for(int i=0;i<count;++i)if(inside(b[i].x,b[i].y,b[i].w,b[i].h)){press(i);break;}
    return true;
}
#undef UP_INK
#undef UP_PANEL
#undef UP_CYAN
#undef UP_GOLD
#undef UP_TEXT
#undef UP_MUTED
}
