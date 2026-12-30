#include "profile_slots.h"
#include "profile_card.h"
#include "avatar_thumbnail.h"
#include "regions.h"
#include "emblem_catalog.h"
#include "st_fx_controls.h"
#include "game/st_stance_policy.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <random>
#include <sstream>
#include <vector>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace stSlots {
namespace {
enum Kind { Text, Display, Model, Hilt, SaberColor, Crystal, Stance, Styles, Outfit, Family, Card,
            Portrait, Thumbnail, Integer, Decimal, Voice };
struct Field { const char *name; Kind kind; int low, high; const char *initial; };
#define ST_SLOT_TRAIL(id, name, value, lo, hi) {#name, Integer, lo, hi, #value},
const Field fields[] = {
    {"name",Display,1,35,"Padawan"}, {"model",Model,0,0,"kyle/default"}, {"outfit",Outfit,0,0,""},
    {"char_color_red",Integer,0,255,"255"}, {"char_color_green",Integer,0,255,"255"},
    {"char_color_blue",Integer,0,255,"255"}, {"st_uniform",Integer,0,8,""},
    {"sex",Voice,0,0,"male"}, {"saber1",Hilt,0,0,"Kyle"}, {"saber2",Hilt,0,0,"none"},
    {"ui_saber_type",Family,0,0,"single"}, {"saberHand",Integer,0,1,"0"},
    {"color1",SaberColor,0,0,"4"}, {"color2",SaberColor,0,0,"4"},
    {"st_crystal1",Crystal,0,0,""}, {"st_crystal2",Crystal,0,0,""},
    {"cg_crystalWhiteCore",Integer,0,1,"0"}, {"cg_saberTrail",Integer,0,2,"1"},
    {"st_trailMode",Integer,-1,2,"-1"},
    {"st_bladeGlow",Integer,0,100,"70"},
    {"st_jaRGB1",Integer,-1,16777215,"-1"}, {"st_jaRGB2",Integer,-1,16777215,"-1"},
    {"st_jaStyle1",Integer,6,10,"6"}, {"st_jaStyle2",Integer,6,10,"6"},
    {"saberStances",Stance,0,0,"000000000000"}, {"saberCombatStyle",Integer,0,6,"0"},
    {"saberStyleLoadout",Styles,0,0,""},
    {"st_identitySaved",Card,0,0,""}, {"st_identityThumbnail",Thumbnail,0,0,""},
    {"st_identityPicture",Portrait,0,0,""}, {"st_identityShared",Integer,0,1,"0"},
    {"st_profileTagline",Text,0,60,""}, {"st_playerNameplates",Integer,0,1,"1"},
    {"st_playerAimCards",Integer,0,1,"1"},
    {"st_plateMode",Integer,0,2,"1"}, {"st_plateStyle",Integer,0,1,"1"},
    {"st_plateSize",Integer,60,160,"100"}, {"st_plateAvatarSize",Integer,60,140,"100"},
    {"st_plateEmblemSize",Integer,60,140,"100"}, {"st_plateOpacity",Integer,20,100,"95"},
    {"st_plateGlow",Integer,0,100,"55"}, {"st_plateRange",Integer,128,2048,"768"},
    {"st_plateOffset",Integer,0,48,"6"}, {"st_plateShowAvatar",Integer,0,1,"1"},
    {"st_plateShowEmblem",Integer,0,1,"1"}, {"st_plateShowName",Integer,0,1,"1"},
    {"st_plateFrame",Integer,0,1,"1"}, {"st_plateIndicator",Integer,0,1,"1"},
    {"st_plateScaleDistance",Integer,0,1,"1"}, {"st_plateFadeDistance",Integer,0,1,"1"},
    {"st_profileOrbit",Decimal,0,36000,"0"}, {"st_profileZoom",Decimal,75,115,"1"},
    {"st_profileAutoRotate",Integer,0,1,"1"},
    ST_TRAIL_CONTROLS(ST_SLOT_TRAIL)
};
#undef ST_SLOT_TRAIL

bool fail(std::string &error, const std::string &message) { error=message; return false; }
bool asciiLetter(char c) { return (c>='a'&&c<='z')||(c>='A'&&c<='Z'); }
bool digit(char c) { return c>='0' && c<='9'; }
bool hex(char c) { return digit(c)||(c>='a'&&c<='f')||(c>='A'&&c<='F'); }
std::string lower(std::string s) {
    for(char &c:s) if(c>='A'&&c<='Z') c=char(c+('a'-'A'));
    return s;
}
bool safeText(const std::string &s, size_t limit, bool colors=false) {
    if(s.size()>limit) return false;
    for(size_t i=0;i<s.size();) {
        unsigned char c=s[i++];
        if(c<128) {
            if(c<32||c==127||c=='"'||c=='\\'||c==';'||(!colors&&c=='^')) return false;
            continue;
        }
        unsigned count=c>=0xc2&&c<=0xdf?1:c>=0xe0&&c<=0xef?2:c>=0xf0&&c<=0xf4?3:0;
        if(!count||i+count>s.size()) return false;
        unsigned cp=c&((1u<<(6-count))-1);
        for(unsigned j=0;j<count;j++) {
            unsigned char part=s[i++]; if((part&0xc0)!=0x80)return false;
            cp=(cp<<6)|(part&63);
        }
        if(cp<0xa0||(count==2&&cp<0x800)||(count==3&&cp<0x10000)||
           (cp>=0xd800&&cp<=0xdfff)||cp>0x10ffff||cp==0x2028||cp==0x2029) return false;
    }
    return true;
}
// SDL converts typed text to Jedi Academy's single-byte font encoding. A
// pasted name may instead contain UTF-8. Preserve both forms byte-for-byte.
bool nativeLabel(const std::string &s,size_t limit,bool colors=false) {
    if(s.size()>limit)return false;
    for(unsigned char c:s)if(c<32||c==127||c=='"'||c=='\\'||c==';'||(!colors&&c=='^'))return false;
    return true;
}
bool atom(const std::string &s) {
    if(s.empty()||s.size()>63||s=="."||s.find("..")!=std::string::npos||
       s.front()==' '||s.back()==' '||s.front()=='.'||s.back()=='.') return false;
    for(char c:s) if(!asciiLetter(c)&&!digit(c)&&c!='_'&&c!='-'&&c!='.'&&c!=' '&&c!='+'&&c!='\'')return false;
    return true;
}
std::vector<std::string> parts(const std::string &s, char delimiter) {
    std::vector<std::string> result;
    size_t start=0, pos;
    do {pos=s.find(delimiter,start);result.push_back(s.substr(start,pos-start));start=pos+1;}while(pos!=std::string::npos);
    return result;
}
bool modelId(const std::string &s) {
    if(s.size()>63) return false;
    auto pair=parts(s,'/');
    if(pair.size()>2||!atom(pair[0]))return false;
    if(pair.size()==1)return true;
    auto skins=parts(pair[1],'|');
    return (skins.size()==1||skins.size()==3)&&std::all_of(skins.begin(),skins.end(),atom);
}
bool wearable(const std::string &s) {
    if(s.empty()||s.size()>14||!asciiLetter(s[0]))return false;
    for(char c:s)if(!asciiLetter(c)&&!digit(c)&&c!='-'&&c!='_')return false;
    return true;
}
bool number(const std::string &s,int low,int high,bool decimal=false) {
    if(s.empty()||s.size()>24)return false;
    size_t i=s[0]=='-'?1:0; bool point=false, hasDigit=false;
    for(;i<s.size();i++) {
        if(decimal&&s[i]=='.'&&!point){point=true;continue;}
        if(!digit(s[i]))return false;
        hasDigit=true;
    }
    if(!hasDigit)return false;
    char *end=nullptr; double value=std::strtod(s.c_str(),&end);
    if(decimal)value*=100;
    return end&&!*end&&std::isfinite(value)&&value>=low-.00001&&value<=high+.00001;
}
bool validField(const Field &f,const std::string &value) {
    if(value.empty()&&!*f.initial)return true;
    switch(f.kind) {
    case Text:return safeText(value,f.high);
    case Display:return value.find_first_not_of(' ')!=std::string::npos&&nativeLabel(value,f.high,true);
    case Model:return modelId(value);
    case Hilt:return atom(value);
    case Family:return value=="single"||value=="dual"||value=="staff";
    case Voice:return value=="male"||value=="female"||value=="neuter";
    case Integer:return number(value,f.low,f.high);
    case Decimal:return number(value,f.low,f.high,true);
    case SaberColor:{
        size_t cut=value.find_first_not_of("0123456789");
        if(value.size()>15||!number(value.substr(0,cut),0,10))return false;
        return cut==std::string::npos||wearable(value.substr(cut));
    }
    case Crystal:{
        auto blades=parts(value,',');
        if(blades.size()>8)return false;
        for(const auto &blade:blades) if(blade!="-"&&(blade.size()!=6||!std::all_of(blade.begin(),blade.end(),hex)))return false;
        return true;
    }
    case Stance:{
        int selected[ST_STANCE_SLOTS];char canonical[ST_STANCE_SLOTS+1];
        if(!ST_StanceParse(value.c_str(),selected))return false;
        ST_StanceFormat(selected,canonical);return lower(value)==canonical;
    }
    case Styles:{
        std::istringstream stream(value);std::string a,b,c,extra;
        return value.size()<=20&&safeText(value,20)&&(stream>>a>>b>>c)&&!(stream>>extra)&&
            a.size()==1&&b.size()==1&&c.size()==1&&number(a,1,6)&&number(b,1,6)&&number(c,1,6)&&a!=b&&a!=c&&b!=c;
    }
    case Outfit:{
        auto pair=parts(value,',');return pair.size()==2&&(pair[0]=="-"||wearable(pair[0]))&&(pair[1]=="-"||wearable(pair[1]));
    }
    case Card:{
        stProfileCard card={};return value.size()<ST_CARD_WIRE&&STCardRead(value.c_str(),&card)&&
            STEmblemFind(card.badge)&&(!card.region[0]||STRegionIndex(card.region)>=0)&&
            nativeLabel(card.clan,ST_CARD_LABEL-1)&&nativeLabel(card.team,ST_CARD_LABEL-1);
    }
    case Portrait:{
        const std::string prefix="profiles/st_identity/avatar_";
        return value.size()==prefix.size()+20&&value.compare(0,prefix.size(),prefix)==0&&
            value.find_first_not_of("0123456789abcdef",prefix.size())==prefix.size()+16&&value.compare(value.size()-4,4,".tga")==0;
    }
    case Thumbnail:{unsigned char rgb[768];return value.size()==ST_FACE_CHARS-1&&STFaceDecode(value.c_str(),rgb);}
    }
    return false;
}
bool validValues(const Values &values,std::string &error) {
    if(values.size()!=sizeof(fields)/sizeof(*fields))return fail(error,"The profile has missing or unrecognized settings.");
    for(const Field &field:fields) {
        auto it=values.find(field.name);
        if(it==values.end()||!validField(field,it->second))return fail(error,std::string("Invalid profile setting: ")+field.name+".");
    }
    return true;
}

bool validDate(const std::string &s) {
    if(s.size()!=20)return false;
    const char *shape="0000-00-00T00:00:00Z";
    for(size_t i=0;i<20;i++)if(shape[i]=='0'?!digit(s[i]):s[i]!=shape[i])return false;
    int y=std::atoi(s.substr(0,4).c_str()),m=std::atoi(s.substr(5,2).c_str()),d=std::atoi(s.substr(8,2).c_str());
    const int days[]={31,28+(y%4==0&&(y%100!=0||y%400==0)),31,30,31,30,31,31,30,31,30,31};
    return y>0&&m>=1&&m<=12&&d>=1&&d<=days[m-1]&&number(s.substr(11,2),0,23)&&
           number(s.substr(14,2),0,59)&&number(s.substr(17,2),0,59);
}
std::string utcNow() {
    std::time_t now=std::time(nullptr);std::tm date={};char stamp[32]={};
#ifdef _WIN32
    if(gmtime_s(&date,&now)!=0)return {};
#else
    if(!gmtime_r(&now,&date))return {};
#endif
    std::strftime(stamp,sizeof(stamp),"%Y-%m-%dT%H:%M:%SZ",&date);return stamp;
}
bool validId(const std::string &s) {return s.size()==32&&s.find_first_not_of("0123456789abcdef")==std::string::npos;}
std::string newId() {
    std::random_device random;
    char id[33];
    for(int i=0;i<4;i++) std::snprintf(id+i*8,9,"%08x",static_cast<unsigned>(random()));
    return id;
}
const char *header="// Saber Trials player profile 1";
std::string encode(const Profile &p) {
    std::string text=std::string(header)+"\n";
    const auto put=[&](const std::string &key,const std::string &value){text+="// "+key+" \""+value+"\"\n";};
    put("id",p.id);put("profile",p.name);put("modified",p.modified);
    for(const Field &field:fields)put(field.name,p.values.at(field.name));
    return text+"// end\n";
}
bool decode(const std::string &text,Profile &result) {
    if(text.empty()||text.size()>32768||text.back()!='\n')return false;
    std::istringstream stream(text);std::string line;Profile next;Values all;
    const auto read=[&](){if(!std::getline(stream,line))return false;if(!line.empty()&&line.back()=='\r')line.pop_back();return true;};
    if(!read()||line!=header)return false;
    while(read()&&line!="// end") {
        size_t split=line.find(" \"",3);
        if(line.compare(0,3,"// ")||split==std::string::npos||line.size()<split+3||line.back()!='"')return false;
        std::string key=line.substr(3,split-3),value=line.substr(split+2,line.size()-split-3);
        const bool label=key=="name"||key=="profile";
        if(!(label?nativeLabel(value,1023,true):safeText(value,1023,true))||!all.emplace(key,value).second)return false;
    }
    if(line!="// end"||read())return false;
    next.id=all["id"];next.name=all["profile"];next.modified=all["modified"];
    all.erase("id");all.erase("profile");all.erase("modified");std::string error;
    // Profiles from before Water omit both controls. Reject partial records.
    if (!all.count("st_waterFlow") && !all.count("st_waterColor") && all.count("st_trailStyle") &&
        all.at("st_trailStyle")!="13") {
        all.emplace("st_waterFlow","1");
        all.emplace("st_waterColor","0");
    }
    if(!validId(next.id)||!validName(next.name)||!validDate(next.modified)||!validValues(all,error))return false;
    next.values=std::move(all);result=std::move(next);return true;
}

#include "profile_slot_files.inc"
}

