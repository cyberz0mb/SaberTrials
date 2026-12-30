// The retail mouse scripts already show a blue strip on most navigation buttons.
// Supply the same treatment for keyboard focus and for rows without a retail strip.
#ifdef UI_BUILD
extern bool ST_ClassicLayout();

// Older base/JA+ installations can still draw the original retail material.
qhandle_t ST_ClassicShader(const char *name,const char *fallback) {
    auto handle=DC->registerShaderNoMip(name);
    return handle?handle:DC->registerShaderNoMip(fallback);
}

static bool ClassicRowActive(itemDef_t *item) {
    if (!ST_ClassicLayout() || item->disabled || item->parent != Menu_GetFocused() ||
        (item->window.flags & WINDOW_DECORATION)) return false;
    if (item->type == ITEM_TYPE_LISTBOX || item->type == ITEM_TYPE_MODEL ||
        item->type == ITEM_TYPE_TEXTSCROLL) return false;
    if (item->enableCvar && item->cvarTest &&
        (item->cvarFlags & (CVAR_ENABLE | CVAR_DISABLE)) && !Item_EnableShowViaCvar(item,CVAR_ENABLE))
        return false;
    return (item->window.flags & WINDOW_HASFOCUS) != 0;
}

static void ClassicRowStrip(itemDef_t *item) {
    if (!ClassicRowActive(item)) return;
    // Mouse, keyboard and controller navigation run the retail mouseEnter scripts.
    // Their glow often extends well past the hit rectangle and must be drawn only once.
    if (item->mouseEnter || item->mouseEnterText) return;
    // Section tabs with an empty action use white lettering for the current page.
    if (item->type == ITEM_TYPE_BUTTON && (!item->action || !item->action[0])) return;
    if (item->window.style == WINDOW_STYLE_SHADER && item->window.background) return;
    const auto &r=item->window.rect;
    if (r.w<4 || r.h<4) return;
    const bool sidebar = item->iMenuFont==3 && item->textalignment==ITEM_ALIGN_RIGHT;
    const auto strip=DC->registerShaderNoMip(sidebar ? "gfx/menus/menu_blendbox2" : "gfx/menus/menu_buttonback");
    DC->setColor(NULL);
    DC->drawHandlePic(r.x,r.y,r.w + (sidebar ? 15.f : 0.f),r.h,strip);
}
#endif
