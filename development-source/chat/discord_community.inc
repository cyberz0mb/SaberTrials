#include "community_social.h"
#include <map>
namespace communitySocial {
using Clock=std::chrono::steady_clock;
struct Room {uint64_t id=0;bool busy=false;std::string joined;Clock::time_point next;};
static Room presence,lounge;
static std::string desired,member,sent,notice;
static int delivery=0;
static bool reading=false,sending=false,subscribed=false,linking=false;
static constexpr uint64_t officialGuild=1559258720699940894ULL,officialChannel=1578843209151291542ULL;
static std::map<uint64_t,std::pair<std::string,std::string>> messages;
static void reset(){
    if(self&&client&&presence.id)client->LeaveLobby(presence.id,[](auto){});
    delivery=0;
    presence={};lounge={};desired.clear();member.clear();sent.clear();messages.clear();notice.clear();
    reading=sending=subscribed=linking=false;
}
static void publish(const char *room,const char *data){desired=room;member=data;}
static bool peers(void (*visit)(uint64_t,const char*)){
    if(!client||!self||!presence.id||desired.empty()||desired!=presence.joined)return false;
    auto handle=client->GetLobbyHandle(presence.id);if(!handle)return false;
    for(auto id:handle->LobbyMemberIds()){
        if(id==self)continue;auto who=handle->GetLobbyMemberHandle(id);if(!who||!who->Connected())continue;
        auto meta=who->Metadata();auto it=meta.find("profile");
        if(it!=meta.end()&&it->second.size()<=336)visit(id,it->second.c_str());
    }
    return true;
}
static bool linked(){
    if(!client||!self||!lounge.id)return false;
    auto room=client->GetLobbyHandle(lounge.id);
    if(!room)return false;
    auto channel=room->LinkedChannel();
    return channel&&channel->Id()==officialChannel;
}
static void admit(uint64_t room){
    if(room==lounge.id)return;
    lounge={};lounge.id=room;messages.clear();notice.clear();
    sending=subscribed=linking=false;delivery=0;
}
static void record(const discordpp::MessageHandle &m){
    if(!reading||!linked())return;
    auto room=m.Lobby();if(!room||room->Id()!=lounge.id)return;
    std::string user="Player";if(auto author=m.Author()){auto name=author->DisplayName();user.assign(name.data(),name.size());}
    std::string text=m.Content();if(m.AdditionalContent())text+=" [Media in Discord]";
    if(text.empty())return;
    messages[m.Id()]={user.substr(0,96),text.substr(0,512)};while(messages.size()>45)messages.erase(messages.begin());
}
static void open(bool state){if(state!=reading){reading=state;if(!state){messages.clear();subscribed=false;}}}
static void lines(void (*visit)(uint64_t,const char*,const char*)){for(const auto &p:messages)visit(p.first,p.second.first.c_str(),p.second.second.c_str());}
static void fetch(){
    if(subscribed||!reading||!linked())return;
    subscribed=true;auto g=generation;auto id=lounge.id;
    client->GetLobbyMessagesWithLimit(id,35,[g,id](auto r,const auto& list){
        if(g!=generation||id!=lounge.id||!reading)return;
        if(r.Successful()){for(const auto& m:list)record(m);}
        else notice="Could not load history. New messages will still appear.";
    });
}
static const char *status(){
    if(!self)return "Connect Discord to chat.";
    if(!notice.empty())return notice.c_str();
    if(!lounge.id)return "Connecting to the lounge...";
    return linked()?"Connected to #saber-trials-lounge":"Waiting for the Discord channel link.";
}
static bool send(const char *text){
    if(!reading||!self||!client||!linked()||sending||!text||!*text||strlen(text)>512)return false;
    auto g=generation;auto id=lounge.id;sending=true;delivery=0;notice="Sending...";
    client->SendLobbyMessage(id,text,[g,id](auto r,uint64_t mid){
        if(g!=generation||id!=lounge.id)return;sending=false;delivery=r.Successful()?1:-1;
        if(r.Successful()){notice.clear();if(auto m=client->GetMessageHandle(mid))record(*m);}
        else notice="Delivery failed. Your message was not posted.";
    });return true;
}
static void pump(){
    if(!client||!self)return;
    auto now=Clock::now();auto g=generation;
    if(!presence.busy&&now>=presence.next){
        if(presence.id&&desired!=presence.joined){
            presence.busy=true;client->LeaveLobby(presence.id,[g](auto r){
                if(g!=generation)return;presence.busy=false;if(r.Successful()||!r.Retryable()){presence.id=0;presence.joined.clear();sent.clear();}
                presence.next=Clock::now()+std::chrono::seconds(2);});
        }else if(!desired.empty()&&(!presence.id||sent!=member)){
            const auto key=desired,data=member;presence.busy=true;
            client->CreateOrJoinLobbyWithMetadata(key,{},{{"profile",data}},[g,key,data](auto r,uint64_t id){
                if(g!=generation)return;presence.busy=false;
                if(r.Successful()){presence.id=id;presence.joined=key;sent=data;}
                presence.next=Clock::now()+std::chrono::seconds(r.Successful()?1:12);});
        }
    }
    if(reading)fetch();
}
static bool canLinkChannel(){
    if(!client||!self||!reading||!lounge.id||linking)return false;
    auto room=client->GetLobbyHandle(lounge.id);
    if(!room||room->LinkedChannel())return false;
    auto me=room->GetLobbyMemberHandle(self);
    return me&&me->CanLinkLobby();
}
static void linkOfficialChannel(){
    if(!canLinkChannel())return;
    const auto g=generation;
    const auto id=lounge.id;
    linking=true;
    client->GetGuildChannels(officialGuild,[g,id](auto result,const auto &channels){
        if(g!=generation)return;
        linking=false;
        if(id!=lounge.id||!reading)return;
        if(result.Successful())for(const auto &channel:channels){
            if(channel.Id()!=officialChannel||!channel.IsLinkable()||!channel.IsViewableAndWriteableByAllMembers())continue;
            linking=true;
            client->LinkChannelToLobby(id,officialChannel,[g,id](auto response){
                if(g!=generation)return;
                linking=false;
                if(id==lounge.id)notice=response.Successful()?"Connected to #saber-trials-lounge":"Discord could not link the channel.";
            });
            return;
        }
        notice="The lounge channel is unavailable for linking.";
    });
}
static int takeDelivery(){int result=delivery;delivery=0;return result;}
static const STCommunitySocial api={weatherLobby::identity,publish,peers,open,status,lines,send,canLinkChannel,linkOfficialChannel,admit,linked,takeDelivery};
}
