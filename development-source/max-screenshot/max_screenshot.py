"""Add screenshot_max, one picture in the best quality, to the Vulkan renderer.

  python max_screenshot.py <Source folder>   apply to an extracted Windows source kit

The project's own renderer build calls stage() instead. Motion blur and the soft effects have
to be there first. The idea comes from DevoJK's fullrender by Devoted; see st_max_screenshot.inc.
"""
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "soft-effects"))
import soft_effects  # noqa: E402

MODULE = HERE / "st_max_screenshot.inc"

EDITS = [
    ("vk_local.h", "// soft and lit effects (st_soft_effects.inc)\n",
     "// screenshot_max (st_max_screenshot.inc)\n"
     "void		ST_MaxShotRegister( void );\nvoid		ST_MaxShot_f( void );\nqboolean	ST_MaxShotPhoto( void );\n"
     "void		ST_MaxShotBeginFrame( void );\nvoid		ST_MaxShotEndFrame( void );\nvoid		ST_MaxShotCollect( void );\n"
     "void		ST_MaxShotEnd( void );\nqboolean	ST_MaxShotFrozen( void );\nvoid		ST_MaxShotJitter( void );\n"
     "void		ST_MaxShotJitter2D( float *mvp );\n\n// soft and lit effects (st_soft_effects.inc)\n"),
    ("vk_dynamic_glow.cpp", '#include "st_soft_effects.inc"\n', '#include "st_soft_effects.inc"\n#include "st_max_screenshot.inc"\n'),
    ("tr_local.h", "	SCREENSHOT_AVI = 1 << 3 // take video frame",
     "	SCREENSHOT_AVI = 1 << 3, // take video frame\n	SCREENSHOT_ST_MAX = 1 << 4 // one pass of screenshot_max"),
    ("tr_init.cpp", "    ST_SoftEffectsRegister();\n", "    ST_SoftEffectsRegister();\n    ST_MaxShotRegister();\n"),
    ("tr_init.cpp", "	{ \"screenshot_tga\",		R_ScreenShot_f },\n",
     "	{ \"screenshot_tga\",		R_ScreenShot_f },\n	{ \"screenshot_max\",		ST_MaxShot_f },\n"),
    ("tr_init.cpp", "	else if (Q_stricmp(ri.Cmd_Argv(0), \"screenshot_png\") == 0) {\n",
     "	else if (Q_stricmp(ri.Cmd_Argv(0), \"screenshot_png\") == 0) {\n		if (ST_MaxShotPhoto())\n			return;\n"),
    ("tr_init.cpp", "	R_ShutdownWorldEffects();\n	R_ShutdownFonts();\n", "	ST_MaxShotEnd();\n	R_ShutdownWorldEffects();\n	R_ShutdownFonts();\n"),
    ("tr_cmds.cpp", "	glState.finishCalled = qfalse;\n\n	ResetGhoul2RenderableSurfaceHeap();",
     "	glState.finishCalled = qfalse;\n\n	ST_MaxShotBeginFrame();\n	ResetGhoul2RenderableSurfaceHeap();"),
    ("tr_cmds.cpp", "	cmd->commandId = RC_SWAP_BUFFERS;\n", "	cmd->commandId = RC_SWAP_BUFFERS;\n\n	ST_MaxShotEndFrame();\n"),
    ("tr_backend.cpp", "	backEnd.viewParms = cmd->viewParms;\n\n	backEnd.hasGlowSurfaces = qfalse;",
     "	backEnd.viewParms = cmd->viewParms;\n	ST_MaxShotJitter();\n\n	backEnd.hasGlowSurfaces = qfalse;"),
    ("tr_backend.cpp", "		if (backEnd.screenshotMask & SCREENSHOT_AVI) {\n",
     "		if (backEnd.screenshotMask & SCREENSHOT_ST_MAX) {\n			ST_MaxShotCollect();\n		}\n		if (backEnd.screenshotMask & SCREENSHOT_AVI) {\n"),
    ("vk_shade_geometry.cpp", "		mvp[12] = -1.0f; mvp[13] = -1.0f; mvp[14] = 0.0f; mvp[15] = 1.0f;\n#endif\n",
     "		mvp[12] = -1.0f; mvp[13] = -1.0f; mvp[14] = 0.0f; mvp[15] = 1.0f;\n#endif\n		ST_MaxShotJitter2D( mvp );\n"),
    ("tr_WorldEffects.cpp", "	mSecondsElapsed = (mMillisecondsElapsed / 1000.0f);\n",
     "	if (ST_MaxShotFrozen())\n	{\n		mMillisecondsElapsed = 0.0f;\n	}\n	mSecondsElapsed = (mMillisecondsElapsed / 1000.0f);\n"),
]

CREDITS = ("CREDITS.txt", "\nCombat HUDs and cosmetics\n",
           "\nMax-quality screenshots\n-----------------------\nThe idea of one command that takes a picture in the best quality comes from Devoted's\n"
           "DevoJK (fullrender). The code is our own.\nhttps://github.com/DevoAG/DevoJK\n\nCombat HUDs and cosmetics\n")

SCREENSHOT_KEY = '{"Screenshot","screenshot_png","Camera / UI","Save a PNG screenshot",0},'
BEST_KEY = ('{"Best-quality screenshot","screenshot_max","Camera / UI",'
            '"Take one picture in the best quality (Vulkan)",0},')


def edited(folder):
    return soft_effects.edited(folder, EDITS, MODULE.name)


def stage(folder):
    """Add screenshot_max to a prepared rd-vulkan folder. Running it again changes nothing."""
    folder = Path(folder)
    for path, data in edited(folder).items():
        path.write_bytes(data)
    shutil.copyfile(MODULE, folder / MODULE.name)


def apply(root):
    root = Path(root)
    renderer = root / soft_effects.RENDERER
    changed = edited(renderer)
    if not changed:
        raise SystemExit("screenshot_max is already there. Nothing was changed.")
    credits = root / CREDITS[0]
    changed[credits] = soft_effects.replace(credits.read_bytes().decode("latin-1"), *CREDITS[1:], CREDITS[0]).encode("latin-1")
    changed.update(soft_effects.setup_rows(root, '"r_smokeLight"', ("r_maxShotPhotoMode", "r_maxShotScale")))
    for part in ("engine", "ui"):
        path = root / f"overlays/{part}/codemp/ui/st_controls_catalog.h"
        text = path.read_bytes().decode("latin-1")
        changed[path] = soft_effects.replace(text, SCREENSHOT_KEY, SCREENSHOT_KEY + BEST_KEY, path.name).encode("latin-1")
    changed[renderer / MODULE.name] = MODULE.read_bytes()
    changed.update(soft_effects.kit_sources(root, "max-screenshot"))
    soft_effects.save(root, changed)
    print(f"screenshot_max added to {root} ({len(changed)} files)")


if __name__ == "__main__":
    if len(sys.argv) != 2 or sys.argv[1].startswith("-"):
        raise SystemExit(__doc__)
    apply(sys.argv[1])
