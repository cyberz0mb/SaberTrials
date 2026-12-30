"""Integrate the character turntable into an already prepared Saber Trials UI source kit."""
from argparse import ArgumentParser
from pathlib import Path
from shutil import copyfile

HERE = Path(__file__).resolve().parent


def update(path, edits):
    original = path.read_bytes()
    text = original.decode("utf-8").replace("\r\n", "\n")
    for old, new in edits:
        if new in text:
            continue
        if text.count(old) != 1:
            raise ValueError(f"{path.name}: expected one {old[:75]!r}")
        text = text.replace(old, new)
    if b"\r\n" in original:
        text = text.replace("\n", "\r\n")
    if text.encode("utf-8") != original:
        path.write_bytes(text.encode("utf-8"))


def profile(path):
    update(path, [
        ("static void SPUI_BeforePaint(){", "static void ST_ProfileStagePrepareEditor();\nstatic void SPUI_BeforePaint(){\n ST_ProfileStagePrepareEditor();"),
        ("static void SPUI_Mouse(){", "static void ST_ProfileStageMouse();\nstatic void SPUI_Mouse(){\n ST_ProfileStageMouse();"),
        ("  if(spui.modal||spName.active)item->window.flags &= ~flags;else item->window.flags|=flags;",
         "  item->window.flags &= ~flags; // The shared stage owns the single visible actor."),
        ('#include "ui_st_profile_actions.inc"', '#include "ui_profile_stage.inc"\n#include "ui_st_profile_actions.inc"'),
        (" if(spName.active){SPN_Key(key,down);return qtrue;}",
         " if(spName.active){SPN_Key(key,down);return qtrue;}\n if(profileStage::key(key,down))return qtrue;"),
    ])
    source = path.read_text(encoding="utf-8")
    start = source.index(' else if(op=="sample"){')
    finish = source.index(' else if(op=="previewmissing")',start)
    missing = next(line for line in source.splitlines() if 'else if(op=="assertunavailable")' in line)
    update(path,[(source[start:finish],''' else if(op=="sample"){
  if(!profileStage::actor.g2)fail("animation instance missing");
  else {
   float frame=0,speed=0;int first=0,last=0,flags=0;
   trap->G2API_GetBoneAnim(profileStage::actor.g2,"model_root",uiInfo.uiDC.realTime,&frame,&first,&last,&flags,&speed,nullptr,0);
   Com_Printf("ST_PROFILE_ANIM frame=%.3f yaw=%.3f loop=%d\\n",frame,profileStage::camera.yaw,(flags&BONE_ANIM_OVERRIDE_LOOP)!=0);
  }
 }
'''),(missing,' else if(op=="assertunavailable"){if(SPUI_Var("ui_stProfilePreviewAvailable")!="0" || profileStage::actor.g2)fail("stale preview survived failed load");}')])


def profile_actions(path):
    update(path, [
        ("static void SPUI_Click(int id,int arg){", "static void SPUI_Click(int id,int arg){\n if(profileStage::click(id))return;"),
    ])


def profile_draw(path):
    update(path, [
        ("static void SPUI_Draw(){", "static void SPUI_Draw(){\n if(ST_ProfileStageCharacterEditor())return;"),
        ("if(emui.editing){EM_DrawEditor();return;}", "if(emui.editing){ST_ProfileStageEmotes();return;}"),
        ("if(outfits.open){ST_OutfitPage();return;}",
         "if(outfits.open){ST_OutfitPage();ST_ProfileStagePanel(386,92,232,251,spui.draft.value.model.c_str());return;}"),
        (' RUI_Control(466,150,152,194,"panel",false,false);',
         ' ST_ProfileStagePanel(462,147,156,201,spui.draft.value.model.c_str());'),
        (' if(SPUI_Var("ui_stProfilePreviewAvailable")=="0")SCUI_Fit(470,250,144,.51f,"Preview unavailable",scuMuted);',
         ' if(profileStage::camera.controlsOpen)profileStage::controls(466,376,152);\n else {'),
        (' SPUI_Button(325,447,94,18,"Cosmetics",718);',
         ' }\n SPUI_Button(246,447,73,18,"Camera",743,0,profileStage::camera.controlsOpen);\n SPUI_Button(325,447,94,18,"Cosmetics",718);'),
        ("spui.wide?157:99,451,162,.45f", "spui.wide?157:99,451,spui.wide?85:144,.45f"),
        ("spui.wide?157:99,451,162,.46f", "spui.wide?157:99,451,spui.wide?85:144,.46f"),
    ])


def main_shell(path):
    source = path.read_text(encoding="utf-8")
    # Accept both the original menu checkpoint and a staged profile shell.
    brand = HERE.parent / "saber-workbench"
    for name in ("ui_st_brand.inc", "st_brand.h"):
        copyfile(brand / name, path.parent / name)
    if '#include "ui_st_brand.inc"' not in source:
        source = source.replace('#include "st_main_geometry.h"', '#include "st_main_geometry.h"\n#include "ui_st_brand.inc"')
    for anchor in (' ST_DrawBrand(401, 27, 366, 238, .94f);', ' ST_DrawBrand(291, 101, 250, 170, .82f);',
                   ' RUI_Image("logo",180,28,280,85);', ' RUI_Image("logo",182,122,222,72);'):
        source = source.replace(anchor, ' ST_DrawMenuTitle();')
    panel = ' ST_ProfileStagePanel(427,92,189,324);'
    source = source.replace(' ST_ProfileStagePanel(427,92,189,324,nullptr,true);',panel)
    if panel not in source:
        source = source.replace(' ST_DrawMenuTitle();', ' ST_DrawMenuTitle();\n' + panel)
    # An older staged menu placed the renderer/resolution between the footer labels.
    if ' char backend[64];' in source:
        start = source.index(' char backend[64];')
        end = source.index(' char motion[80];', start)
        source = source[:start] + source[end:]
    if source.count(' ST_DrawMenuTitle();') != 1 or source.count(panel) != 1:
        raise ValueError("Unexpected main menu layout")
    path.write_text(source, encoding="utf-8", newline="\n")


def stage(tree, hooks=True):
    ui = tree / "codemp/ui"
    copyfile(HERE / "ui_profile_stage.inc", ui / "ui_profile_stage.inc")
    profile(ui / "ui_st_profile.inc")
    profile_actions(ui / "ui_st_profile_actions.inc")
    profile_draw(ui / "ui_st_profile_draw.inc")
    main_shell(ui / "ui_st_main.inc")
    if hooks:
        update(ui / "ui_main.c", [
            ("namespace setupRoom { static void shutdown(); }",
             "namespace setupRoom { static void shutdown(); }\nstatic void ST_ProfileStageShutdown();"),
            ("    setupRoom::shutdown();", "    setupRoom::shutdown();\n    ST_ProfileStageShutdown();"),
        ])
        # The old menu item's animation and skin are no longer needed. Keep its
        # native name-field sizing and allow unmodified retail UI paths to run.
        update(ui / "ui_sabertrials_profile.inc", [
            ("\tST_UIProfileNameField(menu);", "\tST_UIProfileNameField(menu);\n\tif (!ST_ClassicLayout()) return;"),
        ])


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("tree", type=Path)
    parser.add_argument("--no-host-hooks", action="store_true")
    args = parser.parse_args()
    stage(args.tree, not args.no_host_hooks)
