"""Add soft smoke and fire (r_softSprites) and lit smoke (r_smokeLight) to the Vulkan renderer.

  python soft_effects.py <Source folder>             apply to an extracted Windows source kit
  python soft_effects.py --compile <rd-vulkan folder>  rebuild st_soft_effects_program.inc from
                                                     that renderer's shader templates

The project's own renderer build calls stage() instead. Motion blur has to be there first:
this module uses its helpers. The ideas come from DevoJK by Devoted (GPL-2.0), see
st_soft_effects.inc.
"""
import hashlib
import json
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
MOTION_BLUR = HERE.parent / "motion-blur/st_motion_blur.inc"
PROGRAM = HERE / "st_soft_effects_program.inc"
FILES = [HERE / "st_soft_effects.inc", PROGRAM, MOTION_BLUR]
RENDERER = "overlays/renderer/codemp/rd-vulkan/"

# in the order of Soft_Shader(); those with one texture can test its alpha too
SHADERS = [["-DUSE_CLX_IDENT"], ["-DUSE_FIXED_COLOR"], [],
           ["-DUSE_TX1", "-DUSE_CLX_IDENT"], ["-DUSE_TX1", "-DUSE_FIXED_COLOR"], ["-DUSE_TX1"], ["-DUSE_TX1", "-DUSE_CL1"]]

