static void R_WeatherBladeTint(const refEntity_t &blade, vec3_t color) {
    VectorSet(color,blade.shaderRGBA[0]/255.f,blade.shaderRGBA[1]/255.f,blade.shaderRGBA[2]/255.f);
    if (color[0]!=color[1] || color[1]!=color[2] || !blade.customShader) return;
    const shader_t *shader=R_GetShaderByHandle(blade.customShader);
    if (!shader) return;
    const char *name=shader->name;
    struct BladeColor { const char *name; vec3_t rgb; };
    static const BladeColor colors[]={
        {"red_glow",{1.f,.07f,.025f}}, {"orange_glow",{1.f,.32f,.025f}},
        {"yellow_glow",{1.f,.85f,.06f}}, {"green_glow",{.06f,1.f,.12f}},
        {"blue_glow",{.08f,.30f,1.f}}, {"purple_glow",{.66f,.07f,1.f}}
    };
    for (const auto &tint:colors)
        if (strstr(name,tint.name)) { VectorCopy(tint.rgb,color); return; }
}

static bool R_WeatherCoreTint(const refEntity_t &line, byte *rgb) {
    if (!line.customShader || !line.shaderRGBA[3]) return false;
    const shader_t *shader=R_GetShaderByHandle(line.customShader);
    if (!shader) return false;
    if (!Q_stricmp(shader->name,"gfx/st_crystals/rgbWhiteCore")) {
        rgb[0]=rgb[1]=rgb[2]=255;
        return true;
    }
    if (Q_stricmp(shader->name,"gfx/st_crystals/rgbCore") &&
        (Q_stricmpn(shader->name,"gfx/effects/sabers/",19) || !strstr(shader->name,"_line"))) return false;
    for(int c=0;c<3;++c) rgb[c]=line.shaderRGBA[c];
    return rgb[0]||rgb[1]||rgb[2];
}

// World faces only. Moving brush models and lights attached to entities have
// different transforms and must not leave stationary glows behind.
static bool R_WeatherLampAt(int index, vec3_t origin, vec3_t color, float &radius) {
    const auto &surface = tr.world->surfaces[index];
    if (!surface.data || !surface.shader || index >= tr.world->bmodels[0].numSurfaces) return false;
    if (*surface.data == SF_FLARE) {
        const auto &flare = *(const srfFlare_t *)surface.data;
        VectorMA(flare.origin, 2.f, flare.normal, origin);
        VectorCopy(flare.color,color);
        radius = 54.f;
        return true;
    }
    if (*surface.data != SF_FACE || surface.shader->isSky || (surface.shader->surfaceFlags & SURF_NODRAW)) return false;
    bool glow = false;
    for (int i = 0; i < surface.shader->numUnfoggedPasses && !glow; ++i)
        glow = surface.shader->stages[i] && surface.shader->stages[i]->glow;
    if (!glow) return false;
#ifdef ST_WEATHER_REND2
    const auto &bounds = surface.cullinfo.bounds;
    const auto &normal = surface.cullinfo.plane.normal;
#else
    const auto &face = *(const srfSurfaceFace_t *)surface.data;
    const auto &bounds = face.bounds;
    const auto &normal = face.plane.normal;
#endif
    const float extent = Distance(bounds[0], bounds[1]);
    if (extent < 3.f || extent > 124.f) return false;
    VectorAdd(bounds[0],bounds[1],origin);
    VectorScale(origin,.5f,origin);
    VectorMA(origin,3.f,normal,origin);
    vec3_t ambient, directed, lightDir;
    if (R_LightForPoint(origin,ambient,directed,lightDir)) {
        for (int i=0;i<3;++i) color[i] = .25f*ambient[i] + directed[i];
    } else VectorSet(color,1.f,.86f,.7f);
    radius = Com_Clamp(24.f,85.f,extent*1.15f);
    return true;
}
