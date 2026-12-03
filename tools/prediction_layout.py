"""Keep native client entities compatible with the shared movement code."""
from player_ignore import replace


def stage(tree):
    cg = tree / "codemp/cgame"
    game = tree / "codemp/game"
    header = cg / "cg_local.h"
    raw = header.read_bytes()
    text = raw.decode("latin1").replace("\r\n", "\n")
    start = "typedef struct centity_s {\n"
    first = "\tqboolean stHandPoseFallback, stHandPoseValidated;"
    last = "\tvoid *stHandPoseModel;\n"
    # Older assembled source trees already contain both handedness and lock fields.
    if start + first in text:
        a = text.index(start) + len(start)
        b = text.index(last, a) + len(last)
        fields = text[a:b]
        if "currentState;" in fields or text.count("} centity_t;") != 1:
            raise ValueError("Unexpected centity_t layout")
        text = (text[:a] + text[b:]).replace("} centity_t;", fields + "} centity_t;")
        if b"\r\n" in raw:
            text = text.replace("\n", "\r\n")
        header.write_bytes(text.encode("latin1"))

    predict = cg / "cg_predict.c"
    include = '#include "cg_local.h"'
    checks = []
    for local, shared in (("currentState", "s"), ("playerState", "playerState"),
                          ("m_pVehicle", "m_pVehicle"), ("ghoul2", "ghoul2"),
                          ("localAnimIndex", "localAnimIndex"), ("modelScale", "modelScale")):
        checks.append(f"typedef char check_shared_{local}[offsetof(centity_t, {local}) == "
                      f"offsetof(bgEntity_t, {shared}) ? 1 : -1];")
    replace(predict, include, include + "\n\n// Pmove views the prefix of centity_t as bgEntity_t.\n" +
            "\n".join(checks))

    public = game / "bg_public.h"
    anchor = "extern bgLoadedAnim_t bgAllAnims[MAX_ANIM_FILES];"
    replace(public, anchor, anchor + "\nanimation_t *BG_AnimSetForIndex(int index);")
    anim = game / "bg_panimate.c"
    anchor = "int BG_AnimLength( int index, animNumber_t anim ) {"
    replace(anim, anchor, "animation_t *BG_AnimSetForIndex(int index) {\n"
            "\treturn (index >= 0 && index < MAX_ANIM_FILES) ? bgAllAnims[index].anims : NULL;\n}\n\n" +
            anchor + "\n\tconst animation_t *set = BG_AnimSetForIndex(index);\n\tif (!set) return 0;")
    replace(anim, "bgAllAnims[index].anims[anim].numFrames * fabs( (float)(bgAllAnims[index].anims[anim].frameLerp)",
            "set[anim].numFrames * fabs( (float)(set[anim].frameLerp)")
    replace(anim, "if( animIndex < 0 || animIndex > bgNumAllAnims )",
            "if( animIndex < 0 || animIndex >= bgNumAllAnims )")
    replace(anim, "animations = bgAllAnims[animIndex].anims;\n\n\t//No frames",
            "animations = BG_AnimSetForIndex(animIndex);\n\tif (!animations) return qfalse;\n\n\t//No frames")
    for ent in ("pEnt", "veh"):
        replace(predict, f"bgAllAnims[{ent}->localAnimIndex].anims", f"BG_AnimSetForIndex({ent}->localAnimIndex)")
