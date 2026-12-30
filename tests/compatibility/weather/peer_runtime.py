"""Exercise named weather invitations with three isolated Windows clients and a loopback dedicated server."""
from argparse import ArgumentParser
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import json
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tests/vulkan-native'))
from private_desktop import run_private


def port():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(('127.0.0.1', 0))
        return sock.getsockname()[1]


def replace(path, lines):
    temp = path.with_suffix('.tmp')
    temp.write_text('\n'.join(lines)+'\n', encoding='ascii')
    os.replace(temp, path)


class Player:
    def __init__(self, name, home, worker):
        self.name, self.home, self.worker, self.seq = name, home, worker, 0

    def log(self):
        path = self.home/'qconsole.log'
        if not path.exists(): return ''
        with path.open('rb') as stream:
            stream.seek(max(0,path.stat().st_size-524288))
            return re.sub(r'\^[0-9]', '', stream.read().decode(errors='replace'))

    def wait(self, marker, timeout=35):
        until = time.monotonic()+timeout
        while time.monotonic()<until:
            log = self.log()
            if marker in log: return log
            if self.worker.done(): break
            time.sleep(.12)
        raise RuntimeError(f'{self.name}: missing {marker!r}, log {self.home/"qconsole.log"}')

    def run(self, *lines):
        self.seq += 1
        n = self.seq
        start, done = f'WX_BEGIN_{n}_', f'WX_DONE_{n}_'
        replace(self.home/f'wx-step-{n}.cfg', ['set wxNext ""',f'echo {start}',*lines,f'echo {done}',
                f'set wxNext "exec wx-step-{n+1}.cfg"'])
        return self.wait(done).split(start)[-1].split(done)[0]

    def values(self):
        keys = ('st_wxPeerMode','st_wxRequest','st_wxSharedFeed','st_wxHostPolicy','st_weatherSource',
                'st_wxPeerRoster','st_wxSharedStatus','st_wxPrivateTest','st_activeRenderer')
        out=self.run(*keys)
        return dict(re.findall(r'Cvar (\w+) = "([^"]*)"',out))

    def expect(self, check, timeout=24):
        end=time.monotonic()+timeout
        while time.monotonic()<end:
            values=self.values()
            if check(values): return values
            time.sleep(.25)
        raise RuntimeError(f'{self.name}: unexpected weather state {values}')


def game_command(executable, cvars, config):
    args=[str(executable)]
    for name,value in cvars.items(): args.extend(('+set',name,str(value)))
    return args+['+exec',config]


def native_click(x,y):
    return ['st_emoteinputqa motion -1000 -1000',f'st_emoteinputqa motion {x} {y}','wait 3',
            'st_emoteinputqa MOUSE1 1','st_emoteinputqa MOUSE1 0','wait 4']


def weather_panel():
    return ['set developer 1','ui_openmenu ingame_setup','wait 20',*native_click(405,123),*native_click(77,210)]


