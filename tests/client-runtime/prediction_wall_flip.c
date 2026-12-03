/* Link against the release cgame objects to exercise the wall-flip animation lookup. */
#include "cgame/cg_local.h"
#include "game/bg_local.h"
#include "game/anims.h"
#include <stdio.h>

static centity_t entities[2];
static pmove_t movement;

int main(void) {
    const int animation = BOTH_FORCEWALLRUNFLIP_START;
    bgEntity_t *shared;
    animation_t *frame = &bgHumanoidAnimations[animation];
    BG_InitAnimsets();
    bgAllAnims[0].anims = bgHumanoidAnimations;
    frame->numFrames = 12;
    frame->frameLerp = -50;
    movement.baseEnt = (bgEntity_t *)entities;
    movement.entSize = sizeof(centity_t);
    pm = &movement;
    entities[1].localAnimIndex = 0;
    entities[1].currentState.number = 1;
    entities[1].stHandPoseRevision = 2;
    shared = PM_BGEntForNum(1);
    if (!shared || &shared->localAnimIndex != &entities[1].localAnimIndex ||
        shared->s.number != 1 || BG_AnimLength(shared->localAnimIndex, animation) != 600)
        return 1;
    if (!BG_HasAnimation(0, animation) || BG_AnimLength(2, animation) ||
        BG_AnimLength(-1, animation) || BG_AnimLength(MAX_ANIM_FILES, animation) ||
        BG_HasAnimation(1, animation) || BG_HasAnimation(2, animation) ||
        BG_AnimLength(0, MAX_ANIMATIONS))
        return 2;
    puts("PASS: shared movement entity, humanoid wall flip, empty and invalid animation sets");
    return 0;
}
