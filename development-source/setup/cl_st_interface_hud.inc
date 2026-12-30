// Alternate values are presented to the game module for this draw only.
// Cvar_Update reloads the saved value as soon as the preview releases it.
#include "st_setup_interface.h"
#include <map>
namespace interfacePreview {
static std::map<int,const char *> hudHandles;
static void remember(vmCvar_t *var,const char *name) {
    if (!var) return;
    static const char *const names[]={"st_hudScale","st_hudOpacity","st_hudStyle","st_personalHud",
        "cg_drawStatus","cg_drawScores","cg_drawTimer","st_portraitMode","st_portraitPosition",
        "st_portraitTarget","st_portraitDamage","st_portraitSize"};
    for (const auto *setting:names) if (!Q_stricmp(setting,name)) {
        hudHandles[var->handle]=setting;
        break;
    }
}
static bool hudActive() {
    const auto part=current();
    return part==Part::Hud || part==Part::Portrait;
}
static float hudValue(const char *name,float saved) {
    return hudActive() ? number(name,saved) : saved;
}
static void apply(vmCvar_t *var) {
    if (!var || !hudActive()) return;
    const auto it=hudHandles.find(var->handle);
    if (it==hudHandles.end()) return;
    const float value=number(it->second,var->value);
    if (value==var->value) return;
    Com_sprintf(var->string,sizeof(var->string),"%.4g",value);
    var->integer=(int)value;
    var->value=value;
    var->modificationCount=-1;
}
}
