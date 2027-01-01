static std::string texture(const STAvatarImage &image,bool scratch){
    if(!image.width||!image.height||image.rgba.size()!=size_t(image.width)*image.height*4)return {};
    unsigned long long hash=14695981039346656037ULL;
    for(unsigned char c:image.rgba)hash=(hash^c)*1099511628211ULL;
    hash=(hash^image.width)*1099511628211ULL;hash=(hash^image.height)*1099511628211ULL;
    char name[96];snprintf(name,sizeof(name),"profiles/st_identity/%s_%016llx.tga",scratch?"source":"avatar",hash);
    // All three renderers accept power-of-two art. Keep the original image for the final crop.
    unsigned width=textureExtent(image.width),height=textureExtent(image.height);
    size_t bytes=18+size_t(width)*height*4;
    fileHandle_t file=0;int existing=trap->FS_Open(name,&file,FS_READ);
    if(file){trap->FS_Close(file);if(existing==(int)bytes)return name;}
    std::vector<unsigned char> tga(bytes,0);
    tga[2]=2;tga[12]=width&255;tga[13]=width>>8;tga[14]=height&255;tga[15]=height>>8;
    tga[16]=32;tga[17]=0x28;
    for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){
        const unsigned char *p=&image.rgba[4*(std::min(y,image.height-1)*image.width+std::min(x,image.width-1))];
        unsigned char *dst=&tga[18+4*(y*width+x)];
        dst[0]=p[2];dst[1]=p[1];dst[2]=p[0];dst[3]=p[3];
    }
    trap->FS_Open(name,&file,FS_WRITE);if(!file)return {};
    int written=trap->FS_Write(tga.data(),(int)tga.size(),file);trap->FS_Close(file);
    return written==(int)tga.size()?name:"";
}
static bool acceptCrop(){
    float u,v,uw,vh;cropBounds(u,v,uw,vh);
    STAvatarImage img;img.width=img.height=256;img.rgba.resize(256*256*4);
    unsigned sum[16*16*3]={};
    for(int y=0;y<256;y++)for(int x=0;x<256;x++){
        float sx=std::max(0.f,(u+uw*(x+.5f)/256)*source.width-.5f),sy=std::max(0.f,(v+vh*(y+.5f)/256)*source.height-.5f);
        unsigned ix=std::min(source.width-1,(unsigned)sx),iy=std::min(source.height-1,(unsigned)sy);
        unsigned jx=std::min(source.width-1,ix+1),jy=std::min(source.height-1,iy+1);
        const unsigned char *tl=&source.rgba[(iy*source.width+ix)*4],*tr=&source.rgba[(iy*source.width+jx)*4],
            *bl=&source.rgba[(jy*source.width+ix)*4],*br=&source.rgba[(jy*source.width+jx)*4];
        float fx=sx-ix,fy=sy-iy;
        unsigned char *pixel=&img.rgba[(y*256+x)*4];
        for(int k=0;k<4;k++)pixel[k]=(unsigned char)((1-fy)*((1-fx)*tl[k]+fx*tr[k])+fy*((1-fx)*bl[k]+fx*br[k])+.5f);
        for(int k=0;k<3;k++){pixel[k]=(pixel[k]*pixel[3]+12*(255-pixel[3]))/255;sum[((y/16)*16+x/16)*3+k]+=pixel[k];}
        float nx=(x-127.5f)/128.f,ny=(y-127.5f)/128.f;
        pixel[3]=(unsigned char)(255*Com_Clamp(0.f,1.f,(1.f-sqrtf(nx*nx+ny*ny))*128.f));
    }
    std::string path=texture(img,false);if(path.empty()){status="Could not save this crop to your game profile.";return false;}
    unsigned char rgb[768];for(int i=0;i<768;i++)rgb[i]=(unsigned char)((sum[i]+128)/256);
    char wire[ST_FACE_CHARS];STFaceEncode(rgb,wire);draft.face=wire;draft.portrait=path;
    change(Identity);return true;
}
static bool save(){
    if(draft.name.find_first_not_of(" ")==std::string::npos){change(Identity);status="Enter a display name to save your profile.";return false;}
    char wire[ST_CARD_WIRE];STCardWrite(&draft.card,wire);
    if(draft.name!=saved.name){trap->Cvar_Set("name",draft.name.c_str());trap->Cvar_Set("ui_Name",draft.name.c_str());}
    if(draft.card.left!=saved.card.left){const char *v=draft.card.left?"1":"0";trap->Cvar_Set("saberHand",v);trap->Cvar_Set("ui_saberHand",v);}
    trap->Cvar_Set("st_profileTagline",draft.tagline.c_str());
    trap->Cvar_Set("st_identitySaved",wire);trap->Cvar_Set("st_identityPicture",draft.portrait.c_str());
    trap->Cvar_Set("st_identityThumbnail",draft.face.c_str());trap->Cvar_Set("st_identityShared",draft.share?"1":"0");
    trap->Cvar_Set("stpc",draft.share?wire:"");trap->Cvar_Set("stpa",draft.share?draft.face.c_str():"");
    saved=draft;status="Profile saved.";return true;
}
static bool goGalleryOnLeave=false;
static void leave(){
    bool isGallery=SPUI_IsMenu();change(Closed);
    if(goGalleryOnLeave){
        goGalleryOnLeave=false;gallery=true;
        if(!isGallery)Menus_OpenByName(RUI_Connected()?"ingame_player":"playerMenu");
        spui.active=false;return;
    }
    gallery=false;
    if(profileOwner&&isGallery){
        Menus_CloseByName(lastMenu.c_str());Menus_OpenByName(RUI_Connected()?"ingame":"mainMenu");
    }
}
static void requestLeave(bool appearance=false){
    goGalleryOnLeave=appearance;
    if(!(draft==saved)){returnPage=page;change(Confirm);}
    else leave();
}
static std::string editValue(){
    if(editing==GifQuery)return gifQuery;
    if(editing==EditTagline)return draft.tagline;
    if(editing==EmblemQuery)return markQuery;
    if(editing==Compose)return messageDraft;
    if(editing==Search)return query;
    if(editing==EditClan)return draft.card.clan;
    if(editing==EditTeam)return draft.card.team;
    return draft.name;
}
static void edited(const std::string &v){
    if(editing==GifQuery)gifQuery=v;
    else if(editing==EmblemQuery){markQuery=v;filterMarks();}
    else if(editing==EditTagline)draft.tagline=v;
    else if(editing==Compose)messageDraft=v;
    else if(editing==Search){query=v;filter();}
    else if(editing==EditName)draft.name=v;
    else if(editing==EditClan)Q_strncpyz(draft.card.clan,v.c_str(),sizeof(draft.card.clan));
    else if(editing==EditTeam)Q_strncpyz(draft.card.team,v.c_str(),sizeof(draft.card.team));
}
static void append(const char *bytes){
    std::string value=replaceText?"":editValue();replaceText=false;
    size_t limit=editing==GifQuery?80:editing==EditTagline?60:editing==EmblemQuery?48:editing==Compose?300:editing==EditName?MAX_NETNAME-1:editing==Search?48:ST_CARD_LABEL-1;
    for(size_t i=0,n=strlen(bytes);i<n;){
        unsigned char c=bytes[i];size_t k=c<128?1:(c&224)==192?2:(c&240)==224?3:(c&248)==240?4:0;
        if(!k||i+k>n){++i;continue;}
        bool valid=true;for(size_t j=1;j<k;j++)if(((unsigned char)bytes[i+j]&192)!=128)valid=false;
        if(valid&&(STCardSafe(c)||(c=='^'&&editing==EditName)||((editing==Compose||editing==GifQuery)&&c>=32&&c!=127))&&value.size()+k<=limit)value.append(bytes+i,k);
        i+=k;
    }
    edited(value);
}
// A controller types on the same on-screen keyboard as the rest of the game.
static int padField=0;
static void padFinish(const char *text){
    if(!text||!padField){padField=0;return;}
    editing=padField;edited("");append(text);editing=padField=0;
}
static bool padType(int id){
    const int keyboard=trap->Cvar_VariableValue("st_virtualKeyboard");
    if(themeClassic||!(keyboard==1||(keyboard==0&&trap->Cvar_VariableValue("st_uiPadClick")&&!trap->Cvar_VariableValue("st_physicalKeyboard"))))return false;
    const char *title=id==EditName?"Display name":id==EditTagline?"Tagline":id==EditClan?"Clan":id==EditTeam?"Team":id==Search?"Country or region":id==EmblemQuery?"Search emblems":NULL;
    if(!title)return false;
    editing=id;const std::string value=editValue();editing=0;padField=id;
    SPN_OpenField(value.c_str(),padFinish,title,id==EditTagline?60:id==EmblemQuery||id==Search?48:id==EditName?MAX_NETNAME-1:ST_CARD_LABEL-1,false);
    return true;
}
static void act(int id){
    editing=0;
    if(padType(id)){focus=id;return;}
    if(loungeAction(id))return;
    if(page==Slots&&slotAction(id))return;
    if(id>=GalleryFirst && id<GalleryFirst+20){
        size_t i=(size_t)(markFirst+id-GalleryFirst);
        if(i<markMatches.size())draft.card.badge=stEmblems[markMatches[i]].id;
        return;
    }
    if(id>=PlateFirst&&id<PlateFirst+STP_COUNT){
        int k=id-PlateFirst;
        if(k<=STP_STYLE||k>=STP_AV){
            int v[STP_COUNT];STPlateValues(v);slideValue(id,(v[k]+1)%(stPlateSettings[k].high+1));
        }
        return;
    }
    if(id>=RegionStart&&id<RegionStart+7){
        int n=regionFirst+id-RegionStart;if(n<(int)matches.size())Q_strncpyz(draft.card.region,stRegions[matches[n]].code,3);
        change(regionsReturn);return;
    }
    if(id==LeftHand||id==RightHand){draft.card.left=id==LeftHand;return;}
    switch(id){
    case Back:
        if((page==Lounge||page==Community)&&tool!=LoungeTool::None)loungeAction(CloseTools);
        else if(page==Emblems||page==Crop)change(Identity);
        else if(page==LivePlate)change(Plates);
        else if(page==Plates)change(plateReturn);
        else if(page==Regions)change(regionsReturn);
        else if(page==Confirm)change(returnPage);
        else if(page==Identity||page==Details)requestLeave();
        else change(Closed);
        break;
    case ChooseMark:markQuery.clear();markCategory=-1;filterMarks();change(Emblems);break;
    case GalleryDone:change(Identity);break;
    case EmblemCategory:markCategory++;if(markCategory>=ST_EMBLEM_CATEGORY_COUNT)markCategory=-1;filterMarks();break;
    case EmblemUp:markFirst=std::max(0,markFirst-20);break;
    case EmblemDown:if(markFirst+20<(int)markMatches.size())markFirst+=20;break;
    case ResetTint:draft.card.rgb=ST_CARD_GOLD;break;
    case AllStyles:draft.card.styles=draft.card.styles==7?0:7;break;
    case ChoosePlate:plateReturn=page;change(Plates);break;
    case PreviewDistance:previewSample=(previewSample+1)%3;break;
    case PreviewWorld:if(RUI_Connected())change(LivePlate);break;
    case ShowSlots:slotsOpen(false);break;case StoreSlots:if(save())slotsOpen(true);break;
    case OpenIdentity:change(Identity);break;case OpenDetails:change(Details);break;
    case Appearance:requestLeave(true);break;
    case OpenLounge:resetLoungeView();change(Lounge);break;case OpenAbout:change(About);break;case OpenCredits:change(Credits);break;
    case Site:case Discord:if(!STCommunityLink(id==Discord))status=id==Site?"cyberz0mb.github.io/SaberTrials/":"Open #saber-trials-lounge in the Saber Trials Discord.";break;
    case Connect:trap->Cvar_Set("st_communityConnect","1");status="Finish sign-in to enter the lounge.";break;
    case LinkChannel:if(auto a=STCommunityAdapter())a->linkOfficialChannel();break;
    case Send:{auto a=STCommunityAdapter();if(a&&messageDraft.find_first_not_of(' ')!=std::string::npos&&a->send(messageDraft.c_str())){pendingMessage=messageDraft;}break;}
    case EmblemQuery:case EditTagline:case EditName:case EditClan:case EditTeam:case Search:case Compose:editing=id;replaceText=false;focus=id;break;
    case ChooseRegion:regionsReturn=page;query.clear();filter();change(Regions);editing=Search;break;
    case NoRegion:draft.card.region[0]=0;change(regionsReturn);break;
    case Prev:regionFirst=std::max(0,regionFirst-7);break;
    case Next:regionFirst=std::min(std::max(0,(int)matches.size()-1),regionFirst+7);break;
    case Single:case Dual:case Staff:draft.card.styles^=1u<<(id-Single);break;
    case Hand:draft.card.left=!draft.card.left;break;case Share:draft.share=!draft.share;break;
    case Nameplates:case AimCards:{const char *key=id==Nameplates?"st_playerNameplates":"st_playerAimCards";trap->Cvar_Set(key,trap->Cvar_VariableValue(key)?"0":"1");break;}
    case Save:{bool exiting=page==Confirm;if(save()&&exiting)leave();break;}
    case Discard:draft=saved;leave();break;
    case Keep:change(returnPage);break;
    case Pick:{
        STAvatarImage image;std::string error;if(!STAvatarPick(image,error)){status=error;break;}
        std::string path=texture(image,true);
        if(path.empty()){status="Could not load this image into the preview.";break;}
        cropShader=trap->R_RegisterShaderNoMip(path.c_str());
        STAvatarReleaseSource(get("fs_homepath"),get("fs_game"),path);
        if(!cropShader){status="Could not display this image.";break;}
        source=std::move(image);zoom=1;cx=cy=.5f;change(Crop);break;
    }
    case ClearAvatar:draft.portrait.clear();draft.face.clear();break;
    case CancelCrop:act(Back);break;case UseCrop:acceptCrop();break;case Center:cx=cy=.5f;break;
    case ZoomOut:zoom=std::max(1.f,zoom/1.2f);break;case ZoomIn:zoom=std::min(6.f,zoom*1.2f);break;
    }
}
static bool key(int k,qboolean down){
    if(page==Closed)return false;
    if(spName.active&&spName.finishField&&!themeClassic){SPN_Key(k,down);return true;}
    if(page==Slots&&slotKey(k,down))return true;
    if(!down){if(k==A_MOUSE1){drag=false;dragHistory=false;sliding=-1;}return true;}
    if(k==A_JOY0||k==A_KP_ENTER)k=A_ENTER;else if(k==A_JOY1||k==A_MOUSE2)k=A_ESCAPE;
    else if(k==A_JOY11)k=A_CURSOR_UP;else if(k==A_JOY12)k=A_CURSOR_DOWN;
    else if(k==A_JOY13)k=A_CURSOR_LEFT;else if(k==A_JOY14)k=A_CURSOR_RIGHT;
    if(k==A_MOUSE1){
        keyboard=false;editing=0;
        if((page==Lounge||page==Community)&&grabThumb())return true;
        for(const Rail &r:rails)if(over(r.x-4,r.y,r.w+8,14)){
            sliding=focus=r.id;slideValue(r.id,(int)floorf(r.low+Com_Clamp(0.f,1.f,(uiInfo.uiDC.cursorx-r.x)/r.w)*(r.high-r.low)+.5f));return true;
        }
        if(page==Crop){float w=242*uiInfo.uiDC.yscale/uiInfo.uiDC.xscale;if(over(cropMid-w/2,cropTop,w,242)){drag=true;dragX=uiInfo.uiDC.cursorx;dragY=uiInfo.uiDC.cursory;return true;}}
        for(size_t i=0;i<hits.size();++i){const Hit h=hits[i];if(over(h.x,h.y,h.w,h.h)){focus=h.id;trap->S_StartLocalSound(uiInfo.uiDC.Assets.menuEnterSound,CHAN_LOCAL_SOUND);act(h.id);break;}}
        return true;
    }
    if(editing){
        bool ctrl=trap->Key_IsDown(A_CTRL);
        if(k==A_ENTER||k==A_ESCAPE){
            if(k==A_ENTER&&editing==Compose)act(Send);
            else if(editing==GifQuery)act(k==A_ENTER?RunQuery:CloseTools);
            editing=0;return true;
        }
        if(ctrl&&(k=='a'||k=='A')){replaceText=true;return true;}
        if(ctrl&&(k=='v'||k=='V')){char text[512]={};trap->GetClipboardData(text,sizeof(text));append(text);return true;}
        if(k==A_BACKSPACE||k==A_DELETE){
            auto s=editValue();if(replaceText)s.clear();else if(!s.empty()){
                s.resize(stemoji::previous(s.c_str(),int(s.size())));}
            replaceText=false;edited(s);return true;
        }
        if(k&K_CHAR_FLAG){
            int cp=k&~K_CHAR_FLAG;
            if(!ctrl&&cp>=32&&cp!=127){
                if(cp<128){char t[]={(char)cp,0};append(t);}
                else if(cp<=255&&editing==EditName){
                    std::string text=replaceText?"":editValue();replaceText=false;
                    if(text.size()<MAX_NETNAME-1){text+=(char)cp;edited(text);}
                }else{char t[5]={0};if(ST_UTF8Write((unsigned)cp,t))append(t);}
            }
            return true;
        }
        if(k!=A_TAB&&k!=A_MWHEELUP&&k!=A_MWHEELDOWN&&k!=A_CURSOR_DOWN)return true;
        editing=0;
    }
    if(k==A_ESCAPE){act(Back);return true;}
    if(k==A_MWHEELUP||k==A_MWHEELDOWN){
        if(page==Emblems)act(k==A_MWHEELUP?EmblemUp:EmblemDown);
        if((page==Lounge||page==Community)&&tool==LoungeTool::None)setHistoryY(historyY+(k==A_MWHEELUP?-44:44));
        if(page==Regions)regionFirst=Com_Clampi(0,std::max(0,(int)matches.size()-7),regionFirst+(k==A_MWHEELUP?-3:3));
        if(page==Crop)act(k==A_MWHEELUP?ZoomIn:ZoomOut);return true;
    }
    if((page==Lounge||page==Community)&&tool==LoungeTool::None){
        if(k==A_HOME||k==A_END){setHistoryY(k==A_HOME?0.f:float(historyMax));return true;}
        if(k==A_PAGE_UP||k==A_PAGE_DOWN){setHistoryY(historyY+(k==A_PAGE_UP?-feedHeight:feedHeight));return true;}
    }
    if(k==A_CURSOR_LEFT||k==A_CURSOR_RIGHT)for(const Rail &r:rails)if(r.id==focus){
        int value=r.id==CropZoom?(int)(zoom*100):r.id>=TintFirst?(draft.card.rgb>>(8*(2-r.id+TintFirst)))&255:(int)trap->Cvar_VariableValue(stPlateSettings[r.id-PlateFirst].key);
        int step=std::max(1,(r.high-r.low)/50);slideValue(r.id,Com_Clampi(r.low,r.high,value+(k==A_CURSOR_LEFT?-step:step)));return true;
    }
    if(page==Crop&&(k==A_CURSOR_LEFT||k==A_CURSOR_RIGHT||k==A_CURSOR_UP||k==A_CURSOR_DOWN)){
        float a,b,w,h;cropBounds(a,b,w,h);cx+=(k==A_CURSOR_RIGHT?1:k==A_CURSOR_LEFT?-1:0)*w*.06f;cy+=(k==A_CURSOR_DOWN?1:k==A_CURSOR_UP?-1:0)*h*.06f;return true;
    }
    if(k==A_TAB||k==A_CURSOR_UP||k==A_CURSOR_DOWN||k==A_CURSOR_LEFT||k==A_CURSOR_RIGHT){
        keyboard=true;if(hits.empty())return true;
        int step=k==A_CURSOR_UP||k==A_CURSOR_LEFT||(k==A_TAB&&trap->Key_IsDown(A_SHIFT))?-1:1;
        int i=0;while(i<(int)hits.size()&&hits[i].id!=focus)i++;
        focus=hits[i==(int)hits.size()?(step>0?0:hits.size()-1):(i+step+(int)hits.size())%hits.size()].id;return true;
    }
    if(k==A_ENTER&&focus)act(focus);
    return true;
}
