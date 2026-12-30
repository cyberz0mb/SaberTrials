"""Pause-menu assets and native RCON hooks for the Windows client."""
from pathlib import Path
import re
import shutil

ROOT = Path(__file__).resolve().parents[1]


def item(name, rect, attrs):
    return f'itemDef {{ name {name} rect {rect} font 2 forecolor .81 .92 .98 1 visible 1 {attrs} }}\n'


def button(name, rect, label, action, text_y=2):
    return item(name, rect, f'type 1 style 1 backcolor .03 .13 .19 .98 textscale .67 textalignx 5 textaligny {text_y} {label} action {{ {action} ; }}')


def action_button(name, x, y, width, caption, action, condition=''):
    # The theme uses the toprow group to paint the full clickable rectangle.
    return item(name, f'{x} {y} {width} 22',
                f'type 1 style 1 group toprow backcolor .03 .13 .19 .98 textscale .67 '
                f'textalign 1 textalignx {width / 2:g} textaligny 2 text "{caption}" '
                f'{condition} action {{ {action} ; }}')


def label(name, rect, value):
    return item(name, rect, f'type 0 textscale .61 decoration {value}')


def hint(name, x, y, width, syntax):
    return (f'itemDef {{ name {name} rect {x} {y} {width} 14 type 0 font 2 textscale .45 '
            f'forecolor .56 .72 .80 1 decoration visible 1 text "{syntax}" }}\n')


