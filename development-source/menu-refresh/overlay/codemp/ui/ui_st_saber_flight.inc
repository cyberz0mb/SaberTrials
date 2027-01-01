// Inspecting a hilt, the Force way: it lifts off the workbench, rushes at the
// player, and hangs in front of them to be turned and brought closer. Leaving
// eases it back down onto the table. Both ends match the workbench exactly.
static const rectDef_t swfScreen = {0, 0, 640, 480};
static const rectDef_t swfBack = {24, 446, 66, 24};
static const rectDef_t swfReset = {274, 446, 92, 24};
static const rectDef_t swfOther = {494, 446, 122, 24};
static constexpr int swfPullTime = 1150, swfReturnTime = 820;
static constexpr float swfRest = 25, swfNear = 10.5f;

static void SWF_Force(bool pull)
{
	// From the player's own game files.
	const sfxHandle_t sound = trap->S_RegisterSound(pull ? "sound/weapons/force/pull.wav" : "sound/weapons/force/push.wav");
	if (sound) trap->S_StartLocalSound(sound, CHAN_AUTO);
}

static float SWF_Smooth(float t)
{
	t = Com_Clamp(0, 1, t);
	return t * t * (3 - 2 * t);
}

static float SWF_Mix(float a, float b, float t) { return a + (b - a) * t; }

// The same turn, written so that the way there from "near" is the short one.
static float SWF_Nearest(float angle, float near)
{
	return angle + 360 * floorf((near - angle) / 360 + .5f);
}

static void SWF_Lift(bool second)
{
	swi.second = second;
	swi.dragging = false;
	swf.phase = SWI_Pull;
	swf.started = refresh::now();
	swf.from = swf.shown = SWB_TablePose(second);
	swf.yaw = 0;
	swf.pitch = -12;
	swf.distance = swfRest;
	swf.drift = swf.hover = 0;
	swf.swapping = false;
	SWF_Force(true);
}

static void SWF_Open(menuDef_t *menu, bool second)
{
	swi.menu = menu;
	SWF_Lift(second);
}

static void SWF_Leave(bool swap)
{
	if (swf.phase == SWI_Return) return;
	swi.dragging = false;
	swf.phase = SWI_Return;
	swf.started = refresh::now();
	swf.from = swf.shown;
	swf.swapping = swap;
	SWF_Force(false);
}

static void SWF_Zoom(float amount)
{
	swf.distance = Com_Clamp(11.f, 70.f, swf.distance * expf(amount));
}

static void SWF_Input(float dt)
{
	if (trap->Key_GetCatcher() & KEYCATCH_CONSOLE) {
		swi.dragging = false;
		return;
	}
	const float stickX = trap->Cvar_VariableValue("st_uiRightStickX") / 32767.f;
	const float stickY = trap->Cvar_VariableValue("st_uiRightStickY") / 32767.f;
	const float x = Com_Clamp(-1, 1, stickX + trap->Key_IsDown(A_CURSOR_RIGHT) - trap->Key_IsDown(A_CURSOR_LEFT));
	const float y = Com_Clamp(-1, 1, stickY + trap->Key_IsDown(A_CURSOR_DOWN) - trap->Key_IsDown(A_CURSOR_UP));
	swf.yaw += 155 * dt * x;
	swf.pitch += 155 * dt * y;
	if (fabsf(x) > .1f || fabsf(y) > .1f) swf.drift = -1;
	SWF_Zoom(1.35f * dt * trap->Cvar_VariableValue("st_uiBumperZoom"));
}

