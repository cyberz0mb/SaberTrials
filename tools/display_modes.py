"""Stage display-mode support on the Windows engine and frontend checkpoints."""
from pathlib import Path
import shutil

SOURCE = Path(__file__).resolve().parents[1] / "development-source/setup/ui_st_resolutions.inc"


def stage_engine(tree):
    path = tree / "shared/sdl/sdl_window.cpp"
    source = path.read_text()
    if "// A windowed surface can be larger than any fullscreen mode." in source:
        return
    for old, new in (
        ("if( SDL_GetWindowDisplayMode( screen, &windowMode ) < 0 )",
         "// A windowed surface can be larger than any fullscreen mode.\n"
         "\tif( SDL_GetWindowDisplayMode( screen, &windowMode ) < 0 &&\n"
         "\t    SDL_GetDesktopDisplayMode( display, &windowMode ) < 0 )"),
        ('if ( numDisplayModes < 0 )\n\t\tCom_Error( ERR_FATAL, "SDL_GetNumDisplayModes() FAILED (%s)", SDL_GetError() );',
         'if ( numDisplayModes <= 0 )\n\t\treturn false;'),
        ("if (!GLimp_DetectAvailableModes())\n\t{\n\t\treturn RSERR_UNKNOWN;\n\t}",
         'if (!screen) return RSERR_UNKNOWN;\n\tCvar_Set("r_availableModes", "");\n'
         '\tif (!GLimp_DetectAvailableModes())\n'
         '\t\tCom_Printf("Display mode list unavailable; using the created window.\\n");'),
    ):
        if source.count(old) != 1:
            raise ValueError("Unexpected SDL mode enumeration code")
        source = source.replace(old, new)
    path.write_text(source)


def stage(frontend):
    ui = frontend / "codemp/ui"
    shutil.copyfile(SOURCE, ui / SOURCE.name)
    rich = ui / "ui_st_rich.inc"
    source = rich.read_text()
    if "static float RUI_WideScale()" not in source:
        anchor = "static void RUI_Image("
        draw_image = ' char path[MAX_QPATH];Com_sprintf(path,sizeof(path),"ui/assets/sabertrials/rich/%s",name);'
        start = source.index(anchor)
        end = source.index("\n}", start)
        image = source[start:end].replace(draw_image, ' if(!strcmp(name,"wordmark")) w *= RUI_WideScale();\n' + draw_image)
        if image == source[start:end]:
            raise ValueError("Cannot locate the wordmark draw call")
        rich.write_text(source[:start] + '''static float RUI_WideScale() {
 const auto &screen = uiInfo.uiDC.glconfig;
 return screen.vidWidth > 0 ? std::min(1.f, (16.f/9.f)*screen.vidHeight/screen.vidWidth) : 1.f;
}
''' + image + source[end:])
    main = ui / "ui_st_setup.inc"
    source = main.read_text()
    if '#include "ui_st_resolutions.inc"' not in source:
        canonical = SOURCE.with_name(main.name).read_text()
        first, last = "static void SSUI_Choices(", "static void SSUI_Click("
        source = (source[:source.index(first)] +
                  canonical[canonical.index('#include "ui_st_resolutions.inc"'):canonical.index(last)] +
                  source[source.index(last):])
        for old, new in (
            (" qboolean sameField=", " if(ssui.modal==stvideo::modal){stvideo::click(h);return;}\n qboolean sameField="),
            ("if(key==A_ESCAPE){if(ssui.modal==6)", "if(key==A_ESCAPE){if(ssui.modal==stvideo::modal){stvideo::close();return qtrue;}if(ssui.modal==6)"),
            ("if(key==A_MWHEELDOWN||key==A_MWHEELUP){if(ssui.modal==7)",
             "if(key==A_MWHEELDOWN||key==A_MWHEELUP){if(ssui.modal==stvideo::modal)stvideo::turnPage(key==A_MWHEELDOWN?1:-1);else if(ssui.modal==7)"),
        ):
            if source.count(old) != 1:
                raise ValueError(f"Unexpected resolution picker hook in {main.name}: {old}")
            source = source.replace(old, new)
        main.write_text(source)
    draw = ui / "ui_st_setup_draw.inc"
    source = draw.read_text()
    if "stvideo::draw()" not in source:
        canonical = SOURCE.with_name(draw.name).read_text()
        # These small sections surround later language and personal-UI hooks in the checkpoint.
        for first, last in (("static std::string SSUI_Value(", '#include "ui_st_chat_preview.inc"'),
                            ("static void SSUI_DrawModal()", " const char* title=ssui.modal==1?")):
            source = (source[:source.index(first)] + canonical[canonical.index(first):canonical.index(last)] +
                      source[source.index(last):])
        draw.write_text(source)
