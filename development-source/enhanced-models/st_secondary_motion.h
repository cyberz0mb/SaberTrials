#ifndef ST_SECONDARY_MOTION_H
#define ST_SECONDARY_MOTION_H

#include <algorithm>
#include <array>
#include <cmath>
#include <sstream>
#include <string>
#include <vector>

namespace st_motion {

enum { MaxJoints = 32, MaxChains = 12 };
enum Kind { Tail = 1, Cloth = 2, Hair = 4 };
struct ChainSpec {
    Kind kind;
    std::vector<std::string> bones;
};

// A profile is local to one model. Explicit chains avoid mistaking an
// attachment, tentacle or weapon joint for part of a garment.
inline bool parse(const std::string &input, std::vector<ChainSpec> &result) {
    if (input.empty() || input.size() > 8192 || input.find('\0') != std::string::npos) return false;
    std::istringstream lines(input);
    std::vector<ChainSpec> chains;
    std::vector<std::string> used;
    std::string line, type, name;
    bool header = false;
    while (std::getline(lines, line)) {
        line.erase(std::min(line.find('#'), line.size()));
        std::istringstream words(line);
        if (!(words >> type)) continue;
        if (!header) {
            if (type != "ST_MOTION" || !(words >> name) || name != "1" || (words >> name)) return false;
            header = true;
            continue;
        }
        if (chains.size() >= MaxChains) return false;
        ChainSpec chain{};
        if (type == "tail") chain.kind = Tail;
        else if (type == "cloth") chain.kind = Cloth;
        else if (type == "hair") chain.kind = Hair;
        else return false;
        while (words >> name) {
            if (name.size() >= 64 || chain.bones.size() >= MaxJoints ||
                std::find(used.begin(), used.end(), name) != used.end()) return false;
            chain.bones.push_back(name);
            used.push_back(name);
        }
        if (chain.bones.size() < 2) return false;
        chains.push_back(chain);
    }
    if (chains.empty()) return false;
    result.swap(chains);
    return true;
}

struct Vec {
    float x, y, z;
    Vec operator+(Vec b) const { return {x+b.x, y+b.y, z+b.z}; }
    Vec operator-(Vec b) const { return {x-b.x, y-b.y, z-b.z}; }
    Vec operator*(float s) const { return {x*s, y*s, z*s}; }
};
inline float dot(Vec a, Vec b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
inline Vec cross(Vec a, Vec b) { return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x}; }
inline float length(Vec v) { return std::sqrt(dot(v,v)); }
inline Vec lerp(Vec a, Vec b, float t) { return a + (b-a)*t; }
inline Vec limit(Vec v, float maximum) {
    const float n = length(v);
    return n > maximum ? v*(maximum/n) : v;
}
using Points = std::array<Vec, MaxJoints>;

inline Vec unit(Vec v) {
    const float size = length(v);
    return size > .00001f ? v*(1.f/size) : Vec{};
}
inline Vec perpendicular(Vec v) {
    return unit(cross(v, std::abs(v.z) < .8f ? Vec{0,0,1} : Vec{0,1,0}));
}

inline bool acrobaticAnimation(const std::string &name) {
    if (name.compare(0,5,"BOTH_") != 0) return false;
    const std::string move = name.substr(5);
    if (move.find("LAND") != std::string::npos) return false;
    return move.compare(0,5,"ROLL_")==0 || move.compare(0,12,"GETUP_BROLL_")==0 ||
        move.compare(0,12,"GETUP_FROLL_")==0 || move.find("FLIP")!=std::string::npos ||
        move.compare(0,9,"CARTWHEEL")==0 || move.compare(0,5,"ARIAL")==0 ||
        move.compare(0,9,"BUTTERFLY")==0;
}

inline std::vector<unsigned char> curlFrames(const std::string &config, int frameCount) {
    if (frameCount<=0 || frameCount>131072) return {};
    std::vector<unsigned char> frames(frameCount,0);
    bool found = false;
    std::istringstream lines(config);
    std::string line,name;
    while (std::getline(lines,line)) {
        std::istringstream row(line);
        int first,count;
        if (!(row>>name>>first>>count) || !acrobaticAnimation(name) ||
            first<0 || count<=0 || first>frameCount-count) continue;
        std::fill(frames.begin()+first,frames.begin()+first+count,1);
        found = true;
    }
    if (!found) frames.clear();
    return frames;
}

// Transport each link along the animated chain, preserving its length and
// limiting deviation from the authored silhouette (also on fast turns).
inline void project(int count, const Points &target, Points &points, float bend, Vec back = {}) {
    points[0] = target[0];
    for (int i = 1; i < count; ++i) {
        const Vec rest = target[i] - target[i-1];
        const float size = length(rest);
        const Vec wanted = points[i] - points[i-1];
        const Vec deviation = limit(wanted-rest, size*bend);
        const Vec link = rest + deviation;
        const float span = length(link);
        Vec result = span > 0.0001f ? link*(size/span) : rest;
        // Long hair may lift off or slide along the animated back. Limit its
        // travel *into* that surface, while preserving each segment's length.
        const float clearance = dot(target[i]-points[i-1],back)-.08f*size;
        const float depth = dot(result,back);
        if (depth < clearance && dot(back,back) > .5f) {
            const float along = std::min(size,clearance);
            Vec tangent = unit(result-back*depth);
            if (length(tangent)<.5f) tangent=perpendicular(back);
            result=back*along+tangent*std::sqrt(std::max(0.f,size*size-along*along));
        }
        points[i] = points[i-1] + result;
    }
}

struct ChainState {
    Points position{}, velocity{}, previous{};
    int lastMs = -1;
    double tickMs = 0;
    float curl = 0;

