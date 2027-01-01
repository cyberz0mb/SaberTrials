// Where the controls of each menu file sit on the refreshed pages. Every rule
// starts from the rectangle the file gave a control, so it can run each frame
// and keeps working when a script shows other controls.
namespace places {
struct Home { const char *name; const void *action; rectDef_t r; };
static std::unordered_map<const itemDef_t*,Home> homes;
static const rectDef_t &home(const itemDef_t *i) {
    auto &h=homes[i];
    if (h.name!=i->window.name || h.action!=i->action || !h.r.w) h={i->window.name,i->action,i->window.rectClient};
    return h.r;
}
static bool grouped(const itemDef_t *i,const char *group) { return LUI_Name(i->window.group,group); }
static void put(menuDef_t *m,const char *name,float x,float y,float w,float h) {
    for (int k=0;k<m->itemCount;++k) if (LUI_Name(m->items[k]->window.name,name)) LUI_Place(m->items[k],x,y,w,h);
}
// Names with a number in them, without the shared va() buffers that labels point into.
static void put(menuDef_t *m,const char *format,int a,int b,float x,float y,float w,float h) {
    char name[64];Com_sprintf(name,sizeof(name),format,a,b);put(m,name,x,y,w,h);
}
static void whole(menuDef_t *m) { m->window.rect={0,0,640,480}; }
static void say(itemDef_t *i,int align,float x,float y,float scale) {
    i->textalignment=align;i->textalignx=x;i->textaligny=y;i->textscale=scale;i->textRect.w=0;
}
static bool shows(const char *name) {
    auto *m=Menu_GetFocused();
    const auto *i=m?Menu_FindItemByName(m,name):NULL;
    return i && (i->window.flags&WINDOW_VISIBLE);
}
static bool editor(const menuDef_t *m) { return LUI_AnyName(m->window.name,{"playerMenu2","ingame_player2"}); }
static bool rules(const menuDef_t *m) { return m->window.name && !Q_stricmpn(m->window.name,"rulesMenu",9); }
// Pages whose fighter stands in the open on the right.
static bool open(const menuDef_t *m) { return editor(m) || LUI_Name(m->window.name,"ingame_playerforce"); }

static void character(menuDef_t *m) {
    whole(m);
    put(m,"species",24,84,200,17);
    put(m,"speciesbut",24,102,270,24);
    put(m,"color",24,140,200,17);
    put(m,"colorbox",24,158,270,50);
    put(m,"appear",24,222,200,17);
    const char *part[]={"headbut","torsobut","legsbut"};
    for (int i=0;i<3;++i) put(m,part[i],24+i*92.f,241,86,24);
    for (const char *list:{"headlistbox","torsolistbox","lowerlistbox"}) put(m,list,24,272,270,home(Menu_FindItemByName(m,list)?Menu_FindItemByName(m,list):m->items[0]).h);
    put(m,"character",306,34,330,404);
    put(m,"backmenu_button",24,446,70,24);put(m,"applycurrent",540,446,76,24);
}
static void ruleBook(menuDef_t *m) {
    if (LUI_Name(m->window.name,"rulesMenu")) {
        int n=0;
        for (int k=0;k<m->itemCount;++k) if (grouped(m->items[k],"default_submenu")) LUI_Place(m->items[k],24+n++*119.f,92,113,196);
        return;
    }
    if (LUI_Name(m->window.name,"rulesMenu_moves")) {
        put(m,"move_titles_title",24,84,250,17);put(m,"move_titles",24,102,270,24);
        put(m,"moveslist_title",24,138,250,17);put(m,"moveslist",24,156,270,276);
        put(m,"character",310,30,310,330);put(m,"item_desc",310,368,306,66);
        return;
    }
    std::vector<itemDef_t*> list;
    for (int k=0;k<m->itemCount;++k) {
        auto *i=m->items[k];const auto r=home(i);
        if (LUI_EndWith(i->window.group,"_submenu")) { if (LUI_Shown(i)) list.push_back(i); continue; }
        if (!grouped(i,"gamedesc")) continue;
        if (i->type==ITEM_TYPE_TEXTSCROLL) {
            const bool pictures=!LUI_Name(m->window.name,"rulesMenu_games");
            LUI_Place(i,216,pictures?166:88,392,pictures?266:342);
            memcpy(i->window.foreColor,refresh::text,sizeof(float)*3);
        } else LUI_Place(i,r.x+4,r.y-48,r.w,r.h);
    }
    std::sort(list.begin(),list.end(),[](const itemDef_t *a,const itemDef_t *b){return home(a).y<home(b).y;});
    const float step=std::min(27.f,346.f/std::max<size_t>(1,list.size()));
    for (size_t i=0;i<list.size();++i) LUI_Place(list[i],24,86+i*step,172,step);
}
static void solo(menuDef_t *m) {
    if (LUI_Name(m->window.name,"quickgame")) {
        put(m,"solo_gametypefield",24,88,286,24);
        put(m,"create_title",24,124,286,17);put(m,"maplist",24,142,286,290);
    } else for (int k=0;k<m->itemCount;++k) {
        auto *i=m->items[k];const auto r=home(i);
        if (r.x>20 || r.y<100 || r.y>380) continue;
        const float y=r.y-(r.y<190?26:r.y<270?28:36);
        LUI_Place(i,24,y,286,i->window.flags&WINDOW_DECORATION?17:19);
        if (LUI_Name(i->window.name,"custombots_button")) LUI_Place(i,24,336,286,24);
    }
    put(m,"mappreview",330,88,286,214);
}
static void host(menuDef_t *m) {
    for (int k=0;k<m->itemCount;++k) {
        auto *i=m->items[k];const auto r=home(i);const char *n=i->window.name;
        if (LUI_Name(n,"gametypefield")) LUI_Place(i,24,86,230,20);
        else if (LUI_Name(i->cvar,"sv_hostname")) LUI_Place(i,266,86,350,20);
        else if (LUI_Name(n,"maplist")) LUI_Place(i,24,290,230,144);
        else if (LUI_Name(n,"mappreview")) LUI_Place(i,440,302,176,132);
        else if (LUI_Name(n,"difficultyfield")) LUI_Place(i,266,302,160,20);
        else if (LUI_Name(n,"tffaTeams")) LUI_Place(i,24,195,92,18);
        else if (LUI_Name(n,"tffaTeamSize")) LUI_Place(i,120,195,134,18);
        else if (n && !Q_stricmpn(n,"tffaSlot",8)) {
            const int slot=atoi(n+8)-1;LUI_Place(i,266+slot/8*88.f,114+slot%8*22.f,86,21);
        } else if (ST_SelectionSlot(i)) { LUI_Place(i,r.x<400?266:445,114+(r.y-55)*1.1f,171,21);i->textscale=.66f; }
        else if (r.y>=50 && r.y<243 && r.x<20) LUI_Place(i,24,r.y>=210?268:114+(r.y-55)*.93f,230,i->window.flags&WINDOW_DECORATION?17:19);
    }
}
static void browser(menuDef_t *m) {
    put(m,"server_search",24,88,322,22);put(m,"clear_server_search",350,88,50,22);
    put(m,"getnewlist_button",432,88,72,22);put(m,"direct_connect",508,88,108,22);
    for (const char *n:{"netsource","netfilter","gametypefilter"}) if (auto *i=Menu_FindItemByName(m,n)) LUI_Place(i,250,14+(home(i).y-29)*1.3f,180,20);
    for (const char *n:{"viewEmpty","viewFull","datarate"}) if (auto *i=Menu_FindItemByName(m,n)) LUI_Place(i,440,14+(home(i).y-29)*1.3f,176,20);
    for (const char *n:{"region_column","server","map","Players","Type","Ping","serverlist"}) if (auto *i=Menu_FindItemByName(m,n)) {
        const auto r=home(i);LUI_Place(i,r.x+12,r.y+2,r.w,r.h);
    }
    put(m,"refreshdate",24,382,592,16);
    const char *actions[][2]={{"passwordText",0},{"createFavoriteText",0},{"addFavorite","delfavorite"},{"serverinfoText",0},{"findplayerText",0}};
    for (int k=0;k<5;++k) for (const char *n:actions[k]) if (n) put(m,n,24+k*120.f,403,112,24);
}
static void force(menuDef_t *m) {
    whole(m);
    put(m,"back",24,446,62,24);
    for (int k=0;k<m->itemCount;++k) {
        auto *i=m->items[k];const auto r=home(i);const char *n=i->window.name;
        const auto left=[&](float y,float h){LUI_Place(i,24,y,212,h);say(i,ITEM_ALIGN_LEFT,3,2,.72f);};
        if (LUI_Name(n,"siderank")) left(i->window.ownerDraw==UI_FORCE_RANK?88:110,20);
        else if (LUI_Name(n,"setside")) left(132,20);
        else if (LUI_Name(n,"fcflist")) i->type==ITEM_TYPE_LISTBOX?LUI_Place(i,24,186,212,160):left(166,17);
        else if (LUI_Name(n,"namefield")) left(356,22);
        else if (LUI_Name(n,"templatesave")) LUI_Place(i,24,386,212,26);
        else if (LUI_Name(n,"templatesavetext")) left(412,17);
        else if (n && !Q_stricmpn(n,"setfp_",6)) {
            // Thirteen powers in three families, with air between the families.
            const float y=106+(r.y-130)*1.36f;
            LUI_Place(i,i->text?276:300,y,i->text?100:175,19);
            if (i->text) say(i,ITEM_ALIGN_LEFT,0,2,.66f);
        } else if (LUI_Name(n,"nosaber")) LUI_Place(i,276,106+(r.y-130)*1.36f,175,r.h?r.h:16);
        else if (LUI_Name(n,"applyjoin")) LUI_Place(i,516,446,100,24);
    }
}
static bool stances(const menuDef_t *m) { return LUI_AnyName(m->window.name,{"st_stances_main","st_stances_game"}); }
static bool styles(const menuDef_t *m) { return LUI_AnyName(m->window.name,{"st_hybrid_main","st_hybrid_game"}); }
static void hand(menuDef_t *m) {
    put(m,"hand",24,92,230,24);put(m,"animation",24,120,230,24);
    put(m,"st_hand_preview",270,46,346,384);
    for (const char *n:{"note","unsupported"}) put(m,n,110,449,420,18);
}
static void stance(menuDef_t *m) {
    put(m,"family",24,88,250,24);put(m,"style",24,116,250,24);put(m,"variant",29,118,240,24);
    put(m,"caption",24,158,250,17);
    put(m,"previous",24,178,28,28);put(m,"st_stance_name",56,180,186,24);put(m,"next",246,178,28,28);
    put(m,"st_stance_credit",24,208,250,17);
    put(m,"experimental",24,240,250,22);put(m,"hand",24,266,250,22);put(m,"motion",24,292,250,22);put(m,"rotate",24,318,250,22);
    put(m,"reset",24,356,150,24);
    put(m,"st_stance_preview",290,46,326,362);put(m,"unsupported",290,388,326,18);
    put(m,"st_stance_family_note",24,410,592,16);put(m,"st_stance_note",24,425,592,16);
}
static void style(menuDef_t *m) {
    put(m,"instructions",24,84,592,20);
    for (int s=1;s<=3;++s) {
        const float y=116+(s-1)*58;
        put(m,"slot%d",s,0,36,y,320,24);put(m,"st_hybrid_slot%d_note",s,0,41,y+27,560,18);
        for (int c=1;c<=6;++c) put(m,"slot%d_color%d",s,c,24,y,3,42);
    }
    const char *notes[]={"st_hybrid_cycle","stance_note","weapon_note","st_hybrid_assets","notice"};
    for (int i=0;i<5;++i) put(m,notes[i],24,300+i*22.f,592,20);
}
static void admin(menuDef_t *m) {
    for (int k=0;k<m->itemCount;++k) {
        auto *i=m->items[k];const auto r=home(i);
        if (r.y<48 || r.y>=430 || r.w>500) continue;
        LUI_Place(i,24+(r.x-74)*1.2f,84+(r.y-49)*.945f,r.w*1.2f,r.h);
    }
    put(m,"password",388,46,132,22);put(m,"logout",528,46,88,22);
    put(m,"run_status",24,108,78,22);put(m,"syntax_status",110,113,300,14);
    put(m,"back",24,446,70,24);put(m,"prev",110,446,80,24);put(m,"next",540,446,76,24);
}
static void photo(menuDef_t *m) {
    put(m,"heading",42,44,250,24);put(m,"note",42,70,262,18);
    for (int k=0;k<3;++k) {
        const float y=102+k*27;
        put(m,"label%d",k,0,42,y,110,20);put(m,"slider%d",k,0,154,y,100,22);put(m,"value%d",k,0,262,y,46,20);
    }
    put(m,"apply",42,190,112,24);put(m,"reset",162,190,110,24);
    put(m,"scene",42,226,266,21);put(m,"guides",42,249,266,21);put(m,"help",42,272,266,21);
    put(m,"freeze_note",42,304,266,18);put(m,"speed_note",42,320,266,18);put(m,"status",42,336,266,18);
    put(m,"start",42,366,128,24);put(m,"capture",180,366,128,24);
    put(m,"exit",42,398,128,24);put(m,"back",180,398,128,24);
}
// Panels over a match share one place beside the pause list, with the title
// at the top left and the way back at the bottom left.
static void panel(menuDef_t *m,const rectDef_t &r) {
    m->window.rect=r;
    for (int k=0;k<m->itemCount;++k) { const auto h=home(m->items[k]);LUI_Place(m->items[k],r.x+h.x,r.y+h.y,h.w,h.h); }
    put(m,"back",r.x+16,r.y+r.h-40,66,26);
}
// Small ones open right next to the line of the pause list they belong to.
static constexpr float popX=224;
static float beside(const char *entry,float h) {
    const auto *pause=Menus_FindByName("ingame");
    const auto *i=pause?Menu_FindItemByName(const_cast<menuDef_t*>(pause),entry):NULL;
    return Com_Clamp(62,428-h,i?i->window.rect.y-12:62);
}
static void join(menuDef_t *m) {
    int rows=0;
    const bool teams=trap->Cvar_VariableValue("ui_stJoinCanChoose")!=0;
    const float h=teams?166.f:138.f, y=beside("join",h);
    panel(m,{popX,y,200,h});
    for (const char *n:{"choose","auto","spectate"}) if (teams || Q_stricmp(n,"choose")) put(m,n,popX+12,y+38+rows++*28.f,176,27);
    put(m,"title",popX+14,y+12,170,22);
}
static void joinTeam(menuDef_t *m) {
    const float y=beside("join",274);
    panel(m,{popX,y,230,274});
    for (int i=0;i<8;++i) put(m,"team%d",i,0,popX+12,y+38+i*24.f,206,24);
}
static void bot(menuDef_t *m) {
    panel(m,{popX,62,286,184});
    int row=0;
    for (int k=0;k<m->itemCount;++k) if (LUI_Name(m->items[k]->window.name,"gametypefield")) LUI_Place(m->items[k],popX+12,102+row++*30.f,262,26);
    put(m,"ok",popX+286-12-98,62+184-40,98,26);
}
static bool voting() {
    char running[32]="";
    trap->GetConfigString(CS_VOTE_TIME,running,sizeof(running));
    return atoi(running)!=0;
}
static void castVote(menuDef_t *m) {
    // Without a vote there is nothing to answer, only the way back.
    const bool open=voting();
    const float h=open?134:104, y=beside("vote",h);
    panel(m,{popX,y,220,h});
    put(m,"yes",popX+14,y+58,open?70:0,open?26:0);put(m,"no",popX+92,y+58,open?70:0,open?26:0);
    put(m,"st_editor_cardtitle",popX+14,y+12,190,22);put(m,"st_editor_hint",popX+14,y+34,192,18);
}
static void callVote(menuDef_t *m) {
    const rectDef_t r={popX,62,334,282};
    panel(m,r);
    m->descAlignment=ITEM_ALIGN_LEFT;m->descScale=.50f;m->descX=r.x+88;m->descY=r.y+r.h-32;
    for (int k=0;k<m->itemCount;++k) {
        auto *i=m->items[k];const auto h=home(i);
        if (LUI_Name(i->window.name,"title")) LUI_Place(i,r.x+14,r.y+10,300,22),say(i,ITEM_ALIGN_LEFT,0,2,1.f);
        else if (LUI_Name(i->window.name,"error")) LUI_Place(i,r.x+88,r.y+r.h-52,r.w-98,18);
        else if (grouped(i,"grpbutton")) LUI_Place(i,r.x+8,r.y+38+(h.y-43)*.74f,92,24);
        else if (LUI_Name(i->window.name,"backdrop")) LUI_Place(i,r.x,r.y,r.w,r.h);
        else if (!LUI_Name(i->window.name,"back")) LUI_Place(i,r.x+106+(h.x-210)*.63f,r.y+38+(h.y-41)*.80f,h.w*.63f,h.h*.84f);
    }
}
// Short pause panels: a title, a line or two, a few choices and the way back,
// in a box no larger than those need.
static bool popover(menuDef_t *m) {
    static const char *const entries[][2]={{"st_pause_vote","vote"},{"st_pause_respawn","respawn"},{"st_pause_exit","exit"},
        {"st_pause_disconnect","exit"},{"st_pause_quit","exit"},{"st_pause_about","about"},{"st_pause_tools","about"},{"st_pause_pug_queue","vote"}};
    const char *entry=NULL;
    for (auto &e:entries) if (LUI_Name(m->window.name,e[0])) entry=e[1];
    if (!entry) return false;
    std::vector<itemDef_t*> lines,choices;
    float w=190;
    for (int k=0;k<m->itemCount;++k) {
        auto *i=m->items[k];
        if (!i->text || !LUI_Shown(i) || LUI_Name(i->window.name,"back")) continue;
        const bool copy=(i->window.flags&WINDOW_DECORATION)!=0;
        (copy?lines:choices).push_back(i);
        w=std::max(w,RUI_Width(i->text,i->textscale)+(copy?34:52));
    }
    const auto above=[](const itemDef_t *a,const itemDef_t *b){return home(a).y<home(b).y;};
    std::sort(lines.begin(),lines.end(),above);std::sort(choices.begin(),choices.end(),above);
    w=std::min(w,390.f);
    const float copyHeight=lines.size()>1?(lines.size()-1)*17.f+4:0;
    const float h=40+copyHeight+choices.size()*28+46, y=beside(entry,h);
    if (m->window.rect.h<470) m->window.rect={popX,y,w,h};
    put(m,"panel",popX,y,w,h);
    float at=y+13;
    for (size_t i=0;i<lines.size();++i) { LUI_Place(lines[i],popX+15,at,w-26,i?17:22);at+=i?17:26; }
    at=y+40+copyHeight;
    for (auto *i:choices) { LUI_Place(i,popX+12,at,w-24,27);at+=28; }
    put(m,"back",popX+13,y+h-38,66,26);
    return true;
}
static void arrange(menuDef_t *m) {
    const char *n=m->window.name;
    if (editor(m)) character(m);
    else if (rules(m)) ruleBook(m);
    else if (LUI_AnyName(n,{"quickgame","quickgame2"})) solo(m);
    else if (LUI_Name(n,"createserver")) host(m);
    else if (LUI_Name(n,"joinserver")) browser(m);
    else if (LUI_Name(n,"ingame_playerforce")) force(m);
    else if (LUI_Name(n,"st_handedness")) hand(m);
    else if (stances(m)) stance(m);
    else if (styles(m)) style(m);
    else if (LUI_Name(n,"st_rcon_admin")) admin(m);
    else if (LUI_Name(n,"st_photo")) photo(m);
    else if (LUI_Name(n,"quitMenu")) { put(m,"quitgame_cancel",208,252,107,28);put(m,"quitgame_yes",325,252,107,28); }
    else if (LUI_Name(n,"videowarningMenu")) { put(m,"vidwarn_no",208,252,107,28);put(m,"vidwarn_yes",325,252,107,28); }
    else if (LUI_Name(n,"demo")) { put(m,"demolist",24,88,592,344);put(m,"begin",480,446,136,24); }
    else if (LUI_Name(n,"ingame_addbot")) bot(m);
    else if (LUI_Name(n,"ingame_join")) join(m);
    else if (LUI_Name(n,"st_join_choices")) joinTeam(m);
    else if (LUI_Name(n,"ingame_vote")) castVote(m);
    else if (LUI_Name(n,"ingame_callvote")) callVote(m);
    else if (LUI_Name(n,"ingame_about")) panel(m,{24,62,592,335});
    else if (popover(m)) return;
    else if (n && !Q_stricmpn(n,"st_pause_",9) && Menu_FindItemByName(m,"panel")) if (const auto *back=Menu_FindItemByName(m,"back")) {
        const auto &r=m->window.rect;
        if (r.h<470) put(m,"back",r.x+16,r.y+r.h-40,66,26); else put(m,"back",home(back).x+2,home(back).y,66,26);
    }
}
// Old boxes, rules and captions that a refreshed page draws itself or no longer needs.
static bool hidden(const itemDef_t *i,const menuDef_t *m) {
    const char *n=i->window.name;
    if (LUI_Name(m->window.name,"videowarningMenu") && !i->action) return true;
    if (LUI_Name(n,"st_editor_hint") && LUI_Name(m->window.name,"ingame_addbot")) return true;
    if (LUI_Name(n,"st_editor_hint") && LUI_Name(m->window.name,"ingame_vote")) {
        // What the vote is about, as the server describes it.
        char subject[MAX_STRING_CHARS]="";
        trap->GetConfigString(CS_VOTE_STRING,subject,sizeof(subject));
        RUI_ButtonLabel(i->window.rect.x-1,i->window.rect.y,i->window.rect.w,18,.62f,voting()?subject:"No vote is running right now.",refresh::muted,ITEM_ALIGN_LEFT,1);
        return true;
    }
    if (LUI_Name(m->window.name,"ingame_vote") && LUI_AnyName(n,{"yes","no"}) && !voting()) return true;
    // Popovers space their choices; rules between them would only crowd the box.
    if (n && LUI_EndWith(n,"_line") && !Q_stricmpn(m->window.name,"st_pause_",9) && !LUI_Name(m->window.name,"st_pause_account")) return true;
    if (n && !Q_stricmpn(m->window.name,"st_pause_",9) && LUI_Name(n,"panel")) { const auto &r=i->window.rect;shell::dialog(r.x,r.y,r.w,r.h);return true; }
    // Beside an open panel only the main column of the pause list stays.
    if (m!=lui.top && LUI_Name(m->window.name,"ingame") && LUI_AnyName(n,{"st_music","rcon_admin","tournament","pugqueue"})) return true;
    if (!n || !(i->window.flags&WINDOW_DECORATION)) return false;
    if (!Q_stricmpn(n,"st_editor_",10) && !i->text) return true;
    if (LUI_AnyName(n,{"setup_background","character_box","move_titles_box","move_titles_outline","moveslist_title_box","warn_background","frame_pic","background_pic"})) return true;
    if (LUI_Name(n,"mappreview") && i->type!=ITEM_TYPE_OWNERDRAW && !i->window.ownerDraw) return true;
    if (LUI_AnyName(m->window.name,{"quitMenu","videowarningMenu"})) return i->text!=NULL;
    if (LUI_Name(m->window.name,"demo") && LUI_Name(n,"default_rulesheader")) return true;
    if (rules(m) && (LUI_EndWith(n,"_rulesheader") || LUI_Name(n,"rules_title"))) return true;
    if (LUI_AnyName(n,{"divider","footer"}) && !i->text) return true;
    if (LUI_Name(m->window.name,"st_handedness") && LUI_Name(n,"stage")) return true;
    if (LUI_Name(m->window.name,"st_photo") && LUI_AnyName(n,{"panel","heading"})) return true;
    if (LUI_Name(m->window.name,"st_rcon_admin") && LUI_AnyName(n,{"background","title"})) return true;
    if (styles(m) && LUI_Name(n,"caption")) return true;
    if (LUI_Name(m->window.name,"ingame_objectives") && !i->text && i->window.border && !i->window.background) return true;
    if (LUI_Name(m->window.name,"ingame_playerforce") && LUI_AnyName(n,{"forceranktitle","forceranktitle2","forcedivlight","forcedivdark","playerconfigtitle"})) return true;
    if (editor(m) && LUI_Name(n,"playerconfigtitle")) return true;
    // A dark strip across the top would only grey the title out.
    const auto &r=i->window.rect;
    if (!LUI_Full(m) || i->text || i->type!=ITEM_TYPE_TEXT && i->type!=0) return false;
    return (r.y<20 && r.w>500 && r.h<80) || (r.w>560 && r.h>380) || (r.w>400 && r.h<2.5f);
}
static void question(menuDef_t *m,const char *title,const char *body) {
    static int opened=-1000,painted=-1000;
    const int time=refresh::now();if (time<painted || time-painted>250) opened=time;painted=time;
    const float in=refresh::arrive(opened,0,220);
    refresh::fill(0,0,640,480,refresh::ink,.60f*in);
    shell::dialog(190,168,260,130,in);
    RUI_Text(208,185,.98f,title,refresh::text);
    RUI_ButtonLabel(207,211,230,22,.64f,body,refresh::muted,ITEM_ALIGN_LEFT,1);
}
// Pages with a title of their own. True when it has been drawn.
static bool heading(menuDef_t *m) {
    const char *n=m->window.name;
    if (LUI_Name(n,"quitMenu")) { question(m,"Exit Saber Trials?","You will return to your desktop.");return true; }
    if (LUI_Name(n,"videowarningMenu")) { question(m,"Keep these changes?","Your new video settings are not applied yet.");return true; }
    if (editor(m)) {
        shell::header("Custom Character","Profile / Appearance");
        refresh::image("hologram",388,48,240,376,refresh::cyan,.20f);
        return true;
    }
    if (LUI_Name(n,"st_handedness")) {
        shell::header("Dominant hand","Saber workbench");
        refresh::image("hologram",330,48,226,376,refresh::cyan,.20f);
        return true;
    }
    if (stances(m)) {
        shell::header("Stances","Saber workbench");
        refresh::image("hologram",346,48,214,356,refresh::cyan,.20f);
        return true;
    }
    if (styles(m)) { shell::header("Combat styles","Saber workbench");return true; }
    if (LUI_Name(n,"st_rcon_admin")) { shell::header("Server admin","Paused");return true; }
    if (LUI_Name(n,"st_photo")) {
        shell::dialog(28,28,294,410);
        RUI_Text(42,44,1.02f,"Photo mode",refresh::text);
        return true;
    }
    if (LUI_Name(n,"ingame_playerforce")) {
        shell::header("Force training",lui.connected?"Paused":"Profile");
        for (int k=0;k<m->itemCount;++k) {
            const auto *i=m->items[k];if (i->window.ownerDraw!=UI_FORCE_RANK_LEVITATION || i->text) continue;
            for (int rank=1;rank<=3;++rank) {
                const char label[2]={char('0'+rank),0};const float cx=i->window.rect.x+i->textalignx+8+(rank-1)*20;
                RUI_Text(cx-RUI_Width(label,.62f)/2,88,.62f,label,refresh::muted);
            }
        }
        RUI_Text(276,88,.62f,"Power",refresh::muted);
        refresh::image("hologram",468,58,156,356,refresh::cyan,.20f);
        ST_ProfileStageOpen(456,84,180,336);
        return true;
    }
    if (rules(m) && !LUI_Name(n,"rulesMenu")) {
        const char *names[][2]={{"rulesMenu_games","Game types"},{"rulesMenu_force","Force powers"},{"rulesMenu_weapons","Weapons"},{"rulesMenu_items","Items"},{"rulesMenu_moves","Moves"}};
        for (auto &page:names) if (LUI_Name(n,page[0])) {
            shell::header(page[1],"Game rules");
            if (!LUI_Name(n,"rulesMenu_moves")) shell::card(208,84,408,350,.50f);
            return true;
        }
    }
    return false;
}

// Names of groups inside a page: small, lit and at the left edge.
static bool section(const itemDef_t *i,const menuDef_t *m) {
    if (LUI_AnyName(m->window.name,{"quickgame","quickgame2","createserver"})) return LUI_AnyName(i->window.name,{"rules_title","end_game_title","bots_title"}) || (LUI_Name(m->window.name,"quickgame") && LUI_Name(i->window.name,"create_title"));
    if (stances(m)) return LUI_Name(i->window.name,"caption");
    if (editor(m)) return LUI_AnyName(i->window.name,{"species","color","appear"});
    if (LUI_Name(m->window.name,"rulesMenu_moves")) return LUI_AnyName(i->window.name,{"move_titles_title","moveslist_title"});
    return LUI_Name(m->window.name,"ingame_playerforce") && LUI_Name(i->window.name,"fcflist");
}
static void sectionText(const itemDef_t *i,const char *text) {
    const auto &r=i->window.rect;
    LUI_Fit(r.x+1,r.y+(r.h-11)/2,r.w-2,.64f,shell::calm(text).c_str(),refresh::cyan);
}

// Settings on these pages read as rows: the name at the left edge, its value
// at the right one and a hairline under both.
static bool row(const itemDef_t *i) {
    const auto *m=(const menuDef_t*)i->parent;
    if (themeClassic || !i->text || !*i->text || i->window.rect.w<90 || i->window.rect.h<14 || i->window.rect.h>36) return false;
    if (!LUI_AnyName(m->window.name,{"quickgame","quickgame2","createserver","st_quickmatch","ingame_addbot","ingame_playerforce","st_handedness","st_stances_main","st_stances_game","st_hybrid_main","st_hybrid_game","st_photo"})) return false;
    if (i->type==ITEM_TYPE_MODEL) return false;
    if (LUI_AnyName(i->window.name,{"solo_gametypefield","gametypefield","difficulty_button","difficultyfield","siderank","setside"})) return true;
    if (i->type==ITEM_TYPE_OWNERDRAW) return LUI_Name(i->window.name,"normal");
    return LUI_Value(i) && i->type!=ITEM_TYPE_BIND;
}
static void rowBack(const itemDef_t *i) {
    const auto &r=i->window.rect;
    const float lit=refresh::ease(refresh::key(r.x,r.y,31),LUI_Focus(i));
    refresh::fill(r.x,r.y+r.h-.5f,r.w,.5f,refresh::cyan,.16f);
    refresh::image("plate",r.x,r.y,r.w,r.h,refresh::cyan,.34f*lit);
    refresh::blade(r.x+2,r.y+r.h-.8f,r.w-8,refresh::cyan,lit,1,1.2f);
}
static float rowScale(const itemDef_t *i) { return std::min(.68f,i->window.rect.h/27); }
static float valueWidth(const itemDef_t *i) {
    const float w=i->window.rect.w;
    if (i->type==ITEM_TYPE_NUMERICFIELD) return 46;
    if (i->type==ITEM_TYPE_EDITFIELD) return LUI_Name(i->cvar,"sv_hostname")||LUI_Name(i->cvar,"ui_SaveFCF")?w*.66f:46;
    return w*.52f;
}
static bool rowText(itemDef_t *i,float x,const char *text,const float *color) {
    const auto &r=i->window.rect;const bool label=std::abs(x-i->textRect.x)<1;
    const bool enabled=color[0]>.4f || color[1]>.4f;
    const float lit=refresh::ease(refresh::key(r.x,r.y,32),LUI_Focus(i));
    vec4_t c;shell::mix(refresh::muted,refresh::text,label?lit:.85f+.15f*lit,c,enabled?1:.45f);
    if (label) {
        std::string name=shell::calm(text);
        while (!name.empty() && (name.back()==':' || name.back()==' ')) name.pop_back();
        LUI_Fit(r.x+5,r.y+(r.h-17*rowScale(i))/2,r.w-valueWidth(i)-10,rowScale(i),name.c_str(),c);
        return true;
    }
    if (i->type==ITEM_TYPE_EDITFIELD || i->type==ITEM_TYPE_NUMERICFIELD) return true;
    if (i->type==ITEM_TYPE_YESNO) {
        bool on=i->cvar && trap->Cvar_VariableValue(i->cvar)!=0;
        if (i->invertYesNo) on=!on;
        shell::toggle(r.x+r.w-31,r.y+(r.h-9)/2,on,LUI_Focus(i));
        return true;
    }
    const float width=std::min(valueWidth(i),RUI_Width(text,rowScale(i)));
    LUI_Fit(r.x+r.w-5-width,r.y+(r.h-17*rowScale(i))/2,width+1,rowScale(i),text,c);
    return true;
}
static rectDef_t rowField(const itemDef_t *i) {
    const auto &r=i->window.rect;const float w=valueWidth(i);
    return {r.x+r.w-w-3,r.y+1,w,r.h-2.5f};
}
// A selector without a caption: its value between two arrows.
static bool selector(const itemDef_t *i) { return !themeClassic && LUI_AnyName(i->window.name,{"speciesbut","move_titles"}); }
static void selectorText(const itemDef_t *i,const char *text) {
    const auto &r=i->window.rect;const float lit=refresh::ease(refresh::key(r.x,r.y,33),LUI_Focus(i));
    vec4_t c;shell::mix(refresh::muted,refresh::cyan,lit,c);
    const std::string name=shell::calm(text);
    refresh::button(r.x,r.y,r.w,r.h,lit);
    RUI_ButtonLabel(r.x,r.y,22,r.h,.74f,"<",c);RUI_ButtonLabel(r.x+r.w-22,r.y,22,r.h,.74f,">",c);
    SCUI_Centered(r.x+22,r.y,r.w-44,r.h,.74f,name.c_str(),refresh::text);
}
}
void ST_ForgetPlaces() { places::homes.clear(); }
qboolean ST_SliderPaint(const itemDef_t *item,float x,float y,float thumb) {
    if (themeClassic) return qfalse;
    shell::track(x,y+8,SLIDER_WIDTH,Com_Clamp(0,1,(thumb-x)/SLIDER_WIDTH),LUI_Focus(item));
    return qtrue;
}
