"""Stage shared weather control into the multiplayer engine and both enhanced renderers."""
from pathlib import Path
import shutil

SOURCE = Path(__file__).resolve().parents[1] / 'development-source' / 'weather'


def copy(folder, *names):
    for name in names:
        source = SOURCE / name
        dest = folder / name
        if not dest.exists() or source.read_bytes() != dest.read_bytes():
            shutil.copyfile(source, dest)


def insert(path, anchor, addition, before=False):
    text = path.read_text()
    if addition in text:
        return
    if text.count(anchor) != 1:
        raise ValueError(f'{path.name} expected one occurrence of {anchor!r}')
    replace = addition + '\n' + anchor if before else anchor + '\n' + addition
    path.write_text(text.replace(anchor, replace), newline='\n')


def renderers(tree):
    for name in ('rd-rend2','rd-vulkan'):
        folder = tree/'codemp'/name
        if folder.is_dir():
            copy(folder,'st_weather_state.h','st_weather_control.inc','st_weather_fields.inc','st_weather_lens.inc')


def setup(tree, ui=False):
    """Refresh the modernized Setup files in an existing, fully staged release tree."""
    import setup_navigation as nav
    nav.catalog(tree)
    if ui:
        folder=tree/'codemp/ui'
        nav.copy(folder,'ui_st_section_nav.inc','ui_st_section_draw.inc','ui_st_section_actions.inc',
                 'ui_st_live_preview.inc','ui_st_preview_room.inc')
        path=folder/'ui_st_setup.inc'
        nav.write(path,nav.weather_control_ids(path.read_text()))
        path=folder/'ui_main.c'
        old='menuOpacity<1.f && !RUI_Connected()'
        new='menuOpacity<1.f && (!RUI_Connected() || setupPreview::privateWeatherRoom())'
        nav.write(path,path.read_text().replace(new,old))
        # The character preview adds its camera buttons to the same two menu files.
        if '#include "ui_st_body_preview.inc"' in (folder/'ui_st_setup.inc').read_text():
            import character_effects
            character_effects.stage_ui(tree)
    else:
        folder=tree/'codemp/client'
        nav.copy(folder,'cl_st_section_policy.inc','cl_st_fog_preview.inc')
        insert(folder/'cl_st_setup.inc','SS_PublishWorldPreview(q->b==3);',
               '    SS_PublishEffectPreview(q->b==3?q->name:nullptr);')
        p=folder/'cl_st_setup.inc'
        current=p.read_text()
        current=current.replace('SS_PublishFogPreview(q->b==1);','SS_PublishFogPreview(q->b==1 || q->b==3);')
        current=current.replace('SS_Disabled(q->a).c_str():s.help','SS_Disabled(q->a).c_str():SS_EffectAdvice(q->a)')
        nav.write(p,current)
        old=' if(name=="st_weatherSource" && value=="4" && !Cvar_VariableIntegerValue("st_wxPrivateTest")) {error="Shared weather invitations are in private testing for 1.21.";return false;}\n'
        nav.write(p,p.read_text().replace(old,''))
        insert(p,'static bool SS_Valid(const std::string& name,const std::string& value,const std::string& base,std::string& error){',
               ' if(!Q_stricmp(name.c_str(),"st_weatherSource") && value=="4" && value!=base) {error="Choose a player in Network / Shared weather.";return false;}')


