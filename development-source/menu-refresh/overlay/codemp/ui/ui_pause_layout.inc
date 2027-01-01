static void ST_LayoutPauseActions() {
    menuDef_t *menu = Menus_FindByName("ingame");
    if (!menu || ST_ClassicLayout() || !Menu_FindItemByName(menu, "rail")) return;

    const itemDef_t *about = Menu_FindItemByName(menu, "about");
    const itemDef_t *join = Menu_FindItemByName(menu, "join");
    if (!about || !join) return;

    const rectDef_t first = about->window.rectClient;
    const float step = join->window.rectClient.y - first.y;
    const float width = 148.f * RUI_WideScale();
    // The refreshed page keeps its right side for the fighter.
    const float right = themeClassic ? menu->window.rect.w - first.x - width : first.x + width + 18;
    const char *const primary[] = {"about", "join", "player", "vote", "controls", "setup", "photo",
                                   "respawn", "find_server", "exit", "resume", "account_link", "server_menu"};
    // Resume leads and leaving comes last, as in most games of today.
    const char *const modern[] = {"resume", "join", "player", "vote", "controls", "setup", "photo",
                                  "respawn", "find_server", "about", "account_link", "server_menu", "exit"};
    const char *const secondary[] = {"st_music", "rcon_admin", "tournament", "pugqueue"};
    auto placeColumn = [&](const auto &names, float x) {
        int row = 0;
        for (const char *name : names) {
            itemDef_t *item = Menu_FindItemByName(menu, name);
            if (!item) continue;
            item->window.rectClient = {x, first.y + step * row++, width, first.h};
            if (item->onFocus && strstr(item->onFocus, "focus_glow")) {
                const auto &box = item->window.rectClient;
                item->onFocus = String_Alloc(va("show focus_glow ; setitemrect focus_glow %g %g %g %g ;",
                                                box.x, box.y, box.w, box.h));
            }
            // Menu traversal uses item order. Keep it in the same order as the rows.
            auto end = menu->items + menu->itemCount;
            auto position = std::find(menu->items, end, item);
            std::rotate(position, position + 1, end);
        }
    };
    placeColumn(themeClassic ? primary : modern, first.x);
    placeColumn(secondary, right);
    Menu_PostParse(menu);
}
