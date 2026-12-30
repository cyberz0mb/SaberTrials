// Runs inside the engine's sky iterator, after its native skybox and materials.
// The same face extents, portal clipping and far depth protect all world pixels.
static void RB_DrawWeatherClouds() {
    const auto &field=backEnd.refdef.stClouds;
    if (!field.active || !backEnd.refdef.stCloudMaterial) return;
    shader_t *cloud=R_GetShaderByHandle(backEnd.refdef.stCloudMaterial);
    if (!cloud || cloud==tr.defaultShader) return;
    shader_t *original=tess.shader;
    const int fog=tess.fogNum;
#ifdef ST_CLOUD_REND2
    if (backEnd.depthFill) return;
    const int cube=tess.cubemapIndex;
#endif
    const int grid=8+4*field.detail;
    for (int face=0;face<6;++face) {
        if ((face==5 && !field.replaceSky && !field.scattering) ||
            sky_mins[0][face]>=sky_maxs[0][face] || sky_mins[1][face]>=sky_maxs[1][face]) continue;
        int lo[2],hi[2];
        for(int c=0;c<2;++c) {
            lo[c]=std::max(0,(int)std::floor((sky_mins[c][face]+1.f)*.5f*grid));
            hi[c]=std::min(grid,(int)std::ceil((sky_maxs[c][face]+1.f)*.5f*grid));
        }
        if (lo[0]>=hi[0] || lo[1]>=hi[1]) continue;
#ifdef ST_CLOUD_REND2
        RB_BeginSurface(cloud,0,0);
#else
        RB_BeginSurface(cloud,0);
#endif
        const int row=hi[0]-lo[0]+1;
        for(int y=lo[1];y<=hi[1];++y) for(int x=lo[0];x<=hi[0];++x) {
            vec3_t local,ray;
            float s=2.f*x/grid-1.f,t=2.f*y/grid-1.f;
#ifdef ST_CLOUD_REND2
            MakeSkyVec(s,t,face,nullptr,local);
#else
            MakeSkyVec(s,t,face,local);
#endif
            VectorCopy(local,ray); VectorNormalize(ray);
            auto color=stcloud::sample(field,backEnd.viewParms.ori.origin,ray);
            int k=tess.numVertexes++;
            VectorAdd(local,backEnd.viewParms.ori.origin,tess.xyz[k]);
#ifdef ST_CLOUD_REND2
            tess.xyz[k][3]=1.f; tess.normal[k]=0u;
            VectorSet4(tess.vertexColors[k],color.rgb[0],color.rgb[1],color.rgb[2],color.alpha);
            VectorSet2(tess.texCoords[k][0],0.f,0.f);
#else
            for(int c=0;c<3;++c) tess.vertexColors[k][c]=(byte)(255.f*color.rgb[c]);
            tess.vertexColors[k][3]=(byte)(255.f*color.alpha);
            VectorSet2(tess.texCoords[0][k],0.f,0.f);
#endif
            if (x>lo[0] && y>lo[1]) {
                const int indices[]={k-row-1,k-1,k-row,k-row,k-1,k};
                for(int index:indices) tess.indexes[tess.numIndexes++]=index;
            }
        }
#ifdef ST_CLOUD_REND2
        tess.minIndex=0; tess.maxIndex=tess.numVertexes-1;
#endif
        RB_StageIteratorGeneric();
    }
#ifdef ST_CLOUD_REND2
    RB_BeginSurface(original,fog,cube);
#else
    RB_BeginSurface(original,fog);
#endif
}
