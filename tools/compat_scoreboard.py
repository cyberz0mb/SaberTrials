"""Stage the native scoreboard artwork, layout and painter for bundled classic cgames."""
from pathlib import Path
from shutil import copyfile
from zipfile import ZipFile


ROOT = Path(__file__).resolve().parents[1]


def stage_font_resources(tree):
    win = tree / "codemp/win32"
    folder = win / "hud-fonts"
    folder.mkdir(exist_ok=True)
    font_names = sorted(f"{family}_sharp{level}.{ext}" for family in ("arialnb", "ergoec", "ocr_a")
                        for level in (1, 2) for ext in ("fontdat", "png"))
    font_names += ["st_game_chars.png", "st_game_digits.png"]
    resources, table = [], []
    for index, name in enumerate(font_names, 6200):
        copyfile(ROOT / "assets/hud-fonts" / name, folder / name)
        resources.append(f'{index} RCDATA "hud-fonts/{name}"')
        table.append(f'{{"fonts/{name}",{index}}},')
    (tree / "codemp/client/hud_font_resources.inc").write_text("\n".join(table))
    rc = win / "openjk.rc"
    existing = rc.read_text().splitlines()
    missing = [line for line in resources if line not in existing]
    if missing:
        with rc.open("a") as f:
            f.write("\n" + "\n".join(missing) + "\n")


def stage_engine(tree):
    stage_font_resources(tree)
    files = tree / "codemp/qcommon/files.cpp"
    source = files.read_text()
    anchor = '\tCom_DPrintf ("Can\'t find %s\\n", filename);'
    if source.count(anchor) != 1:
        raise ValueError("Expected the normal filesystem search to complete before HUD fallback")
    files.write_text(source.replace(anchor, """#ifndef DEDICATED
    // Only built-in glyphs and scoreboard art can be returned here. Preserve
    // the normal mod, user and pure-pack lookup order above.
    extern const byte *CL_HudPresentationFile(const char *, int *);
    int hudLength = 0;
    if (const byte *data = CL_HudPresentationFile(filename, &hudLength)) {
        auto &handle = fsh[*file];
        handle.presentation = data;
        handle.cursor = 0;
        handle.fileSize = hudLength;
        Q_strncpyz(handle.name, filename, sizeof(handle.name));
        return hudLength;
    }
#endif
""" + anchor))


def stage_module(tree, archive):
    from observed_scores import stage
    cg = tree / "codemp/cgame"
    ui = tree / "codemp/ui"
    for name in ("st_presentation_draw.inc", "st_presentation_policy.inc"):
        copyfile(ROOT / "development-source/bot-roles/codemp/ui" / name, ui / name)
    stage_team_order(ui)
    stage_live_team_scores(cg)
    copyfile(ROOT / "development-source/bot-roles/codemp/ui/st_score_stats.h", ui / "st_score_stats.h")
    stage_score_rows(cg)
    native = (ROOT / "development-source/client-game/codemp/cgame/cg_sabertrials_presentation.inc").read_text()
    painter = native[native.index("static void STP_CGFill"):native.index("void ST_ScorePage_f")]
    (cg / "st_classic_scoreboard.inc").write_text(
        '#include "ui/st_presentation_draw.inc"\nstatic float stpFade = 1;\nstatic int stpOpened, stpVisible;\n'
        + painter + (ROOT / "development-source/compatibility/classic_scoreboard.inc").read_text())

    with ZipFile(archive) as z:
        name, = (n for n in z.namelist() if n.endswith("/codemp/cgame/cg_scoreboard.c"))
        source = z.read(name).decode().replace("\r\n", "\n")
        draw_source = z.read(name.replace("cg_scoreboard.c", "cg_draw.c")).decode().replace("\r\n", "\n")
    for old, new in [
        ("static void CG_DrawSpectator(void)", "extern qboolean ST_UsePersonalScoreboard(void);\nstatic void CG_DrawSpectator(void)"),
        ("\t\tCG_DrawSpectator();", "\t\tif (!cg.showScores || !ST_UsePersonalScoreboard()) CG_DrawSpectator();"),
        ("if ( !CG_DrawFollow() )", "if ((!cg.showScores || !ST_UsePersonalScoreboard()) && !CG_DrawFollow())"),
    ]:
        if draw_source.count(old) != 1:
            raise ValueError("Unexpected classic spectator HUD entry point")
        draw_source = draw_source.replace(old, new)
    (cg / "cg_draw.c").write_text(draw_source)
    entry = "qboolean CG_DrawOldScoreboard( void ) {"
    draw = "\t// fragged by ... line"
    if source.count(entry) != 1 or source.count(draw) != 1:
        raise ValueError("Classic scoreboard entry points changed")
    before, body = source.split(entry)
    body = body.replace("return qfalse;", "stpVisible = 0;\n\t\treturn qfalse;")
    body = body.replace(draw, """    if (ST_DrawClassicConnectionBoard(fadeColor[3])) {
        if (++cg.deferredPlayerLoading > 10) CG_LoadDeferredPlayers();
        return qtrue;
    }

""" + draw)
    (cg / "cg_scoreboard.c").write_text(before + '#include "st_classic_scoreboard.inc"\n' + entry + body)
    stage(tree)


