#pragma once
#include <stdint.h>
// All callbacks run on the game thread. The adapter never reads game state or server commands.
struct STSocialEvents {
    void (*status)(const char *, bool ready);
    void (*exchange)(const char *code, const char *verifier, const char *redirect);
    void (*peer)(uint64_t user, const char *name);
    void (*message)(uint64_t peer, uint64_t id, const char *author, const char *body, bool mine, bool incoming);
    void (*remove)(uint64_t id);
    void (*sent)(bool ok);
};
struct STSocialApi {
    void (*start)(const STSocialEvents *);
    void (*stop)();
    void (*tick)();
    void (*authorize)();
    void (*token)(const char *);
    void (*history)(uint64_t);
    void (*send)(uint64_t,const char *);
    void (*show)(bool);
};
