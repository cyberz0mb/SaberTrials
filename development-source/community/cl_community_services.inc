// Account HTTP requests run on workers. Menu state and Discord handles stay on the game thread.
#ifdef _WIN32
namespace loungeTranslation {static void reset();}
#endif
namespace communityService {
using Clock=std::chrono::steady_clock;
using Future=std::future<staccount::Response>;
static Future directoryRequest,loungeRequest;
static Clock::time_point directoryRefresh,loungeRetry;
static bool browserOpen=false;
static std::string admittedSession;
static uint64_t admittedRoom;
static unsigned loungeGeneration,requestedGeneration;
struct RankedHost {std::string label,address;};
static std::vector<RankedHost> hosts;
static int pageIndex=0;
static bool done(Future &f){
    return f.valid() && f.wait_for(std::chrono::seconds(0))==std::future_status::ready;
}
static void start(Future &f,const char *path,const std::string &session={}){
    staccount::Job job;
    job.path=path;job.bearer=session;job.method=session.empty()?"GET":"POST";
    if(!session.empty())job.body="{}";
    f=std::async(std::launch::async,[job]{return staccount::Send(job);});
}
static void showPage(){
    const int count=(int)hosts.size();
    pageIndex=Com_Clampi(0,std::max(0,(count-1)/5),pageIndex);
    for(int i=0;i<5;i++){
        int index=5*pageIndex+i;
        Cvar_Set(va("ui_stRankRow%d",i),index<count?hosts[index].label.c_str():"");
        Cvar_Set(va("ui_stRankHas%d",i),index<count?"1":"0");
    }
    Cvar_Set("ui_stRankPrev",pageIndex>0?"1":"0");
    Cvar_Set("ui_stRankNext",5*(pageIndex+1)<count?"1":"0");
}
static std::string safeLabel(std::string s,size_t limit){
    // Registered display names and map names may contain non-ASCII characters.
    for(char &c:s)if((unsigned char)c<32||c=='^'||c=='"'||c==';'||c=='\\')c=' ';
    if(s.size()>limit){
        size_t end=limit;
        while(end && ((unsigned char)s[end]&0xc0)==0x80)--end;
        s.resize(end);
    }
    return s;
}
static void directory(){
    bool open=Cvar_VariableIntegerValue("ui_stRankOpen")!=0 && cls.state<=CA_DISCONNECTED;
    auto now=Clock::now();
    std::string action=Cvar_VariableString("ui_stRankAction");
    if(!action.empty())Cvar_Set("ui_stRankAction","");
    if(open!=browserOpen){hosts.clear();pageIndex=0;showPage();directoryRefresh={};browserOpen=open;}
    if(done(directoryRequest)){
        try{
            auto response=directoryRequest.get();
            if(open){
                hosts.clear();
                auto json=nlohmann::json::parse(response.body);
                if(response.status!=200||!json.at("servers").is_array())throw std::runtime_error("directory");
                for(auto &s:json.at("servers")){
                    auto address=s.at("endpoint").get<std::string>();
                    auto route=s.at("route").get<std::string>();
                    const char *mode=route=="duel"?"Duel":route=="tffa"?"TFFA":route=="challenge"?"FFA challenge":nullptr;
                    if(!mode||address.empty()||address.size()>64||address.find(':')==std::string::npos||
                       address.find_first_not_of("0123456789abcdefABCDEF.:[]")!=std::string::npos)continue;
                    auto label=safeLabel(s.at("name").get<std::string>(),32)+"  /  "+mode+"  /  "+
                               safeLabel(s.at("map").get<std::string>(),20)+"  /  "+
                               std::to_string(s.at("players").get<int>())+"/"+std::to_string(s.at("capacity").get<int>());
                    hosts.push_back({label,address});
                }
                Cvar_Set("ui_stRankStatus",hosts.empty()?"No ranked servers are online.":"Select a ranked server to join.");
                showPage();
            }
        }catch(...){hosts.clear();showPage();Cvar_Set("ui_stRankStatus","Ranked directory unavailable. Try Refresh.");}
    }
    if(!open)return;
    if(action=="next"||action=="prev"){pageIndex+=(action=="next"?1:-1);showPage();}
    if(now>=directoryRefresh||action=="refresh"){
        if(!directoryRequest.valid()){
            hosts.clear();showPage();Cvar_Set("ui_stRankStatus","Finding ranked servers...");
            directoryRefresh=now+std::chrono::seconds(60);
            try{start(directoryRequest,"/v1/ranked/servers");}catch(...){Cvar_Set("ui_stRankStatus","Ranked directory unavailable.");}
        }
    }else if(action.size()==5&&action.compare(0,4,"join")==0&&action[4]>='0'&&action[4]<='4'){
        const size_t index=5*pageIndex+action[4]-'0';
        if(index<hosts.size())Cbuf_AddText(va("connect %s\n",hosts[index].address.c_str()));
    }
}
static void lounge(const std::string &session,const STCommunitySocial *api){
    const bool active=api&&api->identity()&&!session.empty()&&Cvar_VariableIntegerValue("ui_stLoungeOpen");
#ifdef _WIN32
    if(!active || admittedSession!=session || !Cvar_VariableIntegerValue("st_loungeTranslate"))loungeTranslation::reset();
#endif
    if(!active||admittedSession!=session){
        if(!admittedSession.empty()){
            if(api)api->admit(0);
            admittedRoom=0;admittedSession.clear();++loungeGeneration;
            Cvar_Set("ui_stLoungeStatus","");
        }
        if(active){admittedSession=session;loungeRetry={};}
    }
    if(done(loungeRequest)){
        try{
            auto response=loungeRequest.get();
            if(active&&loungeGeneration==requestedGeneration){
                if(response.status==200){
                    const auto room=nlohmann::json::parse(response.body).at("lobby").get<std::string>();
                    if(room.size()<17||room.size()>20||room.find_first_not_of("0123456789")!=std::string::npos)
                        throw std::runtime_error("invalid lobby");
                    admittedRoom=std::stoull(room);
                    api->admit(admittedRoom);
                    Cvar_Set("ui_stLoungeStatus","");
                }else Cvar_Set("ui_stLoungeStatus",response.status==409?"Waiting for the Discord server owner to link the lounge.":"Discord lounge unavailable. Retrying shortly.");
            }
        }catch(...){if(active)Cvar_Set("ui_stLoungeStatus","Discord lounge unavailable. Retrying shortly.");}
    }
    if(active&&!admittedRoom&&!loungeRequest.valid()&&Clock::now()>=loungeRetry){
        requestedGeneration=loungeGeneration;
        loungeRetry=Clock::now()+std::chrono::seconds(30);
        try{start(loungeRequest,"/v1/social/lounge",session);}catch(...){Cvar_Set("ui_stLoungeStatus","Lounge connection unavailable.");}
    }
}
}
#include "cl_lounge_media.inc"
#include "cl_lounge_translation.inc"