def stage_live_team_scores(cg):
    from rcon_menu import inject
    for index in (0, 1):
        score = f"cgs.scores{index + 1}"
        anchor = score + " = atoi( str );"
        inject(cg / "cg_servercmds.c", anchor, anchor +
               f"\n\t\tif (cgs.gametype >= GT_TEAM && *str && {score} != SCORE_NOT_PRESENT) cg.teamScores[{index}] = {score};")


def stage_team_order(ui):
    from rcon_menu import inject
    policy = ui / "st_presentation_policy.inc"
    old = "for(team=0;team<4;team++)for(i=0;i<limit;i++)if(b->rows[i].team==team)out[n++]=i;"
    new = """const int blueFirst = b->teams && b->blue > b->red;
 int groups[] = {0, blueFirst ? 2 : 1, blueFirst ? 1 : 2, 3};
 for(team=0;team<4;team++)for(i=0;i<limit;i++)if(b->rows[i].team==groups[team])out[n++]=i;"""
    inject(policy, old, new)
    draw = ui / "st_presentation_draw.inc"
    old = 'snprintf(text,sizeof(text),"RED %d     /     BLUE %d",b->red,b->blue);'
    inject(draw, old, 'if(b->blue>b->red)snprintf(text,sizeof(text),"BLUE %d     /     RED %d",b->blue,b->red);else ' + old)


def stage_score_rows(cg):
    local = cg / "cg_local.h"
    fields = local.read_text()
    if "stTffaScoreStats" not in fields:
        anchor = "} score_t;"
        if fields.count(anchor) != 1:
            raise ValueError("Unexpected compatibility score structure")
        local.write_text(fields.replace(anchor, "\tint stMatchKills, stMatchDeaths;\n"
                                               "\tqboolean stTffaScoreStats;\n" + anchor))

    path = cg / "cg_servercmds.c"
    source = path.read_text()
    if "ST_TffaScoreStride" in source:
        return
    start = source.index("#define SCORE_OFFSET (14)")
    end = source.index("\n/*", start)
    original = source[start:end]
    header_end = original.index("\tcg.teamScores[0]")
    body = original[header_end:].replace("i*SCORE_OFFSET", "i*stride")
    tail = "\n\t\tif ( cg.scores[i].client < 0"
    if body.count(tail) != 1:
        raise ValueError("Unexpected compatibility scores parser")
    body = body.replace(tail, """
		if ( stride == 18 ) {
			cg.scores[i].stMatchKills = atoi( CG_Argv( i*stride + 18 ) );
			cg.scores[i].stMatchDeaths = atoi( CG_Argv( i*stride + 19 ) );
			cg.scores[i].stTffaScoreStats = qtrue;
		}
""" + tail)
    header = '''#include "ui/st_score_stats.h"

static int ST_TffaScoreStride(int rows) {
    // A normal OpenJK row has 14 fields. The Saber Trials team stat layout
    // has 18 fields and explicitly advertises team stats on every row.
    if (cgs.gametype != GT_TEAM || rows < 1 || rows > MAX_CLIENT_SCORE_SEND ||
        trap->Cmd_Argc() != 4 + rows * 18) return 14;
    for (int i = 0; i < rows; ++i)
        if (atoi(CG_Argv(i * 18 + 8)) != ST_SCORE_TFFA_KD) return 14;
    return 18;
}

static void CG_ParseScores( void ) {
    const int rows = atoi(CG_Argv(1));
    const int stride = ST_TffaScoreStride(rows);
    int readScores = Com_Clampi(0, MAX_CLIENT_SCORE_SEND, rows);
    int i, powerups;
    readScores = Com_Clampi(0, readScores, (trap->Cmd_Argc() - 4) / stride);
    cg.numScores = readScores;
'''
    path.write_text(source[:start] + header + body + source[end:])


def prefer_bundled_base(source):
    marker = 'if (!strcmp(name,"cgame") && CL_JAConnection())'
    if source.count(marker) != 1:
        raise ValueError("Expected the compatibility loader after PK3 selection")
    return source.replace(marker, """if (!strcmp(name,"cgame") && (!*gamedir || !Q_stricmp(gamedir,BASEGAME)) &&
                    !CL_JAConnection()) {
                    const char *binaryRoot[] = {Sys_BinaryPath()};
                    libHandle = Sys_LoadDllFromPaths(filename,"stock",binaryRoot,1,SEARCH_PATH_MOD,__FUNCTION__);
                }
                """ + marker)
