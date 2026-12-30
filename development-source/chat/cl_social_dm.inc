#include "social_api.h"
#include "weather_social_api.h"
#include "../accounts/account.h"
#include "../accounts/vendor/json.hpp"
#include "discord_session_cache.h"
#include <future>
#include <map>
#include "sys/sys_public.h"
extern std::string CL_SocialGameSession();

namespace socialDm {
struct Conversation {
    std::string name;
    std::map<uint64_t,std::string> messages;
    bool unread=false;
};
static std::map<uint64_t,Conversation> peers;
static uint64_t selected, sendingTo;
static unsigned generation, exchangeGeneration;
static bool ready, connecting, showing, dirty;
static std::string status="Connect Discord", owner, sentText;
static const STSocialApi *api;
static const STWeatherSocialApi *weatherApi;
static bool adapterChecked;
static std::string attemptedSession;
static bool connectAfterSignIn;
static std::future<staccount::Response> exchangeRequest;

static std::string literal(const char *value,size_t limit) {
    std::string text;
    for(const char *p=value;*p;) {
        int n;unsigned cp=ST_UTF8Read(p,&n);if(n<=0 || text.size()+n>limit)break;
        if(cp<32 || cp==127)text+=' ';
        else if(cp=='^' && p[1]>='0' && p[1]<='9')text+="＾";
        else text.append(p,n);
        p+=n;
    }
    return text;
}
static void updateStatus(const char *msg,bool connected){
    status=msg;connecting=false;ready=connected;
    if(!connected){
        peers.clear();selected=sendingTo=0;sentText.clear();
        focusChat::clearNotifications(focusChat::Discord);
        focusChat::channels[focusChat::Discord]={};
        if(focusChat::active==focusChat::Discord)Field_Clear(&chatField);
    }
}
static void exchange(const char *code,const char *verifier,const char *redirect){
    auto session=CL_SocialGameSession();
    if(session.empty() || session!=owner || exchangeRequest.valid()){
        updateStatus("Sign in to Saber Trials to connect Discord.",false);return;
    }
    staccount::Job job;
    job.method="POST";job.path="/v1/social/exchange";job.bearer=session;
    job.body=nlohmann::json({{"code",code},{"verifier",verifier},{"redirect",redirect}}).dump();
    exchangeGeneration=generation;
    try{exchangeRequest=std::async(std::launch::async,[job]{return staccount::Send(job);});}
    catch(...){updateStatus("Could not connect. Select Connect to retry.",false);}
}
static void peer(uint64_t id,const char *name){
    auto it=peers.find(id);
    if(it==peers.end() && peers.size()>=2048)return;
    peers[id].name=literal(name,96);
}
static void message(uint64_t id,uint64_t key,const char *author,const char *text,bool mine,bool incoming){
    auto it=peers.find(id);
    if(it==peers.end() || !key)return;
    auto &conversation=it->second;
    const std::string display="^7"+literal(author,96)+"^7: "+(mine?ST_ChatColorPrefix():std::string())+literal(text,1900);
    auto hit=conversation.messages.find(key);
    if(hit!=conversation.messages.end() && hit->second==display)return;
    const bool isNew = hit==conversation.messages.end();
    if (!isNew) {
        for (auto &n:focusChat::notifications)
            if (n.channel==focusChat::Discord && n.id==key) n.discordText=display;
    }
    conversation.messages[key]=display;
    while(conversation.messages.size()>128)conversation.messages.erase(conversation.messages.begin());
    if(id==selected)dirty=true;
    if(isNew && incoming && !mine && (id!=selected || !showing)){
        conversation.unread=true;
        focusChat::notify(focusChat::Discord,key,display);
    }
}
static bool hasUnread(){
    for(const auto &entry:peers)if(entry.second.unread)return true;
    return false;
}
static void removed(uint64_t key){
    if (key) focusChat::clearNotifications(focusChat::Discord,key);
    for(auto &p:peers)if(p.second.messages.erase(key)&&p.first==selected)dirty=true;
}
static void sent(bool ok){
    if(!sendingTo)return;
    if(ok) {
        field_t &f=focusChat::active==focusChat::Discord?chatField:focusChat::channels[focusChat::Discord].draft;
        if(sendingTo==selected && sentText==f.buffer){
            Field_Clear(&f);f.widthInChars=30;
            focusChat::channels[focusChat::Discord].draft=f;
            focusChat::channels[focusChat::Discord].offset=0;
        }
    }
    status=ok?"":"Delivery failed. Check your Discord messaging settings and try again.";
    sentText.clear();sendingTo=0;
}
static const STSocialEvents events={updateStatus,exchange,peer,message,removed,sent};
static void disconnect(){
    ++generation;
    if(api)api->stop();
    ready=connecting=showing=false;peers.clear();sentText.clear();owner.clear();sendingTo=selected=0;
    status="Connect Discord";dirty=true;focusChat::clearNotifications(focusChat::Discord);
    focusChat::channels[focusChat::Discord]={};
    if(focusChat::active==focusChat::Discord)Field_Clear(&chatField);
}
static void loadAdapter(){
    adapterChecked=true;
#ifdef _WIN32
    if(!api){
        wchar_t exe[32768];DWORD n=GetModuleFileNameW(nullptr,exe,ARRAY_LEN(exe));
        if(n && n<ARRAY_LEN(exe)){
            std::wstring path(exe,n);
            path=path.substr(0,path.find_last_of(L"\\/")+1)+L"SaberTrialsDiscord.dll";
            HMODULE module=LoadLibraryExW(path.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
            if(module){
                auto get=reinterpret_cast<const STSocialApi *(*)()>(GetProcAddress(module,"STDiscordV1"));
                if(get)api=get();
                if(api){
                    auto weather=reinterpret_cast<const STWeatherSocialApi *(*)()>(GetProcAddress(module,"STDiscordWeatherV1"));
                    if(weather)weatherApi=weather();
                } else FreeLibrary(module);
            }
        }
    }
#endif
}
static void connect(){
    if(connecting || exchangeRequest.valid())return;
    auto session=CL_SocialGameSession();
    if(session.empty()){status="Sign in through Profile, then connect Discord.";return;}
    loadAdapter();
    if(!api){status="Discord messaging component unavailable.";return;}
    disconnect();owner=session;connecting=true;status="Connecting to Discord...";
    api->start(&events);api->authorize();
}
static void activate(int direction){
    if(!ready){connect();return;}
    if(peers.empty()){status="No Discord conversations or friends available.";return;}
    auto it=peers.find(selected);
    if(it==peers.end())it=direction>0?peers.begin():std::prev(peers.end());
    else if(direction>0){if(++it==peers.end())it=peers.begin();}
    else {if(it==peers.begin())it=peers.end();--it;}
    if(it->first!=selected){
        selected=it->first;Field_Clear(&chatField);Field_Clear(&focusChat::channels[focusChat::Discord].draft);
        focusChat::channels[focusChat::Discord].offset=0;
    }
    dirty=true;status="";api->history(selected);
}
static void submit(){
    if(!ready || !selected){status="Choose a Discord conversation before sending.";return;}
    if(sendingTo)return;
    sendingTo=selected;sentText=chatField.buffer;status="Sending...";
    api->send(selected,sentText.c_str());
}
static std::string heading(){
    if(!ready)return status;
    if(!selected)return "Choose a Discord conversation";
    return "<   "+peers[selected].name+"   >";
}
static void sync(){
    if(!dirty)return;
    auto &v=focusChat::channels[focusChat::Discord];
    v.history.clear();
    auto it=peers.find(selected);
    if(it!=peers.end()){
        for(const auto &m:it->second.messages){
            focusChat::Entry e;
            e.original=m.second;
            // Discord snowflakes store the send time in milliseconds since 2015.
            focusChat::stamp(e,static_cast<std::time_t>(((m.first >> 22) + 1420070400000ULL) / 1000));
            v.history.push_back(std::move(e));
        }
        if(showing)it->second.unread=false;
    }
    dirty=false;
}
}
void STChat_SocialFrame(){
    using namespace socialDm;
#if defined(_WIN32) && !defined(ST_PRIVATE_WEATHER_TESTING)
    const auto signedIn=CL_SocialGameSession();
    if (!owner.empty() && signedIn!=owner) { stDiscordSession::read(owner,true); disconnect(); }
    if (signedIn.empty()) attemptedSession.clear();
    if (!signedIn.empty() && Cvar_VariableIntegerValue("st_weatherDiscoverable")) {
        if (attemptedSession!=signedIn && !ready && !connecting) {
            attemptedSession=signedIn;
            const auto previous=stDiscordSession::read(signedIn);
            if (!previous.empty()) {
                loadAdapter();
                if (api) { owner=signedIn; connecting=true; api->start(&events); api->token(previous.c_str()); }
            }
        }
        if (connectAfterSignIn) { connectAfterSignIn=false; if (!ready && !connecting) connect(); }
    }
#endif
    if(!api)return;
    if(!owner.empty() && CL_SocialGameSession()!=owner)disconnect();
    if(exchangeRequest.valid() && exchangeRequest.wait_for(std::chrono::seconds(0))==std::future_status::ready){
        staccount::Response response;try{response=exchangeRequest.get();}catch(...){}
        if(exchangeGeneration==generation){
            auto j=nlohmann::json::parse(response.body,nullptr,false);
            if(response.status==200 && j.is_object() && j.contains("access_token") && j["access_token"].is_string()){
                auto token=j["access_token"].get<std::string>();
#if defined(_WIN32) && !defined(ST_PRIVATE_WEATHER_TESTING)
                if (Cvar_VariableIntegerValue("st_weatherDiscoverable")) stDiscordSession::save(owner,token);
#endif
                api->token(token.c_str());
            }else updateStatus("Discord sign-in failed. Select Connect to retry.",false);
        }
    }
    api->tick();
    bool visible=ready && cls.state==CA_ACTIVE && !com_unfocused->integer && !com_minimized->integer &&
        Key_GetCatcher()==KEYCATCH_MESSAGE && focusChat::active==focusChat::Discord;
    if(visible!=showing){showing=visible;api->show(visible);if(visible)dirty=true;}
    if(visible)sync();
}
void STChat_SocialShutdown(){socialDm::disconnect();}
void STChat_WeatherLogin() {
    socialDm::connectAfterSignIn=Cvar_VariableIntegerValue("st_weatherDiscoverable")!=0;
}
void STChat_WeatherNotice(const char *message) { focusChat::append(focusChat::Private,message,true); }
const STWeatherSocialApi *STChat_WeatherSocial(bool find) {
    if (!socialDm::adapterChecked) socialDm::loadAdapter();
    if (find) {
        socialDm::loadAdapter();
        if (socialDm::weatherApi && !socialDm::weatherApi->identity() &&
            !socialDm::ready && !socialDm::connecting && !CL_SocialGameSession().empty())
            socialDm::connect();
    }
    return socialDm::weatherApi;
}

