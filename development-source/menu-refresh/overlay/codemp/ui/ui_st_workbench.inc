/* Saber workbench. Native saber definitions, models and saved equipment. */
#include "st_crystal.h"
extern void UI_SaberDrawBlades(itemDef_t *item, vec3_t origin, vec3_t angles);

enum SWB_Action {
	SWB_Back, SWB_Apply, SWB_Cancel, SWB_Family, SWB_Editor, SWB_Slot, SWB_Search,
	SWB_Hilt, SWB_Color, SWB_Blade, SWB_Channel, SWB_Hex, SWB_ResetRgb, SWB_WhiteCore, SWB_Ignite, SWB_Inspect, SWB_Angle, SWB_Hand, SWB_Stances, SWB_Combat, SWB_Trails
};

static const rectDef_t swbStage = {23, 113, 401, 267};
static const rectDef_t swbScene = {23, 149, 401, 192};
static const rectDef_t swbList = {437, 165, 177, 209};
static const rectDef_t swbAngle = {321, 350, 92, 22};
static const char *const swbTypes[] = {"single", "dual", "staff"};
static const char *const swbCvars[] = {
	"ui_saber", "ui_saber2", "ui_saber_color", "ui_saber2_color", "ui_saberHand", "ui_saber_type",
	stCrystalDrafts[0], stCrystalDrafts[1], ST_WHITE_CORE_DRAFT,"ui_stJaStyle1","ui_stJaStyle2","ui_st_bladeGlow"
};
static constexpr int swbRows = 9;
static constexpr int swbSettingCount = ARRAY_LEN(swbCvars);

struct SWB_Control {
	rectDef_t rect;
	SWB_Action action;
	int value;
};

static struct {
	menuDef_t *menu;
	bool crystal, second, dark, searching, angleDrag, scrollDrag, child;
	int scroll, focus, blade, channelDrag;
	bool hexEditing;
	char hex[7];
	float angle, scrollGrab;
	char query[64], saved[swbSettingCount][MAX_QPATH], childDraft[swbSettingCount][MAX_QPATH];
} swb;

static std::vector<SWB_Control> swbControls;
static std::vector<int> swbResults;
static std::vector<std::string> swbHiltTitles[2];

// Ask the engine about the current connection, including advertised RGB restrictions.
static bool SWB_JA(bool rgb=false) {
    if(!ST_IsPersonalFrontend())return false;
    static int frame=-1;
    static stcReply_t reply={};
    if(frame!=uiInfo.uiDC.realTime){
        stcRequest_t request={};request.op=1200;reply={};
        trap->Controls(&request,&reply);
        frame=uiInfo.uiDC.realTime;
    }
    return rgb?reply.b:reply.a;
}
static const char *SWB_JAStyle(int slot){return slot?"ui_stJaStyle2":"ui_stJaStyle1";}
static int SWB_FamilyIndex()
{
	const char *type = UI_Cvar_VariableString("ui_saber_type");
	return LUI_Name(type, "staff") ? 2 : LUI_Name(type, "dual") ? 1 : 0;
}

static void SWB_Read(char (&snapshot)[swbSettingCount][MAX_QPATH])
{
	for (int i = 0; i < swbSettingCount; ++i)
		trap->Cvar_VariableStringBuffer(swbCvars[i], snapshot[i], sizeof(snapshot[i]));
}

static void SWB_Restore(const char (&snapshot)[swbSettingCount][MAX_QPATH])
{
	for (int i = 0; i < swbSettingCount; ++i)
		trap->Cvar_Set(swbCvars[i], snapshot[i]);
	UI_UpdateSaberHilt(qfalse);
	if (SWI_Dual())
		UI_UpdateSaberHilt(qtrue);
}

static bool SWB_Dirty()
{
	char draft[swbSettingCount][MAX_QPATH];
	SWB_Read(draft);
	for (int i = 0; i < swbSettingCount; ++i)
		if (i != 5 && Q_stricmp(draft[i], swb.saved[i]))
			return true;
	return false;
}

static void SWB_Title(const char *name, char (&title)[1024])
{
	if (!UI_SaberProperNameForSaber(name, title) || !title[0])
		Q_strncpyz(title, name, sizeof(title));
	Q_CleanStr(title);
}

static void SWB_Filter()
{
	swbResults.clear();
	const auto &titles = swbHiltTitles[SWB_FamilyIndex() == 2];
	for (int i = 0; i < (int)titles.size(); ++i)
		if (!swb.query[0] || Q_stristr(titles[i].c_str(), swb.query))
			swbResults.push_back(i);
	swb.scroll = 0;
}

