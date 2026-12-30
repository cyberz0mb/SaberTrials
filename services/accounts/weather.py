"""Temporary sessions for signed-in players sharing a lobby fingerprint, slot, consent and weather."""
from dataclasses import dataclass, field
import re
import secrets
import threading
import time


MAX_AGE = 2147483647
POLICY_BOUNDS = (9, 9, MAX_AGE, 65535, 100, 100, 359, 100, 100, 100, 100, 100, 60, 3600, 100, 100)
INVITATION_ALPHABET = 'ABCDEFGHJKLMNPQRSTUVWXYZ23456789'
IDLE_SECONDS = 30
PENDING_SECONDS = 90
MAX_PLAYERS = 32  # MAX_CLIENTS in the multiplayer engine


class WeatherError(ValueError):
    pass


def valid_policy(text):
    """Revision 1 follows stwx::decode in development-source/weather/st_weather_state.h."""
    if not isinstance(text, str) or not re.fullmatch(r'1(?:\.[0-9]{1,10}){16}', text):
        return False
    fields = list(map(int, text.split('.')[1:]))
    return (all(value <= maximum for value, maximum in zip(fields, POLICY_BOUNDS))
            and (fields[13] == 0 or fields[13] >= 15))


def valid_reference(value):
    return isinstance(value, str) and re.fullmatch(r'[a-f0-9]{12}', value)


def new_reference(existing):
    ref = secrets.token_hex(6)
    while ref in existing:
        ref = secrets.token_hex(6)
    return ref


def validate_state(state, age):
    if (not isinstance(state, str) or type(age) is not int or not 0 <= age <= MAX_AGE
            or (state and not valid_policy(state)) or (not state and age)):
        raise WeatherError('Invalid weather description')


@dataclass
class Sample:
    state: str
    age: int
    published: float

    def at(self, now):
        return dict(state=self.state, age=min(MAX_AGE, self.age + int((now - self.published) * 1000)))


@dataclass
class Presence:
    player: tuple
    id: str
    name: str
    slot: int
    lobby: str
    seen: float
    weather: Sample | None = None

    def row(self):
        return dict(id=self.id, name=self.name, slot=self.slot)


@dataclass
class Member:
    player: tuple
    name: str
    kind: str
    seen: float
    asked: float
    approved: bool = False


@dataclass
class Room:
    owner: tuple
    name: str
    lobby: str
    seen: float
    weather: Sample | None
    guests: dict = field(default_factory=dict)

    def member_ref(self, player):
        return next((ref for ref, member in self.guests.items() if member.player == player), None)


