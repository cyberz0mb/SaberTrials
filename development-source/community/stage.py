"""Apply the identity and navigation changes to a prepared Saber Trials source tree."""
from argparse import ArgumentParser
from pathlib import Path
import re
import os
import runpy
import shutil
from stage_profile_room import stage as stage_room

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]

def edit(path, old, new):
    data=path.read_bytes()
    crlf=b"\r\n" in data
    source=data.decode("utf-8").replace("\r\n","\n")
    if new in source:
        return
    if source.count(old)!=1:
        raise ValueError(f"{path}: expected one integration point for {old[:65]!r}")
    source=source.replace(old,new)
    path.write_bytes((source.replace("\n","\r\n") if crlf else source).encode("utf-8"))

def copy(names,folder):
    for name in names.split():
        shutil.copyfile(HERE/name,folder/name)

def stage_team_palette(tree):
    shutil.copyfile(ROOT/"development-source/multiteam/st_tffa_teams.h", tree/"codemp/game/st_tffa_teams.h")

def stage_lounge_ui(folder):
    stage_emoji_catalog(folder.parent/"qcommon")
    shutil.copyfile(ROOT/"development-source/profile/ui_st_name_keyboard.inc",folder/"ui_st_name_keyboard.inc")
    copy("ui_lounge_feed.inc ui_lounge_tools.inc lounge_media.h lounge_media.cpp lounge_playback.inc lounge_catalog.inc lounge_attribution.h",folder)
    shutil.copyfile(ROOT/"development-source/accounts/codemp/accounts/vendor/json.hpp",folder/"lounge_json.hpp")
    # GIPHY issues a client-side app key. Keep it out of versioned source.
    keyfile=ROOT/"client/giphy-client.key"
    key=os.environ.get("SABERTRIALS_GIPHY_KEY") or (keyfile.read_text().strip() if keyfile.exists() else "")
    if key and not re.fullmatch(r"[A-Za-z0-9]{12,128}",key):
        raise ValueError("Invalid GIPHY client key format")
    (folder/"lounge_app_key.h").write_text('#define ST_GIPHY_APP_KEY "'+key+'"\n',encoding="ascii")

def stage_emoji_catalog(common):
    shutil.copyfile(HERE/"st_emoji.h",common/"st_emoji.h")
    shutil.copyfile(HERE/"artwork/noto_entries.inc",common/"noto_entries.inc")

def stage_emoji_engine(folder):
    stage_emoji_catalog(folder.parent/"qcommon")
    pad=folder/"cl_st_console_pad.inc"
    integrated_chat="if(!chat && g_consoleField.buffer[0])" in pad.read_text(encoding="utf8")
    shutil.copyfile(ROOT/"development-source/controls/cl_st_console_pad.inc",pad)
    if integrated_chat:
        edit(pad,"if(chat || g_consoleField.buffer[0])","if(!chat && g_consoleField.buffer[0])")
    copy("st_emoji_art.h cl_emoji_menu.inc cl_emoji_input.inc chat_marks.h",folder)
    data=(HERE/"artwork/noto-smileys.bin").read_bytes()
    (folder/"noto_png_bytes.inc").write_text("\n".join(
        ",".join(str(byte) for byte in data[i:i+32])+"," for i in range(0,len(data),32)),encoding="ascii")
    anchor="const bool miss = entry.text != text || entry.language != language;"
    edit(folder/"cl_st_menu_font.inc",anchor,anchor+'\n#include "cl_emoji_menu.inc"')
    edit(folder/"cl_keys.cpp",'#include "cl_st_chat_input.inc"','#include "cl_st_chat_input.inc"\n#include "cl_emoji_input.inc"')
    chat=folder/"cl_st_chat_input.inc"
    edit(chat,'#include "qcommon/st_utf8.h"','#include "qcommon/st_utf8.h"\n#include "qcommon/st_emoji.h"')
    if 'ST_UTF8Previous(chatField.buffer,' in chat.read_text():
        chat.write_text(chat.read_text().replace('ST_UTF8Previous(chatField.buffer,','stemoji::previous(chatField.buffer,'),encoding='utf8')
    if 'ST_UTF8Read(chatField.buffer+cursor,&n);' in chat.read_text():
        chat.write_text(chat.read_text().replace('ST_UTF8Read(chatField.buffer+cursor,&n);','n=stemoji::nextBytes(chatField.buffer+cursor);'),encoding='utf8')
    edit(chat,'ST_UTF8Read(chatField.buffer+cursor,&remove);','remove=stemoji::nextBytes(chatField.buffer+cursor);')
    raster=folder/"st_chat_raster.h"
    if 'STReadMark(p,n);' in raster.read_text(encoding='utf8'):
        edit(raster,'STReadMark(p,n);','STReadMark(p,n,normalized);')

