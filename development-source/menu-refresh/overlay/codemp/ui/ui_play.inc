/* Existing native item actions still own entry to each game mode. */
namespace playMenu {
struct Entry {const char *id,*title,*icon;int x,y,w,h;};
static const Entry entries[]={
    {"joinserver_button","Find a server","join",57,111,258,36},
    {"matchmaking_button","Quick Match","play",325,111,258,36},
    {"startserver_button","Host a match","settings",57,152,258,36},
    {"quickserver_button","Solo match","play",325,152,258,36},
    {"ranked","Ranked Play","rank",57,235,258,36},
    {"tournament","Tournament","trophy",325,235,258,36},
    {"playdemo_button","Recordings","camera",57,318,258,36},
    {"rules_button","Game rules","info",325,318,258,36},
    {"back","Main menu","",57,393,128,32}
};
// The namespaced browser still expects a parent behind its popup. Play
// closes before opening either child, so both exits must explicitly reopen it.
// Bind after parsing so packaged and embedded menu copies behave identically.
static void bindReturns(){
    if(ST_ClassicLayout())return;
    auto *play=Menus_FindByName("multiplayermenu");
    if(!play)return;
    if(Menu_FindItemByName(play,"matchmaking_button")){
        if(auto *quick=Menus_FindByName("st_quickmatch")){
            quick->onESC="close st_quickmatch ; open multiplayermenu ;";
            if(auto *back=Menu_FindItemByName(quick,"cancel"))back->action=quick->onESC;
        }
    }
    if(Menu_FindItemByName(play,"rules_button")){
        if(auto *rules=Menus_FindByName("rulesMenu")){
            rules->onESC="play \"sound/interface/esc.wav\" ; close rulesMenu ; open multiplayermenu ;";
            if(auto *back=Menu_FindItemByName(rules,"backbutton")){
                back->action=rules->onESC;
                back->descText=nullptr; // The retail hint still says Main Menu.
            }
        }
    }
}
// Old browser packages can out-prioritize the updated menu on disk. Keep
// the popup itself, and remove its duplicate entry only if Play owns it.
static void refreshMatchMenus(menuDef_t *m){
    const char *name=m->window.name;
    if(!name)return;
    if(!Q_stricmp(name,"joinserver")){
        auto *duplicate=Menu_FindItemByName(m,"quickMatch_button");
        auto *play=Menus_FindByName("multiplayermenu");
        if(duplicate && play && Menu_FindItemByName(play,"matchmaking_button"))
            duplicate->window.flags &= ~(WINDOW_VISIBLE|WINDOW_HASFOCUS|WINDOW_MOUSEOVER);
        return;
    }
    if(Q_stricmp(name,"st_main_ranked") && Q_stricmp(name,"st_ranked_duel") &&
       Q_stricmp(name,"st_ranked_teams"))return;
    // These legacy labels predate account support. Signing in is separate
    // from a server reporting results or a ladder returning standings.
    const bool signedIn=trap->Cvar_VariableValue("ui_stAccountSignedIn")!=0;
    const int rank=(int)trap->Cvar_VariableValue("ui_stGlobalRank");
    static char status[80];
    if(signedIn && rank>0)Com_sprintf(status,sizeof(status),"Signed in  /  Global rank #%d",rank);
    else Q_strncpyz(status,signedIn?"Signed in":"Sign in from the main menu",sizeof(status));
    auto label=[m](const char *id,const char *text){
        auto *item=Menu_FindItemByName(m,id);
        if(!item || item->type!=ITEM_TYPE_TEXT || item->cvar)return;
        item->text=text;
        item->textRect.w=0;
    };
    label("offline",status);
    label("account","Finished ladder matches earn points toward Global Rank.");
    label("reason","This screen has no live ladder results to display.");
    label("note","Ladder ratings and Global Rank are tracked separately.");
}
// Two rows of large choices. The first is the one most players want.
static void modern(menuDef_t *m){
    static const char *const about[]={"Browse and join a match","Find a fair match for you",
        "Set the map, rules and bots","Practice against bots offline","Climb the ladders",
        "Enter a bracket with friends","Watch your saved matches","Modes, powers and moves"};
    static int opened=-1000,painted=-1000;const int time=refresh::now();
    if(time<painted||time-painted>250)opened=time;painted=time;
    shell::page("Play");
    const float w=139.f,gap=12.f;
    for(int i=0;i<(int)ARRAY_LEN(entries);++i){
        const auto &e=entries[i];auto *item=Menu_FindItemByName(m,e.id);
        const char *icon=i==3?"player":e.icon;
        const bool back=!*e.icon,focus=(item->window.flags&WINDOW_HASFOCUS)!=0;
        const rectDef_t r=back?rectDef_t{24,446,96,24}:rectDef_t{24+i%4*(w+gap),i<4?92.f:264.f,w,160};
        item->window.rect=item->window.rectClient=r;
        if(back){shell::button(r,e.title,focus);continue;}
        const float in=refresh::arrive(opened,i,260,30);if(in<=0)continue;
        shell::tile(r.x,r.y+10*(1-in),r.w,r.h,e.title,about[i],icon,focus,i?refresh::cyan:refresh::gold);
    }
}
static bool paint(){
    menuDef_t *m=Menu_GetFocused();
    if(m)refreshMatchMenus(m);
    if(!m||Q_stricmp(m->window.name,"multiplayermenu")||ST_ClassicLayout())return false;
    for(const auto &e:entries)if(!Menu_FindItemByName(m,e.id))return false;
    if(!themeClassic){modern(m);return true;}
    const vec4_t glass={.007f,.026f,.04f,.72f};
    SMUI_Image("ui/assets/sabertrials/arena.tga",0,0,640,480);UI_FillRect(0,0,640,480,glass);
    SMUI_Image(ST_BRAND_FRAME,0,0,640,480);
    identityMenu::label(57,34,132,28,"SABER TRIALS",smWhite,.84f);
    identityMenu::label(203,24,380,45,"Play",smWhite,1.43f);identityMenu::line(57,68,526);
    identityMenu::label(57,84,526,20,"Match",smCyan,.75f);
    identityMenu::label(57,208,526,20,"Competition",smCyan,.75f);
    identityMenu::label(57,291,526,20,"Match library",smCyan,.75f);
    for(const auto &e:entries){
        itemDef_t *item=Menu_FindItemByName(m,e.id);
        item->window.rect.x=item->window.rectClient.x=e.x;item->window.rect.y=item->window.rectClient.y=e.y;
        item->window.rect.w=item->window.rectClient.w=e.w;item->window.rect.h=item->window.rectClient.h=e.h;
        const bool focus=(item->window.flags&WINDOW_HASFOCUS)!=0;
        RUI_Control(e.x,e.y,e.w,e.h,"button",false,focus);
        if(*e.icon)SMUI_Icon(va("ui/assets/sabertrials/%s",e.icon),e.x+22,e.y+(e.h-17)/2.f,17,focus?smGold:smCyan);
        RUI_ButtonLabel(e.x+(*e.icon?38:0),e.y,e.w-(*e.icon?43:0),e.h,.83f,e.title,focus?smGold:smWhite,*e.icon?ITEM_ALIGN_LEFT:ITEM_ALIGN_CENTER);
    }
    if(RUI_Motion())SMUI_Beam(smOuter,stmain::phase(uiInfo.uiDC.realTime,true,9500),24,7,smCyan);
    return true;
}
}
