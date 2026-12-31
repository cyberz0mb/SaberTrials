#include "st_dlc_api.h"
#include <set>
namespace dlcMenu {
using namespace stdlc;
struct RowData { int id,state,groups,rank,shared,integrity;bool writable;std::string name,location,note; };
static std::vector<RowData> rows;
static std::vector<int> visible;
static const int pageSize=9, rowHeight=22;
// The refreshed page starts below its title and ends with its actions.
static int at(int y){return themeClassic?y:y<=315?y+25:y<390?y+18:y+13;}
static int edge(){return themeClassic?20:24;}
#define listTop at(103)
static int group=All, filter=0, generation=0, selected=0, first=0, focus=0;
// Marks refer to sorted row indexes for the lifetime of this inventory.
static std::set<int> marks;
static int anchor=0,dragOffset=-1,tipRow=-1,tipPage=0;
static stcReply_t tip={};
static int confirm=-1, conflict=-1, providerOffset=0, providerCount=0;
static bool accept=false;
static bool open=false,checkedReturn=false;
static bool editing=false,replaceSearch=false;
static int caret=0,checking=-1;
static std::string query;
static std::string message,asset,providerNames[3];
static const vec4_t background={.018f,.043f,.060f,1},panel={.032f,.082f,.104f,1},
    highlight={.047f,.17f,.205f,1},line={.1f,.31f,.36f,1},muted={.65f,.78f,.81f,1};
static const char* const filters[]={"All states","Enabled","Disabled","Removed","Unmounted"};
static stcReply_t call(int op,int a=0,int b=0,int position=0){
    stcRequest_t q={};stcReply_t r={};q.op=op;q.a=a;q.b=b;q.c=generation;
    if(op==Conflict)Com_sprintf(q.name,sizeof(q.name),"%d",position);
    if(op==Change){Com_sprintf(q.text,sizeof(q.text),"%d %d %d %d",group,filter,selected,focus);Q_strncpyz(q.name,query.c_str(),sizeof(q.name));}
    trap->Controls(&q,&r);return r;
}
static bool allowed(){
    auto* m=Menu_GetFocused();if(!SMUI_IsRoot(m))return false;
    uiClientState_t s={};trap->GetClientState(&s);
    return s.connState==CA_DISCONNECTED && trap->Cvar_VariableValue("sv_running")==0;
}
static void bound(){
    selected=Com_Clampi(0,std::max(0,(int)visible.size()-1),selected);
    first=Com_Clampi(std::max(0,selected-pageSize+1),selected,first);
    first=std::min(first,std::max(0,(int)visible.size()-pageSize));
}
static void selectRow(int index,bool toggle=false,bool range=false){
    if(visible.empty())return;
    selected=Com_Clampi(0,(int)visible.size()-1,index);
    if(!toggle)marks.clear();
    if(range){
        for(int i=std::min(anchor,selected);i<=std::max(anchor,selected);++i)marks.insert(visible[i]);
    }else{
        anchor=selected;
        if(!toggle||!marks.erase(visible[selected]))marks.insert(visible[selected]);
    }
    bound();
}
static std::string searchKey(std::string text){
    for(char& c:text){if(c>='A'&&c<='Z')c+=32;else if(c=='_'||c=='-'||c=='.'||c=='/'||c=='\\')c=' ';}
    return text;
}
static bool matches(const RowData& r){
    if(query.empty())return true;
    auto name=searchKey(r.name+" "+r.location+" "+states[r.state]);
    for(int g=1;g<Groups;++g)if(r.groups&(1<<g))name+=" "+searchKey(groupNames[g]);
    if(r.shared)name+=" conflict overlap";
    if(!r.note.empty()||r.integrity==3)name+=" broken damaged unreadable";
    auto words=searchKey(query);
    for(size_t start=words.find_first_not_of(' ');start!=std::string::npos;){
        size_t end=words.find(' ',start);
        if(name.find(words.substr(start,end-start))==std::string::npos)return false;
        if(end==std::string::npos)break;start=words.find_first_not_of(' ',end);
    }
    return true;
}
static void filterRows(){
    visible.clear();marks.clear();dragOffset=tipRow=-1;anchor=0;
    for(int i=0;i<(int)rows.size();++i){auto& r=rows[i];
        if(group!=All&&!(r.groups&(1<<group)))continue;
        if(filter && r.state!=filter-1)continue;
        if(!matches(r))continue;
        visible.push_back(i);
    }
    selected=first=0;selectRow(0);
}
static bool load(){
    auto r=call(Open);message=r.text;if(!r.status)return false;
    generation=r.a;rows.clear();confirm=conflict=checking=-1;
    for(int i=0;i<r.count;++i){auto v=call(Row,i);if(v.status)rows.push_back({i,v.a,v.b,v.c,v.count,(int)v.number,v.dirty!=0,v.text,v.label,v.help});}
    std::stable_sort(rows.begin(),rows.end(),[](const RowData& a,const RowData& b){return Q_stricmp(a.name.c_str(),b.name.c_str())<0;});
    filterRows();open=true;return true;
}
static void close(){open=editing=false;confirm=conflict=checking=dragOffset=tipRow=-1;query.clear();focus=0;rows.clear();visible.clear();marks.clear();call(Close);}
static RowData* current(){return visible.empty()?nullptr:&rows[visible[selected]];}
static bool hover(int x,int y,int w,int h){return uiInfo.uiDC.cursorx>=x && uiInfo.uiDC.cursorx<x+w && uiInfo.uiDC.cursory>=y && uiInfo.uiDC.cursory<y+h;}
static const int trackHeight=pageSize*rowHeight-1;
static int maxScroll(){return std::max(0,(int)visible.size()-pageSize);}
static int thumbHeight(){return std::max(12,trackHeight*pageSize/(int)visible.size());}
static int thumbTop(){return listTop+(trackHeight-thumbHeight())*first/maxScroll();}
static void dragToCursor(){
    if(dragOffset<0||!maxScroll())return;
    int travel=trackHeight-thumbHeight();
    int pixels=Com_Clampi(0,travel,uiInfo.uiDC.cursory-listTop-dragOffset);
    first=(int)(((long long)pixels*maxScroll()+travel/2)/travel);
}
static int hoveredWarning(){
    if(dragOffset>=0||confirm>=0||conflict>=0||!hover(514,listTop,92,trackHeight))return -1;
    int slot=(uiInfo.uiDC.cursory-listTop)/rowHeight;
    if(first+slot>=(int)visible.size())return -1;
    int row=visible[first+slot];const auto& p=rows[row];
    return p.shared||p.integrity==3||!p.note.empty()?row:-1;
}
static void label(float x,float y,float w,float size,const std::string& s,const float* color){
    RUI_ButtonLabel(x-1,y,w+2,19,size,s.c_str(),color,ITEM_ALIGN_LEFT,1);
}
static void box(int x,int y,int w,int h,const std::string& s,bool on=false,bool enabled=true){
    bool lit=enabled&&(on||hover(x,y,w,h));
    if(!themeClassic){
        // Buttons are as wide as their words; the space around them still answers.
        const float width=std::min(float(w),std::max(54.f,RUI_Width(s.c_str(),.66f)+28));
        shell::button({x+(x>300&&x+w>600?w-width:0.f),float(y),width,float(h)},s.c_str(),lit,false,on,enabled,.66f);
        return;
    }
    RUI_Control(x,y,w,h,"button",on,lit&&!on);
    RUI_ButtonLabel(x,y,w,h,.68f,s.c_str(),enabled?(on?smGold:smWhite):muted);
}
static const vec4_t green={.30f,1.f,.53f,1},red={1.f,.32f,.36f,1},yellow={1.f,.80f,.23f,1};
static void icon(const char* name,float cx,float y,float h,const float* color){
    char path[MAX_QPATH];Com_sprintf(path,sizeof(path),"ui/assets/sabertrials/dlc/%s",name);SMUI_Icon(path,cx,y,h,color);
}
static void checkFile(int id,bool begin){
    auto v=call(begin?CheckFile:CheckProgress,id);
    checking=v.status&&v.a==1?id:-1;
    if(checking>=0){message="Checking file   "+std::to_string(v.count)+" / "+std::to_string(v.b);return;}
    for(auto& r:rows)if(r.id==id)r.integrity=v.a;
    message=v.text;
    if(!query.empty())filterRows();
}
static void showConflict(int n,int offset=0){
    auto p=current();if(!p||!p->shared)return;
    conflict=Com_Clampi(0,p->shared-1,n);
    auto r=call(Conflict,p->id,conflict,offset);asset=r.help;providerCount=r.count;
    providerOffset=offset;providerNames[0]=r.text;
    for(int i=1;i<3;++i)providerNames[i]=offset+i<providerCount?call(Conflict,p->id,conflict,offset+i).text:"";
}
static const RowData* firstMarked(){return marks.empty()?nullptr:&rows[*marks.begin()];}
static int firstAction(){auto p=firstMarked();return p&&p->state==Removed?Restore:Toggle;}
static bool canChange(int action){
    auto start=firstMarked();if(!start)return false;
    for(int index:marks){
        auto& p=rows[index];
        if(!p.writable)return false;
        if(action==Recycle)continue;
        if((action==Restore)!=(p.state==Removed))return false;
        if(action==Toggle && ((p.state==Disabled)!=(start->state==Disabled)))return false;
    }
    return true;
}
static std::string verb(int a){
    if(a==Restore)return "Restore";if(a==Shelve)return "Remove";if(a==Recycle)return "Recycle";
    auto p=firstMarked();return p&&p->state==Disabled?"Enable":"Disable";
}
static void change(int a){
    confirm=-1;if(!canChange(a))return;
    call(ClearSelection);
    auto last=marks.rbegin();
    for(int index:marks){
        auto r=call(index==*last?Change:AddSelection,rows[index].id,a);
        if(!r.status){call(ClearSelection);message=r.text;return;}
        if(index==*last)message=r.text;
    }
}
static void startAction(int slot){
    int a=slot==0?firstAction():slot==1?Shelve:Recycle;
    if(!canChange(a))return;
    if(a==Recycle||a==Shelve){confirm=a;accept=false;return;}
    change(a);
}
static void warningPreview(int index){
    const auto& p=rows[index];
    bool damaged=p.integrity==3||!p.note.empty();
    if(tipRow!=index){
        tipRow=index;tipPage=0;tip={};
        if(!damaged)tip=call(ConflictPartner,p.id,0);
    }
    UI_FillRect(16,at(319),608,103,panel);UI_FillRect(16,at(319),2,103,yellow);
    if(damaged){
        label(25,at(324),580,.70f,"File error",yellow);
        label(25,at(353),580,.67f,p.note.empty()?"The integrity check found damaged contents in this PK3.":p.note,smWhite);
        return;
    }
    if(!tip.status)return;
    label(25,at(321),585,.68f,"Conflict with "+std::string(tip.text),yellow);
    label(25,at(343),585,.62f,std::to_string(tip.a)+(tip.a==1?" shared file. Example":" shared files. Example"),muted);
    label(25,at(362),585,.64f,tip.help,smWhite);
    label(25,at(383),585,.61f,"Loaded from "+std::string(tip.label),smWhite);
    if(tip.count>1)label(25,at(404),585,.56f,"Pack "+std::to_string(tipPage+1)+" of "+std::to_string(tip.count)+"   /   Scroll here for more",muted);
}
static void library(){
    if(!themeClassic){refresh::fill(0,0,640,480,refresh::ink);shell::page("DLC library");}
    else{
    UI_FillRect(0,0,640,480,background);
    SCUI_Border(6,6,628,468,line);
    if(RUI_Motion()){
        static const std::vector<stmain::Point> edge={{6,6},{634,6},{634,474},{6,474},{6,6}};
        SMUI_Beam(edge,stmain::phase(uiInfo.uiDC.realTime,true,10500),26,7,smCyan);
    }
    SMUI_Icon("ui/assets/sabertrials/main/emblem",33,15,23,smCyan);
    RUI_ButtonLabel(51,10,340,34,1.07f,"DLC library",smWhite,ITEM_ALIGN_LEFT,1);
    box(491,13,66,22,"Refresh");box(563,13,57,22,"Back");
    UI_FillRect(20,44,600,1,line);
    }
    if(!themeClassic){box(24,446,70,24,"Back");box(536,44,80,24,"Refresh");}
    label(edge(),at(54),120,.60f,"CATEGORIES",muted);
    for(int g=0;g<Groups;++g)if(themeClassic)box(20,80+g*23,112,21,groupNames[g],group==g);else shell::row(24,at(80)+g*23,112,21,groupNames[g],group==g,hover(24,at(80)+g*23,112,21),.64f);
    if(themeClassic)RUI_Control(146,51,318,26,"field",editing||focus==6,hover(146,51,318,26));else refresh::field(146,at(51),318,26,refresh::ease(refresh::key(146,at(51),42),editing||focus==6||hover(146,at(51),318,26)));
    icon("search",159,at(57),14,editing?smCyan:muted);
    // Keep the insertion point visible when a long query fills the input.
    std::string shown=query;int prefix=0;
    while(prefix<caret && RUI_Width(query.substr(prefix,caret-prefix).c_str(),.66f)>238)++prefix;
    shown=query.substr(prefix);
    while(!shown.empty()&&RUI_Width(shown.c_str(),.66f)>243)shown.pop_back();
    const char* value=query.empty()&&!editing?"Search DLC":shown.c_str();
    RUI_ButtonLabel(173,at(51),250,26,.66f,value,query.empty()?muted:smWhite,ITEM_ALIGN_LEFT,1);
    if(editing && !(uiInfo.uiDC.realTime/475%2)){
        float dx=RUI_Width(query.substr(prefix,caret-prefix).c_str(),.66f);
        UI_FillRect(174+dx,at(57),1,13,smCyan);
    }
    if(!query.empty())RUI_ButtonLabel(423,at(51),35,26,.5f,"Clear",smCyan);
    box(478,at(51),142,26,std::string(filters[filter])+"   >",focus==1);
    label(168,at(80),245,.57f,"PACKAGE   /   "+std::to_string(visible.size()),muted);
    label(422,at(80),76,.57f,"STATUS",muted);label(516,at(80),89,.57f,"ATTENTION",muted);
    for(int slot=0;slot<pageSize && first+slot<(int)visible.size();++slot){
        auto& p=rows[visible[first+slot]];int y=listTop+slot*rowHeight;bool on=first+slot==selected;
        if(!themeClassic){
            const float lit=refresh::ease(refresh::key(146,y,43),hover(146,y,460,21));
            refresh::fill(146,y,460,21,refresh::ink,.42f);refresh::image("plate",146,y,460,21,refresh::cyan,on?.46f:.24f*lit);
            refresh::fill(146,y+21,460,.5f,refresh::cyan,.12f);
        }else UI_FillRect(146,y,460,21,on||hover(146,y,460,21)?highlight:panel);
        if(on)UI_FillRect(146,y,2,21,smCyan);
        bool marked=marks.count(visible[first+slot])!=0;
        SCUI_Border(151,y+6,10,10,marked?smCyan:muted);
        if(marked)UI_FillRect(153,y+8,6,6,smCyan);
        label(168,y+1,246,.69f,p.name,smWhite);
        const bool enabled=p.state==Enabled,disabled=p.state==Disabled;
        icon(enabled?"enabled":disabled?"disabled":"inactive",429,y+3,15,enabled?green:disabled?red:muted);
        label(442,y+1,68,.59f,states[p.state],smWhite);
        bool bad=p.integrity==3||!p.note.empty();
        if(bad||p.shared){icon("warning",523,y+3,15,yellow);label(536,y+1,66,.57f,bad?"File error":"Conflict",yellow);}
    }
    if(visible.empty())label(154,at(111),388,.67f,query.empty()?"No packages in this view.":"No matching packages.",muted);
    if(maxScroll()){UI_FillRect(613,listTop,4,trackHeight,line);UI_FillRect(612,thumbTop(),6,thumbHeight(),smCyan);}
    UI_FillRect(edge(),at(315),592,1,line);
    auto p=current();
    if(p){
        label(edge(),at(324),600,.76f,marks.empty()?"Select a package":marks.size()>1?std::to_string(marks.size())+" packages selected":firstMarked()->name,smWhite);
        std::string priority=p->rank?"PK3 priority #"+std::to_string(p->rank):"Outside current load order";
        if(marks.size()>1)label(edge(),at(345),597,.62f,"Choose an action for the selected packages.",muted);
        else if(marks.count(visible[selected]))label(edge(),at(345),597,.62f,p->location+"   /   "+states[p->state]+"   /   "+priority,muted);
        std::string details=p->note.empty()?(p->writable?"":"Protected game content. "):p->note+" ";
        details+=std::to_string(p->shared)+(p->rank?(p->shared==1?" shared asset path":" shared asset paths"):" paths shared with loaded packs");
        if(p->integrity==3)details="Integrity check failed.  "+details;
        else if(p->integrity==2)details+="   /   Integrity verified";
        if(marks.size()==1 && marks.count(visible[selected])){
            label(edge(),at(365),418,.62f,details,muted);
            if(p->shared)box(449,at(360),171,22,"Inspect shared files",focus==2);
            box(322,at(394),137,24,"Check file",focus==7);
        }
        if(canChange(firstAction()))box(edge(),at(394),102,24,verb(firstAction()),focus==3);
        if(canChange(Shelve))box(131,at(394),180,24,verb(Shelve),focus==4);
        if(canChange(Recycle))box(487,at(394),133,24,"Recycle...",focus==5);
    }
    if(themeClassic)label(20,425,603,.61f,message,smGold);
    int warning=hoveredWarning();if(warning>=0)warningPreview(warning);else tipRow=-1;
    if(!themeClassic&&!message.empty())label(110,448,506,.60f,message,muted);
    else label(themeClassic?20:110,themeClassic?449:448,themeClassic?598:506,.54f,"Click boxes to select   /   Shift  Range   /   Ctrl+A  Select all   /   Ctrl+F  Search   /   Esc  Back",muted);
}
static void modal(){
    const auto p=current();if(!p)return;
    const vec4_t shade={0,0,0,.80f};UI_FillRect(0,0,640,480,shade);if(themeClassic){UI_FillRect(53,126,534,225,background);UI_FillRect(53,126,534,2,smCyan);}else shell::dialog(53,126,534,225);
    if(confirm>=0){
        label(70,145,500,.91f,confirm==Recycle?"Send to the Recycle Bin?":marks.size()>1?"Remove selected packages?":"Remove this package?",smGold);
        label(70,187,500,.73f,marks.size()>1?std::to_string(marks.size())+" packages":firstMarked()->name,smWhite);
        label(70,223,496,.62f,confirm==Recycle?"Recover this file through the Windows Recycle Bin.":"Saved in Removed DLC. Restore it anytime from the Removed filter.",muted);
        label(70,248,496,.60f,"Game content will reload after you confirm.",muted);
        box(70,301,108,26,"Cancel",!accept);box(384,301,183,26,verb(confirm),accept);
    }else{
        label(70,143,500,.84f,"Shared files",smWhite);
        label(70,171,499,.62f,std::to_string(conflict+1)+" of "+std::to_string(p->shared)+"   /   "+p->name,muted);
        label(70,196,499,.68f,asset,smCyan);
        label(70,224,499,.64f,"PK3 load order. The highest-priority pack is shown in gold.",muted);
        for(int i=0;i<3;++i)label(70,244+14*i,496,.62f,providerNames[i],providerOffset+i==0?smGold:smWhite);
        box(70,301,94,26,"Previous");box(172,301,78,26,"Next");box(472,301,95,26,"Back");
        if(providerCount>3)box(265,301,147,26,"More providers");
    }
}
static bool rootButton(){return themeClassic?hover(518,62,107,24):hover(532,52,88,24);}
static void paint(){
    if(!allowed()){if(open)close();return;}
    if(!checkedReturn){
        checkedReturn=true;auto saved=call(Resume);
        if(saved.a){
            group=Com_Clampi(0,Groups-1,saved.b);filter=Com_Clampi(0,4,saved.c);
            query=saved.text;caret=(int)query.size();
            if(load()){selectRow(saved.count);focus=Com_Clampi(0,7,saved.dirty);}
        }
    }
    if(!open){if(themeClassic)box(518,62,107,24,"DLC library  [D]");else shell::link(532,52,88,24,"DLC library",false,rootButton(),.66f,ITEM_ALIGN_RIGHT);return;}
    if(checking>=0 && confirm<0)checkFile(checking,false);
    dragToCursor();library();if(confirm>=0||conflict>=0)modal();
}
static void move(int step,bool range,bool ctrl){
    int from=Com_Clampi(first,first+pageSize-1,selected);
    if(ctrl&&!range){selected=Com_Clampi(0,std::max(0,(int)visible.size()-1),from+step);bound();}
    else selectRow(from+step,ctrl,range);
}
static void searchFocus(){editing=true;replaceSearch=false;focus=6;caret=(int)query.size();}
static void typeSearch(const char* text){
    if(replaceSearch){query.clear();caret=0;replaceSearch=false;}
    for(const char* c=text;*c && query.size()<96;++c){
        if((unsigned char)*c<32 || (unsigned char)*c>=127 || *c=='^')continue;
        query.insert((size_t)caret,1,*c);++caret;
    }
    filterRows();
}
static bool keyEvent(int key,qboolean down){
    if(!allowed()){if(open)close();return false;}
    if(!open){
        if(down && (key=='d'||key=='D'||key==A_JOY3||key==A_MOUSE1&&rootButton()))return load();
        return false;
    }
    if(!down){if(key==A_MOUSE1){dragToCursor();dragOffset=-1;}return true;}
    if(dragOffset>=0){if(key==A_ESCAPE)dragOffset=-1;return true;}
    if(key==A_JOY0||key==A_KP_ENTER)key=A_ENTER;
    if(key==A_JOY1||key==A_MOUSE2)key=A_ESCAPE;
    if(key==A_JOY11)key=A_CURSOR_UP;if(key==A_JOY12)key=A_CURSOR_DOWN;
    if(key==A_JOY13)key=A_CURSOR_LEFT;if(key==A_JOY14)key=A_CURSOR_RIGHT;
    if(confirm>=0){
        if(key==A_ESCAPE||key==A_MOUSE1&&hover(70,301,108,26))confirm=-1;
        else if(key==A_CURSOR_LEFT||key==A_CURSOR_RIGHT||key==A_TAB)accept=!accept;
        else if(key==A_ENTER){if(accept)change(confirm);else confirm=-1;}
        else if(key==A_MOUSE1&&hover(384,301,183,26))change(confirm);
        return true;
    }
    if(conflict>=0){
        if(key==A_ESCAPE||key==A_MOUSE1&&hover(472,301,95,26))conflict=-1;
        else if(providerCount>3&&(key==A_CURSOR_DOWN||key==A_MOUSE1&&hover(265,301,147,26)))
            showConflict(conflict,providerOffset+3>=providerCount?0:providerOffset+3);
        else if(key==A_CURSOR_LEFT||key==A_MWHEELUP||key==A_MOUSE1&&hover(70,301,94,26))showConflict(conflict-1);
        else if(key==A_CURSOR_RIGHT||key==A_MWHEELDOWN||key==A_MOUSE1&&hover(172,301,78,26))showConflict(conflict+1);
        return true;
    }
    bool ctrl=trap->Key_IsDown(A_CTRL)||trap->Key_IsDown(A_CTRL2);
    bool shift=trap->Key_IsDown(A_SHIFT)||trap->Key_IsDown(A_SHIFT2);
    if((ctrl&&(key=='f'||key=='F'))||key==A_JOY3){searchFocus();return true;}
    if(key==A_MOUSE1 && hover(146,at(51),318,26)){
        if(hover(423,at(51),41,26)){query.clear();filterRows();}
        searchFocus();return true;
    }
    if(editing){
        if(key==A_MOUSE1){editing=false;focus=0;}
        else if(key==A_ENTER||key==A_ESCAPE||key==A_CURSOR_DOWN||key==A_TAB){editing=false;focus=0;return true;}
        else{
            if(ctrl&&(key=='a'||key=='A'))replaceSearch=true;
            else if(ctrl&&(key=='v'||key=='V')){char clip[256]={};trap->GetClipboardData(clip,sizeof(clip));typeSearch(clip);}
            else if(key==A_BACKSPACE||key==A_DELETE){
                if(replaceSearch){query.clear();replaceSearch=false;caret=0;}
                else if(key==A_BACKSPACE&&caret>0)query.erase(--caret,1);
                else if(key==A_DELETE&&caret<(int)query.size())query.erase(caret,1);
                filterRows();
            }else if(key==A_CURSOR_LEFT||key==A_CURSOR_RIGHT){caret=Com_Clampi(0,(int)query.size(),caret+(key==A_CURSOR_LEFT?-1:1));replaceSearch=false;}
            else if(key==A_HOME||key==A_END){caret=key==A_HOME?0:(int)query.size();replaceSearch=false;}
            else if(!ctrl&&(key&K_CHAR_FLAG)){int ch=key&~K_CHAR_FLAG;if(ch>=32&&ch<127){char s[]={(char)ch,0};typeSearch(s);}}
            return true;
        }
    }
    auto p=current();
    bool single=p && marks.size()==1 && marks.count(visible[selected]);
    if(key==A_ESCAPE){close();return true;}
    if(key==A_TAB){focus=(focus+1)%8;return true;}
    if(ctrl&&(key=='a'||key=='A'))marks.insert(visible.begin(),visible.end());
    else if(key==A_SPACE && focus==0)selectRow(selected,true);
    else if(key==A_MWHEELUP||key==A_MWHEELDOWN){
        int step=key==A_MWHEELUP?-1:1,index=hoveredWarning();
        if(index>=0 && tipRow==index && tip.status && tip.count>1){
            tipPage=(tipPage+tip.count+step)%tip.count;tip=call(ConflictPartner,rows[index].id,tipPage);
        }else first=Com_Clampi(0,maxScroll(),first+step);
    }
    else if(key==A_CURSOR_UP)move(-1,shift,ctrl);
    else if(key==A_CURSOR_DOWN)move(1,shift,ctrl);
    else if(key==A_PAGE_UP||key==A_JOY9)move(-pageSize,shift,ctrl);
    else if(key==A_PAGE_DOWN||key==A_JOY10)move(pageSize,shift,ctrl);
    else if(key==A_CURSOR_LEFT||key==A_CURSOR_RIGHT){group=(group+Groups+(key==A_CURSOR_LEFT?-1:1))%Groups;filterRows();}
    else if(key==A_ENTER){
        if(focus==1){filter=(filter+1)%5;filterRows();}
        else if(focus==6)searchFocus();
        else if(focus==7){if(single)checkFile(p->id,true);}
        else if(focus==0||focus==2){if(single)showConflict(0);}else startAction(focus-3);
    }else if(key==A_MOUSE1){
        if(themeClassic?hover(563,13,57,22):hover(24,446,70,24)){close();return true;}
        if(themeClassic?hover(491,13,66,22):hover(536,44,80,24)){load();return true;}
        if(hover(478,at(51),142,26)){filter=(filter+1)%5;filterRows();return true;}
        for(int i=0;i<Groups;++i)if(hover(edge(),at(80)+i*23,112,21)){group=i;filterRows();focus=0;return true;}
        for(int i=0;i<pageSize && i+first<(int)visible.size();++i)if(hover(146,listTop+i*rowHeight,460,21)){
            selectRow(first+i,ctrl||(!shift&&uiInfo.uiDC.cursorx<166),shift);focus=0;return true;
        }
        if(hover(609,listTop,14,trackHeight)&&maxScroll()){
            int pos=uiInfo.uiDC.cursory-thumbTop();
            dragOffset=pos>=0&&pos<thumbHeight()?pos:thumbHeight()/2;
            dragToCursor();
        }
        else if(single&&hover(322,at(394),137,24))checkFile(p->id,true);
        else if(single&&hover(449,at(360),171,22))showConflict(0);
        else if(hover(edge(),at(394),102,24))startAction(0);
        else if(hover(131,at(394),180,24))startAction(1);
        else if(hover(487,at(394),133,24))startAction(2);
    }
    return true;
}
}


#undef listTop
