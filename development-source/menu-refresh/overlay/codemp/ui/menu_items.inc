// Add native items to selected retail pages without redistributing those pages.
extern bool ST_ClassicLayout();
static itemDef_t *ThemeItem(menuDef_t *menu, const char *name, const char *text,
                            rectDef_t rect, const char *action) {
    if (menu->itemCount >= MAX_MENUITEMS) return NULL;
    auto item = (itemDef_t*)UI_Alloc(sizeof(itemDef_t));
    if (!item) return NULL;
    Item_Init(item);
    item->parent = menu;
    item->window.name = name;
    item->window.rectClient = rect;
    item->window.flags = WINDOW_VISIBLE;
    const vec4_t color = {1,.682f,0,1};
    if (ST_ClassicLayout()) memcpy(item->window.foreColor,color,sizeof(color));
    else { const vec4_t original={.88f,.85f,.64f,1}; memcpy(item->window.foreColor,original,sizeof(original)); }
    item->type = ITEM_TYPE_BUTTON;
    item->iMenuFont = ST_ClassicLayout() ? 2 : FONT_MEDIUM;
    item->text = text;
    item->textscale = .75f;
    item->textalignx = 4;
    item->textaligny = 2;
    item->action = action;
    menu->items[menu->itemCount++] = item;
    return item;
}

static const vec4_t themeAmber = {1,.682f,0,1};

// The retail About window uses the authored alpha and shading of these materials.
static void ThemeMaterial(windowDef_t &window, const char *material) {
    window.style = WINDOW_STYLE_SHADER;
    window.border = WINDOW_BORDER_NONE;
    window.background = DC->registerShaderNoMip(material);
    window.flags &= ~WINDOW_FORECOLORSET;
}
static void ThemePopup(menuDef_t *menu) {
    ThemeMaterial(menu->window,"gfx/menus/menu_box_ingame");
    memcpy(menu->focusColor,colorWhite,sizeof(vec4_t));
}
static void ThemeTitle(itemDef_t *title) {
    if (!title) return;
    ThemeMaterial(title->window,"gfx/menus/menu_blendbox");
    title->window.flags |= WINDOW_DECORATION;
    title->iMenuFont = 2;
    memcpy(title->window.foreColor,colorWhite,sizeof(vec4_t));
}
static itemDef_t *ThemeNavRow(menuDef_t *menu,itemDef_t *neighbor,const char *id,
                              const char *label,rectDef_t row,const char *action) {
    auto *link=ThemeItem(menu,id,label,row,action);
    if (!link) return NULL;
    link->textalignment=neighbor->textalignment;
    link->textalignx=neighbor->textalignx;
    link->textaligny=neighbor->textaligny;
    link->textscale=neighbor->textscale;
    link->iMenuFont=neighbor->iMenuFont;
    link->textStyle=neighbor->textStyle;
    // Retail recolors its sidebar buttons when the page opens, after these rows are built.
    memcpy(link->window.foreColor,themeAmber,sizeof(vec4_t));
    return link;
}
#include "finder_items.inc"
#include "classic_settings.h"

// Keep the authored hit area, font and highlight when a retail row opens Setup.
static void ThemeVideoLink(menuDef_t *menu,const char *id,const char *label,const char *value,const char *action) {
    if (auto *row=Menu_FindItemByName(menu,id)) {
        row->type=ITEM_TYPE_BUTTON;
        row->text=label;
        row->text2=value;
        row->text2alignx=DC->textWidth(STML_ItemLabel(label,label),row->textscale,row->iMenuFont)+8;
        row->text2aligny=0;
        row->cvar=NULL;
        row->descText=NULL;
        row->action=action;
    }
}

