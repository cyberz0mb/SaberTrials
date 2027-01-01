/* The modern Controls layout. The retail theme continues to use its own menu. */
static void SCUI_Click(stcHit_t);
namespace controlNavigation {
constexpr float railX=22, railW=133, bodyX=178, right=616;
constexpr int rowsPerPage=9;
enum { groupFirst=4100, mouseBasic=4120, mouseAdvanced, padLook, padDevice, padMapping,
       inputSettings, commandBindings, staffShortcuts, clearSearch };
enum class Style { link, primary, section, value, action };

static int essentials[rowsPerPage], essentialsCount, total, transitionTime, dialog, opener;
static stcReply_t rows[rowsPerPage];
static char help[384];
static char activeAction[128], activeCommand[128];
static bool wasCapturing;
static int pickerParent, pickerPage, pickerCaret;
static char pickerSearch[sizeof(scui.search)], pickerCommand[sizeof(scui.edit)], numberOriginal[64];

static void start() {
    static const char *commands[]={"+forward","+back","+moveleft","+moveright","+moveup",
                                   "+attack","+block","+feint","+use"};
    int order[ARRAY_LEN(commands)];
    std::fill(order,order+ARRAY_LEN(order),-1);
    const int count=SCUI_Call(STC_ROWS,STC_ACTIONS,-1,0,NULL,NULL).count;
    for(int i=0;i<count;++i){
        auto row=SCUI_Call(STC_ROWS,STC_ACTIONS,i,0,NULL,NULL);
        for(int j=0;j<ARRAY_LEN(commands);++j)
            if(!Q_stricmp(row.name,commands[j]))order[j]=i;
    }
    essentialsCount=0;
    for(int position:order)if(position>=0)essentials[essentialsCount++]=position;
    dialog=opener=total=pickerParent=pickerPage=0;
    wasCapturing=false;
    transitionTime=uiInfo.uiDC.realTime;
}

static bool focused(float x,float y,float w,float h,int id) {
    return scui.pointerMode ? SCUI_Over(x,y,w,h)!=0 : scui.focus==id;
}

static void sound() {
    if(!refresh::play(refresh::Sound::Focus) && uiInfo.uiDC.Assets.itemFocusSound)
        trap->S_StartLocalSound(uiInfo.uiDC.Assets.itemFocusSound,CHAN_LOCAL_SOUND);
}

static void button(float x,float y,float w,float h,const char *text,int id,
                   Style style=Style::link,bool selected=false,int a=0,int b=0,const char *hint=NULL) {
    const bool focus=focused(x,y,w,h,id);
    const bool apply=id==1302;
    const float on=refresh::ease(refresh::key(x,y,id),selected,180), lit=refresh::ease(refresh::key(x,y,id+7),focus);
    const float *ink=apply?refresh::ink:selected||focus||style!=Style::primary?scuText:scuMuted;
    float shift=0;
    if(apply){
        refresh::button(x,y,w,h,lit,true);
    }else if(style==Style::section){
        refresh::image("plate",x,y,w,h,refresh::cyan,.30f*on+.16f*lit);
        refresh::blade(x+2,y+h-.8f,w-6,refresh::cyan,on);
        shift=3*std::max(on,lit);
    }else if(style==Style::primary){
        refresh::fill(x+1,y,w-2,h,refresh::cyan,.10f*on+.08f*lit);
        refresh::blade(x+3,y+h-1,w-6,refresh::cyan,on);
    }else if(style==Style::value || style==Style::action){
        const bool binding=id>=500&&id<570;
        const float width=binding?std::min(w-4,std::max(33.f,RUI_Width(text,.60f)+16)):w-4;
        RUI_FieldArt(focus||selected?"field_focus":"field_idle",x+(w-width)*.5f,y+2,width,h-4);
    }else refresh::blade(x,y+h-1.5f,w,refresh::cyan,lit,1,1.1f);
    const bool center=style==Style::primary||style==Style::value||style==Style::action;
    RUI_ButtonLabel(x+shift,y,w,h,style==Style::primary?.68f:.60f,text,ink,
                    center?ITEM_ALIGN_CENTER:ITEM_ALIGN_LEFT,center?4.f:7.f);
    SCUI_Hit(x,y,w,h,id,a,b);
    if(focus&&hint)Q_strncpyz(help,hint,sizeof(help));
}

static void field(float x,float y,float w,const char *placeholder,int id=10) {
    const bool editing=scui.field==id;
    const char *text=editing?scui.edit:id==10?scui.search:scui.edit;
    const bool focus=editing||focused(x,y,w,22,id);
    RUI_FieldArt(focus?"field_focus":"field_idle",x,y,w,22);
    float caret=x+7;
    if(*text){
        STML_Raw raw;
        size_t start=0;
        if(editing){
            const size_t pos=std::min<size_t>(strlen(text),scui.caret);
            start=pos;
            while(start && RUI_Width(std::string(text+start-1,pos-start+1).c_str(),.57f)<=w-17)--start;
            caret+=RUI_Width(std::string(text+start,pos-start).c_str(),.57f);
        }
        SCUI_Fit(x+7,y+5,w-14,.57f,text+start,scuText);
    }else SCUI_Fit(x+7,y+5,w-14,.54f,placeholder,scuMuted);
    if(editing && ((uiInfo.uiDC.realTime/400)&1))UI_FillRect(caret,y+5,1,12,scuCyan);
    SCUI_Hit(x,y,w,22,id,0,0);
}

static bool advanced() {return scui.tab==1||scui.tab==2||scui.tab==5;}

static void select(int tab,int group,int focus) {
    if(tab!=scui.tab||group!=scui.cat){
        transitionTime=uiInfo.uiDC.realTime;
        sound();
    }
    scui.tab=tab; scui.cat=group; scui.page=0; scui.focus=focus;
    scui.field=scui.drag=scui.mouseScroll=0;
    scui.search[0]=scui.status[0]=0;
}

static void resumeAdvanced() {select(5,0,106);}

static void rail(const char *label,int index,int id,bool selected) {
    button(railX,154+index*27,railW,24,label,id,Style::section,selected);
}

static void navigation() {
    if(!Q_stricmp(scui.menu,"controlsMenu")){
        const char *links[]={"Play","Profile","Controls","Setup"};
        for(int i=0;i<4;++i){
            const rectDef_t r=shell::place(i);
            shell::link(r.x,r.y,r.w,r.h,links[i],i==2,i!=2&&focused(r.x,r.y,r.w,r.h,1800+i),.67f);
            if(i!=2)SCUI_Hit(r.x,r.y,r.w,r.h,1800+i,i,0);
        }
    }
    SCUI_Text(24,72,1.18f,"Controls",scuText);
    const struct {int id;float width;const char *label;} tabs[]={
        {100,106,"Key Bindings"},{103,78,"Mouse"},{104,102,"Controller"},{105,95,"Advanced"}};
    float x=20;
    for(const auto &tab:tabs){
        button(x,115,tab.width,24,tab.label,tab.id,Style::primary,
               tab.id==105?advanced():scui.tab==tab.id-100);
        x+=tab.width+5;
    }
    RUI_Divider(22,142,594);
    UI_FillRect(165,154,.6f,253,scuLine);
    if(scui.tab==0){
        const char *groups[]={"Essentials","Movement","Combat","Weapons","Force","Communication","Camera / UI","All actions"};
        for(int i=0;i<ARRAY_LEN(groups);++i)rail(groups[i],i,groupFirst+i,scui.cat==i&&!scui.search[0]);
    }else if(scui.tab==3){
        rail("Basic settings",0,mouseBasic,scui.cat==0);
        rail("Advanced settings",1,mouseAdvanced,scui.cat==1);
    }else if(scui.tab==4){
        rail("Look and movement",0,padLook,scui.cat==0);
        rail("Device preferences",1,padDevice,scui.cat==1);
        rail("Button mapping",2,padMapping,scui.cat==99);
        if(scui.cat==99)button(railX,249,railW,24,"Restore defaults",412,Style::link,false,0,0,
                               "Replace the controller's button assignments with defaults?");
    }else{
        rail("Advanced Input",0,inputSettings,scui.tab==5);
        rail("Command bindings",1,commandBindings,scui.tab==1);
        rail("Staff shortcuts",2,staffShortcuts,scui.tab==2);
        rail("Saved Configs",3,106,false);
        if(scui.tab==2)button(railX,277,railW,24,"Open Management",2810,Style::link);
    }
}

static void heading(const char *title,const char *search=NULL,const char *status=NULL) {
    SCUI_Label(bodyX,156,search?196.f:290.f,.84f,title,scuText);
    if(search){
        const float x=386;
        field(x,152,right-x-(scui.search[0]?42:0),search);
        if(scui.search[0])button(right-40,152,40,22,"Clear",clearSearch);
    }
    if(status)SCUI_Fit(380,160,236,.50f,status,scuMuted);
    const float alpha=RUI_Motion()?Com_Clamp(.20f,1.f,(uiInfo.uiDC.realTime-transitionTime)/110.f):1.f;
    const vec4_t accent={scuCyan[0],scuCyan[1],scuCyan[2],alpha};
    UI_FillRect(bodyX,180,19,1,accent);
    RUI_Divider(bodyX+19,180,right-bodyX-19);
}

static void pageInfo() {
    if(!total){SCUI_Text(bodyX+4,217,.6f,"No matching entries.",scuMuted);return;}
    const int first=scui.page*rowsPerPage;
    if(total<=rowsPerPage)return;
    std::string range=STML_FormatNumbers("%d-%d of %d",{first+1,std::min(first+rowsPerPage,total),total});
    SCUI_Text(bodyX,399,.49f,range.c_str(),scuMuted);
    if(first)button(454,393,75,23,"Previous",1200,Style::link);
    if(first+rowsPerPage<total)button(538,393,76,23,"Next",1201,Style::link,false,total);
}

static void clampPage() {scui.page=std::max(0,std::min(scui.page,(std::max(1,total)-1)/rowsPerPage));}

static void bindingRows() {
    const bool actions=scui.tab==0, staff=scui.tab==2, pad=scui.tab==4;
    const int scope=actions?STC_ACTIONS:staff?STC_SERVER:pad?STC_PAD:STC_BINDLIST;
    const bool starter=actions&&scui.cat==0&&!scui.search[0];
    const char *group=actions&&!scui.search[0]&&scui.cat>0&&scui.cat<7?scuCats[scui.cat]:NULL;
    const char *title=actions?(scui.search[0]?"Search results":starter?"Essentials":group?group:"All actions"):
                      staff?"Staff shortcuts":pad?"Button mapping":"Command bindings";
    heading(title,pad?NULL:scui.tab==1?"Search current keys or commands...":"Search actions...");
    total=starter?essentialsCount:SCUI_Row(scope,-1,group).count;
    clampPage();
    SCUI_Text(bodyX+5,186,.47f,actions||staff?"Action":pad?"Button":"Key",scuMuted);
    if(actions||staff){
        RUI_ButtonLabel(444,183,80,17,.48f,"Primary",scuMuted);
        RUI_ButtonLabel(534,183,80,17,.48f,"Secondary",scuMuted);
    }else SCUI_Text(294,186,.47f,pad?"Action":"Command",scuMuted);
    for(int i=0;i<rowsPerPage&&scui.page*rowsPerPage+i<total;++i){
        const int n=scui.page*rowsPerPage+i;
        auto &r=rows[i];
        r=SCUI_Row(scope,starter?essentials[n]:n,group);
        const float y=201+i*21;
        if(i%2==0)UI_FillRect(bodyX,y,right-bodyX,21,scuPanel);
        if(actions||staff){
            button(bodyX,y,261,20,r.label,300+i,Style::link,false,r.a,0,r.help);
            for(int slot=0;slot<2;++slot){
                const int key=slot?r.c:r.b; char name[64]="--";
                if(key>=0)trap->Key_KeynumToStringBuf(key,name,sizeof(name));
                button(444+90.f*slot,y,80,20,name,(slot?550:500)+i,Style::value,false,r.a,slot,r.help);
            }
        }else if(pad){
            SCUI_Fit(bodyX+5,y+4,105,.58f,r.label,scuText);
            const char *label=r.text[0]?r.text:"Unassigned";
            for(const auto &action:stcActions)
                if(!Q_stricmp(action.command,r.text)){label=action.label;break;}
            button(290,y,right-290,20,label,1100+i,Style::link,false,r.a);
        }else{
            button(bodyX,y,107,20,r.label,800+i,Style::link,false,r.a);
            {STML_Raw raw;SCUI_Fit(294,y+4,254,.55f,r.text,scuText);}
            button(554,y,62,20,"Edit",900+i,Style::value,false,r.a,r.b);
        }
    }
    pageInfo();
}

static const char *valueLabel(const stcReply_t &r,bool invert) {
    switch(r.a){
    case 2:return invert?(r.number<0?"On":"Off"):r.text;
    case 8:return r.number?"Power":"Legacy";
    case 14:return r.number==0?"Off":r.number==2?"Compat.":"Raw";
    case 19:return r.number==2?"Off":"Automatic";
    case 24:return r.number==1?"PlayStation":r.number==2?"Generic":"Xbox";
    case 26:return r.number==1?"Swapped":"Default";
    case 27:return r.number==1?"Always":r.number==2?"Off":"Automatic";
    default:return r.b==1?(r.number?"On":"Off"):r.text;
    }
}

static void settingRow(const stcReply_t &r,int row) {
    const int index=r.a, id=600+index;
    const bool invert=index==2&&scui.tab==3&&!scui.cat;
    const char *label=index==2&&!invert?"Vertical mouse scale":scuSettingLabels[index];
    const float y=189+row*24;
    if(row%2==0)UI_FillRect(bodyX,y,right-bodyX,24,scuPanel);
    SCUI_Label(bodyX+6,y+6,201,.63f,label,scuText);
    const char *value=valueLabel(r,invert);
    const float vx=400;
    char detail[384];
    Com_sprintf(detail,sizeof(detail),"%s   /   %s",STML_Translate(scuSettingHelp[index]),r.name);
    if(scui.field==11&&scui.setting==index)field(vx,y+1,131,"",11);
    else if(r.b==3){
        const auto &s=stcSettings[index];
        const float ratio=Com_Clamp(0,1,(r.number-s.min)/(s.max-s.min));
        const bool focus=focused(vx,y,95,23,id);
        const float *color=focus?scuGold:scuCyan;
        if(focus)RUI_FieldArt("field_focus",vx-3,y+2,101,19);
        UI_FillRect(vx,y+11,95,2,scuLine);
        UI_FillRect(vx,y+11,95*ratio,2,color);
        UI_FillRect(vx+92*ratio,y+6,3,12,color);
        SCUI_Fit(vx+104,y+6,43,.54f,value,scuText);
        SCUI_Hit(vx,y,95,23,id,index,3);
        if(focus)Q_strncpyz(help,detail,sizeof(help));
    }else button(vx,y,132,23,value,id,Style::value,false,index,invert?4:r.b,detail);
    button(559,y,57,23,"Reset",700+index,Style::link,false,index,0,detail);
}

static void settings() {
    static const int basic[]={0,1,2,3}, mouse[]={7,2,8,9,11,12,13,14,15};
    static const int look[]={20,21,22,23}, device[]={19,24,25,26,27};
    char status[256]={};
    if(scui.tab==4)trap->Cvar_VariableStringBuffer("st_controllerDevice",status,sizeof(status));
    heading(scui.tab==3?(scui.cat?"Advanced settings":"Basic settings"):
            scui.tab==4?(scui.cat?"Device preferences":"Look and movement"):"Advanced Input",
            scui.tab==5?"Search input settings or console names...":NULL,*status?status:NULL);
    if(scui.tab==5){
        total=SCUI_Row(STC_SETTINGS,-1,"Advanced").count;
        for(int i=0;i<total;++i)settingRow(SCUI_Row(STC_SETTINGS,i,"Advanced"),i);
        if(!total)SCUI_Text(bodyX+4,217,.6f,"No matching settings.",scuMuted);
        return;
    }
    const int *indices=scui.tab==3?(scui.cat?mouse:basic):(scui.cat?device:look);
    total=scui.tab==3?(scui.cat?ARRAY_LEN(mouse):ARRAY_LEN(basic)):(scui.cat?ARRAY_LEN(device):ARRAY_LEN(look));
    for(int i=0;i<total;++i)settingRow(SCUI_Call(STC_ROWS,STC_SETTINGS,indices[i],0,NULL,NULL),i);
}

static void modal() {
    scui.hitsCount=0;
    const vec4_t shade={.008f,.021f,.029f,.79f};
    UI_FillRect(10,46,620,415,shade);
    const int m=scui.modal;
    const float y=m==3?110.f:151.f, bottom=m==3?418.f:334.f;
    UI_FillRect(75,y,490,bottom-y,scuInk);
    RUI_FieldArt("field_idle",75,y,490,bottom-y);
    const char *title=scui.capture?"Press a key or controller button":
        m==1?"Unsaved controls":m==2?"Key already assigned":m==3?"Choose an action":
        m==4?"Edit assigned command":m==7?"Controller defaults":m==8?"Action details":
        m==9?"Replace default key assignments?":"Saved Configs";
    SCUI_Label(94,y+18,448,.87f,title,scuText);
    RUI_Divider(94,y+47,452);
    if(scui.capture){
        char assignment[192];
        if(scui.capture==1)
            Com_sprintf(assignment,sizeof(assignment),"%s  /  %s",STML_Translate(activeAction),
                        STML_Translate(scui.slot?"Secondary":"Primary"));
        else trap->Key_KeynumToStringBuf(scui.key,assignment,sizeof(assignment));
        SCUI_Fit(94,y+57,452,.68f,assignment,scuCyan);
        SCUI_Fit(94,y+81,452,.54f,"Mouse buttons and wheel are supported. Escape cancels.",scuMuted);
        button(94,bottom-38,140,24,"Clear assignment",1400,Style::action);
        button(454,bottom-38,92,24,"Cancel",1401,Style::action);
    }else if(m==3){
        field(94,y+55,452,"Search actions...");
        total=SCUI_Row(STC_ACTIONS,-1,NULL).count;
        scui.page=std::min(scui.page,(std::max(1,total)-1)/12);
        for(int i=0;i<12&&scui.page*12+i<total;++i){
            const auto row=SCUI_Row(STC_ACTIONS,scui.page*12+i,NULL);
            button(94+(i/6)*229,y+86+(i%6)*27,222,25,row.label,1500+i,Style::link,false,row.a);
        }
        if(!total)SCUI_Text(94,y+96,.60f,"No matching entries.",scuMuted);
        if(scui.page)button(94,bottom-36,88,24,"Previous",1200,Style::link);
        if((scui.page+1)*12<total)button(188,bottom-36,72,24,"Next",1201,Style::link,false,total);
        button(454,bottom-36,92,24,"Cancel",1401,Style::action);
    }else if(m==4){
        field(94,y+56,452,"",13);
        button(94,y+86,182,22,"Choose named action",1600,Style::link);
        button(94,bottom-38,74,24,"Clear",1601,Style::action);
        button(352,bottom-38,88,24,"Cancel",1401,Style::action);
        button(448,bottom-38,98,24,"Stage edit",1602,Style::action);
    }else{
        if(m==8)SCUI_Fit(94,y+55,452,.71f,activeAction,scuCyan);
        SCUI_Label(94,y+(m==8?82:59),452,.58f,scui.status,scuText);
        button(94,bottom-38,84,24,"Cancel",1401,Style::action);
        if(m==2){
            bool swap=scui.key>=0;
            if(!swap){auto row=SCUI_Call(STC_ACTIONINFO,scui.action,0,0,NULL,NULL);swap=(scui.slot?row.c:row.b)>=0;}
            if(swap)button(324,bottom-38,100,24,"Swap",1701,Style::action);
            button(438,bottom-38,108,24,"Replace",1702,Style::action);
        }else if(m==1||m==10){
            button(251,bottom-38,100,24,"Discard",1700,Style::action);
            button(362,bottom-38,184,24,m==1?"Apply and return":"Apply and continue",1703,Style::action);
        }else button(371,bottom-38,175,24,m==8?"Restore action defaults":"Confirm",1700,Style::action);
    }
}

static void draw() {
    help[0]=0;
    navigation();
    if(scui.modal!=3){
        if(scui.tab==3||scui.tab==5||(scui.tab==4&&scui.cat!=99))settings();else bindingRows();
    }
    RUI_Divider(22,433,594);
    const char *tip=scui.status[0]?scui.status:help[0]?help:
        scui.tab==0||scui.tab==2?"Select a key to change it. Select an action for details.":
        scui.tab==1?"Select a key to move its binding, or Edit to change the command.":
        scui.tab==4&&scui.cat==99?"Select a button to choose its action.":
        "Select a value to change it.";
    SCUI_Fit(24,418,590,.52f,tip,scui.dirty&&scui.status[0]?scuGold:scuMuted);
    {
        const rectDef_t r={24,446,62,24};
        shell::button(r,"Back",focused(r.x,r.y,r.w,r.h,1300));SCUI_Hit(r.x,r.y,r.w,r.h,1300,0,0);
    }
    if(scui.dirty || (scui.field==11 && strcmp(scui.edit,numberOriginal))){
        SCUI_Text(98,451,.55f,"Unsaved changes",scuGold);
        button(383,446,107,24,"Cancel changes",1301,Style::link);
        button(499,446,117,24,"Apply changes",1302,Style::action,true);
    }
    if(scui.modal!=dialog||bool(scui.capture)!=wasCapturing){
        if(!dialog&&!wasCapturing)opener=scui.focus;
        scui.focus=scui.modal||scui.capture?(scui.modal==3?10:scui.modal==4?13:1401):opener;
        dialog=scui.modal;wasCapturing=scui.capture!=0;
    }
    if(scui.modal||scui.capture)modal();
}

static void fieldDone(const char *value) {
    if(!scui.active)return;
    if(value){
        Q_strncpyz(scui.edit,value,sizeof(scui.edit));
        scui.caret=strlen(scui.edit);
        if(scui.field!=13)SCUI_CommitField();
    }else if(scui.field!=13)scui.field=0;
}

static bool usePadKeyboard() {
    const int mode=int(trap->Cvar_VariableValue("st_virtualKeyboard"));
    return mode==1 || (mode==0 && trap->Cvar_VariableValue("st_uiPadClick") &&
                       !trap->Cvar_VariableValue("st_physicalKeyboard"));
}

static void closePicker(bool keep) {
    scui.modal=keep?0:pickerParent;
    scui.field=0;scui.page=pickerPage;
    Q_strncpyz(scui.search,pickerSearch,sizeof(scui.search));
    if(!keep && pickerParent==4){
        Q_strncpyz(scui.edit,pickerCommand,sizeof(scui.edit));
        scui.caret=pickerCaret;scui.replace=0;
    }
}

static bool click(stcHit_t hit) {
    const int id=hit.id;
    if(id==100||id==103||id==104||id==105){select(id-100,0,id);return true;}
    if(id>=groupFirst&&id<=groupFirst+7){select(0,id-groupFirst,id);return true;}
    switch(id){
    case mouseBasic:case mouseAdvanced:select(3,id==mouseAdvanced,id);return true;
    case padLook:case padDevice:case padMapping:select(4,id==padMapping?99:id==padDevice,id);return true;
    case inputSettings:select(5,0,id);return true;
    case commandBindings:select(1,0,id);return true;
    case staffShortcuts:select(2,0,id);return true;
    case clearSearch:scui.search[0]=0;scui.page=0;scui.focus=10;return true;
    case 1401:
        if(scui.modal==3)closePicker(false);
        else {scui.capture=0;scui.field=0;scui.modal=0;scui.status[0]=0;}
        return true;
    case 1400:
        if(scui.capture==1){
            const auto row=SCUI_Call(STC_ACTIONINFO,scui.action,0,0,NULL,NULL);
            const int key=scui.slot?row.c:row.b;
            if(key>=0){
                if(!Q_stricmp(activeCommand,"st_chatcycle"))
                    SCUI_Status(SCUI_Call(STC_BIND,scui.action,scui.slot,-1,NULL,""));
                else SCUI_Status(SCUI_Call(STC_RAW,key,0,0,NULL,""));
            }
            scui.capture=0;return true;
        }
        break;
    case 10:
        SCUI_Edit(10,scui.search,NULL,0);
        if(usePadKeyboard())SPN_OpenField(scui.edit,fieldDone,"Search",79);
        return true;
    case 13:
        scui.field=13;
        if(usePadKeyboard())SPN_OpenField(scui.edit,fieldDone,"Edit assigned command",sizeof(scui.edit)-1);
        return true;
    }
    if((id>=1100&&id<1100+rowsPerPage)||id==1600){
        pickerParent=scui.modal;pickerPage=scui.page;
        Q_strncpyz(pickerSearch,scui.search,sizeof(pickerSearch));
        if(pickerParent==4){Q_strncpyz(pickerCommand,scui.edit,sizeof(pickerCommand));pickerCaret=scui.caret;}
        SCUI_SelectAction(id==1600?scui.key:hit.a);return true;
    }
    if(id>=1500&&id<1512){
        const auto row=SCUI_Row(STC_ACTIONS,scui.page*12+id-1500,NULL);
        SCUI_Status(SCUI_Call(STC_RAW,scui.key,0,0,NULL,row.name));
        closePicker(true);return true;
    }
    if(id>=300&&id<300+rowsPerPage){
        Q_strncpyz(scui.status,rows[id-300].help,sizeof(scui.status));
        Q_strncpyz(activeAction,rows[id-300].label,sizeof(activeAction));
        scui.action=hit.a;scui.modal=8;return true;
    }
    if((id>=500&&id<500+rowsPerPage)||(id>=550&&id<550+rowsPerPage)){
        const auto &row=rows[id-(id>=550?550:500)];
        Q_strncpyz(activeAction,row.label,sizeof(activeAction));
        Q_strncpyz(activeCommand,row.name,sizeof(activeCommand));
        return false;
    }
    if(id>=600&&id<600+STC_SETTING_COUNT){
        const auto r=SCUI_Call(STC_ROWS,STC_SETTINGS,hit.a,0,NULL,NULL);
        if(hit.b==3){
            scui.setting=hit.a;scui.drag=scui.mouseActivation;
            scui.sliderX=hit.x;scui.sliderW=hit.w;
            Q_strncpyz(scui.fieldName,r.name,sizeof(scui.fieldName));
        }else if(hit.b==0){
            SCUI_Edit(11,r.text,r.name,hit.a);
            Q_strncpyz(numberOriginal,r.text,sizeof(numberOriginal));
            if(usePadKeyboard())SPN_OpenField(scui.edit,fieldDone,scuSettingLabels[hit.a],32);
        }else{
            const auto &setting=stcSettings[hit.a];
            double next=r.number<setting.max?r.number+1:setting.min;
            if(hit.b==4)next=r.number==0?-.022:-r.number;
            if(hit.a==19)next=r.number==2?1:2;
            char value[64];Com_sprintf(value,sizeof(value),"%.6g",next);
            SCUI_Status(SCUI_Call(STC_VAR,0,0,0,r.name,value));
        }
        return true;
    }
    if(id>=700&&id<700+STC_SETTING_COUNT){
        SCUI_Status(SCUI_Call(STC_RESETVAR,hit.a,0,0,NULL,NULL));return true;
    }
    if(id>=900&&id<900+rowsPerPage && usePadKeyboard() &&
       hit.b<int(sizeof(scui.edit))&&STC_EditableCommand(rows[id-900].text)){
        scui.key=hit.a;scui.modal=4;SCUI_Edit(13,rows[id-900].text,NULL,0);
        SPN_OpenField(scui.edit,fieldDone,"Edit assigned command",sizeof(scui.edit)-1);return true;
    }
    return false;
}

static void move(int dx,int dy,bool tab) {
    scui.pointerMode=0;
    if(!scui.hitsCount)return;
    int at=-1;
    for(int i=0;i<scui.hitsCount;++i)if(scui.hits[i].id==scui.focus){at=i;break;}
    if(at<0||tab){
        const int step=tab&&trap->Key_IsDown(A_SHIFT)?-1:1;
        scui.focus=scui.hits[(at+step+scui.hitsCount)%scui.hitsCount].id;
        return;
    }
    const auto &from=scui.hits[at];
    int best=-1;float distance=100000.f;
    for(int i=0;i<scui.hitsCount;++i){
        const auto &to=scui.hits[i];
        if(dx>0 && from.x==railX && from.y>=154 && from.y<410 &&
           (to.x<bodyX || to.y<150 || to.y>411))continue;
        const float x=to.x+to.w*.5f-from.x-from.w*.5f, y=to.y+to.h*.5f-from.y-from.h*.5f;
        const float ahead=dx?dx*x:dy*y;
        if(ahead<3.f)continue;
        const float cross=dx?fabs(y):fabs(x);
        const float overlap=dx?std::min(to.y+to.h,from.y+from.h)-std::max(to.y,from.y):
                               std::min(to.x+to.w,from.x+from.w)-std::max(to.x,from.x);
        const float score=ahead+(overlap>0?cross*.035f:300.f+cross*3);
        if(score<distance){distance=score;best=i;}
    }
    if(best>=0)scui.focus=scui.hits[best].id;
}

static bool key(int k) {
    if(scui.capture)return false;
    if(k==A_ESCAPE&&scui.modal==3){closePicker(false);return true;}
    const bool pageUp=k==A_MWHEELUP||k==A_PAGE_UP, pageDown=k==A_MWHEELDOWN||k==A_PAGE_DOWN;
    if((pageUp||pageDown)&&(!scui.modal||scui.modal==3)){
        if(!SCUI_CommitField())return true;
        const int per=scui.modal==3?12:rowsPerPage;
        scui.page=std::max(0,std::min(scui.page+(pageUp?-1:1),(std::max(1,total)-1)/per));
        return true;
    }
    if(scui.field){
        if((k==A_TAB||k==A_ENTER)&&scui.field==13){
            scui.field=0;scui.focus=1602;scui.pointerMode=0;return true;
        }
        if(k==A_TAB&&SCUI_CommitField()){move(0,0,true);return true;}
        return false;
    }
    if(k==A_ESCAPE&&!scui.modal&&scui.search[0]){
        scui.search[0]=0;scui.page=0;scui.focus=10;return true;
    }
    const int dx=k==A_CURSOR_LEFT||k==A_JOY13?-1:k==A_CURSOR_RIGHT||k==A_JOY14?1:0;
    const int dy=k==A_CURSOR_UP||k==A_JOY11?-1:k==A_CURSOR_DOWN||k==A_JOY12?1:0;
    if(dx){
        for(int i=0;i<scui.hitsCount;++i){
            const auto &h=scui.hits[i];
            if(h.id!=scui.focus||h.id<600||h.id>=600+STC_SETTING_COUNT||h.b!=3)continue;
            const auto r=SCUI_Call(STC_ROWS,STC_SETTINGS,h.a,0,NULL,NULL);
            const auto &s=stcSettings[h.a];char value[64];
            Com_sprintf(value,sizeof(value),"%.2f",Com_Clamp(s.min,s.max,r.number+dx*(h.a==22?.01f:.25f)));
            SCUI_Status(SCUI_Call(STC_VAR,0,0,0,r.name,value));scui.pointerMode=0;return true;
        }
    }
    if(dx||dy||k==A_TAB){move(dx,dy,k==A_TAB);return true;}
    if(k==A_MOUSE1&&!scui.pointerMode&&trap->Cvar_VariableValue("st_uiPadClick")){
        for(int i=0;i<scui.hitsCount;++i)if(scui.hits[i].id==scui.focus){SCUI_Click(scui.hits[i]);break;}
        return true;
    }
    return false;
}
} // namespace controlNavigation
