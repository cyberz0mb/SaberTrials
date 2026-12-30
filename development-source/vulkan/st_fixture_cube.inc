// Point lights need perspective depth in six directions. Clip each triangle
// against the cube face before division, including walls crossing the emitter.
// RG holds nearest face-axis depth. The two spare face cells keep images POT.
struct FixtureClipPoint { float x, y, z, u, v; };
struct FixtureProjectedPoint { float x, y, invZ, uOverZ, vOverZ; };
struct FixtureCube {
    int size;
    float radius;
    std::vector<unsigned short> depth;
    void clear(int faceSize, float reach) {
        size = faceSize;
        radius = reach;
        depth.assign(8 * size * size, 65535);
    }
};

static float FixtureClipDistance(const FixtureClipPoint &p, int plane) {
    switch (plane) {
    case 0: return p.z - 0.5f;
    case 1: return p.z + p.x;
    case 2: return p.z - p.x;
    case 3: return p.z + p.y;
    default: return p.z - p.y;
    }
}

static int ClipFixturePolygon(const FixtureClipPoint *in, int count, FixtureClipPoint *out, int plane) {
    int written = 0;
    FixtureClipPoint a = in[count - 1];
    float da = FixtureClipDistance(a, plane);
    for (int i = 0; i < count; ++i) {
        const auto &b = in[i];
        const float db = FixtureClipDistance(b, plane);
        if ((da < 0.f) != (db < 0.f)) {
            const float t = da / (da - db);
            out[written++] = {a.x + t*(b.x-a.x), a.y + t*(b.y-a.y), a.z + t*(b.z-a.z),
                              a.u + t*(b.u-a.u), a.v + t*(b.v-a.v)};
        }
        if (db >= 0.f) out[written++] = b;
        a = b;
        da = db;
    }
    return written;
}

static FixtureProjectedPoint ProjectFixturePoint(const FixtureClipPoint &p, int size) {
    const float inv = 1.f / p.z;
    return {(p.x*inv + 1.f) * (.5f*size), (p.y*inv + 1.f) * (.5f*size),
            inv, p.u*inv, p.v*inv};
}

static void WriteFixtureTriangle(FixtureCube &cube, int face, const FixtureProjectedPoint &a,
                                 const FixtureProjectedPoint &b, const FixtureProjectedPoint &c,
                                 const SunCutout *cutout, uint32_t alphaTest, const SunTexcoords *st) {
    const int n = cube.size;
    const int left = std::max(0, int(std::ceil(std::min({a.x,b.x,c.x}) - .5f)));
    const int top = std::max(0, int(std::ceil(std::min({a.y,b.y,c.y}) - .5f)));
    const int right = std::min(n-1, int(std::floor(std::max({a.x,b.x,c.x}) - .5f)));
    const int bottom = std::min(n-1, int(std::floor(std::max({a.y,b.y,c.y}) - .5f)));
    const float bx = b.x-a.x, by = b.y-a.y, cx = c.x-a.x, cy = c.y-a.y;
    const float det = bx*cy - by*cx;
    if (left > right || top > bottom || std::fabs(det) < .000001f) return;
    const int stride = n*4, start = (face/4)*n*stride + (face%4)*n;
    const float inv = 1.f/det, du = cy*inv, dv = -by*inv;
    const float bz = b.invZ-a.invZ, cz = c.invZ-a.invZ, encode = 65535.f / cube.radius;
    for (int y = top; y <= bottom; ++y) {
        const float dx = left+.5f-a.x, dy = y+.5f-a.y;
        float u = (dx*cy-dy*cx)*inv, v = (bx*dy-by*dx)*inv;
        unsigned short *row = cube.depth.data() + start + y*stride;
        for (int x = left; x <= right; ++x, u += du, v += dv) {
            if (u < -.00001f || v < -.00001f || u+v > 1.00001f) continue;
            const float z = 1.f/(a.invZ + u*bz + v*cz);
            const float encoded = z*encode;
            if (encoded >= row[x]) continue;
            if (cutout) {
                const float au = (a.uOverZ + u*(b.uOverZ-a.uOverZ) + v*(c.uOverZ-a.uOverZ))*z;
                const float av = (a.vOverZ + u*(b.vOverZ-a.vOverZ) + v*(c.vOverZ-a.vOverZ))*z;
                if (!SunCutoutCasts(*cutout, alphaTest, *st, au, av)) continue;
            }
            row[x] = static_cast<unsigned short>(encoded);
        }
    }
}

static void RasterFixtureTriangle(FixtureCube &cube, const vec3_t origin,
                                  const float *a, const float *b, const float *c,
                                  const SunCutout *cutout = nullptr,
                                  uint32_t alphaTest = 0, const SunTexcoords *st = nullptr) {
    vec3_t p[3];
    VectorSubtract(a,origin,p[0]); VectorSubtract(b,origin,p[1]); VectorSubtract(c,origin,p[2]);
    for (int axis = 0; axis < 3; ++axis) {
        const float low = std::min({p[0][axis],p[1][axis],p[2][axis]});
        const float high = std::max({p[0][axis],p[1][axis],p[2][axis]});
        if (low > cube.radius || high < -cube.radius) return;
    }
    for (int face = 0; face < 6; ++face) {
        const int axis = face/2, next = (axis+1)%3, last = (axis+2)%3;
        const float sign = face%2 ? -1.f : 1.f;
        FixtureClipPoint polygon[2][10];
        int all = 31, any = 0;
        for (int i = 0; i < 3; ++i) {
            auto &point = polygon[0][i];
            point = {p[i][next], p[i][last], p[i][axis]*sign, float(i==1), float(i==2)};
            int code = (point.z < .5f) | ((point.x < -point.z) << 1) | ((point.x > point.z) << 2) |
                       ((point.y < -point.z) << 3) | ((point.y > point.z) << 4);
            all &= code;
            any |= code;
        }
        if (all) continue;
        int pass = 0, count = 3;
        for (int side = 0; side < 5 && count >= 3; ++side) if (any & (1<<side)) {
            count = ClipFixturePolygon(polygon[pass],count,polygon[1-pass],side);
            pass = 1-pass;
        }
        if (count < 3) continue;
        const auto first = ProjectFixturePoint(polygon[pass][0],cube.size);
        auto previous = ProjectFixturePoint(polygon[pass][1],cube.size);
        for (int i = 2; i < count; ++i) {
            const auto current = ProjectFixturePoint(polygon[pass][i],cube.size);
            WriteFixtureTriangle(cube,face,first,previous,current,cutout,alphaTest,st);
            previous = current;
        }
    }
}

static void UploadFixtureCube(const FixtureCube &cube, image_t *&image, const char *name) {
    static std::vector<byte> pixels;
    pixels.resize(cube.depth.size()*4);
    for (size_t i = 0; i < cube.depth.size(); ++i) {
        pixels[i*4] = byte(cube.depth[i] >> 8);
        pixels[i*4+1] = byte(cube.depth[i]);
        pixels[i*4+2] = 0;
        pixels[i*4+3] = 255;
    }
    const int w = cube.size*4, h = cube.size*2;
    if (image) {
        vk_upload_image_data(image,0,0,w,h,1,pixels.data(),int(pixels.size()),qtrue);
    } else {
        const auto flags = IMGFLAG_LIGHTMAP | IMGFLAG_NOSCALE | IMGFLAG_NO_COMPRESSION |
                           IMGFLAG_CLAMPTOEDGE | IMGFLAG_NOLIGHTSCALE;
        image = R_CreateImage(name,pixels.data(),w,h,flags);
    }
}
