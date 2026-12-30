#pragma once
#include <stdint.h>

// Optional extension to the existing Discord adapter. Presence is scoped to one
// match. The host copies strings during visit and never retains SDK handles.
struct STWeatherSocialApi {
    uint64_t (*identity)();
    void (*presence)(const char *room, const char *card, const char *grants);
    bool (*visit)(void (*member)(uint64_t author, const char *card, const char *grants));
};
