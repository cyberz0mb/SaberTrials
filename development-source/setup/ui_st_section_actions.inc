namespace setupNav {
static std::string weatherSelection,weatherTicket,weatherRowIds[MAX_CLIENTS];
static int weatherPage;
constexpr int weatherPlayerButton=4180, weatherPerPage=4;
static bool weatherId(const std::string &s) {
    return !s.empty() && s!="0" && s.size()<=12 && s.find_first_not_of("0123456789abcdef")==std::string::npos;
}
static bool click(const stcHit_t &h) {
    if (h.id==4159) { trap->Cmd_ExecuteText(EXEC_NOW,"st_sharedWeather hide"); return true; }
    if (h.id>=weatherPlayerButton && h.id<weatherPlayerButton+MAX_CLIENTS) {
        weatherSelection=weatherRowIds[h.id-weatherPlayerButton]; return true;
    }
    if (h.id>=4150 && h.id<=4158) {
        if (h.id==4155) trap->Cmd_ExecuteText(EXEC_APPEND,"st_effectBenchmark\n");
        else if (h.id==4156) trap->Cmd_ExecuteText(EXEC_NOW,"st_sharedWeather find");
        else if (h.id>=4157) weatherPage+=h.id==4157?-1:1;
        else if (h.id==4154) trap->Cmd_ExecuteText(EXEC_NOW,"st_sharedWeather leave");
        else if (h.id<4152 && weatherId(weatherSelection))
            trap->Cmd_ExecuteText(EXEC_NOW,va("st_sharedWeather %s @%s",h.id==4150?"request":"invite",weatherSelection.c_str()));
        else if (h.id>=4152 && weatherId(weatherTicket))
            trap->Cmd_ExecuteText(EXEC_NOW,va("st_sharedWeather %s %s",h.id==4152?"accept":"decline",weatherTicket.c_str()));
        return true;
    }
    if (h.id>=lightingGroupButton && h.id<lightingGroupButton+groupCount()) {
        selectGroup(h.id-lightingGroupButton);
        return true;
    }
    if (h.id==lightingAutoButton || h.id==lightingManualButton) {
        const char *value=h.id==lightingAutoButton ? "1" : "0";
        if (strcmp(SSUI_Call(101,h.a).text,value))
            SSUI_Status(SSUI_Call(102,h.a,0,0,ssSettings[h.a].name,value));
        return true;
    }
    if (h.id>=sectionButton && h.id<sectionButton+PageCount) {
        select(static_cast<Page>(h.a)); return true;
    }
    if (h.id>=rendererButton && h.id<rendererButton+rendererCount()) {
        const char *backend=renderers[h.id-rendererButton].value;
        if (strcmp(backend,renderer)) {
            SSUI_Status(SSUI_Call(102,index("cl_renderer"),0,0,"cl_renderer",backend));
            refreshRenderer();
            // A backend may have no World & weather page.
            bool any=false;
            for (int i=0;i<SS_COUNT && !any;++i) any=page(ssSettings[i])==current() && visible(i);
            select(any?current():Display);
            Q_strncpyz(ssui.status,activeRenderer()?"":"Apply to switch renderer.",sizeof(ssui.status));
            changedAt=uiInfo.uiDC.realTime;
        }
        return true;
    }
    if (h.id==tailButton || h.id==clothButton) {
        auto state=SSUI_Call(101,h.a);
        if (state.c) SSUI_Status(state);
        else {
            const int mask=(int)state.number ^ (h.id==tailButton?1:2);
            SSUI_Status(SSUI_Call(102,h.a,0,0,ssSettings[h.a].name,va("%d",mask)));
        }
        return true;
    }
    return false;
}
static void keyboardDone(const char *text) {
    if (!text) {ssui.field=0;return;}
    Q_strncpyz(ssui.edit,text,sizeof(ssui.edit));ssui.caret=strlen(ssui.edit);
    if (ssui.field==2) ssui.scroll=0;
    SSUI_Commit();
}
static void openKeyboard() {
    if (ssui.mouseActivation || !setupPreview::padFocus || !ssui.field) return;
    const char *title=ssui.field==2?"Search settings":ssui.field==3?"Saved Configs":label(ssSettings[ssui.setting]);
    SPN_OpenField(ssui.edit,keyboardDone,title,ssui.field==2?79:ssui.field==3?40:31,true);
}
}
