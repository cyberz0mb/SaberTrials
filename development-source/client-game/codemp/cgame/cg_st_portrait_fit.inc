/* Fit the visible, skinned head once when the private preview instance changes.
 * GLM vertices are in bind space. Use the same inverse bind matrices and bone
 * weights as Ghoul2 so a hood, horns or a custom rig contribute the correct size.
 */
#include "rd-common/mdx_format.h"
#include <stdlib.h>

#define ST_PORTRAIT_BONES 256
typedef struct {
    mdxaBone_t transform;
    int state;
} stPortraitBone_t;

// The points touching planes near the crown and chin describe the outline as
// the head turns. Collect them once for the visible skin, outside the draw loop.
typedef struct {
    float low, high;
    vec3_t chin, crown;
} stPortraitSupport_t;
static stPortraitSupport_t st_outline[5][5];

static void ST_PortraitExtendOutline(const vec3_t point) {
    for (int x = 0; x < 5; ++x) {
        const float zx = point[2] + (x - 2) * .35f * point[0];
        for (int y = 0; y < 5; ++y) {
            stPortraitSupport_t *s = &st_outline[x][y];
            const float z = zx + (y - 2) * .22f * point[1];
            if (z < s->low) { s->low = z; memcpy(s->chin, point, sizeof(vec3_t)); }
            if (z > s->high) { s->high = z; memcpy(s->crown, point, sizeof(vec3_t)); }
        }
    }
}

static void ST_PortraitVerticalSlopes(vec3_t axis[3], float *lower, float *upper) {
    *lower = 1.f;
    *upper = -1.f;
    for (int x = 0; x < 5; ++x) {
        for (int y = 0; y < 5; ++y) {
            const stPortraitSupport_t *s = &st_outline[x][y];
            for (int end = 0; end < 2; ++end) {
                const float *p = end ? s->crown : s->chin;
                // Each sampled point was measured in the neutral, yaw-180 pose.
                const vec3_t local = {-p[0] - st_portrait.center[0],
                                      -p[1] - st_portrait.center[1],
                                       p[2] - st_portrait.center[2]};
                const float depth = st_portrait.distance + local[0]*axis[0][0]
                    + local[1]*axis[1][0] + local[2]*axis[2][0];
                const float z = local[0]*axis[0][2] + local[1]*axis[1][2] + local[2]*axis[2][2];
                if (depth > 0.f) {
                    *lower = fminf(*lower, z/depth);
                    *upper = fmaxf(*upper, z/depth);
                }
            }
        }
    }
}

static const void *ST_PortraitSpan(const byte *data, int length, int base, int offset, int count, int stride) {
    if (base < 0 || base > length || offset < 0 || offset > length - base ||
        count < 0 || count > (length - base - offset) / stride || ((base + offset) & 3)) return NULL;
    return data + base + offset;
}

static byte *ST_PortraitRead(const char *path, int limit, qboolean prefix, int *size) {
    fileHandle_t file = 0;
    int length = trap->FS_Open(path, &file, FS_READ);
    byte *data = NULL;
    *size = 0;
    if (!file) return NULL;
    if (prefix && length > limit) length = limit;
    if (length > 0 && length <= limit) {
        data = (byte *)malloc(length);
        if (data && trap->FS_Read(data, length, file) == length) *size = length;
        else { free(data); data = NULL; }
    }
    trap->FS_Close(file);
    return data;
}

static qboolean ST_PortraitBone(stPortraitBone_t *bone, int number, const byte *gla, int size,
                                const int *offsets) {
    if (!bone->state) {
        const mdxaSkel_t *skel = (const mdxaSkel_t *)ST_PortraitSpan(gla, size, sizeof(mdxaHeader_t),
                                offsets[number], 1, offsetof(mdxaSkel_t, children));
        mdxaBone_t posed;
        vec3_t angles = {0,180,0}, zero = {0,0,0}, unit = {1,1,1};
        bone->state = -1;
        if (!skel || !memchr(skel->name, 0, sizeof(skel->name))) return qfalse;
        int bolt = trap->G2API_AddBolt(st_portrait.model, 0, skel->name);
        if (bolt < 0 || !trap->G2API_GetBoltMatrix_NoRecNoRot(st_portrait.model, 0, bolt, &posed,
                                        angles, zero, cg.time, cgs.gameModels, unit)) return qfalse;
        for (int i=0; i<3; ++i) {
            float *row = bone->transform.matrix[i];
            for (int j=0; j<4; ++j)
                row[j] = posed.matrix[i][0]*skel->BasePoseMatInv.matrix[0][j]
                       + posed.matrix[i][1]*skel->BasePoseMatInv.matrix[1][j]
                       + posed.matrix[i][2]*skel->BasePoseMatInv.matrix[2][j];
            // Ghoul2 normalizes bolt axes *after* applying the authored bind
            // scale. Undo that normalization here. Animated GLA transforms
            // are rigid, so each resulting skinning rotation row has unit length.
            float length = sqrtf(DotProduct(row,row));
            if (!(length > .0001f)) return qfalse;
            for (int j=0; j<4; ++j) row[j] /= length;
            row[3] += posed.matrix[i][3];
        }
        bone->state = 1;
    }
    return bone->state == 1 ? qtrue : qfalse;
}