def add_menu(source):
    anchor = 'itemDef { name "resume"'
    if source.count(anchor) != 1:
        raise ValueError("Missing pause menu resume button")
    entry = button('rcon_admin', '254 397 155 26', 'text "Server Admin"', 'open st_rcon_admin')
    if entry not in source:
        source = source.replace(anchor, entry + anchor)
    menu = ('menuDef { name st_rcon_admin rect 0 0 640 480 fullscreen 1 visible 0 '
            'focusColor .3 .84 1 1 onESC { close st_rcon_admin ; } onOpen { setfocus password ; }\n'
            'itemDef { name background rect 56 12 528 456 style 1 backcolor .01 .035 .055 .99 visible 1 decoration }\n')
    left, field_x, gap = 74, 224, 6
    menu += label('title', f'{left} 24 144 22', 'text "SERVER ADMIN / RCON"')
    menu += button('password', f'{field_x} 23 132 22', 'cvar ui_stRconMask', 'exec "st_admin password"', text_y=5)
    menu += action_button('logout', field_x+132+gap, 23, 64, 'Sign out', 'exec "st_admin logout"',
                          'cvarTest ui_stRconReady showCvar { "1" }')
    menu += label('state', f'{left} 49 492 20', 'cvar ui_stRconStatus')
    menu += action_button('run_status', left, 75, 80, 'Player list', 'exec "st_admin status"')
    menu += hint('syntax_status', left, 95, 160, '/rcon status st_actions')
    # Input width and scrolling window follow the data. The command still accepts 120 characters.
    rows = [('sv_announce', 'Announcement', '<message>', 'Send', 242, 29),
            ('map', 'Change map', '<map name>', 'Load map', 148, 18),
            ('fraglimit', 'Frag limit', '<count>', 'Apply', 58, 7),
            ('timelimit', 'Time limit', '<minutes>', 'Apply', 58, 7),
            ('custom', 'Custom command', '<command and arguments>', 'Run', 242, 29)]
    for index, (command, title, argument, verb, width, paint_chars) in enumerate(rows):
        y = 118 + index * 39
        menu += label(command, f'{left} {y} 144 21', f'text "{title}"')
        # The edit-field painter insets its plate by three units on the left and two on the right.
        menu += item('arg_'+command, f'{field_x-3} {y} {width+5} 22',
                     f'type 4 text "" textscale .65 textalignx 5 textaligny 2 style 1 backcolor .06 .13 .17 1 '
                     f'cvar ui_stRcon_{command} maxChars 120 maxPaintChars {paint_chars}')
        menu += action_button('run_'+command, field_x+width+gap, y, 68, verb, f'exec "st_admin {command}"')
        syntax = ' '.join(part for part in ('/rcon', command if command != 'custom' else '', argument) if part)
        menu += hint('syntax_'+command, left, y+17, 148, syntax)
    menu += 'itemDef { name divider rect 74 315 492 1 style 1 backcolor .16 .35 .42 1 visible 1 decoration }\n'
    for i in range(4):
        y = 324 + 24*i
        row_test = f'cvarTest ui_stRconRow{i}'
        menu += label(f'response{i}', f'{left} {y} 492 22', f'cvar ui_stRconLine{i} {row_test} hideCvar {{ "1" }}')
        menu += label(f'player{i}', f'{left} {y} {field_x-left-gap} 22', f'cvar ui_stRconLine{i} {row_test} showCvar {{ "1" }}')
        menu += action_button(f'action{i}', field_x, y, 62, 'Action',
                              f'exec "st_admin select {i}" ; open st_rcon_actions', f'{row_test} showCvar {{ "1" }}')
    menu += action_button('prev', left, 432, 66, 'Previous', 'exec "st_admin prev"')
    menu += action_button('next', left+66+gap, 432, 66, 'Next', 'exec "st_admin next"')
    menu += action_button('back', 504, 432, 62, 'Back', 'close st_rcon_admin')
    # Installed and embedded pause assets can already contain an older generated page.
    menu += ('}\nmenuDef { name st_rcon_actions rect 200 177 240 126 popup visible 0 fullscreen 0 '
             'focusColor .3 .84 1 1 onOpen { setfocus cancel ; } onESC { close st_rcon_actions ; }\n'
             'itemDef { name panel rect 0 0 240 126 style 1 backcolor .01 .035 .055 1 border 1 bordercolor .2 .65 .84 1 visible 1 decoration }\n')
    menu += label('player', '14 12 212 21', 'cvar ui_stRconTarget')
    for caption in ('Silence', 'Unsilence'):
        menu += action_button(caption.lower(), 14, 39, 66, caption, 'exec "st_admin silence" ; close st_rcon_actions',
                              f'cvarTest ui_stRconSilence showCvar {{ "{caption}" }}')
    menu += action_button('kick', 87, 39, 66, 'Kick', 'exec "st_admin kick" ; close st_rcon_actions')
    menu += action_button('ban', 160, 39, 66, 'Ban', 'exec "st_admin ban" ; close st_rcon_actions')
    menu += hint('duration', 14, 68, 212, 'Silence ends on reconnect. Bans are permanent.')
    menu += action_button('cancel', 160, 91, 66, 'Cancel', 'close st_rcon_actions')
    start = source.find('menuDef { name st_rcon_admin ')
    if start >= 0:
        end = source.index('\n}', start) + 2
        if source.startswith('\nmenuDef { name st_rcon_actions ', end):
            end = source.index('\n}', end + 2) + 2
        return source[:start] + menu + '}' + source[end:]
    head, brace, tail = source.rpartition('}')
    if not brace or tail.strip():
        raise ValueError("Unexpected pause menu ending")
    return head + menu + '}\n}' + tail


def inject(path, anchor, replacement):
    text = path.read_text()
    if replacement in text:
        return
    if text.count(anchor) != 1:
        raise ValueError(f'Missing anchor in {path.name}: {anchor}')
    path.write_text(text.replace(anchor, replacement))