// Moves the saber for this frame. Returns how far the table has faded, 0 to 1.
static float SWF_Advance()
{
	const float dt = Com_Clamp(0, 50, uiInfo.uiDC.frameTime) * .001f;
	const int elapsed = refresh::now() - swf.started;
	const bool still = !refresh::motion();
	const float time = refresh::now() * .001f;
	SWI_Pose &pose = swf.shown;

	if (swf.phase == SWI_Pull) {
		const float t = still ? 1.f : elapsed / (float)swfPullTime;
		if (t < 1) {
			const SWI_Pose &from = swf.from;
			// It stirs on the table first, then leaves faster and faster.
			const float stir = Com_Clamp(0, 1, t / .20f), rush = Com_Clamp(0, 1, (t - .16f) / .42f);
			const float settle = Com_Clamp(0, 1, (t - .58f) / .42f);
			const float go = rush * rush * (1.9f - .9f * rush), shake = stir * (1 - rush);
			pose.depth = SWF_Mix(from.depth, swfNear, go) + (swfRest - swfNear) * SWF_Smooth(settle);
			pose.left = SWF_Mix(from.left + .16f * shake * sinf(time * 61), 0, go);
			pose.up = SWF_Mix(from.up + 1.1f * SWF_Smooth(stir) + .13f * shake * sinf(time * 47 + 1), 0, go);
			pose.yaw = SWF_Mix(from.yaw, 360, SWF_Smooth(Com_Clamp(0, 1, (t - .16f) / .70f)));
			pose.pitch = SWF_Mix(from.pitch, -12, go) + 9 * sinf(settle * M_PI) * (1 - settle);
			return SWF_Smooth(t / .55f);
		}
		swf.phase = SWI_Hold;
		pose = {swfRest, 0, 0, -12, 0};
	}
	if (swf.phase == SWI_Hold) {
		SWF_Input(dt);
		// Until it is touched it turns slowly by itself.
		if (swf.drift >= 0 && !still) { swf.drift = std::min(1.f, swf.drift + dt * .8f); swf.yaw += 9 * dt * swf.drift; }
		const float follow = still ? 1.f : 1 - expf(-9 * dt);
		swf.hover = still ? 0 : std::min(1.f, swf.hover + dt * 1.2f);
		pose.depth += (swf.distance - pose.depth) * follow;
		pose.yaw += (swf.yaw + 1.6f * swf.hover * sinf(time * .8f) - pose.yaw) * follow;
		pose.pitch += (swf.pitch + 1.8f * swf.hover * sinf(time * 1.1f + 1) - pose.pitch) * follow;
		pose.up = .020f * pose.depth * swf.hover * sinf(time * 1.45f);
		pose.left = .010f * pose.depth * swf.hover * sinf(time * .9f + 2);
		return 1;
	}
	const float t = still ? 1.f : elapsed / (float)swfReturnTime;
	if (t >= 1) {
		const bool second = swi.second;
		if (swf.swapping) { SWF_Lift(!second); return 0; }
		swi = {};
		return 0;
	}
	// A push away, a glide along a low arc, and a soft landing.
	const SWI_Pose table = SWB_TablePose(swi.second), &from = swf.from;
	const float glide = refresh::easeOut(t), settle = SWF_Smooth(t);
	const float go = SWF_Mix(settle, glide, .55f);
	pose.depth = SWF_Mix(from.depth, table.depth, go);
	pose.left = SWF_Mix(from.left, table.left, go);
	pose.up = SWF_Mix(from.up, table.up, go) + .085f * table.depth * sinf(go * M_PI) * (1 - go);
	pose.yaw = SWF_Mix(from.yaw, SWF_Nearest(table.yaw, from.yaw), go);
	pose.pitch = SWF_Mix(from.pitch, SWF_Nearest(table.pitch, from.pitch), go);
	return 1 - SWF_Smooth(t / .85f);
}

// Light torn off the table and streaming past the player during the pull.
static void SWF_Streaks(float t)
{
	if (t <= .12f || t >= .95f) return;
	const float run = (t - .12f) / .83f;
	const float ox = 224, oy = 245;
	for (int i = 0; i < 40; ++i) {
		const float seed = i * .618034f - floorf(i * .618034f), other = i * .754878f - floorf(i * .754878f);
		const float angle = (i + 1.7f * other) * 2.399963f;
		const float life = Com_Clamp(0, 1, (run * 1.7f - other * .7f) * (.8f + .4f * seed));
		if (life <= 0 || life >= 1) continue;
		const float reach = life * life * (120 + 330 * seed), size = 1.5f + (4 + 5 * other) * life;
		const float cx = ox + (320 - ox) * life + cosf(angle) * reach, cy = oy + (240 - oy) * life + sinf(angle) * reach * .8f;
		refresh::image("mote", cx - size * refresh::aspect(), cy - size, size * 2 * refresh::aspect(), size * 2,
			i % 4 ? refresh::cyan : refresh::text, .55f * sinf(life * M_PI));
	}
}

// The blades slide in as it stirs and slide out again as it lands.
static float SWF_Blades()
{
	if (SWB_BladesOff() || !refresh::motion()) return 0;
	const int elapsed = refresh::now() - swf.started;
	if (swf.phase == SWI_Pull) return 1 - SWF_Smooth(elapsed / (swfPullTime * .22f));
	if (swf.phase == SWI_Return && !swf.swapping) return SWF_Smooth((elapsed - swfReturnTime * .66f) / (swfReturnTime * .34f));
	return 0;
}

