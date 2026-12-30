from pathlib import Path
from stage_server import SOURCE, replace
import shutil
root=Path.cwd()
engine=root/'dist/compat/engine/codemp'
client=engine/'client'
for name in ('cl_focus_chat.inc','cl_focus_chat.h','st_chat_appearance.h','cl_social_dm.inc','social_api.h','weather_social_api.h','discord_session_cache.h'):
    shutil.copyfile(SOURCE/name,client/name)
def edit(name,old,new):
    replace(client/name,old,new)
for name in ('cl_console.cpp','cl_keys.cpp','cl_cgame.cpp','cl_input.cpp'):
    edit(name,'#include "client.h"','#include "client.h"\n#include "cl_focus_chat.h"')
edit('cl_cgameapi.cpp','#include "foreign_chat.inc"','#include "foreign_chat.inc"\n#include "cl_focus_chat.inc"')
edit('cl_cgameapi.cpp','if (!CL_TrialsGame() && !Q_stricmp(Cmd_Argv(0),"st_togglechat") && foreignChat::enabled())',
     'if (!Q_stricmp(Cmd_Argv(0),"st_togglechat") && (CL_TrialsGame() || foreignChat::enabled()))')
edit('cl_cgameapi.cpp','cgi.Print = CL_TrialsGame() ? Com_Printf : foreignChat::print;', 'cgi.Print = foreignChat::print;')
edit('cl_cgameapi.cpp','STTR_Reset();STCT_Reset();foreignChat::reset();','STChat_Reset();STTR_Reset();STCT_Reset();foreignChat::reset();')
for path in (client/'foreign_chat.inc',root/'development-source/compatibility/foreign_chat.inc'):
    replace(path,'namespace foreignChat {','namespace focusChat { static void printed(const char *); }\nnamespace foreignChat {')
    if 'focusChat::printed(text);' not in path.read_text():
        replace(path,'    accept(text);','    focusChat::printed(text);\n    if (!CL_TrialsGame()) accept(text);')
    replace(path,'    if (hidden) return;','    if (hidden || (Key_GetCatcher() & KEYCATCH_MESSAGE)) return;')
def section(file,start,end,new):
    path=client/file
    text=path.read_text()
    if start not in text and ((new and new in text) or not new):return
    i=text.index(start);j=text.index(end,i)
    replace(path,text[i:j],new)
section('cl_console.cpp','void Con_MessageMode_f (void)', '/*\n================\nCon_Clear_f', '''void Con_MessageMode_f(void) { STChat_Open(-1,-1); }
void Con_MessageMode2_f(void) { STChat_Open(1,-1); }
void Con_MessageMode3_f(void) { STChat_Open(2,cls.cgameStarted ? CGVM_CrosshairPlayer() : -1); }
void Con_MessageMode4_f(void) { STChat_Open(2,cls.cgameStarted ? CGVM_LastAttacker() : -1); }

''')
section('cl_console.cpp','\t// draw the chat line','\n}\n\n/*\n================\nCon_DrawSolidConsole','')
edit('cl_console.cpp','\tCon_DrawPadKeyboard();','\tif (!con.displayFrac) STChat_Draw();\n\tCon_DrawPadKeyboard();')
edit('cl_st_console_pad.inc','if(chat || g_consoleField.buffer[0])','if(!chat && g_consoleField.buffer[0])')
edit('cl_keys.cpp','void Message_Key( int key ) {','static int stChatConsumed = -1;\nstatic int stChatHeld = -1;\nvoid Message_Key( int key ) {\n    if (STChat_Key(key)) { stChatConsumed=(key>=32 && key<127)?key:-1; return; }')
section('cl_keys.cpp','\t\tif ( chatField.buffer[0] && cls.state == CA_ACTIVE )', '\t\tKey_SetCatcher( Key_GetCatcher() & ~KEYCATCH_MESSAGE );','\t\tSTChat_FinishInput();\n')
edit('cl_keys.cpp','\t\tSTChat_FinishInput();\n\t\tKey_SetCatcher( Key_GetCatcher() & ~KEYCATCH_MESSAGE );\n\t\tField_Clear( &chatField );\n\t\treturn;', '\t\tSTChat_FinishInput();\n\t\treturn;')
edit('cl_keys.cpp','\tchar buffer[MAX_STRING_CHARS] = {0};\n\n\tif ( key == A_ESCAPE )','\tif ( key == A_ESCAPE )')
edit('cl_keys.cpp','\tif(CL_ForeignPhotoKey(key))return;', '''    if (Key_GetCatcher()==KEYCATCH_MESSAGE && key!=A_ESCAPE) {
        if ((key==A_ENTER || key==A_KP_ENTER || STChat_IsCycleKey(key)) && kg.keys[keynames[key].upper].repeats>1) return;
        Message_Key(key); return;
    }
    if(CL_ForeignPhotoKey(key))return;''')
