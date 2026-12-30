"""Apply the shared FPS and lagometer layout to the three Windows client games."""
from pathlib import Path
from shutil import copyfile

LAYOUT = Path(__file__).resolve().parents[1] / "development-source/compatibility/st_hud_layout.h"


def replace_once(source, old, new):
    if source.count(old) != 1:
        raise ValueError("Unexpected client HUD source at " + old.splitlines()[0])
    return source.replace(old, new)


def stage(tree):
    copyfile(LAYOUT, tree / "codemp/qcommon" / LAYOUT.name)
    stage_base(tree)
    draw = tree / "codemp/cgame/cg_draw.c"
    source = draw.read_text()
    native = "ST_DrawCombatHud();" in source
    if native:
        hud = draw.with_name("cg_sabertrials_hud.inc")
        layout = hud.read_text()
        old = 'ST_HudFitText(x + (10 + 57*(slot%2))*s, y + (6 + 12*(slot/2))*s, 9*s, 53*s,'
        if old in layout:
            # The stroke atlas has upper-case letters and a few lower-case
            # score glyphs. Keep all six team names inside the beveled frame.
            hud.write_text(replace_once(layout, old, '''Q_strupr(number);
            ST_HudFitText(x + (23 + 47*(slot%2))*s, y + (7 + 12*(slot/2))*s, 8*s, 42*s,'''))
    if not native:
        table = draw.with_name("cg_xcvar.h")
        before = table.read_text()
        if "XCVAR_DEF( st_hudScale," not in before:
            table.write_text(replace_once(before, "XCVAR_DEF( cg_lagometer,",
                        'XCVAR_DEF( st_hudScale, "100", NULL, CVAR_ARCHIVE )\nXCVAR_DEF( cg_lagometer,'))
    elif "float teamHeight = 0;" in source:
        start = source.index("            float teamHeight = 0;")
        end = source.index(" - 8);", start) + len(" - 8);")
        source = source[:start] + """            const int teams = cgs.tffaCount > 2 ? cgs.tffaCount :
                (cgs.gametype >= GT_TEAM && cgs.gametype != GT_SIEGE ? 2 : 0);
            ST_DrawHudScore(ST_HudScoreTop(ST_HudScale(), teams) - 8);""" + source[end:]
        draw.write_text(source)
    if "ST_HudGraphBottom(" in source:
        return
    start = source.index("    float bottom = 358;")
    end = source.index("    CG_FillRect(ax, ay,", start)
    measure = ("ST_HudGraphBottom(st_hudStyle.integer, ST_HudScale())" if native
               else "ST_HudGraphBottom(stCommunityHudStyle.integer, st_hudScale.value * .01f)")
    source = source[:start] + f"""    const float bottom = {measure};
    aw = ST_HUD_GRAPH_WIDTH;
    ah = ST_HUD_GRAPH_HEIGHT;
    ax = ST_HUD_INSET * pixelWidth;
    ay = bottom - ah;
""" + source[end:]
    source = replace_once(source, '#include "cg_local.h"', '#include "cg_local.h"\n#include "qcommon/st_hud_layout.h"')
    draw.write_text(source)


