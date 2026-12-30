"""Stage live appearance, the centered match clock, and staff movement toggles."""
from pathlib import Path
import shutil
import re
from staff_match import ROOT, edit

STAFF = ROOT / 'development-source/staff/codemp/staff'
CGAME = ROOT / 'development-source/client-game/codemp/cgame'


def replace(s, old, new):
    if s.count(old) != 1:
        raise ValueError('Expected one occurrence of '+repr(old[:110]))
    return s.replace(old, new, 1)


def header(s):
    if 'ST_CMD_GHOST_TOGGLE' in s:
        return s
    s, count = re.subn(r'(ST_CMD_RESOLVE_AIM(?:, ST_CMD_TOURNAMENT(?:, ST_CMD_MATCH)?)?)\s*\n};',
                  r'\1,\n ST_CMD_FREEZE_TOGGLE = 19, ST_CMD_GHOST_TOGGLE\n};', s, count=1)
    if count != 1:
        raise ValueError('Missing staff command enumeration')
    return s


def staff_engine(tree):
    edit(tree/'staff/st_staff_game_api.h', header)
    def protocol(s):
        if 'r.command>ST_CMD_GHOST_TOGGLE' in s:
            return s
        return replace(s,'r.command>ST_CMD_MATCH','r.command>ST_CMD_GHOST_TOGGLE')
    edit(tree/'staff/st_staff_protocol.cpp', protocol)
    def audit(s):
        if 'case ST_CMD_GHOST_TOGGLE:' in s:
            return s
        return replace(s,' case ST_CMD_FREEZE:name=', ''' case ST_CMD_FREEZE_TOGGLE:name="toggle aimed freeze";break;
 case ST_CMD_GHOST_TOGGLE:name="toggle ghost";break;
 case ST_CMD_FREEZE:name=''')
    edit(tree/'server/sv_staff.cpp', audit)


def staff_client(s):
    if 'r.command=ST_CMD_FREEZE_TOGGLE' in s:
        return s
    s = replace(s,' else if(argc==1&&(command=="freeze"||command=="unfreeze")){',''' else if(argc==1&&command=="freeze")r.command=ST_CMD_FREEZE_TOGGLE;
 else if(argc==1&&command=="ghost")r.command=ST_CMD_GHOST_TOGGLE;
 else if(argc==1&&command=="unfreeze"){''')
    s = replace(s,'resolveCommand=command=="freeze"?ST_CMD_FREEZE:ST_CMD_UNFREEZE;', 'resolveCommand=ST_CMD_UNFREEZE;')
    return s.replace('freeze/unfreeze [name|#ID] (no target = aim), summon <name|#ID>, ghost on/off',
                     'freeze (toggle aimed player), freeze/unfreeze [name|#ID], summon <name|#ID>, ghost (toggle aimed player or yourself), ghost on/off (self)')


def catalog(s):
    if '{"Ghost","ghost","Server Management"' in s:
        return s
    start = s.index('{"Freeze","freeze","Server Management"')
    end = s.index('{"Tournament status"', start)
    return s[:start]+'''{"Freeze","freeze","Server Management","Aim at a player to freeze or unfreeze them.",1},
 {"Ghost","ghost","Server Management","Toggle ghost for the player under your crosshair, or yourself when aiming away.",1},'''+s[end:]


def game_staff(s):
    if '#include "../staff/st_staff_toggle.inc"' in s:
        return s
    s = replace(s,'ResolveAim(gentity_t* actor,STTargetRef* out)', 'ResolveAim(gentity_t* actor,STTargetRef* out,qboolean includeGhosts)')
    s = replace(s,'||states[i].mode==2)continue;', '||(!includeGhosts && states[i].mode==2))continue;')
    s = replace(s,'if(found<0||!engine->GenerationForClient(found,out->generation))return 0;',
                'if(found<0)return 0;\n if(!engine->GenerationForClient(found,out->generation))return -1;')
    s = replace(s,'if(!ResolveAim(actor,&aimed))','if(ResolveAim(actor,&aimed,qfalse)<=0)')
    a = s.index('  gentity_t* subject=target?target:actor;')
    b = s.index('\n }',a)
    s = s[:a]+'''  if(!BeginStaffMovement(target?target:actor,actor,action,target?1:2,result))return 1;'''+s[b:]
    s = replace(s,'gentity_t* target=NULL;staffState_t* state;', 'gentity_t* target=NULL;')
    anchor = 'static int Execute(const STVerifiedAction* action,STGameResult* result){'
    s = replace(s,anchor,'''static qboolean BeginStaffMovement(gentity_t *subject, gentity_t *actor,
    const STVerifiedAction *action, int mode, STGameResult *result)
{
    staffState_t *state = &states[subject->s.number];
    if (state->mode || !Safe(subject, subject->client->ps.origin)) {
        Q_strncpyz(result->message, "Player is restricted or in an unsafe position", sizeof(result->message));
        return qfalse;
    }
    if (subject->client->ps.saberInFlight) {
        Q_strncpyz(result->message, "Recall the thrown saber first", sizeof(result->message));
        return qfalse;
    }
    state->mode = mode;
    state->actorSlot = actor->s.number;
    Q_strncpyz(state->owner, action->account, sizeof(state->owner));
    VectorCopy(subject->client->ps.origin, state->origin);
    state->contents = subject->r.contents;
    state->svFlags = subject->r.svFlags;
    state->eFlags = subject->client->ps.eFlags;
    ST_StaffThink(subject);
    return qtrue;
}
#include "../staff/st_staff_toggle.inc"
'''+anchor)
    anchor = ' if(action->command==ST_CMD_GHOST_OFF)'
    return replace(s,anchor,''' if(action->command==ST_CMD_FREEZE_TOGGLE || action->command==ST_CMD_GHOST_TOGGLE)
     return ToggleMovement(action,actor,result);
'''+anchor)