edit('cl_keys.cpp','void CL_KeyUpEvent( int key, unsigned time )\n{','void CL_KeyUpEvent( int key, unsigned time )\n{\n    if(time && key==stChatHeld)stChatHeld=-1;\n    if(key==stChatConsumed)stChatConsumed=-1;')
edit('cl_keys.cpp','void CL_CharEvent( int key ) {','void CL_CharEvent( int key ) {\n    if(stChatConsumed>=0 && Key_GetCatcher()==KEYCATCH_MESSAGE){stChatConsumed=-1;return;}')
edit('cl_st_pad_menu.inc',' if(Con_PadKeyboardActive()){Con_PadKeyboardButton(button,accept);return;}',' if(Key_GetCatcher()==KEYCATCH_MESSAGE && STChat_IsCycleKey(raw)){Message_Key(raw);return;}\n if(Con_PadKeyboardActive()){Con_PadKeyboardButton(button,accept);return;}')
edit('cl_input.cpp','if (cls.cursorActive) {\n\t\tCL_UpdateCursorPosition','if (Key_GetCatcher()==KEYCATCH_MESSAGE) {STChat_Mouse(dx,dy);return;}\n\tif (cls.cursorActive) {\n\t\tCL_UpdateCursorPosition')
edit('cl_input.cpp','\tVectorCopy( cl.viewangles, oldAngles );','''    if(Key_GetCatcher() & KEYCATCH_MESSAGE) {
        Com_Memset(&cmd,0,sizeof(cmd));
        Com_Memset(cl.mouseDx,0,sizeof(cl.mouseDx));Com_Memset(cl.mouseDy,0,sizeof(cl.mouseDy));
        CL_FinishMove(&cmd);cmd.generic_cmd=0;cmd.buttons=BUTTON_TALK;return cmd;
    }
\tVectorCopy( cl.viewangles, oldAngles );''')
edit('cl_cgame.cpp','\tif (playerIgnore::filtersCommand()) return qfalse;', '''    if (!strcmp(Cmd_Argv(0),"stclanmsg")) {
        int sender=-1;
        if (Cmd_Argc()==3 && playerIgnore::readSlot(Cmd_Argv(1),sender) && sender>=0 && !playerIgnore::ignored(sender))
            STChat_ClanMessage(sender,Cmd_Argv(2));
        return qfalse;
    }
    if (!strcmp(Cmd_Argv(0),"stclaninfo")) {STChat_Notice(Cmd_Argv(1));return qfalse;}
\tif (playerIgnore::filtersCommand()) return qfalse;''')
edit('cl_cgame.cpp','\tif ( !strcmp( old, s ) ) {','\tif (index>=CS_PLAYERS && index<CS_PLAYERS+MAX_CLIENTS && !*s) STChat_PlayerLeft(index-CS_PLAYERS);\n\tif ( !strcmp( old, s ) ) {')
replace(engine/'qcommon/common.cpp','\t\tCbuf_ExecuteText(EXEC_NOW, "exec autoexec.cfg\\n");\n\t\tCbuf_Execute();\n\t}', '''\t\tCbuf_ExecuteText(EXEC_NOW, "exec autoexec.cfg\\n");
\t\tCbuf_Execute();
\t}
#ifndef DEDICATED
    extern void STChat_DefaultKeys();
    STChat_DefaultKeys();
#endif''')
for path in (client/'cl_st_controls.inc',root/'development-source/controls/cl_st_controls.inc'):
    replace(path,'static void STC_Preferences(){','''static const char *const chatCycleSlots[]={"st_chatcyclekey","st_chatcyclealt"};
static bool STC_CycleAction(int action) {
 return action>=0 && action<STC_ACTION_COUNT && !strcmp(stcActions[action].command,"st_chatcycle");
}
static void STC_Preferences(){''')
    replace(path,'auto command=stc::lower(stcActions[i].command);','''if(STC_CycleAction(i)) {
    for(int slot=0;slot<2;++slot) stcPreferred[i][slot]=atoi(stc::get(stcDraft.value.vars,std::string(chatCycleSlots[slot])).c_str());
    continue;
 } auto command=stc::lower(stcActions[i].command);''')
    replace(path,' case STC_BIND:{',''' case STC_BIND:{
 if(STC_CycleAction(q->a) && (q->b==0 || q->b==1)) {
   if(q->c < -1 || q->c>=MAX_KEYS || q->c==A_ESCAPE || q->c==A_ENTER || q->c==A_KP_ENTER){say("Choose a key other than Enter or Escape.",-1);break;}
   stcDraft.value.vars[chatCycleSlots[q->b]]=std::to_string(q->c);
   if(q->c>=0 && stcPreferred[q->a][1-q->b]==q->c) stcDraft.value.vars[chatCycleSlots[1-q->b]]="-1";
   STC_Preferences();say("Chat-only assignment staged");break;
 }''')
    replace(path,' case STC_RESETACTION:{',''' case STC_RESETACTION:{
 if(STC_CycleAction(q->a)){stcDraft.value.vars[chatCycleSlots[0]]=std::to_string(A_TAB);stcDraft.value.vars[chatCycleSlots[1]]="-1";STC_Preferences();say("Tab staged for chat");break;}
''')
    replace(path,'std::string command=stcActions[q->a].command;for','std::string command=stcActions[q->a].command;if(command=="messagemode")defaults.binds[A_ENTER]=command;for')