def ui(tree):
    stage_team_palette(tree)
    folder=tree/"codemp/ui"
    stage_lounge_ui(folder)
    copy("ui_identity.inc ui_identity_input.inc ui_profile_design.inc ui_profile_slots.inc ui_lounge_feed.inc lounge_media.h lounge_media.cpp ui_play.inc avatar_image.h avatar_image.cpp profile_slots.h profile_slots.cpp profile_slot_files.inc nameplate_draw.h profile_font.h emblem_catalog.h community_social.h profile_card.h avatar_thumbnail.h regions.h",folder)
    cm=folder/"CMakeLists.txt"
    cmtext=cm.read_text(encoding="utf8")
    if 'ui/profile_slots.cpp' not in cmtext:
        avatar='"$'+'{MPDir}/ui/avatar_image.cpp"'
        sources=avatar+' "$'+'{MPDir}/ui/profile_slots.cpp"'
        if avatar in cmtext:
            edit(cm,avatar,sources)
        else:
            edit(cm,'set(MPUIIncludeDirectories','set(MPUIFiles '+sources+')\nset(MPUIIncludeDirectories')
    edit(cm,'set(MPUILibraries "odbc32" "odbccp32")','set(MPUILibraries "odbc32" "odbccp32" "comdlg32" "ole32" "shell32" "windowscodecs")')
    if 'ui/lounge_media.cpp' not in cm.read_text(encoding="utf8"):
        avatar='"$'+'{MPDir}/ui/avatar_image.cpp"'
        edit(cm,avatar,avatar+' "$'+'{MPDir}/ui/lounge_media.cpp"')
    main=folder/"ui_main.c"
    edit(main,'static void ST_AddPauseBrowserButton();','namespace playMenu { static void bindReturns(); }\nstatic void ST_AddPauseBrowserButton();')
    edit(main,'    ST_AddPauseBrowserButton();','    playMenu::bindReturns();\n    ST_AddPauseBrowserButton();')
    edit(main,"void UI_Shutdown( void ) {",'#include "lounge_media.h"\nvoid UI_Shutdown( void ) {\n    STLoungeShutdownGIF();')
    edit(main,'#include "ui_st_main.inc"','#include "ui_st_main.inc"\n#include "ui_identity.inc"\n#include "ui_play.inc"')
    edit(main,'if (ST_JoinScript(name)) return;','if (identityMenu::script(name)) return;\n\t\tif (ST_JoinScript(name)) return;')
    edit(main,'if (MusicIsMenu(focused)) ST_MusicPaint(Menu_GetFocused());',
         'identityMenu::frame();\n\t\tif (identityMenu::page!=identityMenu::Closed) identityMenu::paint();\n'
         '\t\telse if (playMenu::paint()) {}\n\t\telse if (MusicIsMenu(focused)) ST_MusicPaint(Menu_GetFocused());')
    edit(main,'dlcMenu::paint();','if(identityMenu::page==identityMenu::Closed) dlcMenu::paint();')
    edit(main,'void UI_KeyEvent( int key, qboolean down ) {','void UI_KeyEvent( int key, qboolean down ) {\n    if(identityMenu::key(key,down))return;')
    edit(main,'trap->Cvar_Register(NULL, "st_uniform"', 'identityMenu::setup();\n\ttrap->Cvar_Register(NULL, "st_uniform"')
    shell=folder/"ui_st_main.inc"
    edit(folder/"ui_st_profile_draw.inc",'SCUI_Text(33,57,.95f,"Profile",scuText)','SCUI_Text(33,57,.95f,"Appearance",scuText)')
    edit(shell,'const char* labels[]={"Play","Profile","Controls","Setup","Exit"};',
         'const char* labels[]={"Play","Profile","Controls","Setup","Community","Exit"};')
    edit(shell,'if(strcmp(label,STML_Translate(label)))','if(!strcmp(button.name,"community")||strcmp(label,STML_Translate(label)))')
    edit(folder/"st_main_geometry.h",'{"exit","exit",317}', '{"community","info",317},{"exit","exit",363}')

    stage_room(tree)
    edit(folder/"ui_st_legacy.inc",'static qboolean LUI_IsFullscreen(){',
         'static qboolean LUI_IsFullscreen(){\n if(identityMenu::page==identityMenu::LivePlate)return qfalse;')
    edit(main,'if (trailMenu::liveView()) return;',
         'if (trailMenu::liveView()) return;\n if(identityMenu::page==identityMenu::LivePlate){identityMenu::paint();return;}')
    runpy.run_path(str(ROOT/"development-source/update-prompt/stage_update_prompt.py"))["ui"](tree)