static void SWB_Start(menuDef_t *menu)
{
	if (swb.menu == menu && !swb.child)
		return;
	if (swb.menu == menu && swb.child) {
		SWB_Restore(swb.childDraft);
		swb.child = false;
		return;
	}

	swb = {};
	swb.menu = menu;
	swb.focus = -1;
	swb.channelDrag = -1;
	for (int saber = 0; saber < 2; ++saber) {
		char saved[ST_CRYSTAL_TEXT_SIZE + 1];
		int colors[MAX_BLADES];
		trap->Cvar_VariableStringBuffer(stCrystalCvars[saber], saved, sizeof(saved));
		ST_CrystalParse(saved, colors);
        if(SWB_JA()) {
            int savedRGB=SWB_JA(true)?(int)trap->Cvar_VariableValue(saber?"st_jaRGB2":"st_jaRGB1"):ST_CRYSTAL_DEFAULT;
            std::fill(colors,colors+MAX_BLADES,savedRGB);
            trap->Cvar_Set(SWB_JAStyle(saber),va("%d",(int)trap->Cvar_VariableValue(saber?"st_jaStyle2":"st_jaStyle1")));
        }
		char normalized[ST_CRYSTAL_TEXT_SIZE];
		ST_CrystalFormat(colors, normalized);
		trap->Cvar_Set(stCrystalDrafts[saber], normalized);
	}
	trap->Cvar_Set(ST_WHITE_CORE_DRAFT, trap->Cvar_VariableValue(ST_WHITE_CORE_CVAR) != 0 ? "1" : "0");
	trap->Cvar_Set("ui_st_bladeGlow", va("%d",(int)Com_Clamp(0,100,trap->Cvar_VariableValue("st_bladeGlow"))));
	SWB_Read(swb.saved);
	const char *primary = swb.saved[0];
	bool staff = false;
	for (int list = 0; list < 2; ++list) {
		auto &titles = swbHiltTitles[list];
		titles.clear();
		const char *const *hilts = list ? saberStaffHiltInfo : saberSingleHiltInfo;
		for (int i = 0; i < MAX_SABER_HILTS && hilts[i]; ++i) {
			char title[1024];
			SWB_Title(hilts[i], title);
			titles.emplace_back(title);
			if (list && !Q_stricmp(hilts[i], primary))
				staff = true;
		}
	}
	const char *secondary = swb.saved[1];
	const int family = staff ? 2 : (*secondary && Q_stricmp(secondary, "none")) ? 1 : 0;
	trap->Cvar_Set("ui_saber_type", swbTypes[family]);
	Q_strncpyz(swb.saved[5], swbTypes[family], sizeof(swb.saved[5]));
	SWB_Filter();
}

static bool SWB_Track(const rectDef_t &rect, SWB_Action action, int value = 0)
{
	const bool focus = (int)swbControls.size() == swb.focus;
	swbControls.push_back({rect, action, value});
	// The table is out of reach while a saber is in the air.
	return (focus || SWI_Hover(rect)) && (themeClassic || !swi.menu);
}

static void SWB_Text(const rectDef_t &r, const char *label, float scale, const float *color, bool center = false)
{
	if(themeClassic){
        RUI_ButtonLabel(r.x,r.y,r.w,r.h,scale,label,color,center?ITEM_ALIGN_CENTER:ITEM_ALIGN_LEFT,5);
        return;
    }
    float width = RUI_Width(label, scale);
	if (width > r.w - 10) {
		scale *= (r.w - 10) / width;
		width = r.w - 10;
	}
	RUI_Text(center ? r.x + (r.w - width) / 2 : r.x + 5, r.y + 5, scale, label, color);
}

