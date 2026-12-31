// The Profile and Community pages in the refreshed look. They share the action
// ids, input and drafts of the pages in ui_identity.inc; only drawing differs.
static const float formX=24, formW=362, stageX=404, stageMid=516;
static const float cropSide=242;

static void small(float x,float y,const char *text,const float *color=refresh::muted) { RUI_Text(x,y,.58f,text,color); }
static void raw(float x,float y,float w,float scale,const std::string &text,const float *color) {
    STML_Raw plain;
    SCUI_Label(x,y,w,scale,text.c_str(),color);
}
static bool primaryAction(int id) {
    return id==Connect || id==UseCrop || id==Save || id==GalleryDone || id==SlotAccept || id==SlotCreate;
}
static void modernButton(int id,float x,float y,float w,float h,const char *text,bool selected) {
    const bool lit=hit(id,x,y,w,h), primary=primaryAction(id);
    shell::button({x,y,w,h},text,lit,primary,selected&&!primary,true,std::min(.70f,h/36));
}
// A text field with its name above it, lit along its lower edge while in use.
static void input(int id,float x,float y,float w,const char *title,const std::string &value,const char *empty,float h) {
    if (title) small(x+1,y,title);
    const float top=title?y+16:y;
    const bool lit=hit(id,x,top,w,h);
    refresh::field(x,top,w,h,refresh::ease(refresh::key(x,top,30),lit||editing==id));
    std::string text=value;
    if (editing==id && ((uiInfo.uiDC.realTime/500)&1)==0) text+="|";
    const float ty=top+(h-15)/2;
    if (text.empty()) SCUI_Label(x+9,ty,w-18,.70f,empty,refresh::muted);
    else raw(x+9,ty,w-18,.70f,text,replaceText&&editing==id?refresh::cyan:refresh::text);
}
// A field that opens a page of choices. The caller draws what is chosen.
static bool opener(int id,float x,float y,float w,const char *title,float h=27) {
    small(x+1,y,title);
    const bool lit=hit(id,x,y+16,w,h);
    const float in=refresh::ease(refresh::key(x,y,31),lit);
    refresh::field(x,y+16,w,h,in);
    vec4_t color; shell::mix(refresh::muted,refresh::cyan,in,color);
    RUI_Text(x+w-15+3*in,y+16+(h-15)/2,.72f,">",color);
    return lit;
}
static void segment(int id,float x,float y,float w,float h,const char *text,bool on) {
    const bool lit=hit(id,x,y,w,h);
    const float in=refresh::ease(refresh::key(x,y,32),lit), set=refresh::ease(refresh::key(x,y,33),on,180);
    refresh::fill(x,y,w,h,refresh::ink,.62f);
    refresh::fill(x,y,w,h,refresh::cyan,.15f*set+.08f*in);
    refresh::fill(x,y+h-.9f,w,.9f,refresh::cyan,.30f);
    refresh::blade(x+2,y+h-.4f,w-4,refresh::cyan,set,1,1.3f);
    if (text) {
        vec4_t color; shell::mix(refresh::muted,refresh::text,std::max(in,set),color);
        RUI_ButtonLabel(x,y,w,h,.68f,text,color);
    }
}
static void choice(int id,float x,float y,float w,float h,const char *text,bool on) {
    const bool lit=hit(id,x,y,w,h);
    const float in=refresh::ease(refresh::key(x,y,34),lit);
    refresh::fill(x,y,w,h,refresh::cyan,.08f*in);
    refresh::fill(x,y+h-.6f,w,.6f,refresh::cyan,.14f);
    vec4_t color; shell::mix(refresh::muted,refresh::text,std::max(in,on?.8f:.35f),color);
    SCUI_Label(x+6,y+(h-13)/2,w-46,std::min(.66f,h/34),text,color);
    shell::toggle(x+w-32,y+(h-9)/2,on,lit);
}
// The player as everyone else meets them: on the platform, name overhead.
static void fighter(bool sample=false) {
    refresh::image("hologram",400,58,232,356,refresh::cyan,.20f);
    ST_ProfileStageOpen(stageX,84,224,340);
    preview(stageMid,88,31,214,sample);
}
static void heading(const char *title) {
    shell::header(title,"Player Profile",44);
}
static void statusLine(float right) {
    const bool pending=!(draft==saved) && (page==Identity || page==Details);
    const char *text=!status.empty()?status.c_str():pending?"Unsaved changes":"";
    if (!*text) return;
    const float w=std::min(210.f,(float)RUI_Width(text,.60f));
    SCUI_Label(right-w,452,210,.60f,text,status.empty()?refresh::muted:refresh::gold);
}
static float bottomButton(int id,float x,const char *text,bool fromRight=false,float extra=34) {
    const float w=std::max(66.f,RUI_Width(text,.70f)+extra);
    modernButton(id,fromRight?x-w:x,446,w,25,text,false);
    return w;
}

