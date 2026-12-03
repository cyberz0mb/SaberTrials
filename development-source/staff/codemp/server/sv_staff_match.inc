// The authority has already verified the signature, connection and enrollment.
static bool MatchInteger(const std::string& s, int maximum, int& n) {
    n = 0;
    if (s.empty() || s.size() > 6) return false;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        n = n * 10 + c - '0';
    }
    return n <= maximum;
}

static bool MapId(const std::string& id) {
    if (id.empty() || id.size() + 9 >= MAX_QPATH || id.front() == '/' || id.back() == '/' ||
        id.find("..") != std::string::npos || id.find("//") != std::string::npos) return false;
    for (unsigned char c : id) {
        if (!(isalnum(c) || c == '/' || c == '_' || c == '-' || c == '.' || c == ' ')) return false;
    }
    return true;
}

static std::vector<std::string> InstalledMaps() {
    std::vector<std::string> maps;
    // Packed entries are game-relative. Loose results are relative to maps/.
    int count = 0;
    char filter[] = "*.bsp";
    char** files = FS_ListFilteredFiles("maps", ".bsp", filter, &count);
    for (int i = 0; i < count; ++i) {
        std::string name = files[i];
        std::replace(name.begin(), name.end(), '\\', '/');
        if (!name.empty() && name.front() == '/') name.erase(0, 1);
        if (!Q_stricmpn(name.c_str(),"maps/",5)) name.erase(0,5);
        if (name.size() < 5 || Q_stricmp(name.c_str()+name.size()-4,".bsp")) continue;
        name.resize(name.size()-4);
        if (MapId(name) && FS_ReadFile(("maps/"+name+".bsp").c_str(),NULL)>0) maps.push_back(name);
    }
    FS_FreeFileList(files);
    std::sort(maps.begin(),maps.end(),[](const std::string& a,const std::string& b){return Q_stricmp(a.c_str(),b.c_str())<0;});
    maps.erase(std::unique(maps.begin(),maps.end(),[](const std::string& a,const std::string& b){return !Q_stricmp(a.c_str(),b.c_str());}),maps.end());
    return maps;
}

static std::string ManageMatch(const STVerifiedAction& action, bool& ok) {
    if (action.role < (int)st::Role::Moderator) return "Moderator access required";
    const std::string op=action.args[0], value=action.argc==2?action.args[1]:"";
    if (op=="maps" || op=="map") {
        auto maps=InstalledMaps();
        if (op=="maps") {
            int page;
            if (!MatchInteger(value,65535,page)) return "Invalid page";
            const int pages=std::max(1,((int)maps.size()+3)/4);
            page=std::min(page,pages-1);
            std::string reply=std::to_string(page)+"|"+std::to_string(pages);
            for (int i=page*4;i<(int)maps.size() && i<page*4+4;++i) reply+="|"+maps[i];
            ok=true;
            return reply;
        }
        auto it=std::find_if(maps.begin(),maps.end(),[&](const std::string& map){return !Q_stricmp(map.c_str(),value.c_str());});
        if (it==maps.end()) return "That map is unavailable on this server";
        Cbuf_AddText(va("map \"%s\"\n",it->c_str()));
    } else if (op=="mode") {
        // These are the named modes supported by ST_ParseGametype.
        static const char* modes[]={"ffa","duel","powerduel","tffa","ctf","siege","pug","ladder","tournament"};
        if (std::find(std::begin(modes),std::end(modes),value)==std::end(modes)) return "Unknown game type";
        Cvar_Set("st_tournamentMode",value=="tournament"?"1":"0");
        Cbuf_AddText(va("st_gametype %s\nst_applyrules\n",value=="tournament"?"duel":value.c_str()));
    } else if (op=="fraglimit" || op=="timelimit") {
        int n;
        if (!MatchInteger(value,op=="fraglimit"?999:1440,n)) return "Limit outside allowed range";
        Cvar_Set(op.c_str(),std::to_string(n).c_str());
    } else if (op=="announce") {
        if (value.empty() || value.size()>160 || value.find_first_of("\"\\")!=std::string::npos || value.find("@@@")!=std::string::npos)
            return "Use 1-160 characters without quotes, backslashes or localization markers";
        SV_SendServerCommand(NULL,"cp \"%s\"",value.c_str());
    } else if (op=="restart") {
        Cbuf_AddText("map_restart 0\n");
    } else return "Unknown staff action";
    ok=true;
    return "Accepted: "+op+(value.empty()?"":" "+value);
}