EDITS = [
    ("shaders/glsl/gen_vert.tmpl", "layout(location = 0) in vec3 in_position;",
     "#ifdef USE_SOFT\n// soft sprites (st_soft_effects.inc): the fourth number is how far the fade reaches\n"
     "layout(location = 0) in vec4 in_soft_position;\n#define in_position in_soft_position.xyz\n"
     "layout(location = 9) out float soft_fade;\n#else\nlayout(location = 0) in vec3 in_position;\n#endif"),
    ("shaders/glsl/gen_vert.tmpl", "	gl_Position = mvp * vec4(position, 1.0);",
     "	gl_Position = mvp * vec4(position, 1.0);\n#ifdef USE_SOFT\n	soft_fade = in_soft_position.w;\n#endif"),
    ("shaders/glsl/gen_frag.tmpl", "#define SHADER_FRAG\n",
     "#ifdef USE_SOFT\n// soft sprites (st_soft_effects.inc)\n"
     "layout(set = VK_DESC_TEXTURE2, binding = 0) uniform sampler2D scene_distance;\n"
     "layout(location = 9) in float soft_fade;\nlayout (constant_id = 4) const int soft_blend = 0;\n\n"
     "vec4 softEdges( in vec4 color ) {\n"
     "	if ( soft_fade <= 0.0 )\n		return color;\n"
     "	float own = 1.0 / gl_FragCoord.w;\n"
     "	float scene = texelFetch( scene_distance, ivec2(gl_FragCoord.xy), 0 ).r;	// 0 = sky\n"
     "	float k = scene > 0.0 ? smoothstep( 0.0, soft_fade, scene - own ) : 1.0;\n"
     "	k *= clamp( (own - 6.0) / min(32.0, soft_fade * 2.0), 0.0, 1.0 );	// and on reaching the eye\n"
     "	if ( soft_blend == 1 )\n		color.rgb *= k;\n"
     "	else if ( soft_blend == 2 )\n		color.a *= k;\n"
     "	else if ( soft_blend == 3 )\n		color *= k;\n"
     "	else if ( soft_blend == 4 )\n		color = mix( vec4(1.0), color, k );\n"
     "	else\n		color = mix( vec4(0.5), color, k );\n"
     "	return color;\n}\n#endif\n\n#define SHADER_FRAG\n"),
    ("shaders/glsl/gen_frag.tmpl", "	out_color = base;",
     "#ifdef USE_SOFT\n	base = softEdges( base );\n#endif\n	out_color = base;"),
    ("vk_local.h", "	uint32_t				surface_sprite_flags;\n\n	int line_width;",
     "	uint32_t				surface_sprite_flags;\n	int						soft;	// how a soft sprite fades (st_soft_effects.inc)\n\n	int line_width;"),
    ("vk_local.h", "VkImageUsageFlags ST_MotionBlurDepthUsage( VkSampleCountFlagBits samples );",
     "VkImageUsageFlags ST_MotionBlurDepthUsage( VkSampleCountFlagBits samples );\n\n// soft and lit effects (st_soft_effects.inc)\n"
     "void		ST_SoftEffectsRegister( void );\nvoid		ST_SoftEffectsShutdown( void );\nvoid		ST_SoftBeginView( void );\n"
     "void		ST_SoftEffect( const vec3_t left, const vec3_t up, qboolean flat );\nuint32_t	ST_SoftPipeline( uint32_t pipeline );\n"
     "void		ST_SoftShaders( const Vk_Pipeline_Def *def, VkShaderModule **vs, VkShaderModule **fs );"),
    ("vk_dynamic_glow.cpp", '#include "st_motion_blur.inc"\n', '#include "st_motion_blur.inc"\n#include "st_soft_effects.inc"\n'),
    ("vk_attachments.cpp", "    ST_MotionBlurShutdown();\n", "    ST_SoftEffectsShutdown();\n    ST_MotionBlurShutdown();\n"),
    ("tr_init.cpp", "    ST_MotionBlurRegister();\n", "    ST_MotionBlurRegister();\n    ST_SoftEffectsRegister();\n"),
    ("vk_pipelines.cpp", "    // abs lighting\n    switch ( def->shader_type ) {",
     "    if ( def->soft )\n        frag_spec_data.color_mode = def->soft; // soft_blend in gen_frag.tmpl\n\n    // abs lighting\n    switch ( def->shader_type ) {"),
    ("vk_pipelines.cpp", "    set_shader_stage_desc( shader_stages + 0, VK_SHADER_STAGE_VERTEX_BIT, *vs_module, \"main\" );",
     "    if ( def->soft )\n        ST_SoftShaders( def, &vs_module, &fs_module );\n\n    set_shader_stage_desc( shader_stages + 0, VK_SHADER_STAGE_VERTEX_BIT, *vs_module, \"main\" );"),
    ("vk_shade_geometry.cpp", "		vk_bind_pipeline( pipeline );\n		vk_bind_geometry( tess_flags );\n		vk_draw_geometry( tess.depthRange, qtrue );\n\n		if ( pStage->depthFragment ) {",
     "		pipeline = ST_SoftPipeline( pipeline );\n		vk_bind_pipeline( pipeline );\n		vk_bind_geometry( tess_flags );\n		vk_draw_geometry( tess.depthRange, qtrue );\n\n		if ( pStage->depthFragment ) {"),
    ("tr_local.h", "	int				numIndexes;\n	int				numVertexes;\n\n	glIndex_t	minIndex;",
     "	int				numIndexes;\n	int				numVertexes;\n	int				stSoftVerts;	// how many of them are soft sprites (st_soft_effects.inc)\n\n	glIndex_t	minIndex;"),
    ("tr_shade.cpp", "	tess.numVertexes = 0;\n	tess.multiDrawPrimitives = 0;", "	tess.numVertexes = 0;\n	tess.stSoftVerts = 0;\n	tess.multiDrawPrimitives = 0;"),
    ("tr_backend.cpp", "	backEnd.hasRefractionSurfaces = qfalse;\n\n#ifdef USE_VBO\n	VBO_UnBind();\n#endif\n\n	RB_UpdateUniformConstants(",
     "	backEnd.hasRefractionSurfaces = qfalse;\n\n	ST_SoftBeginView();\n\n#ifdef USE_VBO\n	VBO_UnBind();\n#endif\n\n	RB_UpdateUniformConstants("),
    ("tr_surface.cpp", "	RB_AddQuadStamp( backEnd.currentEntity->e.origin, left, up, backEnd.currentEntity->e.shaderRGBA );\n}\n\n/*\n=======================\nRB_SurfaceOrientedQuad",
     "	RB_AddQuadStamp( backEnd.currentEntity->e.origin, left, up, backEnd.currentEntity->e.shaderRGBA );\n	ST_SoftEffect( left, up, qfalse );\n}\n\n/*\n=======================\nRB_SurfaceOrientedQuad"),
    ("tr_surface.cpp", "	RB_AddQuadStamp( backEnd.currentEntity->e.origin, left, up, backEnd.currentEntity->e.shaderRGBA );\n}\n\n/*\n=============\nRB_SurfacePolychain",
     "	RB_AddQuadStamp( backEnd.currentEntity->e.origin, left, up, backEnd.currentEntity->e.shaderRGBA );\n	ST_SoftEffect( left, up, qtrue );\n}\n\n/*\n=============\nRB_SurfacePolychain"),
]

