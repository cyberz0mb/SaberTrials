#include "weather_social_api.h"
#include <chrono>

namespace weatherLobby {
using Clock = std::chrono::steady_clock;
static std::string room, card, grants, sentCard, sentGrants;
static uint64_t lobby;
static bool busy;
static unsigned session;
static Clock::time_point next;

static void reset() {
    ++session;
    room.clear(); card.clear(); grants.clear(); sentCard.clear(); sentGrants.clear();
    lobby = 0; busy = false; next = {};
}
static bool connected() { return self && client; }
static uint64_t identity() { return connected() ? self : 0; }
static void presence(const char *match, const char *data, const char *approved) {
    if (room != match) {
        room = match;
        sentCard.clear(); sentGrants.clear(); next = {};
    }
    card = data; grants = approved;
}
static std::string joined;
static void pump() {
    if (!connected() || busy || Clock::now() < next) return;
    if (lobby && joined != room) {
        const auto leaving = lobby;
        const auto current = session;
        busy = true;
        client->LeaveLobby(leaving, [current](auto result) {
            if (current != session) return;
            busy = false;
            if (result.Successful() || !result.Retryable()) { lobby = 0; joined.clear(); }
            else next = Clock::now() + std::chrono::milliseconds(int(1000*std::max(5.f,result.RetryAfter())));
        });
        return;
    }
    if (room.empty() || card.empty() || (lobby && sentCard == card && sentGrants == grants)) return;
    const auto match = room, data = card, approved = grants;
    const auto current = session;
    busy = true;
    client->CreateOrJoinLobbyWithMetadata(match, {}, {{"stwx1",data},{"stwx-grants",approved}},
        [current,match,data,approved](auto result, uint64_t id) {
            if (current != session) return;
            busy = false;
            if (result.Successful() && id) {
                lobby = id; joined = match; sentCard = data; sentGrants = approved;
                next = Clock::now() + std::chrono::milliseconds(700);
            } else next = Clock::now() + std::chrono::milliseconds(int(1000*std::max(8.f,result.RetryAfter())));
        });
}
static bool visit(void (*add)(uint64_t, const char *, const char *)) {
    if (!connected() || !lobby || room.empty() || joined != room) return false;
    const auto current = client->GetLobbyHandle(lobby);
    if (!current) return false;
    for (const auto user : current->LobbyMemberIds()) {
        if (user == self) continue;
        auto member = current->GetLobbyMemberHandle(user);
        if (!member || !member->Connected()) continue;
        auto data = member->Metadata();
        auto state = data.find("stwx1"), allowed = data.find("stwx-grants");
        if (state != data.end() && state->second.size() <= 384 &&
            (allowed == data.end() || allowed->second.size() <= 850))
            add(user, state->second.c_str(), allowed == data.end() ? "" : allowed->second.c_str());
    }
    return true;
}
static const STWeatherSocialApi api = {identity,presence,visit};
}