def appearance(s):
    if 'G_STResolveRigHand(' in s:
        return s
    s = replace(s, '''G_STHandAtSpawn(gentity_t* ent,const char* userinfo) {
    const int request=ST_HandParse(Info_ValueForKey(userinfo,"saberHand"));''',
        'G_STResolveRigHand(gentity_t* ent,const char* userinfo,int request) {')
    s = replace(s, 'G_STHandAtSpawn(ent,userinfo)', 'G_STResolveRigHand(ent,userinfo,ST_HandParse(Info_ValueForKey(userinfo,"saberHand")))')
    a = s.find('    if(g_saberHandedness.integer && client->pers.stHand && ent->health>0 &&')
    if a >= 0:
        b = s.index('\n',s.index('// selected model applies next spawn',a))
        s = s[:a]+s[b+1:]
    a = s.index('\t// only going to be true for allowable server-side custom skeleton cases')
    b = s.index('\n\t}',s.index('client->torsoLastFlip = client->legsLastFlip = qfalse;',a))+3
    block = s[a:b]
    s = s[:a]+s[b:]
    anchor = 'SetupGameGhoul2Model( ent, modelname, NULL );'
    block = replace(block,anchor,anchor+'''
        // Validate the active hand on the replacement rig before publishing player info.
        // A pending hand preference still applies at spawn.
        if (client->pers.stHand && !G_STResolveRigHand(ent,userinfo,client->pers.stHand)) {
            client->pers.stHand = ST_HAND_RIGHT;
            client->ps.eFlags2 = ST_HandSetFlag(client->ps.eFlags2,ST_HAND_RIGHT);
            SetupGameGhoul2Model(ent,modelname,NULL);
        }''')
    anchor = '\t// send over a subset of the userinfo keys'
    return replace(s,anchor,block+'\n\n'+anchor)


def game(tree):
    import npc_loader
    npc_loader.stage(tree/'game')
    edit(tree/'game/g_client.c', appearance)
    edit(tree/'game/g_staff.c', game_staff)
    edit(tree/'staff/st_staff_game_api.h', header)
    shutil.copyfile(STAFF/'st_staff_toggle.inc',tree/'staff/st_staff_toggle.inc')


def cgame(tree):
    from portrait_layout import stage as stage_portraits
    stage_portraits(tree)
    path=tree/'codemp/cgame'
    shutil.copyfile(CGAME/'cg_st_match_timer.inc',path/'cg_st_match_timer.inc')
    def draw(s):
        if '#include "cg_st_match_timer.inc"' in s:
            return s
        a=s.index('static float CG_DrawTimer(')
        b=s.index('\n}',a)+2
        s=s[:a]+'#include "cg_st_match_timer.inc"'+s[b:]
        s=replace(s,'void CG_RegisterGameplayFonts(void) {',
            'static void CG_RegisterMatchTimer(void);\nvoid CG_RegisterGameplayFonts(void) {\n    CG_RegisterMatchTimer();')
        # The right-side widgets retain their own uninterrupted vertical layout.
        s=replace(s,'\tif ( cg_drawTimer.integer ) {\n\t\ty = CG_DrawTimer( y );\n\t}\n','')
        style='st_hudStyle' if '#include "cg_sabertrials_hud.inc"' in s else 'stCommunityHudStyle'
        return replace(s,'\t\tCG_DrawUpperRight();','\t\tCG_DrawUpperRight();\n\t\tif (cg_drawTimer.integer && !CG_ScoreboardForeground())\n\t\t\tCG_DrawMatchTimer('+style+'.integer == 1 ? qtrue : qfalse);')
    edit(path/'cg_draw.c', draw)
    def players(s):
        if 'const qboolean appearanceChanged' in s:
            return s
        uniform = '\n             || Q_stricmp(ci->stUniformSkin, newInfo.stUniformSkin)' if 'newInfo.stUniformSkin' in s else ''
        anchor='\tif ( !CG_ScanForExistingClientInfo( &newInfo, clientNum ) ) {'
        s=replace(s,anchor,'''    const qboolean appearanceChanged = entitiesInitialized && ci->infoValid &&
            (Q_stricmp(ci->modelName, newInfo.modelName) || Q_stricmp(ci->skinName, newInfo.skinName)'''+uniform+''') ? qtrue : qfalse;
'''+anchor)
        s=replace(s,'if (cg.snap && cg.snap->ps.clientNum == clientNum)\n\t\t{ //rww - don\'t defer your own client info ever',
                    '''if (appearanceChanged || (cg.snap && cg.snap->ps.clientNum == clientNum))
        { // Apply accepted changes now. New arrivals may still use deferred loading.''')
        return replace(s,'entitiesInitialized && ci->ghoul2Model && (oldGhoul2 != ci->ghoul2Model)',
                         'entitiesInitialized && ci->ghoul2Model && (appearanceChanged || oldGhoul2 != ci->ghoul2Model)')
    edit(path/'cg_players.c',players)


def hud_art(s):
    anchor='static qhandle_t shader(const char *name){'
    if 'return art("letters");' not in s:
        s=replace(s,anchor,anchor+'\n    if (name && !Q_stricmp(name,"gfx/sabertrials/hud_theme/letters")) return art("letters");')
    if 'return art("team_frame_fill");' in s:
        return s
    return replace(s,anchor,anchor+'''
    // The personal HUD carries these frames even on stock pure servers.
    if (name && !Q_stricmp(name,"gfx/sabertrials/hud_theme/team_frame")) return art("team_frame");
    if (name && !Q_stricmp(name,"gfx/sabertrials/hud_theme/team_frame_fill")) return art("team_frame_fill");''')