CREDITS = ("CREDITS.txt", "\nCombat HUDs and cosmetics\n",
           "\nSoft smoke and fire\n-------------------\nDevoted (DevoJK Team) created DevoJK's soft effect sprites and lit smoke, which\n"
           "these follow. The smoke lighting is adapted from DevoJK's code under the GPL-2.0.\n"
           "https://github.com/DevoAG/DevoJK\n\nCombat HUDs and cosmetics\n")


# the same row as in setup/world_settings.inc, after which the kit's menus get this feature's
SETUP_AFTER = '"r_motionBlur"'
SETUP_ROWS = ("r_softSprites", "r_smokeLight")
POLICY = ("overlays/engine/codemp/client/cl_st_section_policy.inc",
          '"r_bloom_intensity","r_bloom_threshold"}) && SS_Get("r_fbo")=="0")',
          '"r_bloom_intensity","r_bloom_threshold","r_softSprites"}) && SS_Get("r_fbo")=="0")')


def setup_rows(root, after, names):
    """The Setup catalogs of a source kit, with this project's rows for some settings."""
    source = (HERE.parent / "setup/world_settings.inc").read_text().splitlines()
    rows = [next(row for row in source if f'"{name}"' in row) for name in names]
    changed = {}
    for part in ("engine", "ui"):
        path = root / f"overlays/{part}/codemp/ui/st_setup_catalog.h"
        text = path.read_bytes().decode("latin-1")
        line = next(line for line in text.splitlines() if after in line)
        changed[path] = replace(text, line, "\n".join([line, *rows]), path.name).encode("latin-1")
    return changed


def replace(text, old, new, name):
    """Make one edit, whatever line ends the file uses there."""
    pattern = r"\r?\n".join(re.escape(line) for line in old.split("\n"))
    found = list(re.finditer(pattern, text))
    if len(found) != 1:
        raise ValueError(f"{name}: expected one place to edit, found {len(found)}")
    start, end = found[0].span()
    newline = text.find("\n", start)
    eol = "\r\n" if newline > 0 and text[newline - 1] == "\r" else "\n"
    return text[:start] + new.replace("\n", eol) + text[end:]


def edited(folder, edits=None, marker="st_soft_effects.inc"):
    """The renderer's files with this feature, or nothing if they already have it."""
    if f'#include "{marker}"' in (folder / "vk_dynamic_glow.cpp").read_bytes().decode("latin-1"):
        return {}
    known = {p.name.lower(): p for p in folder.iterdir()}
    changed = {}
    for name, old, new in edits or EDITS:
        path = folder / name if "/" in name else known[name.lower()]
        text = changed.get(path) or path.read_bytes().decode("latin-1")
        changed[path] = replace(text, old, new, name)
    return {path: text.encode("latin-1") for path, text in changed.items()}


def stage(folder):
    """Add the effects to a prepared rd-vulkan folder. Running it again changes nothing."""
    folder = Path(folder)
    for path, data in edited(folder).items():
        path.write_bytes(data)
    for path in FILES:
        shutil.copyfile(path, folder / path.name)
    shutil.copyfile(HERE / "shaders/st_soft_depth.frag", folder / "shaders/glsl/st_soft_depth.frag")