def stage_base(tree):
    folder = tree / "codemp/cgame"
    draw = folder / "cg_draw.c"
    source = draw.read_text()
    if "CG_Text_Width(s, fpsScale, FONT_MEDIUM)" in source:
        return
    native = "ST_DrawCombatHud();" in source
    start = source.index("static float CG_DrawFPS(")
    end = source.index("\n}", start)
    fps = source[start:end]
    fps = replace_once(fps, "const int\t\txOffset = 0;", "const float fpsScale = 0.64f;")
    fps = replace_once(fps, '''s = va( "%ifps", fps );
	w = CG_DrawStrlen( s ) * BIGCHAR_WIDTH;

	CG_DrawBigString( 635 - w + xOffset, y + 2, s, 1.0F);

	return y + BIGCHAR_HEIGHT + 4;''', '''s = va("%d FPS", fps);
	w = CG_Text_Width(s, fpsScale, FONT_MEDIUM);
	CG_Text_Paint(SCREEN_WIDTH - 5 - w, y + 2, fpsScale, colorWhite, s, 0, 0, ITEM_TEXTSTYLE_SHADOWED, FONT_MEDIUM);
	return y + CG_Text_Height(s, fpsScale, FONT_MEDIUM) + 4;''')
    source = source[:start] + fps + source[end:]

    start = source.index("static void CG_DrawLagometer(")
    end = source.index("\n}", start)
    graph = source[start:end]
    graph = replace_once(graph, "int\t\ta, x, y, i;", "int\t\ta, i;")
    style = "st_hudStyle" if native else "stCommunityHudStyle"
    scale = "ST_HudScale()" if native else "Com_Clamp(.75f, 1.25f, atof(scaleText) * .01f)"
    query = "" if native else '''
        char scaleText[16];
        trap->Cvar_VariableStringBuffer("st_hudScale", scaleText, sizeof(scaleText));'''
    graph = replace_once(graph, '''x = 640 - 48;
	y = 480 - 144;

	trap->R_SetColor( NULL );
	CG_DrawPic( x, y, 48, 48, cgs.media.lagometerShader );

	ax = x;
	ay = y;
	aw = 48;
	ah = 48;''', f'''const vec4_t graphBg = {{.025f, .05f, .065f, .77f}};
    const float pixelWidth = cgs.screenXScale > 0 ? cgs.screenYScale / cgs.screenXScale : 1;
    float bottom = 358;  // Above the classic circular health meter.
    if ({style}.integer == 1) {{{query}
        bottom = 467 - 53 * {scale} - 6;
    }}
    aw = 48;  // One column per sample on every aspect ratio.
    ah = 24;
    ax = 5 * pixelWidth;
    ay = bottom - ah;
    CG_FillRect(ax, ay, aw * pixelWidth, ah, graphBg);''')
    # Stock and the native HUD differ by one column in the original graph.
    for old in ("ax + aw - 1 - a,", "ax + aw - a,"):
        graph = graph.replace(old, "ax + (aw - 1 - a) * pixelWidth,")
    if graph.count("(aw - 1 - a) * pixelWidth") != 4:
        raise ValueError("Unexpected lagometer sample drawing")
    graph = graph.replace(", 1, v, 0, 0, 0, 0,", ", pixelWidth, v, 0, 0, 0, 0,")
    graph = graph.replace(", 1, range, 0, 0, 0, 0,", ", pixelWidth, range, 0, 0, 0, 0,")
    graph = replace_once(graph, 'CG_DrawBigString( ax, ay, "snc", 1.0 );',
                         'CG_Text_Paint(ax, ay, .52f, colorWhite, "snc", 0, 0, ITEM_TEXTSTYLE_SHADOWED, FONT_MEDIUM);')
    source = source[:start] + graph + source[end:]

    if native:
        original = "if (st_hudStyle.integer == 1) y = ST_DrawHudScore(y);"
        source = replace_once(source, original, '''if (st_hudStyle.integer == 1) {
        if (cg.snap->ps.persistant[PERS_TEAM] == TEAM_SPECTATOR) {
            y = ST_DrawHudScore(y);
        } else {
            float teamHeight = 0;
            if (cgs.tffaCount > 2) teamHeight = 16 + 12 * ((cgs.tffaCount + 1) / 2);
            else if (cgs.gametype >= GT_TEAM && cgs.gametype != GT_SIEGE) teamHeight = 33;
            ST_DrawHudScore(467 - (55 + 33 + teamHeight) * ST_HudScale() - 8);
        }
    }''')
        hud = folder / "cg_sabertrials_hud.inc"
        layout = hud.read_text()
        old = "right = 640 / ST_HudAspect() - 4;"
        if old in layout:
            hud.write_text(replace_once(layout, old, "right = 640 / ST_HudAspect() - 5;"))
    draw.write_text(source)