static void SWF_Draw(menuDef_t *menu)
{
	const float away = SWF_Advance();
	if (!swi.menu) return;

	refresh::fill(0, 0, 640, 480, refresh::ink, .985f * away);
	const float pulse = refresh::motion() ? .5f + .5f * sinf(refresh::now() * .0012f) : .5f;
	refresh::image("mote", 40, 20, 560, 420, refresh::cyan, (.17f + .05f * pulse) * away);
	if (swf.phase == SWI_Pull) SWF_Streaks((refresh::now() - swf.started) / (float)swfPullTime);

	const bool dual = SWI_Dual(), second = dual && swi.second;
	const bool drawn = SWI_DrawHiltAt(Menu_FindItemByName(menu, second ? "saber2" : "saber"), swfScreen, swf.shown, SWF_Blades());

	// Words and buttons wait until it hangs still, and go first when it leaves.
	const float in = swf.phase == SWI_Hold ? std::max(swf.hover, refresh::motion() ? 0.f : 1.f) : 0.f;
	if (in <= 0) return;
	char name[MAX_QPATH], title[1024];
	trap->Cvar_VariableStringBuffer(second ? "ui_saber2" : "ui_saber", name, sizeof(name));
	if (!name[0] || !UI_SaberProperNameForSaber(name, title)) title[0] = 0;
	if (!title[0]) Q_strncpyz(title, name, sizeof(title));
	const auto tinted = [in](const float *color, vec4_t out) { memcpy(out, color, sizeof(vec4_t)); out[3] *= in; };
	vec4_t color;
	tinted(refresh::text, color);
	RUI_ButtonLabel(100, 386, 440, 30, 1.12f, title, color);
	refresh::blade(250, 417, 140, refresh::cyan, in, .8f * in, 1.1f);
	tinted(refresh::muted, color);
	const bool pad = trap->Cvar_VariableValue("st_controllerActive") != 0;
	RUI_ButtonLabel(100, 421, 440, 18, .58f, !drawn ? "This hilt cannot be shown" :
		pad ? "Right stick turns it. Bumpers bring it closer. Back puts it down." :
		"Drag to turn it. Scroll to bring it closer. Right click puts it back.", color);
	if (in < .35f) return;
	shell::button(swfBack, "Back", SWI_Hover(swfBack), false, false, true, .64f);
	shell::button(swfReset, "Reset view", SWI_Hover(swfReset), false, false, true, .64f);
	if (dual) shell::button(swfOther, second ? "Inspect saber 1" : "Inspect saber 2", SWI_Hover(swfOther), false, false, true, .64f);
}

static bool SWF_Key(int key, qboolean down)
{
	if (!down) {
		if (key == A_MOUSE1) swi.dragging = false;
		return true;
	}
	if (key & K_CHAR_FLAG) return true;
	const bool click = key == A_MOUSE1;
	if (key == A_ESCAPE || key == A_JOY1 || key == A_MOUSE2 || (click && SWI_Hover(swfBack))) SWF_Leave(false);
	else if (swf.phase != SWI_Hold) return true;
	else if (key == A_JOY2 || (click && SWI_Hover(swfReset))) {
		refresh::play(refresh::Sound::Confirm);
		// Turn back the short way, and hang still from here.
		swf.yaw = SWF_Nearest(0, swf.shown.yaw);
		swf.pitch = SWF_Nearest(-12, swf.shown.pitch);
		swf.distance = swfRest;
		swf.drift = -1;
	} else if (SWI_Dual() && (key == A_JOY3 || (click && SWI_Hover(swfOther)))) SWF_Leave(true);
	else if (click) swi.dragging = true;
	else if (key == A_MWHEELUP || key == '+' || key == '=' || key == A_KP_PLUS) SWF_Zoom(-.16f);
	else if (key == A_MWHEELDOWN || key == '-' || key == A_KP_MINUS) SWF_Zoom(.16f);
	return true;
}

static bool SWF_Mouse(int dx, int dy)
{
	if (swi.dragging && swf.phase == SWI_Hold) {
		swf.yaw -= dx * .65f;
		swf.pitch += dy * .65f;
		swf.drift = -1;
	}
	return true;
}
