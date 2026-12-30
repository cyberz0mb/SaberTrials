/* Fixed, presentation-only artwork for the personal frontend on foreign servers.
   The normal virtual filesystem resolves first during gameplay. These reads never
   supply maps, player models, modules or arbitrary files to gameplay. */
#include <map>
#include <minizip/unzip.h>
namespace profileArtwork {
struct Entry {const char *path;int pack;};
static const Entry entries[]={
#include "st_profile_asset_paths.inc"
};
struct Archive {
    unzFile file;explicit Archive(const char *path):file(unzOpen(path)){}
    ~Archive(){if(file)unzClose(file);}
};
static std::map<std::string,std::vector<byte>> cache;
static const byte *avatar(const char *path,int *size){
    static const char prefix[]="profiles/st_identity/avatar_";
    size_t start=sizeof(prefix)-1;
    if(strncmp(path,prefix,start)||strlen(path)!=start+20||strspn(path+start,"0123456789abcdef")!=16||strcmp(path+start+16,".tga"))return nullptr;
    auto hit=cache.find(path);if(hit!=cache.end()){*size=(int)hit->second.size();return hit->second.data();}
    const char *const owners[]={"SaberTrials","base","japlus"};
    constexpr int bytes=18+256*256*4;
    for(const char *owner:owners){
        FILE *f=fopen(FS_BuildOSPath(Cvar_VariableString("fs_homepath"),owner,path),"rb");
        if(!f)continue;
        byte header[18]={};bool valid=fread(header,1,18,f)==18&&header[0]==0&&header[1]==0&&header[2]==2&&
            header[12]==0&&header[13]==1&&header[14]==0&&header[15]==1&&header[16]==32&&header[17]==0x28;
        std::vector<byte> data;
        if(valid){data.resize(bytes);memcpy(data.data(),header,18);
            valid=fread(data.data()+18,1,bytes-18,f)==bytes-18&&fgetc(f)==EOF;}
        fclose(f);
        if(valid){auto entry=cache.emplace(path,std::move(data)).first;*size=bytes;return entry->second.data();}
    }
    return nullptr;
}
static const byte *find(const char *path,int *size){
    if(!path)return nullptr;
    if(!strncmp(path,"profiles/",9))return avatar(path,size);
    const Entry *entry=std::lower_bound(std::begin(entries),std::end(entries),path,
        [](const Entry &e,const char *p){return Q_stricmp(e.path,p)<0;});
    if(entry==std::end(entries)||Q_stricmp(entry->path,path))return nullptr;
    auto cached=cache.find(entry->path);
    if(cached!=cache.end()){*size=(int)cached->second.size();return cached->second.data();}
    static const char *const names[]={"zzzzzzzz_sabertrials_main.pk3","zzzz_st_profile_emblems_local.pk3","zzzzzzzzz_sabertrials_rich.pk3"};
    Archive archive(FS_BuildOSPath(Cvar_VariableString("fs_basepath"),"SaberTrials",names[entry->pack]));
    unzFile zip=archive.file;
    if(!zip||unzLocateFile(zip,entry->path,2)!=UNZ_OK)return nullptr;
    unz_file_info info={};
    if(unzGetCurrentFileInfo(zip,&info,nullptr,0,nullptr,0,nullptr,0)!=UNZ_OK||
       !info.uncompressed_size||info.uncompressed_size>4*1024*1024||unzOpenCurrentFile(zip)!=UNZ_OK)return nullptr;
    std::vector<byte> bytes(info.uncompressed_size);int total=0;
    while(total<(int)bytes.size()){
        int n=unzReadCurrentFile(zip,bytes.data()+total,(unsigned)(bytes.size()-total));
        if(n<=0)break;total+=n;
    }
    int closed=unzCloseCurrentFile(zip);
    if(closed!=UNZ_OK||total!=(int)bytes.size())return nullptr;
    auto stored=cache.emplace(entry->path,std::move(bytes)).first;
    *size=total;return stored->second.data();
}
static void reset(){cache.clear();}
}
