"""Stage native saber trails, visible surface sampling, body events and live previews."""
from pathlib import Path
import re
import shutil

SOURCE = Path(__file__).resolve().parents[1] / "development-source/character-effects"


def include(folder, *names):
    for name in names:
        src, dst = SOURCE / name, folder / name
        if not dst.is_file() or dst.read_bytes() != src.read_bytes():
            shutil.copyfile(src, dst)


def adjust(path, replacements):
    original = path.read_text(encoding="utf-8")
    text = original
    for before, after in replacements:
        if after in text:
            continue
        if text.count(before) != 1:
            raise ValueError(f"Unexpected anchor in {path}: {before[:70]}")
        text = text.replace(before, after, 1)
    if text != original:
        path.write_text(text, encoding="utf-8", newline="\n")


def stage_engine(tree):
    folder = Path(tree) / "codemp/client"
    include(folder, "st_fx_controls.h", "st_trail_draw.h", "fx_st_trail.inc", "st_trail_owner.h")
    adjust(folder/"FxPrimitives.h", [
        ("TVert\t\tmVerts[4];", "bool stEnhanced=false;\n\tint stBaseLife=0, stInterval=0;\n\tqhandle_t stMaterial=0;\n\tTVert\t\tmVerts[4];")])
    adjust(folder/"FxPrimitives.cpp", [
        ("fx->SetFlags(a->mSetFlags);", "fx->SetFlags(a->mSetFlags & ~ST_FX_LOCAL_SABER_TRAIL);"),
        ("void CTrail::Draw()\n{", '#include "fx_st_trail.inc"\nvoid CTrail::Draw()\n{\n'
         '    if (stEnhanced) { stTrailEngine::draw(*this,mTimeStart,theFxHelper.mTime,mTimeEnd); return; }'),
        ("FX_AddPrimitive(fx, a->mKillTime);", "FX_AddPrimitive(fx,stTrailEngine::prepare(*a,*fx));")])


def stage_renderer(tree, backend):
    folder = Path(tree) / "codemp" / backend
    include(folder, "st_body_sample.h", "tr_st_body_samples.inc")
    render = folder / "tr_ghoul2.cpp"
    text = render.read_text(encoding="utf-8")
    definition = re.search(r"^void RenderSurfaces\( ?CRenderSurface ?&RS[^;\n]*\).*?\n\{", text, re.M)
    if not definition:
        raise ValueError(f"No Ghoul2 surface submission in {render}")
    call = ("if (!ST_RenderCosmetic(RS,g2Info,ent,entityNum)) RenderSurfaces(RS,ent,entityNum);" if backend=="rd-rend2"
            else "if (!ST_RenderCosmetic(RS,ghoul2[i],ent)) RenderSurfaces(RS);")
    which = "modelList[j]" if backend=="rd-rend2" else "i"
    adjust(render, [
        (definition[0], '#include "tr_st_body_samples.inc"\n'+definition[0]),
        ("// don't add third_person objects if not viewing through a portal\n\t\tif ( !RS.personalModel )",
         "stBodySamples::capture(RS,surface,shader);\n\t\t// don't add third_person objects if not viewing through a portal\n\t\tif ( !RS.personalModel )"),
        (call, f"stBodySamples::begin(ent->e,{which},tr.refdef.time);\n\t\t{call}\n\t\tstBodySamples::active=nullptr;")])
    api = folder / "G2_API.cpp"
    definition = re.search(r"^void G2API_CollisionDetect\([^;{]+?\)\s*\{", api.read_text(encoding="utf-8"), re.M)
    if not definition:
        raise ValueError(f"No renderer surface query entry in {api}")
    hook = '''#include "st_body_sample.h"
void ST_QueryBodySurface(CollisionRecord_t *,const void *,int,int,int,int);
'''+definition[0]+'''
    if (traceFlags==ST_BODY_SAMPLE_QUERY) {
        unsigned start=(unsigned)(int)rayStart[1]|((unsigned)(int)rayStart[2]<<16);
        ST_QueryBodySurface(collRecMap,&ghoul2,frameNumber,(int)start,(int)rayStart[0],entNum);
        return;
    }'''
    adjust(api, [(definition[0], hook)])


