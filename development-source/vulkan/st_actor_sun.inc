// The static depth atlas can survive hundreds of frames. Moving geometry uses a
// smaller independently fitted image, uploaded in the normal pre-frame transfer.
namespace {
constexpr int ActorSunSize = 256;
struct ActorVertex { float xyz[3]; };
std::vector<ActorVertex> actorVertices;
std::vector<unsigned> actorIndices;
std::vector<LightPoint> actorProjected;
std::vector<unsigned short> actorDepth;
std::vector<byte> actorPixels;
image_t *actorSunImage = nullptr;
float actorFit[4] = {};

void ClearActorGeometry() {
    actorVertices.clear();
    actorIndices.clear();
}

void RasterActorFace(const LightPoint &a, const LightPoint &b, const LightPoint &c) {
    const int x0 = std::max(0, int(std::floor(std::min({a.x, b.x, c.x}))));
    const int y0 = std::max(0, int(std::floor(std::min({a.y, b.y, c.y}))));
    const int x1 = std::min(ActorSunSize - 1, int(std::floor(std::max({a.x, b.x, c.x}))));
    const int y1 = std::min(ActorSunSize - 1, int(std::floor(std::max({a.y, b.y, c.y}))));
    const float bx = b.x - a.x, by = b.y - a.y, cx = c.x - a.x, cy = c.y - a.y;
    const float determinant = bx * cy - by * cx;
    if (std::fabs(determinant) < .00001f) return;
    const float inv = 1.f / determinant;
    for (int y = y0; y <= y1; ++y) {
        const float dx = x0 + .5f - a.x, dy = y + .5f - a.y;
        float u = (dx * cy - dy * cx) * inv, v = (bx * dy - by * dx) * inv;
        for (int x = x0; x <= x1; ++x, u += cy * inv, v -= by * inv) {
            if (u < 0.f || v < 0.f || u + v > 1.f) continue;
            auto &old = actorDepth[y * ActorSunSize + x];
            old = std::max(old, (unsigned short)(a.z + u * (b.z - a.z) + v * (c.z - a.z)));
        }
    }
}

void UpdateActorSun() {
    actorFit[2] = 0.f;
    if (!R_STActorSunShadows() || actorIndices.empty() || !sunAtlasReady || !requestedSun.active ||
        requestedSun.daylight <= 0.f || requestedSun.shadow <= 0.f) return;
    actorProjected.resize(actorVertices.size());
    float loX = 1e9f, loY = 1e9f, hiX = -1e9f, hiY = -1e9f;
    for (size_t i = 0; i < actorVertices.size(); ++i) {
        const auto p = SunProject(actorVertices[i].xyz);
        actorProjected[i] = p;
        loX = std::min(loX, p.x); hiX = std::max(hiX, p.x);
        loY = std::min(loY, p.y); hiY = std::max(hiY, p.y);
    }
    // Quantize extent and origin in the static atlas basis. Neither a small pose
    // change nor a subpixel camera motion should resize every shadow texel.
    const float width = std::max(24.f, 8.f * std::ceil((std::max(hiX - loX, hiY - loY) * 1.12f + 4.f) / 8.f));
    const float scale = ActorSunSize / width;
    const float originX = std::round((.5f * (loX + hiX) - .5f * width) * scale);
    const float originY = std::round((.5f * (loY + hiY) - .5f * width) * scale);
    for (auto &p : actorProjected) {
        p.x = p.x * scale - originX;
        p.y = p.y * scale - originY;
    }
    actorDepth.assign(ActorSunSize * ActorSunSize, 0);
    for (size_t i = 0; i < actorIndices.size(); i += 3)
        RasterActorFace(actorProjected[actorIndices[i]], actorProjected[actorIndices[i + 1]],
                        actorProjected[actorIndices[i + 2]]);
    actorPixels.resize(actorDepth.size() * 4);
    for (size_t i = 0; i < actorDepth.size(); ++i) {
        actorPixels[4 * i] = actorDepth[i] >> 8;
        actorPixels[4 * i + 1] = (byte)actorDepth[i];
        actorPixels[4 * i + 2] = 0;
        actorPixels[4 * i + 3] = 255;
    }
    if (!actorSunImage) {
        const auto flags = IMGFLAG_LIGHTMAP | IMGFLAG_CLAMPTOEDGE | IMGFLAG_NO_COMPRESSION |
                           IMGFLAG_NOLIGHTSCALE | IMGFLAG_NOSCALE;
        actorSunImage = R_CreateImage("*stActorSunDepth", actorPixels.data(), ActorSunSize, ActorSunSize, flags);
    } else {
        vk_upload_image_data(actorSunImage, 0, 0, ActorSunSize, ActorSunSize, 1,
                             actorPixels.data(), (int)actorPixels.size(), qtrue);
    }
    actorFit[0] = -originX / ActorSunSize;
    actorFit[1] = -originY / ActorSunSize;
    actorFit[2] = SunMapSize / width;
    actorFit[3] = (2.f * SunRadius / SunMapSize) / scale;
}
} // namespace

bool ST_ActorShadowRoom(int vertices) {
    return vertices > 0 && actorVertices.size() + (size_t)vertices <= 131072;
}

void ST_AddActorShadowMesh(const float *positions, int count, const int *indices, int triangles) {
    const unsigned base = (unsigned)actorVertices.size();
    actorVertices.resize(base + count);
    for (int i = 0; i < count; ++i) VectorCopy(positions + i * 3, actorVertices[base + i].xyz);
    for (int i = 0; i < triangles * 3; ++i) actorIndices.push_back(base + indices[i]);
}
