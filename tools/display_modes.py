"""Stage display-mode support on the Windows engine and frontend checkpoints."""
from pathlib import Path
import shutil
import re

SOURCE = Path(__file__).resolve().parents[1] / "development-source/setup/ui_st_resolutions.inc"


def stage_engine(tree):
    _enumeration(tree)
    sdl = tree / "shared/sdl"
    for name in ("st_display_policy.h", "st_display_window.inc"):
        shutil.copyfile(SOURCE.with_name(name), sdl / name)
    path = sdl / "sdl_window.cpp"
    src = path.read_text()
    if '#include "st_display_window.inc"' not in src:
        start = src.index("// If a window exists, note its display index")
        end = src.index("// Destroy existing state", start)
        src = src[:start] + r'''display = stDisplay::displayIndex();
    const auto desktop = stDisplay::bounds(display, false);
    displayAspect = float(desktop.w)/desktop.h;
    if (mode != -2 && (!R_GetModeInfo(&glConfig->vidWidth, &glConfig->vidHeight, mode) ||
        !stDisplay::fits(glConfig->vidWidth, glConfig->vidHeight, desktop))) {
        Com_Printf("Requested mode %d does not fit this display. Using Desktop.\n", mode);
        mode = -2;
        Cvar_Set("r_mode", "-2");
    }
    if (mode == -2) {
        glConfig->vidWidth = desktop.w;
        glConfig->vidHeight = desktop.h;
    }
    stDisplay::begin(desktop, mode == -2, fullscreen != 0);
    SDL_DisplayMode activeMode{};
    if (SDL_GetDesktopDisplayMode(display, &activeMode)==0 && (!fullscreen || mode == -2))
        glConfig->displayFrequency = activeMode.refresh_rate;
    const auto work = stDisplay::bounds(display, true);
    const int width = glConfig->vidWidth, height = glConfig->vidHeight;
    int frameW = 16, frameH = 40;
#ifdef _WIN32
    RECT frame = {0,0,width,height};
    if (AdjustWindowRect(&frame, WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE)) {
        frameW = frame.right-frame.left-width;
        frameH = frame.bottom-frame.top-height;
    }
#endif
    // A window the size of the desktop must not gain a title bar outside it.
    if (!fullscreen && (mode == -2 || width+frameW > work.w || height+frameH > work.h)) noborder = qtrue;
    const auto area = (fullscreen || noborder) ? desktop : work;
    if (fullscreen || noborder || r_centerWindow->integer) {
        x = area.x+(area.w-width)/2;
        y = area.y+(area.h-height)/2;
    } else {
        x = y = SDL_WINDOWPOS_UNDEFINED_DISPLAY(display);
    }
    Com_Printf("Display %d: %d x %d at (%d,%d)\n...setting mode %d: %d %d\n",
        display,desktop.w,desktop.h,desktop.x,desktop.y,mode,width,height);

    ''' + src[end:]
        src = src.replace("SDL_DisplayMode desktopMode;", "")
        src = re.sub(r'(\br_mode\s*=\s*Cvar_Get\(\s*"r_mode",\s*)"4"', r'\1"-2"', src)
        src = src.replace("void WIN_Present(", '#include "st_display_window.inc"\n\nvoid WIN_Present(')
        src = src.replace('SDL_SetWindowFullscreen( screen, r_fullscreen->integer ) >= 0;',
                          '''SDL_SetWindowFullscreen(screen, !r_fullscreen->integer ? 0 :
                (stDisplay::desktopMode ? SDL_WINDOW_FULLSCREEN_DESKTOP : SDL_WINDOW_FULLSCREEN)) >= 0;
            if (sdlToggled) stDisplay::exclusive = r_fullscreen->integer && !stDisplay::desktopMode;''')
        src = src.replace('flags |= SDL_WINDOW_FULLSCREEN;', 'flags |= mode == -2 ? SDL_WINDOW_FULLSCREEN_DESKTOP : SDL_WINDOW_FULLSCREEN;')
        src = re.sub(r'SDL_GetWindowPosition\( screen, &x, &y \);\s*Com_DPrintf\( "Existing window.*?;', '', src)
        src = src.replace('if( fullscreen )\n\t\t\t{', 'if( fullscreen && mode != -2 )\n\t\t\t{')
        src = src.replace('int testColorBits, testDepthBits, testStencilBits;',
                          'int testColorBits, testDepthBits, testStencilBits;\n\t\t\tif (screen) { SDL_DestroyWindow(screen); screen = NULL; }')
        src = src.replace('if ( opengl_context == NULL ) {\n\t\t\t\tSDL_FreeSurface',
                          'if ( opengl_context == NULL ) {\n\t\t\t\tSDL_DestroyWindow(screen); screen = NULL;\n\t\t\t\tSDL_FreeSurface')
        start = src.index("void WIN_Shutdown(")
        src = src[:start] + src[start:].replace('SDL_DestroyWindow( screen );',
            'if (!stDisplay::exclusive && !stDisplay::monitor.queued) stDisplay::last = stDisplay::liveBounds();\n\t\tSDL_DestroyWindow( screen );', 1)
        path.write_text(src)
    path = sdl / "sdl_input.cpp"
    src = path.read_text()
    if "ST_CheckWindowDisplay" not in src:
        anchor = "IN_ProcessEvents( );"
        if src.count(anchor) != 1:
            raise ValueError("Unexpected SDL input frame")
        path.write_text(src.replace(anchor, anchor + "\n\textern void ST_CheckWindowDisplay();\n\tif (!loading) ST_CheckWindowDisplay();"))


def _enumeration(tree):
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