def server(tree):
    folder = tree/'codemp/server'
    copy(folder, 'st_weather_state.h','sv_weather.inc','st_weather_fields.inc','st_weather_peers.h','sv_weather_peers.inc')
    insert(folder/'sv_main.cpp','#include "server.h"','#include "sv_weather.inc"')
    insert(folder/'sv_main.cpp','// update infostrings if anything has been changed','    stServerWeather::update();',True)
    path=folder/'sv_client.cpp'
    insert(path,'#include "server.h"','extern bool SV_WeatherPeerCommand(client_t *);\nextern void SV_WeatherPeerDrop(client_t *);')
    insert(path,'void SV_DropClient( client_t *drop, const char *reason ) {','    SV_WeatherPeerDrop(drop);')
    insert(path,'\tCmd_TokenizeString( s );','    if (SV_WeatherPeerCommand(cl)) return;')
    # The relay enforces its own per-connection command budgets. Weather must not consume the player's gameplay credit.
    original='!com_cl_running->integer &&'
    changed='Q_strncmp(s,"stwxp ",6) && '+original
    current=path.read_text()
    if changed not in current:
        if current.count(original)!=1: raise ValueError('Unexpected reliable-command throttle')
        path.write_text(current.replace(original,changed),newline='\n')


def linux_server(tree):
    """Embed the beta identifier in the Linux server's version and serverinfo."""
    import beta_release
    server(tree)
    version_file = tree/'sabertrials-linux-version.txt'
    version_file.write_text(beta_release.VERSION+'\n', encoding='ascii', newline='\n')
    insert(tree/'CMakeLists.txt', 'message(STATUS "Git tag is ${GIT_TAG}")',
           'set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/sabertrials-linux-version.txt")\n'
           'file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/sabertrials-linux-version.txt" GIT_TAG LIMIT_COUNT 1)', before=True)


