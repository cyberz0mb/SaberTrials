// Included in the scene frontend of both upgraded renderers. All particles are
// visual. The native weather system continues to receive the map's commands.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "game/surfaceflags.h"
#include "st_cloud_field.h"
#include "st_weather_control.inc"

#if defined(ST_WEATHER_WORLD_RECEIVERS) && !defined(ST_WEATHER_REND2)
int R_STCopyActiveWeatherFixtures(stFixtureLight_t *lights,int capacity);
#endif

namespace {
enum { MapWeather, NoWeather, LightRain, Rain, Snow };
const int WeatherCoverMask = CONTENTS_SOLID | CONTENTS_TERRAIN | CONTENTS_INSIDE |
                             CONTENTS_WATER | CONTENTS_SLIME | CONTENTS_LAVA;
cvar_t *stWeatherMode, *stWeatherDetail;
cvar_t *stFogDensity, *stFogPreview;
qhandle_t rainMaterial, snowMaterial, steamMaterial, rippleMaterial, settledSnowMaterial;
bool weatherMapHasSky;
bool weatherBenchmarkMap;
int weatherLastTime = -1, weatherLastMode = -1, weatherLastRain = -1;
bool weatherLastSnow;
void (QDECL *weatherSizzle)(const float *, unsigned, int);
int lastSizzleTime;

// One cache entry for each falling lane in the 7x7 grid around the view.
// Cache the exact empty vertical interval between two collision surfaces.
struct WeatherColumn {
    bool valid, exposed;
    float x, y, bottom, top;
    bool ground;
    int contents, surfaceFlags;
    vec3_t normal;
};
WeatherColumn weatherColumns[7][7][11];
WeatherColumn driftColumns[7][7][11];

struct WeatherMover {
    clipHandle_t model;
    vec3_t origin, inverseAxis[3], mins, maxs;
};
// Reuse the bucket storage across views. Only brush models in the particle and
// saber range enter it. Ordinary players, items and model effects do not.
constexpr int MoverRadius = 5, MoverGrid = 2 * MoverRadius + 1;
constexpr float MoverCell = 96.0f;
std::vector<WeatherMover> weatherMovers;
std::vector<int> moverBuckets[MoverGrid][MoverGrid];
int moverGridX, moverGridY;

struct WeatherBlade {
    vec3_t base, tip;
    float length;
    int entityIndex;
};
constexpr int MaxWeatherBlades = 64;
WeatherBlade previousBlades[MaxWeatherBlades];
int previousBladeCount;

struct ContactDrop {
    bool active, snow;
    unsigned seed;
    int birth;
    float speed;
    vec3_t origin;
};
struct SteamPuff {
    bool active;
    unsigned seed;
    int birth;
    vec3_t origin;
};
ContactDrop contactDrops[64];
SteamPuff steamPuffs[64];
constexpr float ContactSpeed = 0.72f; // map units per millisecond
constexpr int ContactFlight = 56, ContactLifetime = 110;

enum class GroundEffect { Splash, Ripple, Snow };
struct GroundMark {
    GroundEffect effect;
    unsigned seed;
    int birth, hold, lifetime;
    vec3_t origin, normal;
};
// The ring is bounded independently of FPS, player count and session length.
constexpr int MarksPerWeather = 256;
GroundMark groundMarks[2 * MarksPerWeather];
unsigned nextGroundMark[2];

unsigned WeatherHash(unsigned x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x >> 16);
}
float WeatherUnit(unsigned seed) {
    return (WeatherHash(seed) >> 8) * (1.0f / 16777216.0f);
}
int WeatherGridSlot(int cell) { return (cell % 7 + 7) % 7; }

void ResetRainContacts() {
    for (auto &drop : contactDrops) drop.active = false;
    for (auto &puff : steamPuffs) puff.active = false;
    previousBladeCount = 0;
    lastSizzleTime = -1000;
}

void ResetGroundWeather() {
    nextGroundMark[0] = nextGroundMark[1] = 0;
    for (auto &mark : groundMarks) mark.lifetime = 0;
}

void ClearWeatherMovers() {
    weatherMovers.clear();
    for (auto &row : moverBuckets) for (auto &bucket : row) bucket.clear();
}

void GatherWeatherMovers(const refdef_t &view) {
    ClearWeatherMovers();
    moverGridX = (int)std::floor(view.vieworg[0] / MoverCell) - MoverRadius;
    moverGridY = (int)std::floor(view.vieworg[1] / MoverCell) - MoverRadius;
    for (int i = 0; i < tr.refdef.num_entities; ++i) {
        const refEntity_t &ent = tr.refdef.entities[i].e;
        if (ent.reType != RT_MODEL || ent.hModel <= 0) continue;
        const model_t *model = R_GetModelByHandle(ent.hModel);
        if (!model || model->type != MOD_BRUSH || !model->data.bmodel || model->name[0] != '*') continue;
        char *tail;
        const long handle = std::strtol(model->name + 1, &tail, 10);
        // Main-world inline models use the same index in the renderer and CM.
        // Instances of an additional BSP have their own "*world-model" namespace.
        if (*tail || handle <= 0 || handle >= MAX_MAP_MODELS) continue;
        WeatherMover mover;
        mover.model = (clipHandle_t)handle;
        VectorCopy(ent.origin, mover.origin);
        VectorCopy(ent.origin, mover.mins);
        VectorCopy(ent.origin, mover.maxs);
        const auto &bounds = model->data.bmodel->bounds;
        bool invertible = true;
        for (int axis = 0; axis < 3; ++axis) {
            const float scaleSq = DotProduct(ent.axis[axis], ent.axis[axis]);
            if (!(scaleSq > 0.00001f)) { invertible = false; break; }
            VectorScale(ent.axis[axis], 1.0f / scaleSq, mover.inverseAxis[axis]);
            for (int world = 0; world < 3; ++world) {
                float a = ent.axis[axis][world] * bounds[0][axis], b = ent.axis[axis][world] * bounds[1][axis];
                mover.mins[world] += Q_min(a, b);
                mover.maxs[world] += Q_max(a, b);
            }
        }
        if (!invertible) continue;
        const int x0 = Q_max(0, (int)std::floor(mover.mins[0] / MoverCell) - moverGridX);
        const int x1 = Q_min(MoverGrid-1, (int)std::floor(mover.maxs[0] / MoverCell) - moverGridX);
        const int y0 = Q_max(0, (int)std::floor(mover.mins[1] / MoverCell) - moverGridY);
        const int y1 = Q_min(MoverGrid-1, (int)std::floor(mover.maxs[1] / MoverCell) - moverGridY);
        if (x0 > x1 || y0 > y1) continue;
        int n = (int)weatherMovers.size();
        weatherMovers.push_back(mover);
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) moverBuckets[y][x].push_back(n);
    }
}

