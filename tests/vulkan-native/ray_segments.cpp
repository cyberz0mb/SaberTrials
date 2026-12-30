#undef NDEBUG
#include "st_ray_scene.h"
#include <cassert>

int main() {
    using namespace stRay;
    Scene scene;
    const Vec origin{.25f,.25f,0}, up{0,0,1};
    const auto opaque=[](const Triangle &,float,float){return true;};
    scene.build();
    assert(scene.trace(origin,up,32,opaque).triangle==-1);
    for(int i=12;i>0;--i) {
        const float z=float(i);
        scene.append({0,0,z},{1,0,z},{0,1,z},i,0);
    }
    scene.build();
    const Hit nearest=scene.trace(origin,up,12,opaque);
    assert(nearest.distance==1 && nearest.u==.25f && nearest.v==.25f);
    const auto openGrate=[](const Triangle &tri,float u,float v) {
        return tri.face>1 || u+v<.4f;
    };
    assert(scene.trace(origin,up,12,openGrate).distance==2);
    assert(scene.trace({.1f,.1f,0},up,12,openGrate).distance==1);
    assert(scene.trace(origin,up,.5f,opaque).triangle==-1);
    assert(scene.trace({2,0,0},up,12,opaque).triangle==-1);
    assert(scene.trace(origin,{1,0,0},12,opaque).triangle==-1);
    assert(scene.trace({.25f,.25f,4.01f},{0,0,-1},8,opaque).distance>1);
}
