// Reuse only surfaces actually accepted by Ghoul2 after skin, LOD and cosmetics.
// Keep copies of triangles, never pointers into a model/skeleton or the render queue.
#include "st_body_sample.h"
namespace stBodySamples {
constexpr int records=24, samples=20;
struct Triangle { vec3_t p[3]; vec2_t uv[3]; int shader; };
struct Record {
    const void *key; int time, start;
    unsigned seen;
    Triangle triangles[samples];
};
static Record cache[records];
static Record *active;
static const refEntity_t *pose;
static unsigned hash(unsigned n) { n^=n>>16; n*=0x7feb352du; n^=n>>15; n*=0x846ca68bu; return n^(n>>16); }
static void begin(const refEntity_t &ent,int modelIndex,int now) {
    active=nullptr;
    if (!(ent.renderfx&ST_BODY_CAPTURE_FLAG) || modelIndex!=0 || !ent.ghoul2 || ent.customShader) return;
    // The UI and cgame only query after this exact renderer has captured a mesh.
    static cvar_t *available=ri.Cvar_Get("st_bodySurfaceAPI","0",CVAR_ROM,"Posed body surface sampling");
    if (!available->integer) ri.Cvar_Set("st_bodySurfaceAPI","1");
    Record *record=&cache[0];
    for (auto &r:cache) {
        if (r.key==ent.ghoul2) { record=&r; break; }
        if (!r.key || r.time<record->time) record=&r;
    }
    // Repeated stereo, portal or shadow passes cannot replace a capture at this time.
    if (record->key==ent.ghoul2 && record->start==ent.endTime && record->seen &&
        now>=record->time && now-record->time<32) return;
    record->key=ent.ghoul2; record->time=now; record->start=ent.endTime; record->seen=0;
    active=record; pose=&ent;
}
static void capture(const CRenderSurface &rs,const mdxmSurface_t *surface,const shader_t *shader) {
    if (!active || rs.personalModel || rs.cust_shader || !shader || shader==tr.defaultShader ||
        !rs.boneCache || surface->numTriangles<=0 || surface->numVerts<3 || !strcmp(shader->name,"*off")) return;
    const auto *triangles=(const mdxmTriangle_t *)((const byte *)surface+surface->ofsTriangles);
    const auto *verts=(const mdxmVertex_t *)((const byte *)surface+surface->ofsVerts);
    const auto *uv=(const mdxmVertexTexCoord_t *)(verts+surface->numVerts);
    const int *bones=(const int *)((const byte *)surface+surface->ofsBoneReferences);
    // Stratified samples within each surface and a fixed reservoir across surfaces
    // keep larger mesh groups represented without skinning the entire model twice.
    const int quota=1+(surface->numTriangles>16)+(surface->numTriangles>96)*2+(surface->numTriangles>512)*3;
    const unsigned base=hash((unsigned)(active->time/41)^hash((unsigned)rs.surfaceNum));
    for (int n=0;n<quota;++n) {
        const unsigned seen=++active->seen, seed=hash(base+n);
        const unsigned slot=seen<=samples?seen-1:hash(seed+seen)%seen;
        if (slot>=samples) continue;
        const auto &tri=triangles[seed%(unsigned)surface->numTriangles];
        Triangle t={}; t.shader=shader->index;
        bool valid=true;
        for (int k=0;k<3;++k) {
            const int index=tri.indexes[k];
            if (index<0 || index>=surface->numVerts) { valid=false; break; }
            const mdxmVertex_t *v=&verts[index];
            const int count=G2_GetVertWeights(v);
            vec3_t local={0,0,0}; float total=0;
            for (int w=0;w<count;++w) {
                const int slotIndex=G2_GetVertBoneIndex(v,w);
                if (slotIndex<0 || slotIndex>=surface->numBoneReferences) {valid=false;break;}
                const float weight=G2_GetVertBoneWeight(v,w,total,count);
                const mdxaBone_t &m=rs.boneCache->Eval(bones[slotIndex]);
                for (int a=0;a<3;++a) local[a]+=weight*(DotProduct(m.matrix[a],v->vertCoords)+m.matrix[a][3]);
            }
            VectorCopy(pose->origin,t.p[k]);
            for (int a=0;a<3;++a) VectorMA(t.p[k],local[a],pose->axis[a],t.p[k]);
            t.uv[k][0]=uv[index].texCoords[0]; t.uv[k][1]=uv[index].texCoords[1];
        }
        if (valid) active->triangles[slot]=t;
        else active->triangles[slot].shader=0;
    }
}
}

void ST_QueryBodySurface(CollisionRecord_t *out,const void *key,int now,int start,int pick,int entNum) {
    // Requests are local and read-only. A recently drawn pose and the same event
    // timestamp prevent a recycled entity address from identifying another body.
    for (auto &r:stBodySamples::cache) {
        if (r.key!=key || r.start!=start || !r.seen || now<r.time || now-r.time>160) continue;
        const unsigned size=r.seen<stBodySamples::samples?r.seen:stBodySamples::samples;
        const auto &t=r.triangles[(unsigned)pick%size];
        if (!t.shader) return;
        for (int i=0;i<3;++i) {
            out[i].mEntityNum=entNum; out[i].mMaterial=t.shader;
            VectorCopy(t.p[i],out[i].mCollisionPosition);
            out[i].mBarycentricI=t.uv[i][0]; out[i].mBarycentricJ=t.uv[i][1];
        }
        return;
    }
}
