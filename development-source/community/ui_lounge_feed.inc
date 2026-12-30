struct LoungeRow {uint64_t id; std::string author,text,media; int top,height;};
struct SharedGIF {uint64_t id; std::string title,media,share;};
enum class LoungeTool {None, GIFs, Emoji, Language};
static LoungeTool tool=LoungeTool::None;
static std::vector<LoungeRow> loungeRows;
static std::vector<SharedGIF> sharedGIFs;
static std::vector<uint64_t> seenLines;
static std::string gifQuery,submittedQuery;
static bool useCatalog=false,dragHistory=false,stickToBottom=true;
static float historyY=0,thumbGrab=0;
static int historyMax=0,gifOffset=0,langMenu=0,translationState=0,giphyMark=0;
static int lastRead=-1;
static std::vector<SharedGIF> pickerItems;
static constexpr int feedTop=136,feedHeight=180;
static constexpr float scrollX=601,scrollWidth=9;
static void resetLoungeView(){
    tool=LoungeTool::None;dragHistory=false;stickToBottom=true;historyY=0;historyMax=0;
    lastRead=-1;loungeRows.clear();seenLines.clear();sharedGIFs.clear();pickerItems.clear();
    gifQuery.clear();submittedQuery.clear();gifOffset=0;langMenu=0;giphyMark=0;
}
static float thumbSize(){
    return std::max(16.f,float(feedHeight*feedHeight)/(feedHeight+historyMax));
}
static void setHistoryY(float y){
    historyY=Com_Clamp(0.f,float(historyMax),y);stickToBottom=historyY>=historyMax-.5f;
}
static float thumbPosition(){
    return feedTop+(historyMax?historyY/historyMax*(feedHeight-thumbSize()):0);
}
static void moveThumb(){
    if(historyMax)setHistoryY((uiInfo.uiDC.cursory-feedTop-thumbGrab)*historyMax/(feedHeight-thumbSize()));
}
static bool grabThumb(){
    if(tool!=LoungeTool::None || !historyMax || !over(scrollX-3,feedTop,scrollWidth+6,feedHeight))return false;
    float grab=uiInfo.uiDC.cursory-thumbPosition();
    thumbGrab=grab>=0 && grab<=thumbSize()?grab:thumbSize()/2;
    dragHistory=true;moveThumb();return true;
}
static std::string loungeClean(const char *text){
    std::string s;for(;*text;++text){unsigned char c=*text;if(c>=32 && c!=127 && c!='^')s+=*text;else if(c=='\n')s+=' ';}
    return s;
}
static std::string lowerASCII(std::string s){for(char &c:s)if(c>='A' && c<='Z')c+=32;return s;}
static void mediaTile(uint64_t id,const std::string &source,float x,float y,float w,float h,float top,float bottom,bool center){
    STLoungeTile tile;
    const char *hint=STLoungeFrame(id,source,uiInfo.uiDC.realTime,RUI_Motion(),tile);
    if(hint){
        if(y+10>=top && y+30<=bottom)label(x,y+10,w,20,hint,muted,.56f);
        return;
    }
    const float ratio=pixelAspect()*tile.width/tile.height;
    const float width=std::min(w,h*ratio),height=width/ratio;
    if(center)x+=(w-width)/2;
    y+=(h-height)/2;
    const float start=std::max(y,top),end=std::min(y+height,bottom);
    if(end<=start)return;
    trap->R_SetColor(NULL);
    trap->R_DrawStretchPic(x,start,width,end-start,0,(start-y)/height,1,(end-y)/height,tile.shader);
}
static void wrapLoungeText(uint64_t id,std::string &author,const std::string &text,int &height){
    std::istringstream words(text);std::string line,word;
    auto emit=[&](){loungeRows.push_back({id,author,line,{},height,23});height+=23;author.clear();line.clear();};
    while(words>>word){
        if(!line.empty() && RUI_Width((line+" "+word).c_str(),.64f)>338)emit();
        // Long unbroken links, names and CJK lines wrap at UTF-8 boundaries.
        if(RUI_Width(word.c_str(),.64f)>338){
            for(size_t i=0;i<word.size();){
                size_t j=i+stemoji::nextBytes(word.c_str()+i);
                auto glyph=word.substr(i,j-i);
                if(!line.empty() && RUI_Width((line+glyph).c_str(),.64f)>338)emit();
                line+=glyph;i=j;
            }
        }else{if(!line.empty())line+=' ';line+=word;}
    }
    if(!line.empty())emit();
}
static void collectLounge(const STCommunitySocial *a){
    const int now=uiInfo.uiDC.realTime;
    if(lastRead>=0 && now>=lastRead && now-lastRead<120){
        if(dragHistory)moveThumb();
        return;
    }
    lastRead=now;
    uint64_t anchor=0;float anchorOffset=0;int oldGroup=0;
    if(!stickToBottom && !dragHistory)for(auto &r:loungeRows){
        if(anchor!=r.id){anchor=r.id;oldGroup=r.top;}
        if(r.top+r.height>historyY){anchorOffset=historyY-oldGroup;break;}
    }
    loungeRows.clear();sharedGIFs.clear();translationState=0;
    struct Message {uint64_t id;std::string author,body;};
    static std::vector<Message> messages;messages.clear();
    a->lines([](uint64_t id,const char *author,const char *body){messages.push_back({id,loungeClean(author),loungeClean(body)});});
    const bool translate=trap->Cvar_VariableValue("st_loungeTranslate")!=0;
    const int from=int(trap->Cvar_VariableValue("st_loungeFrom")),to=int(trap->Cvar_VariableValue("st_loungeTo"));
    const bool original=trap->Cvar_VariableValue("st_loungeOriginal")!=0;
    int height=0;
    for(auto &m:messages){
        const std::string marker="[Media in Discord]";
        bool extra=m.body.size()>=marker.size() && !m.body.compare(m.body.size()-marker.size(),marker.size(),marker);
        if(extra)m.body.resize(m.body.size()-marker.size());
        std::string author=m.author,body,source,link,word;std::istringstream words(m.body);
        while(words>>word){
            if(source.empty()){source=STLoungeGIF(word);if(!source.empty()){link=word;continue;}}
            if(!body.empty())body+=' ';body+=word;
        }
        if(extra && source.empty())source="discord";
        if(!source.empty()){
            std::string title=body;
            if(title.empty() && !link.empty()){
                title=link.substr(0,link.find('?'));title=title.substr(title.rfind('/')+1);
                std::replace(title.begin(),title.end(),'-',' ');
            }
            if(title.empty())title="Shared GIF";
            sharedGIFs.push_back({m.id,title+" / "+author,source,link});
        }
        if(!body.empty()){
            std::string translated;
            if(translate){
                bool visible=std::find(seenLines.begin(),seenLines.end(),m.id)!=seenLines.end();
                int state=STLoungeTranslate(m.id,body,from,to,visible,translated);
                if(state<0)translationState=state;
            }
            if(translated.empty() || original)wrapLoungeText(m.id,author,body,height);
            if(!translated.empty() && (!original || translated!=body))wrapLoungeText(m.id,author,translated,height);
        }
        if(!source.empty()){loungeRows.push_back({m.id,author,{},source,height,72});height+=72;}
    }
    historyMax=std::max(0,height-feedHeight);
    if(stickToBottom)historyY=float(historyMax);
    else if(anchor)for(const auto &r:loungeRows)if(r.id==anchor){historyY=r.top+anchorOffset;break;}
    historyY=Com_Clamp(0.f,float(historyMax),historyY);
    if(dragHistory)moveThumb();
}
static void drawFeed(){
    seenLines.clear();
    for(const auto &r:loungeRows){
        const float y=feedTop+r.top-historyY,end=feedTop+feedHeight;
        if(y+r.height<=feedTop || y>=end)continue;
        seenLines.push_back(r.id);
        if(y>=feedTop-1 && y+20<=end){
            label(164,y,82,20,r.author.c_str(),smGold,.60f);
            if(r.media.empty())label(250,y,345,20,r.text.c_str(),smWhite,.64f);
        }
        if(!r.media.empty())mediaTile(r.id,r.media,250,y,342,68,feedTop,end,false);
    }
    if(loungeRows.empty())label(165,151,430,23,"Start the conversation.",muted,.70f);
    UI_FillRect(scrollX+2,feedTop,scrollWidth-4,feedHeight,rule);
    UI_FillRect(scrollX,thumbPosition(),scrollWidth,thumbSize(),historyMax?(dragHistory?smGold:smCyan):muted);
}

