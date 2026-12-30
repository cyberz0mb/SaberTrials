#ifndef ST_CLASSIC_SETTINGS_H
#define ST_CLASSIC_SETTINGS_H
struct ClassicChoice {
    const char *name, *label, *setting, *draft;
    const char *choices[5];
};
static const ClassicChoice classicChoices[] = {
    {"chatAppearance","Chat appearance","st_chatAppearance","ui_classic_chatAppearance",{"Match menu theme","Classic JKA","Saber Trials"}},
    {"timer","Match timer","cg_drawTimer","ui_classic_timer",{"Off","On"}},
    {"status","Health and ammo","cg_drawStatus","ui_classic_status",{"Off","On"}},
    {"teamOverlay","Teammate overlay","cg_drawTeamOverlay","ui_classic_teamOverlay",{"Off","Top right","Bottom right","Bottom left"}},
    {"portrait","Portrait","st_portraitMode","ui_classic_portrait",{"Off","Live","Static"}},
    {"subject","Portrait subject","st_portraitTarget","ui_classic_subject",{"Leader","Your character","Opponent"}},
    {"position","Portrait position","st_portraitPosition","ui_classic_position",{"Top right","Bottom center"}},
    {"reactions","Damage reactions","st_portraitDamage","ui_classic_reactions",{"Off","On"}},
    {"names","Target names","cg_drawCrosshairNames","ui_classic_names",{"Off","On"}},
    {"notifications","Notifications","st_notifications","ui_classic_notifications",{"Off","On"}},
};
#endif