def stage_server(engine):
    server = engine / 'codemp/server'
    shutil.copyfile(ROOT/'development-source/client-runtime/sv_rcon_menu.inc', server/'sv_rcon_menu.inc')
    console = server/'sv_ccmds.cpp'
    anchor = 'static void SV_Status_f( void )'
    inject(console, anchor, '#include <initializer_list>\n#include "sv_rcon_menu.inc"\n\n' + anchor)
    anchor += '\n{'
    inject(console, anchor, anchor + '\n\tif (com_sv_running->integer && !Q_stricmp(Cmd_Argv(1), "st_actions")) { SV_AdminRoster(); return; }')
    anchor = 'Cmd_AddCommand ("status",'
    inject(console, anchor, 'Cmd_AddCommand("sv_announce", SV_AdminAnnounce, "Display a server announcement");\n\tCmd_AddCommand("sv_playeraction", SV_AdminPlayerAction, "Moderate a connected player");\n\t' + anchor)
    conn = server/'sv_client.cpp'
    inject(conn, '*newcl = temp;', '*newcl = temp;\n\textern void SV_AdminNewConnection(int);\n\tSV_AdminNewConnection(newcl - svs.clients);')
    anchor = 'Cmd_TokenizeString( s );'
    inject(conn, anchor, anchor + '\n\textern bool SV_AdminChatBlocked(int, const char *);\n\tif (SV_AdminChatBlocked(cl - svs.clients, Cmd_Argv(0))) return;')
    stage_chat_burst(conn)
    anchor = 'cl->state = CS_ACTIVE;'
    inject(server/'sv_bot.cpp', anchor, anchor + '\n\textern void SV_AdminNewConnection(int);\n\tSV_AdminNewConnection(cl - svs.clients);')


def stage_chat_burst(conn):
    # client_t is cleared on every new connection, including slot reuse.
    anchor = '\tint\t\t\t\tlastReliableTime;'
    inject(conn.parent/'server.h', anchor, '\tlong long       nextChatCredit; // Per-connection chat burst budget, in server milliseconds.\n' + anchor)
    anchor = '\t\tif ( svs.time < (cl->lastReliableTime + floodTime) ) {'
    block = '''\t\tCmd_TokenizeString(s);
\t\tconst char *verb = Cmd_Argv(0);
\t\tconst bool textChat = !Q_stricmp(verb, "say") || !Q_stricmp(verb, "say_team") || !Q_stricmp(verb, "tell");
\t\tif (textChat) {
\t\t\t// Four messages may arrive together. Retrying never postpones the next credit.
\t\t\tconst long long now = svs.time;
\t\t\tconst long long interval = floodTime > 0 ? floodTime : 1;
\t\t\tif (cl->nextChatCredit > now + 3 * interval) {
\t\t\t\tclientOk = qfalse;
\t\t\t} else {
\t\t\t\tcl->nextChatCredit = (cl->nextChatCredit > now ? cl->nextChatCredit : now) + interval;
\t\t\t}
\t\t}
\t\telse if ( svs.time < (cl->lastReliableTime + floodTime) ) {'''
    # A later client compatibility layer also treats clan messages as text chat.
    if block.replace('!Q_stricmp(verb, "tell");','!Q_stricmp(verb, "tell") || !Q_stricmp(verb, "say_clan");') not in conn.read_text():
        inject(conn, anchor, block)
    inject(conn, 'if ( sv_floodProtectSlow->integer ) {', 'if ( !textChat && sv_floodProtectSlow->integer ) {')


def stage_frontend(tree):
    ui = tree / "codemp/ui"
    stage_pause_panels(ui)
    shutil.copyfile(ROOT / "development-source/client-runtime/ui_pause_layout.inc", ui / "ui_pause_layout.inc")
    main = ui / "ui_main.c"
    inject(main, "static void ST_MusicLoad();", "static void ST_MusicLoad();\nstatic void ST_LayoutPauseActions();")
    inject(main, "    ST_MusicLoad();\n}", "    ST_MusicLoad();\n    ST_LayoutPauseActions();\n}")
    inject(main, '#include "ui_st_music.inc"', '#include "ui_st_music.inc"\n#include "ui_pause_layout.inc"')
    rail = ui / "ui_st_legacy.inc"
    anchor = '{"st_music","play"}'
    inject(rail, anchor, anchor + ',{"rcon_admin","rank"},{"resume","play"},{"pugqueue","join"}')
    anchor = 'return LUI_Name(((const menuDef_t*)i->parent)->window.name,"ingame") && LUI_Name(i->window.name,"st_music");'
    inject(rail, anchor, 'const auto *menu = static_cast<const menuDef_t *>(i->parent);\n'
           ' return LUI_Name(menu->window.name,"ingame") && i->window.rectClient.x >= menu->window.rect.w * .5f;')
    # The pause menu's onOpen script highlights Resume. Keyboard traversal needs its index too.
    anchor = '} else if ( !Q_stricmp( name, "stPauseInit" ) ) {'
    inject(ui / "ui_sabertrials_menu.inc", anchor, anchor + '''
        if (menuDef_t *pause = Menus_FindByName("ingame")) {
            for (int i = 0; i < pause->itemCount; ++i) {
                if (Q_stricmp(pause->items[i]->window.name, "resume")) continue;
                pause->cursorItem = i;
                break;
            }
        }''')