def private_account_transport(tree):
    accounts = tree/'codemp/accounts'
    client = tree/'codemp/client'
    if (client/'cl_account.cpp').exists():
        path = client/'cl_account.cpp'
        text = path.read_text()
        if 'void CL_PrivateWeatherAccountFrame()' not in text:
            start = 'void CL_AccountFrame(){\n STChat_SocialFrame();'
            end = ' BindingFrame();Persist(now);Publish(true);\n}'
            if text.count(start) != 1 or text.count(end) != 1:
                raise ValueError('Missing account frame in private client stage')
            text = text.replace(start, 'static void ST_RunAccountFrame(bool socialAndBinding){\n if(socialAndBinding) STChat_SocialFrame();')
            text = text.replace(end, ' if(socialAndBinding) BindingFrame();\n Persist(now);Publish(true);\n}\n'
                                'void CL_AccountFrame(){ ST_RunAccountFrame(true); }\n#ifdef ST_PRIVATE_WEATHER_TESTING\n'
                                'void CL_PrivateWeatherAccountFrame(){ ST_RunAccountFrame(false); }\n#endif')
            path.write_text(text,newline='\n')
        main = client/'cl_main.cpp'
        insert(main, '#include "client.h"', '#ifdef ST_PRIVATE_WEATHER_TESTING\nextern void CL_PrivateWeatherAccountFrame();\n#endif')
        insert(main, 'if (CL_TrialsGame()) CL_StaffFrame();',
               '#ifdef ST_PRIVATE_WEATHER_TESTING\n    else CL_PrivateWeatherAccountFrame();\n#endif')
        insert(path,'void CL_AccountFrame(){ ST_RunAccountFrame(true); }',
               '#if defined(_WIN32) && !defined(ST_PRIVATE_WEATHER_TESTING)\n'
               'void CL_LegacySocialFrame(){ ST_RunAccountFrame(false); STChat_SocialFrame(); }\n#endif')
        insert(path,'#include "client.h"','extern void STChat_WeatherLogin();')
        text=path.read_text()
        simple='}else account->Login(now);'
        linked='}else {\n#if defined(_WIN32) && !defined(ST_PRIVATE_WEATHER_TESTING)\n  STChat_WeatherLogin();\n#endif\n  account->Login(now);\n }'
        if linked not in text:
            if text.count(simple)!=1: raise ValueError('Account login callback missing')
            path.write_text(text.replace(simple,linked),newline='\n')
        insert(main,'#ifdef ST_PRIVATE_WEATHER_TESTING\nextern void CL_PrivateWeatherAccountFrame();\n#endif',
               '#if defined(_WIN32) && !defined(ST_PRIVATE_WEATHER_TESTING)\nextern void CL_LegacySocialFrame();\n#endif')
        insert(main,'#ifdef ST_PRIVATE_WEATHER_TESTING\n    else CL_PrivateWeatherAccountFrame();\n#endif',
               '#if defined(_WIN32) && !defined(ST_PRIVATE_WEATHER_TESTING)\n    else CL_LegacySocialFrame();\n#endif')
    windows = accounts/'platform.cpp'
    if windows.exists():
        copy(accounts, 'st_private_weather_tls.inc')
        insert(windows, '#include <cmath>',
               '#ifdef ST_PRIVATE_WEATHER_TESTING\n#include "st_private_weather_tls.inc"\n#endif')
        check = ' if((job.method!="GET"&&job.method!="POST")||job.body.size()>4096||(!job.bearer.empty()&&!Token(job.bearer)))return {};'
        insert(windows, check, '#ifdef ST_PRIVATE_WEATHER_TESTING\n return stPrivateWeatherTLS::send(job);\n#endif')
        text = windows.read_text()
        old = 'root+="/SaberTrialsAccounts";'
        new = '\n#ifdef ST_PRIVATE_WEATHER_TESTING\n root+="/SaberTrialsPrivateWeatherAccounts";\n#else\n '+old+'\n#endif\n'
        if new not in text:
            if text.count(old) != 1: raise ValueError('Missing Windows private account storage selection')
            windows.write_text(text.replace(old,new),newline='\n')
    linux = accounts/'platform_linux.cpp'
    if linux.exists():
        insert(linux, '#include <curl/curl.h>', '#ifdef ST_PRIVATE_WEATHER_TESTING\n#include <cstdlib>\n#endif')
        insert(linux, '#define SET(option,value) if(curl_easy_setopt(r.handle,option,value)!=CURLE_OK)return {}',
               '#ifdef ST_PRIVATE_WEATHER_TESTING\n const char *ca=std::getenv("ST_PRIVATE_WEATHER_CA");\n'
               ' if(!ca || *ca!=\'/\')return {};\n SET(CURLOPT_CAINFO,ca);SET(CURLOPT_PROXY,"");SET(CURLOPT_NOPROXY,"*");\n#endif')
        text = linux.read_text()
        old = 'auto root=st::LinuxStateRoot("accounts");'
        new = '\n#ifdef ST_PRIVATE_WEATHER_TESTING\n auto root=st::LinuxStateRoot("private-weather-accounts");\n#else\n '+old+'\n#endif\n'
        if new not in text:
            if text.count(old) != 1: raise ValueError('Missing Linux private account storage selection')
            linux.write_text(text.replace(old,new),newline='\n')