bool WeatherMoverAbove(const vec3_t point) {
    const int x = (int)std::floor(point[0] / MoverCell) - moverGridX;
    const int y = (int)std::floor(point[1] / MoverCell) - moverGridY;
    if (x < 0 || x >= MoverGrid || y < 0 || y >= MoverGrid) return false;
    for (int index : moverBuckets[y][x]) {
        const auto &mover = weatherMovers[index];
        if (point[0] < mover.mins[0] || point[0] > mover.maxs[0] || point[1] < mover.mins[1] ||
            point[1] > mover.maxs[1] || point[2] > mover.maxs[2]) continue;
        vec3_t offset, localStart, localEnd;
        VectorSubtract(point, mover.origin, offset);
        const float height = mover.maxs[2] + 2.0f - point[2];
        for (int i = 0; i < 3; ++i) {
            localStart[i] = DotProduct(offset, mover.inverseAxis[i]);
            localEnd[i] = localStart[i] + height * mover.inverseAxis[i][2];
        }
        const vec3_t zero = {};
        trace_t hit;
        ri.CM_BoxTrace(&hit, localStart, localEnd, zero, zero, mover.model, WeatherCoverMask, 0);
        if (hit.startsolid || hit.allsolid || (hit.fraction < 1.0f && !(hit.surfaceFlags & SURF_SKY))) return true;
    }
    return false;
}

bool WeatherStaticSkyAt(const vec3_t point, WeatherColumn *cache) {
    if (cache && cache->valid && cache->x == point[0] && cache->y == point[1] &&
        point[2] > cache->bottom && point[2] < cache->top)
        return cache->exposed;

    const int contents = ri.CM_PointContents(point, 0);
    if (contents & WeatherCoverMask)
        return false;
    vec3_t end = {point[0], point[1], tr.world->bmodels[0].bounds[1][2] + 8.0f};
    if (point[2] >= end[2]) return false;
    const vec3_t zero = {};
    trace_t up;
    ri.CM_BoxTrace(&up, point, end, zero, zero, 0, WeatherCoverMask, 0);
    bool exposed = !up.startsolid && !up.allsolid && (up.surfaceFlags & SURF_SKY);
    // A non-solid sky may have no collision face. Only accept an open ray
    // from a playable BSP leaf on a map with a sky or an explicit outside zone.
    if (!up.startsolid && !up.allsolid && up.fraction == 1.0f)
        exposed = ((contents & CONTENTS_OUTSIDE) || weatherMapHasSky) &&
                  ri.CM_LeafCluster(ri.CM_PointLeafnum(point)) >= 0;
    if (cache) {
        end[2] = tr.world->bmodels[0].bounds[0][2] - 8.0f;
        trace_t down;
        ri.CM_BoxTrace(&down, point, end, zero, zero, 0, WeatherCoverMask, 0);
        cache->x = point[0];
        cache->y = point[1];
        cache->bottom = down.endpos[2];
        cache->top = up.endpos[2];
        cache->exposed = exposed;
        cache->valid = !up.startsolid && !down.startsolid;
        cache->contents = down.contents;
        cache->surfaceFlags = down.surfaceFlags;
        const bool water = (down.contents & CONTENTS_WATER) != 0;
        cache->ground = cache->valid && down.fraction < 1.f && down.plane.normal[2] > .30f &&
                        !(down.contents & (CONTENTS_INSIDE | CONTENTS_SLIME | CONTENTS_LAVA)) &&
                        !(down.surfaceFlags & SURF_SKY) &&
                        (water || !(down.surfaceFlags & (SURF_NODRAW | SURF_NOMARKS | SURF_FORCESIGHT | SURF_FORCEFIELD)));
        VectorCopy(down.plane.normal, cache->normal);
    }
    return exposed;
}
bool WeatherSkyAt(const vec3_t point, WeatherColumn *cache = nullptr) {
    return WeatherStaticSkyAt(point, cache) && !WeatherMoverAbove(point);
}

