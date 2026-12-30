// The private game smoke test exercises the mounted list. This harness covers disk failures.
#include <windows.h>
#include <minizip/unzip.h>
#include <string>
#include <cstdio>
#include <stdexcept>
#include <iostream>
extern "C" void* openjk_minizip_malloc(int size){return malloc(size);}
extern "C" int openjk_minizip_free(void* p){free(p);return 0;}
struct PackMock { const char* pakFilename;const char* pakGamename;int numfiles;struct Entry {const char* name;}* buildBuffer; };
struct SearchMock {PackMock* pack;SearchMock* next;};
static SearchMock* fs_searchpaths=nullptr;
struct Var {const char* string;int integer;};
static Var install,home,server;
static Var *fs_basepath=&install,*fs_homepath=&home,*com_sv_running=&server;
enum { CA_DISCONNECTED=1, EXEC_INSERT=1 };
static struct {int state;} cls={CA_DISCONNECTED};
static bool requested=false;
static void Cbuf_ExecuteText(int,const char*){requested=true;}
static void Q_strncpyz(char* target,const char* src,size_t n){strncpy_s(target,n,src,_TRUNCATE);}
#include "st_dlc_files.inc"
using namespace stdlc;
static void require(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
static int findSample(const char* name,int state){
    scan();
    for(int i=0;i<(int)packs.size();++i)if(packs[i].name==name&&packs[i].state==state)return i;
    throw std::runtime_error("Fixture missing");
}
static void act(int id,int op){
    stcRequest_t req={};stcReply_t rep={};req.op=Change;req.a=id;req.b=op;req.c=generation;
    requested=false;require(dispatch(&req,&rep)&&requested,"Action rejected");
    applyPending();std::cout<<result<<std::endl;
}
int main(int argc,char** argv){
    try {
        require(argc==3,"Pass the generated install and profile directories");install.string=argv[1];home.string=argv[2];
        const Path root=absolute(argv[1]),base=root+L"\\base";
        const Path live=base+L"\\fixture.pk3",off=live+L".disabled",stash=root+L"\\SaberTrials\\Removed DLC\\base\\fixture.pk3.disabled";
        auto exists=[](const Path& p){return GetFileAttributesW(p.c_str())!=INVALID_FILE_ATTRIBUTES;};
        require(exists(live)&&!exists(off),"Unexpected initial state");
        auto id=findSample("fixture.pk3",Unmounted);
        require(packs[id].groups&(1<<Weapons),"Weapon category");
        for(auto name:{"fixture.pk3","damaged.pk3"}){
            int i=findSample(name,Unmounted);stcReply_t report={};
            inspect(i,true,&report);
            while(report.a==1)inspect(i,false,&report);
            require(report.a==(name[0]=='d'?3:2),"ZIP payload integrity including CRC");
            i=findSample(name,Unmounted);
            require(packs[i].integrity==report.a,"Retain the verdict when the same file is rescanned");
        }
        id=findSample("fixture.pk3",Unmounted);
        stcRequest_t q={};stcReply_t r={};q.op=Change;q.a=id;q.b=Toggle;q.c=generation;
        cls.state=2;require(!dispatch(&q,&r)&&!requested,"Connection guard");cls.state=CA_DISCONNECTED;
        q.a=findSample("fixture.pk3",Unmounted);q.c=generation;server.integer=1;
        require(!dispatch(&q,&r)&&!requested,"Local host guard");server.integer=0;
        id=findSample("assets0.pk3",Unmounted);q.a=id;q.c=generation;
        for(int op:{Row,AddSelection,Change}){
            q.op=op;
            for(int action:{Toggle,Shelve,Recycle}){
                q.b=action;require(!dispatch(&q,&r),"Retail files must stay hidden and protected");
            }
        }
        require(exists(base+L"\\assets0.pk3"),"Retail package remains installed");
        q.op=Change;q.b=Toggle;
        id=findSample("fixture.pk3",Unmounted);q.a=id;q.c=generation-1;
        require(!dispatch(&q,&r),"Stale selection");
        act(id,Toggle);require(exists(off)&&!exists(live),"Disable");
        act(findSample("fixture.pk3",Disabled),Shelve);require(exists(stash)&&!exists(off),"Shelve");
        require(CopyFileW(stash.c_str(),off.c_str(),TRUE),"Build collision");
        act(findSample("fixture.pk3",Removed),Restore);require(exists(stash)&&exists(off),"Restore must never overwrite");
        require(DeleteFileW(off.c_str()),"Remove synthetic collision");
        act(findSample("fixture.pk3",Removed),Restore);require(exists(off)&&!exists(stash),"Restore disabled source");
        act(findSample("fixture.pk3",Disabled),Toggle);require(exists(live)&&!exists(off),"Re-enable");
        id=findSample("fixture.pk3",Unmounted);auto backup=live+L".test-copy";
        require(MoveFileW(live.c_str(),backup.c_str())&&CopyFileW(backup.c_str(),live.c_str(),TRUE),"Swap fixture");
        act(id,Shelve);require(exists(live),"File identity protection");
        id=findSample("fixture.pk3",Unmounted);act(id,Recycle);
        require(result=="Sent to the Windows Recycle Bin."&&!exists(live),"Windows did not supply a Recycle Bin receipt");
        require(exists(backup)&&!exists(live+L".recycle-recovery"),"Recovery guard");
        Path user=absolute(argv[2]),userFile=user+L"\\base\\profile-only.pk3";
        id=findSample("profile-only.pk3",Unmounted);require(packs[id].location=="Profile / base","Profile origin");
        q={};q.op=Change;q.a=id;q.b=Shelve;q.c=generation;
        require(dispatch(&q,&r)!=0,"Offline request");cls.state=2;applyPending();cls.state=CA_DISCONNECTED;
        require(exists(userFile),"Change cancelled if a connection starts");
        act(findSample("profile-only.pk3",Unmounted),Shelve);
        require(exists(user+L"\\SaberTrials\\Removed DLC\\base\\profile-only.pk3")&&!exists(userFile),"Separate profile shelf");
        act(findSample("profile-only.pk3",Removed),Restore);
        require(exists(userFile)&&!exists(base+L"\\profile-only.pk3"),"Restore to the profile of origin");
        // A collision in a batch must preserve both versions and identify the file.
        int profileIndex=findSample("profile-only.pk3",Unmounted),damagedIndex=-1;
        for(int i=0;i<(int)packs.size();++i)if(packs[i].name=="damaged.pk3")damagedIndex=i;
        require(damagedIndex>=0,"Second batch member");
        Path collision=shelved(packs[profileIndex])+L"\\profile-only.pk3";
        require(CopyFileW(userFile.c_str(),collision.c_str(),TRUE),"Build batch collision");
        q.c=generation;q.op=AddSelection;q.a=profileIndex;q.b=Shelve;requested=false;
        require(dispatch(&q,&r)&&!requested,"Stage without changing files");
        q.op=Change;q.a=damagedIndex;
        require(dispatch(&q,&r)&&requested,"One reload for batch");
        applyPending();
        require(exists(userFile)&&exists(collision)&&!exists(base+L"\\damaged.pk3")
            &&result.find("1 of 2 failed")!=std::string::npos&&result.find("profile-only.pk3")!=std::string::npos,"Partial batch feedback");
        std::cout<<"PASS"<<std::endl;return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
}
