// Only the native main-menu UI calls these functions, on the game thread.
#ifdef _WIN32
#include "lounge_attribution.h"
extern "C" __declspec(dllexport) int ST_LoungeGiphyMark(){
    if(!re || !re->ST_ChatUpload || !Cvar_VariableIntegerValue("ui_stLoungeOpen"))return 0;
    int w,h,channels;
    auto pixels=stbi_load_from_memory(loungeMarkPNG,sizeof(loungeMarkPNG),&w,&h,&channels,4);
    if(!pixels)return 0;
    byte padded[256*32*4]={};
    if(w==200 && h==26)for(int y=0;y<h;++y)memcpy(padded+y*256*4,pixels+y*w*4,w*4);
    stbi_image_free(pixels);
    return re->ST_ChatUpload(159,256,32,padded);
}
extern "C" __declspec(dllexport) int ST_LoungeUploadFrame(int slot,const unsigned char *rgba) {
    if(!rgba || slot<0 || slot>=7 || !re || !re->ST_ChatUpload || !Cvar_VariableIntegerValue("ui_stLoungeOpen"))return 0;
    return re->ST_ChatUpload(152+slot,256,256,rgba);
}
int CIN_FreeLoungeSlot();
extern "C" __declspec(dllexport) void ST_DrawLoungeFrame(int x,int y,int w,int h,const unsigned char *rgba,int dirty) {
    if (!re || !rgba || w<=0 || h<=0 || !Cvar_VariableIntegerValue("ui_stLoungeOpen")) return;
    static int previousSlot = -1;
    const int slot = CIN_FreeLoungeSlot();
    if (slot >= 0)
        re->DrawStretchRaw(x,y,w,h,256,256,rgba,slot,(dirty || slot!=previousSlot)?qtrue:qfalse);
    previousSlot = slot;
}

extern "C" __declspec(dllexport) int ST_LoungeMediaURL(uint64_t id,char *out,int size) {
    static communityService::Future pending;
    static uint64_t fetching;
    static unsigned generation;
    if(!id || size<2 || !out || !communityService::admittedRoom ||
       !Cvar_VariableIntegerValue("ui_stLoungeOpen")) return -1;
    static unsigned cachedGeneration;
    static std::map<uint64_t,std::string> resolved;
    if(cachedGeneration!=communityService::loungeGeneration){
        resolved.clear();cachedGeneration=communityService::loungeGeneration;
    }
    if(communityService::done(pending)){
        try {
            const auto result=pending.get();
            if(generation==cachedGeneration){
                if(resolved.size()>=80)resolved.erase(resolved.begin());
                resolved[fetching]=result.status==200 ? nlohmann::json::parse(result.body).at("url").get<std::string>() : "";
            }
        } catch(...) { if(generation==cachedGeneration)resolved[fetching]=""; }
    }
    auto found=resolved.find(id);
    if(found!=resolved.end()){
        const auto &url=found->second;
        if(url.empty() || url.size()>=size_t(size))return -1;
        Q_strncpyz(out,url.c_str(),size);return 1;
    }
    if(!pending.valid()){
        staccount::Job job;
        job.bearer=CL_SocialGameSession(); if(job.bearer.empty())return -1;
        job.path="/v1/social/lounge/media";job.method="POST";
        job.body=nlohmann::json{{"message",std::to_string(id)}}.dump();
        fetching=id;generation=communityService::loungeGeneration;
        try { pending=std::async(std::launch::async,[job]{return staccount::Send(job);}); }
        catch(...) {return -1;}
    }
    return 0;
}
#endif
