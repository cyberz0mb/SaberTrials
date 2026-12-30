"""Apply grouped navigation after the native Setup, compatibility, and preview overlays."""
from pathlib import Path
import shutil

SOURCE = Path(__file__).resolve().parents[1] / "development-source/setup"


def write(path, text):
    if path.read_text(encoding="utf-8") != text:
        path.write_text(text, encoding="utf-8", newline="\n")


def weather_control_ids(text):
    """Keep the original first 200 IDs and route a larger catalog without collisions."""
    for base in (2200,2400,2600,3700):
        text=text.replace(f'id>={base}&&id<{base}+SS_COUNT',f'setupSections::controlIndex({base},id)>=0')
    text=text.replace('ssui.focus>=2400 && ssui.focus<2400+SS_COUNT','setupSections::controlIndex(2400,ssui.focus)>=0')
    text=text.replace('h.id>=2400&&h.id<2400+SS_COUNT','setupSections::controlIndex(2400,h.id)>=0')
    return text.replace('h.id==2200+ssui.setting','h.id==setupSections::controlId(2200,ssui.setting)')


def replace(text, before, after):
    if before == after or after in text:
        return text
    if text.count(before) != 1:
        raise ValueError(f"Unexpected Setup insertion point: {before[:100]}")
    return text.replace(before, after, 1)


def copy(folder, *names):
    for name in names:
        if not (folder/name).exists() or (folder/name).read_bytes() != (SOURCE/name).read_bytes():
            shutil.copyfile(SOURCE/name, folder/name)


def catalog(tree):
    folder = tree/"codemp/ui"
    copy(folder, "st_setup_sections.h")
    path = folder/"st_setup_catalog.h"
    text = path.read_text()
    from weather_catalog import settings as weather_settings
    rows = (SOURCE/"world_settings.inc").read_text().splitlines() + weather_settings()
    for name in ("surface_settings.inc","character_fx_settings.inc"):
        rows.extend((SOURCE/name).read_text().splitlines())
    for row in rows:
        name = row.split('"')[1]
        text = "\n".join(line for line in text.split("\n") if not line.lstrip().startswith('{"'+name+'",'))
    text = text.replace("\n};\nstatic const int SS_COUNT", "\n"+"\n".join(rows)+"\n};\nstatic const int SS_COUNT")
    text = text.replace('"2",0,2,0,7,CVAR_ARCHIVE,0,1},\n {"r_fbo"', '"2",0,2,0,6,CVAR_ARCHIVE,0,1},\n {"r_fbo"')
    write(path, text)


