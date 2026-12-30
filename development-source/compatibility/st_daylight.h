// Stored in each renderer's private scene snapshot, including queued backend commands.
#pragma once
struct STDaylight {
    bool active;
    float direction[3], direct[3], ambient[3], sky[3];
    float daylight, shadow, dust;
};
