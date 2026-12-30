namespace themeFinder {
constexpr int pageSize=6;
static std::string query, summary, labels[pageSize], commands[pageSize], syntax, details[3];
static stcReply_t results[pageSize];
static int page, selected, count;
static bool fresh=true, reload=true;

static bool visible() {
    auto menu=Menu_GetFocused();
    return menu && !Q_stricmp(menu->window.name,"st_command_finder");
}
static void caption(menuDef_t *menu,const char *id,const std::string &s,float available=0) {
    auto item=Menu_FindItemByName(menu,id);
    if(!item)return;
    item->text=s.c_str();
    item->textscale=.74f;
    if(available<=0)available=item->window.rect.w-12;
    int pixels=Text_Width(item->text,item->textscale,item->iMenuFont);
    if(pixels>available)item->textscale*=available/pixels;
    item->textRect.w=0;
}
static void frame() {
    if(!visible()){fresh=reload=true;return;}
    const std::string input=UI_Cvar_VariableString("ui_stFindQuery");
    if(query!=input || fresh) { query=input; page=selected=0; reload=true; }
    if(!reload)return;
    auto menu=Menu_GetFocused();
    count=SSUI_Call(117,fresh?-2:-1,0,0,NULL,query.c_str()).count;
    fresh=reload=false;
    page=std::max(0,std::min(page,(std::max(1,count)-1)/pageSize));
    int start=page*pageSize, available=std::min(count-start,pageSize);
    selected=std::max(0,std::min(selected,available-1));
    summary=count?va("%d-%d of %d",start+1,start+available,count):"No matches. Try a shorter name or another word.";
    caption(menu,"summary",summary);
    for(int i=0;i<pageSize;++i) {
        auto item=Menu_FindItemByName(menu,va("row%d",i));
        auto code=Menu_FindItemByName(menu,va("code%d",i));
        if(!item || !code)continue;
        if(i>=available){item->window.flags&=~WINDOW_VISIBLE;code->window.flags&=~WINDOW_VISIBLE;continue;}
        code->window.flags|=WINDOW_VISIBLE;
        item->window.flags|=WINDOW_VISIBLE;
        results[i]=SSUI_Call(117,start+i);
        auto &r=results[i];
        labels[i]=r.label;
        commands[i]=Q_stricmp(r.name,r.label)?r.name:"";
        caption(menu,item->window.name,labels[i],234);
        caption(menu,code->window.name,commands[i]);
        item->window.style=i==selected ? WINDOW_STYLE_SHADER : WINDOW_STYLE_EMPTY;
        item->window.background=trap->R_RegisterShaderNoMip("gfx/menus/menu_buttonback");
        memcpy(item->window.foreColor,i==selected?colorWhite:classicGold,sizeof(vec4_t));
    }
    for(auto &line:details)line.clear();
    syntax.clear();
    if(available) {
        const auto &r=results[selected];
        syntax=std::string("Console   /")+r.name;
        std::string info=r.help;
        if(info.size()>=3 && info.substr(info.size()-3)==" / ")info.erase(info.size()-3);
        if(*r.text && strcmp(r.text,r.name)){
            std::string usage=r.text;
            size_t at=0;
            while((at=usage.find('|',at))!=std::string::npos){usage.replace(at,1,"   ");at+=3;}
            info+="   "+usage;
        }
        for(auto &line:details) {
            if(info.empty())break;
            size_t len=info.size();
            while(len>1 && Text_Width(info.substr(0,len).c_str(),.74f,FONT_MEDIUM)>486) {
                auto cut=info.find_last_of(" |",len-2);
                if(cut==std::string::npos || cut==0)break;
                len=cut;
            }
            line=info.substr(0,len);
            size_t next=info.find_first_not_of(" |",len);
            info=next==std::string::npos?"":info.substr(next);
        }
        if(!info.empty())details[2]+="...";
    }
    caption(menu,"syntax",syntax);
    for(int i=0;i<3;++i)caption(menu,va("detail%d",i),details[i]);
    for(auto id:{"prev","next"}) {
        auto item=Menu_FindItemByName(menu,id);
        const bool enabled=id[0]=='p'?page>0:start+available<count;
        if(item){if(enabled)item->window.flags|=WINDOW_VISIBLE;else item->window.flags&=~WINDOW_VISIBLE;}
    }
}
static bool action(const char *name) {
    if(!visible())return false;
    if(!strcmp(name,"stFinderKeyboard")) { SPN_Open(true);return true; }
    if(!strcmp(name,"stFinderPrev")) {if(page>0)--page;selected=0;}
    else if(!strcmp(name,"stFinderNext")) {if((page+1)*pageSize<count)++page;selected=0;}
    else if(!strncmp(name,"stFinderRow",11) && name[11]>='0' && name[11]<'0'+pageSize)selected=name[11]-'0';
    else return false;
    reload=true;
    return true;
}
}
