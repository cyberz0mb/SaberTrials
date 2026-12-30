// The private Setup room has a known planar floor. In a world view the fallback
// is clipped to the same marked BSP faces used for impact marks and footprints.
static void DrawShadowFootprint(qhandle_t shader, const vec3_t center, const vec3_t across,
                                const vec3_t along, const vec3_t normal, byte alpha, bool sample) {
    if (sample) {
        WeatherQuad(shader, center, across, along, 18, 17, 21, alpha);
        return;
    }
    if (!shader || !WeatherPolyRoom()) return;
    const float width2 = DotProduct(across, across), length2 = DotProduct(along, along);
    if (width2 < .01f || length2 < .01f) return;
    vec3_t corners[4], direction;
    VectorScale(normal, -4.f, direction);
    const float wind[4][2] = {{1.f, 1.f}, {-1.f, 1.f}, {-1.f, -1.f}, {1.f, -1.f}};
    for (int i = 0; i < 4; ++i) {
        VectorMA(center, wind[i][0], across, corners[i]);
        VectorMA(corners[i], wind[i][1], along, corners[i]);
    }
    // Mark clipping expects clockwise corners when looking along the projection.
    vec3_t cross;
    CrossProduct(across, along, cross);
    if (DotProduct(cross, normal) > 0.f) for (int c = 0; c < 3; ++c) std::swap(corners[1][c], corners[3][c]);
    vec3_t points[256];
    markFragment_t fragments[64];
    const int count = R_MarkFragments(4, corners, direction, 256, points[0], 64, fragments);
    for (int i = 0; i < count && WeatherPolyRoom(); ++i) {
        const auto &f = fragments[i];
        if (f.numPoints < 3 || f.numPoints > 64) continue;
        polyVert_t verts[64];
        bool samePlane = true;
        for (int k = 0; k < f.numPoints; ++k) {
            vec3_t offset;
            const float *p = points[f.firstPoint + k];
            VectorSubtract(p, center, offset);
            if (std::fabs(DotProduct(offset, normal)) > 2.0f) { samePlane = false; break; }
            VectorMA(p, .07f, normal, verts[k].xyz);
            verts[k].st[0] = .5f - .5f * DotProduct(offset, across) / width2;
            verts[k].st[1] = .5f - .5f * DotProduct(offset, along) / length2;
            verts[k].modulate[0] = 18;
            verts[k].modulate[1] = 17;
            verts[k].modulate[2] = 21;
            verts[k].modulate[3] = alpha;
        }
        if (samePlane) RE_AddPolyToScene(shader, f.numPoints, verts, 1);
    }
}
