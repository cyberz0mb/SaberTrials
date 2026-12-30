/* Included inside identityMenu after ui_identity_input.inc. */
enum SlotHit {
    SlotFirst=2000,SlotCreate=2010,SlotSave,SlotLoad,SlotRename,SlotDuplicate,
    SlotDelete,SlotCancel,SlotAccept,SlotField,SlotBack,SlotRefresh
};
enum class SlotDialog { Browse, Create, Rename, Destination, CopyName, Overwrite, CopyOver, Remove, ReplaceEdits };
static struct {
    stSlots::Shelf shelf;
    std::array<std::string,stSlots::Count> thumbs,dates;
    int selected=0, source=-1;
    SlotDialog dialog=SlotDialog::Browse;
    std::string name;
    size_t caret=0;
    bool saveIntent=false,ready=false,text=false,selectAll=false;
} slotMenu;

static stSlots::Store slotStore(){return stSlots::Store(get("fs_homepath"),get("fs_game"));}
static std::string slotOutfit(const std::string &model) {
    char key[2*MAX_QPATH+16];ST_OutfitKey(model.c_str(),key,sizeof(key));return key;
}
static std::string slotReadValue(const char *key) {
    // The identity editor can also create a slot before its edits are applied.
    if(!strcmp(key,"name"))return draft.name;
    if(!strcmp(key,"saberHand"))return draft.card.left?"1":"0";
    if(!strcmp(key,"st_identityPicture"))return draft.portrait;
    if(!strcmp(key,"st_identityThumbnail"))return draft.face;
    if(!strcmp(key,"st_identityShared"))return draft.share?"1":"0";
    if(!strcmp(key,"st_profileTagline"))return draft.tagline;
    if(!strcmp(key,"st_identitySaved")){char wire[ST_CARD_WIRE];STCardWrite(&draft.card,wire);return wire;}
    if(!strcmp(key,"ui_saber_type")) {
        std::string primary=get("saber1"),second=get("saber2");
        if(!primary.empty()&&UI_IsSaberTwoHanded(primary.c_str()))return "staff";
        return !second.empty()&&Q_stricmp(second.c_str(),"none")&&second!="0"?"dual":"single";
    }
    return get(key);
}
static void slotSetValue(const char *key,const std::string &value) {
    // An outfit only exists for its own model/skin. Register the computed native
    // key so a loaded hat/cape pair survives the next ordinary config write.
    if(!strncmp(key,"st_outfit_",10))trap->Cvar_Register(nullptr,key,"",CVAR_ARCHIVE);
    trap->Cvar_Set(key,value.c_str());
}
static void slotApplyMirrors(const stSlots::Values &v) {
    trap->Cvar_Set("ui_Name",v.at("name").c_str());
    trap->Cvar_Set("ui_saber",v.at("saber1").c_str());
    const auto &second=v.at("saber2");
    trap->Cvar_Set("ui_saber2",Q_stricmp(second.c_str(),"none")?second.c_str():"");
    trap->Cvar_Set("ui_saberHand",v.at("saberHand").c_str());
    for(int i=0;i<2;i++){
        int color=std::atoi(v.at(i?"color2":"color1").c_str());
        const char *preset=SaberColorToString((saber_colors_t)(color<=SABER_PURPLE?color:SABER_BLUE));
        trap->Cvar_Set(i?"g_saber2_color":"g_saber_color",preset);
        trap->Cvar_Set(i?"ui_saber2_color":"ui_saber_color",preset);
        trap->Cvar_Set(i?"ui_st_crystal2":"ui_st_crystal1",v.at(i?"st_crystal2":"st_crystal1").c_str());
        trap->Cvar_Set(i?"ui_stJaStyle2":"ui_stJaStyle1",v.at(i?"st_jaStyle2":"st_jaStyle1").c_str());
    }
    trap->Cvar_Set("ui_st_crystalWhiteCore",v.at("cg_crystalWhiteCore").c_str());
    ST_UIHybridGetCvar();
    trap->Cvar_Set("st_outfitRefresh","1");
    spui.draft.open(SPUI_Live());SPUI_SyncSelection();
}
static std::string slotThumb(const std::string &model) {
    const auto slash=model.find('/');const std::string folder=model.substr(0,slash);
    const std::string skin=slash==std::string::npos?"default":model.substr(slash+1);
    const std::string head=skin.substr(0,skin.find('|'));
    const std::string prefix="models/players/"+folder+"/icon_";
    for(const auto &variant:{head,std::string("default"),std::string("head_a1")})
        for(const char *ext:{".jpg",".png",".tga"})if(SPUI_Exists(prefix+variant+ext))return prefix+variant+ext;
    return {};
}
static bool slotRefresh() {
    std::string error;slotMenu.ready=slotStore().scan(slotMenu.shelf,error);
    for(int i=0;i<stSlots::Count;i++){
        const auto &s=slotMenu.shelf.slots[i];
        slotMenu.thumbs[i]=s.state==stSlots::State::Occupied?slotThumb(s.profile.values.at("model")):"";
        slotMenu.dates[i]=s.state==stSlots::State::Occupied?stSlots::localDate(s.profile.modified):"";
    }
    if(!slotMenu.ready)status=error;
    return slotMenu.ready;
}
static void slotPage(SlotDialog dialog,int first) {
    slotMenu.dialog=dialog;slotMenu.text=false;slotMenu.selectAll=false;
    status.clear();hits.clear();focus=first;editing=0;
}
static void slotsOpen(bool saveIntent) {
    change(Slots);slotMenu.saveIntent=saveIntent;slotMenu.source=-1;
    slotPage(SlotDialog::Browse,SlotFirst);slotRefresh();
    int index=slotMenu.shelf.lastLoaded;
    if(index<0){
        index=0;
        for(int i=0;i<stSlots::Count;i++)
            if(slotMenu.shelf.slots[i].state==(saveIntent?stSlots::State::Empty:stSlots::State::Occupied)){index=i;break;}
    }
    slotMenu.selected=index;focus=SlotFirst+index;
}
static void slotUserText(float x,float y,float w,float h,const std::string &s,const float *color,float size) {
    STML_Raw raw;label(x,y,w,h,s.c_str(),color,size);
}
static void slotCard(int i,float x,float y,float w,float h) {
    const auto &slot=slotMenu.shelf.slots[i];
    const bool selected=slotMenu.selected==i;
    const bool blocked=slot.state==stSlots::State::Inaccessible||
                       (slotMenu.dialog==SlotDialog::Destination&&i==slotMenu.source);
    const bool hover=slotMenu.ready&&!blocked&&hit(SlotFirst+i,x,y,w,h);
    SMUI_Image(selected?"gfx/st_profile/gold_button":"gfx/st_profile/panel",x,y,w,h);
    if(hover)UI_FillRect(x+12,y+h-4,w-24,1,smCyan);
    const float ratio=uiInfo.uiDC.yscale/uiInfo.uiDC.xscale;
    if(slot.state!=stSlots::State::Occupied) {
        const char *title=slot.state==stSlots::State::Empty?"Empty slot":slot.state==stSlots::State::Damaged?"Unreadable profile":"Unavailable slot";
        SMUI_Icon("gfx/st_profile/icon_card",x+19,y+15,24,selected?smGold:muted);
        label(x+37,y+8,w-50,23,title,selected?smGold:smWhite,.74f);
        label(x+37,y+31,w-50,14,va("Slot %02d",i+1),muted,.57f);
        return;
    }
    const auto &p=slot.profile;const auto &v=p.values;
    const float avatarH=31,avatarW=avatarH*ratio,thumbH=39,thumbW=thumbH*ratio;
    const float ax=x+8,tx=x+w-9-thumbW,textX=ax+avatarW+5;
    picture(v.at("st_identityPicture"),ax,y+12,avatarW,avatarH,v.at("st_identityThumbnail"));
    stProfileCard card={};STCardRead(v.at("st_identitySaved").c_str(),&card);
    const float emblemW=card.badge?18*ratio:0;
    slotUserText(textX,y+5,tx-textX-4,18,p.name,selected?smGold:smWhite,.73f);
    slotUserText(textX,y+23,tx-textX-emblemW-5,14,v.at("name"),smWhite,.59f);
    if(card.badge)cosmeticMark(card.badge,tx-emblemW*.5f-3,y+30,15,card.rgb);
    slotUserText(textX,y+37,tx-textX-3,13,slotMenu.dates[i],muted,.5f);
    const std::string &thumb=slotMenu.thumbs[i];
    if(!thumb.empty()) {
        const float aspect=SPUI_IconAspect(thumb),u=aspect>1?1/aspect:1,t=aspect<1?aspect:1;
        trap->R_SetColor(nullptr);
        trap->R_DrawStretchPic(tx,y+9,thumbW,thumbH,(1-u)/2,(1-t)/2,(1+u)/2,(1+t)/2,trap->R_RegisterShaderNoMip(thumb.c_str()));
    } else SMUI_Icon("gfx/st_profile/icon_appearance",tx+thumbW*.5f,y+12,30,muted);
    if(slotMenu.shelf.lastLoaded==i)UI_FillRect(ax,y+h-6,avatarW,2,smCyan);
}
static size_t slotGlyph(const std::string &s,size_t i) {
    if(i>=s.size())return 0;
    const unsigned char c=s[i];
    const size_t n=c>=0xc2&&c<=0xdf?2:c>=0xe0&&c<=0xef?3:c>=0xf0&&c<=0xf4?4:1;
    if(i+n>s.size())return 1;
    for(size_t j=1;j<n;j++)if(((unsigned char)s[i+j]&0xc0)!=0x80)return 1;
    return n;
}
static size_t slotPrevious(const std::string &s,size_t pos) {
    size_t previous=0;
    for(size_t i=0;i<pos;i+=slotGlyph(s,i))previous=i;
    return previous;
}
static std::string slotDefaultName(std::string stem,int except) {
    if(stem.empty())stem="Profile";
    for(int suffix=0;suffix<=stSlots::Count;suffix++){
        std::string text=stem,tail=suffix?" "+std::to_string(suffix+1):"";
        while(!text.empty()&&text.size()+tail.size()>stSlots::NameBytes){
            text.resize(slotPrevious(text,text.size()));
        }
        while(!text.empty()&&text.back()==' ')text.pop_back();
        const std::string candidate=text+tail;bool used=false;
        for(int i=0;i<stSlots::Count;i++)if(i!=except&&slotMenu.shelf.slots[i].state==stSlots::State::Occupied&&
            !Q_stricmp(slotMenu.shelf.slots[i].profile.name.c_str(),candidate.c_str()))used=true;
        if(!used&&stSlots::validName(candidate))return candidate;
    }
    return "Profile "+std::to_string(except+1);
}
static void slotNameDialog(SlotDialog dialog,const std::string &name) {
    slotPage(dialog,SlotField);slotMenu.name=name;slotMenu.caret=name.size();
    slotMenu.text=true;slotMenu.selectAll=true;
}
static bool slotNaming() {
    auto d=slotMenu.dialog;return d==SlotDialog::Create||d==SlotDialog::Rename||d==SlotDialog::CopyName;
}
static void slotPaint() {
    const auto d=slotMenu.dialog;
    if(d==SlotDialog::Browse||d==SlotDialog::Destination){
        const char *title=d==SlotDialog::Destination?"Duplicate profile":slotMenu.saveIntent?"Save profile":"Load profile";
        label(24,29,395,34,title,smWhite,1.14f);
        label(25,64,395,18,d==SlotDialog::Destination?"Choose a destination slot.":"Saved player profiles",muted,.61f);
        for(int i=0;i<stSlots::Count;i++)slotCard(i,23.f+(i%2)*201,91.f+(i/2)*61,197,56);
        if(d==SlotDialog::Destination){button(SlotCancel,23,365,98,29,"Cancel");return;}
        const auto state=slotMenu.shelf.slots[slotMenu.selected].state;
        if(slotMenu.ready&&state==stSlots::State::Occupied){
            button(SlotLoad,23,344,125,28,"Load profile",!slotMenu.saveIntent);
            button(SlotSave,156,344,125,28,"Save profile",slotMenu.saveIntent);
            button(SlotRename,289,344,130,28,"Rename");
            button(SlotDuplicate,156,382,125,28,"Duplicate");
            button(SlotDelete,289,382,130,28,"Delete");
        } else if(slotMenu.ready&&state==stSlots::State::Damaged){
            button(SlotSave,23,344,193,29,"Overwrite profile");
            button(SlotDelete,227,344,192,29,"Delete");
        } else if(slotMenu.ready&&state==stSlots::State::Empty){
            button(SlotCreate,23,344,193,29,"Create profile",true);
        }
        button(SlotBack,23,382,125,28,"Back");
        if(!slotMenu.ready||state==stSlots::State::Inaccessible)button(SlotRefresh,156,382,125,28,"Refresh");
        return;
    }
    const auto &s=slotMenu.shelf.slots[slotMenu.selected];
    const bool naming=slotNaming();
    const char *title=d==SlotDialog::Create?"Create profile":d==SlotDialog::Rename?"Rename profile":
        d==SlotDialog::CopyName?"Name duplicate":d==SlotDialog::Remove?"Delete profile?":
        d==SlotDialog::ReplaceEdits?"Load saved profile?":"Overwrite profile?";
    label(24,31,397,34,title,smWhite,1.14f);
    SMUI_Image("gfx/st_profile/panel",23,99,396,228);
    label(39,119,360,23,va("Slot %02d",slotMenu.selected+1),smCyan,.69f);
    if(naming) {
        label(39,157,355,20,"Profile name",muted,.64f);
        bool lit=hit(SlotField,39,181,361,38);
        RUI_Control(39,181,361,38,"field",slotMenu.text,lit);
        std::string value=slotMenu.name;
        if(slotMenu.text&&((uiInfo.uiDC.realTime/500)&1)==0)value.insert(slotMenu.caret,"|");
        slotUserText(47,183,344,34,value,slotMenu.text&&slotMenu.selectAll?smGold:smWhite,.79f);
    } else {
        if(s.state==stSlots::State::Occupied)slotUserText(39,153,358,28,s.profile.name,smGold,.88f);
        const char *detail=d==SlotDialog::Remove?"Permanently remove this saved setup?":
            d==SlotDialog::ReplaceEdits?"Replace the current unsaved identity edits?":
            d==SlotDialog::CopyOver?"Replace this slot with the selected duplicate?":"Replace this slot with your current player setup?";
        label(39,188,358,32,detail,smWhite,.69f);
    }
    button(SlotCancel,39,261,148,33,"Cancel",!naming);
    const char *accept=d==SlotDialog::Remove?"Delete":d==SlotDialog::ReplaceEdits?"Load":naming?
        (d==SlotDialog::Rename?"Rename":d==SlotDialog::CopyName?"Duplicate":"Create"):"Overwrite";
    button(SlotAccept,230,261,170,33,accept,naming);
}