bool WeatherPolyRoom() {
    // Leave capacity for other views and effects in the same video frame.
    return r_numpolys + 16 < max_polys && r_numpolyverts + 64 < max_polyverts;
}
void WeatherQuad(qhandle_t shader, const vec3_t pos, const vec3_t left, const vec3_t up,
                 byte red, byte green, byte blue, byte alpha, const float *cornerLight=nullptr) {
    if (!shader || !WeatherPolyRoom()) return;
    const float uv[4][2] = {{0,0},{1,0},{1,1},{0,1}};
    polyVert_t verts[4];
    for (int i = 0; i < 4; ++i) {
        const bool head = i >= 2;
        VectorMA(pos, 1.0f - 2.0f * uv[i][0], left, verts[i].xyz);
        VectorMA(verts[i].xyz, head ? -1.0f : 1.0f, up, verts[i].xyz);
        verts[i].st[0] = uv[i][0];
        verts[i].st[1] = uv[i][1];
        verts[i].modulate[0] = red;
        verts[i].modulate[1] = green;
        verts[i].modulate[2] = blue;
        if (cornerLight)
            for (int c=0;c<3;++c) verts[i].modulate[c]=(byte)Com_Clamp(0.f,255.f,verts[i].modulate[c]*cornerLight[i]);
        verts[i].modulate[3] = alpha;
    }
    RE_AddPolyToScene(shader, 4, verts, 1);
}
void RainStreak(const refdef_t &view, const vec3_t pos, const vec3_t direction,
                float halfLength, float width, byte alpha) {
    vec3_t toEye, left, up, faceUp;
    VectorSubtract(view.vieworg, pos, toEye);
    if (!VectorNormalize(toEye)) return;
    CrossProduct(toEye, direction, left);
    if (VectorNormalize(left) < .001f) VectorCopy(view.viewaxis[1], left);
    CrossProduct(left, toEye, faceUp);
    // A drop seen end-on still has a round cap, even when looking straight up.
    VectorScale(direction, halfLength, up);
    VectorMA(up, width * .55f, faceUp, up);
    VectorScale(left, width, left);
    WeatherQuad(rainMaterial, pos, left, up, 202, 221, 234, alpha);
}

void SnowFlake(const refdef_t &view, const vec3_t pos, unsigned seed, float size, byte alpha) {
    const float phase = WeatherUnit(seed + 5) * 6.2831853f;
    const float angle = view.time * .0011f + phase;
    const float a = std::cos(angle), b = std::sin(angle);
    const float width = size * (.63f + .37f * std::fabs(std::sin(angle * 1.65f + phase)));
    vec3_t left, up;
    VectorScale(view.viewaxis[1], a * width, left);
    VectorMA(left, b * width, view.viewaxis[2], left);
    VectorScale(view.viewaxis[2], a * size, up);
    VectorMA(up, -b * size, view.viewaxis[1], up);
    WeatherQuad(snowMaterial, pos, left, up, 235, 244, 251, alpha);
}

#include "st_surface_weather.inc"

void LandPrecipitation(const WeatherColumn &column, unsigned seed, int birth, bool snow) {
    if (!column.ground || (!snow && !SurfaceSetting(RainSplashes))) return;
    vec3_t point = {column.x, column.y, column.bottom + .5f};
    if (WeatherMoverAbove(point)) return;
    const bool water = (column.contents & CONTENTS_WATER) != 0;
    const int pool = snow && !water ? 1 : 0;
    auto &mark = groundMarks[pool*MarksPerWeather + nextGroundMark[pool]++ % MarksPerWeather];
    mark.effect = water ? GroundEffect::Ripple : snow ? GroundEffect::Snow : GroundEffect::Splash;
    mark.seed = seed;
    mark.birth = birth;
    mark.hold = mark.effect == GroundEffect::Snow ? 3000 + (int)(WeatherUnit(seed + 7)*2001.f) : 0;
    mark.lifetime = mark.hold + (mark.hold ? 800 : water ? 530 : 225);
    VectorCopy(column.normal, mark.normal);
    VectorSet(mark.origin, column.x, column.y, column.bottom);
    VectorMA(mark.origin, .18f, mark.normal, mark.origin);
}

void DrawGroundWeather(const refdef_t &view, int detail) {
    for (auto &mark : groundMarks) {
        if (!mark.lifetime) continue;
        const int age = view.time - mark.birth;
        if (age < 0 || age >= mark.lifetime) { mark.lifetime = 0; continue; }
        vec3_t delta;
        VectorSubtract(mark.origin, view.vieworg, delta);
        const float distance = VectorLength(delta);
        if (distance > 245.f || DotProduct(delta, view.viewaxis[0]) < -3.f) continue;
        if (!WeatherPolyRoom()) return;
        const float fade = Com_Clamp(0.f, 1.f, (245.f-distance)/48.f);
        const float t = (float)age / mark.lifetime;
        const float variation = WeatherUnit(mark.seed + 8);
        const bool snow = mark.effect == GroundEffect::Snow;
        const bool water = mark.effect == GroundEffect::Ripple;
        const float melt = snow ? Com_Clamp(0.f,1.f,(float)(age-mark.hold)/(mark.lifetime-mark.hold)) : 0.f;
        const float size = snow ? (1.35f+1.15f*variation)*(1.f-.57f*melt) :
                           (.75f+(water ? 6.8f : 3.6f)*t)*(.75f+.4f*variation);
        const float alpha = fade * (snow ? 195.f*(1.f-melt*melt) : (water ? 165.f : 130.f)*(1.f-t));
        const float angle = variation * 6.2831853f;
        vec3_t left = {std::cos(angle),std::sin(angle),0}, up;
        // Project both axes into the actual hit plane so marks sit on ramps.
        VectorMA(left,-DotProduct(left,mark.normal),mark.normal,left);
        VectorNormalize(left);
        CrossProduct(mark.normal,left,up);
        VectorScale(left,size,left); VectorScale(up,size,up);
        WeatherQuad(snow ? settledSnowMaterial : rippleMaterial, mark.origin, left, up,
                    snow ? 230 : 187, snow ? 239 : 214, 242, (byte)alpha);
        if (mark.effect != GroundEffect::Splash || distance > 150.f || detail == 0) continue;
        // Two tiny beads spring out of a hard-surface impact in different directions.
        for (int i = 0; i < detail; ++i) {
            const float bearing = angle + i*2.45f;
            vec3_t bead;
            VectorMA(mark.origin, 14.f*t*(1.f-t), mark.normal, bead);
            VectorMA(bead, t*1.3f*std::cos(bearing), left, bead);
            VectorMA(bead, t*1.3f*std::sin(bearing), up, bead);
            RainStreak(view, bead, mark.normal, .42f, .48f, (byte)(alpha*.9f));
        }
    }
}

