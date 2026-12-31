namespace setupDraw {
using namespace setupNav;
constexpr float left=178, right=607, valueX=425;

static bool hot(float x,float y,float w,float h,int id) {
    return scui.pointerMode ? SCUI_Over(x,y,w,h) : ssui.focus==id;
}
static void choice(float x,float y,float w,float h,const char *label,int id,int arg,
                   bool selected,bool rail=false) {
    const bool hover=hot(x,y,w,h,id);
    float shift=0;
    if (themeClassic) RUI_ClassicControl(x,y,w,h,selected||hover);
    else {
        // Selection stays lit; hovering adds a soft plate on top of it.
        const float on=refresh::ease(refresh::key(x,y,id),selected,180);
        const float lit=refresh::ease(refresh::key(x,y,id+7),hover);
        if (rail) {
            refresh::image("plate",x,y,w,h,refresh::cyan,.30f*on+.16f*lit);
            refresh::blade(x+2,y+h-.8f,w-6,refresh::cyan,on);
            shift=3*std::max(on,lit);
        } else {
            refresh::fill(x+1,y,w-2,h,refresh::cyan,.10f*on+.08f*lit);
            refresh::blade(x+3,y+h-1,w-6,refresh::cyan,on);
        }
        // Without a pointer, an outline tells the focused choice from the selected one.
        if (!scui.pointerMode) refresh::cut("button_edge",x,y,w,h,refresh::cyan,.95f*lit);
    }
    const auto *ink=themeClassic?(selected?(rail?scuCyan:scuGold):hover?scuCyan:scuText):selected||hover?scuText:scuMuted;
    if (rail) SCUI_Label(x+(themeClassic?9:7+shift),y+5,w-15,themeClassic?.62f:.64f,label,ink);
    else SCUI_Centered(x,y,w,h,themeClassic?.61f:.62f,label,ink);
    SCUI_Hit(x,y,w,h,id,arg,0);
}
static void tabs() {
    const float x=22, w=596.f/SSUI_TabCount;
    for (int i=0;i<SSUI_TabCount;++i) choice(x+i*w,111,w,26,ssTabs[i],2000+i,i,ssui.tab==i);
    RUI_Divider(22,138,596);
}
static void rendererChoice() {
    SCUI_Label(345,155,61,.55f,"Renderer",scuMuted);
    const int count=rendererCount();
    const float width=(right-409.f)/count;
    for (int i=0;i<count;++i) {
        const float x=409+i*width;
        const auto &option=renderers[i];
        choice(x,149,width-1,23,option.label,rendererButton+i,i,!strcmp(renderer,option.value));
        if (hot(x,149,width-1,23,rendererButton+i))
            setHint(SSUI_Call(101,index("cl_renderer")).help);
    }
}
static bool sectionAvailable(Page p) {
    if (p==SharedWeather) return strcmp(renderer,"rd-vanilla")!=0;
    if (p==HostWeather) {
        uiClientState_t state{}; trap->GetClientState(&state);
        if (state.connState>=CA_CONNECTED && !trap->Cvar_VariableValue("sv_running")) return false;
    }
    for (int i=0;i<SS_COUNT;++i) if (page(ssSettings[i])==p && visible(i)) return true;
    return false;
}
static void sidebar() {
    float y=150;
    int count=0;
    for (int p=0;p<PageCount;++p) if (pages[p].tab==ssui.tab && sectionAvailable(static_cast<Page>(p))) ++count;
    const float step=std::min(26.f,253.f/std::max(1,count));
    for (int p=0;p<PageCount;++p) {
        if (pages[p].tab!=ssui.tab || !sectionAvailable(static_cast<Page>(p))) continue;
        choice(22,y,137,step-2,pages[p].label,sectionButton+p,p,p==current(),true);
        y+=step;
    }
    if (themeClassic) UI_FillRect(165,150,0.6f,253,scuLine);
}
static void help(const ssSetting_t &s,const stcReply_t &reply) {
    const char *message=reply.help;
    if (!reply.c && worldSlider(s.name) && !activeRenderer())
        message="Apply the renderer change to preview this setting.";
    if (*message) setHint(message);
}
static void setting(int i,float y,int height=rowHeight) {
    const auto &s=ssSettings[i];const auto r=SSUI_Call(101,i);
    const float arrived=refresh::arrive(changedAt,int(y-listTop)/height);
    if (arrived<=0) return;
    y+=(1-arrived)*9;
    const int edit=controlId(2200,i), slider=controlId(2400,i);
    const bool focused=!scui.pointerMode && focusedSetting()==i;
    const bool hover=scui.pointerMode && SCUI_Over(left,y,right-left,height-1);
    if (focused||hover) {
        if (themeClassic) RUI_ClassicControl(left,y,right-left,height-2,true);
        help(s,r);
    }
    if (!themeClassic) {
        const float lit=refresh::ease(refresh::key(left,i,5),focused||hover);
        refresh::fill(left,y,right-left,height-2,refresh::panel,.56f*arrived);
        refresh::fill(left,y,right-left,height-2,refresh::cyan,.10f*lit);
        refresh::blade(left,y+height-2,right-left,refresh::cyan,lit,1,1.1f);
    }
    SCUI_Label(left+5,y+6,valueX-left-13,.67f,label(s),r.c?scuMuted:scuText);
    const bool camera=page(s)==Framing || page(s)==Smoothing || page(s)==Perspective;
    const float end=camera?right-37:right-2;
    char formatted[64];
    std::string display=SSUI_Value(i,r);
    if (!strcmp(s.name,"st_weatherSource")) {
        char shared[128]; trap->Cvar_VariableStringBuffer("st_wxSharedFeed",shared,sizeof(shared));
        if (*shared) display="Shared weather";
        else if (r.number==4) display="Map weather";
    } else if (!strcmp(s.name,"r_stSunHour")) {
        const int minutes=((int)floor(r.number*60+.5))%1440;
        Com_sprintf(formatted,sizeof(formatted),"%02d:%02d",minutes/60,minutes%60);
        display=formatted;
    } else if (!strcmp(s.name,"r_stShadowSoftness")) {
        display=r.number<=0?"Hard":r.number<35?"Crisp":r.number<70?"Soft":"Very soft";
    } else if (!strcmp(s.name,"r_stShadowDistance")) {
        display=r.number<1280?"Near":r.number<2400?"Medium":"Long";
    } else if (among(s.name,{"r_stShadowStrength","r_stDust","r_stFogDensity"})) {
        Com_sprintf(formatted,sizeof(formatted),"%.0f%%",r.number);
        display=formatted;
    } else if (lightingPercent(s.name)) {
        Com_sprintf(formatted,sizeof(formatted),"%.0f%%",100*r.number);
        display=formatted;
    }
    if (!strcmp(s.name,"st_lightingMode") && !r.c) {
        choice(valueX,y+1,85,23,"Auto",lightingAutoButton,i,r.number!=0);
        choice(valueX+88,y+1,85,23,"Manual",lightingManualButton,i,r.number==0);
    } else if (!strcmp(s.name,"r_stModelMotion")) {
        for (int part=0;part<2;++part) {
            const bool on=((int)r.number&(1<<part))!=0;
            const char *name=part?(on?"Cloth on":"Cloth off"):(on?"Tails on":"Tails off");
            choice(valueX+part*88,y+1,85,23,name,part?clothButton:tailButton,i,on);
        }
    } else if (s.kind==3) {
        const float fieldWidth=!strcmp(s.name,"r_stShadowSoftness")?82.f:54.f;
        const float w=end-valueX-fieldWidth-8, ratio=Com_Clamp(0.f,1.f,(r.number-s.low)/(s.high-s.low));
        const auto *accent=r.c?scuMuted:scuCyan;
        if (themeClassic) {
            UI_FillRect(valueX,y+12,w,2,scuLine);
            UI_FillRect(valueX,y+12,w*ratio,2,accent);
            UI_FillRect(valueX+(w-3)*ratio,y+7,3,12,focused&&!r.c?scuGold:accent);
        } else {
            // The value is the length of the blade.
            const float held=refresh::ease(refresh::key(left,i,6),!r.c && (ssui.drag&&ssui.setting==i));
            UI_FillRect(valueX,y+height*.5f-1.6f,w,1.8f,scuLine);
            refresh::blade(valueX,y+height*.5f-.7f,std::max(1.f,w*ratio),accent,1,1,1.8f+held);
            refresh::fill(valueX+(w-2.4f)*ratio,y+height*.5f-5.5f-held,2.4f,9.5f+2*held,r.c?scuMuted:refresh::text);
        }
        if (r.c) SCUI_Label(end-fieldWidth+4,y+6,fieldWidth-6,.58f,display.c_str(),scuMuted);
        else {
            SCUI_Hit(valueX,y,w,height-1,slider,i,0);
            SSUI_Field(end-fieldWidth,y+1,fieldWidth,display.c_str(),edit,1,i);
        }
    } else if (r.c) {
        SCUI_Label(valueX+4,y+6,end-valueX-8,.57f,display.c_str(),scuMuted);
    } else if (!s.choices[0]) {
        SSUI_Field(valueX,y+1,end-valueX,display.c_str(),edit,1,i);
    } else {
        const bool toggle=s.kind==1 && !strcmp(s.choices,"0=Off|1=On") && strcmp(s.name,"r_vertexLight");
        SCUI_Label(valueX+5,y+6,end-valueX-32,.61f,display.c_str(),r.number||!toggle?scuCyan:scuMuted);
        if (toggle) {
            if (themeClassic) {
                UI_FillRect(end-23,y+10,19,6,scuLine);
                UI_FillRect(end-(r.number?11:23),y+8,7,10,r.number?scuCyan:scuMuted);
            } else {
                // A small saber: the hilt stays, the blade is the switch.
                const float lit=refresh::ease(refresh::key(left,i,8),r.number!=0,200), middle=y+height*.5f-1;
                UI_FillRect(end-27,middle-.8f,23,1.6f,scuLine);
                refresh::blade(end-27,middle,23,refresh::cyan,lit,1,2);
                refresh::fill(end-30,middle-2.6f,4.5f,5.2f,r.number?refresh::text:scuMuted);
            }
        } else SCUI_Text(end-13,y+5,.62f,">",scuCyan);
        SCUI_Hit(left,y,right-left-(camera?37:0),height-2,edit,i,0);
    }
    if (camera&&!r.c) SCUI_Button(right-33,y+1,33,21,"Reset",controlId(3700,i),i,0,qfalse);
    if (themeClassic) RUI_Divider(left+3,y+height-1,right-left-5);
}
static int priority(const char *name) {
    static const char *const order[]={"st_lightingMode","cl_renderer","r_mode","r_fullscreen","r_gamma","r_swapInterval","com_maxfps",
        "r_dynamiclight","r_stBouncedLight","r_stRayBounce","r_stIndirectLight","r_stLampLights","r_stLampReach","r_stEmissionLight","r_stModelPixelLight",
        "r_stWorldSunShadows","r_sunShadows","r_stActorSunShadows","r_stLampShadows","r_stSunShadowQuality","r_shadowMapSize","r_stShadowSoftness",
        "r_stSunMode","r_stSunHour","r_stSunBrightness","r_stAmbientFill","r_drawSunRays","r_fbo","r_bloom","r_hdr","r_dynamicglow","r_vertexLight","r_normalMapping","r_specularMapping","r_cubemapping",
        "r_stShadowStrength","r_stShadowDistance","r_shadowCascadeZFar","cg_shadows","r_ssao",
        "r_stWeather","r_stWeatherDetail","r_stFogDensity","r_stDust","r_enhancedModels","r_stHairMotion",
        "r_stModelMotion","r_lodbias","st_hudStyle","st_personalHud","st_chatAppearance","st_personalChat"};
    for (int j=0;j<(int)(sizeof(order)/sizeof(order[0]));++j) if (!strcmp(name,order[j])) return j;
    return 100;
}
static void sharedWeather() {
    uiClientState_t state{}; trap->GetClientState(&state);
    const int mode=(int)trap->Cvar_VariableValue("st_wxPeerMode");
    char status[256]; trap->Cvar_VariableStringBuffer("st_wxSharedStatus",status,sizeof(status));
    if (mode<=0) {
        weatherSelection.clear(); weatherTicket.clear(); weatherPage=0;
        if (state.connState!=CA_ACTIVE) SCUI_Label(left+5,193,right-left-10,.64f,"Join a game to choose a player.",scuText);
        else if (mode<0) SCUI_Label(left+5,193,right-left-10,.62f,"This host has disabled player weather sharing.",scuMuted);
        else {
            SCUI_Label(left+5,193,right-left-10,.62f,"Find other Saber Trials players on this server.",scuText);
            SCUI_Button(left+5,224,140,24,"Find players",4156,0,0,qfalse);
            if (trap->Cvar_VariableValue("st_weatherDiscoverable"))
                SCUI_Button(left+157,224,140,24,"Hide from list",4159,0,0,qfalse);
            if (strcmp(status,"Offline")) SCUI_Label(left+5,262,right-left-10,.55f,status,scuMuted);
        }
        return;
    }
    SCUI_Label(left+5,187,right-left-10,.59f,status,scuText);
    char list[512],ref[32]; trap->Cvar_VariableStringBuffer("st_wxPeerRoster",list,sizeof(list));
    trap->Cvar_VariableStringBuffer("st_wxRequest",ref,sizeof(ref)); weatherTicket=ref;
    std::istringstream roster(list); std::vector<int> slots; int selectedSlot=-1;
    for (int i=0;i<MAX_CLIENTS;++i) {
        auto &id=weatherRowIds[i]; id.clear(); if (!(roster>>id) || i==state.clientNum || !weatherId(id)) continue;
        char player[MAX_INFO_STRING]; trap->GetConfigString(CS_PLAYERS+i,player,sizeof(player));
        if (!*Info_ValueForKey(player,"n")) continue;
        slots.push_back(i); if (weatherSelection==id) selectedSlot=i;
    }
    if (selectedSlot<0) weatherSelection.clear();
    const int pages=std::max(1,(int(slots.size())+weatherPerPage-1)/weatherPerPage);
    weatherPage=std::max(0,std::min(pages-1,weatherPage));
    if (slots.empty()) SCUI_Label(left+5,227,220,.59f,"Waiting for another player.",scuMuted);
    else SCUI_Label(left+5,214,220,.59f,"Players on this server",scuMuted);
    for (int row=0;row<weatherPerPage && weatherPage*weatherPerPage+row<int(slots.size());++row) {
        const int slot=slots[weatherPage*weatherPerPage+row];
        char player[MAX_INFO_STRING],label[MAX_NAME_LENGTH+16]; trap->GetConfigString(CS_PLAYERS+slot,player,sizeof(player));
        Com_sprintf(label,sizeof(label),"%s ^7(#%d)",Info_ValueForKey(player,"n"),slot);
        SCUI_Button(left+5,232+row*26,211,24,label,weatherPlayerButton+slot,slot,0,slot==selectedSlot?qtrue:qfalse);
    }
    if (selectedSlot>=0) {
        SCUI_Button(405,232,190,24,"Sync with player",4150,0,0,qfalse);
        SCUI_Button(405,258,190,24,"Share my weather",4151,0,0,qfalse);
        if (mode==2) {
            char account[192]; trap->Cvar_VariableStringBuffer(va("st_wxPeerAccount%d",selectedSlot),account,sizeof(account));
            SCUI_Label(left+5,340,right-left-10,.56f,va("Verified account  %s",account),scuMuted);
        }
    }
    if (weatherId(weatherTicket)) {
        SCUI_Button(405,289,89,24,"Accept",4152,0,0,qfalse);
        SCUI_Button(502,289,90,24,"Decline",4153,0,0,qfalse);
    }
    SCUI_Button(405,369,155,24,"Leave sharing",4154,0,0,qfalse);
    if (mode==3) SCUI_Button(405,400,155,24,"Hide from list",4159,0,0,qfalse);
    if (weatherPage>0) SCUI_Button(left+5,369,87,24,"Previous",4157,0,0,qfalse);
    if (weatherPage+1<pages) SCUI_Button(left+105,369,87,24,"Next",4158,0,0,qfalse);
}
static void settings() {
    sidebar();
    const auto p=current();
    const int now=uiInfo.uiDC.realTime;
    const float t=RUI_Motion()?Com_Clamp(0,1,(now-changedAt)/130.f):1.f;
    SCUI_Label(left+4+(1-t)*4,153,ssui.tab==0?163:420,.88f,pages[p].label,scuText);
    if (ssui.tab==0) rendererChoice();
    RUI_Divider(left,177,right-left);
    listTop=top;
    const int bodyStyle=index("st_disintegrateStyle");
    if (bodyStyle>=0 && page(ssSettings[bodyStyle])==p) {
        bodyPreview::draw(left+4,top,272,126);
        const float x=left+284,w=right-x-4;
        bodyPreview::cameraSlider(bodyPreview::Orbit,x,top+5,w);
        bodyPreview::cameraSlider(bodyPreview::Zoom,x,top+40,w);
        choice(x,top+78,w,22,"Replay effect",bodyPreview::Replay,0,false);
        if (SSUI_Call(101,bodyStyle).number==10) {
            const char *const styles[]={"Classic","Ash","Energy fragments","Hologram","Burning embers",
                "Electrical","Plasma","Force","Pixel fragments","Dark energy"};
            SCUI_Label(x,top+105,w,.52f,styles[bodyPreview::event.style],scuMuted);
        }
        listTop=top+132;
    }
    if (p==SharedWeather) {
        ssui.maxScroll=ssui.scroll=0;
        for (int &y:ssui.itemY) y=-1;
        sharedWeather();
        return;
    }
    if (p==Performance) {
        SCUI_Button(left+5,183,150,23,"Benchmark 720 frames",4155,0,0,qfalse);
        char result[126];trap->Cvar_VariableStringBuffer("st_wxBenchmarkResult",result,sizeof(result));
        SCUI_Label(left+165,190,right-left-165,.51f,result,scuMuted);
        listTop=215;
    }
    if (p==Display) {
        SCUI_Label(left+4,188,123,.59f,"Graphics preset",scuMuted);
        const char *presets[]={"Performance","Balanced","Quality","Auto"};
        for (int n=0;n<4;++n) {
            const int x=310+75*n;
            choice(x,182,72,22,presets[n],2910+n,n,false);
            if (n==3 && hot(x,182,72,22,2913)) setHint(recommendation);
        }
        listTop=212;
    }
    std::vector<int> rows;
    const int groups=groupCount();
    static const int lightingMode=index("st_lightingMode");
    if (groups) {
        setting(lightingMode,top);
        static const char *const lights[]={"Light sources","Sun & glow","Materials"};
        static const char *const shadows[]={"Cast shadows","Advanced"};
        const auto labels=p==Lighting?lights:shadows;
        const float width=(right-left)/groups;
        for (int n=0;n<groups;++n)
            choice(left+n*width,top+rowHeight,width-2,22,labels[n],lightingGroupButton+n,n,group()==n);
        listTop=top+2*rowHeight;
    }
    static const int mode=index("r_mode");
    const bool custom=p==Display && !strcmp(SSUI_Call(101,mode).text,"-1");
    for (int i=0;i<SS_COUNT;++i) {
        ssui.itemY[i]=-1;
        const auto &s=ssSettings[i];
        if (groups && i==lightingMode) {ssui.itemY[i]=top;continue;}
        if (!visible(i) || !strcmp(s.name,"cl_renderer")) continue;
        const bool sharedSun=p==Lighting && groups && !strcmp(s.name,"r_stSunMode");
        const bool sharedShadow=p==Shadows && among(s.name,{"r_stSunMode","st_lightingMode"});
        if (page(s)!=p && !sharedShadow && !sharedSun) continue;
        if (groups && lightingGroup(p,s.name)!=group()) continue;
        if (s.dependency==5 && !custom && reveal!=i) continue;
        rows.push_back(i);
    }
    std::stable_sort(rows.begin(),rows.end(),[](int a,int b){return priority(ssSettings[a].name)<priority(ssSettings[b].name);});
    int y=listTop;
    const int height=groups?23:rowHeight;
    for (int i:rows) { ssui.itemY[i]=y; y+=height; }
    if (p==Display) y+=rowHeight;
    ssui.maxScroll=std::max(0,y-bottom);
    if (ssui.scroll<0) { ssui.scroll=0; if (reveal>=0 && ssui.itemY[reveal]>=0) keepVisible(ssui.itemY[reveal]); }
    ssui.scroll=std::max(0,std::min(ssui.maxScroll,ssui.scroll));
    for (int i:rows) {
        int rowY=ssui.itemY[i]-ssui.scroll;
        if (rowY>=listTop && rowY+height<=bottom) setting(i,rowY,height);
    }
    if (p==Display && y-rowHeight-ssui.scroll>=listTop && y-ssui.scroll<=bottom) {
        SCUI_Button(left+4,y-rowHeight-ssui.scroll,111,22,"Driver information",2906,0,0,qfalse);
        SCUI_Button(left+125,y-rowHeight-ssui.scroll,103,22,"Installed mods",2905,0,0,qfalse);
    }
    SSUI_Scrollbar(listTop,bottom,612);
    if ((p==Lighting || p==Shadows) && !hint[0])
        setHint(ssSettings[index("st_lightingMode")].help);
    if (p==Atmosphere && !hint[0] && !strcmp(SSUI_Call(101,index("r_stSunMode")).text,"0") &&
        strcmp(renderer,"rd-vanilla"))
        setHint("Choose Fixed or Cycle to adjust the time of day and sun shadows.");
    if (p==Spectator) {
        uiClientState_t state={};trap->GetClientState(&state);
        char player[MAX_INFO_STRING];trap->GetConfigString(CS_PLAYERS+state.clientNum,player,sizeof(player));
        if (state.connState==CA_ACTIVE && atoi(Info_ValueForKey(player,"t"))==TEAM_SPECTATOR) {
            const char *names[]={"Free camera","Previous player","Next player"};
            for (int i=0;i<3;++i) SCUI_Button(left+4+116*i,378,111,24,names[i],2920+i,i,0,qfalse);
        }
    }
}
static bool matches(const ssSetting_t &s,const std::string &query) {
    const Page p=page(s);
    std::string haystack=std::string(STML_Translate(label(s)))+" "+label(s)+" "+s.name+" "+
        STML_Translate(s.help)+" "+pages[p].label+" "+STML_Translate(pages[p].label)+" "+ssTabs[pages[p].tab];
    if (p==Hud || p==Diagnostics || p==Training || p==Portrait || p==Crosshair) haystack+=" HUD";
    std::istringstream words(query);
    const auto lower=SSUI_Lower(haystack);
    for (std::string word;words>>word;) if (lower.find(word)==std::string::npos) return false;
    return true;
}
static std::vector<int> results;
constexpr int searchRows=8, searchStep=27;
static bool moveResult(int key) {
    if (!ssui.search[0] || ssui.field || ssui.modal || ssui.manager) return false;
    const bool down=key==A_CURSOR_DOWN||key==A_JOY12;
    if (!down && key!=A_CURSOR_UP && key!=A_JOY11) return false;
    auto it=std::find(results.begin(),results.end(),controlIndex(2600,ssui.focus));
    if (it==results.end()) return false;
    const int position=(int)(it-results.begin())+(down?1:-1);
    if (position<0 || position>=(int)results.size()) return false;
    const int first=ssui.scroll/searchStep;
    if (position<first) ssui.scroll=position*searchStep;
    else if (position>=first+searchRows) ssui.scroll=(position-searchRows+1)*searchStep;
    ssui.focus=controlId(2600,results[position]);scui.pointerMode=0;
    return true;
}
static void search() {
    results.clear();
    const auto query=SSUI_Lower(ssui.search);
    for (int i=0;i<SS_COUNT;++i) if (visible(i) && matches(ssSettings[i],query)) results.push_back(i);
    const auto &found=results;
    constexpr int count=searchRows, step=searchStep;
    ssui.maxScroll=std::max(0,((int)found.size()-count)*step);
    ssui.scroll=std::min(ssui.maxScroll,ssui.scroll);
    SCUI_Text(26,151,.73f,"Search results",scuText);
    int start=ssui.scroll/step;
    for (int n=0;n<count && start+n<(int)found.size();++n) {
        int i=found[start+n]; const auto &s=ssSettings[i]; const auto p=page(s); const float y=179+n*step;
        const int id=controlId(2600,i);
        if (hot(24,y,582,step,id)) {
            if (themeClassic) RUI_ClassicControl(24,y,580,step-1,true);
            else {
                refresh::fill(24,y,580,step-2,refresh::cyan,.12f);
                refresh::blade(24,y+step-2,580,refresh::cyan,refresh::ease(refresh::key(24,i,9),true),1,1.1f);
            }
            help(s,SSUI_Call(101,i));
        }
        SCUI_Label(30,y+6,312,.65f,label(s),scuText);
        char path[128];Com_sprintf(path,sizeof(path),"%s  /  %s",STML_Translate(ssTabs[pages[p].tab]),STML_Translate(pages[p].label));
        SCUI_Label(355,y+7,242,.53f,path,scuMuted);
        RUI_Divider(27,y+step-1,570);
        SCUI_Hit(24,y,581,step-1,id,i,0);
    }
    if (found.empty()) SCUI_Text(29,195,.64f,"No matching settings.",scuMuted);
    SSUI_Scrollbar(179,bottom,612);
}
}