def stage_engine(tree):
    catalog(tree)
    folder = tree/"codemp/client"
    copy(folder, "cl_st_section_policy.inc", "cl_st_fog_preview.inc", "cl_st_lighting.inc",
         "st_lighting_policy.h", "st_video_hardware.h")
    path = folder/"cl_st_setup.inc"
    text = path.read_text()
    text = replace(text, '#include "../ui/st_setup_catalog.h"', '#include "../ui/st_setup_catalog.h"\n#include "../ui/st_setup_sections.h"')
    text = replace(text, "static std::string SS_Disabled(int i){", '#include "cl_st_section_policy.inc"\nstatic std::string SS_Disabled(int i){\n const char *reason=SS_RendererRestriction(i); if(*reason) return reason;')
    text = text.replace(' if(!Q_stricmp(s.name,"r_ext_texture_filter_anisotropic")&&Cvar_VariableValue("r_ext_texture_filter_anisotropic_avail")==0)return "Anisotropic filtering unavailable.";\n',"")
    text = replace(text,"    auto key = stc::lower(name);","    SS_StageRendererPreference(name,text);\n    auto key = stc::lower(name);")
    text = text.replace("SS_PublishFogPreview(q->b==1);\n    SS_PublishWorldPreview(q->b==3);",
                        "SS_PublishFogPreview(q->b==1 || q->b==3);\n    SS_PublishWorldPreview(q->b==3);")
    text = replace(text, "SS_PublishFogPreview(q->b==1);",
                   "SS_PublishFogPreview(q->b==1 || q->b==3);\n    SS_PublishWorldPreview(q->b==3);")
    text = replace(text, "case 105:for(int i=0;", "case 105:if(q->b){SS_ResetSection(q->b-1);break;}for(int i=0;")
    text = replace(text,'say(std::string("Recommended: ")+names[tier]+". Apply to use this preset.");\n  }',
        'say(std::string("Recommended: ")+names[tier]+". Apply to use this preset.");\n  } else say(std::string(names[tier])+" preset selected. Apply changes to save it.");')
    text = replace(text, 'r->number=atof(value.c_str());Q_strncpyz(r->name,s.name',
            '''if(SS_VulkanDraft() && !strcmp(s.name,"r_ext_texture_filter_anisotropic") && atoi(value.c_str())>0)
      value=SS_Get("r_ext_max_anisotropy");
  r->number=atof(value.c_str());Q_strncpyz(r->name,s.name''')
    text = replace(text, 'auto target=SS_Cvar(name);if(s.kind==2', '''if(!Q_stricmp(s.name,"r_swapInterval") && (value=="2" || value=="3")) valid=true;
  if(!Q_stricmp(s.name,"r_ext_texture_filter_anisotropic") && value=="1") valid=true;
  auto target=SS_Cvar(name);if(s.kind==2''')
    # Vulkan selects its presentation mode when creating the swapchain.
    text = replace(text,'video|=restart==1;', '''if(p.first=="r_swapinterval" && stc::get(draft.value.vars,std::string("cl_renderer"))=="rd-vulkan")restart=1;
  video|=restart==1;''')
    text = replace(text,"static bool checked=false;if(checked)return;checked=true;",
                   "static bool checked=false;if(checked)return;checked=true;\n lighting::initialize();")
    text = replace(text,"void STSetup_DisplayReady(){",
                   "void STSetup_DisplayReady(){\n lighting::displayReady=true;lighting::review=true;")
    text = replace(text,"int now=Sys_Milliseconds();\n if((ssWaitingForVideo",
                   "int now=Sys_Milliseconds();\n lighting::frame(now);\n if((ssWaitingForVideo")
    text = replace(text,"    ssDraft.value.vars[key] = text;",
                   """    ssDraft.value.vars[key] = text;
    if (setupSections::among(name,{"st_lightingMode","cl_renderer","r_mode","r_customwidth","r_customheight"}))
        lighting::stage(ssDraft.value);""")
    text = replace(text, 'if(p.first=="r_intensity")Cvar_Get("r_intensity","1",CVAR_ARCHIVE);',
                   'if(p.first=="r_intensity")lighting::archive(SS_Cvar(p.first));')
    text = replace(text, ' case 105:if(q->b){SS_ResetSection(q->b-1);break;}for(int i=0;i<SS_COUNT;++i)if(ssSettings[i].tab==q->a&&SS_Disabled(i).empty())',
                   ' case 105:if(q->b){SS_ResetSection(q->b-1);break;}for(int i=0;i<SS_COUNT;++i)if(ssSettings[i].tab==q->a&&strcmp(ssSettings[i].name,"st_lightingMode")&&SS_Disabled(i).empty())')
    text = replace(text, 'if(r->status==1){auto size=stcDraft.value.vars.find("st_chatsize");',
                   'if(r->status==1){lighting::stage(stcDraft.value);auto size=stcDraft.value.vars.find("st_chatsize");')
    text = replace(text, '  ssDraft.value.vars[stc::lower(ssSettings[i].name)]=SS_Default(i);\n  break;',
                   '  SS_EditDraft(ssSettings[i].name,SS_Default(i).c_str());\n  break;')
    text = replace(text, """   const auto gpu=st_video::adapterKey(cls.glconfig.renderer_string);
   tier=st_video::recommend(gpu,st_video::dedicatedMiB(gpu),SDL_GetSystemRAM(),SDL_GetCPUCount(),
                            cls.glconfig.maxTextureSize,cls.glconfig.vidWidth,cls.glconfig.vidHeight);""",
                   "   tier=lighting::hardwareTier(cls.glconfig.vidWidth,cls.glconfig.vidHeight);")
    text = replace(text,"SS_PublishWorldPreview(q->b==3);","SS_PublishWorldPreview(q->b==3);\n    SS_PublishEffectPreview(q->b==3?q->name:nullptr);")
    write(path, text)


