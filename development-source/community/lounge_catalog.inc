#include "lounge_app_key.h"
namespace {
std::string catalogKey(){
    char env[160]={};
    DWORD n=GetEnvironmentVariableA("SABERTRIALS_GIPHY_KEY",env,sizeof(env));
    if(n && n<sizeof(env) && asciiId(env))return env;
    // Local development builds can override the Windows app key next to the executable.
    wchar_t exe[32768];DWORD length=GetModuleFileNameW(nullptr,exe,32768);
    if(!length || length>=32768)return ST_GIPHY_APP_KEY;
    std::wstring path(exe,length);
    path.resize(path.find_last_of(L"\\/")+1);
    path+=L"giphy-client.key";
    std::ifstream file(path.c_str(),std::ios::binary);
    char line[160]={};if(!file.getline(line,sizeof(line)))return ST_GIPHY_APP_KEY;
    std::string key=line;if(!key.empty()&&key.back()=='\r')key.pop_back();
    return asciiId(key)?key:std::string();
}
std::string encodeQuery(const std::string &text){
    const char hex[]="0123456789ABCDEF";std::string result;
    for(unsigned char c:text){
        if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='.'||c=='_'||c=='~')result+=char(c);
        else {result+='%';result+=hex[c>>4];result+=hex[c&15];}
    }
    return result;
}
STLoungeSearch parseCatalog(const Bytes &bytes,int offset){
    STLoungeSearch out;
    auto json=nlohmann::json::parse(bytes.begin(),bytes.end());
    const auto &data=json.at("data");
    if(!data.is_array())throw std::runtime_error("catalog response");
    for(auto &item:data){
        if(out.items.size()>=6)break;
        auto id=item.value("id","");if(!asciiId(id))continue;
        std::string preview;
        for(const auto *rendition:{"fixed_width_small","fixed_width","downsized"}){
            const auto &images=item.at("images");auto it=images.find(rendition);
            if(it==images.end()||!it->is_object())continue;
            preview=STLoungeGIF(it->value("mp4",""));
            if(preview.empty())preview=STLoungeGIF(it->value("url",""));
            if(!preview.empty())break;
        }
        if(preview.empty())continue;
        auto title=item.value("title","");for(auto &c:title)if((unsigned char)c<32 || c=='^')c=' ';
        out.items.push_back({title.empty()?"GIF":title,preview,"https://giphy.com/gifs/"+id});
    }
    const auto &p=json.at("pagination");
    out.more=p.value("count",0)>0 && offset+p.value("count",0)<p.value("total_count",0) && offset+6<500;
    if(out.items.empty())out.status="No GIFs found.";
    return out;
}
STLoungeSearch catalogRequest(std::string key,std::string query,int offset,unsigned generation){
    STLoungeSearch result;
    const auto path=query.empty()?"trending":"search";
    std::string url=std::string("https://api.giphy.com/v1/gifs/")+path+"?rating=pg-13&limit=6&offset="+std::to_string(offset)+"&api_key="+key;
    if(!query.empty())url+="&q="+encodeQuery(query);
    Bytes bytes;DWORD status=0;
    if(fetch(url,generation,bytes,&status)){
        try{return parseCatalog(bytes,offset);}catch(...){}
    }
    result.status=status==429?"GIPHY search limit reached. Try again later.":
                  status==401||status==403?"GIPHY declined the app key.":"GIPHY is unavailable. Try again.";
    return result;
}
std::future<STLoungeSearch> catalogWork;
STLoungeSearch catalogResults;
std::string nextQuery;
int nextOffset=0;
unsigned revision=0,activeRevision=0;
bool searchQueued=false;
void clearCatalog(){++revision;searchQueued=false;catalogResults={};}
void finishCatalog(){if(catalogWork.valid())catalogWork.wait();}
}
bool STLoungeHasCatalog(){return !catalogKey().empty();}
void STLoungeSearchStart(const std::string &query,int offset){
    ++revision;nextQuery=query;nextOffset=std::max(0,std::min(offset,498));searchQueued=true;
    catalogResults={};catalogResults.status="Searching GIPHY...";
}
const STLoungeSearch &STLoungeSearchPoll(){
    if(catalogWork.valid() && catalogWork.wait_for(std::chrono::seconds(0))==std::future_status::ready){
        try{auto r=catalogWork.get();if(activeRevision==revision)catalogResults=std::move(r);}
        catch(...){if(activeRevision==revision)catalogResults.status="GIPHY is unavailable. Try again.";}
    }
    if(searchQueued && !catalogWork.valid()){
        searchQueued=false;activeRevision=revision;auto key=catalogKey();
        if(key.empty())catalogResults.status="GIPHY catalog is awaiting setup.";
        else try{catalogWork=std::async(std::launch::async,catalogRequest,std::move(key),nextQuery,nextOffset,epoch.load());}
        catch(...){catalogResults.status="Could not start the search.";}
    }
    return catalogResults;
}
