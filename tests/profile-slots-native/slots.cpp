#include "profile_slots.h"
#include "profile_card.h"
#include "avatar_thumbnail.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <vector>
namespace fs=std::filesystem;
using namespace stSlots;

// Use the production per-model key builder with the portable string helpers it needs.
const int MAX_QPATH=64;
static void Q_strncpyz(char *out,const char *in,int size){std::snprintf(out,size,"%s",in);}
static void Q_strcat(char *out,int size,const char *in){size_t n=std::strlen(out);std::snprintf(out+n,size-n,"%s",in);}
static void Q_strlwr(char *text){for(;*text;text++)*text=static_cast<char>(std::tolower(static_cast<unsigned char>(*text)));}
#include "wearable_id.h"
static std::string outfit(const std::string &model){char key[144];ST_OutfitKey(model.c_str(),key,sizeof(key));return key;}
static void check(bool ok,const std::string &message){if(!ok)throw std::runtime_error(message);}
static std::string contents(const fs::path &file){std::ifstream input(file,std::ios::binary);return {std::istreambuf_iterator<char>(input),{}};}
static void write(const fs::path &file,const std::string &text){
    std::ofstream out(file,std::ios::binary|std::ios::trunc);out<<text;check(out.good(),"fixture write failed");
}
static void replace(std::string &s,const std::string &from,const std::string &to) {
    auto pos=s.find(from);check(pos!=std::string::npos,"fixture line missing "+from);s.replace(pos,from.size(),to);
}
static const std::string mod="SaberTrials";
static std::string error;
static Shelf scan(Store &store){Shelf shelf;check(store.scan(shelf,error),error);return shelf;}
static Values setup(int n) {
    stProfileCard card={};std::strcpy(card.region,"JP");std::strcpy(card.clan,"Order");std::strcpy(card.team,"Sun");
    card.badge=n%2?3:2329;card.rgb=n%2?ST_CARD_GOLD:0x2f758c;card.left=n%2;card.styles=7;
    char encoded[ST_CARD_WIRE];STCardWrite(&card,encoded);
    unsigned char rgb[768];std::fill(rgb,rgb+768,static_cast<unsigned char>(n*17));
    char thumbnail[ST_FACE_CHARS];STFaceEncode(rgb,thumbnail);
    const std::string model=n%2?"Jedi_TF/head_a1|torso_a2|lower_a3":"T800/blue";
    const std::string player=n==7?std::string("^0")+char(0xc9)+"toile":u8"^0Étoile ^3"+std::to_string(n);
    Values live={{"name",player},{"model",model},{"st_uniform",n%2?"8":""},
        {outfit(model),n%2?"hat_1,cape-A":"-,hood"},{"char_color_red",std::to_string(10+n)},
        {"saber1","Katana_Blue"},{"saber2",n%2?"single_2":"none"},{"ui_saber_type",n%2?"dual":"staff"},
        {"st_crystal1","010203,-,FF2AC0"},{"st_crystal2","123456"},{"color1","4hat_1"},
        {"saberHand",n%2?"1":"0"},{"saberStances","a03200bbcdee"},{"saberStyleLoadout","6 2 4"},
        {"saberCombatStyle","6"},{"st_trailPrimaryR",std::to_string(n+80)},{"st_trailSecondaryB","231"},
        {"st_trailStyle","10"},{"st_identitySaved",encoded},{"st_identityThumbnail",thumbnail},
        {"st_identityPicture","profiles/st_identity/avatar_24b655ab7821c105.tga"},{"st_identityShared","1"},
        {"st_profileTagline",u8"Seize the dawn 光"},{"st_plateSize","131"},{"st_plateShowEmblem","0"},
        {"st_profileOrbit","145.25"},{"st_profileZoom","1.15"},{"st_profileAutoRotate","0"},
        {"st_jaRGB1","3359299"},{"st_jaStyle1","10"},{"password","secret-fixture"},{"rconpassword","rcon-fixture"},
        {"r_mode","9"},{"rate","12345"},{"bind","scope-fixture"},{"sessionToken","session-fixture"}};
    auto get=[&](const char *key){auto it=live.find(key);return it==live.end()?std::string():it->second;};
    Values result;check(capture(get,outfit,result,error),error);return result;
}
static void seed(Store &store,const fs::path &root) {
    auto first=scan(store);check(first.lastLoaded==-1,"new store remembered a slot");
    for(int i=0;i<Count;i++){
        check(first.slots[i].state==State::Empty,"fixture did not begin empty");
        check(store.save(i,first.slots[i],"Setup "+std::to_string(i+1),setup(i),error),error);
        char file[30];std::snprintf(file,sizeof(file),"profile_%02d.cfg",i+1);
        auto text=contents(root/file);
        for(const char *secret:{"rconpassword","password","sessionToken","r_mode","rate \"","bind \"","secret-fixture","scope-fixture"})
            check(text.find(secret)==std::string::npos,"unrelated setting leaked");
        check(text.find("// end\n")!=std::string::npos,"missing format seal");
    }
    auto shelf=scan(store);Profile last;
    check(store.load(7,shelf.slots[7],last,error),error);
    check(last.name=="Setup 8"&&last.values==setup(7),"last slot values");
    std::cout<<"Created eight independently named CFGs and loaded slot 8.\n";
}
static void restarted(Store &store) {
    auto shelf=scan(store);check(shelf.lastLoaded==7,"last-loaded slot did not survive process restart");
    for(int i=0;i<Count;i++){
        const auto &slot=shelf.slots[i];Profile p;
        check(slot.state==State::Occupied&&slot.profile.name=="Setup "+std::to_string(i+1),"missing restarted slot");
        check(slot.profile.id.size()==32&&slot.profile.modified.size()==20,"missing persisted metadata");
        check(store.load(i,slot,p,error)&&p.values==setup(i),"profile contents changed on disk");
        Values live={{"r_mode","global"},{"rate","global"},{"rconpassword","local-only"},
                     {outfit("Kyle/default"),"helmet,cloak"},{"stpc","untrusted-network-fixture"}};
        auto set=[&](const char *key,const std::string &v){live[key]=v;};
        check(apply(p.values,outfit,set,error),error);
        check(live["name"]==p.values.at("name")&&live[outfit(p.values.at("model"))]==p.values.at("outfit"),"wrong dynamic model outfit");
        check(live["r_mode"]=="global"&&live["rate"]=="global"&&live["rconpassword"]=="local-only"&&
              live["stpc"]=="untrusted-network-fixture"&&live[outfit("Kyle/default")]=="helmet,cloak","global or other model mutated");
    }
    std::cout<<"Restored eight slots and their native per-model outfits in a fresh process.\n";
}
static void operations(Store &store,const fs::path &root) {
    auto shelf=scan(store);
    check(!store.rename(0,shelf.slots[0],"SETUP 2",error),"duplicate profile name accepted");
    check(store.rename(0,shelf.slots[0],u8"Crimson 光",error),error);
    check(!store.save(0,shelf.slots[0],"Stale",setup(1),error),"stale confirmation overwrote a fresh rename");
    shelf=scan(store);std::string id=shelf.slots[0].profile.id;
    check(store.save(0,shelf.slots[0],u8"Crimson 光",setup(3),error),error);
    shelf=scan(store);check(shelf.slots[0].profile.id==id&&shelf.slots[0].profile.values==setup(3),"overwrite lost identity or setup");
    check(store.erase(1,shelf.slots[1],error),error);
    shelf=scan(store);check(store.duplicate(0,shelf.slots[0],1,shelf.slots[1],"Practice",error),error);
    shelf=scan(store);auto copy=shelf.slots[1].profile;
    check(copy.values==setup(3)&&copy.id!=id&&copy.name=="Practice","duplicate shared identity or wrong equipment");
    check(store.duplicate(0,shelf.slots[0],2,shelf.slots[2],"Copy over existing",error),error);
    shelf=scan(store);check(shelf.slots[2].profile.values==setup(3),"duplicate into occupied slot");
    Profile loaded;check(store.load(1,shelf.slots[1],loaded,error),error);
    check(store.erase(1,shelf.slots[1],error),error);
    shelf=scan(store);check(shelf.lastLoaded==-1,"deleted last-loaded profile was still active");
    check(store.save(1,shelf.slots[1],"New player",setup(4),error),error);
    check(scan(store).lastLoaded==-1,"reused slot inherited deleted profile's last-loaded marker");
    const fs::path file=root/"profile_01.cfg",pending=root/"profile_01.cfg.writing";
    const std::string valid=contents(file);
    { // Profile from before Water, then the new style after saving and loading.
        std::string old=valid;
        replace(old,"// st_waterFlow \"1\"\n","");
        replace(old,"// st_waterColor \"0\"\n","");
        write(file,old);
        auto older=scan(store).slots[0];
        check(older.state==State::Occupied && older.profile.values.at("st_trailStyle")=="10" &&
              older.profile.values.at("st_waterFlow")=="1" && older.profile.values.at("st_waterColor")=="0",
              "pre-water profile rejected or changed style");
        std::string water=valid;
        replace(water,"// st_trailStyle \"10\"","// st_trailStyle \"13\"");
        replace(water,"// st_waterFlow \"1\"","// st_waterFlow \"2\"");
        replace(water,"// st_waterColor \"0\"","// st_waterColor \"8\"");
        write(file,water);
        auto after=scan(store).slots[0];
        check(after.state==State::Occupied && after.profile.values.at("st_trailStyle")=="13" &&
              after.profile.values.at("st_waterFlow")=="2" && after.profile.values.at("st_waterColor")=="8",
              "water profile did not reload");
        write(file,valid);
    }
    // A failed replacement never truncates or deletes the committed primary.
    fs::create_directory(pending);shelf=scan(store);
    check(!store.save(0,shelf.slots[0],"Write failure",setup(5),error)&&contents(file)==valid,"failed save destroyed primary");
    fs::remove(pending);
    write(pending,"incomplete");check(scan(store).slots[0].state==State::Occupied&&!fs::exists(pending),"partial file blocked primary");
    write(pending,contents(root/"profile_02.cfg"));check(scan(store).slots[0].profile.id==id&&!fs::exists(pending),"temporary superseded committed primary");
    fs::rename(file,pending);check(scan(store).slots[0].profile.id==id&&fs::is_regular_file(file),"complete orphan transaction did not recover");
    std::vector<std::string> corrupt;
    for(const auto &change:std::vector<std::pair<std::string,std::string>>{
        {"// end","exec secret.cfg\n// end"},{"// end","// rconpassword \"no\"\n// end"},
        {"// end","// model \"kyle\"\n// end"},{"// end\n",""},
        {"// st_profileZoom \"1.15\"","// st_profileZoom \"95\""},
        {"// st_crystal1 \"010203,-,FF2AC0\"","// st_crystal1 \"GG4455\""},
        {"// outfit \"hat_1,cape-A\"","// outfit \"../../outside,hat\""},
        {"// st_identityPicture \"profiles/st_identity/","// st_identityPicture \"../"},
        {"// st_trailStyle \"10\"","// st_trailStyle \"500\""},
        {"// saberStyleLoadout \"6 2 4\"","// saberStyleLoadout \"6 6 2\""},
        {"// modified \"","// modified \"x"},
        {"// st_profileTagline \"","// st_profileTagline \"x; quit "}}) {
        std::string text=valid;replace(text,change.first,change.second);corrupt.push_back(text);
    }
    corrupt.push_back(std::string(38000,'x'));corrupt.push_back(valid+std::string(1,'\0'));
    for(const auto &text:corrupt) {
        write(file,text);shelf=scan(store);check(shelf.slots[0].state==State::Damaged,"altered CFG accepted");
        Profile safe;safe.name="untouched";check(!store.load(0,shelf.slots[0],safe,error)&&safe.name=="untouched","malformed load partially applied");
        check(shelf.slots[1].state==State::Occupied,"one damaged slot hid an independent profile");
    }
    check(store.save(0,shelf.slots[0],"Recovered",setup(1),error),"could not replace damaged slot");
    shelf=scan(store);check(store.erase(0,shelf.slots[0],error),error);
    write(pending,"truncated only save");check(scan(store).slots[0].state==State::Empty&&!fs::exists(pending),"truncated orphan became a slot");
    const auto home=root.parent_path().parent_path();
    Store base(home.u8string(),""),ja(home.u8string(),"japlus");
    check(scan(base).slots[1].profile.name=="New player"&&scan(ja).slots[1].profile.name=="New player","game switch hid the shared slots");
    const auto legacy=home/"japlus"/"profiles";
    fs::create_directories(legacy);
    std::string original=contents(root/"profile_02.cfg"),foreign=original;
    std::string importedId="11111111111111111111111111111111";
    replace(foreign,scan(store).slots[1].profile.id,importedId);
    write(legacy/"profile_02.cfg",foreign);write(legacy/"profile_03.cfg","seta someOtherModValue 4\n");
    auto migrated=scan(ja);
    check(migrated.slots[0].profile.id==importedId&&migrated.slots[0].profile.name=="New player (2)",
          "legacy collision lost a setup or overwrote an occupied slot");
    check(contents(root/"profile_02.cfg")==original&&contents(legacy/"profile_02.cfg")==foreign&&
          contents(legacy/"profile_03.cfg")=="seta someOtherModValue 4\n","migration touched an original or unrelated file");
    check(store.erase(0,scan(base).slots[0],error),error);
    check(scan(ja).slots[0].state==State::Empty,"removed legacy import resurrected on next mod switch");
    const fs::path cleanHome=home/"migration-only",old=cleanHome/"base"/"profiles";
    fs::create_directories(old);write(old/"profile_02.cfg",foreign);write(old/"last_loaded.slot","2 "+importedId+"\n");
    Store importing(cleanHome.u8string(),""),connected(cleanHome.u8string(),"JAPRO");
    check(scan(importing).lastLoaded==1&&scan(connected).slots[1].profile.id==importedId,"legacy last successful load was lost");
    // Two clients which selected the same empty slot must never both commit.
    auto previous=scan(store).slots[0];std::string errorA,errorB;const auto build=setup(4);
    auto opA=std::async(std::launch::async,[&]{return store.save(0,previous,"Concurrent A",build,errorA);});
    auto opB=std::async(std::launch::async,[&]{return base.save(0,previous,"Concurrent B",build,errorB);});
    const bool a=opA.get(),b=opB.get();
    check(a!=b&&scan(ja).slots[0].profile.name==(a?"Concurrent A":"Concurrent B"),"concurrent saves produced a torn or lost slot");
    Store unsafe(home.u8string(),"../base");Shelf unused;
    check(!unsafe.scan(unused,error),"path traversal accepted");
    check(!store.save(-1,Slot(),"Invalid",setup(1),error)&&!store.save(8,Slot(),"Invalid",setup(1),error),"slot outside 1..8 accepted");
    Values tampered=setup(1);tampered["bind"]="bad";int writes=0;
    check(!apply(tampered,outfit,[&](const char *,const std::string &){++writes;},error)&&!writes,"direct invalid apply changed a live setting");
    std::cout<<"Verified create, overwrite, rename, duplicate, delete, concurrent saves, shared Base/JA+ slots, legacy migration, damaged slots, failed saves, recovery and "<<corrupt.size()<<" rejected CFG variants.\n";
}
int main(int argc,char **argv) {
    try {
        check(argc==3,"expected mode and temporary game home");
        fs::path home=fs::u8path(argv[2]);Store store(home.u8string(),mod);
        const auto root=home/mod/"profiles";std::string mode=argv[1];
        if(mode=="create")seed(store,root);
        else if(mode=="restart")restarted(store);
        else if(mode=="operations")operations(store,root);
        else throw std::runtime_error("unknown fixture mode");
        return 0;
    } catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