bool validName(const std::string &s) {
    return !s.empty()&&s.front()!=' '&&s.back()!=' '&&nativeLabel(s,NameBytes);
}
std::string localDate(const std::string &utc) {
    if(!validDate(utc))return {};
    std::tm time={};
    time.tm_year=std::atoi(utc.substr(0,4).c_str())-1900;time.tm_mon=std::atoi(utc.substr(5,2).c_str())-1;
    time.tm_mday=std::atoi(utc.substr(8,2).c_str());time.tm_hour=std::atoi(utc.substr(11,2).c_str());
    time.tm_min=std::atoi(utc.substr(14,2).c_str());time.tm_sec=std::atoi(utc.substr(17,2).c_str());
#ifdef _WIN32
    std::time_t stamp=_mkgmtime(&time);bool ok=stamp>=0&&localtime_s(&time,&stamp)==0;
#else
    std::time_t stamp=timegm(&time);bool ok=stamp>=0&&localtime_r(&stamp,&time);
#endif
    char text[20]={};
    if(ok&&std::strftime(text,sizeof(text),"%Y-%m-%d",&time))return text;
    return utc.substr(0,10);
}
bool capture(const Get &get,const OutfitKey &outfitKey,Values &values,std::string &error) {
    Values next;std::string model=get("model");if(model.empty())model="kyle/default";
    if(!modelId(model))return fail(error,"The equipped model has an invalid name.");
    for(const Field &field:fields) {
        std::string key=std::strcmp(field.name,"outfit")==0?outfitKey(model):field.name;
        std::string value=get(key.c_str());
        next.emplace(field.name,value.empty()?field.initial:value);
    }
    if(!validValues(next,error))return false;
    values=std::move(next);return true;
}
bool apply(const Values &values,const OutfitKey &outfitKey,const Set &set,std::string &error) {
    if(!validValues(values,error))return false;
    const std::string key=outfitKey(values.at("model"));
    for(const Field &field:fields)set(std::strcmp(field.name,"outfit")==0?key.c_str():field.name,values.at(field.name));
    return true;
}