class WeatherRooms:
    """One process lock covers presence, consent and membership. A restart clears all three."""

    def __init__(self, clock=time.monotonic):
        self.clock = clock
        self.rooms = {}
        self.presences = {}
        self.lock = threading.Lock()

    def _detach(self, player, lobby):
        for key, room in list(self.rooms.items()):
            if room.lobby != lobby:
                continue
            if room.owner == player:
                del self.rooms[key]
            else:
                ref = room.member_ref(player)
                if ref:
                    del room.guests[ref]

    def _expire(self, now):
        for player, presence in list(self.presences.items()):
            if now - presence.seen >= IDLE_SECONDS:
                self._detach(player, presence.lobby)
                del self.presences[player]
        for key, room in list(self.rooms.items()):
            if now - room.seen >= IDLE_SECONDS:
                del self.rooms[key]
                continue
            for ref, member in list(room.guests.items()):
                if (now - member.seen >= IDLE_SECONDS
                        or (not member.approved and now - member.asked >= PENDING_SECONDS)):
                    del room.guests[ref]
            if room.lobby and not room.guests:
                del self.rooms[key]

    def _add_guest(self, room, player, name, kind, seen, now):
        ref = room.member_ref(player)
        if ref:
            return ref
        if len(room.guests) >= 12:
            raise WeatherError('Session is full')
        refs = {ref for current in self.rooms.values() for ref in current.guests}
        ref = new_reference(refs)
        room.guests[ref] = Member(player, name, kind, seen, now)
        return ref

    def exchange(self, player, name, action, code, target, state, age):
        """Original code-based private client protocol."""
        validate_state(state, age)
        if not isinstance(code, str) or (code and (len(code) != 10 or any(c not in INVITATION_ALPHABET for c in code))):
            raise WeatherError('Invalid invitation code')
        if action not in ('host', 'join', 'poll', 'accept', 'decline', 'revoke', 'leave'):
            raise WeatherError('Unknown weather action')
        if action in ('accept', 'decline', 'revoke'):
            if not valid_reference(target):
                raise WeatherError('Invalid request reference')
        elif target != '':
            raise WeatherError('Invalid request reference')
        with self.lock:
            now = self.clock()
            self._expire(now)
            if action == 'host':
                if not state:
                    raise WeatherError('Weather description required')
                code = next((key for key, room in self.rooms.items() if not room.lobby and room.owner == player), '')
                if not code:
                    if len(self.rooms) >= 256:
                        raise WeatherError('Weather sharing is busy')
                    self._detach(player, '')
                    code = ''.join(secrets.choice(INVITATION_ALPHABET) for _ in range(10))
                    while code in self.rooms:
                        code = ''.join(secrets.choice(INVITATION_ALPHABET) for _ in range(10))
                    self.rooms[code] = Room(player, name, '', now, None)
            room = self.rooms.get(code)
            if not room or room.lobby:
                return {'role': 'ended'}
            owner = room.owner == player
            if not owner and state:
                raise WeatherError('Only the controller can publish weather')
            ref = room.member_ref(player)
            if action == 'join':
                if owner:
                    raise WeatherError('You control this session')
                if not ref:
                    if len(room.guests) >= 12:
                        raise WeatherError('Session is full')
                    self._detach(player, '')
                    ref = self._add_guest(room, player, name, 'request', now, now)
            elif action in ('accept', 'decline', 'revoke'):
                member = room.guests.get(target)
                if not owner or not member or member.approved != (action == 'revoke'):
                    raise WeatherError('No matching participant')
                if action == 'accept':
                    member.approved = True
                else:
                    del room.guests[target]
            elif action == 'leave':
                if owner:
                    del self.rooms[code]
                elif ref:
                    del room.guests[ref]
                return {'role': 'ended'}
            if owner:
                room.seen = now
                if state:
                    room.weather = Sample(state, age, now)
                pending, following = [], []
                for ref, member in room.guests.items():
                    (following if member.approved else pending).append(dict(ref=ref, name=member.name))
                return dict(role='host', code=code, pending=pending, following=following, members=len(following))
            if not ref:
                return {'role': 'ended'}
            member = room.guests[ref]
            member.seen = now
            if not member.approved:
                return dict(role='pending', controller=room.name)
            return dict(role='guest', controller=room.name, **room.weather.at(now))

    def _visible(self, presence):
        # On an unmodified game server, the client reports its slot. Ambiguous slot
        # claims cannot be selected. Account names always come from the login service.
        by_slot = {}
        for peer in self.presences.values():
            if peer.lobby == presence.lobby:
                by_slot[peer.slot] = peer if peer.slot not in by_slot else None
        if by_slot.get(presence.slot) is not presence:
            return []
        return [peer for slot, peer in sorted(by_slot.items())
                if peer and peer.player[0] != presence.player[0]]

    def _compatible(self, controller, follower):
        for room in self.rooms.values():
            if room.lobby != controller.lobby:
                continue
            for member in room.guests.values():
                if member.approved and (member.player == controller.player or room.owner == follower.player or
                                        (member.player == follower.player and room.owner != controller.player)):
                    raise WeatherError('Leave the current weather session first')

    def _propose(self, caller, action, target, now):
        peer = next((p for p in self._visible(caller) if p.id == target), None)
        if not peer:
            raise WeatherError('Player is unavailable in this lobby')
        controller, follower = (peer, caller) if action == 'request' else (caller, peer)
        if action == 'invite' and not controller.weather:
            raise WeatherError('Weather description required')
        self._compatible(controller, follower)
        room = self.rooms.get(controller.id)
        if not room:
            if len(self.rooms) >= 256:
                raise WeatherError('Weather sharing is busy')
            room = Room(controller.player, controller.name, controller.lobby, controller.seen, controller.weather)
            self.rooms[controller.id] = room
        self._add_guest(room, follower.player, follower.name, action, follower.seen, now)

    def _decide(self, caller, action, target):
        for room in self.rooms.values():
            member = room.guests.get(target)
            if room.lobby == caller.lobby and member:
                break
        else:
            raise WeatherError('No matching invitation')
        if action == 'revoke':
            if room.owner != caller.player or not member.approved:
                raise WeatherError('No matching participant')
            del room.guests[target]
            return
        recipient = room.owner if member.kind == 'request' else member.player
        if recipient != caller.player or member.approved:
            raise WeatherError('No pending invitation')
        if action == 'decline':
            del room.guests[target]
            return
        controller, follower = self.presences[room.owner], self.presences[member.player]
        if not room.weather or not any(p is follower for p in self._visible(controller)):
            raise WeatherError('Player or weather is unavailable')
        self._compatible(controller, follower)
        member.approved = True
        # These players have agreed which way the weather flows. Incompatible,
        # unanswered proposals must acquire fresh consent if they ask again.
        for key, other in list(self.rooms.items()):
            if other is room or other.lobby != room.lobby:
                continue
            if other.owner == follower.player:
                del self.rooms[key]
            else:
                for ref, pending in list(other.guests.items()):
                    if pending.player in (follower.player, controller.player):
                        del other.guests[ref]

    def _view(self, presence, now):
        visible = {p.player: p for p in self._visible(presence)}
        result = dict(role='idle', peers=[p.row() for p in visible.values()], incoming=[], following=[])
        owned = self.rooms.get(presence.id)
        if owned and owned.guests:
            for ref, member in owned.guests.items():
                if member.player not in visible:
                    continue
                peer = visible[member.player].row()
                if member.approved:
                    result['role'] = 'host'
                    result['following'].append(dict(peer, ref=ref))
                elif member.kind == 'request':
                    result['incoming'].append(dict(peer, ref=ref, kind='request'))
                else:
                    result['role'] = 'host'
        for room in self.rooms.values():
            if room.lobby != presence.lobby or room.owner not in visible:
                continue
            ref = room.member_ref(presence.player)
            if not ref:
                continue
            member = room.guests[ref]
            if member.approved:
                result.update(role='guest', controller=room.name, controller_id=self.presences[room.owner].id,
                              **room.weather.at(now))
            elif member.kind == 'invite':
                result['incoming'].append(dict(self.presences[room.owner].row(), ref=ref, kind='invite'))
            elif result['role'] == 'idle':
                result.update(role='pending', controller=room.name, controller_id=self.presences[room.owner].id)
        return result

    def named(self, player, name, action, lobby, slot, target, state, age):
        validate_state(state, age)
        if not isinstance(lobby, str) or not re.fullmatch(r'[a-f0-9]{64}', lobby):
            raise WeatherError('Invalid lobby fingerprint')
        if type(slot) is not int or not 0 <= slot < MAX_PLAYERS:
            raise WeatherError('Invalid player slot')
        if action in ('roster', 'hide', 'leave'):
            if target != '':
                raise WeatherError('Unexpected target')
        elif action in ('request', 'invite', 'accept', 'decline', 'revoke'):
            if not valid_reference(target):
                raise WeatherError('Invalid target')
        else:
            raise WeatherError('Unknown weather action')
        ended = dict(role='ended', peers=[], incoming=[], following=[])
        with self.lock:
            now = self.clock()
            self._expire(now)
            presence = self.presences.get(player)
            same = presence and presence.lobby == lobby and presence.slot == slot
            if not same and action != 'roster':
                if action in ('hide', 'leave'):
                    return ended
                raise WeatherError('Enable weather sharing in this lobby first')
            if not same:
                count = sum(peer.lobby == lobby for peer in self.presences.values() if peer is not presence)
                if (not presence and len(self.presences) >= 1024) or count >= MAX_PLAYERS:
                    raise WeatherError('Weather sharing is busy')
                if presence:
                    self._detach(player, presence.lobby)
                ref = new_reference({p.id for p in self.presences.values()})
                presence = Presence(player, ref, name, slot, lobby, now)
                self.presences[player] = presence
            if action in ('leave', 'hide'):
                self._detach(player, lobby)
                if action == 'hide':
                    del self.presences[player]
                    return ended
            presence.seen = now
            if state:
                presence.weather = Sample(state, age, now)
            for room in self.rooms.values():
                if room.lobby != lobby:
                    continue
                if room.owner == player:
                    room.seen, room.weather = now, presence.weather
                ref = room.member_ref(player)
                if ref:
                    room.guests[ref].seen = now
            if action in ('request', 'invite'):
                self._propose(presence, action, target, now)
            elif action in ('accept', 'decline', 'revoke'):
                self._decide(presence, action, target)
            return self._view(presence, now)