def stage_trail_owner(tree):
    folder = Path(tree)/"codemp/cgame"
    include(folder, "st_trail_owner.h")
    cvars = folder/"cg_xcvar.h"
    if 'XCVAR_DEF( st_trailMode,' not in cvars.read_text(encoding="utf-8"):
        adjust(cvars, [("#undef XCVAR_DEF", 'XCVAR_DEF( st_trailMode, "-1", NULL, CVAR_ARCHIVE )\n#undef XCVAR_DEF')])
    players = folder/"cg_players.c"
    adjust(players, [
        ('#include "cg_local.h"', '#include "cg_local.h"\n#include "st_trail_owner.h"'),
        ("trap->FX_AddPrimitive(&fx);", "fx.mSetFlags |= ownerFlag;\n\t\t\t\t\t\ttrap->FX_AddPrimitive(&fx);")])
    text = players.read_text(encoding="utf-8")
    begin = text.index("\n{", text.index("void CG_AddSaberBlade(")) + 2
    end = text.index("\n}", begin)
    blade = text[begin:end]
    if "ST_TrailMode(" in blade:
        return
    if "CheckTrail:" not in blade or "JustDoIt:" not in blade or "ownerFlag" not in blade:
        raise ValueError(f"Unexpected saber blade function in {players}")
    blade = blade.replace("cg_saberTrail.integer", "trailMode")
    # Set the stencil render flag once for both custom and stock blades.
    blade = blade.replace("\t\tif (trailMode == 2 && cg_shadows.integer != 2 && cgs.glconfig.stencilBits >= 4)\n"
                          "\t\t\trenderfx |= RF_FORCEPOST;\n", "")
    blade = blade.replace("JustDoIt:", """JustDoIt:
	if (trailMode == 2 && cg_shadows.integer != 2 && cgs.glconfig.stencilBits >= 4)
		renderfx |= RF_FORCEPOST;""")
    owner = """
	// cent owns the blade even when scent is a thrown saber.
	const int ownerFlag = ST_TrailOwnerFlag(cent->currentState.eType == ET_PLAYER,
		cent->currentState.number, cg.clientNum, cg.demoPlayback,
		!cg.snap || (cg.snap->ps.pm_flags & PMF_FOLLOW));
	const int trailMode = ST_TrailMode(ownerFlag, st_trailMode.integer, cg_saberTrail.integer);"""
    players.write_text(text[:begin]+owner+blade+text[end:],encoding="utf-8",newline="\n")


def stage_cgame(tree):
    stage_trail_owner(tree)
    folder = Path(tree)/"codemp/cgame"
    include(folder, "st_fx_controls.h", "st_body_sample.h", "st_body_draw.inc", "cg_st_body.inc")
    adjust(folder/"cg_xcvar.h", [("#undef XCVAR_DEF", '''#include "st_fx_controls.h"
#define ST_BODY_CVAR(field,name,def,lo,hi) XCVAR_DEF(name,#def,NULL,CVAR_ARCHIVE)
ST_BODY_CONTROLS(ST_BODY_CVAR)
#undef ST_BODY_CVAR
#undef XCVAR_DEF''')])
    path = folder/"cg_ents.c"
    adjust(path, [
        ("void CG_Disintegration(centity_t *cent, refEntity_t *ent)",
         '#include "cg_st_body.inc"\nvoid CG_Disintegration(centity_t *cent, refEntity_t *ent)'),
        ("ent->endTime = cent->dustTrailTime;",
         "ent->endTime = cent->dustTrailTime;\n\tif (ST_EnhancedBody(cent,ent,cent->dustTrailTime,0)) return;"),
        ("int tMult = curTimeDif*0.08;", "int tMult = curTimeDif*0.08;\n\t\t\tif (ST_EnhancedBody(cent,&ent,cent->bodyFadeTime-60000,1)) return;")])
    adjust(folder/"cg_localents.c", [
        ("void\tCG_InitLocalEntities( void ) {", "extern void ST_ClearBodyParticles(void);\nextern void ST_FinishBodyParticles(void);\n"
          "void\tCG_InitLocalEntities( void ) {\n\tST_ClearBodyParticles();"),
        ("void CG_AddLocalEntities( void ) {", "void CG_AddLocalEntities( void ) {\n\tST_FinishBodyParticles();")])


