"""Compile the Saber Trials Ghoul2 palette into all affected Vulkan shader permutations."""
import os
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory


def permutation(name):
    parts = name.strip("_").split("_")
    family = "GHOUL2" if "ghoul2" in parts else "MDV"
    flags = ["USE_VBO_" + family]
    if parts[0] == "refraction":
        return "refraction.tmpl", "vert", flags
    if parts[1:3] == ["fog", "only"]:
        return "fog_vert.tmpl", "vert", flags + ["USE_FOG_" + parts[-1].upper()]
    level = next(p[-1] for p in parts if p in ("tx0", "tx1", "tx2"))
    if level != "0":
        flags.append("USE_TX" + level)
    if "cl" in parts:
        flags.append("USE_CL" + level)
    for label, flag in (("env", "ENV"), ("fog", "FOG"), ("fixed", "FIXED_COLOR"), ("ident1", "CLX_IDENT")):
        if label in parts:
            flags.append("USE_" + flag)
    if parts[0] == "frag" and level == "0":
        flags.append("USE_ATEST")
    return "gen_" + parts[0] + ".tmpl", parts[0], flags


def stage_skinning(renderer, root, compiler=None):
    path = renderer / "tr_ghoul2.cpp"
    before = "PAD(sizeof(mat3x4_t) * bc->mBones.size(), (VkDeviceSize)vk.uniform_alignment)"
    after = "PAD(sizeof(vkUniformBones_t), (VkDeviceSize)vk.uniform_alignment)"
    contents = path.read_text()
    if before in contents:
        path.write_text(contents.replace(before, after), newline="\n")
    elif after not in contents:
        raise ValueError("Unknown Ghoul2 uniform allocation")
    glsl = renderer / "shaders/glsl"
    shared = glsl / "global.h"
    old, new = "MAT3X4( boneMatrices[72] )", "MAT3X4( boneMatrices[128] )"
    source = shared.read_text()
    if source.count(old) + source.count(new) != 1:
        raise ValueError("Unexpected GLSL bone palette declaration")
    shared.write_text(source.replace(old, new), newline="\n")
    compiler = (compiler or os.environ.get("GLSLANG_VALIDATOR") or shutil.which("glslangValidator")
                or shutil.which("glslang") or root / "dist/compat/hdr-tools/glslang.exe")
    with TemporaryDirectory() as scratch:
        output = Path(scratch) / "palette.spv"

        def compile_shader(path, stage, flags):
            subprocess.run([str(compiler), "-V", "--spirv-val", "-S", stage, "-I" + str(glsl),
                            *("-D" + f for f in flags), "-o", str(output), str(path)],
                           check=True, stdout=subprocess.DEVNULL)
            return output.read_bytes()

        generated = renderer / "shaders/spirv/shader_data.c"
        pattern = r"const unsigned char (\w+)\[\d+\] = \{([^}]*)\};"
        affected = set()

        def replace(match):
            name, body = match.groups()
            # Rebuild every program that declares the shared uniform, including MDV fragments.
            if b"boneMatrices" not in bytes.fromhex(body.replace("0x", "").replace(",", "")):
                return match[0]
            if not ({"mdv", "ghoul2"} & set(name.split("_"))):
                raise ValueError(f"Unknown skinning permutation {name}")
            template, stage, flags = permutation(name)
            data = compile_shader(glsl / template, stage, flags)
            affected.add(name)
            rows = [", ".join("0x%02X" % b for b in data[i:i+16]) for i in range(0, len(data), 16)]
            return f"const unsigned char {name}[{len(data)}] = {{\n" + ",\n".join(rows) + "\n};"

        result = re.sub(pattern, replace, generated.read_text())
        if not {"vert_ghoul2_tx0", "vert_fog_only_ghoul2_linear", "refraction_ghoul2_"} <= affected:
            raise ValueError("Incomplete Ghoul2 shader permutations")
        generated.write_text(result, newline="\n")
        data = compile_shader(root / "development-source/vulkan/st_fixture_receiver.vert", "vert",
                              ["ST_MODEL", "USE_VBO_GHOUL2"])
        fixture = renderer / "st_fixture_programs.inc"
        rows = [",".join(map(str, data[i:i+24])) for i in range(0, len(data), 24)]
        source, count = re.subn(r"(st_fixture_skinned_vert\[\]\s*=\s*\{)[^}]+",
                                lambda m: m[1] + "\n" + ",\n".join(rows) + "\n", fixture.read_text())
        if count != 1:
            raise ValueError("Missing skinned fixture shader")
        fixture.write_text(source, newline="\n")
        print(f"Validated {len(affected)} model shader permutations and the skinned fixture receiver.")