def apply(root):
    root = Path(root)
    renderer = root / RENDERER
    changed = edited(renderer)
    if not changed:
        raise SystemExit("The soft effects are already there. Nothing was changed.")
    credits = root / CREDITS[0]
    changed[credits] = replace(credits.read_bytes().decode("latin-1"), *CREDITS[1:], CREDITS[0]).encode("latin-1")
    changed.update(setup_rows(root, SETUP_AFTER, SETUP_ROWS))
    policy = root / POLICY[0]
    changed[policy] = replace(policy.read_bytes().decode("latin-1"), *POLICY[1:], POLICY[0]).encode("latin-1")
    for path in FILES:
        changed[renderer / path.name] = path.read_bytes()
    changed[renderer / "shaders/glsl/st_soft_depth.frag"] = (HERE / "shaders/st_soft_depth.frag").read_bytes()
    changed.update(kit_sources(root, "motion-blur", "soft-effects"))
    save(root, changed)
    print(f"Soft smoke and fire added to {root} ({len(changed)} files)")


def kit_sources(root, *features):
    """A source kit also carries the files that its renderer was prepared with."""
    project = HERE.parents[1]
    names = [p for f in features for p in sorted((project / "development-source" / f).rglob("*"))
             if p.is_file() and "__pycache__" not in p.parts]
    names.append(project / "tools/renderer_fixture_vulkan.py")
    return {root / "integration" / p.relative_to(project): p.read_bytes() for p in names}


def save(root, changed):
    """Write the files of a source kit, and their hashes in its list."""
    listing = root / "overlays.json"
    overlays = json.loads(listing.read_text())
    for path, data in changed.items():
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        parts = path.relative_to(root).as_posix().split("/", 2)
        if parts[0] == "overlays":
            overlays[parts[1]][parts[2]] = hashlib.sha256(data).hexdigest()
    listing.write_text(json.dumps(overlays, indent=2) + "\n")


def compile_shaders(folder):
    folder = Path(folder)
    out = ["// Generated from the renderer's gen_vert.tmpl and gen_frag.tmpl and from shaders/st_soft_depth.frag",
           "// by soft_effects.py --compile. Do not edit.",
           "typedef struct { const uint32_t *words; size_t size; } STSoftCode;"]
    with tempfile.TemporaryDirectory() as tmp:
        glsl = Path(tmp) / "glsl"
        shutil.copytree(folder / "shaders/glsl", glsl)
        for name, old, new in EDITS:
            path = Path(tmp) / name.removeprefix("shaders/")
            if name.startswith("shaders/") and new not in path.read_bytes().decode("latin-1").replace("\r\n", "\n"):
                path.write_bytes(replace(path.read_bytes().decode("latin-1"), old, new, name).encode("latin-1"))

        def add(name, kind, source, flags):
            spv = Path(tmp) / "out.spv"
            subprocess.run(["glslangValidator", "-S", kind, "-V", *flags, "-o", spv, source], check=True, stdout=subprocess.DEVNULL)
            data = spv.read_bytes()
            words = [f"0x{int.from_bytes(data[i:i + 4], 'little'):08x}," for i in range(0, len(data), 4)]
            out.append(f"static const uint32_t {name}[] = {{")
            out.extend("".join(words[i:i + 8]) for i in range(0, len(words), 8))
            out.append("};")

        add("stSoftDepthCode", "frag", HERE / "shaders/st_soft_depth.frag", [])
        add("stSoftDepthMSCode", "frag", HERE / "shaders/st_soft_depth.frag", ["-DUSE_MSAA"])
        for stage_name, kind in (("Vertex", "vert"), ("Fragment", "frag")):
            table = []
            for i, flags in enumerate(SHADERS):
                names = []
                for fog in (0, 1):
                    name = f"stSoft{stage_name}{i}{'Fog' if fog else ''}"
                    add(name, kind, glsl / f"gen_{kind}.tmpl",
                        ["-DUSE_SOFT", *flags, *(["-DUSE_ATEST"] if kind == "frag" and i < 3 else []), *(["-DUSE_FOG"] if fog else [])])
                    names.append(f"{{ {name}, sizeof( {name} ) }}")
                table.append("	{ " + ", ".join(names) + " },")
            out += [f"static const STSoftCode stSoft{stage_name}[][2] = {{", *table, "};"]
    PROGRAM.write_text("\n".join(out) + "\n", newline="\n")


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--compile":
        compile_shaders(sys.argv[2])
    elif len(sys.argv) == 2 and not sys.argv[1].startswith("-"):
        apply(sys.argv[1])
    else:
        raise SystemExit(__doc__)
