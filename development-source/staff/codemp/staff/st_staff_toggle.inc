/* Signed, single-press actions. Resolve and apply against the same server frame. */
static int ToggleMovement(const STVerifiedAction *action, gentity_t *actor, STGameResult *result)
{
    const qboolean ghost = action->command == ST_CMD_GHOST_TOGGLE ? qtrue : qfalse;
    const int mode = ghost ? 2 : 1;
    STTargetRef aim;
    gentity_t *subject = actor;
    const int hit = ResolveAim(actor, &aim, ghost);
    if (hit > 0) {
        subject = &g_entities[aim.slot];
        if (engine->RoleForClient(aim.slot) >= action->role) {
            Q_strncpyz(result->message, "Cannot target staff of equal or higher rank", sizeof(result->message));
            return 1;
        }
    } else if (hit < 0 || !ghost) {
        Q_strncpyz(result->message, "No eligible player under your crosshair", sizeof(result->message));
        return 1;
    }

    staffState_t *state = &states[subject->s.number];
    const qboolean release = state->mode == mode ? qtrue : qfalse;
    if (!(subject == actor && ghost && release)) {
        if ((ST_StaffBlocked(actor) && !(ghost && states[actor->s.number].mode == 2)) ||
            Competing(actor) || Carrier(actor) || actor->health <= 0 ||
            actor->client->sess.sessionTeam == TEAM_SPECTATOR) {
            Q_strncpyz(result->message, "Leave combat, objectives and restricted movement first", sizeof(result->message));
            return 1;
        }
        if (!Player(subject) || subject->health <= 0 || subject->client->sess.sessionTeam == TEAM_SPECTATOR ||
            Competing(subject) || Carrier(subject)) {
            Q_strncpyz(result->message, "That player is unavailable for this staff action", sizeof(result->message));
            return 1;
        }
    }
    if (release) {
        ST_StaffClearClient(subject->s.number);
    } else if (!BeginStaffMovement(subject, actor, action, mode, result)) {
        return 1;
    }
    result->ok = 1;
    Com_sprintf(result->message, sizeof(result->message), "%s: %s",
        subject->client->pers.netname, ghost ? (release ? "Ghost off" : "Ghost on") : (release ? "Unfrozen" : "Frozen"));
    return 1;
}
