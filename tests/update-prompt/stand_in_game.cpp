// Stands in for the game: talks to the real updater through the menu's own code, answers as
// GameData\script.txt says, records everything in GameData\log.txt and closes when told to.
#include "update_link.h"
#include <windows.h>
#include <fstream>
#include <string>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int) {
    std::string script;
    std::ifstream("script.txt") >> script;
    std::ofstream log("log.txt", std::ios::app | std::ios::binary);
    log << "start\n" << std::flush;
    if (!updateLink::start()) { log << "no updater\n"; return 1; }
    for (DWORD begin = GetTickCount(); GetTickCount() - begin < 60000; Sleep(15)) {
        std::string line;
        while (updateLink::read(line)) {
            const auto word = line.substr(0, line.find('\t'));
            log << line << "\n" << std::flush;
            if (word == "available") {
                if (script == "later") { updateLink::stop(); return 0; }
                updateLink::send("update");
            } else if (word == "progress" && script == "cancel") {
                updateLink::send("cancel");
            } else if (word == "progress" && script == "close") {
                updateLink::stop();   // the player closed the game while it was downloading
                return 0;
            } else if (word == "quit" || word == "error" || word == "cancelled" || word == "installed" || word == "failed") {
                updateLink::stop();
                return 0;
            }
        }
        if (updateLink::ended()) return 0;
    }
    log << "timeout\n";
    return 1;
}
