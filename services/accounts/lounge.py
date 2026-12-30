"""Admit authenticated players to the lobby linked to the official Discord channel."""
import json
import os
import re
from urllib.parse import urlsplit
from threading import Lock
from urllib.error import HTTPError as DiscordHTTPError, URLError
from urllib.request import Request

from .discord import urlopen
from .http import HTTPError

CHANNEL = '1578843209151291542'
_creation = Lock()


def message_media(db, application, user, message):
    """Resolve one message in the same public lounge available to signed-in players."""
    if not isinstance(message, str) or not re.fullmatch(r'[1-9][0-9]{16,19}', message):
        raise HTTPError(400, 'Invalid message.')
    if not db.execute("SELECT 1 FROM sqlite_master WHERE type='table' AND name='discord_lounges'").fetchone():
        raise HTTPError(403, 'Join the linked lounge first.')
    row = db.execute('SELECT lobby FROM discord_lounges WHERE channel=?', (CHANNEL,)).fetchone()
    lobby = request('GET', '/lobbies/' + row[0]) if row else None
    if (not lobby or lobby.get('application_id') != application or
            (lobby.get('linked_channel') or {}).get('id') != CHANNEL or
            not any(member.get('id') == user for member in lobby.get('members', ()))):
        raise HTTPError(403, 'Join the linked lounge first.')
    record = request('GET', '/channels/' + CHANNEL + '/messages/' + message)
    if not record or record.get('id') != message or record.get('channel_id') != CHANNEL:
        return {'url': ''}
    items = list(record.get('attachments') or ())
    for embed in record.get('embeds') or ():
        items.extend(embed.get(key) or {} for key in ('video', 'image', 'thumbnail'))
    for item in items:
        for key in ('proxy_url', 'url'):
            url = item.get(key)
            if not isinstance(url, str) or len(url) > 2048:
                continue
            try:
                parsed = urlsplit(url)
                host = parsed.hostname or ''
                trusted = host in ('cdn.discordapp.com', 'media.discordapp.net', 'static.klipy.com',
                                   'media.klipy.com', 'media.giphy.com') or re.fullmatch(
                                       r'(?:images-ext-[0-9]+\.discordapp\.net|media[0-9]+\.giphy\.com)', host)
                if (parsed.scheme == 'https' and trusted and not parsed.username and not parsed.password
                        and parsed.port in (None, 443) and parsed.path.lower().endswith(('.gif', '.mp4'))):
                    return {'url': url}
            except ValueError:
                continue
    return {'url': ''}


def request(method, path, body=None):
    token = os.getenv('DISCORD_BOT_TOKEN')
    if not token:
        raise HTTPError(503, 'Discord lounge setup is pending.')
    req = Request('https://discord.com/api/v10' + path, method=method,
                  data=None if body is None else json.dumps(body).encode(),
                  headers={'Authorization': 'Bot ' + token, 'Content-Type': 'application/json',
                           'User-Agent': 'SaberTrials-Lounge/1'})
    try:
        with urlopen(req, timeout=5) as response:
            return json.loads(response.read(1048577))
    except DiscordHTTPError as exc:
        if exc.code == 404 and method == 'GET' and (path.startswith('/lobbies/') or
                                                  path.startswith('/channels/' + CHANNEL + '/messages/')):
            return None
        raise HTTPError(503, 'Discord lounge is temporarily unavailable.') from None
    except (OSError, URLError, ValueError):
        raise HTTPError(503, 'Discord lounge is temporarily unavailable.') from None


def admit(db, application, user):
    if not re.fullmatch(r'[1-9][0-9]{16,19}', user):
        raise HTTPError(403, 'Discord identity required.')
    db.execute('CREATE TABLE IF NOT EXISTS discord_lounges(channel TEXT PRIMARY KEY, lobby TEXT NOT NULL)')
    def current():
        row = db.execute('SELECT lobby FROM discord_lounges WHERE channel=?', (CHANNEL,)).fetchone()
        return request('GET', '/lobbies/' + row[0]) if row else None

    lobby = current()
    owner = False
    if not lobby or not lobby.get('linked_channel'):
        app = request('GET', '/oauth2/applications/@me')
        if app.get('id') != application:
            raise HTTPError(503, 'Discord application configuration needs attention.')
        owner_id = (app.get('team') or {}).get('owner_user_id') or (app.get('owner') or {}).get('id')
        owner = owner_id == user
        if not owner:
            raise HTTPError(409, 'The Saber Trials owner must link the Discord channel.')
        if not lobby:
            with _creation:
                lobby = current()
                if not lobby:
                    lobby = request('POST', '/lobbies', {'idle_timeout_seconds': 604800,
                                    'members': [{'id': user, 'flags': 1}]})
                    db.execute('INSERT OR REPLACE INTO discord_lounges VALUES(?,?)', (CHANNEL, lobby['id']))
    linked = (lobby.get('linked_channel') or {}).get('id')
    if lobby.get('application_id') != application or (linked and linked != CHANNEL):
        raise HTTPError(409, 'The lounge channel configuration needs attention.')
    request('PUT', '/lobbies/' + lobby['id'] + '/members/' + user, {'flags': int(owner)})
    return {'lobby': lobby['id'], 'linked': linked == CHANNEL}
