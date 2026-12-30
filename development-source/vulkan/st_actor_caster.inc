// Consume the visible Ghoul2 surfaces chosen by the normal frontend, including skin
// overrides and dismemberment. Use each mesh's lowest authored LOD in the sun map.
static bool ST_SubmitActorShadow(const CRenderSurface &draw, const shader_t *shader) {
    if (!tr.currentEntity || !tr.refdef.stDaylight.active || tr.refdef.stDaylight.daylight <= 0.f ||
        tr.refdef.stDaylight.shadow <= 0.f || tr.viewParms.portalView != PV_NONE ||
        (tr.refdef.rdflags & (RDF_NOWORLDMODEL | RDF_SKYBOXPORTAL | RDF_AUTOMAP)) ||
        (draw.renderfx & (RF_DEPTHHACK | RF_FIRST_PERSON | RF_NOSHADOW | RF_DISTORTION | RF_FORCE_ENT_ALPHA)) ||
        !shader || shader->sort != SS_OPAQUE || !shader->stages[0] ||
        (shader->stages[0]->stateBits & GLS_ATEST_BITS) || !draw.boneCache) return false;
    const auto &entity = *tr.currentEntity;
    if (DistanceSquared(entity.e.origin, tr.refdef.vieworg) > 950.f * 950.f) return false;
    const int lod = draw.currentModel->data.glm->header->numLODs - 1;
    const auto *surface = static_cast<const mdxmSurface_t *>(G2_FindSurface(draw.currentModel, draw.surfaceNum, lod));
    if (!surface || !surface->numVerts || !surface->numTriangles || !ST_ActorShadowRoom(surface->numVerts)) return false;
    const byte *raw = reinterpret_cast<const byte *>(surface);
    const auto *references = reinterpret_cast<const int *>(raw + surface->ofsBoneReferences);
    const auto *vertices = reinterpret_cast<const mdxmVertex_t *>(raw + surface->ofsVerts);
    const auto *triangles = reinterpret_cast<const mdxmTriangle_t *>(raw + surface->ofsTriangles);
    const auto *pose = ST_VisualPose(draw.boneCache, &entity, &tr.refdef);
    static std::vector<std::array<float,3>> positions;
    positions.resize(surface->numVerts);
    for (int index = 0; index < surface->numVerts; ++index) {
        const auto &v = vertices[index];
        const int count = G2_GetVertWeights(&v);
        float accumulated = 0.f;
        vec3_t local = {};
        for (int j = 0; j < count; ++j) {
            const auto &bone = ST_DrawBone(draw.boneCache, pose, references[G2_GetVertBoneIndex(&v, j)]);
            const float weight = j == count - 1 ? 1.f - accumulated : G2_GetVertBoneWeightNotSlow(&v, j);
            accumulated += weight;
            for (int axis = 0; axis < 3; ++axis)
                local[axis] += weight * (DotProduct(bone.matrix[axis], v.vertCoords) + bone.matrix[axis][3]);
        }
        float *world = positions[index].data();
        VectorCopy(entity.e.origin, world);
        for (int axis = 0; axis < 3; ++axis) VectorMA(world, local[axis], entity.e.axis[axis], world);
    }
    ST_AddActorShadowMesh(positions[0].data(), surface->numVerts, triangles[0].indexes, surface->numTriangles);
    return true;
}