def stage_pause_panels(ui):
    shutil.copyfile(ROOT / "development-source/client-runtime/ui_pause_panels.inc", ui / "ui_pause_panels.inc")
    path = ui / "ui_shared.c"
    anchor = 'void Menus_HandleOOBClick(menuDef_t *menu, int key, qboolean down) {'
    inject(path, anchor, '#ifdef UI_BUILD\n#include "ui_pause_panels.inc"\n#endif\n' + anchor + '''
#ifdef UI_BUILD
    if (ST_PausePanel(menu)) {
        if (down && (menu->window.flags & WINDOW_OOB_CLICK)) Menus_CloseByName(menu->window.name);
        return;
    }
#endif''')
    anchor = 'if (menu->window.flags & WINDOW_POPUP) {\n\t\t\t\tMenu_HandleMouseMove(menu, x, y);'
    inject(path, anchor, '''#ifdef UI_BUILD
            if (ST_PausePanel(menu)) {
                Menu_HandleMouseMove(menu, x, y);
                return qtrue;
            }
#endif
            ''' + anchor)
    anchor = 'if(!ST_LegacyShouldPaint(menu))return;'
    inject(path, anchor, '''const menuDef_t *focusedPanel = Menu_GetFocused();
 if (menu != focusedPanel && ST_PausePanel(focusedPanel)) return;
 ''' + anchor)
    path = ui / "ui_st_legacy.inc"
    anchor = 'static bool LUI_Name('
    inject(path, anchor, '#include "ui_pause_panels.inc"\n' + anchor)
    anchor = 'if((m==lui.top||LUI_Rail(m))&&(LUI_Full(m)||LUI_Rail(m))&&!LUI_MainModal(m))LUI_Frame();'
    inject(path, anchor, '''if (m == lui.top && ST_PausePanel(m)) {
  const menuDef_t *pause = Menus_FindByName("ingame");
  if (pause && (pause->window.flags & WINDOW_VISIBLE)) LUI_Frame();
 } else ''' + anchor)