    void curlTail(int ms, bool acrobatic, int count, Vec up, Points &pose) {
        const float target = acrobatic ? 1.f : 0.f;
        if (lastMs<0 || ms<lastMs || ms-lastMs>160 || length(pose[0]-previous[0])>96.f)
            curl = target;
        else
            curl += (target-curl)*(1.f-std::exp(-(ms-lastMs)*(acrobatic ? .016f : .009f)));
        if (curl < .0001f) return;
        const auto rest = pose;
        const Vec direction = unit(rest[1]-rest[0]);
        Vec axis = unit(cross(direction,up));
        if (length(axis)<.5f) axis = perpendicular(direction);
        float total = 0, distance = 0;
        for (int j=1;j<count;++j) total += length(rest[j]-rest[j-1]);
        if (total<.001f) return;
        for (int j=1;j<count;++j) {
            const Vec link = rest[j]-rest[j-1];
            const float size = length(link);
            const float angle = 4.3f*curl*(distance+.5f*size)/total;
            const float c=std::cos(angle), s=std::sin(angle);
            pose[j] = pose[j-1]+link*c+cross(axis,link)*s+axis*(dot(axis,link)*(1.f-c));
            distance += size;
        }
    }

    void step(int ms, int count, Kind kind, const Points &pose, Points &draw, Vec back = {}) {
        const int elapsed = lastMs < 0 ? 0 : ms - lastMs;
        if (lastMs < 0 || elapsed < 0 || elapsed > 160 ||
            length(pose[0]-previous[0]) > 96.f) {
            position = previous = draw = pose;
            velocity = {};
            lastMs = ms;
            tickMs = ms;
            return;
        }
        const float stiffness = kind == Hair ? 88.f : (kind == Tail ? 95.f : 125.f);
        const float damping = kind == Hair ? 12.5f : (kind == Tail ? 12.f : 15.f);
        const float bend = kind == Hair ? .52f : (kind == Tail ? .47f : .62f);
        // A falling or rising root draws the free lengths outward. This also
        // gives a nearly vertical hairstyle a visible response to a straight jump.
        const float verticalSpeed = kind==Hair && elapsed>0 ?
            std::min(360.f,std::abs(pose[0].z-previous[0].z)*1000.f/elapsed) : 0.f;
        constexpr float dt = 1.f/120.f;
        constexpr double tick = 1000.0/120.0;
        for (; tickMs+tick <= ms+1e-6; tickMs += tick) {
            const float t = elapsed ? std::min(1.f,float((tickMs+tick-lastMs)/elapsed)) : 1.f;
            Points target{}, before = position;
            for (int i = 0; i < count; ++i) target[i] = lerp(previous[i], pose[i], t);
            for (int i = 1; i < count; ++i) {
                Vec acceleration = (target[i]-position[i])*stiffness - velocity[i]*damping;
                const float weight = float(i)/(count-1);
                acceleration.z -= (kind == Cloth ? 32.f : 14.f) * weight;
                acceleration = acceleration + back*(2.8f*verticalSpeed*weight);
                velocity[i] = limit(velocity[i] + acceleration*dt, 460.f);
                position[i] = position[i] + velocity[i]*dt;
            }
            project(count, target, position, bend, back);
            for (int i = 1; i < count; ++i)
                velocity[i] = limit((position[i]-before[i])*(1.f/dt), 460.f);
        }
        draw = position;
        project(count, pose, draw, bend, back);
        lastMs = ms;
        previous = pose;
    }
};

// Shortest-arc rotation between two already constrained directions. This
// preserves the original twist, which matters for panel normals and spines.
struct Turn {
    Vec axis{};
    float scalar = 1;
    Turn(Vec a, Vec b) {
        const float na = length(a), nb = length(b);
        if (na < .0001f || nb < .0001f) return;
        a = a*(1/na); b = b*(1/nb);
        const float cosine = std::max(-1.f,std::min(1.f,dot(a,b)));
        const Vec normal = cross(a,b);
        const float sine = length(normal);
        if (sine < .00001f) {
            if (cosine<0) { axis=perpendicular(a); scalar=0; }
            return;
        }
        const float half = .5f*std::atan2(sine,cosine);
        axis = normal*(std::sin(half)/sine);
        scalar = std::cos(half);
    }
    Vec apply(Vec v) const {
        const Vec c = cross(axis,v);
        return v+(c*scalar+cross(axis,c))*2.f;
    }
};

struct WallHit { float fraction; Vec normal; bool inside; };

// Work on the final drawing pose. Keep the free spring independent of contact
// so sliding away from a wall releases the tail without a stored impulse.
template<typename Sweep>
void foldTail(int count, Vec up, Points &points, Sweep sweep) {
    const Points free = points;
    Turn carry({}, {});
    for (int j=1;j<count;++j) {
        const Vec start=points[j-1], freeLink=free[j]-free[j-1];
        Vec link=carry.apply(freeLink);
        const float size=length(link);
        if (size<.0001f) { points[j]=start; continue; }
        const float taper = 1.f-float(j-1)/(count-1);
        float radius=std::min(size*.35f, .55f+1.4f*taper);
        Vec firstNormal{};
        for (int pass=0;pass<3;++pass) {
            WallHit hit=sweep(start,start+link,radius);
            if (hit.inside && radius>0) {
                radius=0;
                hit=sweep(start,start+link,0);
            }
            if (!hit.inside && hit.fraction>=1.f) break;
            if (hit.inside || pass==2) {
                // A pivot embedded in a corner has no feasible full-length link.
                link=link*std::max(0.f,hit.fraction-.002f);
                break;
            }
            const Vec normal=unit(hit.normal);
            const float pressure=1.f-hit.fraction;
            const float clearance=.0625f*pressure+.32f*size*pressure*pressure;
            const float normalSpan=std::max(-size,std::min(size,dot(link,normal)*hit.fraction+clearance));
            Vec tangent = link-normal*dot(link,normal);
            Vec foldUp=unit(up-normal*dot(up,normal));
            if (length(foldUp)<.5f) foldUp=perpendicular(normal);
            const float headOn=std::max(0.f,.35f*size-length(tangent));
            tangent=unit(tangent+foldUp*headOn);
            if (length(tangent)<.5f) tangent=foldUp;
            if (pass==1) {
                const Vec edge=unit(cross(firstNormal,normal));
                if (length(edge)>.5f) tangent=dot(edge,tangent)<0 ? edge*(-1.f) : edge;
            }
            link=normal*normalSpan+tangent*std::sqrt(std::max(0.f,size*size-normalSpan*normalSpan));
            firstNormal=normal;
        }
        points[j]=start+link;
        if (length(link)>.0001f) carry=Turn(freeLink,link);
    }
}
} // namespace st_motion
#endif
