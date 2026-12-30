"""Exercise the WSGI app and real DB; only Discord's external API is replaced."""
import importlib.util
import io
import inspect
import json
import re
import tempfile
import unittest
from pathlib import Path
from urllib.parse import parse_qs, urlencode, urlsplit
from services.accounts.store import AccountStore


class DiscordFixture:
    def authorization_url(self, state):
        return 'https://discord.com/oauth2/authorize?' + urlencode({'state': state})

    def identity(self, code):
        if code != 'valid-code':
            raise ValueError('Provider rejected credential SECRET-DO-NOT-ECHO')
        return '123456789012345678'


class AccountHTTPTests(unittest.TestCase):
    def setUp(self):
        self.assertIsNotNone(importlib.util.find_spec('services.accounts.http'), 'HTTP login application must exist')
        from services.accounts.http import AccountApplication
        self.temp = tempfile.TemporaryDirectory(prefix='st-http-')
        self.addCleanup(self.temp.cleanup)
        self.path = Path(self.temp.name) / 'accounts.sqlite'
        self.now = 1000
        self.app = AccountApplication(self.path, 'https://login.example.test', DiscordFixture(), clock=lambda: self.now)

    def request(self, method, path, data=None, *, cookie='', auth='', origin=None, raw=None, content_type=None, host='login.example.test', real_ip=None):
        parsed = urlsplit(path)
        if raw is None:
            raw = json.dumps(data or {}).encode() if method == 'POST' else b''
        env = {'REQUEST_METHOD': method, 'PATH_INFO': parsed.path, 'QUERY_STRING': parsed.query,
               'CONTENT_LENGTH': str(len(raw)), 'CONTENT_TYPE': content_type or 'application/json',
               'wsgi.input': io.BytesIO(raw), 'wsgi.url_scheme': 'https',
               'HTTP_HOST': host, 'REMOTE_ADDR': '127.0.0.1',
               'HTTP_COOKIE': cookie, 'HTTP_AUTHORIZATION': 'Bearer ' + auth if auth else ''}
        if origin is not None:
            env['HTTP_ORIGIN'] = origin
        if real_ip is not None:
            env['HTTP_X_REAL_IP'] = real_ip
        result = {}
        def start(status, headers):
            result['status'] = int(status.split()[0])
            result['headers'] = dict(headers)
        result['body'] = b''.join(self.app(env, start)).decode()
        return result

    def begin(self):
        r = self.request('POST', '/v1/login/start')
        self.assertEqual(r['status'], 200)
        return json.loads(r['body'])

    def browser(self, link):
        r = self.request('GET', link['browser_url'])
        self.assertEqual(r['status'], 303)
        cookie = r['headers']['Set-Cookie']
        for flag in ['HttpOnly', 'Secure', 'SameSite=Lax', 'Path=/']:
            self.assertIn(flag, cookie)
        state = parse_qs(urlsplit(r['headers']['Location']).query)['state'][0]
        return cookie.split(';')[0], state

    def callback(self, cookie, state, code='valid-code'):
        return self.request('GET', '/oauth/callback?' + urlencode({'state': state, 'code': code, 'iss': 'https://discord.com'}), cookie=cookie)

    def sign_in(self):
        link = self.begin()
        cookie, state = self.browser(link)
        r = self.callback(cookie, state)
        self.assertEqual(r['status'], 200)
        csrf = re.search(r'name="csrf" value="([A-Za-z0-9_-]+)"', r['body']).group(1)
        r = self.request('POST', '/confirm', cookie=cookie, origin='https://login.example.test',
                         raw=urlencode({'csrf': csrf, 'name': 'Jawa'}).encode(),
                         content_type='application/x-www-form-urlencoded')
        self.assertEqual(r['status'], 200)
        r = self.request('POST', '/v1/login/poll', {'request_id': link['request_id'], 'poll_token': link['poll_token']})
        self.assertEqual(r['status'], 200)
        return json.loads(r['body'])

    def test_browser_sign_in_then_bearer_profile_and_logout(self):
        login = self.sign_in()
        r = self.request('GET', '/v1/me', auth=login['session_token'])
        self.assertEqual(r['status'], 200)
        self.assertEqual(json.loads(r['body'])['name'], 'Jawa')
        self.assertNotIn('123456789012345678', r['body'])
        self.assertEqual(r['headers']['Cache-Control'], 'no-store')
        self.assertEqual(r['headers']['Referrer-Policy'], 'no-referrer')
        self.assertEqual(self.request('POST', '/v1/logout', auth=login['session_token'])['status'], 200)
        self.assertEqual(self.request('GET', '/v1/me', auth=login['session_token'])['status'], 403)

    def test_ranked_directory_only_lists_recent_enrolled_hosts_with_addresses(self):
        from contextlib import closing
        with closing(AccountStore(self.path, clock=lambda: self.now)) as store:
            token = store.enroll_server('arena', 'Arena')
            store.set_server_endpoint('arena', '192.0.2.7:29070')
            duel = store.enroll_server('duel', 'Duel Hall')
            store.set_server_endpoint('duel', '192.0.2.8:29070')
            no_address = store.enroll_server('private', 'Private')
        path = '/v1/ranked/heartbeat'
        body = {'route':'tffa','map':'mp/ffa3','players':3,'capacity':8}
        directory = lambda: json.loads(self.request('GET','/v1/ranked/servers')['body'])['servers']
        self.assertEqual(directory(), [])
        self.assertEqual(self.request('POST', path, body, auth='bad')['status'],403)
        self.assertEqual(self.request('POST', path, dict(body,route='ffa'), auth=token)['status'],400)
        self.assertEqual(self.request('POST', path, body, auth=token)['status'],200)
        self.assertEqual(self.request('POST', path, dict(body, route='duel'), auth=duel)['status'], 200)
        self.assertEqual(self.request('POST', path, body, auth=no_address)['status'], 200)
        self.assertEqual([(s['route'], s['endpoint']) for s in directory()],
                         [('tffa', '192.0.2.7:29070'), ('duel', '192.0.2.8:29070')])
        self.now += 91
        self.assertEqual(directory(), [])

    def test_lounge_owner_links_once_and_only_the_official_channel_allows_members(self):
        from unittest.mock import patch
        from services.accounts import lounge
        user = '123456789012345678'
        app = '1562891535312355419'
        room = {'id':'1580000000000000001','application_id':app}
        calls = []
        def discord(method, path, body=None):
            calls.append((method,path,body))
            return {'id':app,'owner':{'id':user}} if path=='/oauth2/applications/@me' else room
        self.app.provider.client_id = app
        login = self.sign_in()
        post = lambda: self.request('POST','/v1/social/lounge',{},auth=login['session_token'])
        self.assertEqual(self.request('POST','/v1/social/lounge',{})['status'],403)
        with patch.dict('os.environ', {'DISCORD_BOT_TOKEN':''}):
            self.assertEqual(post()['status'],503)
        with patch.object(lounge,'request',return_value={'id':app,'owner':{'id':'999'}}) as remote:
            self.assertEqual(post()['status'],409)
            self.assertTrue(all(call.args[0]=='GET' for call in remote.call_args_list))
        with patch.object(lounge,'request',side_effect=discord):
            self.assertFalse(json.loads(post()['body'])['linked'])
            self.assertEqual(calls[-1][-1],{'flags':1})
            room['linked_channel']={'id':'123'}
            self.assertEqual(post()['status'],409)
            room['linked_channel']={'id':lounge.CHANNEL}
            self.assertTrue(json.loads(post()['body'])['linked'])
            self.assertEqual(calls[-1][-1],{'flags':0})
            self.assertEqual(sum(m=='POST' for m,p,b in calls),1)

    def test_lounge_media_is_scoped_to_current_member_and_linked_channel(self):
        from contextlib import closing
        from unittest.mock import patch
        from services.accounts import lounge
        login = self.sign_in()
        message = '1580000000000000002'
        self.app.provider.client_id = '1562891535312355419'
        room = {'id': '1580000000000000001', 'application_id': self.app.provider.client_id,
                'linked_channel': {'id': lounge.CHANNEL}, 'members': [{'id': '123456789012345678'}]}
        gif = 'https://media.klipy.com/example.mp4'
        record = {'id': message, 'channel_id': lounge.CHANNEL, 'embeds': [{'video': {'url': gif}}]}
        def post(auth=login['session_token']):
            return self.request('POST', '/v1/social/lounge/media', {'message': message}, auth=auth)
        self.assertEqual(post('invalid')['status'], 403)
        with closing(AccountStore(self.path, clock=lambda: self.now)) as store:
            store.db.execute('CREATE TABLE discord_lounges(channel TEXT PRIMARY KEY, lobby TEXT NOT NULL)')
            store.db.execute('INSERT INTO discord_lounges VALUES(?,?)', (lounge.CHANNEL, room['id']))
            store.db.commit()
        def discord(method, path):
            self.assertEqual(method, 'GET')
            if path == '/lobbies/' + room['id']:
                return room
            self.assertEqual(path, '/channels/' + lounge.CHANNEL + '/messages/' + message)
            return record
        with patch.object(lounge, 'request', side_effect=discord):
            self.assertEqual(json.loads(post()['body']), {'url': gif})
            record['embeds'][0]['video']['url'] = 'https://media.klipy.com.example.org/file.gif'
            self.assertEqual(json.loads(post()['body']), {'url': ''})
            room['members'].clear()
            self.assertEqual(post()['status'], 403)

    def test_no_auth_secrets_in_browser_url(self):
        link = self.begin()
        self.assertNotIn(link['poll_token'], link['browser_url'])
        self.assertNotIn('session_token', link)
        r = self.request('GET', '/v1/me?token=' + link['poll_token'])
        self.assertEqual(r['status'], 403)

    def test_social_exchange_requires_linked_identity_and_communications_scope(self):
        from unittest.mock import patch
        from services.accounts.discord import DiscordProvider
        params = {'code': 'sample-code', 'verifier': 'x' * 43, 'redirect': 'http://127.0.0.1/callback'}
        path = '/v1/social/exchange'
        session = self.sign_in()['session_token']
        provider = DiscordProvider('123456789012345678', 'test-only', '')
        self.app.provider = provider
        token = {'access_token': 'sample-token', 'refresh_token': 'never-return-this', 'token_type': 'Bearer',
                 'scope': 'openid identify sdk.social_layer'}
        user = {'id': '123456789012345678'}
        with patch.object(provider, '_json') as api:
            self.assertEqual(self.request('POST', path, params)['status'], 403)
            self.assertEqual(self.request('POST', path, dict(params,redirect='https://elsewhere.example/callback'), auth=session)['status'], 403)
            api.assert_not_called()
            api.side_effect = [token, user]
            result = self.request('POST', path, params, auth=session)
            self.assertEqual(result['status'], 200)
            self.assertEqual(result['headers']['Cache-Control'], 'no-store')
            self.assertEqual(json.loads(result['body']), {'access_token':'sample-token'})
            api.side_effect = [token, {'id': '999999999999999999'}]
            self.assertEqual(self.request('POST', path, params, auth=session)['status'], 403)
            api.side_effect = [dict(token,scope='identify')]
            self.assertEqual(self.request('POST', path, params, auth=session)['status'], 403)

    def test_callback_wrong_browser_replay_and_provider_failure_fail_closed(self):
        link = self.begin()
        cookie, state = self.browser(link)
        self.assertEqual(self.callback('', state)['status'], 403)
        self.assertEqual(self.callback(cookie, 'x' * 43)['status'], 403)
        r = self.callback(cookie, state, code='bad-code')
        self.assertEqual(r['status'], 502)
        self.assertNotIn('SECRET-DO-NOT-ECHO', r['body'])
        self.assertEqual(self.callback(cookie, state)['status'], 403)
        r = self.request('POST', '/v1/login/poll', {'request_id': link['request_id'], 'poll_token': link['poll_token']})
        self.assertEqual(json.loads(r['body']), {'status': 'pending'})

    def test_confirmation_blocks_cross_site_posts(self):
        link = self.begin()
        cookie, state = self.browser(link)
        r = self.callback(cookie, state)
        csrf = re.search(r'name="csrf" value="([A-Za-z0-9_-]+)"', r['body']).group(1)
        for origin in ('https://evil.test', 'null', None):
            with self.subTest(origin=origin):
                r = self.request('POST', '/confirm', cookie=cookie, origin=origin,
                                 raw=urlencode({'csrf': csrf, 'name': 'Jawa'}).encode(),
                                 content_type='application/x-www-form-urlencoded')
                self.assertEqual(r['status'], 403)

    def test_confirmation_page_preserves_form_origin_without_referring_oauth_code(self):
        link = self.begin()
        cookie, state = self.browser(link)
        r = self.callback(cookie, state)
        self.assertEqual(r['status'], 200)
        # A no-referrer document makes a browser's navigation POST send Origin:
        # null (Fetch standard). strict-origin retains Origin without sharing
        # the callback path/query, including the OAuth authorization code.
        self.assertEqual(r['headers']['Referrer-Policy'], 'strict-origin')
        csrf = re.search(r'name="csrf" value="([A-Za-z0-9_-]+)"', r['body']).group(1)
        r = self.request('POST', '/confirm', cookie=cookie, origin='https://login.example.test',
                         raw=urlencode({'csrf': csrf, 'name': 'Jawa'}).encode(),
                         content_type='application/x-www-form-urlencoded')
        self.assertEqual(r['status'], 200)
        self.assertIn('You’re signed in', r['body'])
        self.assertEqual(r['headers']['Referrer-Policy'], 'no-referrer')

    def test_http_connection_handshake_does_not_give_game_server_player_session(self):
        login = self.sign_in()
        store = AccountStore(self.path, clock=lambda: self.now)
        try:
            key = store.enroll_server('temple', 'Temple')
        finally:
            store.close()
        r = self.request('POST', '/v1/server/challenge', {'instance': 'boot-1', 'slot': 2, 'generation': 'a' * 32}, auth=key)
        self.assertEqual(r['status'], 200)
        challenge = json.loads(r['body'])['challenge']
        r = self.request('POST', '/v1/connection/authorize', {'challenge': challenge}, auth=login['session_token'])
        self.assertEqual(r['status'], 200)
        r = self.request('POST', '/v1/server/redeem', {'challenge': challenge, 'instance': 'boot-1', 'slot': 2, 'generation': 'a' * 32}, auth=key)
        self.assertEqual(r['status'], 200)
        lease = json.loads(r['body'])
        self.assertEqual(lease['profile']['account'], login['profile']['account'])
        self.assertNotIn(login['session_token'], r['body'])
        r = self.request('POST', '/v1/server/renew', {'lease_token': lease['lease_token']}, auth=key)
        self.assertEqual(r['status'], 200)

    def test_completed_format_points_require_server_and_verified_lease(self):
        login = self.sign_in()
        store = AccountStore(self.path, clock=lambda: self.now)
        try:
            key = store.enroll_server('temple', 'Temple')
            other_key = store.enroll_server('academy', 'Academy')
            binding = dict(instance='host-1', slot=4, generation='a' * 32)
            challenge = store.challenge(key, **binding)['challenge']
            store.authorize_connection(login['session_token'], challenge)
            lease = store.redeem(key, challenge, **binding)['lease_token']
        finally:
            store.close()
        route = '/v1/server/format-result'
        event = dict(event='b' * 32, mode='pug', participants=[dict(lease=lease, won=True)])
        for invalid in ('', other_key, login['session_token']):
            self.assertEqual(self.request('POST', route, event, auth=invalid)['status'], 403)
        for partial in ([], [dict(lease='guest', won=False)]):
            self.assertEqual(self.request('POST', route, dict(event, participants=partial), auth=key)['status'], 403)
        for _ in range(2):
            self.assertEqual(self.request('POST', route, event, auth=key)['status'], 200)
        event['participants'][0]['won'] = False
        self.assertEqual(self.request('POST', route, event, auth=key)['status'], 403)
        event.update(event='c' * 32, mode='ladder')
        self.assertEqual(self.request('POST', route, event, auth=key)['status'], 200)
        self.now += 61
        self.assertEqual(self.request('POST', route, event, auth=key)['status'], 200)
        self.assertEqual(self.request('POST', route, dict(event, event='d'*32), auth=key)['status'], 403)
        me = self.request('GET', '/v1/me', auth=login['session_token'])
        self.assertEqual(json.loads(me['body'])['format_points'], 3)

    def test_v2_connection_checks_observed_address_nonce_and_slot(self):
        login = self.sign_in()
        store = AccountStore(self.path, clock=lambda: self.now)
        try:
            key = store.enroll_server('temple', 'Temple')
            store.set_server_endpoint('temple', '192.0.2.10:29070')
        finally:
            store.close()
        data = {'instance': 'boot-1', 'slot': 2, 'generation': 'a' * 32, 'client_nonce': 'b' * 32}
        r = self.request('POST', '/v2/server/challenge', data, auth=key)
        self.assertEqual(r['status'], 200)
        challenge = json.loads(r['body'])['challenge']
        auth = {'challenge': challenge, 'endpoint': '192.0.2.10:29070', 'client_nonce': 'b' * 32, 'slot': 2}
        for bad in [dict(auth, endpoint='192.0.2.11:29070'), dict(auth, client_nonce=None),
                    dict(auth, slot=True), {'challenge': challenge}]:
            self.assertIn(self.request('POST', '/v2/connection/authorize', bad, auth=login['session_token'])['status'], (400, 403))
        self.assertEqual(self.request('POST', '/v2/connection/authorize', auth, auth=login['session_token'])['status'], 200)

    def test_malformed_oversized_and_unknown_payloads_are_rejected(self):
        for raw in [b'null', b'[]', b'{', b'{"unexpected":"data"}', b'x' * 20000,
                    b'{"a":1,"a":2}']:
            with self.subTest(raw=raw[:30]):
                self.assertIn(self.request('POST', '/v1/login/start', raw=raw)['status'], (400, 413))
        self.assertEqual(self.request('POST', '/v1/login/start', content_type='text/plain')['status'], 415)
        self.assertEqual(self.request('POST', '/v1/operator/enroll-server')['status'], 404)

    def test_login_creation_rate_limited_and_recovers(self):
        statuses = [self.request('POST', '/v1/login/start')['status'] for _ in range(25)]
        self.assertIn(429, statuses)
        self.now += 61
        self.assertEqual(self.request('POST', '/v1/login/start')['status'], 200)

    def edge_app(self):
        from services.accounts.http import AccountApplication
        self.app = AccountApplication(self.path, 'https://login.example.test', DiscordFixture(),
                                      clock=lambda: self.now, railway_edge=True)

    def test_refused_client_cannot_exhaust_shared_login_quota(self):
        self.edge_app()
        statuses = [self.request('POST', '/v1/login/start', real_ip='192.0.2.1')['status'] for _ in range(200)]
        self.assertEqual(statuses.count(200), 10)
        self.assertEqual(self.request('POST', '/v1/login/start', real_ip='192.0.2.2')['status'], 200)

    def test_refused_client_cannot_exhaust_shared_request_quota(self):
        self.edge_app()
        for _ in range(6100):
            refused = self.request('GET', '/', real_ip='192.0.2.1')['status']
        self.assertEqual(refused, 429)
        self.assertEqual(self.request('GET', '/', real_ip='192.0.2.2')['status'], 200)

    def test_shared_login_quota_still_applies_to_distinct_clients(self):
        self.edge_app()
        statuses = [self.request('POST', '/v1/login/start', real_ip=f'192.0.2.{i}')['status'] for i in range(1, 122)]
        self.assertEqual(statuses.count(200), 120)
        self.assertEqual(statuses[-1], 429)

    def test_ipv6_clients_are_limited_by_network(self):
        self.edge_app()
        statuses = [self.request('POST', '/v1/login/start', real_ip=f'2001:db8::{i:x}')['status'] for i in range(1, 20)]
        self.assertEqual(statuses.count(200), 10)
        self.assertEqual(self.request('POST', '/v1/login/start', real_ip='2001:db8:0:1::1')['status'], 200)
        mapped = [self.request('POST', '/v1/login/start', real_ip=f'::ffff:192.0.2.{i}')['status'] for i in range(1, 20)]
        self.assertEqual(set(mapped), {200}, 'IPv4-mapped addresses are separate clients')

    def test_spoofed_host_is_rejected_and_health_has_no_secrets(self):
        self.assertEqual(self.request('POST', '/v1/login/start', host='evil.test')['status'], 400)
        r = self.request('GET', '/healthz')
        self.assertEqual(r['status'], 200)
        self.assertEqual(json.loads(r['body']), {'status': 'ok'})
        from services.accounts.http import AccountApplication
        for url in ['http://login.example.test', 'https://name:password@example.test', 'https://example.test/path']:
            with self.subTest(url=url), self.assertRaises(ValueError):
                AccountApplication(self.path, url, DiscordFixture())

    def test_form_invalid_utf8_is_a_client_error(self):
        link = self.begin()
        cookie, state = self.browser(link)
        self.callback(cookie, state)
        r = self.request('POST', '/confirm', cookie=cookie, origin='https://login.example.test',
                         raw=b'csrf=\xff', content_type='application/x-www-form-urlencoded')
        self.assertEqual(r['status'], 400)

    def test_edge_ip_is_only_used_when_railway_ingress_is_explicitly_enabled(self):
        from services.accounts.http import AccountApplication
        self.assertIn('railway_edge', inspect.signature(AccountApplication).parameters)
        statuses = [self.request('POST', '/v1/login/start', real_ip=f'192.0.2.{i}')['status'] for i in range(1, 20)]
        self.assertIn(429, statuses, 'Untrusted headers must not bypass the default limiter')
        self.app = AccountApplication(self.path, 'https://login.example.test', DiscordFixture(),
                                      clock=lambda: self.now, railway_edge=True)
        statuses = [self.request('POST', '/v1/login/start', real_ip=f'192.0.2.{i}')['status'] for i in range(1, 20)]
        self.assertEqual(set(statuses), {200}, 'Distinct edge-verified users should not share one proxy quota')
        self.assertEqual(self.request('POST', '/v1/login/start', real_ip='invalid')['status'], 400)