static bool SWB_Locked(SWB_Action action,int value) {
    if(action==SWB_Channel && value==3)return false;
    if(SWB_JA(true) && (action==SWB_Channel || action==SWB_Hex || action==SWB_ResetRgb ||
        action==SWB_WhiteCore || (action==SWB_Color && value==6)))return false;
    return ST_IsPersonalFrontend() && (action==SWB_Hand || action==SWB_Stances || action==SWB_Combat ||
        action==SWB_Channel || action==SWB_Hex || action==SWB_ResetRgb || action==SWB_WhiteCore ||
        action==SWB_Blade || (action==SWB_Color && value>=6));
}
static void SWB_Button(const rectDef_t &r, const char *label, SWB_Action action, int value = 0, bool selected = false)
{
	const bool focus = SWB_Track(r, action, value);
	if (!themeClassic) {
		const bool locked = SWB_Locked(action, value);
		if (action == SWB_Family || action == SWB_Editor || action == SWB_Slot)
			shell::link(r.x, r.y, r.w, r.h, label, selected, focus, .68f);
		else if (action == SWB_Apply)
			shell::button(r, label, focus, true, false, true, .70f);
		else if (action == SWB_WhiteCore && !SWB_JA()) {
			shell::toggle(r.x + 1, r.y + 7, selected, focus);
			RUI_ButtonLabel(r.x + 32, r.y, r.w - 32, r.h, .62f, "White core", locked ? scuMuted : focus ? refresh::text : refresh::muted, ITEM_ALIGN_LEFT, 1);
		} else shell::button(r, label, focus, false, false, !locked, .64f);
		return;
	}
	RUI_Control(r.x, r.y, r.w, r.h, "button", selected, focus);
	RUI_ButtonLabel(r.x, r.y, r.w, r.h, .66f, label,
		SWB_Locked(action,value) ? scuMuted : themeClassic ? (focus || selected ? colorWhite : classicGold) : focus || selected ? ruCyan : ruWhite);
}

static void SWB_DrawSaber(menuDef_t *menu, int slot, int family, float distance)
{
	itemDef_t *item = Menu_FindItemByName(menu, slot ? "saber2" : "saber");
	if (!item || (!item->ghoul2 && !item->asset) || !item->typeData.model)
		return;
	refEntity_t model = {};
	model.ghoul2 = item->ghoul2;
	model.hModel = item->asset;
	model.customSkin = item->typeData.model->g2skin;
	model.radius = 1000;
	vec3_t angles = {-7, swb.angle, 90};
	AnglesToAxis(angles, model.axis);
	VectorCopy(item->typeData.model->g2scale, model.modelScale);
	if (model.ghoul2)
		UI_ScaleModelAxis(&model);
	VectorSet(model.origin, distance, swb.dark || family == 2 ? 0 : 17,
		family == 1 ? (slot ? -7.5f : 6.5f) : -1.f);
	VectorCopy(model.origin, model.oldorigin);
	VectorCopy(model.origin, model.lightingOrigin);
	model.renderfx = RF_LIGHTING_ORIGIN | RF_NOSHADOW;
	trap->R_AddRefEntityToScene(&model);
	if (!swb.dark && model.ghoul2)
		UI_SaberDrawBlades(item, model.origin, angles);
}

static void SWB_DrawScene(menuDef_t *menu, int away = -1)
{
	refdef_t view = {};
	view.rdflags = RDF_NOWORLDMODEL;
	view.time = uiInfo.uiDC.realTime;
	view.x = swbScene.x * uiInfo.uiDC.xscale;
	view.y = swbScene.y * uiInfo.uiDC.yscale;
	view.width = swbScene.w * uiInfo.uiDC.xscale;
	view.height = swbScene.h * uiInfo.uiDC.yscale;
	view.fov_y = 32;
	const float tangent = tanf(view.fov_y * M_PI / 360.f) * view.width / view.height;
	view.fov_x = atan2f(tangent, 1) * (360.f / M_PI);
	AxisClear(view.viewaxis);
	const int family = SWB_FamilyIndex();
	const float distance = (swb.dark ? 28 : family == 2 ? 62 : 39) / tangent;
	trap->R_ClearScene();
	vec3_t light = {distance - 48, -18, 38};
	trap->R_AddLightToScene(light, 140, .68f, .88f, 1.f);
	VectorSet(light, distance - 25, 27, -19);
	trap->R_AddLightToScene(light, 95, 1.f, .79f, .5f);
	if (away != 0) SWB_DrawSaber(menu, 0, family, distance);
	if (family == 1 && away != 1)
		SWB_DrawSaber(menu, 1, family, distance);
	trap->R_RenderScene(&view);
}

// The same saber as SWB_DrawSaber puts on the table, seen by the camera that
// fills the screen, so that it leaves and lands without a jump.
static SWI_Pose SWB_TablePose(int slot)
{
	const float eye = tanf(32 * M_PI / 360.f), full = tanf(35 * M_PI / 360.f);
	const float wide = eye * swbScene.w * uiInfo.uiDC.xscale / (swbScene.h * uiInfo.uiDC.yscale);
	const int family = SWB_FamilyIndex();
	const float distance = (swb.dark ? 28 : family == 2 ? 62 : 39) / wide;
	const float left = swb.dark || family == 2 ? 0 : 17, up = family == 1 ? (slot ? -7.5f : 6.5f) : -1.f;
	const float depth = distance * eye * 480.f / (full * swbScene.h);
	const float x = swbScene.x + swbScene.w * .5f * (1 - left / (distance * wide));
	const float y = swbScene.y + swbScene.h * .5f * (1 - up / (distance * eye));
	const float fullWide = full * 640 * uiInfo.uiDC.xscale / (480 * uiInfo.uiDC.yscale);
	return {depth, (1 - x / 320) * depth * fullWide, (1 - y / 240) * depth * full, -7, swb.angle};
}