static void ThemeItems(menuDef_t *menu) {
    const char *name = menu->window.name;
    if (!name) return;
    if (!ST_ClassicLayout() && !Q_stricmp(name,"ingame_siegeclass")) {
        // Keep the mission description in the column beside its image.
        if (auto* description = Menu_FindItemByName(menu,"obj_longdesc")) {
            description->window.rectClient = {13,399,189,70};
            description->textalignx = 5;
            description->textaligny = 4;
            description->textscale = .60f;
        }
        for (const char* panel : {"description", "itemdescription"}) {
            if (auto* item = Menu_FindItemByName(menu,panel))
                item->window.rectClient.h = 74;
        }
        for (const char* control : {"cancel", "okay"}) {
            if (auto* item = Menu_FindItemByName(menu,control)) {
                item->window.rectClient.y = 435;
                item->window.rectClient.h = 24;
            }
        }
    }
    if (!Q_stricmp(name,"createserver")) {
        // Retail closes the host page immediately. The shared match review
        // stays on that page until the player confirms or goes back.
        auto begin = Menu_FindItemByName(menu,"accept");
        if (begin && begin->action && strstr(begin->action,"StartServer") &&
            strstr(begin->action,"createserver"))
            begin->action = "uiScript StartServer ;";
        auto item = ThemeItem(menu,"stHostPreset","Gameplay",ST_ClassicLayout() ? rectDef_t{10,134,190,19} : rectDef_t{10,215,180,22},"uiScript stHostPresetChanged ;");
        if (!item) return;
        item->type = ITEM_TYPE_MULTI;
        item->cvar = "ui_stHostPreset";
        item->textscale = .72f;
        if (ST_ClassicLayout()) {
            item->text="Gameplay:";
            item->iMenuFont=4;
            item->textscale=1.f;
            item->textalignment=ITEM_ALIGN_RIGHT;
            // Align the settings at one value column, leaving space for either preset.
            const float anchor=129.f;
            for(int i=0;i<menu->itemCount;++i) {
                auto *peer=menu->items[i];
                const auto &r=peer->window.rectClient;
                if (peer!=item && r.x>=0 && r.x+r.w<=202 && r.y>=65 && r.y<230 &&
                    peer->textalignment==ITEM_ALIGN_RIGHT && !(peer->window.flags&WINDOW_DECORATION) &&
                    peer->text && (peer->cvar || peer->type==ITEM_TYPE_OWNERDRAW)) {
                    peer->textalignx=anchor-r.x;
                }
            }
            item->textalignx=anchor-item->window.rectClient.x;
            item->textaligny=0;
            const vec4_t hostInk={.615f,.615f,.956f,1};
            memcpy(item->window.foreColor,hostInk,sizeof(hostInk));
        }
        if (!ST_ClassicLayout()) {
            item->textalignment = ITEM_ALIGN_RIGHT;
            item->textalignx = 80;
        }
        Item_ValidateTypeData(item);
        auto choices = item->typeData.multi;
        choices->count = 2;
        choices->cvarList[0] = "Classic JKA";
        choices->cvarList[1] = "Saber Trials";
        choices->cvarValue[0] = 0;
        choices->cvarValue[1] = 1;
        return;
    }
    if (!ST_ClassicLayout()) return;
    bool setup=!Q_stricmp(name,"setup_menu") || !Q_stricmp(name,"ingame_setup");
    bool controls=!Q_stricmp(name,"controlsMenu") || !Q_stricmp(name,"ingame_controls");
    if (setup) {
        char active[32];
        DC->getCVarString("st_activeRenderer",active,sizeof(active));
        const bool vulkan=!Q_stricmp(active,"rd-vulkan");
        const char *renderer=vulkan?"Vulkan":!Q_stricmp(active,"rd-vanilla")?"Vanilla":"Rend2";
        ThemeVideoLink(menu,"graphics","Renderer",renderer,"uiScript stThemeGraphics ;");
        // Both retail Video pages leave one row between Renderer and Video Mode.
        if (auto *graphics=Menu_FindItemByName(menu,"graphics")) {
            auto rect=graphics->window.rectClient;
            rect.y+=rect.h;
            const char *action="uiScript stThemeLighting ;";
            auto *mode=ThemeNavRow(menu,graphics,"stLighting","Lighting and shadows",rect,action);
            if (mode) {
                mode->window.group=graphics->window.group;
                mode->window.flags=(mode->window.flags & ~WINDOW_VISIBLE) | (graphics->window.flags & WINDOW_VISIBLE);
                memcpy(mode->window.foreColor,graphics->window.foreColor,sizeof(vec4_t));
                mode->mouseEnter="show highlight2 ;";
                mode->mouseExit="hide highlight2 ;";
                ThemeVideoLink(menu,"stLighting",mode->text,DC->getCVarValue("st_lightingMode")?"Auto":"Manual",action);
            }
        }
        ThemeVideoLink(menu,"dynamic_light","Dynamic lights",DC->getCVarValue("r_dynamiclight")?"On":"Off","uiScript stThemeVideoLight ;");
        ThemeVideoLink(menu,"dynamic_glow","Dynamic glow",DC->getCVarValue("r_dynamicglow")?"On":"Off","uiScript stThemeVideoGlow ;");
        if (vulkan) {
            const char *const modes[]={"Off","On","Adaptive","Mailbox"};
            const int sync=(int)DC->getCVarValue("r_swapInterval");
            ThemeVideoLink(menu,"color_depth","HDR display output",DC->getCVarValue("r_stVulkanHDR")?"Auto":"Off","uiScript stThemeVideoHDR ;");
            ThemeVideoLink(menu,"video_sync","V-Sync",modes[Com_Clampi(0,3,sync)],"uiScript stThemeVideoSync ;");
        }
    }
    if (setup || controls) {
        auto *neighbor=Menu_FindItemByName(menu,setup?"gamedefaultsmenubutton":"othercontrolbutton");
        if (!neighbor) return;
        auto row=neighbor->window.rectClient;
        row.y+=row.h;
        auto *link=ThemeNavRow(menu,neighbor,setup?"stInterface":"stAdvancedControls",
            setup?"Interface":"Advanced",row,
            setup?"open st_theme_interface ;":"uiScript stThemeControls ;");
        if (link && controls) {
            link->descText="Advanced controls and Saber Trials key bindings.";
        }
    }
    if (!Q_stricmp(name,"advancedcreateserver")) {
        auto *done=Menu_FindItemByName(menu,"done");
        if (!done) return;
        done->window.rectClient.x=362;
        if (auto *glow=Menu_FindItemByName(menu,"doneButton")) glow->window.rectClient=done->window.rectClient;
        auto *link=ThemeNavRow(menu,done,"stAdvancedRules","Advanced Server Rules",{24,352,321,30},"uiScript matchRules ;");
        if (link) {
            link->textalignx=160;
            int width=DC->textWidth(link->text,link->textscale,link->iMenuFont);
            if (width>294) link->textscale*=294.f/width;
        }
    }
    // Replace flat, window-sized popup fills. Preserve inset panels and authored artwork.
    if (menu->window.flags & WINDOW_POPUP) {
        for (int i=0;i<menu->itemCount;++i) {
            auto &win=menu->items[i]->window;
            const auto &r=win.rectClient;
            if ((win.flags&WINDOW_DECORATION) && win.style==WINDOW_STYLE_FILLED &&
                !win.background && r.x==0 && r.y==0 && r.w>=menu->window.rect.w-1 &&
                r.h>=menu->window.rect.h-1 && win.backColor[2]>win.backColor[0]) {
                ThemeMaterial(win,"gfx/menus/menu_box_ingame");
                win.background=ST_ClassicShader("ui/st_classic/popup","gfx/menus/menu_box_ingame");
            }
        }
    }
    // These additional native popups share the retail menu definitions for all team counts.
    if ((!Q_stricmp(name,"ingame_join") && Menu_FindItemByName(menu,"choose")) ||
        !Q_stricmp(name,"st_join_choices") ||
        !Q_stricmpn(name,"st_staff_",9)) {
        ThemePopup(menu);
        if (!Q_stricmp(name,"st_join_choices"))
            menu->window.background=ST_ClassicShader("ui/st_classic/popup","gfx/menus/menu_box_ingame");
        for (int i=0;i<menu->itemCount;++i) {
            auto *item=menu->items[i];
            item->iMenuFont=2;
            item->textStyle=ITEM_TEXTSTYLE_NORMAL;
            item->window.style=WINDOW_STYLE_EMPTY;
            item->window.border=WINDOW_BORDER_NONE;
            memcpy(item->window.foreColor,themeAmber,sizeof(vec4_t));
            if (item->window.name && !Q_stricmp(item->window.name,"title")) ThemeTitle(item);
        }
    }
}