void DrawLocalPrecipitation(const refdef_t &view, int mode, int detail, int previousTime, bool drawFlight) {
    const bool snow = mode == Snow;
    const auto &w=ST_WeatherFrame();
    const int animationTime=ST_WeatherAnimationTime();
    const float quality=SurfaceSetting(snow ? SnowQuality : RainQuality);
    const float intensity=w.source==stwx::Map ? 1.f : w.intensity*.01f;
    const bool storm = weatherBenchmarkMap && w.source>=stwx::Client &&
                       (w.state==stwx::Blizzard || w.state==stwx::Thunderstorm);
    const float density=(.42f+.58f*std::max(0.f,quality))*(.46f+.54f*w.budget)*(storm ? 1.8f : 1.f);
    const int lanes=std::min(11,std::max(1,(int)std::ceil(((mode==Rain ? 3 : 2)+detail*(mode==Rain ? 2 : 1))*density)));
    const float wind=(w.wind+(storm ? 46.f : 0.f))*.000022f*SurfaceSetting(WindResponse);
    const float angle=w.windDegrees*.01745329252f;
    const float windX=-std::cos(angle)*wind,windY=-std::sin(angle)*wind;
    const float cellSize = 88.0f, band = 304.0f;
    const int centerX = (int)std::floor(view.vieworg[0] / cellSize);
    const int centerY = (int)std::floor(view.vieworg[1] / cellSize);
    for (int y = centerY - 3; y <= centerY + 3; ++y) {
        for (int x = centerX - 3; x <= centerX + 3; ++x) {
            for (int lane = 0; lane < lanes; ++lane) {
                unsigned seed = WeatherHash((unsigned)x * 3943u ^ (unsigned)y * 7919u ^ (unsigned)lane * 15731u ^ (unsigned)w.seed);
                if (WeatherUnit(seed+173)>intensity) continue;
                const double speed = snow ? 0.040 + WeatherUnit(seed) * 0.025 : 0.62 + WeatherUnit(seed) * 0.18;
                const double fall = band * WeatherUnit(seed + 1) - animationTime * speed;
                const int cycle = (int)std::floor((view.vieworg[2] + 168.0 - fall) / band);
                seed ^= WeatherHash((unsigned)cycle);
                vec3_t pos = {(x + WeatherUnit(seed + 2)) * cellSize, (y + WeatherUnit(seed + 3)) * cellSize,
                              (float)(fall + cycle * (double)band)};
                vec3_t delta;
                VectorSubtract(pos, view.vieworg, delta);
                const float distanceSq = DotProduct(delta, delta);
                if (distanceSq > 310.f*310.f) continue;
                const int ix = WeatherGridSlot(x), iy = WeatherGridSlot(y);
                auto &column = weatherColumns[ix][iy][lane];
                // Sample the top of this frame's swept interval. A low-FPS frame may
                // end below the floor, but still contains the exact landing instant.
                vec3_t start = {pos[0],pos[1],pos[2] + (float)(speed*(view.time-previousTime))};
                if (!WeatherStaticSkyAt(start, &column)) continue;
                const float height = pos[2] - column.bottom;
                if (height <= 0.f) {
                    if (distanceSq < 245.f*245.f && previousTime < view.time && start[2] > column.bottom)
                        LandPrecipitation(column, seed, view.time - (int)(-height/speed), snow);
                    continue;
                }
                if (!drawFlight || distanceSq < 7.f*7.f || DotProduct(delta,view.viewaxis[0]) < -12.f) continue;
                if (!WeatherPolyRoom()) continue;
                const float travel = Q_min(height, 180.f);
                const float phase = WeatherUnit(seed + 6) * 6.2831853f;
                // Trajectories converge on the measured landing point. Wind tilts
                // rain, while a flake swings from side to side during its fall.
                vec3_t direction = {windX,windY,1.f};
                if (snow) {
                    const float sway = Q_min(height*.09f, 4.4f);
                    pos[0] += travel*windX*1.8f+sway*std::sin(animationTime*.0016f + phase);
                    pos[1] += travel*windY*1.8f+sway*.76f*std::cos(animationTime*.0011f + phase);
                } else {
                    pos[0] += travel*direction[0]; pos[1] += travel*direction[1];
                }
                // Probe the drifting part of the lane on a fine grid. These cached
                // probes prevent sideways drift through an awning or doorway.
                vec3_t probe = {std::floor(pos[0]*.25f)*4.f+2.f, std::floor(pos[1]*.25f)*4.f+2.f, pos[2]};
                if (!WeatherStaticSkyAt(probe, &driftColumns[ix][iy][lane]) || WeatherMoverAbove(pos)) continue;
                // Fade the boundary so turning or crossing a grid line has no visible seam.
                const float fade = Com_Clamp(0.0f, 1.0f, (310.0f - std::sqrt(distanceSq)) / 60.0f);
                if (!snow) {
                    const float length = Q_min(height*.55f, 3.7f + 3.9f*WeatherUnit(seed+4));
                    const float width = .60f + .30f*WeatherUnit(seed+8) + distanceSq*.0000032f;
                    RainStreak(view, pos, direction, length, width, (byte)(fade*(mode == LightRain ? 175 : 205)));
                } else {
                    SnowFlake(view, pos, seed, .76f+WeatherUnit(seed+4)*1.12f, (byte)(fade*210.f));
                }
            }
        }
    }
}