static bool SWB_BladesOff() { return swb.dark; }

static float SWB_ThumbHeight()
{
	return Com_Clamp(18, swbList.h, swbList.h * swbRows / std::max(1, (int)swbResults.size()));
}

static int SWB_MaxScroll()
{
	return std::max(0, (int)swbResults.size() - swbRows);
}

static rectDef_t SWB_Thumb()
{
	const float h = SWB_ThumbHeight();
	const float progress = (float)swb.scroll / std::max(1, SWB_MaxScroll());
	return {611, swbList.y + (swbList.h - h) * progress, 4, h};
}

static void SWB_DrawHilts()
{
	const rectDef_t search = {438, 132, 176, 24};
	const bool focus = SWB_Track(search, SWB_Search);
	if (themeClassic) RUI_Control(search.x, search.y, search.w, search.h, "field", swb.searching, focus);
	else refresh::field(search.x, search.y, search.w, search.h, refresh::ease(refresh::key(search.x, search.y, 45), focus || swb.searching));
	const char *text = swb.query[0] ? swb.query : swb.searching ? "|" : "Search hilts";
	SWB_Text(search, text, .67f, swb.query[0] || swb.searching ? ruWhite : themeClassic ? ruCyan : refresh::muted);

	const bool staff = SWB_FamilyIndex() == 2;
	const auto &titles = swbHiltTitles[staff];
	const char *const *hilts = staff ? saberStaffHiltInfo : saberSingleHiltInfo;
	char selected[MAX_QPATH];
	trap->Cvar_VariableStringBuffer(swb.second ? "ui_saber2" : "ui_saber", selected, sizeof(selected));
	const vec4_t current = {.04f, .24f, .31f, .8f};
	const vec4_t row = {.021f, .061f, .085f, .57f};
	if (swbResults.empty())
		SWB_Text({437, 170, 170, 23}, "No matching hilts", .65f, ruWhite);
	for (int i = 0; i < swbRows && i + swb.scroll < (int)swbResults.size(); ++i) {
		const int index = swbResults[i + swb.scroll];
		const rectDef_t r = {437, swbList.y + i * 23, 167, 21};
		const bool hot = SWB_Track(r, SWB_Hilt, index);
		const bool active = !Q_stricmp(selected, hilts[index]);
		if (!themeClassic) {
			shell::row(r.x, r.y, r.w, r.h, titles[index].c_str(), active, hot, .64f);
			continue;
		}
		if (active || (i % 2))
			UI_FillRect(r.x, r.y, r.w, r.h, active ? current : row);
		SWB_Text(r, titles[index].c_str(), .64f, hot || active ? ruCyan : ruWhite);
	}
	if (SWB_MaxScroll()) {
		const rectDef_t thumb = SWB_Thumb();
		if (!themeClassic) shell::scrollbar(610, swbList.y, 6, swbList.h, (float)swb.scroll / SWB_MaxScroll(), thumb.h, swb.scrollDrag || SWI_Hover({607, swbList.y, 11, swbList.h}));
		else {
		UI_FillRect(612, swbList.y, 2, swbList.h, current);
		UI_FillRect(thumb.x, thumb.y, thumb.w, thumb.h, ruCyan);
		}
	}
}

#include "ui_st_crystal_controls.inc"
#include "ui_st_trails.inc"

