#pragma once
#include <stdint.h>
struct STCommunitySocial {
    uint64_t (*identity)();
    void (*publish)(const char *room,const char *member);
    bool (*peers)(void (*visit)(uint64_t,const char*));
    void (*open)(bool);
    const char *(*status)();
    void (*lines)(void (*visit)(uint64_t,const char*,const char*));
    bool (*send)(const char*);
    bool (*canLinkChannel)();
    void (*linkOfficialChannel)();
    void (*admit)(uint64_t);
    bool (*linked)();
    int (*takeDelivery)();
};
const STCommunitySocial *STCommunityAdapter();
