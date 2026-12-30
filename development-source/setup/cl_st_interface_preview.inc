// Values come from the existing Setup transaction. No real chat, console or
// HUD preference is written by a preview frame.
#include "st_setup_interface.h"
namespace interfacePreview {
static Part selected;
static int paintedFrame;
Part current() {
    return selected!=Part::None && ssOpened && Key_GetCatcher()==KEYCATCH_UI &&
        cls.framecount-paintedFrame<=1 ? selected : Part::None;
}
float number(const char *name,float fallback) {
    const auto it=ssDraft.value.vars.find(stc::lower(name));
    return it==ssDraft.value.vars.end() ? fallback : static_cast<float>(atof(it->second.c_str()));
}
static void paint(int setting,int elapsed) {
    if (!ssOpened || !(Key_GetCatcher()&KEYCATCH_UI) || setting<0 || setting>=SS_COUNT) return;
    const auto &s=ssSettings[setting];
    if (s.tab!=2 || s.kind!=3) return;
    paintedFrame=cls.framecount;
    if (!strcmp(s.group,"Chat")) {
        selected=Part::Chat;
        drawChat(elapsed);
    } else if (!strcmp(s.group,"Console")) {
        selected=Part::Console;
        drawConsole(number("con_opacity",.55f),number("st_consoleOverlay",1)!=0);
    } else if (!strcmp(s.group,"HUD")) {
        selected=Part::Hud;
        if (cls.state!=CA_ACTIVE) drawSampleHud();
    } else if (!strcmp(s.group,"Portraits")) {
        selected=Part::Portrait;
        if (cls.state!=CA_ACTIVE) drawSampleHud();
    }
}
}
