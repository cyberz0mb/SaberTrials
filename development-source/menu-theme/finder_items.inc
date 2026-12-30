// Native Classic controls use the same focus, pointer and edit-field handling as retail.
static void ThemeFinderItems(menuDef_t *menu) {
    menu->window.name="st_command_finder";
    menu->window.rect={52,49,536,382};
    menu->onESC="close st_command_finder ;";
    auto item=[&](const char *name,const char *text,rectDef_t rect,const char *action) {
        auto field=ThemeItem(menu,name,text,rect,action);
        if(field) {
            field->textscale=.65f;
            if(!action)field->window.flags|=WINDOW_DECORATION;
        }
        return field;
    };
    auto title=item("title","Find commands and settings",{16,10,500,27},NULL);
    ThemeTitle(title);
    auto query=item("query","Search",{16,43,380,24},NULL);
    if(query) {
        query->window.flags&=~WINDOW_DECORATION;
        query->window.style=WINDOW_STYLE_FILLED;
        query->window.backColor[3]=.7f;
        query->type=ITEM_TYPE_EDITFIELD;
        query->cvar="ui_stFindQuery";
        Item_ValidateTypeData(query);
        query->typeData.edit->maxChars=60;
        query->typeData.edit->maxPaintChars=20;
    }
    item("keyboard","Keyboard",{404,43,116,24},"uiScript stFinderKeyboard ;");
    item("summary","",{16,76,504,20},NULL);
    for(int i=0;i<6;++i) {
        auto row=item(String_Alloc(va("row%d",i)),"",{16,101.f+i*22,504,21},
                      String_Alloc(va("uiScript stFinderRow%d ;",i)));
        if(row)row->window.style=WINDOW_STYLE_EMPTY;
        auto code=item(String_Alloc(va("code%d",i)),"",{262,101.f+i*22,255,21},NULL);
        if(code) {
            const vec4_t secondary={.68f,.79f,.96f,1};
            memcpy(code->window.foreColor,secondary,sizeof(secondary));
        }
    }
    item("syntax","",{16,242,504,20},NULL);
    item("detail0","",{16,268,504,19},NULL);
    item("detail1","",{16,289,504,19},NULL);
    item("detail2","",{16,310,504,19},NULL);
    item("prev","Previous",{16,344,126,24},"uiScript stFinderPrev ;");
    item("next","Next",{158,344,112,24},"uiScript stFinderNext ;");
    item("back","Back",{416,344,104,24},"close st_command_finder ;");
}
