"""Run one disposable, two-player weather test on the operator's loopback interface."""
import argparse
import csv
import hashlib
from http import HTTPStatus
import ipaddress
import os
from pathlib import Path
import secrets
import select
import shutil
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
import time
import json
from contextlib import closing, ExitStack
from socketserver import ThreadingMixIn, TCPServer, BaseRequestHandler
from wsgiref.simple_server import make_server, WSGIServer, WSGIRequestHandler

from services.accounts.http import AccountApplication
from services.accounts.store import AccountStore, digest, native_name


def protect_directory(path):
    if os.name != 'nt':
        path.chmod(0o700)
        return
    import ctypes
    from ctypes import wintypes
    kernel = ctypes.WinDLL('kernel32', use_last_error=True)
    volume = ctypes.create_unicode_buffer(32768)
    flags = wintypes.DWORD()
    if not kernel.GetVolumePathNameW(str(path), volume, len(volume)) or not kernel.GetVolumeInformationW(
            volume.value, None, 0, None, None, ctypes.byref(flags), None, 0) or not (flags.value & 8):
        raise ValueError('Choose a private directory on an NTFS volume for the two invitation files.')
    system = Path(os.environ['SystemRoot'])/'System32'
    result = subprocess.run([system/'whoami.exe', '/user', '/fo', 'csv', '/nh'], check=True,
                            capture_output=True, text=True)
    sid = next(csv.reader(result.stdout.splitlines()))[1]
    subprocess.run([system/'icacls.exe', path, '/inheritance:r', '/grant:r', '*'+sid+':(OI)(CI)F'],
                   check=True, capture_output=True)