def main(a):
    run=Path(tempfile.mkdtemp(prefix='weather-peers-',dir=a.output))
    print(run,flush=True)
    game=run/'game'; mod=game/'SaberTrials'; binary=mod/'client'; binary.mkdir(parents=True)
    backend=a.renderer.name.split('_')[0]
    for dest,src in ((binary/'SaberTrials.x86_64.exe',a.client),(binary/'SaberTrialsUI.x86_64.dll',a.ui),
                     (mod/'uix86_64.dll',a.ui),(binary/a.renderer.name,a.renderer),
                     (mod/'cgamex86_64.dll',a.cgame),(mod/'jampgamex86_64.dll',ROOT/'jampgamex86_64.dll'),
                     (binary/'openjkded.x86_64.exe',a.server)):
        shutil.copy2(src,dest)
    for filename in ('SDL2.dll','OpenAL32.dll'):
        shutil.copy2(ROOT/'client'/filename,binary/filename)
    common=dict(fs_cdpath=a.content,fs_basepath=game,fs_game='SaberTrials',net_ip='127.0.0.1',
                sv_public=0,sv_pure=0,logfile=2,com_unpackLibraries=0,developer=1,st_discord=0)
    # All base content is read from fs_cdpath. Executables, logs and profiles are disposable copies on the QA drive.
    hostHome=run/'server/SaberTrials'; hostHome.mkdir(parents=True)
    hostPort=port(); serverVars=dict(common,fs_homepath=hostHome.parent,net_port=hostPort,dedicated=1,
                                     sv_maxclients=8,sv_stWeatherPeers=1,sv_floodProtect=1,sv_stWeatherSync=0)
    replace(hostHome/'wx-host-loop.cfg',['vstr wxHostNext','wait 8','execq wx-host-loop.cfg'])
    replace(hostHome/'wx-host.cfg',[*(f'set sv_master{i} ""' for i in range(1,6)),'set g_gametype 0',
            'set g_warmup 0','set bot_minplayers 0','map mp/ffa3','echo WX_SERVER_STARTED',
            'set wxHostNext "execq wx-host-1.cfg"','execq wx-host-loop.cfg'])
    proc=subprocess.Popen(game_command(binary/'openjkded.x86_64.exe',serverVars,'wx-host.cfg'),cwd=game,
                          creationflags=subprocess.CREATE_NO_WINDOW,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,
                          env={**os.environ,'LOCALAPPDATA':str(run/'server/local')})
    checks={}; pool=ThreadPoolExecutor(3); players=[]
    try:
        until=time.monotonic()+60
        while time.monotonic()<until:
            log=hostHome/'qconsole.log'
            if log.exists() and 'WX_SERVER_STARTED' in log.read_text(errors='replace'): break
            if proc.poll() is not None: raise RuntimeError(f'Server exited {proc.returncode}: {log}')
            time.sleep(.25)
        else: raise RuntimeError(f'Server failed to start: {hostHome}')
        for name,source in [('Nimbus',2),('Cirrus',1),('Stratus',0)]:
            personal=run/name; home=personal/'profile/SaberTrials';home.mkdir(parents=True)
            for folder in ('local','temp','profile/base'): (personal/folder).mkdir(parents=True,exist_ok=True)
            opts=dict(common,fs_homepath=home.parent,net_port=port(),cl_renderer=backend,
                r_mode=-1,r_customwidth=640,r_customheight=480,r_fullscreen=0,r_ignorehwgamma=1,
                r_ext_multisample=0,r_picmip=2,r_stVulkanHDR=0,r_swapInterval=0,r_stSunShadows=0,r_stWorldSunShadows=0,
                com_maxfps=60,com_maxfpsUnfocused=60,com_maxfpsMinimized=60,com_introplayed=1,
                s_initsound=0,in_nograb=1,in_mouse=0,cl_motd=0,name=name,
                st_weatherSource=source,st_weatherType=4,st_weatherIntensity=81,st_weatherTransition=0,
                st_weatherCycle=0,st_lightingMode=0)
            for cfg in (home/'openjk.cfg',personal/'profile/base/openjk.cfg'):
                replace(cfg,[f'seta {k} "{v}"' for k,v in opts.items() if k not in common and k!='fs_homepath'])
            replace(home/'wx-loop.cfg',['vstr wxNext','wait 10','exec wx-loop.cfg'])
            replace(home/'wx-ready.cfg',[f'name {name}','team spectator','forcechanged','wait 15',
                    'set wxNext "exec wx-step-1.cfg"','echo WX_PLAYER_READY','exec wx-loop.cfg'])
            replace(home/'wx-client.cfg',['set activeAction "exec wx-ready.cfg"',f'connect 127.0.0.1:{hostPort}'])
            env={'LOCALAPPDATA':str(personal/'local'),'TEMP':str(personal/'temp'),'TMP':str(personal/'temp'),
                 'SDL_AUDIODRIVER':'dummy','__GL_SHADER_DISK_CACHE_PATH':str(personal/'temp')}
            # Only early boot settings belong on the command line. id Tech accepts at most 32 +commands.
            early={k:opts[k] for k in ('fs_cdpath','fs_basepath','fs_homepath','fs_game','net_ip','net_port',
                   'cl_renderer','r_mode','r_customwidth','r_customheight','r_fullscreen','r_ignorehwgamma',
                   'in_mouse','s_initsound','st_discord','com_unpackLibraries','logfile')}
            future=pool.submit(run_private,game_command(binary/'SaberTrials.x86_64.exe',early,'wx-client.cfg'),game,env,300)
            p=Player(name,home,future);players.append(p)
            p.wait('WX_PLAYER_READY',90)
        controller,first,third=players
        def ready(v): return v.get('st_wxPeerMode')=='1' and sum(i!='0' for i in v.get('st_wxPeerRoster','').split())==3
        initial=[p.expect(ready) for p in players]
        assert all(v['st_wxPrivateTest']=='0' and v['st_wxSharedFeed']=='' and v['st_activeRenderer']==backend for v in initial)
        print('Three public clients connected without accounts.',flush=True)
        controller.expect(lambda v:v['st_wxHostPolicy'].startswith('1.4.'))
        first.run(*weather_panel(),*native_click(252,245),'screenshot_png wx-selected',*native_click(465,244))
        pending=controller.expect(lambda v:'Cirrus asks' in v['st_wxSharedStatus'])
        assert not first.values()['st_wxSharedFeed'] and not third.values()['st_wxSharedFeed']
        controller.run('st_sharedWeather decline '+pending['st_wxRequest'])
        first.expect(lambda v:'Choose a player' in v['st_wxSharedStatus'] and not v['st_wxSharedFeed'])
        checks['declined_without_feed']=True
        controller.run('st_sharedWeather invite Cirrus')
        offered=first.expect(lambda v:'Nimbus invites' in v['st_wxSharedStatus'])
        assert not offered['st_wxSharedFeed']
        # Activate the shipping native Setup action. This client sends its particular invitation reference.
        first.run(*weather_panel(),'screenshot_png wx-incoming',*native_click(442,301))
        rain=first.expect(lambda v:v['st_wxSharedFeed'].startswith('1.4.') and 'Following Nimbus' in v['st_wxSharedStatus'])
        checks['named_request_and_acceptance_in_native_setup']=True
        assert rain['st_weatherSource']=='1' and not third.values()['st_wxSharedFeed']
        controller.run('st_weatherType 6')
        snow=first.expect(lambda v:v['st_wxSharedFeed'].startswith('1.6.'))
        assert snow['st_wxSharedFeed']==controller.values()['st_wxHostPolicy'] and not third.values()['st_wxSharedFeed']
        checks['rain_to_snow_with_unaffected_bystander']=True
        third.run('st_sharedWeather request Nimbus')
        nextRequest=controller.expect(lambda v:'Stratus asks' in v['st_wxSharedStatus'])
        controller.run('st_sharedWeather accept '+nextRequest['st_wxRequest'])
        assert third.expect(lambda v:v['st_wxSharedFeed']==snow['st_wxSharedFeed'])['st_weatherSource']=='0'
        controller.expect(lambda v:'2 players' in v['st_wxSharedStatus']); checks['two_simultaneous_followers']=True
        first.run('st_sharedWeather leave')
        first.expect(lambda v:v['st_wxSharedFeed']=='' and v['st_weatherSource']=='1')
        assert third.values()['st_wxSharedFeed']==snow['st_wxSharedFeed']; checks['guest_leave_restored_map']=True
        replace(hostHome/'wx-host-1.cfg',['sv_stWeatherPeers 0','set wxHostNext "execq wx-host-2.cfg"'])
        for p in players: p.expect(lambda v:v['st_wxPeerMode']=='-1' and not v['st_wxSharedFeed'])
        before=(hostHome/'qconsole.log').stat().st_size
        third.run('st_sharedWeather find','st_sharedWeather request Nimbus')
        off=third.values()
        assert off['st_weatherSource']=='0' and 'disabled' in off['st_wxSharedStatus']
        with (hostHome/'qconsole.log').open('rb') as log:
            log.seek(before); assert b': stwxp ' not in log.read()
        checks['host_opt_out_restored_everyone_and_blocked_requests']=True
        replace(hostHome/'wx-host-2.cfg',['sv_stWeatherPeers 1','set wxHostNext ""'])
        for p in players: p.expect(ready)
        third.run('st_sharedWeather request Nimbus')
        newRequest=controller.expect(lambda v:'Stratus asks' in v['st_wxSharedStatus'])
        controller.run('st_sharedWeather accept '+newRequest['st_wxRequest'])
        third.expect(lambda v:v['st_wxSharedFeed'].startswith('1.6.'))
        controller.run('disconnect','wait 5')
        third.expect(lambda v:v['st_wxSharedFeed']=='' and v['st_weatherSource']=='0'); checks['controller_disconnect_restored_off']=True
        checks['rain']=rain['st_wxSharedFeed']; checks['snow']=snow['st_wxSharedFeed']
        (run/'result.json').write_text(json.dumps(checks,indent=2)+'\n')
        print(json.dumps(checks),flush=True)
    finally:
        for p in players:
            if not p.worker.done(): replace(p.home/f'wx-step-{p.seq+1}.cfg',['quit'])
        if proc.poll() is None: proc.terminate()
        proc.wait(timeout=15)
        pool.shutdown(wait=True)


if __name__=='__main__':
    parser=ArgumentParser(description=__doc__)
    for key in ('output','content','client','server','ui','cgame','renderer'):
        parser.add_argument('--'+key,type=Path,required=True)
    main(parser.parse_args())