// The saber floats in the open over a pool of light, with its controls below
// it and the hilts or the crystal beside it.
static void SWB_PaintModern(menuDef_t *menu)
{
	const bool game = LUI_Name(menu->window.name, "ingame_saber");
	refresh::fill(0, 0, 640, 480, refresh::ink, RUI_Connected() ? 0.f : 1.f);
	shell::page("Saber workbench", game ? "Player" : "Profile");
	const int family = SWB_FamilyIndex();
	SWB_Button({24, 84, 60, 24}, "Single", SWB_Family, 0, family == 0);
	SWB_Button({90, 84, 90, 24}, "Dual sabers", SWB_Family, 1, family == 1);
	SWB_Button({186, 84, 54, 24}, "Staff", SWB_Family, 2, family == 2);
	int crystal[MAX_BLADES];
	SWB_CrystalDraft(crystal);
	const int rgb = SWB_CurrentRgb();
	vec4_t light = {ST_CrystalChannel(rgb, 0) / 255.f, ST_CrystalChannel(rgb, 1) / 255.f, ST_CrystalChannel(rgb, 2) / 255.f, 1};
	if (swb.dark) memcpy(light, refresh::cyan, sizeof(light));
	refresh::image("hologram", 24, 126, 400, 214, light, swb.dark ? .10f : .20f);
	refresh::fill(60, 338, 328, .6f, refresh::cyan, .22f);
	const bool lifted = SWI_Active(menu);
	if (!lifted || family == 1) SWB_DrawScene(menu, lifted ? swi.second : -1);
	SWB_Button({24, 352, 78, 24}, swb.dark ? "Blade off" : "Blade on", SWB_Ignite);
	SWB_Button({108, 352, 70, 24}, "Inspect", SWB_Inspect);
	RUI_ButtonLabel(262, 352, 52, 24, .62f, "Angle", refresh::muted, ITEM_ALIGN_RIGHT, 2);
	const bool angleFocus = SWB_Track(swbAngle, SWB_Angle);
	shell::track(323, 364, 86, (swb.angle + 25.f) / 50.f, angleFocus);

	SWB_Button({440, 84, 84, 24}, "Hilt", SWB_Editor, 0, !swb.crystal);
	SWB_Button({530, 84, 84, 24}, "Crystal", SWB_Editor, 1, swb.crystal);
	if (family == 1) {
		SWB_Button({440, 109, 84, 21}, "Saber 1", SWB_Slot, 0, !swb.second);
		SWB_Button({530, 109, 84, 21}, "Saber 2", SWB_Slot, 1, swb.second);
	}
	if (swb.crystal) SWB_DrawCrystals();
	else SWB_DrawHilts();

	const bool left = trap->Cvar_VariableValue("ui_saberHand") == 1;
	SWB_Button({24, 388, 86, 24}, left ? "Left hand" : "Right hand", SWB_Hand);
	SWB_Button({116, 388, 72, 24}, "Stances", SWB_Stances);
	SWB_Button({194, 388, 106, 24}, "Combat styles", SWB_Combat);
	SWB_Button({306, 388, 98, 24}, "Saber trails", SWB_Trails);
	SWB_Button({24, 446, 66, 24}, "Back", SWB_Back);
	if (SWB_Dirty()) {
		SWB_Button({98, 446, 112, 24}, "Cancel changes", SWB_Cancel);
		RUI_ButtonLabel(400, 446, 128, 24, .62f, "Unsaved changes", refresh::muted, ITEM_ALIGN_RIGHT, 2);
	}
	SWB_Button({540, 446, 76, 24}, "Apply", SWB_Apply, 0, true);
}

