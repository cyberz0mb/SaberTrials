// Character select, cosmetics and emotes in the refreshed look: a quiet panel
// of choices on the left and the fighter filling the rest of the screen.
namespace wardrobe {
static const float left=24, wide=286, stageX=306, stageW=236, infoX=506, infoR=616;
static int lastId;

static bool target(float x,float y,float w,float h,int id,int arg=0) {
    SPUI_Hit(x,y,w,h,id,arg);
    const bool on=spui.mouse?SPUI_Over(x,y,w,h):spui.focus==id;
    if (on) lastId=id;
    return on;
}
static void button(float x,float y,float w,float h,const char *text,int id,bool selected=false,bool enabled=true,bool primary=false,int arg=0) {
    const bool on=enabled && target(x,y,w,h,id,arg);
    shell::button({x,y,w,h},text,on,primary,selected,enabled,std::min(.70f,h/36));
}
static float foot(float x,const char *text,int id,bool fromRight=false,bool primary=false,bool enabled=true,float extra=34) {
    const float w=std::max(62.f,RUI_Width(text,.70f)+extra);
    button(fromRight?x-w:x,446,w,25,text,id,false,enabled,primary);
    return w;
}
static float tab(float x,float y,const char *text,int id,bool on,float scale=.78f,float extra=20) {
    const float w=RUI_Width(text,scale)+extra;
    shell::link(x,y,w,25,text,on,target(x,y,w,25,id),scale);
    return w;
}
// Small choices that can be on together, such as the categories.
static void chip(float x,float y,float w,float h,const char *text,int id,bool on) {
    const bool lit=target(x,y,w,h,id);
    const float set=refresh::ease(refresh::key(x,y,40),on,160), in=refresh::ease(refresh::key(x,y,41),lit);
    refresh::fill(x,y,w,h,refresh::ink,.60f);
    refresh::fill(x,y,w,h,refresh::cyan,.05f+.20f*set+.10f*in);
    refresh::blade(x+2,y+h-.4f,w-4,refresh::cyan,set,1,1.1f);
    vec4_t color; shell::mix(refresh::muted,refresh::text,std::max(set,in),color);
    RUI_ButtonLabel(x,y,w,h,.56f,text,color,ITEM_ALIGN_CENTER,2);
}
static void stage(const char *model,float x=stageX,float w=stageW) {
    refresh::image("hologram",x-10,40,w+20,400,refresh::cyan,.20f);
    ST_ProfileStageOpen(x,34,w,404,model);
}
static void right(float y,float scale,const std::string &text,const float *color,bool plain=true) {
    const char *shown=plain?text.c_str():STML_Translate(text.c_str());
    STML_Raw raw;
    const float w=RUI_Width(shown,scale), room=infoR-430.f;
    SCUI_Label(infoR-std::min(w,room),y,room,scale,shown,color);
}
static void search() {
    const float x=left, y=112, w=wide-62, h=25;
    const bool on=spui.field==100, lit=target(x,y,w,h,100);
    refresh::field(x,y,w,h,refresh::ease(refresh::key(x,y,42),lit||on));
    const std::string &value=on?spui.edit:spui.filter.search;
    if (value.empty() && !on) RUI_Text(x+9,y+5.5f,.66f,"Search characters or outfits",refresh::muted);
    else { STML_Raw raw; SCUI_Label(x+9,y+5.5f,w-18,.66f,value.c_str(),refresh::text); }
    if (on && ((uiInfo.uiDC.realTime/400)&1)) {
        const float caret=x+9+RUI_Width(spui.edit.substr(0,spui.caret).c_str(),.66f);
        if (caret<x+w-6) refresh::fill(caret,y+6,1,13,refresh::cyan);
    }
    // Favorites and order sit beside the search as two small switches.
    const float a=refresh::aspect();
    bool hot=target(x+w+6,y,26,h,137);
    refresh::fill(x+w+6,y,26,h,refresh::ink,.60f); refresh::fill(x+w+6,y,26,h,refresh::cyan,(spui.filter.favorites?.24f:.05f)+(hot?.10f:0));
    MSUI_Heart(x+w+19-6*a,y+6.5f,12*a,spui.filter.favorites,hot);
    hot=target(x+w+36,y,26,h,120);
    refresh::fill(x+w+36,y,26,h,refresh::ink,.60f); refresh::fill(x+w+36,y,26,h,refresh::cyan,.05f+(hot?.10f:0));
    RUI_ButtonLabel(x+w+36,y,26,h,.58f,spui.filter.reverse?"Z-A":"A-Z",hot?refresh::text:refresh::muted,ITEM_ALIGN_CENTER,1);
}
static void categories() {
    float width[6], total=0;
    for (int i=0;i<6;++i) { width[i]=RUI_Width(spThemeNames[i],.56f)+9; total+=width[i]; }
    const float spare=(wide-5*4-total)/6;
    float x=left;
    for (int i=0;i<6;++i) {
        const float w=width[i]+std::max(0.f,spare);
        chip(x,144,w,20,spThemeNames[i],130+i,(spui.filter.themes&spThemeBits[i])!=0);
        x+=w+4;
    }
}
static const std::string &portrait(const sp::Model &model,int variant) {
    const auto &first=model.skins[variant];
    if (!first.icon.empty()) return first.icon;
    // Many outfits come without a picture. Another outfit still shows who it is.
    for (const auto &skin:model.skins) if (!skin.icon.empty()) return skin.icon;
    return first.icon;
}
static void tile(int row,float x,float y,float w,float h,float in) {
    const auto &model=spui.catalog.models[row];
    const bool chosen=row==spui.selected, lit=target(x,y,w,h,2000+row,row);
    const float set=refresh::ease(refresh::key(x,y,43),chosen,180), hot=refresh::ease(refresh::key(x,y,44),lit);
    refresh::fill(x,y,w,h,refresh::panel,.55f*in);
    const std::string &icon=portrait(model,chosen&&spui.variant>=0?spui.variant:0);
    const qhandle_t shader=icon.empty()?0:trap->R_RegisterShaderNoMip(icon.c_str());
    if (shader) {
        // The picture comes a little closer under the pointer.
        const float source=SPUI_IconAspect(icon), shape=w*uiInfo.uiDC.xscale/(h*uiInfo.uiDC.yscale), close=1-.07f*hot;
        float s=close,t=close;
        if (shape>source) t*=source/shape; else s*=shape/source;
        const float bright=.74f+.26f*std::max(set,hot);
        const vec4_t c={bright,bright,bright,in};
        trap->R_SetColor(c);
        trap->R_DrawStretchPic(x,y,w,h,(1-s)/2,(1-t)/2,(1+s)/2,(1+t)/2,shader);
        trap->R_SetColor(NULL);
    } else {
        const char initial[2]={model.name.empty()?'?':model.name[0],0};
        refresh::image("mote",x+w/2-26,y+h/2-34,52,52,refresh::cyan,.20f*in);
        RUI_ButtonLabel(x,y-7,w,h,1.7f,initial,lit||chosen?refresh::text:refresh::muted,ITEM_ALIGN_CENTER,1);
    }
    refresh::image("shade_bottom",x,y+h-30,w,30,refresh::ink,1.f*in);
    refresh::fill(x,y+h-14,w,14,refresh::ink,.55f*in);
    {
        STML_Raw raw;
        const float full=RUI_Width(model.name.c_str(),.52f), room=w-8, scale=full>room?std::max(.42f,.52f*room/full):.52f;
        SCUI_Fit(x+4,y+h-14.5f,room,scale,model.name.c_str(),chosen||lit?refresh::text:refresh::muted);
    }
    refresh::fill(x,y,w,.7f,refresh::cyan,.65f*hot);
    refresh::blade(x+1,y+h,w-2,refresh::cyan,std::max(set,hot),.55f+.45f*set,1.5f);
    const float a=refresh::aspect(), side=10*a;
    const bool heart=target(x+w-side-7,y,side+7,17,40000+row,row);
    if (model.favorite || lit || heart) MSUI_Heart(x+w-side-4,y+4,side,model.favorite,heart);
}
static void grid() {
    const float gap=5;
    spui.columns=4; spui.visibleRows=3; spui.gridX=left; spui.gridW=wide; spui.gridY=190; spui.rowH=80; spui.gridH=240;
    const int count=int(spui.rows.size()), total=(count+spui.columns-1)/spui.columns, over=std::max(0,total-spui.visibleRows);
    spui.scroll=std::max(0,std::min(over,spui.scroll));
    static std::vector<int> shown; static int changed=-1000, seen=-1000;
    const int time=uiInfo.uiDC.realTime;
    if (shown!=spui.rows || time-seen>400 || time<seen) { shown=spui.rows; changed=time; }
    seen=time;
    const std::string text=STML_FormatNumbers(count==1?"%d character":"%d characters",{count});
    RUI_Text(left+1,170,.58f,text.c_str(),refresh::muted);
    const bool filtered=!spui.filter.search.empty() || spui.filter.themes || spui.filter.favorites;
    if (filtered) {
        const float w=RUI_Width("Clear filters",.58f)+8;
        const bool lit=target(left+wide-10-w,167,w,18,121);
        RUI_Text(left+wide-6-w,170,.58f,"Clear filters",lit?refresh::text:refresh::cyan);
    }
    if (!count) {
        RUI_Text(left+1,204,.74f,"Nothing matches here.",refresh::text);
        // The search may well be right and only the shelf wrong.
        sp::Filter other=spui.filter; other.collection=3-other.collection;
        const int there=int(spui.catalog.rows(other).size());
        if (there) {
            const std::string more=STML_FormatNumbers(other.collection==1?"%d found in Base":"%d found in DLC",{there});
            button(left,226,RUI_Width(more.c_str(),.66f)+30,24,more.c_str(),110+other.collection);
        }
    }
    const float cell=(wide-10-gap*(spui.columns-1))/spui.columns, high=spui.rowH-gap;
    for (int slot=0;slot<spui.columns*spui.visibleRows;++slot) {
        const int index=spui.scroll*spui.columns+slot;
        if (index>=count) break;
        const float in=refresh::arrive(changed,slot,240,16);
        if (in<=0) { SPUI_Hit(left,spui.gridY,0,0,2000+spui.rows[index],spui.rows[index]); continue; }
        tile(spui.rows[index],left+(slot%spui.columns)*(cell+gap),spui.gridY+(slot/spui.columns)*spui.rowH+5*(1-in),cell,high,in);
    }
    const float barX=left+wide-7, size=std::max(24.f,spui.gridH*spui.visibleRows/std::max(1,total));
    stmenu::configure(spui.scrollbar,barX-2,spui.gridY,10,spui.gridH,float(spui.visibleRows),over,24);
    if (over) shell::scrollbar(barX,spui.gridY,7,spui.gridH,spui.scroll/float(over),std::min(size,spui.gridH),spui.scrollbar.dragging);
}
// Who is on the platform: name, world, outfit and team color.
static void about() {
    const bool known=spui.selected>=0;
    const std::string name=known?spui.catalog.models[spui.selected].name:"Custom character";
    float y=262;
    right(y,1.16f,name,refresh::text,known); y+=26;
    if (known) {
        const auto &m=spui.catalog.models[spui.selected];
        std::string line=m.universe;
        for (int i=0;i<5;++i) if (m.themes&spThemeBits[i] && line.size()<34) line+=(line.empty()?"":"  /  ")+std::string(STML_Translate(spThemeNames[i]));
        if (!line.empty()) { right(y,.60f,line,refresh::muted); y+=18; }
    }
    refresh::blade(infoX,y+4,infoR-infoX,refresh::cyan,1,.55f,1); y+=14;
    if (known && spui.variant>=0) {
        const auto &skin=spui.catalog.models[spui.selected].skins[spui.variant];
        const auto list=spui.catalog.variants(spui.selected,skin.appearance);
        const int at=int(std::find(list.begin(),list.end(),spui.variant)-list.begin());
        if (list.size()>1) {
            RUI_Text(infoX,y,.56f,"Outfit",refresh::muted);
            right(y,.56f,va("%d / %d",at+1,(int)list.size()),refresh::muted); y+=15;
            button(infoX,y,18,23,"<",410);
            refresh::fill(infoX+20,y,infoR-infoX-40,23,refresh::ink,.60f);
            { STML_Raw raw; SCUI_Centered(infoX+22,y,infoR-infoX-44,23,.60f,skin.label.c_str(),refresh::text); }
            button(infoR-18,y,18,23,">",411); y+=30;
        }
        SPUI_Features();
    }
    if (known || SPUI_StockColors()) {
        bool enabled=SPUI_StockColors();
        if (!enabled && spui.variant>=0) {
            const auto &skins=spui.catalog.models[spui.selected].skins;
            for (const auto &skin:skins) if (skin.appearance && sp::lower(skin.model)==sp::lower(skins[spui.variant].model)) { enabled=true; break; }
        }
        if (enabled) {
            const int slot=SPUI_Color();
            RUI_Text(infoX,y,.56f,"Team color",refresh::muted); y+=15;
            button(infoX,y,infoR-infoX,23,slot?ST_TffaName(ST_TffaTeamAt(slot-1)):"Default",412); y+=30;
        }
    }
    if (known && spui.sounds) right(y,.56f,"Has its own voice",refresh::muted,false);
}
static void slider(float x,float y,float w,int id) {
    const bool orbit=id==profileStage::Orbit, lit=target(x,y,w,12,id);
    const auto &camera=profileStage::camera;
    RUI_Text(x,y,.52f,orbit?"Turn":"Zoom",lit?refresh::text:refresh::muted);
    const float from=x+35, room=w-65, at=orbit?camera.yaw/360:(camera.zoom-.75f)/.4f;
    shell::track(from,y+6,room,Com_Clamp(0,1,at),lit);
    RUI_Text(x+w-24,y,.50f,orbit?va("%d",int(camera.yaw+.5f)):va("%d%%",int(100*camera.zoom+.5f)),refresh::muted);
}
static void question() {
    spui.hits.clear(); spui.scrollbar.dragging=false; lastId=0;
    refresh::fill(0,0,640,480,refresh::ink,.62f);
    if (spui.modal==1) {
        shell::dialog(160,172,320,122);
        RUI_Text(180,188,1.f,"Keep this look?",refresh::text);
        RUI_Text(180,215,.64f,"You picked a new look and have not equipped it yet.",refresh::muted);
        button(180,252,82,27,"Stay here",1002); button(268,252,72,27,"Discard",1001); button(346,252,114,27,"Equip and leave",1000,false,true,true);
        return;
    }
    const int count=ST_JoinCount();
    const bool teams=spui.modal==3;
    const float h=teams?66.f+27*count:150.f, y=240-h/2;
    shell::dialog(220,y,200,h);
    RUI_Text(238,y+14,1.f,teams?"Choose a team":"Join the match",refresh::text);
    if (teams) for (int i=0;i<count;++i) {
        const float at=y+44+i*27;
        shell::row(232,at,176,25,ST_JoinLabel(i),false,target(232,at,176,25,1020+i),.74f);
    } else {
        const struct { const char *text; int id; bool on; } list[]={{"Join a team",1011,count>0},{"Auto join",1010,true},{"Spectate",1013,true}};
        float at=y+46;
        for (const auto &o:list) if (o.on) { shell::row(232,at,176,28,o.text,false,target(232,at,176,28,o.id),.76f); at+=31; }
    }
}
static void appearance() {
    lastId=0;
    if (!spui.filter.collection) { spui.filter.collection=spui.selected>=0 && !spui.catalog.models[spui.selected].base?2:1; SPUI_Filter(); }
    shell::backdrop(.58f);
    stage(spui.draft.value.model.c_str());
    shell::header("Appearance","Player Profile",44);
    // The other parts of a fighter, one step away.
    {
        struct Part { const char *text; int id; bool on; };
        const bool saber=!spui.wide || uiForcePowersRank[FP_SABER_OFFENSE]>0 || ui_freeSaber.integer!=0;
        const Part parts[]={{"Join",512,spui.wide},{"Force",511,SPUI_ForceAvailable()},{"Sabers",510,saber},{"Emotes",419,true},{"Cosmetics",718,true}};
        float x=622;
        for (const auto &part:parts) if (part.on) {
            const float w=RUI_Width(part.text,.68f)+18;
            x-=w; shell::link(x,14,w,24,part.text,false,target(x,14,w,24,part.id),.68f); x-=2;
        }
    }
    float x=left;
    x+=tab(x,76,"Base",111,spui.filter.collection==1)+4;
    x+=tab(x,76,"DLC",112,spui.filter.collection==2)+4;
    tab(x,76,"Custom Character",421,false);
    refresh::fill(left,101,wide,.7f,refresh::cyan,.18f);
    search(); categories(); grid(); about();
    if (spui.wide && UI_TrueJediEnabled()) button(infoX,232,infoR-infoX,23,uiJediNonJedi==FORCE_NONJEDI?"Role: Non-Jedi":"Role: Jedi",516);
    if (profileStage::camera.controlsOpen) {
        shell::card(308,374,188,60,.86f);
        slider(316,381,172,profileStage::Orbit); slider(316,398,172,profileStage::Zoom);
        const bool lit=target(316,414,172,14,profileStage::Auto);
        RUI_Text(316,416,.52f,"Auto rotate",lit?refresh::text:refresh::muted);
        shell::toggle(463,418,profileStage::camera.turning,lit,24,8);
    }
    float at=24;
    at+=foot(at,"Back",500)+8;
    foot(at,"Camera",743);
    const bool dirty=spui.draft.dirty();
    float r=616;
    r-=foot(r,"Equip",502,true,true,dirty,60)+8;
    if (dirty) r-=foot(r,"Undo",501,true)+8;
    if (!spui.status.empty()) { const float w=std::min(230.f,(float)RUI_Width(spui.status.c_str(),.58f)); SCUI_Label(r-w-4,452,230,.58f,spui.status.c_str(),refresh::gold); }
    else RUI_Text(212,452,.58f,"Drag to turn.  Scroll to zoom.",refresh::muted);
    if (spName.active) { spui.hits.clear(); SPN_Draw(); return; }
    if (spui.modal) question();
    else if (spui.mouse) SPUI_Mouse();
    refresh::track(480,lastId);
}

static void cosmetics() {
    lastId=0;
    shell::backdrop(.58f);
    stage(spui.draft.value.model.c_str());
    shell::header("Cosmetics","Appearance",44);
    float x=left;
    x+=tab(x,76,"Hats",710,outfits.slot==0)+4;
    tab(x,76,"Capes",711,outfits.slot==1);
    refresh::fill(left,101,wide,.7f,refresh::cyan,.18f);
    const auto &names=outfits.names[outfits.slot];
    const int pages=std::max(1,((int)names.size()+6)/7);
    outfits.page=std::max(0,std::min(outfits.page,pages-1));
    const std::string &worn=outfits.picked[outfits.slot];
    button(left,112,96,24,"Wear nothing",713,worn.empty());
    button(left+wide-50,112,50,24,outfits.reverse?"Z-A":"A-Z",712);
    for (int j=0;j<7;++j) {
        int k=outfits.page*7+j; if (k>=(int)names.size()) break;
        if (outfits.reverse) k=(int)names.size()-1-k;
        const float y=146+j*36;
        shell::row(left,y,wide,33,sp::title(names[k]).c_str(),names[k]==worn,target(left,y,wide,33,720+j,k),.78f);
    }
    if (names.empty()) RUI_Text(left+1,154,.70f,"Nothing installed here yet.",refresh::muted);
    if (pages>1) {
        button(left,408,46,22,"<",714,false,outfits.page>0);
        SCUI_Centered(left+50,408,70,22,.62f,va("%d / %d",outfits.page+1,pages),refresh::muted);
        button(left+124,408,46,22,">",715,false,outfits.page+1<pages);
    }
    const char *kinds[]={"Hat","Cape"};
    for (int i=0;i<2;++i) {
        const float y=286+i*48;
        right(y,.56f,kinds[i],refresh::muted,false);
        right(y+14,.86f,outfits.picked[i].empty()?STML_Translate("None"):sp::title(outfits.picked[i]),refresh::text);
        if (!outfits.picked[i].empty() && !outfits.preview[i]) right(y+31,.52f,"Preview unavailable",refresh::gold,false);
    }
    foot(24,"Back",716);
    foot(616,"Save outfit",717,true,true,true,50);
    refresh::track(481,lastId);
}
static bool emote(float x,float y,float w,float h,int id,int arg=0) {
    const bool on=spui.mouse?SPUI_Over(x,y,w,h):emui.focus==int(emui.hits.size());
    emui.hits.push_back({x,y,w,h,id,arg});
    if (on) lastId=int(emui.hits.size());
    return on;
}
static void emoteButton(float x,float y,float w,float h,const char *text,int id,int arg=0,bool primary=false) {
    shell::button({x,y,w,h},text,emote(x,y,w,h,id,arg),primary,false,true,std::min(.70f,h/36));
}
static void emotes() {
    lastId=0;
    EM_Preview();
    emui.hits.clear();
    shell::backdrop(.58f);
    shell::header("Emotes","Appearance",44);
    float x=left;
    const char *wheels[]={"Saber Trials wheel","JA+ wheel"};
    for (int i=0;i<2;++i) {
        const float w=RUI_Width(wheels[i],.78f)+20;
        shell::link(x,76,w,25,wheels[i],jaEditor==(i==1),emote(x,76,w,25,12,i),.78f); x+=w+4;
    }
    refresh::fill(left,101,376,.7f,refresh::cyan,.18f);
    float width[stemote::groups], total=0;
    std::string names[stemote::groups];
    for (int i=0;i<stemote::groups;++i) { names[i]=jaEditor?va("Page %d",i+1):SPUI_Var(stemote::nameVar(i).c_str()); width[i]=RUI_Width(names[i].c_str(),.62f)+16; total+=width[i]; }
    const float room=jaEditor?376.f:300.f, fit=std::min(1.f,(room-4*(stemote::groups-1))/total);
    x=left;
    for (int i=0;i<stemote::groups;++i) {
        const float w=width[i]*fit;
        shell::link(x,108,w,22,names[i].c_str(),i==emui.group,emote(x,108,w,22,1,i),.62f*fit); x+=w+4;
    }
    if (!jaEditor) emoteButton(left+308,108,68,22,"Rename",2);
    const int shown=8, count=int(emui.clips.size());
    RUI_Text(left+1,138,.58f,"Emotes",refresh::muted);
    for (int i=0;i<shown && i+emui.scroll<count;++i) {
        const int index=i+emui.scroll; const float y=154+i*29;
        shell::row(left,y,172,27,emui.clips[index].label.c_str(),index==emui.selected,emote(left,y,172,27,3,index),.70f);
    }
    if (count>shown) shell::scrollbar(left+175,154,7,230,emui.scroll/float(count-shown),std::max(24.f,230.f*shown/count),false);
    RUI_Text(212,138,.58f,"On the wheel",refresh::muted);
    for (int i=0;i<stemote::slots;++i) {
        const auto id=EM_Slot(i); const auto *clip=stemote::find(emui.clips,id); const float y=154+i*29;
        shell::row(211,y,189,27,"",i==emui.slot,emote(211,y,189,27,4,i));
        RUI_Text(221,y+7,.62f,va("%d",i+1),i==emui.slot?refresh::cyan:refresh::muted);
        SCUI_Label(241,y+6,152,.70f,clip?clip->label.c_str():id.empty()?"Empty":"Missing pack",clip?refresh::text:refresh::muted);
    }
    if (count>shown) { emoteButton(left,394,46,22,"<",9,-shown); emoteButton(left+52,394,46,22,">",9,shown); }
    emoteButton(211,394,116,23,"Put on wheel",5); emoteButton(333,394,67,23,"Remove",6);
    const auto &clip=emui.clips[emui.selected];
    SCUI_Centered(410,404,212,22,.92f,clip.label.c_str(),refresh::text);
    emoteButton(24,446,66,25,"Back",10);
    emoteButton(98,446,150,25,trap->Cvar_VariableValue("st_emoteWheelToggle")?"Wheel: Press to open":"Wheel: Hold to open",11);
    emoteButton(520,446,96,25,"Bind a key",8);
    if (!emui.status.empty()) { const float w=std::min(240.f,(float)RUI_Width(emui.status.c_str(),.58f)); SCUI_Label(510-w,452,240,.58f,emui.status.c_str(),refresh::gold); }
    else if (jaEditor && !clip.frames) RUI_Text(340,452,.58f,"Animation pack unavailable",refresh::muted);
    refresh::track(482,lastId);
}
// The rename question sits over the fighter as well, so it is drawn last.
static void emoteName() {
    if (emui.field!=1) return;
    refresh::fill(0,0,640,480,refresh::ink,.62f);
    shell::dialog(170,180,300,112);
    RUI_Text(188,195,.98f,"Group name",refresh::text);
    refresh::field(188,226,264,28,1);
    { STML_Raw raw; std::string text=emui.input; if ((uiInfo.uiDC.realTime/400)&1) text+="|"; SCUI_Label(197,232,246,.72f,text.c_str(),refresh::text); }
    RUI_Text(188,266,.58f,"Enter to save. Esc to cancel.",refresh::muted);
}
}
