// Team ordinals on the wire skip the spectator slot. Read this server's roster
// each time, including when dispatching a selection after a Profile edit.
static int ST_JoinGameType() {
    char info[MAX_INFO_STRING]={};
    trap->GetConfigString(CS_SERVERINFO,info,sizeof(info));
    return atoi(Info_ValueForKey(info,"g_gametype"));
}
static int ST_JoinCount() {
    const int game=ST_JoinGameType();
    if(game==GT_POWERDUEL) return 2;
    if(game<GT_TEAM) return 0;
    if(game!=GT_TEAM) return 2;
    char roster[MAX_STRING_CHARS]={};
    trap->GetConfigString(CS_TFFA_TEAMS,roster,sizeof(roster));
    const char* p=roster;
    int count=atoi(COM_Parse(&p));
    if(count<2 || count>ST_TFFA_MAX_TEAMS) return 2;
    for(int i=0;i<count;++i) if(!*COM_Parse(&p)) return 2;
    return count;
}
static const char* ST_JoinLabel(int slot) {
    if(ST_JoinGameType()==GT_POWERDUEL)return slot==0?"Single":"Double";
    return ST_TffaName(ST_TffaTeamAt(slot));
}
static void ST_JoinInit() {
    int count=ST_JoinCount();
    trap->Cvar_SetValue("ui_stJoinCount",count);
    trap->Cvar_SetValue("ui_stJoinCanChoose",count>0);
    for(int i=0;i<ST_TFFA_MAX_TEAMS;++i) {
        trap->Cvar_SetValue(va("ui_stJoinHas%d",i),i<count);
        trap->Cvar_Set(va("ui_stJoinName%d",i),i<count?ST_JoinLabel(i):"");
    }
}
static bool ST_JoinExecute(int slot) {
    // -2 = spectate; -1 = auto.
    if(slot < -2 || slot>=ST_JoinCount())return false;
    const char* choice=slot==-2?"s":slot==-1?"free":ST_JoinLabel(slot);
    if(ST_JoinGameType()==GT_POWERDUEL) {
        if(slot==-2)choice="free";
        else if(slot==-1) {
            int lone=0,pair=0;
            for(int i=0;i<MAX_CLIENTS;++i) {
                char player[MAX_INFO_STRING]={};
                trap->GetConfigString(CS_PLAYERS+i,player,sizeof(player));
                int role=atoi(Info_ValueForKey(player,"dt"));
                if(role==DUELTEAM_LONE)++lone;
                if(role==DUELTEAM_DOUBLE)++pair;
            }
            choice=lone*2<=pair?"single":"double";
        }
        trap->Cmd_ExecuteText(EXEC_APPEND,va("cmd duelteam %s\n",choice));
    } else trap->Cmd_ExecuteText(EXEC_APPEND,va("cmd team %s\n",choice));
    return true;
}
static bool ST_JoinScript(const char* name) {
    if(!Q_stricmp(name,"stJoinInit")) {ST_JoinInit();return true;}
    int slot;
    if(!Q_stricmp(name,"stJoinAuto"))slot=-1;
    else if(!Q_stricmp(name,"stJoinSpectate"))slot=-2;
    else if(!Q_stricmpn(name,"stJoin",6) && strlen(name)==7 && name[6]>='0' && name[6]<='7')slot=name[6]-'0';
    else return false;
    if(ST_JoinExecute(slot)) {
        trap->Key_SetCatcher(trap->Key_GetCatcher() & ~KEYCATCH_UI);
        trap->Key_ClearStates();trap->Cvar_Set("cl_paused","0");Menus_CloseAll();
    } else ST_JoinInit();
    return true;
}
