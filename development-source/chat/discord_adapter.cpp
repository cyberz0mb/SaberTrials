// This module is optional and is loaded only after the player selects Connect Discord.
#define DISCORDPP_IMPLEMENTATION
#include <discordpp.h>
#include "social_api.h"
#include <algorithm>
#include <memory>
#include <string>

namespace {
constexpr uint64_t applicationId=1562891535312355419ULL;
std::shared_ptr<discordpp::Client> client;
STSocialEvents events={};
unsigned generation;
uint64_t self;
}
#include "discord_weather.inc"
#include "discord_community.inc"
namespace {
std::string str(const auto &s){return std::string(s.data(),s.size());}

void remember(uint64_t id){
    if(!id || id==self)return;
    auto user=client->GetUser(id);
    std::string name=user?str(user->DisplayName()):std::to_string(id);
    events.peer(id,name.c_str());
}
void record(const discordpp::MessageHandle &message,uint64_t expected=0,bool incoming=false){
    auto channel=message.Channel();
    if(!channel || channel->Type()!=discordpp::ChannelType::Dm)return;
    const uint64_t from=message.AuthorId();
    const uint64_t peer=from==self?message.RecipientId():from;
    if(!peer || peer==self || (expected && peer!=expected))return;
    remember(peer);
    std::string name;
    if(auto author=message.Author())name=str(author->DisplayName());
    if(name.empty())name=from==self?"You":std::to_string(from);
    auto text=str(message.Content());
    if(message.AdditionalContent())text+=" [View attachment in Discord]";
    if(!text.empty())events.message(peer,message.Id(),name.c_str(),text.c_str(),from==self,incoming);
}
void friends(){
    for(auto &relationship:client->GetRelationships()){
        if(relationship.DiscordRelationshipType()==discordpp::RelationshipType::Friend ||
           relationship.GameRelationshipType()==discordpp::RelationshipType::Friend)
            remember(relationship.Id());
    }
}
void stop(){
    ++generation;
    communitySocial::reset();
    if(self && client && weatherLobby::lobby) client->LeaveLobby(weatherLobby::lobby,[](auto){});
    weatherLobby::reset(); self=0;
    if(client){client->Disconnect();client.reset();}
}
void start(const STSocialEvents *host){
    stop();events=*host;client=std::make_shared<discordpp::Client>();
    const unsigned g=generation;
    client->SetStatusChangedCallback([g](auto state,auto,auto){
        if(g!=generation)return;
        if(state==discordpp::Client::Status::Ready){
            auto user=client->GetCurrentUserV2();if(!user)return;self=user->Id();
            events.status("Choose a Discord conversation.",true);friends();
            client->GetUserMessageSummaries([g](auto result,const auto &items){
                if(g==generation && result.Successful())for(const auto &item:items)remember(item.UserId());
            });
        }else if(state==discordpp::Client::Status::Disconnected){self=0;weatherLobby::reset();communitySocial::reset();events.status("Connect Discord",false);}
    });
    client->SetMessageCreatedCallback([g](uint64_t id){
        if(g!=generation||!self)return;
        if(auto m=client->GetMessageHandle(id)){communitySocial::record(*m);record(*m,0,true);}
    });
    client->SetMessageUpdatedCallback([g](uint64_t id){
        if(g==generation && self)if(auto m=client->GetMessageHandle(id)){communitySocial::record(*m);record(*m);}
    });
    client->SetMessageDeletedCallback([g](uint64_t id,auto...){if(g==generation){communitySocial::messages.erase(id);events.remove(id);}});
}
void authorize(){
    auto verifier=client->CreateAuthorizationCodeVerifier();
    discordpp::AuthorizationArgs args;args.SetClientId(applicationId);
    std::string scopes=str(discordpp::Client::GetDefaultCommunicationScopes())+" identify";
    args.SetScopes(scopes);args.SetCodeChallenge(verifier.Challenge());
    const unsigned g=generation;
    client->Authorize(args,[g,verifier](auto result,auto code,auto redirect){
        if(g!=generation)return;
        if(!result.Successful()){events.status("Discord authorization cancelled. Select Connect to retry.",false);return;}
        auto c=str(code),v=str(verifier.Verifier()),r=str(redirect);events.exchange(c.c_str(),v.c_str(),r.c_str());
    });
}
void token(const char *value){
    const unsigned g=generation;
    client->UpdateToken(discordpp::AuthorizationTokenType::Bearer,value,[g](auto r){
        if(g!=generation)return;
        if(r.Successful())client->Connect();else events.status("Reconnect Discord to message friends.",false);
    });
}
void history(uint64_t peer){
    const unsigned g=generation;
    client->GetUserMessagesWithLimit(peer,100,[g,peer](auto r,const auto &items){
        if(g!=generation||!r.Successful())return;
        for(const auto &item:items)record(item,peer);
    });
}
void send(uint64_t peer,const char *text){
    const unsigned g=generation;
    client->SendUserMessage(peer,text,[g](auto r,uint64_t id){
        if(g!=generation)return;
        if(r.Successful())if(auto m=client->GetMessageHandle(id))record(*m);
        events.sent(r.Successful());
    });
}
void show(bool on){if(self)client->SetShowingChat(on);}
void tick(){discordpp::RunCallbacks();weatherLobby::pump();communitySocial::pump();}
const STSocialApi api={start,stop,tick,authorize,token,history,send,show};
}
extern "C" __declspec(dllexport) const STSocialApi *STDiscordV1(){return &api;}
extern "C" __declspec(dllexport) const STWeatherSocialApi *STDiscordWeatherV1(){return &weatherLobby::api;}
extern "C" __declspec(dllexport) const STCommunitySocial *STDiscordCommunityV2(){return &communitySocial::api;}
extern "C" __declspec(dllexport) const STCommunitySocial *STDiscordCommunityV1(){return &communitySocial::api;}

