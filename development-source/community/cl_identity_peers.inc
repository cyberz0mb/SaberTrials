#include "community_social.h"
#include "profile_card.h"
#include "avatar_thumbnail.h"
extern const STCommunitySocial *STProfile_Social();
namespace stIdentityPeers {
struct Peer {std::string name,card,face;int claims=0;};
static std::array<Peer,MAX_CLIENTS> seen,active;
static std::string current;
static int next;
static void assign(int i,const Peer &p){
    if(active[i].name!=p.name)Cvar_Set(va("st_peerName%d",i),p.name.c_str());
    if(active[i].card!=p.card)Cvar_Set(va("st_peerCard%d",i),p.card.c_str());
    if(active[i].face!=p.face)Cvar_Set(va("st_peerFace%d",i),p.face.c_str());
    active[i]=p;
}
static void clear(){
    if(current.empty())return;
    if(auto api=STProfile_Social())api->publish("","");
    for(int i=0;i<MAX_CLIENTS;i++)assign(i,{});
    current.clear();next=0;
}
static std::string slotName(int i){return Info_ValueForKey(stWeatherPicker::config(CS_PLAYERS+i),"n");}
static void receive(uint64_t,const char *record){
    if(!record||strlen(record)>336)return;
    std::istringstream in(record);int slot;std::string signature,card,face,extra;
    if(!(in>>slot>>signature>>card>>face)||in>>extra||slot<0||slot>=MAX_CLIENTS||slot==clc.clientNum)return;
    auto name=slotName(slot);if(name.empty()||stDiscordWeather::fingerprint(name)!=signature)return;
    stProfileCard checked;if(!STCardRead(card.c_str(),&checked))return;
    unsigned char rgb[768];if(face!="-"&&!STFaceDecode(face.c_str(),rgb))return;
    auto &p=seen[slot];p.claims++;p.name=name;p.card=card;p.face=face=="-"?"":face;
}
static void frame(int now){
    if(!stWeatherPicker::onMap()){clear();return;}
    auto api=STProfile_Social();if(!api||!api->identity()){clear();return;}
    if(now>=0&&now<next&&next-now<=750)return;next=now+750;
    auto key=stDiscordWeather::matchKey();if(key.empty()){clear();return;}
    if(current!=key){clear();current=key;}
    auto name=slotName(clc.clientNum);std::string record;
    const char *wire=Cvar_VariableString("stpc");stProfileCard card;
    if(!name.empty()&&STCardRead(wire,&card)){
        record=std::to_string(clc.clientNum)+" "+stDiscordWeather::fingerprint(name)+" "+wire+" ";
        const char *face=Cvar_VariableString("stpa");unsigned char rgb[768];record+=STFaceDecode(face,rgb)?face:"-";
    }
    api->publish(("st-identity-"+current).c_str(),record.c_str());
    seen={};api->peers(receive);
    for(int i=0;i<MAX_CLIENTS;i++)assign(i,seen[i].claims==1?seen[i]:Peer());
}
}
