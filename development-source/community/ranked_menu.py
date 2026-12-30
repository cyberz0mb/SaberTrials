"""Upgrade the four ranked screens without replacing unrelated menus or artwork."""
import re


def ranked_navigation(text):
    text = re.sub(r'(menuDef \{ name "st_(?:main_ranked|ranked_(?:duel|teams|servers))"[^\n]*fullscreen 1) popup', r'\1', text)
    if 'ui_stRankRow0' in text or 'name "st_ranked_servers"' not in text:
        return text
    start = text.index('menuDef { name "st_ranked_servers"')
    next_menu = text.find('menuDef', start + 7)
    suffix = text[next_menu:] if next_menu >= 0 else ''
    directory = text[start:next_menu if next_menu >= 0 else None]
    # Keep the existing tabs and Back action. Close the directory when focus leaves.
    directory = directory.replace('onOpen { setfocus servers ; }',
        'onOpen { setcvar ui_stRankOpen 1 ; setcvar ui_stRankAction refresh ; setfocus refresh ; } '
        'onClose { setcvar ui_stRankOpen 0 ; }')
    first = directory.index('itemDef { name offline ')
    last = directory.index('open joinserver ; } }',first) + len('open joinserver ; } }')
    rows = ['itemDef { name status rect 46 148 546 25 type 0 cvar ui_stRankStatus font 2 textscale .8 forecolor .30 .78 1 1 visible 1 decoration }']

    def button(name, label, x, y, w, action, gate=''):
        shown = f'cvarTest {gate} showCvar {{ "1" }} ' if gate else ''
        return (f'itemDef {{ name {name} rect {x} {y} {w} 28 type 1 {label} font 2 textscale .76 '
                f'textalignx 8 textaligny 5 style 1 backcolor .015 .05 .08 .94 border 1 '
                f'bordercolor .30 .78 1 .5 forecolor .86 .94 1 1 visible 1 {shown}'
                f'action {{ setcvar ui_stRankAction {action} ; }} }}')
    for i in range(5):
        rows.append(button(f'host{i}',f'cvar ui_stRankRow{i}',46,184+i*33,546,f'join{i}',f'ui_stRankHas{i}'))
    for name,label,x,gate in [('refresh','Refresh',46,''),('prev','Previous',326,'ui_stRankPrev'),('next','Next',463,'ui_stRankNext')]:
        rows.append(button(name,f'text "{label}"',x,363,129,name,gate))
    directory = directory[:first] + '\n'.join(rows) + directory[last:]
    return text[:start] + directory + suffix


def play_navigation(text):
    if 'name "matchmaking_button"' in text:
        return text
    first=text.index('itemDef { name "joinserver_button"')
    last=text.index('itemDef',first+7)
    entry=(text[first:last].replace('joinserver_button','matchmaking_button')
           .replace('Find a server','Quick Match').replace('open joinserver','open st_quickmatch')
           .replace('20 180 192 32','242 265 192 32'))
    return (text[:last]+entry+text[last:]).replace('close multiplayermenu ; open st_main_ranked',
                                                   'close joinserver ; close multiplayermenu ; open st_main_ranked')


def browser_navigation(text):
    match=re.search(r'itemDef\s*\{\s*name\s+"?quickMatch_button\b',text)
    if match:
        end=match.end()
        depth=1
        while depth:
            char=text[end]
            depth+=(char=='{')-(char=='}')
            end+=1
        text=text[:match.start()]+text[end:]
    return text.replace('{ close st_quickmatch }','{ close st_quickmatch ; open multiplayermenu ; }')


def embedded_navigation(tree):
    folder=tree/'codemp/win32/frontend-resources'
    if not folder.is_dir():
        return
    table=(tree/'codemp/client/full_ui_resources.inc').read_text(encoding='utf8')
    for name,transform in [('main',ranked_navigation),('multiplayer',play_navigation),('joinserver',browser_navigation)]:
        match=re.search(r'\{"ui/jamp/'+name+r'\.menu",(\d+)\}',table)
        if not match:
            raise ValueError('Missing embedded '+name+' menu')
        file=folder/match[1]
        original=file.read_text(encoding='utf8')
        revised=transform(original)
        if revised!=original:
            file.write_text(revised,encoding='utf8',newline='\n')
