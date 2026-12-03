// Read-only discovery. The catalog deliberately stores metadata, never live values.
extern char *Cmd_DescriptionString(const char *);
namespace commandFinder {
struct Entry { std::string command, label, group, help, usage, terms; };
static std::map<std::string,Entry> catalog;
static std::vector<const Entry*> matches;

static void add(const char *command,const char *label,const char *group,const char *help,const char *usage="") {
    if (!command || !*command) return;
    const auto key=stc::lower(command);
    catalog.emplace(key,Entry{command,label,group,help?help:"",usage,
        stc::lower(std::string(command)+" "+label+" "+group+" "+(help?help:"")+" "+usage)});
}
static void registered(const char *name) {
    add(name,name,"Command",Cmd_DescriptionString(name));
}
static void refresh() {
    matches.clear();
    catalog.clear();
    struct Guide { const char *command,*label,*group,*help,*usage; };
    static const Guide guide[]={
        {"ignore","Ignore player chat","Communication","Mute or unmute a player by name or slot. Use ignore all to mute everyone.","ignore <player name or slot>"},
        {"pug join","Join PUG queue","Match","Enter the pickup game queue on a PUG server.","pug join"},
        {"pug leave","Leave PUG queue","Match","Leave the pickup game queue.","pug leave"},
        {"pug status","PUG queue status","Match","Show the current pickup game queue.","pug status"},
        {"tournament join","Join tournament","Match","Register while tournament registration is open.","tournament join"},
        {"st_map","Switch map","Staff","Authenticated staff can change the map on a Saber Trials server.","st_map <map>"},
        {"st_mode","Switch game type","Staff","Choose a mode such as TFFA, Ladder, PUG or Tournament.","st_mode <mode>"},
        {"st_announce","Server announcement","Staff","Authenticated staff can announce a message in the match.","st_announce <message>"},
        {"st_fraglimit","Set frag limit","Staff","Change the match kill limit.","st_fraglimit <0-999>"},
        {"st_timelimit","Set time limit","Staff","Change the match length in minutes.","st_timelimit <0-1440>"},
        {"st_restart","Restart map","Staff","Restart the current match. Requires a staff role.","st_restart"},
        {"st_emote","Play emote","Emotes","Play an installed emote by its ID.","st_emote <id>"},
        {"st_find","Search commands and settings","Interface","Find settings and commands by name or description in the console.","st_find <words>"}
    };
    for(const auto &g:guide)add(g.command,g.label,g.group,g.help,g.usage);
    for(const auto &s:ssSettings){
        std::string usage=std::string(s.name)+" <value>";
        add(s.name,s.label,s.group,s.help,*s.choices ? s.choices : usage.c_str());
    }
    for(const auto &s:stcSettings)add(s.name,s.name,s.group,s.help);
    for(const auto &a:stcActions)add(a.command,a.label,a.group,a.help);
    Cmd_CommandCompletion(registered);
    for(auto v=cvar_vars;v;v=v->next) {
        if(v->flags&(CVAR_INTERNAL|CVAR_USER_CREATED|CVAR_SERVER_CREATED))continue;
        add(v->name,v->name,"Setting",v->description);
    }
}
static void filter(std::string query) {
    query=stc::lower(query);
    std::vector<std::string> words;
    for(size_t at=0; (at=query.find_first_not_of(" \t",at))!=std::string::npos;) {
        size_t end=query.find_first_of(" \t",at);
        auto word=query.substr(at,end-at);
        if(words.empty() && word.size()>1 && (word[0]=='/' || word[0]=='\\'))word.erase(0,1);
        words.push_back(word);
        if(end==std::string::npos)break;
        at=end;
    }
    std::vector<std::pair<int,const Entry*>> ranked;
    for(const auto &pair:catalog) {
        const auto &e=pair.second;
        int rank=e.group=="Command" || e.group=="Setting" ? 12 : 0;
        bool hit=true;
        const auto label=stc::lower(e.label);
        for(const auto &w:words) {
            if(e.terms.find(w)==std::string::npos){hit=false;break;}
            if(pair.first==w || label==w)rank-=16;
            else if(pair.first.find(w)==0 || label.find(w)==0)rank-=8;
        }
        if(hit)ranked.emplace_back(rank,&e);
    }
    std::stable_sort(ranked.begin(),ranked.end(),[](const auto &a,const auto &b){return a.first<b.first;});
    matches.clear();
    for(const auto &row:ranked)matches.push_back(row.second);
}
static int reply(const stcRequest_t *q,stcReply_t *r) {
    if(q->a==-2)refresh();
    if(q->a<0)filter(q->text);
    r->count=(int)matches.size();
    if(q->a>=0 && q->a<r->count) {
        const Entry &e=*matches[q->a];
        Q_strncpyz(r->name,e.command.c_str(),sizeof(r->name));
        Q_strncpyz(r->label,e.label.c_str(),sizeof(r->label));
        Q_strncpyz(r->help,(e.group+" / "+e.help).c_str(),sizeof(r->help));
        Q_strncpyz(r->text,e.usage.c_str(),sizeof(r->text));
    }
    return 1;
}
}
void CL_FindCommand_f() {
    if(Cmd_Argc()<2){Com_Printf("Usage: st_find <words>\nClassic JKA: Setup > Interface > Find commands and settings\n");return;}
    commandFinder::refresh();
    commandFinder::filter(Cmd_Args());
    const auto &rows=commandFinder::matches;
    const int shown=std::min((int)rows.size(),25);
    for(int i=0;i<shown;++i) {
        const auto &e=*rows[i];
        Com_Printf("%s  %s  %s\n",e.command.c_str(),e.label.c_str(),e.help.c_str());
        if(!e.usage.empty())Com_Printf("  %s\n",e.usage.c_str());
    }
    Com_Printf("%d of %d matches. Refine the search for fewer results.\n",shown,(int)rows.size());
}