static bool SWB_Paint()
{
	menuDef_t *menu = Menu_GetFocused();
	if (!SWI_Menu(menu)) {
		trailMenu::editor.open=false;
		if (!swb.child)
			swb.menu = NULL;
		return false;
	}
	SWB_Start(menu);
	if (trailMenu::editor.open) {trailMenu::paint(menu);return true;}
	swbControls.clear();
	if (!themeClassic) { SWB_PaintModern(menu); return true; }
	const vec4_t solid = {.009f, .024f, .039f, 1.f};
	const vec4_t shade = {.003f, .013f, .021f, .80f};
	if(themeClassic)RUI_ClassicPanel(0,0,640,480);else UI_FillRect(0,0,640,480,RUI_Connected()?shade:solid);
	if(themeClassic)UI_DrawHandlePic(0,20,640,48,trap->R_RegisterShaderNoMip("gfx/menus/menu_blendbox"));
	else LUI_Frame();

	SWB_Text({150, 29, 340, 31}, "Saber workbench", 1.25f, ruCyan, true);
	SWB_Button({24, 34, 83, 23}, "< Profile", SWB_Back);
	RUI_Divider(23, 72, 594);
	const int family = SWB_FamilyIndex();
	SWB_Button({23, 81, 71, 24}, "Single", SWB_Family, 0, family == 0);
	SWB_Button({100, 81, 94, 24}, "Dual sabers", SWB_Family, 1, family == 1);
	SWB_Button({200, 81, 66, 24}, "Staff", SWB_Family, 2, family == 2);

	if(themeClassic)RUI_ClassicPanel(swbStage.x,swbStage.y,swbStage.w,swbStage.h);
	else SMUI_Image("gfx/st_workbench/bench.png", swbStage.x, swbStage.y, swbStage.w, swbStage.h);
	_UI_DrawRect(swbStage.x, swbStage.y, swbStage.w, swbStage.h, .65f, ruCyan);
	if (!SWI_Active(menu))
		SWB_DrawScene(menu);
	SWB_Button({33, 348, 81, 23}, swb.dark ? "Blade off" : "Blade on", SWB_Ignite);
	SWB_Button({119, 348, 88, 23}, "Inspect", SWB_Inspect);
	SWB_Text({267, 348, 51, 23}, "Angle", .65f, ruWhite);
	const bool angleFocus = SWB_Track(swbAngle, SWB_Angle);
	SWB_DrawSlider(323, 360, 86, (swb.angle + 25.f) / 50.f, ruGold, angleFocus);

	SWB_Button({437, 81, 82, 24}, "Hilt", SWB_Editor, 0, !swb.crystal);
	SWB_Button({525, 81, 89, 24}, "Crystal", SWB_Editor, 1, swb.crystal);
	if (family == 1) {
		SWB_Button({437, 107, 82, 21}, "Saber 1", SWB_Slot, 0, !swb.second);
		SWB_Button({525, 107, 89, 21}, "Saber 2", SWB_Slot, 1, swb.second);
	}
	if (swb.crystal)
		SWB_DrawCrystals();
	else
		SWB_DrawHilts();

	const bool left = trap->Cvar_VariableValue("ui_saberHand") == 1;
	SWB_Button({23, 391, 103, 23}, left ? "Left hand" : "Right hand", SWB_Hand);
	SWB_Button({131, 391, 71, 23}, "Stances", SWB_Stances);
	SWB_Button({207, 391, 112, 23}, "Combat styles", SWB_Combat);
	SWB_Button({324,391,98,23},"Saber trails",SWB_Trails);
	RUI_Divider(23, 426, 594);
	if (SWB_Dirty()) {
		SWB_Text({23, 437, 149, 24}, "Pending changes", .67f, ruGold);
		SWB_Button({388, 435, 126, 26}, "Cancel changes", SWB_Cancel);
	}
	SWB_Button({527, 435, 87, 26}, "Apply", SWB_Apply, 0, true);
	return true;
}

static void SWB_Return(menuDef_t *menu, bool apply)
{
	if (apply) {
		UI_UpdateSaberCvars();
		trap->Cvar_Set("st_bladeGlow", UI_Cvar_VariableString("ui_st_bladeGlow"));
        if(SWB_JA(true))for(int i=0;i<2;++i){
            int colors[MAX_BLADES];
            ST_CrystalParse(UI_Cvar_VariableString(stCrystalDrafts[i]),colors);
            trap->Cvar_Set(i?"st_jaRGB2":"st_jaRGB1",va("%d",colors[0]));
            trap->Cvar_Set(i?"st_jaStyle2":"st_jaStyle1",UI_Cvar_VariableString(SWB_JAStyle(i)));
        }
        if(!ST_IsPersonalFrontend()){
		for (int saber = 0; saber < 2; ++saber)
			trap->Cvar_Set(stCrystalCvars[saber], UI_Cvar_VariableString(stCrystalDrafts[saber]));
		trap->Cvar_Set(ST_WHITE_CORE_CVAR, UI_Cvar_VariableString(ST_WHITE_CORE_DRAFT));
        }
	} else {
		SWB_Restore(swb.saved);
	}
	const bool game = LUI_Name(menu->window.name, "ingame_saber");
	Menus_CloseByName(menu->window.name);
	Menus_ActivateByName(game ? "ingame_player" : "playerMenu");
	swb = {};
}

static void SWB_ChangeFamily(int family)
{
	const int previous = SWB_FamilyIndex();
	if (previous == family)
		return;
	trap->Cvar_Set("ui_saber_type", swbTypes[family]);
	if (previous == 2 || family == 2) {
		trap->Cvar_Set("ui_saber", family == 2 ? DEFAULT_SABER_STAFF : DEFAULT_SABER);
		UI_UpdateSaberHilt(qfalse);
	}
	trap->Cvar_Set("ui_saber2", family == 1 ? DEFAULT_SABER : "");
	if (family == 1)
		UI_UpdateSaberHilt(qtrue);
	swb.second = false;
	swb.blade = 0;
	SWB_Filter();
}

