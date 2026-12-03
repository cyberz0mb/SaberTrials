/* Pause-menu RCON. Only the password mask crosses the engine/UI boundary. */
static char adminPassword[128], verifyToken[48];
static netadr_t adminServer;
static bool enteringPassword, verified, awaitingOutput, waitingForRoster;
static int requestTime, outputPage;
static std::vector<std::string> outputLines;
struct AdminPlayer {
    std::string slot, id, name;
    bool silenced;
};
static std::vector<AdminPlayer> roster;
static AdminPlayer selected;
static bool rosterMode;

static bool AdminConnected() {
    return cls.state == CA_ACTIVE && !clc.demoplaying;
}

static void AdminStatus(const char *text) { Cvar_Set("ui_stRconStatus", text); }

static void AdminReport(const char *text) {
    AdminStatus(text);
    Com_Printf("RCON: %s\n", text);
}

static void AdminShowOutput() {
    for (int i = 0; i < 4; ++i) {
        size_t line = outputPage * 4 + i;
        bool player = rosterMode && line < roster.size();
        Cvar_Set(va("ui_stRconRow%d", i), player ? "1" : "0");
        if (player) {
            const AdminPlayer &p = roster[line];
            std::string text = "#" + p.slot + "   " + p.name + (p.silenced ? "   (silenced)" : "");
            Cvar_Set(va("ui_stRconLine%d", i), text.c_str());
        } else {
            Cvar_Set(va("ui_stRconLine%d", i), line < outputLines.size() ? outputLines[line].c_str() : "");
        }
    }
}

static void AdminClearRoster() {
    rosterMode = false;
    roster.clear();
    selected = AdminPlayer{};
    Cvar_Set("ui_stRconTarget", "");
    Cvar_Set("ui_stRconSilence", "Silence");
}

static void AdminReset() {
    enteringPassword = verified = awaitingOutput = waitingForRoster = false;
    memset(adminPassword, 0, sizeof(adminPassword));
    verifyToken[0] = 0;
    outputLines.clear();
    AdminClearRoster();
    outputPage = 0;
    AdminShowOutput();
    Cvar_Set("ui_stRconMask", "Enter password");
    Cvar_Set("ui_stRconReady", "0");
    for (const char *field : {"sv_announce", "map", "fraglimit", "timelimit", "custom"})
        Cvar_Set(va("ui_stRcon_%s", field), "");
    AdminStatus("Signed out. Select Enter password, type it, then press Enter.");
}

static bool AdminPasswordSupported(const char *password) {
    if (strlen(password) >= sizeof(adminPassword)) return false;
    for (const unsigned char *p = (const unsigned char *)password; *p; ++p)
        if (*p <= 32 || *p >= 127 || *p == '"' || *p == '%') return false;
    return true;
}

// The stock server's tokenizer treats these sequences as comments outside quotes.
static std::string AdminWirePassword(const char *password) {
    return strstr(password, "//") || strstr(password, "/*") ? std::string("\"") + password + "\"" : password;
}

static void AdminStartCheck(const netadr_t &server) {
    unsigned nonce[2];
    Com_RandomBytes((byte *)nonce, sizeof(nonce));
    Com_sprintf(verifyToken, sizeof(verifyToken), "ST_RCON_%08x%08x", nonce[0], nonce[1]);
    adminServer = rcon_address = server;
    NET_OutOfBandPrint(NS_CLIENT, &adminServer, "rcon %s echo %s", AdminWirePassword(adminPassword).c_str(), verifyToken);
    requestTime = cls.realtime;
    AdminReport("Checking password...");
}

static void AdminVerify() {
    enteringPassword = false;
    if (!AdminConnected() || !adminPassword[0]) {
        AdminReset();
        return;
    }
    AdminStartCheck(clc.netchan.remoteAddress);
}

static bool AdminWord(const char *&text, const char *word) {
    const size_t n = strlen(word);
    if (Q_stricmpn(text, word, n) || (text[n] && text[n] != ' ' && text[n] != '\t')) return false;
    text += n;
    text += strspn(text, " \t");
    return true;
}

const char *CL_AdminPasswordArgument(const char *line) {
    line += strspn(line, " \t");
    if (*line == '/' || *line == '\\') ++line;
    if (!AdminWord(line, "rconPassword")) {
        if (!AdminWord(line, "set") && !AdminWord(line, "seta")) return NULL;
        if (!AdminWord(line, "rconPassword")) return NULL;
    }
    return line;
}

