namespace {
using ResolveMedia=int(*)(uint64_t,char*,int);
using UploadMedia=int(*)(int,const unsigned char*);
struct LoungeClip {
    uint64_t id=0;
    std::string source;
    Clip clip;
    unsigned used=0;
    int started=0,frame=-1,shader=0;
    bool failed=false,askedDiscord=false;
};
LoungeClip clips[7];
struct ClipJob {std::future<Clip> work; uint64_t id=0; unsigned generation=0; int slot=0;};
ClipJob jobs[2];
unsigned visit=0;
void clearCatalog();
void finishCatalog();
void finishLoads(int clock){
    for(auto &job:jobs){
        if(!job.work.valid() || job.work.wait_for(std::chrono::seconds(0))!=std::future_status::ready)continue;
        Clip decoded;
        try{decoded=job.work.get();}catch(...){}
        auto &entry=clips[job.slot];
        if(job.generation!=epoch || job.id!=entry.id)continue;
        if(decoded.frames.empty() && !entry.askedDiscord && !(entry.id>>63)){
            entry.source="discord";continue;
        }
        entry.failed=decoded.frames.empty();
        entry.clip=std::move(decoded);entry.started=clock;
    }
}
bool loading(int slot){
    for(auto &j:jobs)if(j.work.valid() && j.generation==epoch && j.slot==slot)return true;
    return false;
}
}
void STLoungeClearGIF(){
    ++epoch;
    for(auto &item:clips)item={};
    clearCatalog();
}
void STLoungeShutdownGIF(){
    STLoungeClearGIF();
    for(auto &j:jobs)if(j.work.valid())j.work.wait();
    finishCatalog();
}
bool STLoungeOpenGiphy(){
    return reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",L"https://giphy.com/",nullptr,nullptr,SW_SHOWNORMAL))>32;
}
const char *STLoungeFrame(uint64_t id,const std::string &source,int clock,bool animate,STLoungeTile &tile){
    tile={};finishLoads(clock);
    static auto resolve=reinterpret_cast<ResolveMedia>(GetProcAddress(GetModuleHandleW(nullptr),"ST_LoungeMediaURL"));
    static auto upload=reinterpret_cast<UploadMedia>(GetProcAddress(GetModuleHandleW(nullptr),"ST_LoungeUploadFrame"));
    if(!id || !upload)return "Preview unavailable.";
    int slot=-1;
    for(int i=0;i<7;++i)if(clips[i].id==id){slot=i;break;}
    if(slot<0){
        for(int i=0;i<7;++i)if(!loading(i) && (slot<0 || clips[i].used<clips[slot].used))slot=i;
        if(slot<0)return "Loading GIF...";
        clips[slot]={};clips[slot].id=id;clips[slot].source=source;
    }
    auto &entry=clips[slot];entry.used=++visit;
    if(entry.failed)return "Preview unavailable.";
    if(entry.clip.frames.empty()){
        if(loading(slot))return "Loading GIF...";
        for(auto &job:jobs)if(!job.work.valid()){
            if(entry.source=="discord"){
                char url[2049]={};
                int result=resolve?resolve(id,url,sizeof(url)):-1;
                if(result==0)break;
                if(result<0){entry.failed=true;return "Preview unavailable.";}
                entry.askedDiscord=true;entry.source=url;
            }
            job.id=id;job.slot=slot;job.generation=epoch.load();
            try{job.work=std::async(std::launch::async,load,entry.source,job.generation);}
            catch(...){entry.failed=true;}
            break;
        }
        return "Loading GIF...";
    }
    auto &clip=entry.clip;
    const unsigned t=animate?(unsigned(clock)-unsigned(entry.started))%unsigned(clip.ends.back()):0;
    int index=int(std::upper_bound(clip.ends.begin(),clip.ends.end(),int(t))-clip.ends.begin());
    if(entry.frame!=index || !entry.shader){
        entry.shader=upload(slot,clip.frames[index].data());entry.frame=index;
    }
    tile={entry.shader,clip.width,clip.height};
    return tile.shader?nullptr:"Preview unavailable.";
}
