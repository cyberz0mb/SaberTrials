// The host assigns each verified account to a roster in its private server cfg.
static std::string SV_ChatClan(int slot) {
    const std::string account = SV_VerifiedPlayerAccount(slot);
    if (account.empty() || account.size() > 64 ||
        account.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_") != std::string::npos)
        return {};
    return Cvar_VariableString(("st_clan_" + account).c_str());
}

static void SV_ClanSay(client_t *sender) {
    if (!Cvar_VariableIntegerValue("sv_stClanChat")) {
        SV_SendServerCommand(sender, "stclaninfo \"Clan chat is disabled on this server.\"");
        return;
    }
    int slot = int(sender - svs.clients);
    const std::string roster = SV_ChatClan(slot);
    if (roster.empty()) {
        SV_SendServerCommand(sender, "stclaninfo \"Your verified account needs a clan on this server.\"");
        return;
    }
    char message[MAX_SAY_TEXT];
    Q_strncpyz(message, Cmd_ArgsFrom(1), sizeof(message));
    for (char *p = message; *p; ++p) {
        if (*p == '"') *p = '\'';
        else if ((unsigned char)*p < 32 || *p == 127) *p = ' ';
    }
    if (!*message) return;
    for (int i = 0; i < sv_maxclients->integer; ++i) {
        if (svs.clients[i].state == CS_ACTIVE && SV_ChatClan(i) == roster)
            SV_SendServerCommand(&svs.clients[i], "stclanmsg %d \"%s\"", slot, message);
    }
}