// Only interactive entry initiates verification. Loading a cfg must stay local.
bool CL_AdminConsolePassword(const char *line) {
    const char *value = CL_AdminPasswordArgument(line);
    if (!value) return false;
    if (!*value) {
        Com_Printf("RCON: %s\n", verified ? "Password accepted on the last checked server." :
            verifyToken[0] ? "Checking password..." : "Enter /rconPassword <password> to check it.");
        return true;
    }
    std::string password(value);
    password.erase(password.find_last_not_of(" \t") + 1);
    if (password.size() >= 2 && password.front() == '"' && password.back() == '"')
        password = password.substr(1, password.size() - 2);
    if (!AdminPasswordSupported(password.c_str())) {
        AdminReport("Use up to 127 printable ASCII characters without spaces, double quotes or %.");
        return true;
    }
    AdminReset();
    Cvar_Set("rconPassword", password.c_str());
    if (password.empty()) {
        AdminReport("Password cleared.");
        return true;
    }
    if (com_sv_running->integer) {
        AdminReport("Local server RCON password set.");
        return true;
    }
    netadr_t server = {};
    if (cls.state >= CA_CONNECTED && !clc.demoplaying) server = clc.netchan.remoteAddress;
    else if (cls.state == CA_DISCONNECTED && rconAddress->string[0] && NET_StringToAdr(rconAddress->string, &server)) {
        if (!server.port) server.port = BigShort(PORT_SERVER);
    } else {
        AdminReport("Password set locally. Connect to the server and enter it again to verify.");
        return true;
    }
    Q_strncpyz(adminPassword, password.c_str(), sizeof(adminPassword));
    Cvar_Set("ui_stRconMask", "********");
    AdminStartCheck(server);
    return true;
}

bool CL_AdminTyping() { return enteringPassword && Key_GetCatcher() == KEYCATCH_UI; }

void CL_AdminChar(int ch) {
    if (ch & 0x1000000) ch &= 0x1fffff;
    size_t len = strlen(adminPassword);
    // Legacy servers split the RCON password at the first space.
    if (ch == 22) { // Ctrl+V
        char *clipboard = Sys_GetClipboardData();
        if (!clipboard) return;
        for (const char *c = clipboard; *c && enteringPassword; ++c)
            CL_AdminChar((unsigned char)*c < 32 ? 32 : (unsigned char)*c);
        Z_Free(clipboard);
        return;
    }
    if (ch && ch < 32) return;
    if (ch) {
        if (ch <= 32 || ch >= 127 || ch == '"' || ch == '%' || len + 1 >= sizeof(adminPassword)) {
            AdminReset();
            AdminReport("Use up to 127 printable ASCII characters without spaces, double quotes or %.");
            return;
        }
        adminPassword[len++] = (char)ch;
        adminPassword[len] = 0;
    }
    Cvar_Set("ui_stRconMask", std::string(len > 18 ? 18 : len, '*').c_str());
}

void CL_AdminKey(int key) {
    if (key == A_ENTER || key == A_KP_ENTER) AdminVerify();
    else if (key == A_ESCAPE) AdminReset();
    else if (key == A_BACKSPACE && adminPassword[0]) {
        adminPassword[strlen(adminPassword)-1] = 0;
        CL_AdminChar(0);
    }
}

static void AdminFrame() {
    if (enteringPassword && !CL_AdminTyping()) AdminReset();
    if (verifyToken[0] && cls.realtime - requestTime > 5000) {
        AdminReset();
        AdminReport("No verification reply from the server.");
    }
    if (awaitingOutput && cls.realtime - requestTime > 5000) {
        awaitingOutput = false;
        if (!rosterMode && outputLines.empty()) AdminStatus("Sent; no output received");
    }
}

static void AdminReadPlayer(const std::string &line) {
    if (line.compare(0, 10, "ST_PLAYER ") != 0) return;
    const size_t endSlot = line.find(' ', 10);
    if (endSlot == std::string::npos || endSlot < 11 || endSlot > 12) return;
    std::string slot = line.substr(10, endSlot - 10);
    if (slot.find_first_not_of("0123456789") != std::string::npos || atoi(slot.c_str()) >= MAX_CLIENTS) return;
    const size_t flag = endSlot + 18;
    if (line.size() <= flag + 2 || line[flag - 1] != ' ' || line[flag + 1] != ' ' ||
        (line[flag] != '0' && line[flag] != '1')) return;
    std::string id = line.substr(endSlot + 1, 16);
    if (id.find_first_not_of("0123456789abcdef") != std::string::npos) return;
    for (const auto &p : roster) if (p.slot == slot) return;
    roster.push_back({slot, id, line.substr(flag + 2, 64), line[flag] == '1'});
}

static void AdminReadOutput(std::string line) {
    if (waitingForRoster && (line.compare(0, 3, "cl ") == 0 || line.compare(0, 4, "num ") == 0)
        && line.find("ping") != std::string::npos && line.find("name") != std::string::npos) {
        outputLines.clear();
        outputPage = 0;
        waitingForRoster = false;
    }
    do {
        outputLines.push_back(line.substr(0, 76));
        line.erase(0, 76);
    } while (!line.empty() && outputLines.size() < 128);
}