int GatherWeatherBlades(const refdef_t &view, WeatherBlade *blades, float range=400.f) {
    int count = 0;
    for (int i = 0; i < tr.refdef.num_entities && count < MaxWeatherBlades; ++i) {
        const refEntity_t &ent = tr.refdef.entities[i].e;
        if (ent.reType != RT_SABER_GLOW || !(ent.saberLength >= 0.5f && ent.saberLength <= 512.0f)) continue;
        vec3_t offset;
        VectorSubtract(ent.origin, view.vieworg, offset);
        if (DotProduct(offset, offset) > range*range) continue;
        vec3_t axis;
        VectorCopy(ent.axis[0], axis);
        if (!(VectorNormalize(axis) > 0.0f)) continue;
        WeatherBlade &blade = blades[count];
        VectorCopy(ent.origin, blade.base);
        VectorMA(blade.base, ent.saberLength, axis, blade.tip);
        blade.length = ent.saberLength;
        blade.entityIndex = i;
        bool duplicate = false;
        for (int j = 0; j < count; ++j) {
            if (DistanceSquared(blades[j].base, blade.base) < 0.16f && DistanceSquared(blades[j].tip, blade.tip) < 0.16f) {
                duplicate = true;
                break;
            }
        }
        if (!duplicate) ++count;
    }
    return count;
}

// A vertical raindrop sweeps the complete interval traversed since its previous
// update. Clip the finite blade segment to the drop's XY radius, then test Z.
bool BladeRainHit(const WeatherBlade &blade, const vec3_t origin, float high, float low, vec3_t impact) {
    constexpr float radius = 1.15f;
    vec3_t dir;
    VectorSubtract(blade.tip, blade.base, dir);
    const float x = origin[0] - blade.base[0], y = origin[1] - blade.base[1];
    const float xy = dir[0] * dir[0] + dir[1] * dir[1];
    float first = 0.0f, last = 1.0f, center = 0.5f;
    if (xy > 0.00001f) {
        center = (x * dir[0] + y * dir[1]) / xy;
        const float dx = x - center * dir[0], dy = y - center * dir[1];
        const float remaining = radius * radius - dx * dx - dy * dy;
        if (remaining < 0.0f) return false;
        const float span = std::sqrt(remaining / xy);
        first = Q_max(0.0f, center - span);
        last = Q_min(1.0f, center + span);
        if (first > last) return false;
    } else if (x*x + y*y > radius * radius) return false;
    const float z0 = blade.base[2] + first * dir[2], z1 = blade.base[2] + last * dir[2];
    if (high < Q_min(z0, z1) - radius || low > Q_max(z0, z1) + radius) return false;
    const float contactZ = Q_min(high, Q_max(z0, z1));
    const float along = std::fabs(dir[2]) > 0.00001f ? (contactZ - blade.base[2]) / dir[2] : center;
    VectorMA(blade.base, Com_Clamp(first, last, along), dir, impact);
    return true;
}

WeatherBlade BladeAt(const WeatherBlade &current, int index, float fraction) {
    WeatherBlade pose = current;
    if (index < previousBladeCount && DistanceSquared(current.base, previousBlades[index].base) < 48.0f * 48.0f &&
        DistanceSquared(current.tip, previousBlades[index].tip) < 128.0f * 128.0f) {
        const WeatherBlade &old = previousBlades[index];
        for (int j = 0; j < 3; ++j) {
            pose.base[j] = old.base[j] + fraction * (current.base[j] - old.base[j]);
            pose.tip[j] = old.tip[j] + fraction * (current.tip[j] - old.tip[j]);
        }
    }
    return pose;
}

