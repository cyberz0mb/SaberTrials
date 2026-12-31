"""Add motion blur (r_motionBlur) to the extracted Saber Trials Windows source.

  python motion_blur.py <Source folder>   apply to its renderer, engine and ui overlays
  python motion_blur.py --compile         rebuild st_motion_blur_program.inc (needs glslangValidator)

The project's own renderer build calls stage() instead. Its Setup sources already have the
switch, so the first command is only for an older source kit.

The method and shaders come from DevoJK by Devoted (GPL-2.0), see st_motion_blur.inc.
"""
import hashlib
import json
import shutil
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
SHADERS = HERE / "shaders"
PROGRAM = HERE / "st_motion_blur_program.inc"
STAGES = [("Depth", "depth", []), ("DepthMS", "depth", ["-DUSE_MSAA"]), ("Velocity", "velocity", []),
          ("Tile", "tile", []), ("Neighbor", "neighbor", []), ("Gather", "gather", []), ("Copy", "copy", [])]

RENDERER = "overlays/renderer/codemp/rd-vulkan/"
EDITS = [
    (RENDERER + "vk_dynamic_glow.cpp", '\nqboolean vk_begin_dglow_blur( void )', '\n#include "st_motion_blur.inc"\n\nqboolean vk_begin_dglow_blur( void )'),
    (RENDERER + "vk_local.h", "qboolean	vk_begin_dglow_blur( void );",
     "qboolean	vk_begin_dglow_blur( void );\n\n// motion blur (st_motion_blur.inc)\nvoid		ST_MotionBlurRegister( void );\nvoid		ST_MotionBlur( void );\nvoid		ST_MotionBlurShutdown( void );\nVkImageUsageFlags ST_MotionBlurDepthUsage( VkSampleCountFlagBits samples );"),
    (RENDERER + "vk_attachments.cpp", "		desc.usage |= VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT;\n	}",
     "		desc.usage |= VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT;\n	}\n	else {\n		desc.usage |= ST_MotionBlurDepthUsage( samples );\n	}"),
    (RENDERER + "vk_attachments.cpp", "void vk_destroy_attachments( void )\n{\n    uint32_t i;\n", "void vk_destroy_attachments( void )\n{\n    uint32_t i;\n\n    ST_MotionBlurShutdown();\n"),
    (RENDERER + "tr_backend.cpp", "	//TODO Maybe check for rdf_noworld stuff but q3mme has full 3d ui\n	backEnd.doneSurfaces = qtrue; // for bloom",
     "	ST_MotionBlur();\n\n	//TODO Maybe check for rdf_noworld stuff but q3mme has full 3d ui\n	backEnd.doneSurfaces = qtrue; // for bloom"),
    (RENDERER + "tr_init.cpp", "    ri.Cvar_CheckRange(r_bloom, 0, 1, qtrue);", "    ri.Cvar_CheckRange(r_bloom, 0, 1, qtrue);\n    ST_MotionBlurRegister();"),
    # Setup: one switch on the Display page. Turning it on also turns on the offscreen
    # rendering it needs. New catalog rows go last, so saved profiles keep their control ids.
    *[(f"overlays/{role}/codemp/ui/st_setup_catalog.h", "\n};\nstatic const int SS_COUNT",
       '\n {"r_motionBlur","Motion blur","Display","Blurs fast movement in the 3D view. The HUD stays sharp.","0=Off|1=On","0",0,1,0,7,CVAR_ARCHIVE,0,1},\n};\nstatic const int SS_COUNT')
      for role in ("ui", "engine")],
    ("overlays/engine/codemp/client/cl_st_section_policy.inc",
     "    } else if (SS_VulkanDraft() && !Q_stricmp(name,\"r_ext_texture_filter_anisotropic\") && atoi(value)>0) {",
     "    } else if (SS_VulkanDraft() && !Q_stricmp(name,\"r_motionBlur\") && atoi(value)>0) {\n"
     "        if (SS_Get(\"r_fbo\")==\"0\") ssDraft.value.vars[\"r_fbo\"]=\"1\"; // motion blur works on the offscreen picture\n"
     "    } else if (SS_VulkanDraft() && !Q_stricmp(name,\"r_ext_texture_filter_anisotropic\") && atoi(value)>0) {"),
    ("CREDITS.txt", "\nCombat HUDs and cosmetics\n",
     "\nMotion blur\n-----------\nDevoted (DevoJK Team) created the Vulkan motion blur in DevoJK. Its shaders and\nmodel tracking are used here under the GPL-2.0. Saber Trials adapted them to its\nrenderer. The method is from \"A Reconstruction Filter for Plausible Motion Blur\"\nby McGuire, Hennessy, Bukowski and Osman (2012).\nhttps://github.com/DevoAG/DevoJK\n\nCombat HUDs and cosmetics\n"),
]