static void SWB_SetAngle()
{
	swb.angle = -25 + 50 * Com_Clamp(0, 1, (uiInfo.uiDC.cursorx - 323) / 86.f);
}

static void SWB_Activate(menuDef_t *menu, const SWB_Control &control)
{
	swb.searching = false;
	swb.hexEditing = false;
	if(SWB_Locked(control.action,control.value)){
        if(SWB_JA() && !SWB_JA(true) && (control.action==SWB_Channel || control.action==SWB_Hex ||
            control.action==SWB_ResetRgb || control.action==SWB_WhiteCore || (control.action==SWB_Color && control.value==6)))
            UI_PersonalNotice("RGB sabers are disabled by this JA+ server.");
        else UI_RequiresTrials();
        return;
    }
    switch (control.action) {
	case SWB_Back: SWB_Return(menu, false); break;
	case SWB_Apply: SWB_Return(menu, true); break;
	case SWB_Cancel: SWB_Restore(swb.saved); swb.second = false; swb.blade = 0; SWB_Filter(); break;
	case SWB_Family: SWB_ChangeFamily(control.value); break;
	case SWB_Trails: trailMenu::start(); break;
	case SWB_Editor: swb.crystal = control.value != 0; break;
	case SWB_Slot: swb.second = control.value != 0; swb.blade = 0; break;
	case SWB_Search: swb.searching = true; break;
	case SWB_Hilt: {
		const bool staff = SWB_FamilyIndex() == 2;
		const char *name = staff ? saberStaffHiltInfo[control.value] : saberSingleHiltInfo[control.value];
		trap->Cvar_Set(swb.second ? "ui_saber2" : "ui_saber", name);
		UI_UpdateSaberHilt(swb.second ? qtrue : qfalse);
		swb.blade = 0;
		break;
	}
	case SWB_Color: SWB_SetPreset(control.value); break;
	case SWB_Blade: {
		const int count = SWB_BladeCount();
		swb.blade = (swb.blade + count + control.value) % count;
		break;
	}
	case SWB_Channel: SWB_SetChannel(control.value, (SWB_ChannelValue(control.value) + 5) % (control.value == 3 ? 105 : 256)); break;
	case SWB_Hex: swb.hexEditing = true; swb.hex[0] = '\0'; break;
	case SWB_ResetRgb: SWB_StoreRgb(ST_CRYSTAL_DEFAULT, false); break;
	case SWB_WhiteCore:
        if(SWB_JA(true)){
            int style=(int)trap->Cvar_VariableValue(SWB_JAStyle(swb.second));
            trap->Cvar_Set(SWB_JAStyle(swb.second),va("%d",style<6 || style>=10?6:style+1));
            SWB_StoreRgb(SWB_CurrentRgb(),true);
            break;
        }
		trap->Cvar_Set(ST_WHITE_CORE_DRAFT, trap->Cvar_VariableValue(ST_WHITE_CORE_DRAFT) != 0 ? "0" : "1");
		break;
	case SWB_Ignite: swb.dark = !swb.dark; break;
	case SWB_Inspect:
		if (!themeClassic) { SWF_Open(menu, SWB_FamilyIndex() == 1 && swb.second); break; }
		swb.dark = false; swi.menu = menu; swi.second = swb.second; SWI_ResetView(); break;
	case SWB_Angle: swb.angle = swb.angle >= 25 ? -25 : std::min(25.f, swb.angle + 5.f); break;
	case SWB_Hand:
		trap->Cvar_Set("ui_saberHand", trap->Cvar_VariableValue("ui_saberHand") == 1 ? "0" : "1");
		break;
	case SWB_Stances:
	case SWB_Combat: {
		const bool game = LUI_Name(menu->window.name, "ingame_saber");
		SWB_Read(swb.childDraft);
		swb.child = true;
		Menus_CloseByName(menu->window.name);
		if (control.action == SWB_Stances)
			ST_UIStanceScript(game ? "stStanceOpenGame" : "stStanceOpenMain");
		else
			ST_UIHybridScript(game ? "stHybridOpenGame" : "stHybridOpenMain");
		break;
	}
	}
}

