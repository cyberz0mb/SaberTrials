// Exercise the shipped server delivery function with isolated account and network fixtures.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
constexpr int MAX_SAY_TEXT=150, CS_ACTIVE=4;
struct client_t {int state;};
struct {client_t clients[5];} svs;
struct {int integer=5;} maximum;
auto *sv_maxclients=&maximum;
static std::map<int,std::string> identities;
static std::map<std::string,std::string> roster;
static int enabled=1;
static std::string body;
static std::map<int,std::string> received;
static std::string SV_VerifiedPlayerAccount(int i){return identities[i];}
static const char *Cvar_VariableString(const char *key){return roster[key].c_str();}
static int Cvar_VariableIntegerValue(const char*){return enabled;}
static const char *Cmd_ArgsFrom(int){return body.c_str();}
static void Q_strncpyz(char *out,const char *src,size_t len){snprintf(out,len,"%s",src);}
static void SV_SendServerCommand(client_t *c,const char *fmt,...){
    char out[1024];va_list args;va_start(args,fmt);vsnprintf(out,sizeof(out),fmt,args);va_end(args);
    received[int(c-svs.clients)]=out;
}
#include "sv_clan_chat.inc"
int main(){
    for(auto &client:svs.clients) client.state=CS_ACTIVE;
    identities={{0,"abc"},{1,"def"},{2,"ghi"},{3,"jkl"},{4,""}};
    roster={{"st_clan_abc","Blue"},{"st_clan_def","Blue"},{"st_clan_ghi","Red"},{"st_clan_jkl","Blue"}};
    svs.clients[3].state=0;
    body="^8Hello";SV_ClanSay(&svs.clients[0]);
    assert(received.size()==2 && received.at(0)=="stclanmsg 0 \"^8Hello\"" && received.at(1)==received.at(0));
    received.clear();SV_ClanSay(&svs.clients[4]);assert(received.size()==1 && received.at(4).find("stclaninfo")==0);
    received.clear();roster.erase("st_clan_def");SV_ClanSay(&svs.clients[0]);assert(received.size()==1);
    received.clear();enabled=0;SV_ClanSay(&svs.clients[0]);assert(received.size()==1 && received.at(0).find("disabled")!=std::string::npos);
    puts("Clan delivery, disconnected slots, unsigned players, roster changes and disabled servers passed.");
}
