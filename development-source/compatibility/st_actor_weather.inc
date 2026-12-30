// A second pass follows the selected skin on the same posed surface. A depth
// equality test restricts it to pixels already written by that surface.
enum WeatherFinish { NoFinish, Absorbent, HardPlate };
constexpr int filmSteps = 16;
qhandle_t filmShaders[3][filmSteps + 1] = {};
bool filmShadersLoaded = false;

static bool SameMaterial(const char *shader, const char *const *names, int count) {
    for (int i = 0; i < count; ++i)
        if (!Q_stricmp(shader, names[i]))
            return true;
    return false;
}
static WeatherFinish FinishForSurface(const shader_t &s, const char *mesh) {
    if (s.defaultShader || s.sort != SS_OPAQUE || s.numDeforms || s.stFixtureRadiant)
        return NoFinish;
    for (int i = 0; i < s.numUnfoggedPasses && s.stages[i]; ++i) {
        const shaderStage_t &stage = *s.stages[i];
#ifdef ST_WEATHER_REND2
        if (stage.alphaTestType != ALPHA_TEST_NONE || stage.glow || stage.stFixtureEmission)
            return NoFinish;
#else
        if ((stage.stateBits & GLS_ATEST_BITS) || stage.glow || s.stEmissionImage)
            return NoFinish;
#endif
    }
    switch (s.surfaceFlags & MATERIAL_MASK) {
    case MATERIAL_FABRIC:
        return Absorbent;
    case MATERIAL_ARMOR:
    case MATERIAL_SOLIDMETAL:
    case MATERIAL_HOLLOWMETAL:
        return HardPlate;
    }
    static const char *const cloth[] = {
        "models/players/ichigo_hollow_st/pants", "models/players/ichigo_blood_chains/cloth",
        "models/players/ichigo_blood_chains/cloth_source", "models/players/t800_assets/human_pants",
        "models/players/t800_assets/human_shirt"};
    static const char *const plates[] = {"models/players/t800_assets/endo_body",
                                         "models/players/t800_assets/endo_arms",
                                         "models/players/t800_assets/endo_legs",
                                         "models/players/t800_assets/human_chain",
                                         "models/cosmetics/t800_fidelity/endo_body",
                                         "models/cosmetics/t800_fidelity/endo_arms",
                                         "models/cosmetics/t800_fidelity/endo_legs",
                                         "models/players/ichigo_blood_chains/chains",
                                         "models/players/ichigo_blood_chains/chains_source"};
    if (SameMaterial(s.name, cloth, ARRAY_LEN(cloth)))
        return Absorbent;
    if (SameMaterial(s.name, plates, ARRAY_LEN(plates)))
        return HardPlate;
    // The gloves and hand plates share a texture. Only the plate mesh is known.
    if (!Q_stricmp(s.name, "models/players/stormtrooper/torso_legs") &&
        (!Q_stricmp(mesh, "l_hand_plate") || !Q_stricmp(mesh, "r_hand_plate")))
        return HardPlate;
    return NoFinish;
}
static const char *FilmShaderText(const char *name) {
    const char *cloth = "st/weather/actor/cloth", *plate = "st/weather/actor/plate";
    const bool hard = !Q_strncmp(name, plate, strlen(plate));
    if (!hard && Q_strncmp(name, cloth, strlen(cloth)))
        return nullptr;
    const int index = atoi(name + strlen(hard ? plate : cloth));
    if (index <= 0 || index > filmSteps)
        return nullptr;
    static char text[350];
    const float amount = (float)index / filmSteps;
    if (hard) {
        // Sample one level of a neutral ramp and light it with the same
        // coloured directional and ambient sources as the underlying plate.
        Com_sprintf(text, sizeof(text),
                    "{\nsort 4.03\nnomipmaps\n{\nclampmap gfx/stweather/platefilm\ndepthFunc "
                    "equal\nblendFunc GL_SRC_ALPHA GL_ONE\ntcMod transform 0 0 0 0 %.5f .5\nrgbGen "
                    "lightingDiffuse\nalphaGen lightingSpecular\n}\n}",
                    (.5f + amount * 63.f) / 64.f);
    } else {
        Com_sprintf(text, sizeof(text),
                    "{\nsort 4.03\n{\nmap $whiteimage\ndepthFunc equal\nblendFunc blend\nrgbGen const "
                    "( 0 0 0 )\nalphaGen const %.5f\n}\n}",
                    .32f * amount);
    }
    return text;
}
static void LoadFilmShaders() {
    for (int n = 1; n <= filmSteps; ++n) {
        char name[40];
        Com_sprintf(name, sizeof(name), "st/weather/actor/plate%02d", n);
        filmShaders[HardPlate][n] = RE_RegisterShader(name);
        Com_sprintf(name, sizeof(name), "st/weather/actor/cloth%02d", n);
        filmShaders[Absorbent][n] = RE_RegisterShader(name);
    }
    filmShadersLoaded = true;
}
static shader_t *WeatherFinishShader(trRefEntity_t *ent, const shader_t *s, const char *mesh) {
    if (!filmShadersLoaded || !ent || !ent->e.ghoul2 || !s || !SurfaceSetting(WetActors) ||
        (tr.refdef.rdflags & (RDF_NOWORLDMODEL | RDF_SKYBOXPORTAL | RDF_AUTOMAP | RDF_HYPERSPACE)) ||
        (ent->e.renderfx & (RF_FORCE_ENT_ALPHA | RF_DISINTEGRATE1 | RF_DISINTEGRATE2 | RF_DISTORTION |
                            RF_DEPTHHACK | RF_NODEPTH | RF_SHADOW_ONLY)) ||
        ent->e.customShader)
        return nullptr;
    R_SetupEntityLighting(&tr.refdef, ent);
    const auto *film = ActorFilmSlot(ent->e.ghoul2, weatherLastTime, false);
    if (!film || film->seen != weatherLastTime || film->wet <= 0.f)
        return nullptr;
    const float distanceSquared = DistanceSquared(ent->e.origin, tr.refdef.vieworg);
    if (distanceSquared >= 1024.f * 1024.f)
        return nullptr;
    const WeatherFinish finish = FinishForSurface(*s, mesh);
    if (finish == NoFinish)
        return nullptr;
    float amount = film->wet * .01f * SurfaceSetting(WetStrength);
    if (distanceSquared > 640.f * 640.f)
        amount *= (1024.f - std::sqrt(distanceSquared)) / 384.f;
    if (finish == HardPlate) {
        // No bright neutral glint in a room with no directional light.
        const float level =
            std::max(ent->directedLight[0], std::max(ent->directedLight[1], ent->directedLight[2]));
        amount *= stcloud::saturate(level / 150.f);
    }
    const int n = (int)(stcloud::saturate(amount) * filmSteps + .5f);
    const qhandle_t h = filmShaders[finish][n];
    return h ? R_GetShaderByHandle(h) : nullptr;
}