void ST_AddClassicInterface() {
    if (!ST_ClassicLayout() || Menus_FindByName("st_theme_interface") || menuCount >= MAX_MENUS) return;
    auto menu = &Menus[menuCount];
    Menu_Init(menu);
    menu->window.name = "st_theme_interface";
    menu->window.rect = {132,52,376,376};
    menu->window.flags = WINDOW_POPUP;
    ThemePopup(menu);
    menu->window.background=ST_ClassicShader("ui/st_classic/popup","gfx/menus/menu_box_ingame");
    menu->onESC = "close st_theme_interface ;";
    menu->onOpen = "uiScript stChatLookInit ;";
    auto title=ThemeItem(menu,"title","INTERFACE",{18,11,340,26},NULL);
    ThemeTitle(title);
    for (int i=0;i<ARRAY_LEN(classicChoices);++i) {
        const auto &choice=classicChoices[i];
        auto item=ThemeItem(menu,choice.name,choice.label,{20,44.f+23*i,336,21},
                            String_Alloc(va("uiScript stClassicChoice%d ;",i)));
        if (!item) continue;
        item->type=ITEM_TYPE_MULTI;
        item->textscale=.68f;
        item->textalignment=ITEM_ALIGN_RIGHT;
        item->textalignx=149;
        item->cvar=choice.draft;
        Item_ValidateTypeData(item);
        auto options=item->typeData.multi;
        for(int j=0;choice.choices[j];++j) {
            options->cvarList[j]=choice.choices[j];
            options->cvarValue[j]=j;
            ++options->count;
        }
    }
    ThemeItem(menu,"finder","Find commands and settings",{20,281,336,22},"open st_command_finder ;");
    ThemeItem(menu,"allSettings","All interface settings",{20,304,336,22},"uiScript stThemeInterface ;");
    // Advanced Controls is available in the Controls sidebar.
    ThemeItem(menu,"menuTheme","Use Saber Trials theme",{20,337,217,25},"uiScript stThemeModern ;");
    ThemeItem(menu,"back","Back",{278,337,78,25},"close st_theme_interface ;");
    Menu_PostParse(menu);
    ++menuCount;
    if(menuCount>=MAX_MENUS)return;
    auto finder=&Menus[menuCount];
    Menu_Init(finder);
    finder->window.flags=WINDOW_POPUP;
    ThemePopup(finder);
    finder->window.background=ST_ClassicShader("ui/st_classic/popup","gfx/menus/menu_box_ingame");
    ThemeFinderItems(finder);
    Menu_PostParse(finder);
    ++menuCount;
}

// Some panels could only be left with Esc. Each gets the same way back.
void ST_AddPanelReturns(bool inGame) {
    // Force training closes the profile it was opened from, so it leads back there.
    const char *const profile=inGame?"close ingame_playerforce ; open ingame_player ;":"close ingame_playerforce ; open playerMenu ;";
    if (auto *force=Menus_FindByName("ingame_playerforce")) force->onESC=profile;
    const char *const ways[][2]={{"ingame_playerforce",profile},{"ingame_callvote","close ingame_callvote ;"},
        {"ingame_addbot","close ingame_addbot ;"},{"ingame_vote","close ingame_vote ;"},{"ingame_join","close ingame_join ;"},{"st_join_choices","close st_join_choices ;"}};
    for (const auto &way:ways) {
        auto *menu=Menus_FindByName(way[0]);
        if (!menu || Menu_FindItemByName(menu,"back")) continue;
        ThemeItem(menu,"back","Back",{14,200,66,26},way[1]);
    }
}