void ScheduleContactDrops(const WeatherBlade *blades, int count, int start, int now, int mode, int detail) {
    // Blade-sized drops are a sparse sample of the same exposed rainfall.
    // A scheduled drop travels independently and can miss a swinging blade.
    for (int i = 0; i < count; ++i) {
        for (int tick = start / 128; tick <= now / 128; ++tick) {
            const bool snow = mode == Snow;
            unsigned seed = WeatherHash((unsigned)tick * 6151u ^ (unsigned)(i+1) * 19391u ^ (snow ? 0x6ca1u : 0u));
            const int birth = tick * 128 + (int)(seed & 127u);
            if (birth <= start || birth > now) continue;
            const WeatherBlade pose = BladeAt(blades[i], i, (float)(birth - start) / (now - start));
            const float horizontal = std::hypot(pose.tip[0] - pose.base[0], pose.tip[1] - pose.base[1]);
            const float area = Com_Clamp(0.12f, 1.6f, (0.32f * pose.length + 0.68f * horizontal) / 36.0f);
            const float density = snow ? .28f : mode == LightRain ? .29f : .54f;
            if (WeatherUnit(seed + 1) >= area * density * (0.65f + detail * 0.32f)) continue;
            const float along = 0.08f + 0.87f * WeatherUnit(seed + 2);
            vec3_t target;
            for (int j = 0; j < 3; ++j) target[j] = pose.base[j] + along * (pose.tip[j] - pose.base[j]);
            if (!WeatherSkyAt(target)) continue;
            for (auto &drop : contactDrops) {
                if (drop.active) continue;
                drop.active = true; drop.seed = seed; drop.birth = birth;
                drop.snow = snow;
                drop.speed = snow ? .055f+.018f*WeatherUnit(seed+7) : ContactSpeed;
                VectorCopy(target, drop.origin);
                drop.origin[2] += drop.speed * (snow ? 155 : ContactFlight);
                break;
            }
        }
    }
}
void StepContactDrops(const refdef_t &view, const WeatherBlade *blades, int count, int start, int now) {
    // Sample blade motion at a bounded time interval while swept drops cover
    // the entire frame. Re-rendering the same scene time never adds contacts.
    float nearest = 220.f*220.f;
    vec3_t audibleHit;
    unsigned soundSeed = 0;
    int soundVolume = 0;
    for (auto &drop : contactDrops) {
        if (!drop.active) continue;
        int begin = Q_max(start, drop.birth);
        const int lifetime = drop.snow ? 290 : ContactLifetime;
        const int end = Q_min(now, drop.birth + lifetime);
        while (begin < end && drop.active) {
            int next = Q_min(begin + 12, end);
            const float high = drop.origin[2] - drop.speed * (begin - drop.birth);
            const float low = drop.origin[2] - drop.speed * (next - drop.birth);
            float hitZ = -1e30f;
            vec3_t firstHit = {};
            for (int i = 0; i < count; ++i) {
                WeatherBlade pose = BladeAt(blades[i], i, (float)(next - start) / (now - start));
                vec3_t hit;
                if (BladeRainHit(pose, drop.origin, high, low, hit) && hit[2] > hitZ) {
                    hitZ = hit[2];
                    VectorCopy(hit, firstHit);
                }
            }
            if (hitZ > -1e29f) {
                if (WeatherSkyAt(firstHit)) {
                    for (auto &puff : steamPuffs) {
                        if (puff.active) continue;
                        puff.active = true; puff.seed = drop.seed;
                        puff.birth = drop.birth + (int)Com_Clamp(0.0f, (float)(now - drop.birth),
                                                                  (drop.origin[2] - hitZ) / drop.speed);
                        VectorCopy(firstHit, puff.origin);
                        break;
                    }
                    const float distance = DistanceSquared(view.vieworg,firstHit);
                    if (distance < nearest) {
                        nearest = distance;
                        VectorCopy(firstHit,audibleHit);
                        soundSeed = drop.seed;
                        soundVolume = drop.snow ? 69 : 81;
                    }
                }
                drop.active = false;
            }
            begin = next;
        }
        if (now - drop.birth >= lifetime) drop.active = false;
    }
    if (soundVolume && weatherSizzle && now-lastSizzleTime >= 230) {
        lastSizzleTime = now;
        weatherSizzle(audibleHit,soundSeed,soundVolume);
    }
}
void DrawRainContacts(const refdef_t &view) {
    for (auto &drop : contactDrops) {
        if (!drop.active) continue;
        vec3_t pos;
        VectorCopy(drop.origin, pos);
        pos[2] -= drop.speed * (view.time - drop.birth);
        if (WeatherMoverAbove(pos)) { drop.active = false; continue; }
        if (drop.snow) SnowFlake(view,pos,drop.seed,.93f,187);
        else {
            const vec3_t vertical = {0,0,1};
            RainStreak(view,pos,vertical,3.3f,.54f,165);
        }
    }
    for (auto &puff : steamPuffs) {
        if (!puff.active) continue;
        float age = (view.time - puff.birth) / (275.0f + 110.0f * WeatherUnit(puff.seed + 3));
        if (age >= 1.0f) { puff.active = false; continue; }
        vec3_t pos, left, up;
        VectorCopy(puff.origin, pos);
        pos[0] += (WeatherUnit(puff.seed + 4) - 0.5f) * 5.0f * age;
        pos[1] += (WeatherUnit(puff.seed + 5) - 0.5f) * 5.0f * age;
        pos[2] += age * (7.0f + 5.0f * WeatherUnit(puff.seed + 6));
        VectorScale(view.viewaxis[1], 1.3f + 3.2f * age, left);
        VectorScale(view.viewaxis[2], 1.8f + 3.6f * age, up);
        WeatherQuad(steamMaterial, pos, left, up, 238, 245, 249, (byte)(235.0f * (1.0f - age)));
    }
}
#include "st_atmospheric_fog.inc"
#include "st_ffa3_storm.inc"
#include "st_surface_contacts.inc"
#include "st_surface_preview.inc"
}

#ifdef ST_WEATHER_WORLD_RECEIVERS
shader_t *R_ActorWeatherFinish(trRefEntity_t *entity, const shader_t *shader, const char *surfaceName) {
    return WeatherFinishShader(entity, shader, surfaceName);
}
#endif

bool R_WeatherContactCommand(const char *command) {
    if (command && !Q_stricmp(command,"stfxreset")) { ResetSurfaceWeather(true); return true; }
    return ReceiveSurfaceContact(command);
}
void R_WeatherActorLighting(const refEntity_t &entity,int flags,vec3_t ambient,vec3_t direct,vec3_t direction) {
    CoatActor(entity,flags,ambient,direct,direction);
}
static const char *ST_LensShader(const char *);
namespace stLens { static void mapLoaded(); }

extern "C" Q_EXPORT void QDECL ST_SetWeatherSizzle(void (QDECL *play)(const float *, unsigned, int)) {
    weatherSizzle = play;
}
extern "C" Q_EXPORT void QDECL ST_SetWeatherThunder(void (QDECL *play)(const float *, unsigned, int)) {
    weatherThunder = play;
}

