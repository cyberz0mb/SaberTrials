/* Compile with the staged beta game module's st_hybrid.c and include directory. */
#include "st_hybrid.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    const unsigned stock = (1u << 1) | (1u << 2) | (1u << 3);
    const unsigned orange = 1u << STH_ORANGE;
    STH_State player;
    int32_t loadout[3];
    char input[16];
    int a, b, c;
    assert(STH_AvailableStyles(3, 0, 0, 0, 1) == (stock | orange));
    assert(STH_AvailableStyles(1, 0, 0, 0, 1) == (1u << 1));
    assert(STH_AvailableStyles(3, 1u << 3, 0, 0, 1) == (stock & ~(1u << 3)));
    assert(STH_AvailableStyles(3, 0, 0, 0, 7) == 0);
    for (a = 1; a <= 6; ++a) for (b = 1; b <= 6; ++b) for (c = 1; c <= 6; ++c) {
        const int original[] = {a, b, c};
        int i;
        snprintf(input, sizeof(input), "%d %d %d", a, b, c);
        if (a == b || a == c || b == c) {
            assert(!STH_LoadoutParse(input, loadout));
            continue;
        }
        assert(STH_LoadoutParse(input, loadout));
        assert(STH_LoadoutValid(loadout));
        for (i = 0; i < 3; ++i) {
            assert(STH_SelectionValid(loadout[i]));
            if (original[i] <= 3 || original[i] == STH_ORANGE)
                assert(loadout[i] == original[i]);
        }
    }
    STH_Init(&player, 0, 1);
    player.allowedMask = orange;
    player.availableMask = stock | orange;
    assert(STH_LoadoutParse("1 2 6", loadout));
    assert(STH_SetLoadout(&player, loadout));
    assert(!STH_RequestSelection(&player, STH_GREEN));
    assert(!STH_RequestSelection(&player, STH_PURPLE));
    assert(STH_RequestSelection(&player, STH_ORANGE));
    assert(STH_ApplySelection(&player, 1) && player.style == STH_ORANGE);
    assert(STH_LoadoutNext(loadout, player.availableMask, STH_ORANGE) == 1);
    assert(!STH_Commit(&player, STH_GREEN, 1, 1, 100));
    assert(!STH_Commit(&player, STH_PURPLE, 1, 1, 100));
    assert(STH_Commit(&player, STH_ORANGE, 1, 1, 100));
    puts("Released styles passed: all 216 loadouts, restrictions, requests, cycling and combat.");
    return 0;
}