static qboolean ST_PortraitMeasure(const byte *mesh, int msize, const byte *gla, int asize) {
    const mdxmHeader_t *m = (const mdxmHeader_t *)mesh;
    const mdxaHeader_t *a = (const mdxaHeader_t *)gla;
    if (msize < (int)sizeof(*m) || asize < (int)sizeof(*a) ||
        m->ident != MDXM_IDENT || m->version != MDXM_VERSION || a->ident != MDXA_IDENT ||
        a->version != MDXA_VERSION || m->numSurfaces < 1 || m->numSurfaces > 4096 ||
        a->numBones < 1 || a->numBones > ST_PORTRAIT_BONES || m->ofsLODs < 0 || m->ofsLODs > msize-4) return qfalse;
    // Jedi Outcast humanoid GLMs use the renderer's original 72-to-53 bone mapping.
    static const byte jk2BoneMap[72] = {
        0,1,2,3,4,5,6,6,7,8,9,10,10,11,12,13,14,15,
        16,17,18,19,20,21,22,23,24,25,26,27,28,29,29,34,35,35,
        30,31,31,32,33,33,32,33,33,34,35,35,36,37,38,39,40,41,
        42,42,43,44,44,43,44,44,45,46,46,45,46,46,47,48,48,52,
    };
    const qboolean jk2 = m->numBones==72 && a->numBones==53;
    const int lod = m->ofsLODs + sizeof(mdxmLOD_t);
    const int *hier = (const int *)ST_PortraitSpan(mesh,msize,sizeof(*m),0,m->numSurfaces,sizeof(int));
    const int *surfs = (const int *)ST_PortraitSpan(mesh,msize,lod,0,m->numSurfaces,sizeof(int));
    const int *skeleton = (const int *)ST_PortraitSpan(gla,asize,sizeof(*a),0,a->numBones,sizeof(int));
    if (!hier || !surfs || !skeleton) return qfalse;

    stPortraitBone_t bones[ST_PORTRAIT_BONES] = {0};
    vec3_t mins,maxs;
    ClearBounds(mins,maxs);
    for (int x = 0; x < 5; ++x) for (int y = 0; y < 5; ++y) {
        st_outline[x][y].low = 1e6f;
        st_outline[x][y].high = -1e6f;
    }
    for (int i=0; i<m->numSurfaces; ++i) {
        int j=i;
        const mdxmSurfHierarchy_t *info = NULL;
        qboolean head = qfalse;
        for (int depth=0; j>=0 && j<m->numSurfaces && depth<m->numSurfaces; ++depth) {
            const mdxmSurfHierarchy_t *node = (const mdxmSurfHierarchy_t *)ST_PortraitSpan(mesh,msize,
                    sizeof(*m),hier[j],1,offsetof(mdxmSurfHierarchy_t,childIndexes));
            if (!node || !memchr(node->name,0,sizeof(node->name))) return qfalse;
            if (!info) info=node;
            if (!Q_stricmp(node->name,"head") || !Q_stricmp(node->name,"head_off")) { head=qtrue; break; }
            j=node->parentIndex;
        }
        if (!info || (info->flags & G2SURFACEFLAG_ISBOLT)) continue;
        if (!head && !(st_portrait.splitHelmet && !Q_stricmp(info->name,"torso_helmet_00"))) continue;
        char name[MAX_QPATH];
        Q_strncpyz(name,info->name,sizeof(name));
        size_t n=strlen(name);
        if (n>=4 && !Q_stricmp(name+n-4,"_off")) name[n-4]=0;
        int flags=trap->G2API_GetSurfaceRenderStatus(st_portrait.model,0,name);
        if (flags<0 || (flags&G2SURFACEFLAG_OFF)) continue;
        const mdxmSurface_t *s=(const mdxmSurface_t *)ST_PortraitSpan(mesh,msize,lod,surfs[i],1,sizeof(*s));
        if (!s || s->thisSurfaceIndex!=i) return qfalse;
        int start=lod+surfs[i];
        const int *refs=(const int *)ST_PortraitSpan(mesh,msize,start,s->ofsBoneReferences,s->numBoneReferences,sizeof(int));
        const mdxmVertex_t *verts=(const mdxmVertex_t *)ST_PortraitSpan(mesh,msize,start,s->ofsVerts,s->numVerts,sizeof(*verts));
        if (!refs || !verts) return qfalse;
        for (int k=0; k<s->numVerts; ++k) {
            const mdxmVertex_t *v=&verts[k];
            vec3_t pos={0,0,0};
            unsigned bits=v->uiNmWeightsAndBoneIndexes;
            int weights=(bits>>30)+1;
            float remaining=1;
            for (int w=0; w<weights; ++w) {
                int local=(bits>>(5*w))&31;
                if (local>=s->numBoneReferences) return qfalse;
                int index=refs[local];
                if (index<0 || index>=(jk2 ? 72 : a->numBones)) return qfalse;
                if (jk2) index=jk2BoneMap[index];
                stPortraitBone_t *bone=&bones[index];
                if (!ST_PortraitBone(bone,index,gla,asize,skeleton)) return qfalse;
                float weight=w==weights-1 ? remaining :
                    (v->BoneWeightings[w] | ((bits>>(iG2_BONEWEIGHT_TOPBITS_SHIFT+2*w))&iG2_BONEWEIGHT_TOPBITS_AND))
                    * fG2_BONEWEIGHT_RECIPROCAL_MULT;
                remaining-=weight;
                for (int axis=0; axis<3; ++axis)
                    pos[axis]+=weight*(DotProduct(bone->transform.matrix[axis],v->vertCoords)+bone->transform.matrix[axis][3]);
            }
            for(int axis=0; axis<3; ++axis)
                if (!(pos[axis]>-4096.f && pos[axis]<4096.f)) return qfalse;
            AddPointToBounds(pos,mins,maxs);
            ST_PortraitExtendOutline(pos);
        }
    }
    if (maxs[1]-mins[1]<.5f || maxs[2]-mins[2]<.5f) return qfalse;
    vec3_t extent;
    for(int i=0; i<3; ++i) {
        st_portrait.center[i]=(mins[i]+maxs[i])*.5f;
        extent[i]=(maxs[i]-mins[i])*.5f;
    }
    // Neutral pose was measured at yaw 180. Store its center in entity coordinates.
    st_portrait.center[0]*=-1; st_portrait.center[1]*=-1;
    const float tangent=tanf(DEG2RAD(15.f));
    const float radius=fmaxf(extent[1],extent[2]);
    float side=extent[1], depth=extent[0];
    st_portrait.distance=extent[0]+radius/(.82f*tangent);
    if (st_portrait.mode == 1) {
        // A long snout or forward-facing accessory sweeps sideways when the head turns.
        // Bound every screen-plane extent under the allowed look and recoil angles.
        const float sphere=VectorLength(extent);
        depth=fminf(sphere,extent[0]+.40f*extent[1]+.40f*extent[2]);
        side=fminf(sphere,.35f*extent[0]+extent[1]+.26f*extent[2]);
        const float up=fminf(sphere,.35f*extent[0]+.14f*extent[1]+extent[2]);
        const float movingFit=fminf(sphere/sinf(DEG2RAD(15.f)),depth+fmaxf(side,up)/tangent);
        st_portrait.distance=fmaxf(st_portrait.distance,movingFit*1.02f);
    }
    // Retain the familiar on-screen magnification now that the fit uses the
    // rendered rig scale. Layout still measures the projected chin at this distance.
    st_portrait.distance /= .64f;
    // A single envelope per skin keeps the corner anchor steady during look and recoil.
    st_portrait.widthFraction=fminf(1.f,side/((st_portrait.distance-depth)*tangent));
    return qtrue;
}