static void slotBrowse(const std::string &message=std::string()) {
    slotPage(SlotDialog::Browse,SlotFirst+slotMenu.selected);
    if(slotRefresh())status=message;
}
static void slotCompleted(bool ok,const std::string &error,const char *success) {
    if(ok){slotBrowse(success);return;}
    if(slotNaming()&&(error.find("name")!=std::string::npos)){
        status=error;slotMenu.text=true;focus=SlotField;return;
    }
    slotBrowse(error);
}
static void slotLoadChosen() {
    const int i=slotMenu.selected;stSlots::Profile profile;std::string error;
    if(!slotStore().load(i,slotMenu.shelf.slots[i],profile,error)||
       !stSlots::apply(profile.values,slotOutfit,slotSetValue,error)){slotBrowse(error);return;}
    slotApplyMirrors(profile.values);
    readProfile();
    // Rebuild the normal bounded, opt-in identity payload from the local card.
    // No network field or client command can enter through the slot file.
    if(!save())return;
    change(Identity);status="Loaded "+profile.name+".";
}
static bool slotAction(int id) {
    if(page!=Slots)return false;
    const int i=slotMenu.selected;const auto &s=slotMenu.shelf.slots[i];const auto d=slotMenu.dialog;
    if(id==SlotBack||id==Back||id==SlotCancel){
        if(d==SlotDialog::Browse)change(Identity);
        else if(d==SlotDialog::CopyName||d==SlotDialog::CopyOver)
            slotPage(SlotDialog::Destination,SlotFirst+i);
        else slotPage(SlotDialog::Browse,SlotFirst+i);
        return true;
    }
    if(id==SlotRefresh){slotBrowse();return true;}
    if(!slotMenu.ready)return true;
    if(id>=SlotFirst&&id<SlotFirst+stSlots::Count&&(d==SlotDialog::Browse||d==SlotDialog::Destination)){
        int n=id-SlotFirst;
        if(slotMenu.shelf.slots[n].state==stSlots::State::Inaccessible)return true;
        if(d==SlotDialog::Destination&&n==slotMenu.source)return true;
        slotMenu.selected=n;focus=id;status.clear();
        if(d==SlotDialog::Destination){
            const std::string prefix="Copy of "+slotMenu.shelf.slots[slotMenu.source].profile.name;
            slotNameDialog(SlotDialog::CopyName,slotDefaultName(prefix,n));
        }
        return true;
    }
    if(d==SlotDialog::Browse) {
        const bool occupied=s.state==stSlots::State::Occupied;
        if(id==SlotCreate&&s.state==stSlots::State::Empty)
            slotNameDialog(SlotDialog::Create,slotDefaultName("Profile "+std::to_string(i+1),i));
        else if(id==SlotRename&&occupied)slotNameDialog(SlotDialog::Rename,s.profile.name);
        else if(id==SlotDuplicate&&occupied){
            slotMenu.source=i;
            int dest=(i+1)%stSlots::Count;
            for(int j=0;j<stSlots::Count;j++)if(slotMenu.shelf.slots[j].state==stSlots::State::Empty){dest=j;break;}
            slotMenu.selected=dest;slotPage(SlotDialog::Destination,SlotFirst+dest);
        }
        else if(id==SlotDelete&&(occupied||s.state==stSlots::State::Damaged))
            slotPage(SlotDialog::Remove,SlotCancel);
        else if(id==SlotSave&&(occupied||s.state==stSlots::State::Damaged)){
            slotMenu.name=occupied?s.profile.name:slotDefaultName("Profile "+std::to_string(i+1),i);
            slotPage(SlotDialog::Overwrite,SlotCancel);
        }
        else if(id==SlotLoad&&occupied){
            if(draft==saved)slotLoadChosen();
            else slotPage(SlotDialog::ReplaceEdits,SlotCancel);
        }
        return true;
    }
    if(id==SlotField&&slotNaming()){
        slotMenu.text=true;slotMenu.caret=slotMenu.name.size();focus=SlotField;return true;
    }
    if(id!=SlotAccept)return true;
    if(d==SlotDialog::ReplaceEdits){slotLoadChosen();return true;}
    if(slotNaming()&&!stSlots::validName(slotMenu.name)){
        status="Enter a name of up to 40 bytes without leading or trailing spaces.";
        slotMenu.text=true;focus=SlotField;return true;
    }
    if(d==SlotDialog::CopyName&&s.state!=stSlots::State::Empty){slotPage(SlotDialog::CopyOver,SlotCancel);return true;}
    std::string error;bool ok=false;
    if(d==SlotDialog::Create||d==SlotDialog::Overwrite) {
        stSlots::Values values;
        ok=stSlots::capture(slotReadValue,slotOutfit,values,error)&&slotStore().save(i,s,slotMenu.name,values,error);
        slotCompleted(ok,error,d==SlotDialog::Create?"Profile created.":"Profile saved.");
    } else if(d==SlotDialog::Rename) {
        ok=slotStore().rename(i,s,slotMenu.name,error);slotCompleted(ok,error,"Profile renamed.");
    } else if(d==SlotDialog::CopyName||d==SlotDialog::CopyOver) {
        ok=slotStore().duplicate(slotMenu.source,slotMenu.shelf.slots[slotMenu.source],i,s,slotMenu.name,error);
        slotCompleted(ok,error,"Profile duplicated.");
    } else if(d==SlotDialog::Remove){
        ok=slotStore().erase(i,s,error);slotCompleted(ok,error,"Profile deleted.");
    }
    return true;
}
static size_t slotBefore(size_t pos) {
    return slotPrevious(slotMenu.name,pos);
}
static size_t slotAfter(size_t pos) {
    return pos+slotGlyph(slotMenu.name,pos);
}
static void slotAppend(const std::string &bytes) {
    for(size_t i=0;i<bytes.size();){
        const size_t n=slotGlyph(bytes,i);
        std::string ch=bytes.substr(i,n);i+=n;
        if(!stSlots::validName("a"+ch+"a"))continue;
        if(slotMenu.selectAll){slotMenu.name.clear();slotMenu.caret=0;slotMenu.selectAll=false;}
        if(slotMenu.name.size()+n>stSlots::NameBytes)break;
        slotMenu.name.insert(slotMenu.caret,ch);slotMenu.caret+=n;status.clear();
    }
}
static void slotType(int value) {
    if(value>=32&&value<=255)slotAppend(std::string(1,char(value)));
}
static bool slotKey(int key,qboolean down) {
    if(page!=Slots)return false;
    if(!down)return true;
    if(key==A_JOY0||key==A_KP_ENTER)key=A_ENTER;
    else if(key==A_JOY1||key==A_MOUSE2)key=A_ESCAPE;
    else if(key==A_JOY11)key=A_CURSOR_UP;
    else if(key==A_JOY12)key=A_CURSOR_DOWN;
    else if(key==A_JOY13)key=A_CURSOR_LEFT;
    else if(key==A_JOY14)key=A_CURSOR_RIGHT;
    if(key==A_MOUSE1) {
        keyboard=false;
        for(const Hit &h:hits)if(over(h.x,h.y,h.w,h.h)){
            const int chosen=h.id;focus=chosen;trap->S_StartLocalSound(uiInfo.uiDC.Assets.menuEnterSound,CHAN_LOCAL_SOUND);
            return slotAction(chosen);
        }
        return true;
    }
    if(key==A_ESCAPE)return slotAction(SlotBack);
    const bool ctrl=trap->Key_IsDown(A_CTRL)!=0;
    if(slotMenu.text&&slotNaming()) {
        if(ctrl&&(key=='a'||key=='A')){slotMenu.selectAll=true;return true;}
        if(ctrl&&(key=='v'||key=='V')){char value[512]={};trap->GetClipboardData(value,sizeof(value));slotAppend(value);return true;}
        if(key==A_BACKSPACE||key==A_DELETE){
            if(slotMenu.selectAll){slotMenu.name.clear();slotMenu.caret=0;}
            else if(key==A_BACKSPACE&&slotMenu.caret){
                size_t previous=slotBefore(slotMenu.caret);slotMenu.name.erase(previous,slotMenu.caret-previous);slotMenu.caret=previous;
            } else if(key==A_DELETE){slotMenu.name.erase(slotMenu.caret,slotAfter(slotMenu.caret)-slotMenu.caret);}
            slotMenu.selectAll=false;return true;
        }
        if(key==A_CURSOR_LEFT||key==A_CURSOR_RIGHT||key==A_HOME||key==A_END){
            slotMenu.caret=key==A_HOME?0:key==A_END?slotMenu.name.size():key==A_CURSOR_LEFT?slotBefore(slotMenu.caret):slotAfter(slotMenu.caret);
            slotMenu.selectAll=false;return true;
        }
        if(key&K_CHAR_FLAG){if(!ctrl)slotType(key&~K_CHAR_FLAG);return true;}
        if(key==A_ENTER)return slotAction(SlotAccept);
        if(key!=A_TAB&&key!=A_CURSOR_DOWN&&key!=A_CURSOR_UP)return true;
        slotMenu.text=false;slotMenu.selectAll=false;
    }
    if(key==A_ENTER&&focus)return slotAction(focus);
    if(key==A_TAB||key==A_CURSOR_UP||key==A_CURSOR_DOWN||key==A_CURSOR_LEFT||key==A_CURSOR_RIGHT){
        keyboard=true;if(hits.empty())return true;
        if(focus>=SlotFirst&&focus<SlotFirst+stSlots::Count&&(key==A_CURSOR_UP||key==A_CURSOR_DOWN)){
            int id=focus+(key==A_CURSOR_UP?-2:2);
            for(const Hit &h:hits)if(h.id==id){focus=id;return true;}
        }
        int step=key==A_CURSOR_UP||key==A_CURSOR_LEFT||(key==A_TAB&&trap->Key_IsDown(A_SHIFT))?-1:1;
        int index=0;while(index<(int)hits.size()&&hits[index].id!=focus)++index;
        if(index==(int)hits.size())index=step>0?0:int(hits.size())-1;
        else index=(index+step+int(hits.size()))%int(hits.size());
        focus=hits[index].id;
    }
    return true;
}