def stage_ui(tree):
    catalog(tree)
    folder = tree/"codemp/ui"
    copy(folder, "ui_st_section_nav.inc", "ui_st_section_draw.inc", "ui_st_section_actions.inc", "ui_st_live_preview.inc",
         "ui_st_preview_room.inc")
    path = folder/"ui_st_setup.inc"
    text = path.read_text()
    text = replace(text,'{"Video","Sound","Interface","Game Options","Network","Recording","Camera"}',
                        '{"Graphics","Audio","Interface","Gameplay","Network","Capture","Camera"}')
    text = replace(text,'#include "ui_st_live_preview.inc"', '#include "ui_st_section_nav.inc"\n#include "ui_st_live_preview.inc"')
    text = replace(text,'SSUI_Call(100);SSUI_Status(SSUI_Call(113,3,1));}', 'SSUI_Call(100);setupNav::start();setupNav::refreshRenderer();}')
    text = replace(text,'if(destination==-2){ssui.manager=0;', '''if(destination==-2 && setupNav::fromControls){
  const bool pause=SSUI_Ingame();
  char previous[64];Q_strncpyz(previous,ssui.menu,sizeof(previous));
  SSUI_End();Menus_CloseByName(previous);Menus_OpenByName(pause?"ingame_controls":"controlsMenu");
  SCUI_Start();controlNavigation::resumeAdvanced();return;
 }
 if(destination==-2){ssui.manager=0;''')
    text = replace(text,'SSUI_Start();SSUI_Go(-3);}', 'SSUI_Start();setupNav::fromControls=true;SSUI_Go(-3);}')
    if 'Enter a time from 00:00 to 24:00.' not in text:
        text = replace(text,'if(ssui.field==1){auto r=', '''if(ssui.field==1 && !strcmp(ssSettings[ssui.setting].name,"r_stSunHour") && strchr(ssui.edit,':')){
  int h,m;char trailing;
  if(sscanf(ssui.edit,"%d:%d%c",&h,&m,&trailing)!=2 || h<0 || h>24 || m<0 || m>59 || (h==24 && m)){
   Q_strncpyz(ssui.status,"Enter a time from 00:00 to 24:00.",sizeof(ssui.status));return qfalse;
  }
  Com_sprintf(ssui.edit,sizeof(ssui.edit),"%.5f",h+m/60.0);
 }
 if(ssui.field==1){auto r=''')
    text = replace(text,'if(ssui.field==1){auto r=SSUI_Call(102,ssui.setting,0,0,ssSettings[ssui.setting].name,ssui.edit);',
                   '''if(ssui.field==1){
  char native[64];const char *value=ssui.edit;
  if (setupSections::lightingPercent(ssSettings[ssui.setting].name)) {
   if (!setupNav::nativePercent(ssui.setting,ssui.edit,native,sizeof(native))) {
    Com_sprintf(ssui.status,sizeof(ssui.status),"Enter a percentage from 0 to %.0f.",100*ssSettings[ssui.setting].high);
    return qfalse;
   }
   value=native;
  }
  auto r=SSUI_Call(102,ssui.setting,0,0,ssSettings[ssui.setting].name,value);''')
    text = replace(text,'ssui.replace=field!=2;Q_strncpyz(ssui.edit,value,sizeof(ssui.edit));',
                   '''ssui.replace=field!=2;
 if (field==1 && setting>=0 && setupSections::lightingPercent(ssSettings[setting].name))
  setupNav::percentText(atof(value),ssui.edit,sizeof(ssui.edit));
 else Q_strncpyz(ssui.edit,value,sizeof(ssui.edit));''')
    if '0=Off|1=On|2=Adaptive|3=Mailbox' not in text:
        text = replace(text,'Q_strncpyz(out,ssSettings[i].choices,size);', '''Q_strncpyz(out,ssSettings[i].choices,size);
 if(!strcmp(setupNav::renderer,"rd-vulkan")){
  if(!strcmp(ssSettings[i].name,"r_swapInterval")) Q_strncpyz(out,"0=Off|1=On|2=Adaptive|3=Mailbox",size);
  if(!strcmp(ssSettings[i].name,"r_ext_texture_filter_anisotropic")) Q_strncpyz(out,"0=Off|1=1x|2=2x|4=4x|8=8x|16=16x",size);
 }else if(!strcmp(ssSettings[i].name,"r_dlightMode")) Q_strncpyz(out,"0=Classic|1=Standard|2=Shadow-mapped",size);''')
    text = replace(text,' if(!strcmp(setupNav::renderer,"rd-vulkan")){',
                   ''' if(!strcmp(ssSettings[i].name,"r_vertexLight")) Q_strncpyz(out,"0=Baked lightmaps|1=Vertex lighting",size);
 if(!strcmp(setupNav::renderer,"rd-vulkan")){''')
    text = replace(text,'static void SSUI_Click(stcHit_t h){', '#include "ui_st_section_actions.inc"\nstatic void SSUI_Click(stcHit_t h){')
    text = replace(text,'int id=h.id;ssui.focus=id;', 'int id=h.id;ssui.focus=id;\n if(!ssui.modal && setupNav::click(h))return;')
    text = replace(text,'ssui.tab=id-2000;ssui.manager=0;ssui.scroll=0;ssui.search[0]=0;ssui.status[0]=0;',
                   'setupNav::select(setupNav::selected[id-2000]);ssui.manager=0;')
    text = replace(text,'ssui.tab=ssSettings[h.a].tab;ssui.advanced=1;ssui.search[0]=0;ssui.field=0;ssui.scroll=-1;ssui.setting=h.a;ssui.focus=2200+h.a;',
                         'setupNav::result(h.a);')
    text = replace(text,"SSUI_Call(105,ssui.tab);","SSUI_Call(105,ssui.tab,1+setupNav::current());")
    text = replace(text,'SSUI_Status(SSUI_Call(114,h.a));\n}', 'SSUI_Status(SSUI_Call(114,h.a));\n setupNav::openKeyboard();\n}')
    if 'setupDraw::moveResult(key)' not in text:
        text = text.replace('if(setupNav::move(key))return qtrue;\n ','',1)
        text = replace(text,'if(key==A_TAB||key==A_CURSOR_DOWN', 'if(setupDraw::moveResult(key) || setupNav::move(key))return qtrue;\n if(key==A_TAB||key==A_CURSOR_DOWN')
    text = replace(text,'else if(!strcmp(op,"scroll"))ssui.scroll=atoi(SCUI_Argv(2));',
        '''else if(!strcmp(op,"asserthit")){
  const int id=atoi(SCUI_Argv(2));bool shown=false;
  for(int i=0;i<scui.hitsCount;++i) if(scui.hits[i].id==id)shown=true;
  if(shown!=(atoi(SCUI_Argv(3))!=0))Com_Printf("ST_SETUP_FAIL hit %d present=%d\\n",id,shown);
 }
 else if(!strcmp(op,"scroll"))ssui.scroll=atoi(SCUI_Argv(2));''')
    text = replace(text,'else if(!strcmp(op,"assertvar")){', '''else if(!strcmp(op,"draft")){
  const int i=setupNav::index(SCUI_Argv(2));
  if(i<0)Com_Printf("ST_SETUP_FAIL unknown draft setting %s\\n",SCUI_Argv(2));
  else {const auto r=SSUI_Call(101,i);Com_Printf("ST_SETUP_DRAFT %s value=%s disabled=%d\\n",r.name,r.text,r.c);}
 }
 else if(!strcmp(op,"assertvar")){''')
    text = replace(text,'else if(!strcmp(op,"asserttab")){', '''else if(!strcmp(op,"assertfocus")){
  if(ssui.focus!=atoi(SCUI_Argv(2)))Com_Printf("ST_SETUP_FAIL focus %d expected %s\\n",ssui.focus,SCUI_Argv(2));
 }
 else if(!strcmp(op,"asserttab")){''')
    text = text.replace('else if(ssui.field)ssui.field=0;else SSUI_Navigate','else if(ssui.field||ssui.search[0]){ssui.field=0;ssui.search[0]=0;ssui.scroll=0;}else SSUI_Navigate')
    if 'roundf(value*60)/60' not in text:
        text = replace(text,'char text[64];\n Com_sprintf(text,sizeof(text),!strcmp(setting.name',
        '''char text[64];
 if(!strcmp(setting.name,"r_stSunHour")){Com_sprintf(text,sizeof(text),"%.5f",roundf(value*60)/60);}
 else if(setupSections::among(setting.name,{"r_stShadowStrength","r_stDust"}))Com_sprintf(text,sizeof(text),"%.0f",value);
 else Com_sprintf(text,sizeof(text),!strcmp(setting.name''')
    text = replace(text,'else if(setupSections::among(setting.name,{"r_stShadowStrength","r_stDust"}))',
                   'else if(setupSections::among(setting.name,{"r_stShadowStrength","r_stShadowSoftness","r_stShadowDistance","r_stDust"}))')
    write(path, text)

    path = folder/"ui_st_setup_draw.inc"
    text = path.read_text()
    if '#include "ui_st_section_draw.inc"' not in text:
        start = text.index('static void SSUI_Setting(')
        end = text.index('static void SSUI_Scrollbar(',start)
        text = text[:start]+text[end:]
        start = text.index('static bool SSUI_VisibleSetting(')
        end = text.index('static void SSUI_DrawConfigs()',start)
        text = text[:start]+'#include "ui_st_section_draw.inc"\n'+text[end:]
    text = replace(text,'ssui.modal==2?"Reset this tab?"','ssui.modal==2?"Reset this section?"')
    text = replace(text,'ssui.modal==2?ssTabs[ssui.tab]','ssui.modal==2?setupSections::pages[setupNav::current()].label')
    if 'setupDraw::tabs();' not in text:
        start=text.index(' SCUI_Text(35,72,1.18f,ssui.manager?')
        end=text.index(' SSUI_DrawModal();',start)
        text=text[:start]+''' SCUI_Text(25,71,1.12f,ssui.manager?"Saved Configs":"Setup",scuText);
 setupNav::hint[0]=0;
 if(!ssui.manager){
  setupNav::refreshRenderer();
  SSUI_Field(348,70,267,ssui.search[0]?ssui.search:"Search settings",2100,2);
  setupDraw::tabs();
  if(ssui.search[0])setupDraw::search();else setupDraw::settings();
 }else SSUI_DrawConfigs();
 RUI_Divider(22,433,596);
 SCUI_Label(25,415,585,.51f,ssui.status[0]?ssui.status:setupNav::hint[0]?setupNav::hint:SSUI_Dirty()?"Unsaved changes":"",ssui.status[0]||SSUI_Dirty()?scuGold:scuMuted);
 SCUI_Button(22,443,56,22,"Back",2900,0,0,qfalse);
 if(!ssui.manager){
  SCUI_Button(85,443,96,22,"Reset section",2903,0,0,qfalse);
  SCUI_Button(188,443,96,22,"Saved Configs",2904,0,0,qfalse);
 }
 SCUI_Button(409,443,99,22,"Cancel changes",2901,0,0,qfalse);
 SCUI_Button(514,443,103,22,"Apply changes",2902,0,0,qtrue);
'''+text[end:]
    write(path, weather_control_ids(text))
