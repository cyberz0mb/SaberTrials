// Opt-in measurements at the actual Ghoul2 bone consumer. The pose, skin and
// gameplay skeleton are read-only here. Reset the counters before each run.
static cvar_t *stSolarTraceMotion;
struct STSolarMotionSample { unsigned reads; float peak; };
static STSolarMotionSample stSolarMotionSamples[4][3];
static_assert(sizeof(vkUniformBones_t) == 128 * sizeof(mat3x4_t), "Solar shader palette layout");
static unsigned stSolarGpuDraws[129], stSolarGpuIndices[129];
static const char *const stSolarMotionPath[] = {"gpu", "cpu", "sun", "lamp"};
static const char *const stSolarMotionKind[] = {"tail", "cloth", "hair"};

static void ST_SolarMotionStats() {
    if (ri.Cmd_Argc() > 1 && !Q_stricmp(ri.Cmd_Argv(1), "reset")) {
        memset(stSolarMotionSamples, 0, sizeof(stSolarMotionSamples));
        memset(stSolarGpuDraws, 0, sizeof(stSolarGpuDraws));
        memset(stSolarGpuIndices, 0, sizeof(stSolarGpuIndices));
        return;
    }
    for (int path = 0; path < 4; ++path)
        for (int kind = 0; kind < 3; ++kind) {
            const auto &sample = stSolarMotionSamples[path][kind];
            ri.Printf(PRINT_ALL, "SOLAR_MOTION path=%s kind=%s changedReads=%u maxMatrixDelta=%.6f\n",
                stSolarMotionPath[path], stSolarMotionKind[kind], sample.reads, sample.peak);
        }
    for (unsigned count = 1; count < ARRAY_LEN(stSolarGpuDraws); ++count)
        if (stSolarGpuDraws[count])
            ri.Printf(PRINT_ALL, "SOLAR_GPU_DRAW modelBones=%u draws=%u indices=%u\n",
                count, stSolarGpuDraws[count], stSolarGpuIndices[count]);
}

static void ST_SolarTraceGpuMesh(const CBoneCache *cache, int indices) {
    if (!stSolarTraceMotion || !stSolarTraceMotion->integer || !cache || indices <= 0) return;
    const size_t count = cache->mBones.size();
    if (count >= ARRAY_LEN(stSolarGpuDraws)) return;
    ++stSolarGpuDraws[count];
    stSolarGpuIndices[count] += indices;
}

void ST_RegisterSolarMotionTrace() {
    stSolarTraceMotion = ri.Cvar_Get("r_stSolarTraceMotion", "0", CVAR_CHEAT,
        "Collect native visual and shadow bone reads for the private Solar preview");
    ri.Cmd_AddCommand("solarMotionStats", ST_SolarMotionStats, "Report private Solar motion measurements");
}

static const mdxaBone_t &ST_SolarDrawBone(unsigned paths, CBoneCache *cache, const STMotionInstance *pose, int bone) {
    const auto &result = ST_DrawBone(cache, pose, bone);
    if (!stSolarTraceMotion || !stSolarTraceMotion->integer || !pose || !pose->changed[bone]) return result;
    const auto &original = cache->EvalRender(bone);
    float delta = 0.f;
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 4; ++c)
            delta = std::max(delta, std::abs(result.matrix[r][c] - original.matrix[r][c]));
    if (delta < .00001f) return result;
    for (int k = 0; k < pose->profile->count; ++k) {
        const auto &chain = pose->profile->chain[k];
        if (!(pose->mask & chain.kind) ||
            std::find(chain.joint, chain.joint + chain.count, bone) == chain.joint + chain.count) continue;
        const int kind = chain.kind == st_motion::Tail ? 0 : chain.kind == st_motion::Cloth ? 1 : 2;
        for (int path = 0; path < 4; ++path)
            if (paths & (1u << path)) {
                auto &sample = stSolarMotionSamples[path][kind];
                ++sample.reads;
                sample.peak = std::max(sample.peak, delta);
            }
        break;
    }
    return result;
}