static bool SWB_Mouse()
{
	if (trailMenu::editor.open && SWI_Menu(Menu_GetFocused())) return trailMenu::mouse();
	if (!SWI_Menu(Menu_GetFocused()))
		return false;
	if (swb.menu != Menu_GetFocused())
		return true;
	if (swb.angleDrag)
		SWB_SetAngle();
	if (swb.channelDrag >= 0)
		SWB_DragChannel(swb.channelDrag);
	if (swb.scrollDrag) {
		const float travel = swbList.h - SWB_ThumbHeight();
		const float p = Com_Clamp(0, 1, (uiInfo.uiDC.cursory - swbList.y - swb.scrollGrab) / std::max(1.f, travel));
		swb.scroll = (int)(p * SWB_MaxScroll() + .5f);
	}
	return true;
}

static bool SWB_Key(int key, qboolean down)
{
	if (trailMenu::editor.open && SWI_Menu(Menu_GetFocused())) return trailMenu::key(key,down);
	menuDef_t *menu = Menu_GetFocused();
	if (!SWI_Menu(menu))
		return false;
	if (!down) {
		if (key == A_MOUSE1) {
			swb.angleDrag = swb.scrollDrag = false;
			swb.channelDrag = -1;
		}
		return true;
	}
	SWB_Start(menu);
	if (SWB_HexKey(key)) return true;
	if (key == A_ESCAPE || key == A_JOY1) {
		if (swb.searching)
			swb.searching = false;
		else
			SWB_Return(menu, false);
	} else if (key == A_JOY3) {
		SWB_Activate(menu, {{}, SWB_Inspect, 0});
	} else if (swb.searching && ((key & K_CHAR_FLAG) || key == A_BACKSPACE)) {
		const int c = key & ~K_CHAR_FLAG;
		const size_t length = strlen(swb.query);
		if (key == A_BACKSPACE || c == 8) {
			if (length)
				swb.query[length - 1] = '\0';
		} else if (c >= 32 && c < 127 && length + 1 < sizeof(swb.query)) {
			swb.query[length] = (char)c;
			swb.query[length + 1] = '\0';
		}
		SWB_Filter();
	} else if (key == A_MOUSE1) {
		swb.searching = false;
		swb.hexEditing = false;
		if (!swb.crystal && SWB_MaxScroll() && SWI_Hover({607, swbList.y, 11, swbList.h})) {
			const rectDef_t thumb = SWB_Thumb();
			swb.scrollGrab = SWI_Hover(thumb) ? uiInfo.uiDC.cursory - thumb.y : thumb.h / 2;
			swb.scrollDrag = true;
			SWB_Mouse();
		} else {
			for (const auto &control : swbControls)
				if (SWI_Hover(control.rect)) {
					swb.focus = -1;
					if (control.action == SWB_Angle) {
						swb.angleDrag = true;
						SWB_SetAngle();
					} else if (control.action == SWB_Channel) {
						swb.channelDrag = control.value;
						SWB_DragChannel(control.value);
					} else {
						SWB_Activate(menu, control);
					}
					break;
				}
		}
	} else if (!swb.crystal && (key == A_MWHEELUP || key == A_MWHEELDOWN ||
		key == A_PAGE_UP || key == A_PAGE_DOWN)) {
		const int step = key == A_MWHEELUP ? -2 : key == A_MWHEELDOWN ? 2 : key == A_PAGE_UP ? -swbRows : swbRows;
		swb.scroll = std::max(0, std::min(swb.scroll + step, SWB_MaxScroll()));
	} else if ((key == A_CURSOR_LEFT || key == A_CURSOR_RIGHT || key == A_JOY13 || key == A_JOY14) &&
		swb.focus >= 0 && swb.focus < (int)swbControls.size() && swbControls[swb.focus].action == SWB_Channel) {
		const int channel = swbControls[swb.focus].value;
		const int step = key == A_CURSOR_LEFT || key == A_JOY13 ? -5 : 5;
		SWB_SetChannel(channel, SWB_ChannelValue(channel) + step);
	} else if ((key == A_ENTER || key == A_JOY0) && swb.searching) {
		swb.searching = false;
	} else if ((key == A_ENTER || key == A_JOY0) && swb.focus >= 0 && swb.focus < (int)swbControls.size()) {
		SWB_Activate(menu, swbControls[swb.focus]);
	} else if (key == A_TAB || key == A_CURSOR_UP || key == A_CURSOR_DOWN || key == A_JOY11 || key == A_JOY12) {
		const int count = (int)swbControls.size();
		const bool back = key == A_CURSOR_UP || key == A_JOY11 || (key == A_TAB && trap->Key_IsDown(A_SHIFT));
		if (count)
			swb.focus = (swb.focus < 0 && back) ? count - 1 : (swb.focus + count + (back ? -1 : 1)) % count;
		swb.searching = false;
	}
	return true;
}