def compile_shaders():
    out = ["// Generated from shaders/*.frag by motion_blur.py --compile. Do not edit."]
    with tempfile.TemporaryDirectory() as tmp:
        for name, source, flags in STAGES:
            spv = Path(tmp) / f"{name}.spv"
            subprocess.run(["glslangValidator", "-S", "frag", "-V", f"-I{SHADERS}", *flags, "-o", spv,
                            SHADERS / f"st_motion_blur_{source}.frag"], check=True, stdout=subprocess.DEVNULL)
            data = spv.read_bytes()
            words = [f"0x{int.from_bytes(data[i:i + 4], 'little'):08x}," for i in range(0, len(data), 4)]
            out.append(f"static const uint32_t stMotionBlur{name}Code[] = {{")
            out.extend("".join(words[i:i + 8]) for i in range(0, len(words), 8))
            out.append("};")
    PROGRAM.write_text("\n".join(out) + "\n", newline="\n")


def stage(folder):
    """Add motion blur to a prepared rd-vulkan folder. Running it again changes nothing."""
    folder = Path(folder)
    changed = {}
    for name, old, new in EDITS:
        if not name.startswith(RENDERER):
            continue
        path = folder / name[len(RENDERER):]
        text = changed.get(path) or path.read_bytes().decode("latin-1").replace("\r\n", "\n")
        if new in text:
            continue
        if text.count(old) != 1:
            raise ValueError(f"Missing motion blur insertion point in {path.name}")
        changed[path] = text.replace(old, new)
    for path, text in changed.items():
        path.write_bytes(text.encode("latin-1"))
    (folder / "shaders/glsl").mkdir(parents=True, exist_ok=True)
    for path in (HERE / "st_motion_blur.inc", PROGRAM):
        shutil.copyfile(path, folder / path.name)
    for path in SHADERS.iterdir():
        shutil.copyfile(path, folder / "shaders/glsl" / path.name)


def apply(root):
    root = Path(root)
    changed = {}
    for name, old, new in EDITS:
        path = root / name
        text = changed.get(path) or path.read_bytes().decode("latin-1")
        # Some files use CRLF, some LF, some both: match either and keep what is there.
        pattern = r"\r?\n".join(re.escape(line) for line in old.split("\n"))
        found = list(re.finditer(pattern, text))
        if len(found) != 1:
            raise SystemExit(f"{name}: expected one place to edit, found {len(found)}. Nothing was changed.")
        if new in text.replace("\r\n", "\n"):
            raise SystemExit(f"{name}: motion blur is already applied. Nothing was changed.")
        start, end = found[0].span()
        eol = "\r\n" if text.find("\r\n", start) == text.find("\n", start) - 1 else "\n"
        changed[path] = text[:start] + new.replace("\n", eol) + text[end:]
    changed = {path: text.encode("latin-1") for path, text in changed.items()}
    renderer = root / RENDERER
    for path in (HERE / "st_motion_blur.inc", PROGRAM):
        changed[renderer / path.name] = path.read_bytes()
    for path in SHADERS.iterdir():
        changed[renderer / "shaders/glsl" / path.name] = path.read_bytes()

    listing = root / "overlays.json"
    overlays = json.loads(listing.read_text())
    for path, data in changed.items():
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        parts = path.relative_to(root).as_posix().split("/", 2)
        if parts[0] == "overlays":
            overlays[parts[1]][parts[2]] = hashlib.sha256(data).hexdigest()
    listing.write_text(json.dumps(overlays, indent=2) + "\n")
    print(f"Motion blur added to {root} ({len(changed)} files)")


if __name__ == "__main__":
    if sys.argv[1:] == ["--compile"]:
        compile_shaders()
    elif len(sys.argv) == 2:
        apply(sys.argv[1])
    else:
        raise SystemExit(__doc__)