def tls_identity(folder):
    executable = shutil.which('openssl')
    if not executable and os.name == 'nt':
        git = Path(os.environ.get('ProgramFiles','C:/Program Files'))/'Git/mingw64/bin/openssl.exe'
        executable = str(git) if git.is_file() else None
    if not executable:
        raise ValueError('Install OpenSSL or Git for Windows to generate the temporary service certificate.')
    def run(*args):
        subprocess.run([executable,*args], cwd=folder, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    run('req','-x509','-newkey','rsa:2048','-nodes','-days','1','-sha256','-keyout','issuer.key',
        '-out','issuer.pem','-subj','/CN=Saber Trials private weather issuer',
        '-addext','basicConstraints=critical,CA:TRUE','-addext','keyUsage=critical,keyCertSign,cRLSign')
    run('req','-new','-newkey','rsa:2048','-nodes','-keyout','localhost.key','-out','localhost.csr',
        '-subj','/CN=localhost')
    (folder/'localhost.ext').write_text('basicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature,keyEncipherment\n'
                                        'extendedKeyUsage=serverAuth\nsubjectAltName=DNS:localhost\n')
    run('x509','-req','-in','localhost.csr','-CA','issuer.pem','-CAkey','issuer.key','-CAcreateserial',
        '-days','1','-sha256','-extfile','localhost.ext','-out','localhost.pem')
    pem = (folder/'issuer.pem').read_text('ascii')
    fingerprint = hashlib.sha256(ssl.PEM_cert_to_DER_cert(pem)).hexdigest()
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.minimum_version = ssl.TLSVersion.TLSv1_2
    context.load_cert_chain(folder/'localhost.pem', folder/'localhost.key')
    return context, pem, fingerprint


def issue(db, name, expires):
    # These synthetic identities exist only in a new disposable database. OAuth and
    # public account provisioning are never exposed by this runner.
    with closing(AccountStore(db)) as store:
        link = store.begin()
        request = link['request_id']
        claim = store.open_browser(request, link['browser_token'])
        cookie = claim['browser_cookie']
        store.consume_oauth(request,cookie,claim['oauth_state'])
        form = store.verified_identity(request,cookie,str(10**17+secrets.randbelow(8*10**17)))
        store.approve(request,cookie,form['csrf'],name)
        login = store.poll(request,link['poll_token'])
        token = login['session_token']
        with store.ledger.transaction():
            store.db.execute('UPDATE account_sessions SET expires=? WHERE hash=?',(expires,digest(token)))
        return token


class PairServer(ThreadingMixIn, WSGIServer):
    daemon_threads = True
    def get_request(self):
        peer, address = super().get_request()
        peer.settimeout(8)
        try:
            return self.tls.wrap_socket(peer, server_side=True), address
        except OSError:
            peer.close()
            raise


class QuietRequests(WSGIRequestHandler):
    def log_message(self, *args):
        pass
    def handle(self):
        try:
            super().handle()
        except (TimeoutError, ConnectionError, ssl.SSLError):
            pass


PRIVATE_NETWORKS = [ipaddress.ip_network(n) for n in
                    ('10.0.0.0/8','172.16.0.0/12','192.168.0.0/16','100.64.0.0/10','fc00::/7')]


def private_address(text):
    address = ipaddress.ip_address(text)
    if not any(address in net for net in PRIVATE_NETWORKS):
        raise ValueError('Use a private LAN or VPN address. Public addresses and wildcard listeners are unavailable.')
    return address


class ForwardTLS(BaseRequestHandler):
    def handle(self):
        # Both ends of this stream carry the player's original, authenticated TLS session.
        if not self.server.capacity.acquire(blocking=False):
            return
        try:
            self.request.settimeout(8)
            with socket.create_connection(('127.0.0.1',self.server.destination),timeout=3) as local:
                until = time.monotonic()+12
                sockets = (self.request,local)
                while time.monotonic()<until:
                    ready,_,_ = select.select(sockets,[],[],max(0,until-time.monotonic()))
                    for incoming in ready:
                        data = incoming.recv(16384)
                        if not data:
                            return
                        (local if incoming is self.request else self.request).sendall(data)
        except OSError:
            pass
        finally:
            self.server.capacity.release()


class PrivateListener(ThreadingMixIn,TCPServer):
    daemon_threads = True
    def verify_request(self,request,address):
        return ipaddress.ip_address(address[0]) == self.allowed


def private_listener(host,friend,local_port):
    class Listener(PrivateListener):
        address_family = socket.AF_INET6 if host.version == 6 else socket.AF_INET
    listener = Listener((str(host),18444),ForwardTLS)
    listener.allowed = friend
    listener.destination = local_port
    listener.capacity = threading.BoundedSemaphore(8)
    return listener


def main(argv=None, stop=None, local_port=18443, ready=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('first_player',nargs='?')
    parser.add_argument('second_player',nargs='?')
    parser.add_argument('--lan-host',help="Operator's exact private LAN/VPN address.")
    parser.add_argument('--friend-ip',help="The invited friend's exact private LAN/VPN address.")
    parser.add_argument('--hours', type=int, choices=range(1,9), default=4, metavar='1..8')
    parser.add_argument('--private-parent', type=Path, help='Existing private directory on an ACL-capable volume.')
    args = parser.parse_args(argv)
    if not args.first_player and not args.second_player:
        print('Saber Trials private weather. Start this once for the two players.')
        args.first_player=input('Your private account display name: ').strip()
        args.second_player=input("Your friend's private account display name: ").strip()
        if input('Will your friend use your private LAN or VPN directly? [Y/n] ').strip().lower() not in ('n','no'):
            args.lan_host=input('Your IP address on that private LAN or VPN: ').strip()
            args.friend_ip=input("Your friend's IP address on that same LAN or VPN: ").strip()
    if not args.first_player or not args.second_player or bool(args.lan_host)!=bool(args.friend_ip):
        parser.error('Specify both tester names. Direct LAN/VPN also needs --lan-host and --friend-ip.')
    lan = private_address(args.lan_host) if args.lan_host else None
    friend = private_address(args.friend_ip) if args.friend_ip else None
    if lan and lan.version != friend.version:
        parser.error('The operator and friend need addresses from the same IP family.')
    names = [native_name(args.first_player), native_name(args.second_player)]
    if names[0].casefold() == names[1].casefold():
        parser.error('Choose a different account name for each tester.')
    parent = args.private_parent
    if parent is None and os.name == 'nt':
        parent = Path(os.environ['LOCALAPPDATA'])/'Temp'
    with tempfile.TemporaryDirectory(prefix='SaberTrials-PrivatePair-', dir=parent) as work:
        work = Path(work)
        protect_directory(work)
        private = work/'operator'
        private.mkdir(mode=0o700)
        tls, ca, fingerprint = tls_identity(private)
        db, deadline = private/'accounts.sqlite', int(time.time())+args.hours*3600
        app = AccountApplication(db,'https://localhost:18443',None,private_weather=True)
        allowed = {('GET','/healthz'),('GET','/v1/me'),('POST','/v1/logout'),('POST','/v1/weather/session')}
        def weather_only(env,start):
            if (env.get('REQUEST_METHOD'),env.get('PATH_INFO')) in allowed:
                return app(env,start)
            start('404 '+HTTPStatus.NOT_FOUND.phrase,[('Content-Type','application/json'),('Cache-Control','no-store')])
            return [b'{"error":"Not found"}']
        with ExitStack() as stack:
            server=stack.enter_context(make_server('127.0.0.1',local_port,weather_only,server_class=PairServer,
                                                   handler_class=QuietRequests))
            server.tls = tls
            server.timeout = 1
            if lan:
                forward=stack.enter_context(private_listener(lan,friend,local_port))
                worker=threading.Thread(target=forward.serve_forever,daemon=True)
                worker.start()
                stack.callback(worker.join,5)
                stack.callback(forward.shutdown)
            for index,name in enumerate(names,1):
                dest = work/('player-'+str(index)+'.private.json')
                packet = dict(format='sabertrials-weather-player-v1',name=name,expires=deadline,
                              token=issue(db,name,deadline),ca_pem=ca,ca_sha256=fingerprint)
                if index==2 and lan:
                    packet['forward_host']=str(lan)
                with dest.open('x',encoding='utf-8') as handle:
                    json.dump(packet,handle)
                if os.name != 'nt':
                    dest.chmod(0o600)
                print(f'{name}  {dest}',flush=True)
            print('Public CA SHA-256  '+fingerprint,flush=True)
            print('Private weather is ready. Ctrl+C ends this pair.',flush=True)
            if lan:
                print('Direct LAN/VPN access admits only the invited friend address on TCP 18444.',flush=True)
            if ready:
                ready(work,fingerprint)
            try:
                while time.time()<deadline and (stop is None or not stop.is_set()):
                    server.handle_request()
            except KeyboardInterrupt:
                pass


if __name__ == '__main__':
    main()
