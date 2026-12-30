"""Local WSGI requests exercise real account sessions and disposable, opt-in weather rooms."""
from concurrent.futures import ThreadPoolExecutor
import io
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest
from urllib.parse import parse_qs, urlencode, urlsplit

from services.accounts.http import AccountApplication
from services.accounts.packaging import build
from services.accounts.runtime import configure
from services.accounts.weather import valid_policy


ROUTE = '/v1/weather/session'
LOBBY = 'ab' * 32
OTHER_LOBBY = 'cd' * 32
POLICY = '1.4.2.15.417.77.12.205.82.43.65.12.19.8.120.89.78'
SNOW = '1.6.4.0.73.90.40.30.88.50.22.45.64.3.0.100.85'
MAX_AGE = 2147483647


class IdentityFixture:
    def __init__(self):
        self.identities = {}

    def authorization_url(self, state):
        return 'https://identity.example.test/authorize?' + urlencode({'state': state})

    def identity(self, code):
        return self.identities[code]


class WeatherHTTPTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix='st-weather-accounts-')
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.path = self.root / 'accounts.sqlite'
        self.now = 1000
        self.provider = IdentityFixture()
        self.application()

    def application(self, enabled=True, origin='https://127.0.0.1', edge=False):
        self.origin = origin
        self.app = AccountApplication(self.path, origin, self.provider, clock=lambda: self.now,
                                      railway_edge=edge, private_weather=enabled)
        if self.app.weather:
            self.app.weather.clock = lambda: self.now

    def call(self, method, path, data=None, token='', peer='127.0.0.1', cookie='', form=False):
        path = urlsplit(path)
        body = (urlencode(data or {}) if form else json.dumps(data or {})).encode()
        env = dict(REQUEST_METHOD=method, PATH_INFO=path.path, QUERY_STRING=path.query,
                   REMOTE_ADDR=peer, HTTP_HOST=urlsplit(self.origin).netloc, HTTP_ORIGIN=self.origin,
                   HTTP_COOKIE=cookie, HTTP_AUTHORIZATION='Bearer ' + token if token else '',
                   HTTP_X_REAL_IP=peer, CONTENT_LENGTH=str(len(body)),
                   CONTENT_TYPE='application/x-www-form-urlencoded' if form else 'application/json')
        env['wsgi.input'] = io.BytesIO(body)
        response = []
        raw = b''.join(self.app(env, lambda status, headers: response.extend([int(status[:3]), dict(headers)])))
        status, headers = response
        value = json.loads(raw) if headers['Content-Type'].startswith('application/json') else raw.decode()
        return status, value, headers

    def account(self, name):
        # Only the external identity provider is replaced. Each session goes through
        # the normal login, callback, browser confirmation and token polling routes.
        provider_code = 'fixture-' + name
        self.provider.identities.setdefault(provider_code, str(110000000000000000 + len(self.provider.identities)))
        status, link, _ = self.call('POST', '/v1/login/start')
        self.assertEqual(status, 200)
        status, _, headers = self.call('GET', link['browser_url'])
        self.assertEqual(status, 303)
        cookie = headers['Set-Cookie'].split(';')[0]
        state = parse_qs(urlsplit(headers['Location']).query)['state'][0]
        status, page, _ = self.call('GET', '/oauth/callback?' + urlencode({'code': provider_code, 'state': state}),
                                    cookie=cookie)
        self.assertEqual(status, 200)
        csrf = re.search(r'name="csrf" value="([A-Za-z0-9_-]+)"', page).group(1)
        status, _, _ = self.call('POST', '/confirm', {'name': name, 'csrf': csrf}, cookie=cookie, form=True)
        self.assertEqual(status, 200)
        status, result, _ = self.call('POST', '/v1/login/poll', {k: link[k] for k in ('request_id', 'poll_token')})
        self.assertEqual((status, result['profile']['name']), (200, name))
        return result['session_token']

    def weather(self, token, data, status=200, **options):
        actual, value, headers = self.call('POST', ROUTE, data, token=token, **options)
        self.assertEqual(actual, status, value)
        self.assertEqual(headers['Cache-Control'], 'no-store')
        return value

    def named(self, token, slot, action='roster', target='', lobby=LOBBY, state='', age=0, status=200):
        return self.weather(token, dict(action=action, lobby=lobby, slot=slot, target=target, state=state, age=age), status)

    def coded(self, token, action, code='', target='', state='', age=0, status=200):
        return self.weather(token, dict(action=action, code=code, target=target, state=state, age=age), status)

    @staticmethod
    def by_name(rows):
        return {row['name']: row for row in rows}

    def test_private_route_requires_an_explicit_loopback_configuration(self):
        config = dict(PUBLIC_BASE_URL=self.origin, DISCORD_CLIENT_SECRET='fixture-secret', ST_DATA_DIR=str(self.root))
        self.assertFalse(configure(config)['private_weather'])
        for value in ('0', 'true', '01', ''):
            self.assertFalse(configure(dict(config, ST_PRIVATE_WEATHER_TESTING=value))['private_weather'])
        self.assertTrue(configure(dict(config, ST_PRIVATE_WEATHER_TESTING='1'))['private_weather'])
        host = self.account('Pilot')
        for enabled, origin, edge, peer in [
                (False, 'https://127.0.0.1', False, '127.0.0.1'),
                (True, 'https://login.example.test', False, '127.0.0.1'),
                (True, 'https://localhost', True, '127.0.0.1'),
                (True, 'https://[::1]', False, '192.0.2.28')]:
            with self.subTest(enabled=enabled, origin=origin, edge=edge, peer=peer):
                self.application(enabled, origin, edge)
                for data in [dict(action='host', code='', target='', state=POLICY, age=0),
                             dict(action='roster', lobby=LOBBY, slot=0, target='', state='', age=0)]:
                    self.weather(host, data, 404, peer=peer)
                self.assertEqual(self.call('GET', '/healthz')[0], 200)
                self.assertEqual(self.call('GET', '/v1/me', token=host)[1]['name'], 'Pilot')
        self.application(True, 'https://[::1]')
        data = dict(action='roster', lobby=LOBBY, slot=0, target='', state='', age=0)
        self.assertEqual(self.weather(host, data, peer='::1')['role'], 'idle')

    def test_packaged_public_login_imports_without_the_private_module(self):
        output = self.root / 'package'
        build(Path(__file__).resolve().parents[1], output)
        self.assertFalse((output / 'services/accounts/weather.py').exists())
        check = (
            "import sys; sys.path.insert(0, sys.argv[1]); from services.accounts.http import AccountApplication; "
            "app=AccountApplication(sys.argv[2],'https://login.example.test',None); "
            "assert app.weather is None; "
            "assert b'\"ok\"' in b''.join(app(dict(REQUEST_METHOD='GET', PATH_INFO='/healthz'),lambda *_:None))"
        )
        subprocess.run([sys.executable, '-I', '-c', check, str(output), str(self.path)], check=True, cwd=output)

    def test_authentication_scope_visibility_and_slot_reuse(self):
        host, guest, outsider = (self.account(name) for name in ('Pilot', 'Navigator', 'Scout'))
        for token in ('', 'bogus'):
            self.named(token, 1, status=403)
            self.coded(token, 'host', state=POLICY, status=403)
        self.assertEqual(self.named(host, 1, state=POLICY)['peers'], [])
        pilot = self.named(guest, 4)['peers'][0]
        self.assertEqual(set(pilot), {'id', 'name', 'slot'})
        self.assertRegex(pilot['id'], r'^[0-9a-f]{12}$')
        self.assertEqual((pilot['name'], pilot['slot']), ('Pilot', 1))
        self.named(outsider, 7, 'request', pilot['id'], status=400)
        self.assertEqual(self.named(outsider, 7, lobby=OTHER_LOBBY)['peers'], [])
        self.named(outsider, 7, 'request', pilot['id'], lobby=OTHER_LOBBY, status=400)
        self.assertEqual(self.named(guest, 4)['peers'], [pilot])
        self.named(guest, 4, 'request', pilot['id'])
        ref = self.named(host, 1)['incoming'][0]['ref']
        # A second login for the same account cannot accept on the original session's behalf.
        separate_login = self.account('Pilot')
        self.named(separate_login, 2)
        self.named(separate_login, 2, 'accept', ref, status=400)
        self.named(outsider, 1)
        remaining = self.named(guest, 4)['peers']
        self.assertEqual([(row['name'], row['slot']) for row in remaining], [('Pilot', 2)])
        self.assertNotEqual(remaining[0]['id'], pilot['id'])
        self.assertEqual(self.named(host, 1)['incoming'], [])
        self.named(guest, 4, 'request', pilot['id'], status=400)
        self.named(host, 1, 'accept', ref, status=400)
        self.named(outsider, 1, 'hide')
        self.named(host, 1, 'accept', ref)
        self.assertEqual(self.named(guest, 4)['controller_id'], pilot['id'])
        self.named(host, 3)
        guest_view = self.named(guest, 4)
        self.assertEqual(guest_view['role'], 'idle')
        self.assertNotIn(pilot['id'], [row['id'] for row in guest_view['peers']])
        self.assertEqual(self.call('POST', '/v1/logout', token=host)[0], 200)
        self.named(host, 3, status=403)

    def test_named_requests_multiple_followers_revoke_and_rejoin(self):
        host, first, second, bystander = (self.account(n) for n in ('Pilot', 'Navigator', 'Scout', 'Medic'))
        self.named(host, 0, state=POLICY, age=500)
        pilot = self.named(first, 1)['peers'][0]['id']
        self.named(second, 2)
        self.named(bystander, 3)
        for guest, slot in ((first, 1), (second, 2)):
            pending = self.named(guest, slot, 'request', pilot)
            self.assertEqual((pending['role'], pending['controller_id']), ('pending', pilot))
            self.assertNotIn('state', pending)
        waiting = self.by_name(self.named(host, 0)['incoming'])
        self.assertEqual(set(waiting), {'Navigator', 'Scout'})
        self.assertEqual(waiting['Navigator']['kind'], 'request')
        ref1, ref2 = waiting['Navigator']['ref'], waiting['Scout']['ref']
        self.assertNotEqual(ref1, ref2)
        self.named(first, 1, 'request', pilot)
        self.named(first, 1, 'accept', ref1, status=400)
        self.named(bystander, 3, 'accept', ref2, status=400)
        self.named(host, 0, 'accept', ref1)
        self.named(host, 0, 'accept', ref1, status=400)
        self.assertNotIn('state', self.named(second, 2))
        self.now += .25
        following = self.named(first, 1, state=SNOW, age=9000)
        self.assertEqual((following['state'], following['age']), (POLICY, 750))
        self.named(host, 0, 'accept', ref2, state=SNOW, age=2300)
        self.now += .5
        for guest, slot in ((first, 1), (second, 2)):
            view = self.named(guest, slot)
            self.assertEqual((view['state'], view['age'], view['controller_id']), (SNOW, 2800, pilot))
        self.assertEqual(set(self.by_name(self.named(host, 0)['following'])), {'Navigator', 'Scout'})
        self.named(host, 0, 'revoke', ref2)
        self.assertNotIn('state', self.named(second, 2))
        self.assertEqual(self.named(first, 1)['role'], 'guest')
        self.assertEqual(self.named(second, 2, 'request', pilot)['role'], 'pending')
        new_ref = self.named(host, 0)['incoming'][0]['ref']
        self.assertNotEqual(new_ref, ref2)
        self.named(host, 0, 'accept', ref2, status=400)
        self.named(host, 0, 'accept', new_ref)
        self.named(first, 1, 'leave')
        self.assertEqual([x['name'] for x in self.named(host, 0)['following']], ['Scout'])
        self.named(host, 0, 'hide')
        ended = self.named(second, 2)
        self.assertEqual(ended['role'], 'idle')
        self.assertNotIn('Pilot', self.by_name(ended['peers']))

    def test_named_invitations_decline_single_use_and_map_change(self):
        host, guest = self.account('Pilot'), self.account('Scout')
        self.named(host, 0)
        pilot = self.named(guest, 1)['peers'][0]['id']
        scout = self.named(host, 0)['peers'][0]['id']
        self.named(host, 0, 'invite', scout, status=400)
        self.named(host, 0, 'invite', scout, state=POLICY, age=15)
        view = self.named(guest, 1)
        old = view['incoming'][0]
        self.assertEqual((old['kind'], old['id']), ('invite', pilot))
        self.assertNotIn('state', view)
        self.named(host, 0, 'accept', old['ref'], status=400)
        self.named(guest, 1, 'decline', old['ref'])
        self.assertEqual(self.named(host, 0)['following'], [])
        self.named(host, 0, 'invite', scout)
        fresh = self.named(guest, 1)['incoming'][0]['ref']
        self.assertNotEqual(old['ref'], fresh)
        self.named(guest, 1, 'accept', old['ref'], status=400)
        view = self.named(guest, 1, 'accept', fresh)
        self.assertEqual((view['role'], view['state']), ('guest', POLICY))
        self.assertEqual(self.named(host, 0, lobby=OTHER_LOBBY)['peers'], [])
        self.assertEqual(self.named(guest, 1)['role'], 'idle')
        self.assertEqual(self.named(host, 0, 'hide')['role'], 'ended')
        pilot_again = self.named(guest, 1, lobby=OTHER_LOBBY)['peers'][0]['id']
        self.assertNotEqual(pilot_again, pilot)

    def test_presence_heartbeats_pending_deadline_and_timeout(self):
        host, guest = self.account('Pilot'), self.account('Scout')
        self.named(host, 0, state=POLICY)
        pilot = self.named(guest, 1)['peers'][0]['id']
        self.named(guest, 1, 'request', pilot)
        ref = self.named(host, 0)['incoming'][0]['ref']
        for _ in range(5):
            self.now += 15
            self.assertEqual(self.named(guest, 1)['role'], 'pending')
            self.assertEqual(self.named(host, 0)['incoming'][0]['ref'], ref)
        self.now += 15
        self.assertEqual(self.named(guest, 1)['role'], 'idle')
        self.assertEqual(self.named(host, 0)['incoming'], [])
        self.named(host, 0, 'accept', ref, status=400)
        self.named(guest, 1, 'request', pilot)
        ref = self.named(host, 0)['incoming'][0]['ref']
        self.named(host, 0, 'accept', ref)
        self.now += 20
        self.assertEqual(self.named(guest, 1)['role'], 'guest')
        self.now += 10
        self.assertEqual(self.named(guest, 1), dict(role='idle', peers=[], incoming=[], following=[]))
        self.named(host, 0, state=SNOW)
        new_pilot = self.named(guest, 1)['peers'][0]['id']
        self.assertNotEqual(pilot, new_pilot)
        self.named(guest, 1, 'request', new_pilot)
        ref2 = self.named(host, 0)['incoming'][0]['ref']
        self.named(host, 0, 'accept', ref2)
        self.now += 20
        self.assertEqual(len(self.named(host, 0)['following']), 1)
        self.now += 10
        self.assertEqual(self.named(host, 0)['following'], [])
        self.assertEqual(self.named(guest, 1)['role'], 'idle')
        self.application()
        self.assertEqual(self.named(guest, 1)['peers'], [])

    def test_legacy_private_code_consent_updates_and_disconnect(self):
        host, guest, stranger = (self.account(n) for n in ('Pilot', 'Scout', 'Medic'))
        code = self.coded(host, 'host', state=POLICY, age=20)['code']
        self.assertRegex(code, r'^[A-HJ-NP-Z2-9]{10}$')
        self.assertEqual(self.coded(stranger, 'poll', code), {'role': 'ended'})
        self.assertEqual(self.coded(guest, 'join', code), {'role': 'pending', 'controller': 'Pilot'})
        waiting = self.coded(host, 'host', state=POLICY, age=20)
        ref = waiting['pending'][0]['ref']
        self.assertEqual((waiting['code'], waiting['pending'][0]['name']), (code, 'Scout'))
        self.coded(guest, 'accept', code, ref, status=400)
        self.coded(host, 'accept', code, ref)
        self.now += 1.5
        self.assertEqual(self.coded(guest, 'poll', code), dict(role='guest', controller='Pilot', state=POLICY, age=1520))
        self.coded(guest, 'poll', code, state=SNOW, age=44, status=400)
        self.coded(host, 'poll', code, state=SNOW, age=MAX_AGE - 5)
        self.now += .25
        self.assertEqual(self.coded(guest, 'poll', code)['age'], MAX_AGE)
        self.coded(host, 'revoke', code, ref)
        self.assertEqual(self.coded(guest, 'poll', code), {'role': 'ended'})
        self.coded(guest, 'join', code)
        fresh = self.coded(host, 'poll', code)['pending'][0]['ref']
        self.assertNotEqual(fresh, ref)
        self.coded(host, 'decline', code, fresh)
        self.assertEqual(self.coded(guest, 'poll', code), {'role': 'ended'})
        self.coded(guest, 'join', code)
        self.coded(host, 'leave', code)
        self.assertEqual(self.coded(guest, 'poll', code), {'role': 'ended'})
        new_room = self.coded(host, 'host', state=SNOW)['code']
        self.now += 30
        self.assertEqual(self.coded(host, 'poll', new_room), {'role': 'ended'})

    def test_rejected_states_clocks_and_extraneous_metadata(self):
        host = self.account('Pilot')
        data = dict(action='roster', lobby=LOBBY, slot=0, target='', state=POLICY, age=5)
        for change in [
                {'slot': True}, {'slot': -1}, {'slot': 32}, {'slot': 64}, {'lobby': 'mp/ffa3'}, {'lobby': '192.0.2.9:29070'},
                {'target': 0}, {'name': 'Someone Else'}, {'account': 'another-account'},
                {'age': -1}, {'age': MAX_AGE + 1}, {'age': True}, {'age': 2.5}, {'age': '7'},
                {'age': 5, 'state': ''}, {'state': []}, {'state': '2' + POLICY[1:]},
                {'state': POLICY + '\n'}, {'state': POLICY.replace('.120.', '.14.')}]:
            with self.subTest(change=change):
                self.weather(host, dict(data, **change), 400)
        self.assertEqual(self.weather(host, data)['role'], 'idle')
        self.assertEqual(self.weather(host, dict(data, slot=31))['role'], 'idle')
        self.coded(host, 'host', state='', status=400)
        self.coded(host, 'host', state=POLICY, age=MAX_AGE + 1, status=400)

    def test_each_consent_reference_can_be_decided_once(self):
        host, guest = self.account('Pilot'), self.account('Scout')
        self.named(host, 0, state=POLICY)
        target = self.named(guest, 1)['peers'][0]['id']
        self.named(guest, 1, 'request', target)
        ref = self.named(host, 0)['incoming'][0]['ref']
        def decide(action):
            body = dict(action=action, lobby=LOBBY, slot=0, target=ref, state='', age=0)
            return self.call('POST', ROUTE, body, token=host)[0]
        with ThreadPoolExecutor(max_workers=2) as threads:
            accept, decline = threads.map(decide, ['accept', 'decline'])
        self.assertEqual(sorted([accept, decline]), [200, 400])
        self.assertEqual(self.named(guest, 1)['role'], 'guest' if accept == 200 else 'idle')


class PolicyTests(unittest.TestCase):
    def test_revision_one_boundaries_width_and_cycle_gap(self):
        maxima = [9, 9, 2147483647, 65535, 100, 100, 359, 100, 100, 100, 100, 100, 60, 3600, 100, 100]
        def wire(fields):
            return '1.' + '.'.join(map(str, fields))
        self.assertTrue(valid_policy(wire(maxima)))
        self.assertTrue(valid_policy(wire(['0000000000'] * 16)))
        for index, maximum in enumerate(maxima):
            with self.subTest(index=index):
                fields = [0] * 16
                fields[index] = maximum
                self.assertTrue(valid_policy(wire(fields)))
                fields[index] += 1
                self.assertFalse(valid_policy(wire(fields)))
        for cycle in range(1, 15):
            fields = maxima.copy()
            fields[13] = cycle
            self.assertFalse(valid_policy(wire(fields)))
        for invalid in [None, [], '2' + POLICY[1:], POLICY + '.0', POLICY + ' ', POLICY.rsplit('.', 1)[0],
                        POLICY.replace('.417.', '.00000000417.'), POLICY.replace('.4.', '.４.'), POLICY + '\0']:
            self.assertFalse(valid_policy(invalid))
