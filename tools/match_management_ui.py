"""Stage match management and team selection in an existing Saber Trials frontend."""
import shutil
from staff_match import ROOT, edit, insert

def actions(s):
    s=insert(s,'static bool SPUI_TeamGame()', '#include "st_join_ui.inc"\nstatic bool SPUI_TeamGame()')
    if 'ST_JoinExecute(slot)' in s:return s
    a=s.find(' if(destination>=600');b=s.index(' const char* action=destination')
    if a<0:a=b
    s=s[:a]+''' if((destination>=600 && destination<600+ST_TFFA_MAX_TEAMS)||destination==512||destination==513){
  int slot=destination==512?-1:destination==513?-2:destination-600;
  if(slot>=ST_JoinCount()){spui.active=true;spui.modal=2;spui.focus=1011;return;}
  if(itemDef_t* join=Menu_FindItemByName(menu,"sp_action_join")){
   Item_RunScript(join,"uiScript setForce none ;");
   if(ST_JoinExecute(slot))Item_RunScript(join,"play sound/interface/button1 ; uiScript closeingame ;");
  }
  return;
 }
'''+s[b:]
    a=s.index(' else if(id==512)');b=s.index(' else if(id==1000)',a)
    s=s[:a]+''' else if(id==512){spui.modal=2;spui.focus=ST_JoinCount()?1011:1013;spui.hits.clear();}
 else if(id==1011 && spui.modal==2 && ST_JoinCount()){
  spui.modal=3;spui.focus=1020;spui.hits.clear();
 }
 else if(id>=1020 && id<1020+ST_JoinCount() && spui.modal==3){
  spui.hits.clear();SPUI_RequestNavigation(600+id-1020);
 }
 else if((id==1010 || id==1013) && spui.modal==2){
  spui.hits.clear();SPUI_RequestNavigation(id==1010?512:513);
 }
'''+s[b:]
    return s
def draw(s):
    a=s.index('   SCUI_Fit(160,179,320,.70f,"Join"') if 'ST_JoinLabel(i)' in s else s.index('   SCUI_Fit(160,184,320,.70f,"Join"')
    b=s.index('\n  }\n }',a)
    return s[:a]+'''   SCUI_Fit(160,179,320,.70f,"Join",scuCyan);
   RUI_Divider(160,200,320);
   const int count=ST_JoinCount();
   SPUI_Button(260,207,120,25,"Join Team",1011,0,false,count>0);
   if(spui.modal!=3){
    SPUI_Button(260,240,120,25,"Spectate",1013);
    SPUI_Button(260,273,120,25,"Auto Join",1010);
   }
   if(spui.modal==3){
    spui.hits.clear();
    if(themeClassic) RUI_ClassicPanel(260,232,120,4+21*count);
    else {
     UI_FillRect(260,232,120,4+21*count,scuInk);
     SCUI_Border(260,232,120,4+21*count,scuCyan);
    }
    for(int i=0;i<count;++i)
     SPUI_Button(263,234+i*21,114,20,ST_JoinLabel(i),1020+i);
   }'''+s[b:]
def stage(frontend):
    ui=frontend/'codemp/ui'
    shutil.copyfile(ROOT/'development-source/profile/st_join_ui.inc',ui/'st_join_ui.inc')
    edit(ui/'ui_st_profile_actions.inc',actions)
    edit(ui/'ui_st_profile_draw.inc',draw)
    def escape(s):
        if 'if(spui.modal==3){spui.modal=2;' in s:return s
        return s.replace('if(spui.modal)SPUI_Click(1002,0);','if(spui.modal==3){spui.modal=2;spui.focus=1011;spui.hits.clear();}\n  else if(spui.modal)SPUI_Click(1002,0);')
    edit(ui/'ui_st_profile.inc',escape)
    def scripts(s):
        s=insert(s,'if (ThemeAction(name)) return;','if (ST_JoinScript(name)) return;\n\t\tif (ThemeAction(name)) return;')
        return s.replace('!Q_stricmp(menuFile,"st_music/ui/player.menu") ? menuFile : ThemeAsset(menuFile)','(!Q_stricmp(menuFile,"st_music/ui/player.menu") || !Q_stricmp(menuFile,"ui/jamp/st_staff_match.menu") || !Q_stricmp(menuFile,"ui/jamp/ingame_join.menu")) ? menuFile : ThemeAsset(menuFile)')
    edit(ui/'ui_main.c',scripts)
    edit(ui/'ui_atoms.c',lambda s:insert(s,'    if (!Q_stricmp(UI_Argv(1),"st_staff_picker")','    if (!Q_stricmp(UI_Argv(1),"st_staff_match") && !Menus_FindByName("st_staff_match")) {\n        extern void UI_ParseMenu(const char*);\n        UI_ParseMenu("ui/jamp/st_staff_match.menu");\n    }\n    if (!Q_stricmp(UI_Argv(1),"st_staff_picker")'))
    def controls(s):
        if '2810' in s:return s
        return s.replace('SCUI_Field(left,152,width,scui.search','SCUI_Field(left,152,scope==STC_SERVER?width-134:width,scui.search',1).replace(' if(scope==STC_SETTINGS){',' if(scope==STC_SERVER)SCUI_Button(left+width-128,152,128,21,"Open Management",2810,0,0,qfalse);\n if(scope==STC_SETTINGS){',1)
    edit(ui/'ui_st_controls_draw.inc',controls)
    handler=next(line for line in (ROOT/'development-source/controls/ui_st_controls.inc').read_text().splitlines() if 'if(id==2810)' in line)
    edit(ui/'ui_st_controls.inc',lambda s:insert(s,' if(id>=100&&id<107){scui.tab', handler+'\n if(id>=100&&id<107){scui.tab'))
