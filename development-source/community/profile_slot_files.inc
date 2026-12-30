// Native files here have fixed names under fs_homepath/fs_game/profiles.
// Neither a PK3 search path nor a profile field can supply a filename.
enum class FileType { Missing, Regular, Directory, Other };
struct FileInfo { FileType type; uint64_t size, stamp; };
const size_t maxFileBytes=32768;
#ifdef _WIN32
std::wstring nativePath(const std::string &path) {
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path.c_str(),-1,nullptr,0);
    if(!n)return {};
    std::vector<wchar_t> wide(n);
    if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path.c_str(),-1,wide.data(),n))return {};
    return wide.data();
}
FileInfo inspect(const std::string &path) {
    WIN32_FILE_ATTRIBUTE_DATA data={};
    if(!GetFileAttributesExW(nativePath(path).c_str(),GetFileExInfoStandard,&data)) {
        DWORD error=GetLastError();
        return {error==ERROR_FILE_NOT_FOUND||error==ERROR_PATH_NOT_FOUND?FileType::Missing:FileType::Other,0,0};
    }
    if(data.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DEVICE))return {FileType::Other,0,0};
    return {data.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY?FileType::Directory:FileType::Regular,
            (uint64_t(data.nFileSizeHigh)<<32)|data.nFileSizeLow,
            (uint64_t(data.ftLastWriteTime.dwHighDateTime)<<32)|data.ftLastWriteTime.dwLowDateTime};
}
bool makeDir(const std::string &path){return CreateDirectoryW(nativePath(path).c_str(),nullptr)||inspect(path).type==FileType::Directory;}
bool unlinkFile(const std::string &path){return DeleteFileW(nativePath(path).c_str())!=0;}
bool replaceFile(const std::string &source,const std::string &target) {
    return MoveFileExW(nativePath(source).c_str(),nativePath(target).c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
}
struct NativeFile {
    HANDLE handle=INVALID_HANDLE_VALUE;
    ~NativeFile(){if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);}
    bool lock(const std::string &path) {
        handle=CreateFileW(nativePath(path).c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,
                           FILE_ATTRIBUTE_HIDDEN|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        return regular();
    }
    bool regular() const {
        BY_HANDLE_FILE_INFORMATION info={};
        return handle!=INVALID_HANDLE_VALUE&&GetFileType(handle)==FILE_TYPE_DISK&&GetFileInformationByHandle(handle,&info)&&
               !(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DEVICE));
    }
    bool read(const std::string &path,std::string &text,size_t size) {
        handle=CreateFileW(nativePath(path).c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(!regular())return false;
        std::vector<char> bytes(size+1);DWORD count=0;
        if(!ReadFile(handle,bytes.data(),DWORD(bytes.size()),&count,nullptr)||count!=size)return false;
        text.assign(bytes.data(),count);return true;
    }
    bool writeNew(const std::string &path,const std::string &text,bool &created) {
        handle=CreateFileW(nativePath(path).c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(handle==INVALID_HANDLE_VALUE)return false;
        created=true;DWORD count=0;
        return WriteFile(handle,text.data(),DWORD(text.size()),&count,nullptr)&&count==text.size()&&FlushFileBuffers(handle);
    }
};
#else
FileInfo inspect(const std::string &path) {
    struct stat info={};
    if(lstat(path.c_str(),&info)!=0)return {errno==ENOENT?FileType::Missing:FileType::Other,0,0};
    return {S_ISREG(info.st_mode)?FileType::Regular:S_ISDIR(info.st_mode)?FileType::Directory:FileType::Other,
            static_cast<uint64_t>(info.st_size),static_cast<uint64_t>(info.st_mtime)};
}
bool makeDir(const std::string &path){return mkdir(path.c_str(),0700)==0||inspect(path).type==FileType::Directory;}
bool unlinkFile(const std::string &path){return unlink(path.c_str())==0;}
bool replaceFile(const std::string &source,const std::string &target){return std::rename(source.c_str(),target.c_str())==0;}
struct NativeFile {
    int handle=-1;
    ~NativeFile(){if(handle>=0)close(handle);}
    bool regular()const{struct stat info={};return handle>=0&&fstat(handle,&info)==0&&S_ISREG(info.st_mode);}
    bool lock(const std::string &path) {
        handle=open(path.c_str(),O_RDWR|O_CREAT|O_NOFOLLOW|O_NONBLOCK,0600);
        return regular()&&flock(handle,LOCK_EX|LOCK_NB)==0;
    }
    bool read(const std::string &path,std::string &text,size_t size) {
        handle=open(path.c_str(),O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
        if(!regular())return false;
        std::vector<char> bytes(size+1);size_t used=0;
        while(used<bytes.size()) {
            ssize_t n=::read(handle,bytes.data()+used,bytes.size()-used);
            if(n<0){if(errno==EINTR)continue;return false;}
            if(!n)break;
            used+=static_cast<size_t>(n);
        }
        if(used!=size)return false;
        text.assign(bytes.data(),used);return true;
    }
    bool writeNew(const std::string &path,const std::string &text,bool &created) {
        handle=open(path.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600);
        if(handle<0)return false;
        created=true;size_t done=0;
        while(done<text.size()){
            ssize_t n=::write(handle,text.data()+done,text.size()-done);
            if(n<0&&errno==EINTR)continue;
            if(n<=0)return false;
            done+=static_cast<size_t>(n);
        }
        return fsync(handle)==0;
    }
};
#endif

void syncDirectory(const std::string &path) {
#ifndef _WIN32
    int fd=open(path.c_str(),O_RDONLY|O_DIRECTORY);
    if(fd>=0){fsync(fd);close(fd);}
#else
    (void)path; // MoveFileExW above requests write-through.
#endif
}
bool component(const std::string &s) {
    if(s.size()>63||!atom(s))return false;
    const std::string base=lower(s.substr(0,s.find('.')));
    if(base=="con"||base=="aux"||base=="prn"||base=="nul")return false;
    return !(base.size()==4&&(base.compare(0,3,"com")==0||base.compare(0,3,"lpt")==0)&&base[3]>='1'&&base[3]<='9');
}
bool absoluteHome(const std::string &path) {
    if(path.empty()||path.size()>32000||path.find('\0')!=std::string::npos)return false;
#ifdef _WIN32
    auto slash=[](char c){return c=='/'||c=='\\';};
    return (path.size()>=3&&asciiLetter(path[0])&&path[1]==':'&&slash(path[2]))||
           (path.size()>3&&slash(path[0])&&slash(path[1])&&path[2]!='?'&&path[2]!='.');
#else
    return path[0]=='/';
#endif
}
std::string slotPath(const std::string &dir,int index) {
    char name[24];std::snprintf(name,sizeof(name),"/profile_%02d.cfg",index+1);return dir+name;
}
bool slotNumber(int slot){return slot>=0&&slot<Count;}
// Never truncate a primary file. A verified, fully written temporary file can
// recover an interrupted first save. A committed primary always wins.
void recover(const std::string &path,bool marker=false) {
    const std::string pending=path+".writing";
    const FileInfo staged=inspect(pending);
    if(staged.type!=FileType::Regular)return;
    if(inspect(path).type!=FileType::Missing){unlinkFile(pending);return;}
    std::string text;Profile profile;bool valid=false;
    if(staged.size<=maxFileBytes) {
        NativeFile in;
        if(!in.read(pending,text,size_t(staged.size)))return;
        valid=marker?text.size()==35&&text[0]>='1'&&text[0]<='8'&&text[1]==' '&&text.back()=='\n'&&
            validId(text.substr(2,32)):decode(text,profile);
    }
    if(valid)replaceFile(pending,path);else unlinkFile(pending);
}
bool atomicWrite(const std::string &dir,const std::string &path,const std::string &text,std::string &error) {
    const std::string pending=path+".writing";bool created=false,flushed=false;
    {
        NativeFile file;flushed=file.writeNew(pending,text,created);
    }
    if(!flushed||!replaceFile(pending,path)) {
        if(created)unlinkFile(pending);
        return fail(error,"Could not write the profile. Check the profile folder and available disk space.");
    }
    syncDirectory(dir);return true;
}
Slot readSlot(const std::string &path) {
    const FileInfo info=inspect(path);Slot slot;
    if(info.type==FileType::Missing)return slot;
    slot.state=State::Inaccessible;
    if(info.type!=FileType::Regular)return slot;
    slot.revision=std::to_string(info.stamp)+"/"+std::to_string(info.size)+"/";
    if(info.size>maxFileBytes){slot.state=State::Damaged;return slot;}
    std::string text;NativeFile file;
    if(!file.read(path,text,static_cast<size_t>(info.size)))return slot;
    slot.revision+=text;
    slot.state=decode(text,slot.profile)?State::Occupied:State::Damaged;return slot;
}
int remembered(const std::string &path,const Shelf &shelf) {
    const FileInfo info=inspect(path);std::string data;NativeFile file;
    if(info.type!=FileType::Regular||info.size!=35||!file.read(path,data,35)||data[0]<'1'||data[0]>'8'||
       data[1]!=' '||data[34]!='\n')return -1;
    const int index=data[0]-'1';const Slot &slot=shelf.slots[index];
    return slot.state==State::Occupied&&slot.profile.id==data.substr(2,32)?index:-1;
}
// A held OS lock is released on client shutdown or a crash. It also serializes
// duplicate-name checks and confirmations between two running clients.
bool lockedShelf(const std::string &gameDir,const std::string &dir,NativeFile &lock,bool create,Shelf &shelf,std::string &error) {
    shelf=Shelf();error.clear();
    if(dir.empty())return fail(error,"The game's local profile folder is unavailable.");
    for(const auto &path:{gameDir,dir}) {
        FileType type=inspect(path).type;
        if(type==FileType::Missing&&!create)return true;
        if(type==FileType::Missing&&makeDir(path))continue;
        if(type!=FileType::Directory)return fail(error,"The game's local profile folder cannot be opened.");
    }
    if(!lock.lock(dir+"/.profile_slots.lock"))return fail(error,"The local profile folder is busy or unavailable. Try again.");
    for(int i=0;i<Count;i++){auto path=slotPath(dir,i);recover(path);shelf.slots[i]=readSlot(path);}
    const auto marker=dir+"/last_loaded.slot";recover(marker,true);shelf.lastLoaded=remembered(marker,shelf);
    return true;
}
bool expected(const Shelf &shelf,int index,const Slot &seen,std::string &error) {
    if(!slotNumber(index))return fail(error,"Select a profile slot.");
    const Slot &now=shelf.slots[index];
    if(now.state==State::Inaccessible)return fail(error,"This slot is inaccessible.");
    if(now.state!=seen.state||now.revision!=seen.revision)return fail(error,"This slot changed. Select it again to use the latest version.");
    return true;
}
bool existing(const Shelf &shelf,int index,const Slot &seen,std::string &error) {
    return expected(shelf,index,seen,error)&&(seen.state==State::Occupied||fail(error,"Select a readable saved profile."));
}
bool writeProfile(const std::string &dir,const Shelf &shelf,int index,Profile &p,std::string &error) {
    if(!validName(p.name))return fail(error,"Enter a profile name of up to 40 bytes without leading or trailing spaces.");
    if(!validValues(p.values,error))return false;
    std::string name=lower(p.name);
    for(int i=0;i<Count;i++)if(i!=index&&shelf.slots[i].state==State::Occupied&&lower(shelf.slots[i].profile.name)==name)
        return fail(error,"A profile already uses that name.");
    p.modified=utcNow();
    if(!validDate(p.modified))return fail(error,"The system date could not be read.");
    if(p.id.empty())p.id=newId();
    return atomicWrite(dir,slotPath(dir,index),encode(p),error);
}
// Early builds used the active mod folder. Import only recognized, complete
// Saber Trials records. Leave every source file and occupied destination intact.
bool sharedShelf(const std::string &gameDir,const std::string &dir,const std::string &legacyGame,
                 NativeFile &lock,bool create,Shelf &shelf,std::string &error) {
    if(legacyGame.empty()||inspect(legacyGame).type!=FileType::Directory)
        return lockedShelf(gameDir,dir,lock,create,shelf,error);
    const std::string oldDir=legacyGame+"/profiles";
    if(inspect(oldDir).type!=FileType::Directory)return lockedShelf(gameDir,dir,lock,create,shelf,error);
    Shelf old;bool any=false;
    for(int i=0;i<Count;i++){
        old.slots[i]=readSlot(slotPath(oldDir,i));
        if(old.slots[i].state==State::Occupied)any=true;
    }
    if(!lockedShelf(gameDir,dir,lock,create||any,shelf,error))return false;
    if(!any)return true;
    const int oldActive=remembered(oldDir+"/last_loaded.slot",old);
    for(int i=0;i<Count;i++){
        if(old.slots[i].state!=State::Occupied)continue;
        Profile p=old.slots[i].profile;
        const std::string receipt=dir+"/.imported_"+p.id+".slot";
        recover(receipt,true);
        if(inspect(receipt).type!=FileType::Missing)continue;
        int dest=-1;
        for(int j=0;j<Count;j++)if(shelf.slots[j].state==State::Occupied&&shelf.slots[j].profile.id==p.id)dest=j;
        if(dest<0){
            if(shelf.slots[i].state==State::Empty)dest=i;
            else for(int j=0;j<Count;j++)if(shelf.slots[j].state==State::Empty){dest=j;break;}
            if(dest<0)continue;
            const std::string original=p.name;
            for(int suffix=2;suffix<=Count+1;suffix++){
                bool used=false;
                for(const Slot &s:shelf.slots)if(s.state==State::Occupied&&lower(s.profile.name)==lower(p.name))used=true;
                if(!used)break;
                const std::string tail=" ("+std::to_string(suffix)+")";
                p.name=original.substr(0,NameBytes-tail.size());
                if(safeText(original,NameBytes))while(!p.name.empty()&&!safeText(p.name,NameBytes))p.name.pop_back();
                while(!p.name.empty()&&p.name.back()==' ')p.name.pop_back();
                p.name+=tail;
            }
            const std::string path=slotPath(dir,dest);
            if(!atomicWrite(dir,path,encode(p),error))return false;
            shelf.slots[dest]=readSlot(path);
        }
        if(shelf.lastLoaded<0&&i==oldActive&&inspect(dir+"/last_loaded.slot").type==FileType::Missing){
            if(!atomicWrite(dir,dir+"/last_loaded.slot",std::to_string(dest+1)+" "+p.id+"\n",error))return false;
            shelf.lastLoaded=dest;
        }
        if(!atomicWrite(dir,receipt,std::to_string(i+1)+" "+p.id+"\n",error))return false;
    }
    return true;
}