class DiscordProviderTests(unittest.TestCase):
    def test_authorization_uses_identify_and_fixed_callback(self):
        self.assertIsNotNone(importlib.util.find_spec('services.accounts.discord'), 'Discord provider must exist')
        from services.accounts.discord import DiscordProvider
        provider = DiscordProvider('1562891535312355419', 'test-secret', 'https://login.example.test/oauth/callback')
        url = urlsplit(provider.authorization_url('x' * 43))
        self.assertEqual(url.netloc, 'discord.com')
        q = parse_qs(url.query)
        self.assertEqual(q['scope'], ['identify'])
        self.assertEqual(q['response_type'], ['code'])
        self.assertEqual(q['redirect_uri'], ['https://login.example.test/oauth/callback'])
        self.assertNotIn('test-secret', url.geturl())

    def test_identity_requires_discord_user_not_a_bot(self):
        self.assertIsNotNone(importlib.util.find_spec('services.accounts.discord'), 'Discord provider must exist')
        from services.accounts.discord import DiscordProvider, ProviderError
        from unittest.mock import patch
        # The network boundary is external. Real provider builds and validates requests/responses.
        class Response(io.BytesIO):
            def __enter__(self): return self
            def __exit__(self, *args): self.close()
        def response(value): return Response(json.dumps(value).encode())
        provider = DiscordProvider('1562891535312355419', 'test-secret', 'https://login.example.test/oauth/callback')
        for user, valid in [({'id': '123456789012345678', 'username': 'jawa', 'discriminator': '0', 'avatar': None}, True),
                            ({'id': '123456789012345678', 'bot': True}, False), ({'id': 123}, False)]:
            responses = [response({'access_token': 'discord-test-token', 'token_type': 'Bearer', 'scope': 'identify', 'expires_in': 604800, 'refresh_token': 'refresh'}), response(user)]
            with self.subTest(user=user), patch('services.accounts.discord.urlopen', side_effect=responses) as network:
                if valid:
                    self.assertEqual(provider.identity('code'), '123456789012345678')
                    token_request = network.call_args_list[0].args[0]
                    self.assertEqual(token_request.full_url, 'https://discord.com/api/v10/oauth2/token')
                    self.assertEqual(parse_qs(token_request.data.decode())['grant_type'], ['authorization_code'])
                    self.assertEqual(network.call_args_list[1].args[0].get_header('Authorization'), 'Bearer discord-test-token')
                else:
                    with self.assertRaises(ProviderError): provider.identity('code')