// Portrait, name, tag line and the three parts of the profile.
static void hero() {
    const float a=pixelAspect(), side=74, w=side*a;
    const bool hot=hit(Pick,formX,46,w,side);
    refresh::image("mote",formX-w*.3f,46-side*.3f,w*1.6f,side*1.6f,refresh::cyan,.16f+.14f*refresh::ease(refresh::key(formX,46,35),hot));
    picture(draft.portrait,formX,46,w,side,draft.face);
    const float x=formX+w+16, room=formX+formW-x;
    float at=x;
    const stEmblemDef *mark=STEmblemAvailable(draft.card.badge,STPlateLocalPack());
    if (mark && mark->id) { cosmeticMark(mark->id,at+12*a,64,25,draft.card.rgb); at+=24*a+8; }
    const std::string name=draft.name.empty()?"Unnamed player":draft.name;
    raw(at,50,x+room-at-28,1.26f,name,refresh::text);
    const float used=std::min(x+room-at-28,(float)RUI_Width(name.c_str(),1.26f));
    const int region=STRegionIndex(draft.card.region);
    if (region>=0) flag(region,at+used+9,58,13);
    std::string line=draft.tagline;
    if (line.empty()) {
        if (*draft.card.clan) line=draft.card.clan;
        if (*draft.card.team) line+=(line.empty()?"":"  /  ")+std::string(draft.card.team);
    }
    if (!line.empty()) raw(x+1,79,room,.68f,line,refresh::muted);
    else SCUI_Label(x+1,79,room,.68f,"Add a tagline to introduce yourself.",refresh::muted);
    float bx=x;
    const float pick=RUI_Width("Choose image",.62f)+22;
    modernButton(Pick,bx,99,pick,21,"Choose image",false); bx+=pick+8;
    if (!draft.portrait.empty()) modernButton(ClearAvatar,bx,99,RUI_Width("Restore default",.62f)+22,21,"Restore default",false);
}
static void tabs() {
    const struct { int id; const char *text; bool on; } list[]={
        {OpenIdentity,"Identity",page==Identity},{OpenDetails,"Player Card",page==Details},{Appearance,"Appearance",false}};
    float x=formX;
    refresh::fill(formX,164,formW,.7f,refresh::cyan,.18f);
    for (const auto &t:list) {
        const float w=RUI_Width(t.text,.78f)+22;
        shell::link(x,139,w,25,t.text,t.on,hit(t.id,x,139,w,25),.78f);
        x+=w+8;
    }
}
static void profileFoot() {
    float x=24;
    x+=bottomButton(Back,x,"Back")+8;
    bottomButton(ShowSlots,x,"Load Profile");
    const float w=RUI_Width("Save Profile",.70f)+44;
    const bool lit=hit(StoreSlots,616-w,446,w,25);
    shell::button({616-w,446,w,25},"Save Profile",lit,true);
    statusLine(616-w-12);
}
static void identityModern() {
    RUI_Text(25,21,.80f,"SABER TRIALS",refresh::muted);
    { const float x=25+RUI_Width("SABER TRIALS",.80f)+9; RUI_Text(x,21,.80f,"/",refresh::cyan); RUI_Text(x+11,21,.80f,"Player Profile",refresh::muted); }
    fighter(); hero(); tabs();
    const float half=(formW-14)/2, right=formX+half+14;
    if (page==Identity) {
        input(EditName,formX,186,half,"Display name",draft.name,"Enter a name",27);
        input(EditTagline,right,186,half,"Tagline",draft.tagline,"Optional",27);
        const stEmblemDef *mark=STEmblemAvailable(draft.card.badge,STPlateLocalPack());
        const bool marked=mark && mark->id;
        opener(ChooseMark,formX,250,half,"Name emblem");
        if (marked) cosmeticMark(mark->id,formX+18,279.5f,20,draft.card.rgb);
        SCUI_Label(formX+(marked?34:9),272,half-(marked?56:32),.70f,marked?mark->name:"Choose emblem",marked?refresh::text:refresh::muted);
        const int region=STRegionIndex(draft.card.region);
        opener(ChooseRegion,right,250,half,"Country or region");
        if (region>=0) flag(region,right+9,273,13);
        SCUI_Label(right+(region>=0?34:9),272,half-(region>=0?56:32),.70f,region<0?"Choose region":stRegions[region].name,region<0?refresh::muted:refresh::text);
        small(formX+1,316,"Preferred saber style");
        const char *names[]={"Single","Dual","Staff","All"}, *art[]={"single","dual","staff"};
        const float w=(formW-18)/4;
        for (int i=0;i<4;++i) {
            const float x=formX+i*(w+6), y=333, h=64;
            const bool on=i==3?draft.card.styles==7:(draft.card.styles&(1<<i)) && draft.card.styles!=7;
            segment(i==3?AllStyles:Single+i,x,y,w,h,NULL,on);
            const float *color=on?refresh::cyan:refresh::muted;
            if (i<3) icon(art[i],x+w/2,y+9,29,color);
            else for (int j=0;j<3;++j) icon(art[j],x+w/2+(j-1)*15,y+15,17,color);
            RUI_ButtonLabel(x,y+40,w,18,.64f,names[i],on?refresh::text:refresh::muted);
        }
    } else {
        input(EditClan,formX,186,half,"Clan",draft.card.clan,"Optional",27);
        input(EditTeam,right,186,half,"Team",draft.card.team,"Optional",27);
        small(formX+1,250,"Dominant hand");
        segment(LeftHand,formX,266,half/2-3,27,"Left",draft.card.left);
        segment(RightHand,formX+half/2+3,266,half/2-3,27,"Right",!draft.card.left);
        small(right+1,250,"Nameplate");
        modernButton(ChoosePlate,right,266,half,27,"Nameplate settings",false);
        const bool lit=hit(Share,formX,318,formW,52);
        const float in=refresh::ease(refresh::key(formX,318,36),lit);
        shell::card(formX,318,formW,52,.62f);
        refresh::fill(formX,318,formW,52,refresh::cyan,.07f*in);
        RUI_Text(formX+12,326,.74f,"Share my player card",refresh::text);
        SCUI_Label(formX+12,347,formW-78,.60f,"Other players see your emblem, portrait and card details.",refresh::muted);
        shell::toggle(formX+formW-40,339,draft.share,lit);
    }
    profileFoot();
}
static void emblemsModern() {
    heading("Name emblem");
    input(EmblemQuery,formX,84,206,NULL,markQuery,"Search emblems",27);
    modernButton(EmblemCategory,formX+214,84,formW-214,27,markCategory<0?"All categories":stEmblemCategoryNames[markCategory],markCategory>=0);
    const float w=(formW-24)/5, h=68;
    for (int i=0;i<20 && markFirst+i<(int)markMatches.size();++i) {
        const stEmblemDef &e=stEmblems[markMatches[markFirst+i]];
        const float x=formX+(i%5)*(w+6), y=122+(i/5)*(h+6);
        const bool on=e.id==draft.card.badge;
        segment(GalleryFirst+i,x,y,w,h,NULL,on);
        if (e.id) cosmeticMark(e.id,x+w/2,y+28,37,draft.card.rgb);
        SCUI_Centered(x+3,e.id?y+49:y+24,w-6,16,.54f,e.name,on?refresh::text:refresh::muted);
    }
    if (markMatches.empty()) RUI_Text(formX+2,136,.70f,"No emblem matches that search.",refresh::muted);
    const int pages=std::max(1,(int)(markMatches.size()+19)/20);
    if (markFirst>0) modernButton(EmblemUp,formX+formW-164,417,48,20,"<",false);
    SCUI_Centered(formX+formW-114,417,62,20,.60f,va("%d / %d",markFirst/20+1,pages),refresh::muted);
    if (markFirst+20<(int)markMatches.size()) modernButton(EmblemDown,formX+formW-48,417,48,20,">",false);
    const stEmblemDef *e=STEmblemAvailable(draft.card.badge,STPlateLocalPack());
    refresh::image("hologram",400,40,232,300,refresh::cyan,.18f);
    if (e && e->id) cosmeticMark(e->id,stageMid,150,128,draft.card.rgb);
    SCUI_Centered(410,222,212,22,.86f,e?e->name:"Off",refresh::text);
    preview(stageMid,284,30,212);
    const char *colors[]={"Red","Green","Blue"};
    for (int i=0;i<3;++i) slider(TintFirst+i,420,300+i*31,192,colors[i],(draft.card.rgb>>(16-8*i))&255,0,255,"");
    modernButton(ResetTint,466,398,100,23,"Reset color",false);
    bottomButton(Back,24,"Back");
    bottomButton(GalleryDone,616,"Done",true,60);
}
static void platesModern() {
    int v[STP_COUNT]; STPlateValues(v);
    heading("Nameplates");
    fighter(true);
    const char *modes[]={"Off","Always","On aim"};
    small(formX+1,84,"Show nameplates");
    modernButton(PlateFirst+STP_MODE,formX,100,112,26,modes[v[STP_MODE]],v[STP_MODE]!=0);
    small(formX+121,84,"Style");
    modernButton(PlateFirst+STP_STYLE,formX+120,100,122,26,v[STP_STYLE]?"Enhanced":"Classic JKA",false);
    small(formX+251,84,"Preview distance");
    modernButton(PreviewDistance,formX+250,100,112,26,va("%d units",previewDistances[previewSample]),false);
    const char *units[]={"%","%","%","%","%"," units"," px"};
    const float half=(formW-24)/2;
    for (int i=0;i<7;++i) {
        const int k=STP_SIZE+i; const stPlateSetting &s=stPlateSettings[k];
        slider(PlateFirst+k,formX,146+i*39,half,s.label,v[k],s.low,s.high,units[i]);
        const int j=STP_AV+i;
        choice(PlateFirst+j,formX+half+24,143+i*39,half,29,stPlateSettings[j].label,v[j]!=0);
    }
    const float w=bottomButton(Back,24,"Back");
    if (RUI_Connected()) bottomButton(PreviewWorld,24+w+8,"Live preview");
}
static void regionsModern() {
    heading("Country or region");
    fighter();
    input(Search,formX,84,250,NULL,query,"Search by name or country code",27);
    modernButton(NoRegion,formX+260,84,102,27,"No flag",!*draft.card.region);
    for (int i=0;i<7 && regionFirst+i<(int)matches.size();++i) {
        const int id=matches[regionFirst+i]; const float y=124+i*43;
        const bool lit=hit(RegionStart+i,formX,y,formW-12,40), on=!strcmp(stRegions[id].code,draft.card.region);
        shell::row(formX,y,formW-12,40,"",on,lit);
        flag(id,formX+12,y+10,20);
        SCUI_Label(formX+50,y+12,formW-80,.78f,stRegions[id].name,on||lit?refresh::text:refresh::muted);
    }
    if (matches.empty()) RUI_Text(formX+2,136,.70f,"No matching regions.",refresh::muted);
    const int over=(int)matches.size()-7;
    if (over>0) shell::scrollbar(formX+formW-7,124,7,298,Com_Clamp(0,1,regionFirst/(float)over),std::max(22.f,298*7.f/matches.size()),false);
    float x=24+bottomButton(Back,24,"Back")+8;
    if (regionFirst) x+=bottomButton(Prev,x,"Previous")+8;
    if (over>0 && regionFirst<over) bottomButton(Next,x,"Next");
}
static void cropModern() {
    heading("Frame your portrait");
    cropMid=formX+formW/2; cropTop=88;
    const float h=cropSide, w=h*pixelAspect(), x=cropMid-w/2, y=cropTop;
    if (drag) {
        float a,b,c,d; cropBounds(a,b,c,d);
        cx-=(uiInfo.uiDC.cursorx-dragX)*c/w; cy-=(uiInfo.uiDC.cursory-dragY)*d/h;
        dragX=uiInfo.uiDC.cursorx; dragY=uiInfo.uiDC.cursory;
    }
    float u,v,uw,vh; cropBounds(u,v,uw,vh);
    fighter();
    refresh::image("mote",x-w*.2f,y-h*.2f,w*1.4f,h*1.4f,refresh::cyan,.20f);
    const float su=(float)source.width/textureExtent(source.width), sv=(float)source.height/textureExtent(source.height);
    trap->R_SetColor(NULL);
    STPlateCircle(cropShader,x,y,w,h,u*su,v*sv,uw*su,vh*sv,smWhite);
    SCUI_Centered(formX,338,formW,18,.62f,"Drag to frame your image. Scroll to zoom.",refresh::muted);
    slider(CropZoom,formX+30,366,220,"Zoom",(int)(zoom*100),100,600,"%");
    modernButton(Center,formX+266,368,70,24,"Center",false);
    bottomButton(CancelCrop,24,"Cancel");
    bottomButton(UseCrop,616,"Use this image",true,44);
}
static void slotModern(int i,float x,float y,float w,float h) {
    const auto &slot=slotMenu.shelf.slots[i];
    const bool on=slotMenu.selected==i, blocked=slot.state==stSlots::State::Inaccessible ||
        (slotMenu.dialog==SlotDialog::Destination && i==slotMenu.source);
    if (slotMenu.ready && !blocked) segment(SlotFirst+i,x,y,w,h,NULL,on);
    else refresh::fill(x,y,w,h,refresh::ink,.40f);
    const float a=pixelAspect();
    if (slot.state!=stSlots::State::Occupied) {
        const char *title=slot.state==stSlots::State::Empty?"Empty slot":slot.state==stSlots::State::Damaged?"Unreadable profile":"Unavailable slot";
        RUI_Text(x+13,y+15,.74f,title,on?refresh::text:refresh::muted);
        small(x+13,y+35,va("Slot %d",i+1));
        return;
    }
    const auto &p=slot.profile; const auto &v=p.values;
    const float side=40, aw=side*a, ax=x+9, tx=ax+aw+9, art=54, artW=art*a, right=x+w-artW-6;
    const std::string &thumb=slotMenu.thumbs[i];
    if (!thumb.empty()) {
        const float aspect=SPUI_IconAspect(thumb), u=aspect>1?1/aspect:1, t=aspect<1?aspect:1;
        trap->R_SetColor(NULL);
        trap->R_DrawStretchPic(right+3,y+(h-art)/2,artW,art,(1-u)/2,(1-t)/2,(1+u)/2,(1+t)/2,trap->R_RegisterShaderNoMip(thumb.c_str()));
    }
    picture(v.at("st_identityPicture"),ax,y+(h-side)/2,aw,side,v.at("st_identityThumbnail"));
    raw(tx,y+9,right-tx-3,.72f,p.name,refresh::text);
    raw(tx,y+27,right-tx-3,.60f,v.at("name"),refresh::muted);
    raw(tx,y+42,right-tx-3,.52f,slotMenu.dates[i],refresh::muted);
    if (slotMenu.shelf.lastLoaded==i) refresh::fill(x,y,1.6f,h,refresh::gold);
}
static void slotsModern() {
    const auto d=slotMenu.dialog;
    const bool picking=d==SlotDialog::Destination, browse=d==SlotDialog::Browse || picking;
    heading(picking?"Duplicate profile":slotMenu.saveIntent?"Save profile":"Load profile");
    fighter();
    const size_t first=hits.size();
    for (int i=0;i<stSlots::Count;++i) slotModern(i,formX+(i%2)*(formW/2+4),88+(i/2)*74,formW/2-4,67);
    if (browse) {
        if (picking) {
            RUI_Text(formX+1,395,.62f,"Choose a slot for the copy.",refresh::muted);
            bottomButton(SlotCancel,24,"Cancel");
            return;
        }
        const auto state=slotMenu.shelf.slots[slotMenu.selected].state;
        float x=formX;
        auto tool=[&](int id,const char *text) { const float w=RUI_Width(text,.64f)+24; modernButton(id,x,392,w,23,text,false); x+=w+7; };
        bottomButton(SlotBack,24,"Back");
        auto lead=[&](int id,const char *text) {
            const float w=RUI_Width(text,.70f)+44; const bool lit=hit(id,616-w,446,w,25);
            shell::button({616-w,446,w,25},text,lit,true);
            return 616-w-12;
        };
        float right=604;
        if (!slotMenu.ready || state==stSlots::State::Inaccessible) tool(SlotRefresh,"Refresh");
        else if (state==stSlots::State::Occupied) {
            right=lead(slotMenu.saveIntent?SlotSave:SlotLoad,slotMenu.saveIntent?"Save here":"Load profile");
            tool(slotMenu.saveIntent?SlotLoad:SlotSave,slotMenu.saveIntent?"Load":"Save here");
            tool(SlotRename,"Rename"); tool(SlotDuplicate,"Duplicate"); tool(SlotDelete,"Delete");
        } else if (state==stSlots::State::Damaged) { tool(SlotSave,"Overwrite"); tool(SlotDelete,"Delete"); }
        else right=lead(SlotCreate,"Create profile");
        statusLine(right);
        return;
    }
    // A question about the chosen slot, asked over the page.
    hits.resize(first);
    const auto &s=slotMenu.shelf.slots[slotMenu.selected];
    const bool naming=slotNaming();
    const char *title=d==SlotDialog::Create?"Create profile":d==SlotDialog::Rename?"Rename profile":
        d==SlotDialog::CopyName?"Name the copy":d==SlotDialog::Remove?"Delete this profile?":
        d==SlotDialog::ReplaceEdits?"Load this profile?":"Overwrite this profile?";
    refresh::fill(0,0,640,480,refresh::ink,.66f);
    shell::dialog(170,160,300,146);
    RUI_Text(188,176,.98f,title,refresh::text);
    if (naming) {
        const bool lit=hit(SlotField,188,214,264,30);
        refresh::field(188,214,264,30,refresh::ease(refresh::key(188,214,37),lit||slotMenu.text));
        std::string value=slotMenu.name;
        if (slotMenu.text && ((uiInfo.uiDC.realTime/500)&1)==0) value.insert(slotMenu.caret,"|");
        raw(197,221,246,.76f,value,slotMenu.text&&slotMenu.selectAll?refresh::cyan:refresh::text);
    } else {
        if (s.state==stSlots::State::Occupied) raw(188,206,264,.78f,s.profile.name,refresh::cyan);
        const char *detail=d==SlotDialog::Remove?"This saved setup is removed for good.":
            d==SlotDialog::ReplaceEdits?"Your unsaved changes will be replaced.":
            d==SlotDialog::CopyOver?"The copy replaces what is in this slot.":"Your current setup replaces what is in this slot.";
        SCUI_Label(188,229,264,.64f,detail,refresh::muted);
    }
    if (!status.empty()) SCUI_Label(188,250,264,.56f,status.c_str(),refresh::gold);
    const char *accept=d==SlotDialog::Remove?"Delete":d==SlotDialog::ReplaceEdits?"Load":naming?
        (d==SlotDialog::Rename?"Rename":d==SlotDialog::CopyName?"Duplicate":"Create"):"Overwrite";
    modernButton(SlotCancel,188,268,126,26,"Cancel",false);
    modernButton(SlotAccept,326,268,126,26,accept,false);
}
static void confirmModern() {
    RUI_Text(25,21,.80f,"SABER TRIALS",refresh::muted);
    fighter();
    refresh::fill(0,0,640,480,refresh::ink,.60f);
    shell::dialog(160,170,320,124);
    RUI_Text(180,187,1.f,"Save your profile changes?",refresh::text);
    SCUI_Label(180,214,280,.64f,"You changed your profile and have not saved it yet.",refresh::muted);
    modernButton(Keep,180,252,90,27,"Keep editing",false);
    modernButton(Discard,276,252,72,27,"Discard",false);
    modernButton(Save,354,252,106,27,"Save and leave",false);
}
// Community pages share the header and a quiet list of places on the left.
static void communityRail(const char *title) {
    shell::header(title,"Community",44);
    const struct { int id; const char *text; bool on; } list[]={
        {OpenLounge,"Player lounge",page==Lounge||page==Community},{OpenAbout,"About",page==About},{OpenCredits,"Credits",page==Credits},{Site,"GitHub",false}};
    for (int i=0;i<4;++i) {
        const float y=103+i*32;
        shell::row(20,y,126,29,list[i].text,list[i].on,hit(list[i].id,20,y,126,29),.74f);
    }
    refresh::fill(152,103,.6f,320,refresh::cyan,.16f);
    bottomButton(Back,24,"Back");
}
static bool modernPaint() {
    if (themeClassic) return false;
    lit=0;
    shell::backdrop(page==Identity||page==Details?.62f:.72f);
    switch (page) {
    case Identity: case Details: identityModern(); break;
    case Regions: regionsModern(); break;
    case Crop: cropModern(); break;
    case Emblems: emblemsModern(); break;
    case Plates: platesModern(); break;
    case Slots: slotsModern(); break;
    case Confirm: confirmModern(); break;
    default: community(); break;
    }
    if (!status.empty() && page!=Identity && page!=Details && page!=Slots) SCUI_Label(170,452,300,.60f,status.c_str(),refresh::gold);
    if (spName.active && spName.finishField) { hits.clear(); rails.clear(); SPN_Draw(); return true; }
    refresh::track(500+page,lit);
    return true;
}