static bool AdminReply(const netadr_t *from, const char *reply) {
    if ((!verifyToken[0] && !awaitingOutput) || !NET_CompareAdr(from, &adminServer))
        return false;
    std::string content(reply);
    content.erase(content.find_last_not_of(" \r\n\t") + 1);
    if (!Q_stricmp(content.c_str(), "Bad rconpassword.") || !Q_stricmp(content.c_str(), "No rconpassword set.")) {
        AdminReset();
        AdminReport(!Q_stricmp(content.c_str(), "Bad rconpassword.") ? "Password rejected by the server." : "RCON password is not set on the server.");
        return true;
    }
    if (verifyToken[0]) {
        if (content != verifyToken) return false;
        verifyToken[0] = 0;
        verified = true;
        Cvar_Set("ui_stRconReady", "1");
        AdminReport("Password accepted by the server.");
        return true;
    }
    if (content.empty()) return true;
    size_t start = 0;
    while (start < content.size() && outputLines.size() < 128) {
        size_t end = content.find_first_of("\r\n", start);
        std::string line = content.substr(start, end - start);
        if (waitingForRoster && line == "ST_ROSTER 1") {
            rosterMode = true;
            waitingForRoster = false;
            outputLines.clear();
        } else if (rosterMode) {
            AdminReadPlayer(line);
        } else {
            AdminReadOutput(line);
        }
        if (end == std::string::npos) break;
        start = content.find_first_not_of("\r\n", end);
    }
    AdminShowOutput();
    AdminStatus(rosterMode ? (roster.empty() ? "No players listed" : "Choose Action beside a player") : "Server reply");
    return true;
}

static void AdminMenuCommand() {
    const std::string action(Cmd_Argv(1));
    if (action == "logout") { AdminReset(); return; }
    if (!AdminConnected() || Key_GetCatcher() != KEYCATCH_UI) return;
    if (action == "password") {
        AdminReset();
        enteringPassword = true;
        AdminStatus("Type password. Enter verifies; Esc cancels.");
        return;
    }
    if (action == "prev" || action == "next") {
        int count = (int)(rosterMode ? roster.size() : outputLines.size());
        int last = count ? (count-1)/4 : 0;
        outputPage = Com_Clampi(0, last, outputPage + (action == "next" ? 1 : -1));
        AdminShowOutput();
        return;
    }
    if (!verified || !NET_CompareAdr(&adminServer, &clc.netchan.remoteAddress)) {
        if (!verifyToken[0]) AdminStatus("Sign in first. Select Enter password, type it, then press Enter.");
        return;
    }
    std::string command;
    if (action == "status") command = "status st_actions";
    else if (action == "select") {
        selected = AdminPlayer{};
        std::string arg(Cmd_Argv(2));
        if (!rosterMode || arg.size() != 1 || arg[0] < '0' || arg[0] > '3') return;
        size_t idx = outputPage * 4 + (arg[0] - '0');
        if (idx >= roster.size()) return;
        selected = roster[idx];
        Cvar_Set("ui_stRconTarget", ("Actions for #" + selected.slot + "   " + selected.name).c_str());
        Cvar_Set("ui_stRconSilence", selected.silenced ? "Unsilence" : "Silence");
        return;
    } else if (action == "silence" || action == "kick" || action == "ban") {
        if (selected.id.empty()) { AdminStatus("Refresh Player list and select a player"); return; }
        std::string verb = action == "silence" && selected.silenced ? "unsilence" : action;
        command = "sv_playeraction " + selected.slot + " " + selected.id + " " + verb;
    } else {
        if (action != "custom" && action != "map" && action != "sv_announce" &&
            action != "fraglimit" && action != "timelimit") return;
        std::string arg(Cvar_VariableString(va("ui_stRcon_%s", action.c_str())));
        if (action == "sv_announce" && (arg.find('"') != std::string::npos || arg.find("@@@") != std::string::npos)) {
            AdminStatus("Remove double quotes or @@@ from the announcement"); return;
        }
        if (arg.empty() || arg.find_first_of("\r\n;") != std::string::npos) {
            AdminStatus("Enter one command or value"); return;
        }
        if ((action == "fraglimit" || action == "timelimit") &&
            arg.find_first_not_of("0123456789") != std::string::npos) {
            AdminStatus("Enter a nonnegative whole number"); return;
        }
        if (action == "map" && arg.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-/") != std::string::npos) {
            AdminStatus("Enter a map name such as mp/ffa3"); return;
        }
        command = action == "custom" ? arg : action + " " + arg;
    }
    if (command.size() + strlen(adminPassword) + 12 >= MAX_RCON_MESSAGE) {
        AdminStatus("Command is too long"); return;
    }
    outputLines.clear();
    AdminClearRoster();
    outputPage = 0;
    AdminShowOutput();
    NET_OutOfBandPrint(NS_CLIENT, &adminServer, "rcon %s %s", AdminWirePassword(adminPassword).c_str(), command.c_str());
    awaitingOutput = true;
    waitingForRoster = action == "status";
    requestTime = cls.realtime;
    AdminStatus("Command sent");
}
