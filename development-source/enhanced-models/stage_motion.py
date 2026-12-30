"""Install visual-only Ghoul2 motion into the two client renderers."""
from pathlib import Path
import shutil

HERE = Path(__file__).resolve().parent


def insert(path, previous, replacement):
    text = path.read_text()
    if replacement in text:
        return
    if text.count(previous) != 1:
        raise ValueError(f"{path}: unexpected source around {previous!r}")
    path.write_text(text.replace(previous, replacement), newline="\n")


def apply(tree):
    mp = Path(tree) / "codemp"
    for name in ("st_secondary_motion.h", "st_motion_render.inc"):
        shutil.copyfile(HERE / name, mp / "rd-common" / name)
    for renderer in ("rd-rend2", "rd-vulkan"):
        folder = mp / renderer
        header = folder / "tr_local.h"
        insert(header, "typedef struct model_s {", "struct STModelMotionProfile;\n"
               "typedef struct model_s {\n\tconst STModelMotionProfile *stMotion;")
        source = folder / "tr_ghoul2.cpp"
        insert(source, '#include "tr_local.h"', '#include "tr_local.h"\n#include "game/surfaceflags.h"')
        insert(source, "struct STLockRuntime;", "struct STLockRuntime;\nstruct STMotionInstance;")
        anchor = "std::shared_ptr<STLockRuntime> stLockRuntime;"
        insert(source, anchor, anchor + "\n std::shared_ptr<STMotionInstance> stMotionPose;")
        anchor = "void RB_TransformBones("
        insert(source, anchor, '#include "../rd-common/st_motion_render.inc"\n\n'+anchor)
        anchor = "mod->numLods = mdxm->numLODs -1 ;"
        old_call = "ST_LoadModelMotion(mod_name, R_GetModelByHandle(mdxm->animIndex)->data.gla);"
        call = old_call.replace("data.gla);", "data.gla, mdxm->animName);")
        if old_call in source.read_text():
            insert(source, old_call, call)
        insert(source, anchor, "mod->stMotion = "+call+"\n\t"+anchor)
        init = folder / "tr_init.cpp"
        anchor = "void R_Init( void ) {"
        insert(init, anchor, "extern void ST_InitModelMotion();\n"+anchor+"\n\tST_InitModelMotion();")
        if renderer == "rd-rend2":
            insert(header, "#define MAX_G2_BONES  72", "#define MAX_G2_BONES  128")
            anchor = "mod->stMotion = ST_LoadModelMotion("
            insert(source, anchor,
                   "if (R_GetModelByHandle(mdxm->animIndex)->data.gla->numBones > MAX_G2_BONES) {\n"
                   '\t\tCom_Printf(S_COLOR_YELLOW "R_LoadMDXM: skeleton exceeds %d bones for %s\\n", MAX_G2_BONES, mod_name);\n'
                   "\t\treturn qfalse;\n\t}\n\t" + anchor)
            anchor = "for (int bone = 0; bone < (int)bc->mBones.size(); bone++)"
            insert(source, anchor, "const auto *motion = ST_VisualPose(bc,ent,refdef);\n\t\t"+anchor)
            insert(source, "const mdxaBone_t& b = bc->EvalRender(bone);",
                   "const mdxaBone_t& b = ST_DrawBone(bc,motion,bone);")
        else:
            anchor = '#include "vk_local.h"'
            insert(header, anchor, anchor + "\n\nstatic inline bool ST_FitsGpuBonePalette(size_t bones) {\n"
                   "\treturn bones <= ARRAY_LEN(((vkUniformBones_t *)nullptr)->boneMatrices);\n}")
            vbo = folder / "vk_vbo.cpp"
            anchor = "void R_BuildMDXM( model_t *mod, mdxmHeader_t *mdxm )\n{\n"
            insert(vbo, anchor + "\tif ( !vk.vboGhoul2Active )",
                   anchor + "\t// Larger skeletons use the full CPU skinning path, including their motion chains.\n"
                   "\tmod->data.glm->vboModels = nullptr;\n"
                   "\tif (!vk.vboGhoul2Active || !ST_FitsGpuBonePalette(mdxm->numBones) ||\n"
                   "\t    !ST_FitsGpuBonePalette(R_GetModelByHandle(mdxm->animIndex)->data.gla->numBones))")
            insert(source, "if ( !vk.vboGhoul2Active )\n\t\treturn;\n\n\tsurf->vboMesh =",
                   "const auto *models = RS.currentModel->data.glm->vboModels;\n"
                   "\tif (!vk.vboGhoul2Active || !models || !models[lod].vboMeshes) {\n"
                   "\t\tsurf->vboMesh = nullptr;\n\t\treturn;\n\t}\n\n\tsurf->vboMesh =")
            insert(source, "if( !vk.vboGhoul2Active ) {\n#endif\n\t\t//rww - catch surfaces",
                   "if (!vk.vboGhoul2Active || !RS.currentModel->data.glm->vboModels) {\n#endif\n\t\t//rww - catch surfaces")
            insert(source, "// construct a world matrix for this entity\n\tif( !vk.vboGhoul2Active )\n\t\tG2_GenerateWorldMatrix(",
                   "// CPU and GPU skinned models may share an entity.\n\tG2_GenerateWorldMatrix(")
            anchor = "size_t boneSize = PAD(sizeof(mat3x4_t) * bc->mBones.size(),"
            insert(source, anchor, "if (!ST_FitsGpuBonePalette(bc->mBones.size())) {\n"
                   "\t\t\tbc->uboOffset = 0;\n\t\t\tcontinue;\n\t\t}\n\n\t\t" + anchor)
            anchor = "for ( size_t bone = 0, count = bc->mBones.size(); bone < count; ++bone ) {"
            insert(source, anchor, "const auto *motion = ST_VisualPose(bc,ent,refdef);\n\t\t"+anchor)
            insert(source, "const mdxaBone_t &b = bc->EvalRender(bone);",
                   "const mdxaBone_t &b = ST_DrawBone(bc,motion,(int)bone);")
            anchor = "CBoneCache *bones = surf->boneCache;"
            insert(source, anchor, anchor+"\n\tconst auto *motion = ST_VisualPose(bones,backEnd.currentEntity,&backEnd.refdef);")
            for weight in ("0", "1", "k", "iNumWeights - 1"):
                bone = f"piBoneReferences[G2_GetVertBoneIndex(v, {weight})]"
                insert(source, f"bones->EvalRender({bone})", f"ST_DrawBone(bones,motion,{bone})")


if __name__ == "__main__":
    import sys
    apply(Path(sys.argv[1]))
