// Resolution choices use the existing Setup draft and its timed display confirmation.
#include <sstream>

namespace stvideo {
using Size = std::pair<int, int>;
constexpr Size desktop{-2, 0}, custom{-1, 0};
constexpr Size legacy[] = {{320,240},{400,300},{512,384},{640,480},{800,600},{960,720},{1024,768},
                           {1152,864},{1280,1024},{1600,1200},{2048,1536},{856,480},{2400,600}};
constexpr Size presets[] = {{1280,720},{1280,800},{1366,768},{1440,900},{1600,900},{1680,1050},
                            {1920,1080},{1920,1200},{2560,1080},{2560,1440},{2560,1600},{2880,1800},
                            {3440,1440},{3840,1080},{3840,1600},{3840,2160},{4096,2160},
                            {5120,1440},{5120,2160},{5120,2880},{5760,1080},{7680,1440},
                            {7680,2160},{7680,4320},{11520,2160}};
constexpr int modal = 10, firstButton = 4300, perPage = 15;
static std::vector<Size> choices;
static int page, setting;
static Size selected;

static Size current(const char *mode) {
    const int index = atoi(mode);
    if (index == -1) {
        const auto width = SSUI_Call(101, 2), height = SSUI_Call(101, 3);
        return {atoi(width.text), atoi(height.text)};
    }
    if (index >= 0 && index < ARRAY_LEN(legacy)) return legacy[index];
    return desktop;
}

static Size display() {
    return {int(trap->Cvar_VariableValue("st_desktopWidth")), int(trap->Cvar_VariableValue("st_desktopHeight"))};
}
static std::string label(Size size) {
    if (size == desktop) {
        auto screen = display();
        if (screen.first > 0 && screen.second > 0)
            return "Desktop  " + std::to_string(screen.first) + " x " + std::to_string(screen.second);
        return "Desktop";
    }
    if (size == custom) return "Custom";
    if (size == Size{2400,600}) return "2400 x 600 (Surround)";
    return std::to_string(size.first) + " x " + std::to_string(size.second);
}

static void open(int index, const char *mode) {
    setting = index;
    selected = current(mode);
    choices = {desktop, custom};
    choices.insert(choices.end(), std::begin(legacy), std::end(legacy));
    choices.insert(choices.end(), std::begin(presets), std::end(presets));
    char advertised[4096];
    trap->Cvar_VariableStringBuffer("r_availableModes", advertised, sizeof(advertised));
    std::istringstream modes(advertised);
    std::string token;
    while (modes >> token) {
        std::istringstream value(token);
        int w, h;
        char x, extra;
        if (value >> w >> x >> h && x == 'x' && !(value >> extra) &&
            w >= 320 && h >= 200 && w <= 16384 && h <= 16384) choices.emplace_back(w, h);
    }
    if (selected.first > 0 && selected.second > 0) choices.push_back(selected);
    const auto screen = display();
    if (screen.first > 0 && screen.second > 0) {
        choices.erase(std::remove_if(choices.begin()+2,choices.end(),[screen](Size size) {
            return size.first > screen.first || size.second > screen.second;
        }),choices.end());
    }
    std::sort(choices.begin()+2, choices.end());
    choices.erase(std::unique(choices.begin(), choices.end()), choices.end());
    if (std::find(choices.begin(), choices.end(), selected) == choices.end()) selected = custom;
    const int position = static_cast<int>(std::find(choices.begin(), choices.end(), selected) - choices.begin());
    page = position / perPage;
    ssui.modal = modal;
    ssui.focus = firstButton + position % perPage;
}

static void turnPage(int direction) {
    const int last = (static_cast<int>(choices.size()) - 1) / perPage;
    page = std::max(0, std::min(last, page + direction));
    ssui.focus = firstButton;
}

static void close() {
    ssui.modal = 0;
    ssui.focus = 2200 + setting;
}

static void click(const stcHit_t &hit) {
    if (hit.id == 3200) { close(); return; }
    if (hit.id == 3600 || hit.id == 3601) { turnPage(hit.id == 3600 ? -1 : 1); return; }
    const int row = hit.id - firstButton, index = page * perPage + row;
    if (row < 0 || row >= perPage || index >= static_cast<int>(choices.size())) return;
    const auto size = choices[index];
    if (size == selected) { close(); return; }
    auto result = SSUI_Call(102, setting, 0, 0, "r_mode", size == desktop ? "-2" : "-1");
    if (result.status >= 0 && size.first > 0) {
        result = SSUI_Call(102, 2, 0, 0, "r_customwidth", std::to_string(size.first).c_str());
        if (result.status >= 0)
            result = SSUI_Call(102, 3, 0, 0, "r_customheight", std::to_string(size.second).c_str());
    }
    SSUI_Status(result);
    close();
}

static void draw() {
    const float scale = RUI_WideScale();
    auto x = [scale](float position) { return 320.f + (position - 320.f) * scale; };
    auto button = [&](float left, float y, float width, const char *text, int id, bool active = false) {
        const float boxX = x(left), boxW = width * scale;
        const bool focus = scui.pointerMode ? SCUI_Over(boxX, y, boxW, 24) : ssui.focus == id;
        vec4_t color;
        MSUI_Color(color, active, focus);
        RUI_Control(boxX, y, boxW, 24, "action", active, focus);
        RUI_ButtonLabel(boxX, y, boxW, 24, .57f, text, color);
        SCUI_Hit(boxX, y, boxW, 24, id, 0, 0);
    };
    UI_FillRect(x(45), 135, 550*scale, 288, scuInk);
    SCUI_Text(x(65), 152, .78f, "Resolution", scuCyan);
    SCUI_Text(x(65), 175, .51f, "Desktop follows your active display automatically.", scuMuted);
    const int count = static_cast<int>(choices.size());
    for (int row = 0, index = page * perPage; row < perPage && index < count; ++row, ++index) {
        button(65+(row%3)*172, 199+(row/3)*30, 165, label(choices[index]).c_str(),
               firstButton+row, choices[index] == selected);
    }
    button(65, 379, 85, "Cancel", 3200);
    SCUI_Text(x(190), 385, .55f, va("%d / %d", page+1, (count+perPage-1)/perPage), scuMuted);
    if (page > 0) button(365, 379, 100, "Previous", 3600);
    if ((page+1)*perPage < count) button(475, 379, 100, "Next", 3601);
}
}