def engine(tree):
    server(tree)
    insert(tree/'CMakeLists.txt','project(${ProjectName})',
           'option(ST_PRIVATE_WEATHER_TESTING "Use isolated loopback account and weather services" OFF)\nif(ST_PRIVATE_WEATHER_TESTING)\n    add_compile_definitions(ST_PRIVATE_WEATHER_TESTING)\nendif()')
    folder = tree/'codemp/client'
    copy(folder, 'st_weather_state.h','cl_weather.inc','cl_shared_weather.inc','st_weather_peers.h','cl_weather_peers.inc','cl_private_weather.inc',
         'st_weather_enrollment.h','st_weather_enrollment.cpp','st_private_weather_tls.inc','cl_discord_weather.inc','st_weather_presence.h')
    for social in ('cl_social_dm.inc','weather_social_api.h','discord_session_cache.h'):
        shutil.copyfile(SOURCE.parent/'chat'/social,folder/social)
    # The dedicated server has no dependency on the optional legacy tester transport.
    insert(tree/'CMakeLists.txt','target_link_libraries(${MPEngine} st_account_core)',
           '  if(WIN32)\n    target_link_libraries(${MPEngine} advapi32)\n  endif()')
    insert(tree/'CMakeLists.txt','target_link_libraries(${MPEngine} st_account_core)',
           '  if(WIN32 AND NOT ST_PRIVATE_WEATHER_TESTING)\n    target_sources(${MPEngine} PRIVATE "${MPDir}/client/st_weather_enrollment.cpp")\n    target_link_libraries(${MPEngine} ws2_32)\n  endif()')
    shutil.copyfile(SOURCE.parent/'setup/st_lighting_policy.h',folder/'st_lighting_policy.h')
    main = folder/'cl_main.cpp'
    insert(main,'#include "client.h"','extern void CL_WeatherPeerDisconnect();')
    insert(main,'void CL_Disconnect( qboolean showMainMenu ) {','    CL_WeatherPeerDisconnect();')
    cg=folder/'cl_cgame.cpp'
    insert(cg,'#include "client.h"','extern bool CL_WeatherPeerServerCommand();')
    insert(cg,'clc.lastExecutedServerCommand = serverCommandNumber;\n\n\tCmd_TokenizeString(s);',
           '    if (CL_WeatherPeerServerCommand()) return qfalse;')
    insert(main,'void CL_Frame ( int msec ) {','#include "cl_shared_weather.inc"\n#include "cl_weather.inc"',True)
    insert(main,'// decide on the serverTime to render\n\tCL_SetCGameTime();',
           '    stSharedWeather::frame(cls.realtime);\n    stClientWeather::update(cls.realtime);')
    insert(main,'void CL_Init( void ) {','    stClientWeather::init();\n    stSharedWeather::init();')
    insert(main,'CL_AccountShutdown();','    stSharedWeather::shutdown();\n    Cmd_RemoveCommand("st_effectBenchmark");',True)
    accounts=tree/'codemp/accounts'
    for name in ('platform.cpp','platform_linux.cpp'):
        path=accounts/name
        if not path.exists(): continue
        text=path.read_text()
        marker='#ifdef ST_PRIVATE_WEATHER_TESTING\n const bool weatherRoute=job.path=="/v1/weather/session";\n#else\n const bool weatherRoute=false;\n#endif'
        if marker not in text:
            before='if(job.path!="/healthz"'
            text=text.replace('&&job.path!="/v1/weather/session"','')
            if text.count(before)!=1: raise ValueError(f'Weather HTTPS route missing in {name}')
            text=text.replace(' '+before,marker+'\n if(!weatherRoute&&job.path!="/healthz"')
        # Private builds use the same isolated HTTPS origin for sign-in and weather.
        # A private client never sends a weather ticket to the public service.
        if 'L"localhost",18443' not in text:
            lines=text.splitlines(keepends=True)
            for i,line in enumerate(lines):
                if 'accounts-production-' not in line or ('WinHttpConnect' not in line and 'https://' not in line):
                    continue
                import re
                mock=re.sub(r'https://accounts-production-[\w.-]+','https://localhost:18443',line)
                mock=re.sub(r'L"accounts-production-[\w.-]+",INTERNET_DEFAULT_HTTPS_PORT','L"localhost",18443',mock)
                if line!=mock:
                    lines[i]='#ifdef ST_PRIVATE_WEATHER_TESTING\n'+mock+'#else\n'+line+'#endif\n'
            text=''.join(lines)
        if path.read_text()!=text: path.write_text(text,newline='\n')
    private_account_transport(tree)
    origin=accounts/'account.cpp'
    current=origin.read_text()
    if 'const char* const Origin="https://localhost:18443";' not in current:
        lines=current.splitlines(keepends=True)
        for i,line in enumerate(lines):
            if 'const char* const Origin=' in line and 'https://' in line:
                lines[i]='#ifdef ST_PRIVATE_WEATHER_TESTING\nconst char* const Origin="https://localhost:18443";\n#else\n'+line+'#endif\n'
                break
        else: raise ValueError('Missing private account service origin')
        origin.write_text(''.join(lines),newline='\n')