def cgame(tree):
    stage_team_palette(tree)
    folder=tree/"codemp/cgame"
    copy("cg_identity.inc profile_card.h avatar_thumbnail.h nameplate_draw.h profile_font.h emblem_catalog.h",folder)
    shutil.copyfile(ROOT/"development-source/translator/st_utf8.h",tree/"codemp/qcommon/st_utf8.h")
    advances=ROOT/"development-source/windows-checkpoint/frontend/codemp/ui/st_rich_type.h"
    shutil.copyfile(advances,folder/"st_rich_type.h")
    view=folder/"cg_view.c"
    edit(view,"CG_ProcessSnapshots();","""CG_ProcessSnapshots();
    if(cg.snap){
        static int lastBodyScale=-1;
        int scale=cg.snap->ps.iModelScale;
        if(scale!=lastBodyScale){trap->Cvar_Set("ui_stLocalBodyScale",va("%d",scale));lastBodyScale=scale;}
    }""")
    draw=folder/"cg_draw.c"
    marker='static void CG_DrawCrosshairNames( void ) {'
    has_filter='CG_DuelHideEntity(' in draw.read_text(encoding='utf-8')
    prefix=('#define ST_CARD_DUEL_FILTER\n' if has_filter else '')+'#include "cg_identity.inc"\n'
    edit(draw,marker,prefix+marker)
    edit(draw,'CG_ScanForCrosshairEntity();','CG_ScanForCrosshairEntity();\n\tif(STDrawIdentity())return;')
    edit(draw,'if ( !cg_drawCrosshair.integer ) {\n\t\treturn;\n\t}\n\n\t// scan the known entities',
         'if ( !cg_drawCrosshair.integer ) {\n\t\tif(STCardSetting("st_plateMode",1)==1)STDrawIdentity();\n\t\treturn;\n\t}\n\n\t// scan the known entities')


def server(tree):
    folder=tree/"codemp/game"
    copy("profile_card.h avatar_thumbnail.h",folder)
    path=folder/"g_client.c"
    edit(path,'#include "g_local.h"','#include "g_local.h"\n#include "profile_card.h"\n#include "avatar_thumbnail.h"')
    anchor='trap->SetConfigstring( CS_PLAYERS+clientNum, buf );'
    edit(path,anchor,'''{
        stProfileCard card;
        char profile[ST_CARD_WIRE];
        const char *wire=Info_ValueForKey(userinfo,"stpc");
        if(STCardRead(wire,&card)) {
            const char *thumb; unsigned char rgb[768]; size_t used=strlen(buf);
            STCardWrite(&card,profile);
            if(used+5+strlen(profile)<sizeof(buf)) {
                Q_strcat(buf,sizeof(buf),va("stpc\\\\%s\\\\",profile));
                thumb=Info_ValueForKey(userinfo,"stpa");
                if(STFaceDecode(thumb,rgb)&&strlen(buf)+5+strlen(thumb)<sizeof(buf))
                    Q_strcat(buf,sizeof(buf),va("stpa\\\\%s\\\\",thumb));
            }
        }
    }
    '''+anchor)

def profile_asset_paths(folder):
    names={}
    content=ROOT/"assets/runtime-packages/community"
    for base in (content,HERE/"profile-stage-assets"):
        for asset in base.rglob("*"):
            if asset.is_file() and asset.suffix in (".png",".tga",".shader"):
                names[asset.relative_to(base).as_posix()]=0
    names["ui/assets/sabertrials/main/emblem.png"]=0
    names["ui/assets/sabertrials/rich/type.png"]=2
    cat=(HERE/"emblem_catalog.h").read_text(encoding="utf8")
    for name in re.findall(r'"(gfx/st_identity/local/[^"]+)"',cat):
        names[name if name.endswith(".txt") else name+".png"]=1
    (folder/"st_profile_asset_paths.inc").write_text("".join('{"%s",%d},\n'%(n,names[n]) for n in sorted(names,key=str.lower)),encoding="utf8")

def stage_lounge_cinematic(folder):
    # Borrow an idle cinematic image for the duration of a draw. Vanilla has 16.
    edit(folder/"cl_cin.cpp", "static int CIN_HandleForVideo(void) {", """int CIN_FreeLoungeSlot() {
    for (int i = MAX_VIDEO_HANDLES - 1; i >= 0; --i) {
        if (!cinTable[i].fileName[0]) return i;
    }
    return -1;
}

static int CIN_HandleForVideo(void) {""")