// A fresh rig has no gameplay animation. Copy the selected outfit's visibility
// separately, including extra surfaces enabled by .surf files and team uniforms.
static void ST_PortraitCopySurfaces(const byte *mesh, int size, void *source) {
    const mdxmHeader_t *m = (const mdxmHeader_t *)mesh;
    if (size < (int)sizeof(*m) || m->ident != MDXM_IDENT || m->version != MDXM_VERSION ||
        m->numSurfaces < 1 || m->numSurfaces > 4096) return;
    const int *offsets = (const int *)ST_PortraitSpan(mesh,size,sizeof(*m),0,m->numSurfaces,sizeof(int));
    if (!offsets) return;
    for (int i=0; i<m->numSurfaces; ++i) {
        const mdxmSurfHierarchy_t *surface = (const mdxmSurfHierarchy_t *)ST_PortraitSpan(
            mesh,size,sizeof(*m),offsets[i],1,offsetof(mdxmSurfHierarchy_t,childIndexes));
        if (!surface || !memchr(surface->name,0,sizeof(surface->name))) return;
        if (surface->flags & G2SURFACEFLAG_ISBOLT) continue;
        char name[MAX_QPATH];
        Q_strncpyz(name,surface->name,sizeof(name));
        const size_t n = strlen(name);
        if (n>=4 && !Q_stricmp(name+n-4,"_off")) name[n-4]=0;
        const int flags = trap->G2API_GetSurfaceRenderStatus(source,0,name);
        if (flags >= 0 && flags != trap->G2API_GetSurfaceRenderStatus(st_portrait.model,0,name))
            trap->G2API_SetSurfaceOnOff(st_portrait.model,name,flags & (G2SURFACEFLAG_OFF|G2SURFACEFLAG_NODESCENDANTS));
    }
}

static void ST_PortraitFit(const byte *mesh, int msize) {
    char path[MAX_QPATH];
    int asize;
    if (!mesh) return;
    trap->G2API_GetGLAName(st_portrait.model,0,path);
    if (!*path) return;
    COM_DefaultExtension(path,sizeof(path),".gla");
    // Only the skeleton table at the start of the GLA is needed.
    byte *gla=ST_PortraitRead(path,128*1024,qtrue,&asize);
    if (!gla) return;
    st_portrait.fitted=ST_PortraitMeasure(mesh,msize,gla,asize);
    free(gla);
}
