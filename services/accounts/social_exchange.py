"""Exchange the game's PKCE code at Discord for a signed-in player's messaging session."""
import base64
import re
from urllib.parse import urlencode, urlsplit
from urllib.request import Request


def exchange(provider, expected_user, code, verifier, redirect):
    from .discord import ProviderError
    if (not all(isinstance(value, str) for value in (code, verifier, redirect))
            or not re.fullmatch(r'[A-Za-z0-9._~-]{1,512}', code)
            or not re.fullmatch(r'[A-Za-z0-9._~-]{43,128}', verifier)):
        raise ProviderError('Invalid messaging authorization')
    uri = urlsplit(redirect)
    if (uri.scheme != 'http' or uri.hostname != '127.0.0.1' or uri.username or uri.password
            or uri.path != '/callback' or uri.query or uri.fragment):
        raise ProviderError('Invalid messaging redirect')
    basic = base64.b64encode(f'{provider.client_id}:{provider.client_secret}'.encode()).decode()
    token = provider._json(Request('https://discord.com/api/v10/oauth2/token', data=urlencode({
        'grant_type':'authorization_code', 'code':code, 'code_verifier':verifier, 'redirect_uri':redirect,
    }).encode(), headers={'Authorization':'Basic '+basic,'Content-Type':'application/x-www-form-urlencoded',
                          'User-Agent':'SaberTrialsAccounts/1'}))
    access = token.get('access_token')
    if (not isinstance(access,str) or not re.fullmatch(r'[A-Za-z0-9._~-]{1,2048}',access)
            or str(token.get('token_type','')).lower()!='bearer'
            or not {'identify','sdk.social_layer'} <= set(str(token.get('scope','')).split())):
        raise ProviderError('Discord messaging permission required')
    profile=provider._json(Request('https://discord.com/api/v10/users/@me',
        headers={'Authorization':'Bearer '+access,'User-Agent':'SaberTrialsAccounts/1'}))
    if profile.get('id')!=expected_user or profile.get('bot'):
        raise ProviderError('Use the Discord account linked to this Saber Trials profile')
    # Never return a refresh token to the client or retain tokens in the account database.
    return {'access_token':access}
