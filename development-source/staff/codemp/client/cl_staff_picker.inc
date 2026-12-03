// Included inside the staff client's private namespace.
constexpr int pickerRows = 6;
struct PickerPlayer {
    int slot;
    std::string name;
    STTargetRef target{};
    bool resolved = false;
};
std::vector<PickerPlayer> pickerPlayers;
int pickerAction = 0, pickerPage = 0, pickerNext = 0;
uint64_t pickerQuery = 0;

const char *PickerName(int slot) {
    return Info_ValueForKey(cl.gameState.stringData + cl.gameState.stringOffsets[CS_PLAYERS + slot], "n");
}

void PickerShowPage() {
    int pages = (static_cast<int>(pickerPlayers.size()) + pickerRows - 1) / pickerRows;
    const int remaining = static_cast<int>(pickerPlayers.size()) - pickerPage * pickerRows;
    Cvar_SetValue("ui_stStaffRowsOnPage", remaining < pickerRows ? remaining : pickerRows);
    bool ready = pickerAction && pickerNext >= pickerRows;
    for (int row = 0; row < pickerRows; ++row) {
        size_t i = pickerPage * pickerRows + row;
        bool available = ready && i < pickerPlayers.size() && pickerPlayers[i].resolved;
        Cvar_Set(va("ui_stStaffRow%d", row), available ? "1" : "0");
        std::string label;
        if (available) {
            auto &p = pickerPlayers[i];
            label = "#" + std::to_string(p.slot) + "   " + p.name;
        }
        Cvar_Set(va("ui_stStaffName%d", row), label.c_str());
    }
    Cvar_Set("ui_stStaffPrevious", ready && pickerPage > 0 ? "1" : "0");
    Cvar_Set("ui_stStaffNext", ready && pickerPage + 1 < pages ? "1" : "0");
    Cvar_Set("ui_stStaffPage", !pickerAction ? "Staff session ended" :
             pages == 0 ? "No other players connected" :
             !ready ? "Loading players..." : va("Page %d of %d", pickerPage+1, pages));
}

void PickerClose() {
    if (!pickerAction) return;
    pickerAction = 0;
    pickerPlayers.clear();
    pickerQuery = 0;
    pickerPage = pickerNext = 0;
    PickerShowPage();
}

void PickerReadPage() {
    // One authenticated lookup at a time, only for the displayed page.
    while (pickerNext < pickerRows) {
        size_t i = pickerPage * pickerRows + pickerNext;
        if (i >= pickerPlayers.size()) break;
        auto &p = pickerPlayers[i];
        if (p.name == PickerName(p.slot)) {
            st::Request req;
            req.command = ST_CMD_RESOLVE;
            req.args.push_back("#" + std::to_string(p.slot));
            Request(req);
            if (!wire.empty()) {
                pickerQuery = pending.sequence;
                return;
            }
        }
        ++pickerNext;
    }
    pickerNext = pickerRows;
    PickerShowPage();
}

void PickerRefresh(int action) {
    pickerPlayers.clear();
    for (int slot = 0; slot < MAX_CLIENTS; ++slot) {
        const char *name = PickerName(slot);
        if (slot != clc.clientNum && *name) pickerPlayers.push_back({slot, name});
    }
    pickerAction = action;
    pickerPage = pickerNext = 0;
    Cvar_Set("ui_stStaffTitle", action == ST_CMD_SUMMON ? "Summon" : "Surprise");
    PickerShowPage();
    PickerReadPage();
}

void PickerReply(bool ok, const std::string &message) {
    if (!pickerQuery || pending.sequence != pickerQuery) return;
    pickerQuery = 0;
    auto &p = pickerPlayers[pickerPage * pickerRows + pickerNext];
    std::istringstream reply(message);
    std::string generation, extra;
    st::Bytes bytes;
    int slot;
    p.resolved = ok && (reply >> slot >> generation) && !(reply >> extra) &&
                 slot == p.slot && p.name == PickerName(slot) && st::Unhex(generation, bytes, 16);
    if (p.resolved) {
        p.target.slot = slot;
        std::memcpy(p.target.generation, bytes.data(), 16);
    }
    ++pickerNext;
    PickerReadPage();
}

void PickerCommand(const std::string &op, int openAction = 0) {
    if (op == "pickerclose") { PickerClose(); return; }
    if (cls.state != CA_ACTIVE || clc.demoplaying || !active) {
        Com_Printf("Staff: sign in on a live Saber Trials server first.\n");
        return;
    }
    if (!wire.empty()) { Com_Printf("Staff: wait for the current request.\n"); return; }
    if (openAction) {
        PickerRefresh(openAction);
        Cbuf_ExecuteText(EXEC_APPEND, "ui_openmenu st_staff_picker\n");
        return;
    }
    if (!pickerAction) return;
    if (op == "refresh") { PickerRefresh(pickerAction); return; }
    if (op == "prev" || op == "next") {
        int page = pickerPage + (op == "prev" ? -1 : 1);
        if (page < 0 || page * pickerRows >= static_cast<int>(pickerPlayers.size())) return;
        pickerPage = page;
        pickerNext = 0;
        PickerShowPage();
        PickerReadPage();
        return;
    }
    const char *arg = Cmd_Argv(2);
    if (op != "pick" || Cmd_Argc() != 3 || !arg[0] || arg[1] || arg[0] < '0' || arg[0] >= '0'+pickerRows) return;
    size_t i = pickerPage * pickerRows + arg[0] - '0';
    if (pickerNext != pickerRows || i >= pickerPlayers.size() || !pickerPlayers[i].resolved) return;
    const auto &p = pickerPlayers[i];
    if (p.name == PickerName(p.slot)) {
        st::Request req;
        req.command = pickerAction;
        req.target = p.target;
        Request(req);
    } else Com_Printf("Staff: player changed. Open the picker again.\n");
    PickerClose();
}
