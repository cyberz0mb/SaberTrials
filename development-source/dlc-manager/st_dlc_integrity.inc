// Read one file at a time in short slices so that large texture packs can be checked while browsing.
struct CheckResult { BY_HANDLE_FILE_INFORMATION id; int result; };
static std::map<Path,CheckResult> checked;
struct ArchiveCheck {
    unzFile zip=nullptr;
    int row=-1,cursor=UNZ_END_OF_LIST_OF_FILE;
    bool memberOpen=false;
    ZPOS64_T expected=0,read=0,totalFiles=0,completed=0;
};
static ArchiveCheck check;
static void stopCheck(){
    if(check.zip){
        if(check.memberOpen)unzCloseCurrentFile(check.zip);
        unzClose(check.zip);
    }
    check=ArchiveCheck{};
}
static int inspect(int id,bool begin,stcReply_t* reply){
    auto& p=packs[id];
    if(begin){
        stopCheck();check.row=id;check.zip=openPackage(p.path);
        unz_global_info64 info={};
        if(!check.zip||unzGetGlobalInfo64(check.zip,&info)!=UNZ_OK)check.cursor=UNZ_BADZIPFILE;
        else {check.totalFiles=info.number_entry;check.cursor=unzGoToFirstFile(check.zip);}
    }else if(check.row!=id)return 0;
    const auto until=std::chrono::steady_clock::now()+std::chrono::milliseconds(3);
    unsigned char bytes[65536];
    do {
        if(check.cursor!=UNZ_OK)break;
        if(!check.memberOpen){
            unz_file_info64 entry={};
            if(unzGetCurrentFileInfo64(check.zip,&entry,nullptr,0,nullptr,0,nullptr,0)!=UNZ_OK ||
               unzOpenCurrentFile(check.zip)!=UNZ_OK){check.cursor=UNZ_BADZIPFILE;break;}
            check.expected=entry.uncompressed_size;check.read=0;check.memberOpen=true;
        }
        int n=unzReadCurrentFile(check.zip,bytes,sizeof(bytes));
        if(n<0){check.cursor=n;break;}
        check.read+=n;
        if(!n){
            int finish=unzCloseCurrentFile(check.zip);check.memberOpen=false;
            if(finish!=UNZ_OK||check.read!=check.expected){check.cursor=UNZ_BADZIPFILE;break;}
            ++check.completed;check.cursor=unzGoToNextFile(check.zip);
        }
    }while(std::chrono::steady_clock::now()<until);
    reply->status=1;
    if(check.cursor==UNZ_OK){reply->a=1;reply->count=(int)check.completed;reply->b=(int)check.totalFiles;return 1;}
    bool good=check.cursor==UNZ_END_OF_LIST_OF_FILE&&check.completed==check.totalFiles;
    BY_HANDLE_FILE_INFORMATION now={};
    if(identity(p.path,now)&&sameFile(p.id,now)){
        p.integrity=good?2:3;
        checked[normalized(p.path)]={now,p.integrity};
        reply->a=p.integrity;
        Q_strncpyz(reply->text,good?"Integrity check passed.":"Integrity check failed. Replace this PK3 with a fresh copy.",sizeof(reply->text));
    }else Q_strncpyz(reply->text,"File changed during the check. Refresh and try again.",sizeof(reply->text));
    stopCheck();return 1;
}