def stage_ui(tree):
    folder = Path(tree)/"codemp/ui"
    workbench=folder/"ui_st_workbench.inc"
    if "{386,391,111,23}" in workbench.read_text():
        adjust(workbench,[("{386,391,111,23}","{324,391,98,23}")])
    include(folder, "st_fx_controls.h", "st_trail_draw.h", "st_blade_fx.h", "ui_st_trails.inc",
            "st_body_sample.h", "st_body_draw.inc", "ui_st_body_preview.inc")
    adjust(folder/"ui_st_workbench.inc", [
        ("SWB_Hand, SWB_Stances, SWB_Combat\n", "SWB_Hand, SWB_Stances, SWB_Combat, SWB_Trails\n"),
        ('#include "ui_st_crystal_controls.inc"', '#include "ui_st_crystal_controls.inc"\n#include "ui_st_trails.inc"'),
        ("if (!swb.child)\n\t\t\tswb.menu = NULL;", "trailMenu::editor.open=false;\n\t\tif (!swb.child)\n\t\t\tswb.menu = NULL;"),
        ("SWB_Start(menu);\n\tswbControls.clear();", "SWB_Start(menu);\n\tif (trailMenu::editor.open) {trailMenu::paint(menu);return true;}\n\tswbControls.clear();"),
        ('"Combat styles", SWB_Combat);', '"Combat styles", SWB_Combat);\n\tSWB_Button({324,391,98,23},"Saber trails",SWB_Trails);'),
        ("case SWB_Editor:", "case SWB_Trails: trailMenu::start(); break;\n\tcase SWB_Editor:"),
        ("static bool SWB_Mouse()\n{", "static bool SWB_Mouse()\n{\n\tif (trailMenu::editor.open && SWI_Menu(Menu_GetFocused())) return trailMenu::mouse();"),
        ("static bool SWB_Key(int key, qboolean down)\n{", "static bool SWB_Key(int key, qboolean down)\n{\n\tif (trailMenu::editor.open && SWI_Menu(Menu_GetFocused())) return trailMenu::key(key,down);")])
    adjust(folder/"ui_saber.c", [
        ("void UI_SaberDrawBlade( itemDef_t *item,", "extern void ST_PreviewTrailBlade(int,int,const vec3_t,const vec3_t,float,int,int,float,int);\nvoid UI_SaberDrawBlade( itemDef_t *item,"),
        ("if (bladeNum < MAX_BLADES && ST_CrystalParse(crystal, colors) && colors[bladeNum] >= 0 &&",
         "const bool parsed=ST_CrystalParse(crystal,colors)!=0;\n\tif (workbench && bladeNum>=0 && bladeNum<MAX_BLADES)\n"
         "\t\tST_PreviewTrailBlade(slot,bladeNum,bladeOrigin,axis[0],bladeLength,parsed?colors[bladeNum]:-1,bladeColor,bladeRadius,(int)trap->Cvar_VariableValue(\"ui_st_bladeGlow\"));\n"
         "\tif (bladeNum < MAX_BLADES && parsed && colors[bladeNum] >= 0 &&")])
    adjust(folder/"ui_st_setup.inc", [('#include "ui_st_preview_room.inc"', '#include "ui_st_preview_room.inc"\n#include "ui_st_body_preview.inc"')])
    # Upgrade already-staged 1.21 trees as well as fresh generated menus.
    old_body='''    listTop=top;
    const int bodyStyle=index("st_disintegrateStyle");
    if (bodyStyle>=0 && page(ssSettings[bodyStyle])==p) {
        bodyPreview::draw(left+4,top,246,93);
        const char *camera[]={"Orbit left","Orbit right","Zoom out","Zoom in"};
        for (int n=0;n<4;++n)
            choice(left+258+(n%2)*82,top+19+(n/2)*29,79,23,camera[n],bodyPreview::OrbitLeft+n,0,false);
        listTop=top+100;
    }'''
    actions=folder/"ui_st_section_actions.inc"
    if "bodyPreview::click(h.id)" in actions.read_text():
        adjust(actions,[("bodyPreview::click(h.id)","bodyPreview::click(h)")])
    adjust(actions,[("static bool click(const stcHit_t &h) {",
            "static bool click(const stcHit_t &h) {\n    if (bodyPreview::click(h)) return true;")])
    draw=folder/"ui_st_section_draw.inc"
    adjust(draw,[(old_body if old_body in draw.read_text() else "    listTop=top;", '''    listTop=top;
    const int bodyStyle=index("st_disintegrateStyle");
    if (bodyStyle>=0 && page(ssSettings[bodyStyle])==p) {
        bodyPreview::draw(left+4,top,272,126);
        const float x=left+284,w=right-x-4;
        bodyPreview::cameraSlider(bodyPreview::Orbit,x,top+5,w);
        bodyPreview::cameraSlider(bodyPreview::Zoom,x,top+40,w);
        choice(x,top+78,w,22,"Replay effect",bodyPreview::Replay,0,false);
        if (SSUI_Call(101,bodyStyle).number==10) {
            const char *const styles[]={"Classic","Ash","Energy fragments","Hologram","Burning embers",
                "Electrical","Plasma","Force","Pixel fragments","Dark energy"};
            SCUI_Label(x,top+105,w,.52f,styles[bodyPreview::event.style],scuMuted);
        }
        listTop=top+132;
    }''')])
    adjust(folder/"ui_st_setup.inc", [
        ("static void SSUI_Mouse(){","static void SSUI_Mouse(){bodyPreview::move();"),
        ("if(!SSUI_IsMenu())return qfalse;if(!ssui.active)SSUI_Start();",
         """if(!SSUI_IsMenu())return qfalse;if(!ssui.active)SSUI_Start();
 if(setupPreview::manual){
    if(down && (key==A_ESCAPE||key==A_JOY1||key==A_ENTER||key==A_MOUSE1||key==A_JOY0))setupPreview::release();
    return qtrue;
 }
 if(bodyPreview::key(key,down))return qtrue;"""),
        ("int id=h.id;ssui.focus=id;","int id=h.id;ssui.focus=id;\n if(id==4863){setupPreview::inspect();return;}")])
    adjust(folder/"ui_st_setup_draw.inc",[
        ('SCUI_Button(188,443,96,22,"Saved Configs",2904,0,0,qfalse);',
         '''SCUI_Button(188,443,96,22,"Saved Configs",2904,0,0,qfalse);
  if (ssui.tab==0 && RUI_Connected() && setupNav::activeRenderer())
      SCUI_Button(291,443,111,22,"Live preview",4863,0,0,qfalse);''')])
    adjust(folder/"ui_main.c",[("setupPaint::Layer menuLayer(menuOpacity);",
           "if (trailMenu::liveView()) return;\n setupPaint::Layer menuLayer(menuOpacity);")])
    # Reserve the entire right column for Crystal and JA+ blade options.
    adjust(folder/"ui_st_workbench.inc", [
        ("{23, 391, 133, 23}","{23, 391, 103, 23}"),
        ("{163, 391, 78, 23}","{131, 391, 71, 23}"),
        ("{248, 391, 129, 23}","{207, 391, 112, 23}")])
