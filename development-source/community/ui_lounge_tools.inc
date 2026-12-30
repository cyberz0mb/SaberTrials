static int emojiPage=0;
static constexpr int emojiPageSize=24,emojiPages=(stemoji::count+emojiPageSize-1)/emojiPageSize;
static const char *languageNames[]={"Detect automatically","English","Spanish","Russian","Japanese","Chinese (Simplified)",
    "Chinese (Traditional)","Arabic","German","French","Italian","Portuguese","Portuguese (Brazil)","Korean",
    "Hindi","Polish","Turkish","Ukrainian","Dutch","Swedish","Finnish"};
static void loungeOptions(){
    static bool initialized;
    if(initialized)return;
    initialized=true;
    trap->Cvar_Create("st_loungeTranslate","0",CVAR_ARCHIVE);
    trap->Cvar_Create("st_loungeFrom","0",CVAR_ARCHIVE);
    trap->Cvar_Create("st_loungeTo","1",CVAR_ARCHIVE);
    trap->Cvar_Create("st_loungeOriginal","1",CVAR_ARCHIVE);
}
static void drawEmojis(){
    label(165,130,320,22,"Choose an emoji",smCyan,.71f);
    const char *hover="";
    for(int i=0;i<emojiPageSize && i+emojiPage*emojiPageSize<stemoji::count;++i){
        const int index=i+emojiPage*emojiPageSize;
        float x=165+(i%8)*54.f,y=157+(i/8)*42.f;bool hot=hit(EmojiFirst+i,x,y,50,37);
        RUI_Control(x,y,50,37,"field",false,hot);
        label(x,y,50,37,stemoji::value(index).c_str(),smWhite,1.3f,ITEM_ALIGN_CENTER);
        if(hot)hover=stemoji::entries[index].name;
    }
    label(165,287,275,20,hover,muted,.61f);
    if(emojiPage)button(EmojiPrev,448,284,42,24,"<");
    label(491,284,68,24,va("%d / %d",emojiPage+1,emojiPages),muted,.65f,ITEM_ALIGN_CENTER);
    if(emojiPage+1<emojiPages)button(EmojiNext,562,284,42,24,">");
}
static void drawLanguages(){
    const int source=Com_Clampi(0,20,int(trap->Cvar_VariableValue("st_loungeFrom")));
    const int target=Com_Clampi(1,20,int(trap->Cvar_VariableValue("st_loungeTo")));
    if(langMenu){
        label(165,128,330,22,langMenu==1?"Message language":"Translate into",smCyan,.72f);
        const int first=langMenu==1?0:1;
        for(int i=first;i<=20;++i){
            int n=i-first;
            button(LangFirst+i,165+(n%4)*110.f,154+(n/4)*26.f,106,24,languageNames[i],i==(langMenu==1?source:target));
        }
        return;
    }
    bool enabled=trap->Cvar_VariableValue("st_loungeTranslate")!=0,original=trap->Cvar_VariableValue("st_loungeOriginal")!=0;
    button(LangToggle,165,141,210,29,enabled?"Translate chat: On":"Translate chat: Off",enabled);
    button(ShowOriginal,386,141,219,29,original?"Show original: On":"Show original: Off",original);
    label(165,181,209,19,"From",muted,.60f);label(386,181,216,19,"Translate into",muted,.60f);
    button(LangFrom,165,204,210,29,languageNames[source]);button(LangTo,386,204,219,29,languageNames[target]);
    label(165,251,436,25,"Incoming messages are translated on this PC.",muted,.66f);
    if(enabled && translationState<0)label(165,280,436,20,translationState==-3?"This language pack is missing.":"Local translator unavailable.",smGold,.6f);
}
static void runSearch(bool newQuery){
    if(newQuery){submittedQuery=gifQuery;gifOffset=0;}
    pickerItems.clear();
    if(useCatalog)STLoungeSearchStart(submittedQuery,gifOffset);
}
static uint64_t catalogID(const std::string &url){
    uint64_t key=14695981039346656037ULL;
    for(unsigned char c:url){key^=c;key*=1099511628211ULL;}
    return key|(uint64_t(1)<<63);
}
static void drawPicker(){
    button(CatalogGIFs,165,128,87,23,"GIPHY",useCatalog);
    button(ChatGIFs,256,128,108,23,"From lounge",!useCatalog);
    if(useCatalog){
        if(!giphyMark)giphyMark=STLoungeGiphyMark();
        if(giphyMark){
            float h=13,w=h*200/26*pixelAspect();
            trap->R_SetColor(NULL);trap->R_DrawStretchPic(495-w,131,w,h,0,0,200.f/256,26.f/32,giphyMark);
        }else label(366,128,126,23,"Powered by GIPHY",muted,.60f);
    }
    bool hot=hit(GifQuery,165,157,258,25);RUI_Control(165,157,258,25,"field",editing==GifQuery,hot);
    std::string edit=gifQuery;
    if(editing==GifQuery && !(uiInfo.uiDC.realTime/500%2))edit+="|";
    label(170,157,248,25,edit.empty()?"Search GIFs":edit.c_str(),edit.empty()?muted:smWhite,.66f);
    button(RunQuery,427,157,83,25,"Search");
    bool more=false;std::string notice;
    pickerItems.clear();
    if(useCatalog){
        const auto &results=STLoungeSearchPoll();notice=results.status;more=results.more;
        for(const auto &r:results.items)pickerItems.push_back({catalogID(r.share),r.title,r.preview,r.share});
    }else{
        std::vector<SharedGIF> matches;const auto term=lowerASCII(submittedQuery);
        for(auto it=sharedGIFs.rbegin();it!=sharedGIFs.rend();++it){
            if(it->share.empty() || lowerASCII(it->title+" "+it->share).find(term)==std::string::npos)continue;
            if(std::none_of(matches.begin(),matches.end(),[&](const SharedGIF &v){return it->share==v.share;}))matches.push_back(*it);
        }
        gifOffset=std::min(gifOffset,matches.empty()?0:6*((int(matches.size())-1)/6));
        for(int n=gifOffset;n<int(matches.size()) && n<gifOffset+6;++n)pickerItems.push_back(matches[n]);
        more=gifOffset+6<int(matches.size());
        if(matches.empty())notice="No matching GIF links in lounge history.";
    }
    if(gifOffset)button(SearchPrev,515,157,43,25,"<");
    if(more)button(SearchNext,563,157,43,25,">");
    if(!notice.empty())label(165,201,434,32,notice.c_str(),muted,.68f);
    for(int i=0;i<int(pickerItems.size());++i){
        const auto &r=pickerItems[i];float x=165+(i%3)*148.f,y=187+(i/3)*65.f;
        bool hot=hit(GifFirst+i,x,y,144,62);
        UI_FillRect(x,y,144,62,hot?rule:shadow);
        mediaTile(r.id,r.media,x+2,y+1,140,45,y+1,y+46,true);
        label(x+3,y+46,138,15,r.title.c_str(),hot?smGold:smWhite,.51f,ITEM_ALIGN_CENTER);
    }
}
static void openTool(LoungeTool next){
    tool=tool==next?LoungeTool::None:next;langMenu=0;dragHistory=false;status.clear();
    if(tool==LoungeTool::GIFs){useCatalog=STLoungeHasCatalog();runSearch(true);editing=GifQuery;focus=GifQuery;}
}
static bool loungeAction(int id){
    if(page!=Lounge && page!=Community)return false;
    if(id>=EmojiFirst && id<EmojiFirst+emojiPageSize && tool==LoungeTool::Emoji){
        size_t end=messageDraft.size();
        if(!stemoji::insert(messageDraft,end,emojiPage*emojiPageSize+id-EmojiFirst,300)){status="Message is full.";return true;}
        tool=LoungeTool::None;focus=editing=Compose;return true;
    }
    if(id>=GifFirst && id<GifFirst+int(pickerItems.size()) && tool==LoungeTool::GIFs){
        const auto &link=pickerItems[id-GifFirst].share;
        std::string draft=messageDraft+(messageDraft.empty()?"":" ")+link;
        if(draft.size()>300){status="Make room in your message for the GIF link.";return true;}
        messageDraft=std::move(draft);tool=LoungeTool::None;focus=Send;return true;
    }
    if(id>=LangFirst && id<=LangFirst+20 && tool==LoungeTool::Language && langMenu){
        int i=id-LangFirst;if(langMenu==1 || i>0)trap->Cvar_Set(langMenu==1?"st_loungeFrom":"st_loungeTo",va("%d",i));
        langMenu=0;return true;
    }
    switch(id){
    case Giphy:openTool(LoungeTool::GIFs);break;
    case PickEmoji:openTool(LoungeTool::Emoji);break;
    case EmojiPrev:emojiPage=std::max(0,emojiPage-1);break;
    case EmojiNext:emojiPage=std::min(emojiPages-1,emojiPage+1);break;
    case Languages:openTool(LoungeTool::Language);break;
    case BrowseGiphy:STLoungeOpenGiphy();break;
    case CloseTools:if(langMenu)langMenu=0;else tool=LoungeTool::None;break;
    case CatalogGIFs:case ChatGIFs:useCatalog=id==CatalogGIFs;runSearch(true);break;
    case RunQuery:runSearch(true);break;
    case GifQuery:editing=focus=GifQuery;replaceText=false;break;
    case SearchPrev:case SearchNext:gifOffset=std::max(0,gifOffset+(id==SearchNext?6:-6));runSearch(false);break;
    case LangFrom:case LangTo:langMenu=id==LangFrom?1:2;break;
    case LangToggle:case ShowOriginal:{
        const char *name=id==LangToggle?"st_loungeTranslate":"st_loungeOriginal";
        trap->Cvar_Set(name,trap->Cvar_VariableValue(name)?"0":"1");break;}
    default:return false;
    }
    return true;
}
