#include "st_brand.h"

// The open lane runs from the focused button tip to the character aperture.
// Scale both textures as one unit, preserving their pixel aspect on wide screens.
static void ST_DrawMenuTitle()
{
	const float center = (173.f + 427.f) * .5f;
	const float aspect = uiInfo.uiDC.xscale / uiInfo.uiDC.yscale;
	float width, height;
	ST_BrandSize(aspect, 218.f, 153.f, &width, &height);
	const float wordWidth = width * .667f;
	const float wordHeight = wordWidth * aspect / 8.f;
	const float top = 52.f;
	const float logoTop = top + wordHeight * .82f;
	// Keep the moving hangar lights from washing out the additive logo.
	const qhandle_t shadow = trap->R_RegisterShaderNoMip("st/profile_stage/contact");
	if (shadow) {
		const vec4_t shade = {0, 0, 0, .84f};
		trap->R_SetColor(shade);
		UI_DrawHandlePic(center - width * .76f, logoTop - height * .26f,
		                 width * 1.52f, height * 1.52f, shadow);
		UI_DrawHandlePic(center - wordWidth * .80f, top - wordHeight * 1.45f,
		                 wordWidth * 1.60f, wordHeight * 3.9f, shadow);
		trap->R_SetColor(NULL);
	}
	const qhandle_t title = trap->R_RegisterShaderNoMip("ui/assets/sabertrials/main/starwars.png");
	if (title) {
		const vec4_t silver = {.69f, .72f, .74f, 1};
		trap->R_SetColor(silver);
		UI_DrawHandlePic(center - wordWidth * .5f, top, wordWidth, wordHeight, title);
		trap->R_SetColor(NULL);
	} else {
		const char *text = "STAR WARS";
		RUI_Text(center - .5f * RUI_Width(text, .82f), top + 4.f, .82f, text, ruWhite);
	}
	ST_DrawBrandTexture(center - width * .5f, logoTop, width, height,
	                    trap->R_RegisterShaderNoMip(ST_BRAND_LOGO));
}

static void ST_DrawBrand(float center, float y, float maxWidth, float maxHeight, float scale)
{
	const char *wordmark = "S T A R   W A R S";
	RUI_Text(center - RUI_Width(wordmark, scale) / 2, y, scale, wordmark, ruWhite);
	float width, height;
	ST_BrandSize(uiInfo.uiDC.xscale / uiInfo.uiDC.yscale, maxWidth, maxHeight, &width, &height);
	const qhandle_t logo = trap->R_RegisterShaderNoMip(ST_BRAND_LOGO);
	ST_DrawBrandTexture(center - width / 2, y + 18, width, height, logo);
}
