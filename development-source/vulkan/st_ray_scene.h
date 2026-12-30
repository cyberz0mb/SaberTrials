#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

// Static map triangles and finite, two-sided ray segments. The renderer supplies
// material coverage so a ray can continue through the open part of a grate.
namespace stRay {
using Vec = std::array<float, 3>;
inline Vec read(const float *p) { return {p[0], p[1], p[2]}; }
inline Vec add(Vec a, Vec b) { return {a[0]+b[0], a[1]+b[1], a[2]+b[2]}; }
inline Vec sub(Vec a, Vec b) { return {a[0]-b[0], a[1]-b[1], a[2]-b[2]}; }
inline Vec scale(Vec a, float s) { return {a[0]*s, a[1]*s, a[2]*s}; }
inline Vec mul(Vec a, Vec b) { return {a[0]*b[0], a[1]*b[1], a[2]*b[2]}; }
inline float dot(Vec a, Vec b) { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; }
inline Vec cross(Vec a, Vec b) {
    return {a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]};
}
inline Vec unit(Vec a) {
    const float length = std::sqrt(dot(a,a));
    return length > 0.00001f ? scale(a,1.f/length) : Vec{};
}
// Average diffuse reflectance of an RGBA picture in linear light. A single colored
// texel should never turn an entire patch into a bright light.
inline void averageDiffuse(const unsigned char *rgba, int width, int height, float *out) {
    out[0]=out[1]=out[2]=0.f;
    for (int y=0;y<16;++y) for (int x=0;x<16;++x) {
        const auto *p=rgba+4*(size_t((2*y+1)*height/32)*width+((2*x+1)*width/32));
        for (int k=0;k<3;++k) {
            const float f=p[k]/255.f;
            out[k]+=f*f/256.f;
        }
    }
    for (int k=0;k<3;++k) out[k]=std::min(out[k],.8f);
}
struct Triangle {
    Vec a, ab, ac;
    int face, index;
};
struct Hit {
    float distance, u=0, v=0;
    int triangle=-1;
};
class Scene {
    struct Node {
        Vec lo, hi;
        int first, count, left=-1, right=-1;
    };
    std::vector<Node> nodes;
    std::vector<int> order;
    int split(int first, int count) {
        Node node{{1.e30f,1.e30f,1.e30f},{-1.e30f,-1.e30f,-1.e30f},first,count};
        for (int i=first;i<first+count;++i) {
            const auto &t=triangles[order[i]];
            for (int k=0;k<3;++k) {
                const float b=t.a[k]+t.ab[k], c=t.a[k]+t.ac[k];
                node.lo[k]=std::min({node.lo[k],t.a[k],b,c});
                node.hi[k]=std::max({node.hi[k],t.a[k],b,c});
            }
        }
        const int index=int(nodes.size());
        nodes.push_back(node);
        if (count>8) {
            const Vec span=sub(node.hi,node.lo);
            const int axis=int(std::max_element(span.begin(),span.end())-span.begin());
            auto center=[&](int i) {
                const auto &t=triangles[i];
                return 3.f*t.a[axis]+t.ab[axis]+t.ac[axis];
            };
            const int half=count/2;
            std::nth_element(order.begin()+first,order.begin()+first+half,order.begin()+first+count,
                [&](int a,int b){const float x=center(a),y=center(b); return x==y ? a<b : x<y;});
            const int left=split(first,half), right=split(first+half,count-half);
            nodes[index].left=left;
            nodes[index].right=right;
        }
        return index;
    }
    static bool intersects(const Node &node, Vec origin, Vec direction, float limit) {
        float entryDistance=0.f, exitDistance=limit;
        for (int i=0;i<3;++i) {
            if (std::fabs(direction[i])<1.e-8f) {
                if (origin[i]<node.lo[i] || origin[i]>node.hi[i]) return false;
            } else {
                float a=(node.lo[i]-origin[i])/direction[i], b=(node.hi[i]-origin[i])/direction[i];
                if (a>b) std::swap(a,b);
                entryDistance=std::max(entryDistance,a); exitDistance=std::min(exitDistance,b);
                if (entryDistance>exitDistance) return false;
            }
        }
        return true;
    }
    template<class Coverage>
    void visit(int index, Vec origin, Vec direction, Hit &hit, const Coverage &covers) const {
        const auto &node=nodes[index];
        if (!intersects(node,origin,direction,hit.distance)) return;
        if (node.left>=0) {
            visit(node.left,origin,direction,hit,covers);
            visit(node.right,origin,direction,hit,covers);
            return;
        }
        for (int j=node.first;j<node.first+node.count;++j) {
            const int id=order[j];
            const auto &t=triangles[id];
            const Vec p=cross(direction,t.ac);
            const float det=dot(t.ab,p);
            if (std::fabs(det)<1.e-6f) continue;
            const Vec offset=sub(origin,t.a);
            const float u=dot(offset,p)/det;
            if (u<0.f || u>1.f) continue;
            const Vec q=cross(offset,t.ab);
            const float v=dot(direction,q)/det;
            if (v<0.f || u+v>1.f) continue;
            const float d=dot(t.ac,q)/det;
            if (d>.08f && d<hit.distance && covers(t,u,v)) hit={d,u,v,id};
        }
    }
public:
    std::vector<Triangle> triangles;
    void append(Vec a,Vec b,Vec c,int face,int index) {
        triangles.push_back({a,sub(b,a),sub(c,a),face,index});
    }
    void build() {
        order.resize(triangles.size());
        for (size_t i=0;i<order.size();++i) order[i]=int(i);
        nodes.clear();
        if (!order.empty()) split(0,int(order.size()));
    }
    template<class Coverage>
    Hit trace(Vec origin,Vec direction,float limit,const Coverage &covers) const {
        Hit hit{limit};
        if (!nodes.empty()) visit(0,origin,direction,hit,covers);
        return hit;
    }
};
}