void R_RegisterLocalWeather() {
    ST_RegisterWeatherControl();
    RegisterSurfaceSettings();
    stWeatherMode = ri.Cvar_Get("r_stWeather", "0", CVAR_ARCHIVE, "Map weather, off, light rain, rain, or snow");
    stWeatherDetail = ri.Cvar_Get("r_stWeatherDetail", "1", CVAR_ARCHIVE, "Precipitation, ground impacts and saber contact density");
    stFogDensity = ri.Cvar_Get("r_stFogDensity", "0", CVAR_ARCHIVE, "Additional atmospheric fog density, from clear (0) to thick (100)");
    stFogPreview = ri.Cvar_Get("st_setupFogPreview", "-1", CVAR_ROM | CVAR_TEMP | CVAR_INTERNAL, "Temporary Setup fog preview");
    ri.Cvar_CheckRange(stFogDensity, 0, 100, qfalse);
    ri.Cvar_CheckRange(stWeatherMode, 0, 4, qtrue);
    ri.Cvar_CheckRange(stWeatherDetail, 0, 2, qtrue);
}
int R_LocalWeatherMode() { return ST_WeatherLegacyMode(stWeatherMode ? stWeatherMode->integer : MapWeather); }

// Explicit alpha-blended, depth-tested world materials. Implicit 2D shaders
// disable depth testing and would draw nearby weather through walls.
const char *R_LocalWeatherShader(const char *name) {
    if (const char *shader=SurfaceShader(name)) return shader;
    if (const char *shader=ST_LensShader(name)) return shader;
    if (!Q_stricmp(name, "st/weather/rain"))
        return "{\ncull none\nnopicmip\n{\nclampmap gfx/stweather/drop\nblendFunc blend\nrgbGen vertex\nalphaGen vertex\n}\n}";
    if (!Q_stricmp(name, "st/weather/snow"))
        return "{\ncull none\nnopicmip\n{\nclampmap gfx/stweather/flake\nblendFunc blend\nrgbGen vertex\nalphaGen vertex\n}\n}";
    if (!Q_stricmp(name, "st/weather/ripple"))
        return "{\ncull none\nnopicmip\npolygonOffset\nsort additive\n{\nclampmap gfx/stweather/ring\nblendFunc blend\nrgbGen vertex\nalphaGen vertex\n}\n}";
    if (!Q_stricmp(name, "st/weather/settled"))
        return "{\ncull none\nnopicmip\npolygonOffset\nsort decal\n{\nclampmap gfx/stweather/flake\nblendFunc blend\nrgbGen vertex\nalphaGen vertex\n}\n}";
    if (!Q_stricmp(name, "st/weather/fog"))
        return "{\ncull none\nsort 16.1\n{\nmap $whiteimage\nblendFunc blend\nrgbGen vertex\nalphaGen vertex\n}\n}";
    if (!Q_stricmp(name, "st/weather/previewfloor"))
        return "{\ncull none\n{\nmap textures/imperial/e_concretefloor\nrgbGen vertex\n}\n}";
    if (!Q_stricmp(name, "st/weather/lightscatter"))
        return "{\ncull none\nnopicmip\nsort 16.2\n{\nclampmap gfx/stweather/halo\nblendFunc GL_SRC_ALPHA GL_ONE\nrgbGen vertex\nalphaGen vertex\n}\n}";
    if (!Q_stricmp(name, "st/weather/bladecore"))
        return "{\ncull none\nnopicmip\nsort 16.25\n{\nclampmap gfx/stweather/filament\nblendFunc GL_SRC_ALPHA GL_ONE\nrgbGen vertex\nalphaGen vertex\n}\n}";
    if (!Q_stricmp(name, "st/weather/steam"))
        return "{\ncull none\n{\nclampmap gfx/effects/alpha_smoke.tga\nblendFunc blend\nrgbGen vertex\nalphaGen vertex\n}\n}";
    return nullptr;
}

void R_LocalWeatherMapLoaded() {
    weatherLastTime = weatherLastMode = weatherLastRain = -1;
    weatherBenchmarkMap = tr.world && !Q_stricmp(tr.world->name,"maps/mp/ffa3.bsp");
    lastThunderAge = -1;
    memset(stormColumns, 0, sizeof(stormColumns));
    ClearWeatherMovers();
    ResetRainContacts();
    ResetGroundWeather();
    ResetSurfaceWeather();
    stLens::mapLoaded();
    memset(weatherColumns, 0, sizeof(weatherColumns));
    memset(driftColumns, 0, sizeof(driftColumns));
    weatherMapHasSky = false;
    for (int i = 0; i < tr.world->numsurfaces && !weatherMapHasSky; ++i)
        weatherMapHasSky = tr.world->surfaces[i].shader && tr.world->surfaces[i].shader->isSky;
    rainMaterial = RE_RegisterShader("st/weather/rain");
    snowMaterial = RE_RegisterShader("st/weather/snow");
    steamMaterial = RE_RegisterShader("st/weather/steam");
    rippleMaterial = RE_RegisterShader("st/weather/ripple");
    settledSnowMaterial = RE_RegisterShader("st/weather/settled");
    fogMaterial = RE_RegisterShader("st/weather/fog");
    fogLightMaterial = RE_RegisterShader("st/weather/lightscatter");
    fogCoreMaterial = RE_RegisterShader("st/weather/bladecore");
    LoadSurfaceMaterials();
#ifdef ST_WEATHER_WORLD_RECEIVERS
    stReceivers::mapLoaded();
#endif
    fogLamps.clear();
    fogLampsLoaded = false;
}