def stage(engine):
    stage_server(engine)
    client = engine / 'codemp/client'
    shutil.copyfile(ROOT/'development-source/client-runtime/st_rcon_menu.inc', client/'st_rcon_menu.inc')
    main = client/'cl_main.cpp'
    keys = client/'cl_keys.cpp'
    inject(main, '#define MAX_RCON_MESSAGE 1024', '#define MAX_RCON_MESSAGE 1024\n#include <vector>\n#include "st_rcon_menu.inc"')
    anchor = 'void CL_Disconnect( qboolean showMainMenu ) {'
    inject(main, anchor, 'static void AdminReset();\n' + anchor + '\n\tAdminReset();')
    anchor = 'void CL_Frame ( int msec ) {'
    inject(main, anchor, anchor + '\n\tAdminFrame();')
    anchor = 'CL_CheckSVStringEdRef(sTemp, s);'
    inject(main, anchor, 'if (AdminReply(from, s)) return;\n\t\t\t' + anchor)
    anchor = 'Cmd_SetCommandCompletionFunc( "rcon", CL_CompleteRcon );'
    inject(main, anchor, anchor + '\n\tCmd_AddCommand("st_admin", AdminMenuCommand, "Pause menu server administration");\n\tAdminReset();')
    anchor = 'Cmd_RemoveCommand ("rcon");'
    inject(main, anchor, anchor + '\n\tCmd_RemoveCommand("st_admin");')
    anchor = 'if ( !rcon_client_password->string[0] )'
    inject(main, anchor, 'const char *password = verified && AdminConnected() && NET_CompareAdr(&adminServer, &clc.netchan.remoteAddress) ? adminPassword : rcon_client_password->string;\n\tif (!password[0])')
    if 'const std::string wirePassword = AdminWirePassword' not in main.read_text():
        inject(main, 'MAX_RCON_MESSAGE, rcon_client_password->string);', 'MAX_RCON_MESSAGE, password);')
    anchor = 'void CL_KeyEvent (int key, qboolean down, unsigned time) {'
    inject(keys, anchor, 'extern bool CL_AdminTyping();\nextern void CL_AdminKey(int);\n' + anchor + '\n\tstatic bool captured[MAX_KEYS];\n\tif (key >= 0 && key < MAX_KEYS) {\n\t\tif (down && CL_AdminTyping()) { captured[key] = true; CL_AdminKey(key); return; }\n\t\tif (!down && captured[key]) { captured[key] = false; return; }\n\t}')
    anchor = 'void CL_CharEvent( int key ) {'
    inject(keys, anchor, 'extern void CL_AdminChar(int);\n' + anchor + '\n\tif (CL_AdminTyping()) { CL_AdminChar(key); return; }')
    # Apply after other overlays so their pause entries and resource IDs survive.
    resources = (client/'full_ui_resources.inc').read_text()
    rid = re.search(r'\{"ui/jamp/ingame.menu",(\d+)\}', resources)[1]
    path = engine/'codemp/win32/frontend-resources'/rid
    old = path.read_text()
    new = add_menu(old)
    if new != old:
        path.write_text(new)
        rc = engine/'codemp/win32/openjk.rc'
        rc.touch()
    stage_console_password(client)


def stage_console_password(client):
    keys = client / 'cl_keys.cpp'
    inject(keys, '// print executed command', '''// Handle credentials before echo, mod dispatch, and persistent command history.
        extern bool CL_AdminConsolePassword(const char *);
        if (CL_AdminConsolePassword(g_consoleField.buffer)) {
            Field_Clear(&g_consoleField);
            g_consoleField.widthInChars = g_console_field_width;
            return;
        }
        // print executed command''')
    # The SDL text path normally synthesizes Ctrl+V from global key state. The
    # masked field consumes these keystrokes before that state is updated.
    anchor = 'captured[key] = true; CL_AdminKey(key); return;'
    inject(keys, anchor, '''if (key == A_CAP_V && captured[A_CTRL]) {
                extern void CL_AdminChar(int);
                if (!captured[key]) CL_AdminChar(22);
            }
            ''' + anchor)
    console = client / 'cl_console.cpp'
    anchor = 'Field_Draw( &g_consoleField, 2 * con.charWidth, y, qtrue, qtrue );'
    inject(console, anchor, '''extern const char *CL_AdminPasswordArgument(const char *);
    const char *secret = CL_AdminPasswordArgument(g_consoleField.buffer);
    if (secret && *secret) {
        field_t masked = g_consoleField;
        memset(masked.buffer + (secret - g_consoleField.buffer), '*', strlen(secret));
        Field_Draw(&masked, 2 * con.charWidth, y, qtrue, qtrue);
    } else ''' + anchor)
    main = client / 'cl_main.cpp'
    anchor = 'Q_strcat (message, MAX_RCON_MESSAGE, password);'
    inject(main, anchor, '''const std::string wirePassword = AdminWirePassword(password);
    if (wirePassword.size() + strlen(Cmd_Cmd()) + 8 >= MAX_RCON_MESSAGE) {
        Com_Printf("RCON command is too long.\\n");
        return;
    }
    Q_strcat(message, MAX_RCON_MESSAGE, wirePassword.c_str());''')
