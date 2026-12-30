#pragma once
#include "st_utf8.h"
#include <string>

namespace stemoji {
struct Entry {unsigned first,joined;const char *name;unsigned offset,length;};
static const Entry entries[]={
#include "noto_entries.inc"
};
constexpr int count=sizeof(entries)/sizeof(entries[0]);
inline std::string value(int index){
    const auto &entry=entries[index];
    std::string result;
    auto add=[&](unsigned cp){char bytes[4];int n=ST_UTF8Write(cp,bytes);result.append(bytes,n);};
    add(entry.first);
    if(entry.first==0x2639 || entry.first==0x263a || entry.first==0x2620)add(0xfe0f);
    if(entry.joined){add(0x200d);add(entry.joined);if(entry.joined==0x1f32b)add(0xfe0f);}
    return result;
}
inline int match(const char *s,int &bytes){
    if(static_cast<unsigned char>(*s)<0xe2)return -1;
    int n;
    unsigned first=ST_UTF8Read(s,&n);
    const char *p=s+n;
    unsigned after=ST_UTF8Read(p,&n);
    if(after==0xfe0e)return -1;
    if(after==0xfe0f){p+=n;after=ST_UTF8Read(p,&n);}
    unsigned joined=0;
    if(after==0x200d){
        p+=n;joined=ST_UTF8Read(p,&n);if(!joined)return -1;
        p+=n;after=ST_UTF8Read(p,&n);
        if(after==0xfe0f){p+=n;after=ST_UTF8Read(p,&n);}
    }
    if(after==0x200d || after==0xfe0e || (after>=0x1f3fb && after<=0x1f3ff))return -1;
    for(int i=0;i<count;++i)if(entries[i].first==first && entries[i].joined==joined){
        bytes=int(p-s);return i;
    }
    return -1;
}
inline int nextBytes(const char *s){
    int n=0;
    if(match(s,n)<0)ST_UTF8Read(s,&n);
    return n;
}
inline int previous(const char *s,int cursor){
    const int last=ST_UTF8Previous(s,cursor);
    int start=last,found=last;
    for(int i=0;i<5;i++){
        int n=0;
        if(match(s+start,n)>=0 && start+n==cursor)found=start;
        if(!start)break;
        start=ST_UTF8Previous(s,start);
    }
    return found;
}
inline bool insert(std::string &text,size_t &cursor,int index,size_t limit,bool overwrite=false){
    if(index<0 || index>=count || cursor>text.size())return false;
    const std::string glyph=value(index);
    const size_t remove=overwrite && cursor<text.size()?nextBytes(text.c_str()+cursor):0;
    if(text.size()-remove+glyph.size()>limit)return false;
    text.replace(cursor,remove,glyph);cursor+=glyph.size();return true;
}
}