for folder in (root/'development-source/controls',engine/'ui',root/'dist/compat/frontend/codemp/ui'):
    replace(folder/'st_controls_catalog.h',' {"Open / collapse chat"', ' {"Cycle chat channel","st_chatcycle","Communication","Switch channels while typing",0},\n {"Open / collapse chat"')
    p=folder/'ui_st_controls.inc'
    if p.exists():
        replace(p,'if(key>=0)SCUI_Status(SCUI_Call(STC_RAW,key,0,0,NULL,""));scui.capture=0;', '''if(key>=0){
 if(scui.capture==1 && !strcmp(stcActions[scui.action].command,"st_chatcycle"))SCUI_Status(SCUI_Call(STC_BIND,scui.action,scui.slot,-1,NULL,""));
 else SCUI_Status(SCUI_Call(STC_RAW,key,0,0,NULL,""));
 }scui.capture=0;''')
for p in (root/'development-source/translator/cg_st_chat_draw.inc',root/'dist/menu-audit-20261123/cgame/codemp/cgame/cg_st_chat_draw.inc'):
    if 'if(trap->Key_GetCatcher() & KEYCATCH_MESSAGE)return;' not in p.read_text():
        replace(p,'static void CG_ChatBox_DrawStrings(void) {','static void CG_ChatBox_DrawStrings(void) {\n    if(trap->Key_GetCatcher() & KEYCATCH_MESSAGE)return;')

for tree in (root/'development-source/translator',client):
    p=tree/'cl_st_translation.inc'
    replace(p,'static unsigned STTR_Submit(', 'static void STChat_TranslationRequested(unsigned,const stTranslationRequest_t *);\nstatic void STChat_TranslationReady(const stTranslationResult_t *);\nstatic unsigned STTR_Submit(')
    replace(p,'return stTranslator.submit(*request,STTR_Directory());','unsigned ticket=stTranslator.submit(*request,STTR_Directory());\n    STChat_TranslationRequested(ticket,request); return ticket;')
    replace(p,'return result && stTranslate && stTranslate->integer && stTranslator.poll(*result)?qtrue:qfalse;', 'if (!result || !stTranslate || !stTranslate->integer || !stTranslator.poll(*result)) return qfalse;\n    STChat_TranslationReady(result);return qtrue;')
for tree in (root/'dist/compat/ja-source',next((root/'dist/compat/stock-src').glob('OpenJK*'))):
    replace(tree/'codemp/cgame/cg_draw.c','static QINLINE void CG_ChatBox_DrawStrings(void)\n{','static QINLINE void CG_ChatBox_DrawStrings(void)\n{\n    if(trap->Key_GetCatcher() & KEYCATCH_MESSAGE)return;')

for p in (root/'development-source/accounts/codemp/client/cl_account.cpp',client/'cl_account.cpp'):
    replace(p,'void CL_AccountFrame(){','extern void STChat_SocialFrame();\nvoid CL_AccountFrame(){\n STChat_SocialFrame();')
    replace(p,'void CL_AccountShutdown(){','extern void STChat_SocialShutdown();\nvoid CL_AccountShutdown(){\n STChat_SocialShutdown();')

edit('cl_keys.cpp','\tkg.keys[keynames[key].upper].down = qtrue;', '''    if (key==stChatHeld) return;
    const char *chatBind=Key_GetBinding(key);
    bool openChat=chatBind && (!Q_stricmp(chatBind,"messagemode") || !Q_stricmp(chatBind,"messagemode2") ||
        !Q_stricmp(chatBind,"messagemode3") || !Q_stricmp(chatBind,"messagemode4"));
    if(!Key_GetCatcher() && cls.state==CA_ACTIVE && openChat)stChatHeld=key;
    else if(Key_GetCatcher()==KEYCATCH_MESSAGE){
        if(key==A_ENTER || key==A_KP_ENTER)stChatHeld=key;
        else if(openChat && !STChat_IsCycleKey(key) && (key<32 || key>126)){
            stChatHeld=key; Message_Key(A_ESCAPE); return;
        }
    }
\tkg.keys[keynames[key].upper].down = qtrue;''')
edit('cl_st_pad_menu.inc','if(Con_PadKeyboardActive())Con_PadKeyboardMove(dx,dy);',
     'if(Con_PadKeyboardActive())Con_PadKeyboardMove(dx,dy);\n else if(Key_GetCatcher()==KEYCATCH_MESSAGE)STChat_Mouse(dx,dy);')
edit('cl_st_pad_menu.inc','if((Key_GetCatcher()&KEYCATCH_MESSAGE)&&button==1-accept)',
     'if(Key_GetCatcher()==KEYCATCH_MESSAGE && button==accept){STChat_Key(A_MOUSE1);return;}\n if((Key_GetCatcher()&KEYCATCH_MESSAGE)&&button==1-accept)')
