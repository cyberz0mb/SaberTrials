// Per-connection identifiers keep a queued moderation action from reaching a new occupant.
struct AdminClientState {
    char id[17];
    bool silent;
};
static AdminClientState adminClients[MAX_CLIENTS];

void SV_AdminNewConnection(int slot) {
    AdminClientState &state = adminClients[slot];
    unsigned nonce[2];
    Com_RandomBytes((byte *)nonce, sizeof(nonce));
    Com_sprintf(state.id, sizeof(state.id), "%08x%08x", nonce[0], nonce[1]);
    state.silent = false;
}

bool SV_AdminChatBlocked(int slot, const char *cmd) {
    if (!adminClients[slot].silent) return false;
    for (const char *chat : {"say", "say_team", "say_clan", "tell", "voice_cmd", "gc"}) {
        if (!Q_stricmp(cmd, chat)) {
            SV_SendServerCommand(&svs.clients[slot], "print \"The server has silenced you.\n\"");
            return true;
        }
    }
    return false;
}

static void SV_AdminRoster() {
    Com_Printf("ST_ROSTER 1\n");
    for (int slot = 0; slot < sv_maxclients->integer; ++slot) {
        const client_t &cl = svs.clients[slot];
        if (cl.state < CS_CONNECTED) continue;
        char name[MAX_NAME_LENGTH];
        Q_strncpyz(name, cl.name, sizeof(name));
        Q_StripColor(name);
        for (char *p = name; *p; ++p) {
            if ((unsigned char)*p < 32 || *p == 127) *p = ' ';
        }
        Com_Printf("ST_PLAYER %d %s %d %s\n", slot, adminClients[slot].id,
                   (int)adminClients[slot].silent, *name ? name : "Unnamed");
    }
}

static void SV_AdminPlayerAction() {
    if (!com_sv_running->integer || Cmd_Argc() != 4) {
        Com_Printf("Usage: sv_playeraction <slot> <connection ID> <silence|unsilence|kick|ban>\n");
        return;
    }
    const char *number = Cmd_Argv(1);
    if (!*number || strlen(number) > 2 || strspn(number, "0123456789") != strlen(number)) return;
    int slot = atoi(number);
    if (slot >= sv_maxclients->integer || svs.clients[slot].state < CS_CONNECTED ||
        !adminClients[slot].id[0] || strcmp(adminClients[slot].id, Cmd_Argv(2))) {
        Com_Printf("Player left or changed slots. Refresh Player list.\n");
        return;
    }
    const char *action = Cmd_Argv(3);
    if (!strcmp(action, "silence") || !strcmp(action, "unsilence")) {
        adminClients[slot].silent = !strcmp(action, "silence");
        Com_Printf("Client %d is now %s.\n", slot, adminClients[slot].silent ? "silenced" : "able to chat");
    } else if (!strcmp(action, "kick")) {
        Cmd_ExecuteString(va("clientkick %d", slot));
    } else if (!strcmp(action, "ban")) {
        Cmd_ExecuteString(va("st_ban %d", slot));
    }
}

static void SV_AdminAnnounce() {
    const char *message = Cmd_Args();
    if (!com_sv_running->integer || !*message || strlen(message) > 240 ||
        strpbrk(message, "\"\r\n") || strstr(message, "@@@")) {
        Com_Printf("Usage: sv_announce <message up to 240 characters>\n");
        return;
    }
    SV_SendServerCommand(NULL, "cp \"^3SERVER ANNOUNCEMENT^7\n%s\"", message);
    Com_Printf("Announcement sent.\n");
}
