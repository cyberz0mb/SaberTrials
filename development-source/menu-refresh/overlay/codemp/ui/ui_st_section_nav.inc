#include "st_setup_sections.h"
#include <climits>
#include <cmath>
#include <cstdlib>

namespace setupNav {
using namespace setupSections;
constexpr int sectionButton=4000, rendererButton=4100, tailButton=4110, clothButton=4111;
constexpr int lightingAutoButton=4112, lightingManualButton=4113;
constexpr int lightingGroupButton=4120;
constexpr int top=186, bottom=405, rowHeight=27;
struct RendererChoice { const char *value, *label; };
static constexpr RendererChoice renderers[]={
    {"rd-vulkan","Vulkan"},{"rd-rend2","Rend2"},{"rd-vanilla","Vanilla"}
};
static int rendererCount() {
    return ARRAY_LEN(renderers);
}
static Page selected[7];
static int lightingGroups[2];
static char renderer[32], hint[256], recommendation[128];
static int changedAt, listTop, reveal=-1;
static bool fromControls;

static int index(const char *name) {
    for (int i=0;i<SS_COUNT;++i) if (!strcmp(name,ssSettings[i].name)) return i;
    return -1;
}
static Page current() { return selected[ssui.tab]; }
static int groupCount() {
    if (ssui.tab!=0 || !strcmp(renderer,"rd-vanilla")) return 0;
    return current()==Lighting ? 3 : current()==Shadows ? 2 : 0;
}
static int &group() { return lightingGroups[current()==Shadows]; }
static void selectGroup(int selectedGroup) {
    group()=selectedGroup;
    ssui.scroll=0;
    reveal=-1;
    ssui.status[0]=0;
}
static bool activeRenderer() {
    char active[32];
    trap->Cvar_VariableStringBuffer("st_activeRenderer",active,sizeof(active));
    return !Q_stricmp(active,renderer);
}
static void refreshRenderer() {
    static const int setting=index("cl_renderer");
    const auto draft=SSUI_Call(101,setting);
    if (!strcmp(renderer,draft.text)) return;
    Q_strncpyz(renderer,draft.text,sizeof(renderer));
    if (ssui.tab==0 && current()==Atmosphere && !supports(ssSettings[index("r_stSunMode")],renderer)) {
        selected[0]=Display;
        ssui.scroll=0;
        reveal=-1;
    }
}
static void start() {
    for (int tab=0;tab<7;++tab) for (int p=0;p<PageCount;++p) {
        if (pages[p].tab==tab) { selected[tab]=static_cast<Page>(p); break; }
    }
    changedAt=0;
    renderer[0]=0;
    Q_strncpyz(recommendation,SSUI_Call(113,3,1).text,sizeof(recommendation));
    reveal=-1;
    fromControls=false;
    lightingGroups[0]=lightingGroups[1]=0;
}
static bool visible(int i) {
    const auto &s=ssSettings[i];
    if (!strcmp(s.name,"r_stWeather")) return false;
    if (!supports(s,renderer) || !strcmp(s.name,"r_ext_max_anisotropy")) return false;
    if ((!strcmp(s.name,"r_stRayBounce") || !strcmp(s.name,"r_stIndirectLight")) &&
        SSUI_Call(101,index("r_stBouncedLight")).number==0) return false;
    if (ST_IsPersonalFrontend()) return strcmp(s.name,"st_hudStyle")!=0;
    return !among(s.name,{"st_personalChat","st_personalHud"});
}
static void select(Page p,int target=-1) {
    const bool changed=ssui.tab!=pages[p].tab || current()!=p;
    ssui.tab=pages[p].tab;
    selected[ssui.tab]=p;
    ssui.scroll=target<0?0:-1;
    ssui.search[0]=ssui.status[0]=0;
    ssui.field=0;
    reveal=target;
    if (target>=0 && groupCount() && strcmp(ssSettings[target].name,"st_lightingMode"))
        group()=lightingGroup(p,ssSettings[target].name);
    if (changed) {
        changedAt=uiInfo.uiDC.realTime;
        if (!refresh::play(refresh::Sound::Focus) && uiInfo.uiDC.Assets.itemFocusSound)
            trap->S_StartLocalSound(uiInfo.uiDC.Assets.itemFocusSound,CHAN_LOCAL_SOUND);
    }
}
static int focusFor(int i) {
    if (!strcmp(ssSettings[i].name,"st_lightingMode"))
        return SSUI_Call(101,i).number ? lightingAutoButton : lightingManualButton;
    if (!strcmp(ssSettings[i].name,"cl_renderer")) {
        for (int b=0;b<rendererCount();++b) if (!strcmp(renderer,renderers[b].value)) return rendererButton+b;
    }
    if (!strcmp(ssSettings[i].name,"r_stModelMotion")) return tailButton;
    return controlId(ssSettings[i].kind==3 ? 2400 : 2200,i);
}
static void result(int i) {
    select(page(ssSettings[i]),i);
    ssui.setting=i;
    ssui.focus=focusFor(i);
}
static int focusedSetting() {
    if (ssui.focus==lightingAutoButton || ssui.focus==lightingManualButton) return index("st_lightingMode");
    if (ssui.focus==tailButton || ssui.focus==clothButton) return index("r_stModelMotion");
    for (int base : {2200,2400,3700}) {
        const int i=controlIndex(base,ssui.focus);
        if (i>=0) return i;
    }
    return -1;
}
static void keepVisible(int y) {
    if (y<listTop) return;
    const int height=groupCount()?23:rowHeight;
    if (y-ssui.scroll<listTop) ssui.scroll=y-listTop;
    if (y+height-ssui.scroll>bottom) ssui.scroll=y+height-bottom;
    ssui.scroll=std::max(0,std::min(ssui.maxScroll,ssui.scroll));
}
static bool move(int key) {
    if (ssui.manager||ssui.modal||ssui.field||ssui.search[0]) return false;
    bool up=key==A_CURSOR_UP||key==A_JOY11, down=key==A_CURSOR_DOWN||key==A_JOY12;
    bool left=key==A_CURSOR_LEFT||key==A_JOY13, right=key==A_CURSOR_RIGHT||key==A_JOY14;
    if (!(up||down||left||right)) return false;
    if (ssui.focus>=rendererButton && ssui.focus<rendererButton+rendererCount() && (left||right)) {
        const int index=ssui.focus-rendererButton+(right?1:-1);
        ssui.focus=index<0 ? sectionButton+current() : rendererButton+std::min(index,rendererCount()-1);
        scui.pointerMode=0;
        return true;
    }
    if ((ssui.focus==lightingAutoButton || ssui.focus==lightingManualButton) && (left||right)) {
        if (right) ssui.focus=lightingManualButton;
        else ssui.focus=ssui.focus==lightingManualButton ? lightingAutoButton : sectionButton+current();
        scui.pointerMode=0;
        return true;
    }
    int target=-1, best=INT_MAX;
    const int here=focusedSetting();
    if (ssui.focus>=2000 && ssui.focus<2007 && (left||right)) {
        const int tab=(ssui.focus-2000+(right?1:6))%7;
        select(selected[tab]); ssui.focus=2000+tab; scui.pointerMode=0; return true;
    }
    const bool rail=ssui.focus>=sectionButton && ssui.focus<sectionButton+PageCount;
    if (groupCount()) {
        const bool onMode=ssui.focus==lightingAutoButton || ssui.focus==lightingManualButton;
        const bool onGroup=ssui.focus>=lightingGroupButton && ssui.focus<lightingGroupButton+groupCount();
        if ((onMode && down) || (here>=0 && !onMode && up && ssui.itemY[here]==listTop)) {
            ssui.focus=lightingGroupButton+group();scui.pointerMode=0;
            return true;
        }
        if (onGroup) {
            const int focused=ssui.focus-lightingGroupButton;
            if (left && !focused) ssui.focus=sectionButton+current();
            else if (left || right) {
                selectGroup(std::max(0,std::min(groupCount()-1,focused+(right?1:-1))));
                ssui.focus=lightingGroupButton+group();
            } else if (up) ssui.focus=focusFor(index("st_lightingMode"));
            else {
                for (int i=0;i<SS_COUNT;++i) if (ssui.itemY[i]==listTop) {ssui.focus=focusFor(i);break;}
                ssui.scroll=0;
            }
            scui.pointerMode=0;
            return true;
        }
    }
    if (rail&&(up||down)) {
        for (int n=ssui.focus-sectionButton+(down?1:-1);n>=0 && n<PageCount;n+=down?1:-1) {
            if (pages[n].tab!=ssui.tab) break;
            for (int j=0;j<scui.hitsCount;++j) if (scui.hits[j].id==sectionButton+n) {
                select(static_cast<Page>(n)); ssui.focus=sectionButton+n; scui.pointerMode=0; return true;
            }
        }
        return false;
    }
    if (rail&&right) {
        for (int i=0;i<SS_COUNT;++i) if (ssui.itemY[i]>=0 && ssui.itemY[i]<best) {
            best=ssui.itemY[i]; target=i;
        }
    } else if (here>=0 && ssui.itemY[here]>=0 && (up||down)) {
        for (int i=0;i<SS_COUNT;++i) {
            const int y=ssui.itemY[i];
            const int distance=down?y-ssui.itemY[here]:ssui.itemY[here]-y;
            if (y>=0 && distance>0 && distance<best) {best=distance;target=i;}
        }
    } else if (here>=0 && left && controlIndex(2200,ssui.focus)>=0) {
        ssui.focus=sectionButton+current();scui.pointerMode=0;return true;
    }
    if (target<0) return false;
    keepVisible(ssui.itemY[target]); ssui.focus=focusFor(target); scui.pointerMode=0;
    return true;
}
static void setHint(const char *text) { Q_strncpyz(hint,text,sizeof(hint)); }

static void percentText(double value,char *output,int size) {
    Com_sprintf(output,size,"%.7g",100*value);
}

static bool nativePercent(int index,const char *text,char *output,int size) {
    const auto current=SSUI_Call(101,index);
    char original[40];
    percentText(current.number,original,sizeof(original));
    if (!strcmp(text,original)) {
        Q_strncpyz(output,current.text,size);
        return true;
    }
    char *end=nullptr;
    const double number=std::strtod(text,&end);
    if (!end || end==text || !std::isfinite(number)) return false;
    while (*end==' ') ++end;
    if (*end=='%') ++end;
    while (*end==' ') ++end;
    if (*end || number<0 || number>100*ssSettings[index].high) return false;
    Com_sprintf(output,size,"%.7g",number/100);
    return true;
}
}
