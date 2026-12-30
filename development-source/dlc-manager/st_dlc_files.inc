// Included by the Windows client filesystem after its search path has been defined.
#include "ui/st_controls_api.h"
#include "st_dlc_api.h"
#include <algorithm>
#include <chrono>
#include <cwctype>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "st_dlc_recycle.inc"
namespace stdlc {
using Path=std::wstring;
static Path wide(const char* s, UINT code=CP_ACP) {
    int n=MultiByteToWideChar(code,0,s,-1,nullptr,0);
    if (!n) return {};
    Path p(n,0); MultiByteToWideChar(code,0,s,-1,&p[0],n); p.pop_back(); return p;
}
static std::string display(const Path& p) {
    int n=WideCharToMultiByte(CP_UTF8,0,p.data(),(int)p.size(),nullptr,0,nullptr,nullptr);
    std::string s(n,0); if(n) WideCharToMultiByte(CP_UTF8,0,p.data(),(int)p.size(),&s[0],n,nullptr,nullptr);
    for (char& c:s) if ((unsigned char)c<32 || c=='^') c=' ';
    return s;
}
static Path normalized(Path p) {
    for(auto& ch:p) ch=ch==L'/'?L'\\':(wchar_t)towlower(ch);
    while(p.size()>3 && p.back()==L'\\') p.pop_back();
    return p;
}
static Path absolute(const char* p) {
    wchar_t full[32768]; DWORD n=GetFullPathNameW(wide(p).c_str(),32768,full,nullptr);
    return n && n<32768 ? Path(full,n) : Path();
}
static bool ends(const Path& value,const Path& suffix) {
    return value.size()>=suffix.size() && normalized(value.substr(value.size()-suffix.size()))==suffix;
}
static bool dirSafe(const Path& p) {
    if(p.size()<3 || p[1]!=L':' || (p[2]!=L'\\' && p[2]!=L'/'))return false;
    for(size_t end=3;;) {
        DWORD attr=GetFileAttributesW(p.substr(0,end).c_str());
        if(attr==INVALID_FILE_ATTRIBUTES || !(attr&FILE_ATTRIBUTE_DIRECTORY) || (attr&FILE_ATTRIBUTE_REPARSE_POINT)) return false;
        if(end==p.size())return true;
        end=p.find_first_of(L"/\\",end+1); if(end==Path::npos)end=p.size();
    }
}
static bool makeDir(const Path& p) {
    if(!dirSafe(p.substr(0,p.find_last_of(L"/\\"))))return false;
    return (CreateDirectoryW(p.c_str(),nullptr)||GetLastError()==ERROR_ALREADY_EXISTS) && dirSafe(p);
}
static bool identity(const Path& p,BY_HANDLE_FILE_INFORMATION& id) {
    if(!dirSafe(p.substr(0,p.find_last_of(L"/\\"))))return false;
    HANDLE f=CreateFileW(p.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(f==INVALID_HANDLE_VALUE)return false;
    bool valid=GetFileInformationByHandle(f,&id) && !(id.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY));
    CloseHandle(f); return valid;
}
static bool sameFile(const BY_HANDLE_FILE_INFORMATION& a,const BY_HANDLE_FILE_INFORMATION& b) {
    return a.dwVolumeSerialNumber==b.dwVolumeSerialNumber && a.nFileIndexHigh==b.nFileIndexHigh && a.nFileIndexLow==b.nFileIndexLow &&
           a.nFileSizeHigh==b.nFileSizeHigh && a.nFileSizeLow==b.nFileSizeLow && !CompareFileTime(&a.ftLastWriteTime,&b.ftLastWriteTime);
}
struct Package {
    Path root,folder,file,path; std::string name,location;
    int state=Enabled,rank=0,groups=0;
    bool core=false, wasOff=false,readable=true,manageable=false;
    int integrity=0;
    BY_HANDLE_FILE_INFORMATION id={};
    std::vector<std::string> paths;
    std::vector<std::string> shared;
};
static std::vector<Package> packs;
static std::map<std::string,std::vector<int>> providers;
struct Partner {int id, paths; std::string example;};
static int partnerRow=-1;
static std::vector<Partner> partners;
static std::set<int> staged;
static std::vector<int> batch;
static int generation=0, pending=-1, action=-1;
static bool returnToMenu=false;
static int savedView[4]={};
static std::string savedSearch;
static std::string result;
static bool offline() {return cls.state==CA_DISCONNECTED && !com_sv_running->integer;}
static bool isCore(const Path& file) {
    static const wchar_t* const names[]={
#include "st_dlc_core.inc"
    };
    Path key=normalized(file);
    for(const auto name:names) if(key==name)return true;
    return false;
}
static bool starts(const std::string& s,const char* prefix){return !s.compare(0,strlen(prefix),prefix);}
static bool suffix(const std::string& s,const char* tail){size_t n=strlen(tail);return s.size()>=n && !s.compare(s.size()-n,n,tail);}
static void addPath(Package& p,std::string s) {
    if(s.empty()||s.size()>1023)return;
    for(char& c:s) {if(c=='\\')c='/';else if(c>='A'&&c<='Z')c+=32;}
    if(s.back()=='/'||starts(s,"__macosx/"))return;
    p.paths.push_back(s);
    if(starts(s,"models/players/") && (suffix(s,".glm")||suffix(s,".skin")||suffix(s,".jpg")||suffix(s,".tga")||suffix(s,".png")))p.groups|=1<<Models;
    if(starts(s,"ext_data/sabers/")||starts(s,"models/weapons")||starts(s,"ext_data/weapons/"))p.groups|=1<<Weapons;
    if(starts(s,"maps/")&&suffix(s,".bsp"))p.groups|=1<<Maps;
    if(starts(s,"ext_data/npcs/")||starts(s,"vm/")||suffix(s,".dll")||suffix(s,".qvm")||starts(s,"scripts/")&&suffix(s,".icarus"))p.groups|=1<<Mods;
    if(starts(s,"textures/")||starts(s,"shaders/")||starts(s,"effects/")||starts(s,"gfx/"))p.groups|=1<<Materials;
    if(starts(s,"sound/")||starts(s,"music/"))p.groups|=1<<Audio;
    if(starts(s,"ui/")||starts(s,"menu/")||starts(s,"fonts/"))p.groups|=1<<Interface;
}
static unzFile openPackage(const Path& path) {
    // Use the same narrow path encoding as the engine for minizip, with no lossy substitutions.
    BOOL loss=FALSE; char native[32768];
    if(!WideCharToMultiByte(CP_ACP,0,path.c_str(),-1,native,sizeof(native),nullptr,&loss)||loss)return nullptr;
    return unzOpen(native);
}
static void readInactive(Package& p) {
    unzFile zip=openPackage(p.path); if(!zip){p.readable=false;return;}
    int rc=unzGoToFirstFile(zip);
    while(rc==UNZ_OK){
        char buf[1024]={}; unz_file_info info={};
        if(unzGetCurrentFileInfo(zip,&info,buf,sizeof(buf),nullptr,0,nullptr,0)!=UNZ_OK){p.readable=false;break;}
        if(info.size_filename<sizeof(buf))addPath(p,buf);
        rc=unzGoToNextFile(zip);
    }
    if(rc!=UNZ_END_OF_LIST_OF_FILE)p.readable=false;
    unzClose(zip);
}
static Path shelved(const Package& p) {return p.root+L"\\SaberTrials\\Removed DLC\\"+p.folder;}
static void scanFolder(const Path& root,const Path& folder,bool removed,bool profile,const std::map<Path,int>& mounted) {
    Package base; base.root=root;base.folder=folder;
    Path dir=removed?shelved(base):root+L"\\"+folder;
    if(!dirSafe(dir))return;
    WIN32_FIND_DATAW entry;HANDLE find=FindFirstFileW((dir+L"\\*").c_str(),&entry);
    if(find==INVALID_HANDLE_VALUE)return;
    do {
        Path name=entry.cFileName;
        if(entry.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))continue;
        bool off=ends(name,L".pk3.disabled");
        if(!off&&!ends(name,L".pk3"))continue;
        Path path=dir+L"\\"+name;auto found=mounted.find(normalized(path));
        int i;
        if(found!=mounted.end())i=found->second;
        else { i=(int)packs.size();packs.emplace_back(); }
        auto& p=packs[i];p.root=root;p.folder=folder;p.path=path;p.file=off?name.substr(0,name.size()-9):name;
        p.name=display(p.file);p.location=std::string(profile?"Profile / ":"Install / ")+display(folder);
        p.core=isCore(p.file);p.manageable=identity(path,p.id)&&!p.core;p.wasOff=off;
        if(found==mounted.end()){p.state=removed?Removed:off?Disabled:Unmounted;readInactive(p);}
    }while(FindNextFileW(find,&entry));
    FindClose(find);
}
#include "st_dlc_integrity.inc"
static void clearInventory(){stopCheck();packs.clear();providers.clear();staged.clear();partners.clear();partnerRow=-1;}
static void scan() {
    clearInventory();if(++generation<=0)generation=1;
    std::map<Path,int> mounted;int rank=0;
    for(auto* s=fs_searchpaths;s;s=s->next)if(s->pack){
        const auto* pak=s->pack;Path path=absolute(pak->pakFilename);auto k=normalized(path);
        if(mounted.count(k))continue;
        mounted[k]=(int)packs.size();packs.emplace_back();auto& p=packs.back();
        p.rank=++rank;p.path=path;p.file=path.substr(path.find_last_of(L"/\\")+1);p.name=display(p.file);
        p.location=pak->pakGamename;p.core=isCore(p.file);
        for(int j=0;j<pak->numfiles;++j)addPath(p,pak->buildBuffer[j].name);
    }
    Path install=absolute(fs_basepath->string),profile=absolute(fs_homepath->string);
    for(bool home:{false,true}){
        if(home&&normalized(install)==normalized(profile))continue;
        const auto& root=home?profile:install;
        for(auto folder:{L"base",L"SaberTrials"})for(bool removed:{false,true})scanFolder(root,folder,removed,home,mounted);
    }
    for(int i=0;i<(int)packs.size();++i){
        auto& p=packs[i];
        auto old=checked.find(normalized(p.path));
        if(old!=checked.end() && sameFile(old->second.id,p.id))p.integrity=old->second.result;
        if(p.groups&((1<<Models)|(1<<Weapons)|(1<<Maps)))p.groups&=~((1<<Audio)|(1<<Materials));
        if(!p.groups)p.groups=1<<Other;
        std::sort(p.paths.begin(),p.paths.end());p.paths.erase(std::unique(p.paths.begin(),p.paths.end()),p.paths.end());
        if(p.rank)for(const auto& s:p.paths)providers[s].push_back(i);
    }
    for(auto& p:packs){
        for(const auto& s:p.paths){
            auto it=providers.find(s);
            if(it!=providers.end()&&it->second.size()>(p.rank?1u:0u))p.shared.push_back(s);
        }
        std::vector<std::string>().swap(p.paths);
    }
}
static bool applyOne(const Package& p) {
    result="Package changed on disk. Refresh the library and try again.";
    BY_HANDLE_FILE_INFORMATION now;
    if(!offline()||!p.manageable||isCore(p.file)||!identity(p.path,now)||!sameFile(p.id,now))return false;
    if(action==Recycle)return recycleFile(p.path,result);
    const Path installed=p.root+L"\\"+p.folder;
    Path to;
    if(action==Shelve){
        Path mod=p.root+L"\\SaberTrials";
        if(!makeDir(mod)||!makeDir(mod+L"\\Removed DLC")||!makeDir(shelved(p))) {result="Cannot create Removed DLC in this game folder.";return false;}
        to=shelved(p)+L"\\"+p.file+(p.wasOff?L".disabled":L"");
    }else{
        if(!dirSafe(installed)){result="Original game folder is unavailable.";return false;}
        bool off=action==Restore?p.wasOff:p.state!=Disabled;
        to=installed+L"\\"+p.file+(off?L".disabled":L"");
    }
    if(!MoveFileW(p.path.c_str(),to.c_str())){
        DWORD err=GetLastError();result=(err==ERROR_FILE_EXISTS||err==ERROR_ALREADY_EXISTS)?"A file with that name already exists. Both files were kept.":"Windows could not move this package. Check folder access and open files.";return false;
    }
    result=action==Shelve?"":action==Restore?"Restored to its original folder.":p.state==Disabled?"Package enabled.":"Package disabled.";
    return true;
}
static void applyPending() {
    if(pending<0)return;
    pending=-1;
    size_t failed=0;
    std::string firstError,warning;
    for(int id:batch){
        if(!applyOne(packs[id])){
            if(!failed++)firstError=packs[id].name+" - "+result;
        }else if(action==Recycle && result.find(".recycle-recovery")!=std::string::npos)
            warning=packs[id].name+" - "+result;
    }
    if(failed)result=(batch.size()==1?"":std::to_string(failed)+" of "+std::to_string(batch.size())+" failed. ")+firstError;
    else if(!warning.empty())result=warning;
    else if(batch.size()>1 && action!=Shelve)result=std::to_string(batch.size())+" packages updated.";
    batch.clear();
}
static int reply(stcReply_t* r,const std::string& s,bool ok=true){Q_strncpyz(r->text,s.c_str(),sizeof(r->text));return r->status=ok?1:0;}
static int conflictPartner(int id,int offset,stcReply_t* r){
    if(partnerRow!=id){
        partners.clear();
        std::map<int,int> positions;
        for(const auto& path:packs[id].shared){
            for(int other:providers.at(path)){
                if(other==id)continue;
                auto slot=positions.emplace(other,(int)partners.size());
                if(slot.second)partners.push_back({other,0,path});
                ++partners[slot.first->second].paths;
            }
        }
        std::sort(partners.begin(),partners.end(),[](const Partner& a,const Partner& b){
            return a.paths!=b.paths?a.paths>b.paths:packs[a.id].rank<packs[b.id].rank;
        });
        partnerRow=id;
    }
    if(offset<0||offset>=(int)partners.size())return 0;
    const auto& match=partners[offset];
    const auto& peer=packs[match.id];
    const auto& winner=packs[providers.at(match.example).front()];
    auto located=[](const Package& p){return p.name+" ("+p.location+")";};
    r->count=(int)partners.size();r->a=match.paths;
    Q_strncpyz(r->help,match.example.c_str(),sizeof(r->help));
    Q_strncpyz(r->label,located(winner).c_str(),sizeof(r->label));
    return reply(r,located(peer));
}
static int dispatch(const stcRequest_t* q,stcReply_t* r) {
    memset(r,0,sizeof(*r));
    if(!offline()){if(pending<0)clearInventory();return reply(r,"Disconnect before managing DLC.",false);}
    if(q->op==Resume){
        r->a=returnToMenu;r->b=savedView[0];r->c=savedView[1];r->count=savedView[2];r->dirty=savedView[3];
        Q_strncpyz(r->text,savedSearch.c_str(),sizeof(r->text));returnToMenu=false;return 1;
    }
    if(pending>=0)return reply(r,"Refreshing game content.",false);
    if(q->op==Close){clearInventory();return 1;}
    if(q->op==Open){scan();r->count=(int)packs.size();r->a=generation;auto msg=result;result.clear();return reply(r,msg);}
    if(q->op==ClearSelection){staged.clear();return r->status=1;}
    if(q->a<0 || q->a>=(int)packs.size() || q->c!=generation)return reply(r,"Refresh the library.",false);
    const auto& p=packs[q->a];
    if(p.core)return reply(r,"Protected game content.",false);
    if(q->op==ConflictPartner)return conflictPartner(q->a,q->b,r);
    if(q->op==CheckFile || q->op==CheckProgress)return inspect(q->a,q->op==CheckFile,r);
    if(q->op==Row){
        r->a=p.state;r->b=p.groups;r->c=p.rank;r->count=(int)p.shared.size();r->dirty=p.manageable;
        r->number=(float)p.integrity;
        Q_strncpyz(r->label,p.location.c_str(),sizeof(r->label));Q_strncpyz(r->help,p.readable?"":"Cannot read the archive index.",sizeof(r->help));
        return reply(r,p.name);
    }
    if(q->op==Conflict){
        if(q->b<0 || q->b>=(int)p.shared.size())return 0;
        const auto& asset=p.shared[q->b];const auto& ids=providers[asset];
        int offset=atoi(q->name);if(offset<0||offset>=(int)ids.size())return 0;
        const auto& provider=packs[ids[offset]];r->count=(int)ids.size();
        Q_strncpyz(r->help,asset.c_str(),sizeof(r->help));return reply(r,provider.name+" (#"+std::to_string(provider.rank)+")");
    }
    if(q->op!=Change && q->op!=AddSelection)return 0;
    auto eligible=[&](const Package& item){
        return item.manageable && !item.core && q->b>=Toggle && q->b<=Recycle &&
            (q->b==Recycle || ((q->b==Restore)==(item.state==Removed))) &&
            (q->b!=Toggle || ((p.state==Disabled)==(item.state==Disabled)));
    };
    if(!eligible(p)){staged.clear();return reply(r,"This action is unavailable.",false);}
    staged.insert(q->a);
    if(q->op==AddSelection)return r->status=1;
    for(int id:staged)if(!eligible(packs[id])){staged.clear();return reply(r,"These packages require different actions.",false);}
    batch.assign(staged.begin(),staged.end());staged.clear();
    stopCheck();pending=q->a;action=q->b;returnToMenu=true;savedSearch=q->name;
    sscanf(q->text,"%d %d %d %d",&savedView[0],&savedView[1],&savedView[2],&savedView[3]);
    Cbuf_ExecuteText(EXEC_INSERT,"vid_restart\n");return reply(r,"Reloading game content...");
}
}
int FS_DLCControls(const stcRequest_t* q,stcReply_t* r){return stdlc::dispatch(q,r);}
bool FS_DLCReloadPending(){return stdlc::pending>=0;}