#include "st_weather_lens.inc"
static void R_AddLocalWeather(const refdef_t *fd) {
    if (!stFogDensity || !stFogPreview) return;
    float fog = Com_Clamp(0.f, 100.f, stFogPreview->value < 0.f ? stFogDensity->value : stFogPreview->value) * .01f;
    tr.refdef.stClouds=STCloudField{}; tr.refdef.stCloudMaterial=0;
    if ((fd->rdflags & (RDF_ST_SETUP_PREVIEW | RDF_NOWORLDMODEL)) == (RDF_ST_SETUP_PREVIEW | RDF_NOWORLDMODEL)) {
        stWeatherControl::inPreview=true;
        DrawSurfacePreview(*fd);
        ST_DrawLensPreview(*fd);
        stWeatherControl::inPreview=false;
        if (fog > 0.f) {
            fogMaterial = RE_RegisterShader("st/weather/fog");
            fogLightMaterial = RE_RegisterShader("st/weather/lightscatter");
            DrawAtmosphericFog(*fd, stWeatherDetail->integer, fog);
        }
        return;
    }
    if (!tr.world || !stWeatherMode || fd->time < 0 ||
        (fd->rdflags & (RDF_NOWORLDMODEL | RDF_SKYBOXPORTAL | RDF_AUTOMAP | RDF_HYPERSPACE))) return;
    ST_UpdateWeatherFrame(fd->time);
    const auto &w=ST_WeatherFrame();
    const int mode = R_LocalWeatherMode(), detail = stWeatherDetail->integer;
    const int rain = mode == MapWeather ? R_MapRainMode() : (mode == LightRain || mode == Rain ? mode : 0);
    const bool snow = mode == Snow || (mode == MapWeather && !rain && R_MapHasSnow());
#ifdef ST_WEATHER_WORLD_RECEIVERS
    // A previous main view observed a damp model. Keep the handles for this map.
    if (actorNeedsWetMaterial && !filmShadersLoaded && SurfaceSetting(WetActors))
        LoadFilmShaders();
    actorNeedsWetMaterial = false;
#endif
    if (weatherLastTime>=0 && fd->time<weatherLastTime) ResetSurfaceWeather();
    const bool reset = mode != weatherLastMode || rain != weatherLastRain || snow != weatherLastSnow ||
                       weatherLastTime < 0 || fd->time < weatherLastTime;
    if (reset) ResetGroundWeather();
    if (reset || fd->time - weatherLastTime > 250) {
        ResetRainContacts();
        weatherLastTime = fd->time;
    }
    weatherLastMode = mode;
    weatherLastRain = rain;
    weatherLastSnow = snow;
    const bool lens=ST_LensEnabled(), clouds=SurfaceSetting(Clouds)!=0.f;
    const bool storm = weatherBenchmarkMap && w.source>=stwx::Client && w.intensity>0 &&
                       (w.state==stwx::Thunderstorm || w.state>=stwx::Blizzard);
    bool receivers=surfaceFilm.wet>0.f || surfaceFilm.snow>0.f || surfaceFilm.puddle>0.f;
    if (rain || snow || receivers || clouds || lens || storm || pendingCount) GatherWeatherMovers(*fd);
    const bool exposed=(clouds || lens || storm) && WeatherSkyAt(fd->vieworg);
    tr.refdef.stClouds=CloudForView(*fd,exposed);
    tr.refdef.stCloudMaterial=surfaceMaterials[CloudMat];
    if (storm) {
        if (exposed) {
            const float opacity = w.state==stwx::Sandstorm ? .0066f : w.state==stwx::Blizzard ? .0058f :
                                  w.state==stwx::DustStorm ? .0043f : .0028f;
            fog=std::max(fog,opacity*w.intensity);
        }
        if (w.state==stwx::Thunderstorm) BenchmarkLightning(*fd,w,exposed);
        else DrawBlowingMaterial(*fd,detail,w);
    }
    if (!storm || w.state!=stwx::Thunderstorm) lastThunderAge=-1;
    if (!storm && w.source>=stwx::Client && (w.state==stwx::Fog || w.state==stwx::Blizzard || w.state>=stwx::DustStorm))
        fog=std::max(fog,w.intensity*(w.state==stwx::Fog ? .006f : .0022f));
    if (fog > 0.f && !(fd->rdflags & RDF_NOFOG))
        DrawAtmosphericFog(*fd, detail, fog);
    if (snow || rain) {
        WeatherBlade blades[MaxWeatherBlades];
        const int count = GatherWeatherBlades(*fd, blades);
        if (fd->time > weatherLastTime) {
            if (rain) ScheduleContactDrops(blades,count,weatherLastTime,fd->time,rain,detail);
            if (snow) ScheduleContactDrops(blades,count,weatherLastTime,fd->time,Snow,detail);
            StepContactDrops(*fd,blades,count,weatherLastTime,fd->time);
        }
        std::copy(blades, blades + count, previousBlades);
        previousBladeCount = count;
        DrawRainContacts(*fd);
        if (rain) DrawLocalPrecipitation(*fd,rain,detail,weatherLastTime,mode != MapWeather);
        if (snow) DrawLocalPrecipitation(*fd,Snow,detail,weatherLastTime,mode != MapWeather);
        DrawGroundWeather(*fd,detail);
    }
    DrawSurfaceWeather(*fd,rain,snow);
    DrawSurfaceContacts(*fd);
    ST_DrawWeatherLens(*fd,lens && exposed);
    weatherLastTime = fd->time;
}
