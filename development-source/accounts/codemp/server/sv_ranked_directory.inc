// Only enrolled hosts that explicitly enable a ranked route publish availability.
static void RankedHeartbeat(double now){
    static double next=0;
    static std::future<staccount::Response> worker;
    static cvar_t *setting=Cvar_Get("sv_stRankedRoute","",CVAR_ARCHIVE);
    if(now<next)return;
    next=now+5;
    if(worker.valid()){
        if(worker.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
        try{worker.get();}catch(...){}
    }
    const std::string route=setting->string;
    const int mode=Cvar_VariableIntegerValue("g_gametype");
    if(!((route=="duel"&&mode==3)||(route=="challenge"&&mode==0)||(route=="tffa"&&mode==6)))return;
    int humans=0;
    for(int slot=0;slot<sv_maxclients->integer&&slot<MAX_CLIENTS;slot++)if(Human(slot))++humans;
    staccount::Job job;
    job.method="POST";job.path="/v1/ranked/heartbeat";job.bearer=bridge->Credential();
    job.body=nlohmann::json({{"route",route},{"map",Cvar_VariableString("mapname")},
                            {"players",humans},{"capacity",sv_maxclients->integer}}).dump();
    next=now+30;
    try{worker=std::async(std::launch::async,[job]{return staccount::Send(job);});}catch(...){}
}