Store::Store(const std::string &home,const std::string &game) {
    const std::string folder=game.empty()?"base":game;
    if(!absoluteHome(home)||!component(folder))return;
    gameDir=home+"/SaberTrials";directory=gameDir+"/profiles";
#ifdef _WIN32
    if(lower(folder)!="sabertrials")legacyGame=home+"/"+folder;
#else
    if(folder!="SaberTrials")legacyGame=home+"/"+folder;
#endif
}
bool Store::scan(Shelf &shelf,std::string &error) const {
    NativeFile lock;return sharedShelf(gameDir,directory,legacyGame,lock,false,shelf,error);
}
bool Store::save(int slot,const Slot &seen,const std::string &name,const Values &values,std::string &error) const {
    NativeFile lock;Shelf shelf;
    if(!slotNumber(slot))return fail(error,"Select a profile slot.");
    if(!validName(name))return fail(error,"Enter a valid profile name.");
    if(!validValues(values,error)||!sharedShelf(gameDir,directory,legacyGame,lock,true,shelf,error)||!expected(shelf,slot,seen,error))return false;
    Profile p;p.id=shelf.slots[slot].profile.id;p.name=name;p.values=values;
    return writeProfile(directory,shelf,slot,p,error);
}
bool Store::rename(int slot,const Slot &seen,const std::string &name,std::string &error) const {
    NativeFile lock;Shelf shelf;
    if(!sharedShelf(gameDir,directory,legacyGame,lock,false,shelf,error)||!existing(shelf,slot,seen,error))return false;
    Profile p=shelf.slots[slot].profile;p.name=name;return writeProfile(directory,shelf,slot,p,error);
}
bool Store::duplicate(int source,const Slot &sourceSeen,int dest,const Slot &destSeen,const std::string &name,std::string &error) const {
    NativeFile lock;Shelf shelf;
    if(source==dest)return fail(error,"Choose a different destination slot.");
    if(!sharedShelf(gameDir,directory,legacyGame,lock,false,shelf,error)||!existing(shelf,source,sourceSeen,error)||
       !expected(shelf,dest,destSeen,error))return false;
    Profile p=shelf.slots[source].profile;p.id.clear();p.name=name;
    return writeProfile(directory,shelf,dest,p,error);
}
bool Store::erase(int slot,const Slot &seen,std::string &error) const {
    NativeFile lock;Shelf shelf;
    if(!sharedShelf(gameDir,directory,legacyGame,lock,false,shelf,error)||!expected(shelf,slot,seen,error))return false;
    if(seen.state==State::Empty)return fail(error,"This slot is empty.");
    const std::string path=slotPath(directory,slot);
    // Leave the previous primary in place if a stale temporary cannot be removed.
    if(inspect(path+".writing").type!=FileType::Missing||!unlinkFile(path))return fail(error,"Could not delete this profile.");
    syncDirectory(directory);return true;
}
bool Store::load(int slot,const Slot &seen,Profile &profile,std::string &error) const {
    NativeFile lock;Shelf shelf;
    if(!sharedShelf(gameDir,directory,legacyGame,lock,false,shelf,error)||!existing(shelf,slot,seen,error))return false;
    const Profile &chosen=shelf.slots[slot].profile;
    if(shelf.lastLoaded!=slot&&!atomicWrite(directory,directory+"/last_loaded.slot",
                                            std::to_string(slot+1)+" "+chosen.id+"\n",error))return false;
    profile=chosen;return true;
}
} // namespace stSlots