def engine(tree):
    from ranked_menu import embedded_navigation
    embedded_navigation(tree)
    folder=tree/"codemp/client"
    stage_lounge_cinematic(folder)
    stage_emoji_engine(folder)
    menu_font=folder/"cl_st_menu_font.inc"
    font_source=menu_font.read_text(encoding="utf8")
    for old_count in (128,192):
        old=f"ST_MenuTextureCount = {old_count}"
        if old in font_source:
            edit(menu_font,old,"ST_MenuTextureCount = 120")
    copy("cl_identity_peers.inc community_social.h profile_card.h avatar_thumbnail.h chat_marks.h identity_marks.h cl_profile_font.inc profile_font.h",folder)
    api=folder/"cl_cgameapi.cpp"
    edit(api,'#include "cl_st_menu_font.inc"','#include "cl_st_menu_font.inc"\n#include "cl_profile_font.inc"')
    edit(api,'cgi.R_Font_DrawString\t\t\t\t\t= re->Font_DrawString;','cgi.R_Font_DrawString = CL_ProfileFontDraw;')
    edit(api,'cgi.R_Font_StrLenPixels\t\t\t\t\t= re->Font_StrLenPixels;', 'cgi.R_Font_StrLenPixels = CL_ProfileFontWidth;\n        Cvar_Get("cl_stProfileUnicode","1",CVAR_ROM);')
    copy("cl_profile_assets.inc",folder)
    profile_asset_paths(folder)
    full=folder/"full_ui.inc"
    edit(full,'static const byte *CL_BuiltinPresentationFile(', '#include "cl_profile_assets.inc"\nvoid CL_ResetProfileArtwork(){profileArtwork::reset();}\nstatic const byte *CL_BuiltinPresentationFile(')
    edit(full,'if(presentationDepth<=0 || !path || !Q_stricmpn(path,"fonts/",6))return nullptr;',
         'if(presentationDepth<=0 || !path || !Q_stricmpn(path,"fonts/",6))return nullptr;\n    if(const byte *p=profileArtwork::find(path,len))return p;')
    edit(full,'const byte *CL_HudPresentationFile(const char *path,int *len) {',
         'const byte *CL_HudPresentationFile(const char *path,int *len) {\n    if(const byte *p=profileArtwork::find(path,len))return p;')
    edit(tree/"codemp/qcommon/files.cpp",'\t// free everything\n\tfor ( p = fs_searchpaths',
         '#if defined(_WIN32) && !defined(DEDICATED)\n\tif(!keepModuleFiles){extern void CL_ResetProfileArtwork();CL_ResetProfileArtwork();}\n#endif\n\t// free everything\n\tfor ( p = fs_searchpaths')
    # Foreign renderers enumerate shader scripts before the personal UI opens.
    # Only the package's fixed stage material is added to the renderer's file list.
    listing='\t// return a copy of the list\n\t*numfiles = nfiles;'
    stage_listing="""#if defined(_WIN32) && !defined(DEDICATED)
    if (!filter && !Q_stricmp(path, "shaders") && !Q_stricmp(extension, ".shader")) {
        extern const byte *CL_HudPresentationFile(const char *, int *);
        int bytes=0;
        if (CL_HudPresentationFile("shaders/st_profile_stage.shader", &bytes)) {
            char stageMaterial[]="st_profile_stage.shader";
            nfiles=FS_AddFileToList(stageMaterial,list,nfiles);
        }
    }
#endif
"""
    edit(tree/"codemp/qcommon/files.cpp",listing,stage_listing+listing)
    raster=folder/"st_chat_raster.h"
    edit(raster,'namespace stchat {','#include "chat_marks.h"\nnamespace stchat {')
    edit(raster,'std::wstring text;std::vector<ColorSpan> spans;',
         'std::wstring text;std::vector<ColorSpan> spans;\n        std::vector<STInlineMark> marks;')
    edit(raster,'int n;unsigned cp=ST_UTF8Read(p,&n);p+=n;', '''int n=0;int mark=STReadMark(p,n,normalized);
            if(mark>=0){marks.push_back({(UINT32)text.size(),mark});text+=(wchar_t)0x2003;p+=n;continue;}
            unsigned cp=ST_UTF8Read(p,&n);p+=n;''')
    edit(raster,'if(!mapping(0x600,0x8ff', '''const wchar_t *emoji[]={L"Segoe UI Emoji"};
        DWRITE_UNICODE_RANGE emojiRanges[]={{0x1f000,0x1faff},{0x2600,0x27bf}};
        fb->AddMapping(emojiRanges,2,emoji,1,nullptr,nullptr,nullptr,1.f);
        if(!mapping(0x600,0x8ff''')
    edit(raster,'brushes[7].Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);',
         'brushes[7].Get(),(D2D1_DRAW_TEXT_OPTIONS)(D2D1_DRAW_TEXT_OPTIONS_CLIP|4));\n        STDrawMarks(target.Get(),layout.Get(),marks,row);')
    shared=folder/"cl_shared_weather.inc"
    edit(shared,'#include "cl_discord_weather.inc"', '#include "cl_discord_weather.inc"\n#include "cl_identity_peers.inc"')
    edit(shared,'if (!stPrivateWeather::visible) stDiscordWeather::frame(now);',
         'stIdentityPeers::frame(now);\n    if (!stPrivateWeather::visible) stDiscordWeather::frame(now);')
    # Disconnect and reload paths release all local slot bindings immediately.
    data=shared.read_text(encoding="utf8")
    if 'stIdentityPeers::clear();' not in data:
        shared.write_text(data.replace('stDiscordWeather::stop();','stDiscordWeather::stop(); stIdentityPeers::clear();'),encoding="utf8")
    copy("cl_community_services.inc cl_lounge_media.inc cl_lounge_translation.inc lounge_attribution.h",folder)
    social=folder/"cl_social_dm.inc"
    edit(social,'#include "weather_social_api.h"','#include "weather_social_api.h"\n#include "community_social.h"')
    edit(social,'static const STWeatherSocialApi *weatherApi;', 'static const STWeatherSocialApi *weatherApi;\nstatic const STCommunitySocial *communityApi;')
    if 'getCommunity' not in social.read_text(encoding='utf8'):
        edit(social,'if(weather)weatherApi=weather();','if(weather)weatherApi=weather();\n'
             '                    auto getCommunity=reinterpret_cast<const STCommunitySocial *(*)()>(GetProcAddress(module,"STDiscordCommunityV2"));\n'
             '                    if(getCommunity)communityApi=getCommunity();')
    elif 'STDiscordCommunityV1' in social.read_text(encoding='utf8'):
        edit(social,'"STDiscordCommunityV1"','"STDiscordCommunityV2"')
    if 'STProfile_Social()' not in social.read_text(encoding='utf8'):
        edit(social,'void STChat_SocialFrame(){','const STCommunitySocial *STProfile_Social(){return socialDm::communityApi;}\nvoid STChat_SocialFrame(){')
    if 'st_communityConnect' not in social.read_text(encoding='utf8'):
        edit(social,'const auto signedIn=CL_SocialGameSession();','const auto signedIn=CL_SocialGameSession();\n    if(Cvar_VariableIntegerValue("st_communityConnect")){\n        Cvar_Set("st_communityConnect","0");connectAfterSignIn=true;\n        if(signedIn.empty())Cbuf_AddText("login\\n");else if(!ready&&!connecting)connect();\n    }\n    if(connectAfterSignIn&&!signedIn.empty()&&!connecting){connectAfterSignIn=false;if(!ready)connect();}')
    if '#include "cl_community_services.inc"' not in social.read_text(encoding='utf8'):
        edit(social,'void STChat_SocialFrame(){','#include "cl_community_services.inc"\nvoid STChat_SocialFrame(){\n    communityService::directory();')
    edit(social,'const auto signedIn=CL_SocialGameSession();','const auto signedIn=CL_SocialGameSession();\n    communityService::lounge(signedIn,socialDm::communityApi);')

def menu(data):
    from ranked_menu import ranked_navigation
    data=ranked_navigation(data)
    if 'name community rect' in data:return data
    anchor='itemDef { name exit rect 23 317 153 40'
    if data.count(anchor)!=2:raise ValueError('Unexpected main-menu layout')
    return data.replace(anchor,'itemDef { name community rect 23 317 153 40 type 1 text "Community" forecolor 0 0 0 0 visible 1 action { play "sound/interface/button1.wav" ; uiScript stCommunity ; } }\nitemDef { name exit rect 23 363 153 40')

if __name__=="__main__":
    ap=ArgumentParser()
    ap.add_argument("role",choices=["ui","cgame","server","engine"])
    ap.add_argument("tree",type=Path)
    args=ap.parse_args()
    globals()[args.role](args.tree)
