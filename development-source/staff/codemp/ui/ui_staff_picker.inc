// A gameplay shortcut can open this popup in either menu theme.
static void ST_LayoutStaffPicker(menuDef_t *menu) {
    if (menu->window.name && !Q_stricmp(menu->window.name,"st_join_choices")) {
        menu->window.rect.h = 6+23*Com_Clamp(0,8,DC->getCVarValue("ui_stJoinCount"));
        return;
    }
    if (!menu->window.name || Q_stricmp(menu->window.name, "st_staff_picker")) return;
    const int rows = Com_Clamp(0, 6, DC->getCVarValue("ui_stStaffRowsOnPage"));
    const float footerY = 64.f + rows * 26.f;
    const float height = footerY + 36.f;
    if (menu->window.rect.h == height) return;
    menu->window.rect.h = height;
    menu->window.rect.y = (480.f - height) / 2;
    for (int i = menu->itemCount - 4; i < menu->itemCount; ++i)
        menu->items[i]->window.rectClient.y = footerY;
    Menu_UpdatePosition(menu);
}

bool ST_AddStaffPicker() {
    if (auto *existing = Menus_FindByName("st_staff_picker")) {
        if (Menu_GetFocused() == existing) return false; // A refresh can reuse the open menu.
        existing->cursorItem = existing->itemCount-1; // Cancel, the initial focus.
        return true;
    }
    if (menuCount >= MAX_MENUS) return false;
    menuDef_t *menu = &Menus[menuCount];
    Menu_Init(menu);
    menu->window.name = "st_staff_picker";
    menu->window.rect = {156, 110, 328, 260};
    menu->window.flags = WINDOW_POPUP;
    menu->window.style = WINDOW_STYLE_FILLED;
    menu->window.border = WINDOW_BORDER_FULL;
    const vec4_t panel = {.01f,.035f,.055f,1}, edge = {.2f,.65f,.84f,1};
    const vec4_t text = {.81f,.92f,.98f,1}, control = {.03f,.13f,.19f,1};
    memcpy(menu->window.backColor,panel,sizeof(panel));
    memcpy(menu->window.borderColor,edge,sizeof(edge));
    memcpy(menu->focusColor,edge,sizeof(edge));
    menu->onOpen = "setfocus cancel ;";
    menu->onESC = "uiScript closeingame ;";
    menu->onClose = "exec \"staff pickerclose\" ;";

    auto add = [&](const char *id, rectDef_t rect, const char *caption, const char *value,
                   const char *script, const char *visible = nullptr) {
        auto *item = ThemeItem(menu, String_Alloc(id), caption, rect, script ? String_Alloc(script) : nullptr);
        if (!item) return false;
        memcpy(item->window.foreColor,text,sizeof(text));
        item->textscale = .63f;
        if (script) {
            item->window.group = "toprow";
            item->window.style = WINDOW_STYLE_FILLED;
            memcpy(item->window.backColor,control,sizeof(control));
            item->textalignment = ITEM_ALIGN_CENTER;
            item->textalignx = rect.w/2;
        } else {
            item->type = ITEM_TYPE_TEXT;
            item->window.flags |= WINDOW_DECORATION;
            item->cvar = String_Alloc(value);
            item->textalignx = 0;
        }
        if (visible) {
            item->cvarTest = String_Alloc(visible);
            item->enableCvar = "1";
            item->cvarFlags = CVAR_SHOW;
        }
        return true;
    };
    if (!add("title", {16,11,296,22}, nullptr,"ui_stStaffTitle",nullptr) ||
        !add("page", {16,35,296,20}, nullptr,"ui_stStaffPage",nullptr)) return false;
    for (int i=0; i<6; ++i) {
        const float y = 58.f + i*26.f;
        const char *visible = String_Alloc(va("ui_stStaffRow%d",i));
        if (!add(va("name%d",i), {16,y,219,21}, nullptr,va("ui_stStaffName%d",i),nullptr,visible) ||
            !add(va("select%d",i), {243,y,69,21}, "Select",nullptr,
                 va("exec \"staff pick %d\" ; uiScript closeingame ;",i),visible)) return false;
    }
    if (!add("prev",{16,224,62,22},"Previous",nullptr,"exec \"staff prev\" ;","ui_stStaffPrevious") ||
        !add("next",{84,224,52,22},"Next",nullptr,"exec \"staff next\" ;","ui_stStaffNext") ||
        !add("refresh",{163,224,69,22},"Refresh",nullptr,"exec \"staff refresh\" ;") ||
        !add("cancel",{243,224,69,22},"Cancel",nullptr,"uiScript closeingame ;")) return false;
    if (ST_ClassicLayout()) ThemeItems(menu);
    Menu_PostParse(menu);
    menu->cursorItem = menu->itemCount-1;
    ++menuCount;
    return true;
}
