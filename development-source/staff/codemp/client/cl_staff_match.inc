static const char* MatchModes[]={"ffa","duel","powerduel","tffa","ctf","siege","pug","ladder","tournament"};
static const char* MatchLabels[]={"Free For All","Duel","Power Duel","Team Free For All","Capture the Flag","Siege","PUG","Ladder","Tournament"};
static int matchPage=0,matchPages=0;
static std::vector<std::string> matchRows;
static std::string matchMap;
static std::string MatchLabel(const std::string& s,size_t width) {
    return s.size()<=width?s:s.substr(0,width-3)+"...";
}

static void MatchStatus(const std::string& s) { Cvar_Set("ui_stMatchStatus",MatchLabel(s,55).c_str()); }
static void MatchSend(const std::string& op,const std::string& value="") {
    if(!active || !wire.empty()) {
        MatchStatus(active?"Waiting for the current request":"Sign in with staff login");
        Com_Printf("Staff: %s\n",Cvar_VariableString("ui_stMatchStatus")); return;
    }
    st::Request req;
    req.command=ST_CMD_MATCH;
    req.args.push_back(op);
    if(op!="restart") req.args.push_back(value);
    if(op!="restart" && (value.empty() || value.size()>=ST_STAFF_ARG_SIZE)) {
        MatchStatus("Enter a value within the field limit"); return;
    }
    MatchStatus("Waiting for server");
    Request(req);
}
static void MatchClearRows() {
    matchRows.clear();
    for(int i=0;i<4;++i) {
        Cvar_Set(va("ui_stMatchRow%d",i),"");
        Cvar_SetValue(va("ui_stMatchHas%d",i),0);
    }
    Cvar_SetValue("ui_stMatchPrev",0);
    Cvar_SetValue("ui_stMatchNext",0);
}
static void MatchReadPage(int page) {
    if(!wire.empty()) return;
    MatchClearRows();
    MatchSend("maps",std::to_string(page));
}
static void MatchReply(bool ok,const std::string& msg) {
    if(!ok || pending.args[0]!="maps") {
        MatchStatus(msg); Com_Printf("Staff: %s\n",msg.c_str()); return;
    }
    std::istringstream in(msg);
    std::string field;
    if(!std::getline(in,field,'|'))return;
    matchPage=atoi(field.c_str());
    if(!std::getline(in,field,'|'))return;
    matchPages=atoi(field.c_str());
    MatchClearRows();
    while(matchRows.size()<4 && std::getline(in,field,'|')) {
        int index=(int)matchRows.size(); matchRows.push_back(field);
        Cvar_Set(va("ui_stMatchRow%d",index),MatchLabel(field,29).c_str());
        Cvar_SetValue(va("ui_stMatchHas%d",index),1);
    }
    Cvar_SetValue("ui_stMatchPrev",matchPage>0);
    Cvar_SetValue("ui_stMatchNext",matchPage+1<matchPages);
    MatchStatus(matchRows.empty()?"No maps reported":va("Server maps  %d / %d",matchPage+1,matchPages));
}
static void CL_MatchCommand() {
    std::string command=Cmd_Argv(0),op=Cmd_Argv(1);
    if(!active || cls.state!=CA_ACTIVE || clc.demoplaying) {
        MatchStatus("Requires staff login on this server");
        Com_Printf("Staff: sign in on this server with staff login.\n"); return;
    }
    if(command=="st_staffmenu") {
        const char* info=cl.gameState.stringData+cl.gameState.stringOffsets[CS_SERVERINFO];
        matchMap.clear();Cvar_Set("ui_stMatchMap","Select server map");
        Cvar_Set("ui_stMatchMode","Select game type");
        Cvar_Set("ui_stMatchModeId","");
        Cvar_Set("ui_stMatchFrag",Info_ValueForKey(info,"fraglimit"));
        Cvar_Set("ui_stMatchTime",Info_ValueForKey(info,"timelimit"));
        Cvar_Set("ui_stMatchMessage","");
        MatchClearRows();matchPage=matchPages=0;
        MatchStatus("Signed in to Server Management");
        Cbuf_AddText("ui_openmenu st_staff_match\n");return;
    }
    if(command=="st_staffui") {
        const int i=atoi(Cmd_Argv(2));
        if(op=="maps") MatchReadPage(0);
        else if(op=="next" && matchPage+1<matchPages) MatchReadPage(matchPage+1);
        else if(op=="prev" && matchPage>0) MatchReadPage(matchPage-1);
        else if(op=="pick" && i>=0 && i<(int)matchRows.size()) { matchMap=matchRows[i]; Cvar_Set("ui_stMatchMap",MatchLabel(matchMap,24).c_str()); }
        else if(op=="mode" && i>=0 && i<(int)(sizeof(MatchModes)/sizeof(MatchModes[0]))) {
            Cvar_Set("ui_stMatchModeId",MatchModes[i]); Cvar_Set("ui_stMatchMode",MatchLabels[i]);
        } else if(op=="apply") {
            std::string key=Cmd_Argv(2);
            if(key=="map" && matchMap.empty()) MatchStatus("Select a map first");
            else if(key=="map") MatchSend(key,matchMap);
            else if(key=="mode") MatchSend(key,Cvar_VariableString("ui_stMatchModeId"));
            else if(key=="fraglimit") MatchSend(key,Cvar_VariableString("ui_stMatchFrag"));
            else if(key=="timelimit") MatchSend(key,Cvar_VariableString("ui_stMatchTime"));
            else if(key=="announce") MatchSend(key,Cvar_VariableString("ui_stMatchMessage"));
            else if(key=="restart") MatchSend(key);
        }
        return;
    }
    op=command.substr(3);
    if(op=="restart" && Cmd_Argc()==1) { MatchSend(op); return; }
    if(op!="restart" && Cmd_Argc()>=2 && (op=="announce" || Cmd_Argc()==2)) {
        std::string value=Cmd_Argv(1);
        for(int i=2;i<Cmd_Argc();++i) {value+=' ';value+=Cmd_Argv(i);}
        MatchSend(op,value);return;
    }
    Com_Printf("Usage: %s%s\n",command.c_str(),op=="restart"?"":" <value>");
}
