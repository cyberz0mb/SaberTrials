"""Stage the ray tracer into the native Vulkan build."""
from pathlib import Path
import shutil
import struct
import subprocess

SOURCE=Path(__file__).resolve().parents[1]/"development-source/vulkan"


def stage(folder,compiler=None):
    folder=Path(folder)
    for name in ("st_ray_scene.h","st_ray_gpu.inc","st_ray_bounce.inc","st_ray_device.inc"):
        if not (folder/name).is_file() or (SOURCE/name).read_bytes()!=(folder/name).read_bytes():
            shutil.copyfile(SOURCE/name,folder/name)
    binary=SOURCE/"st_ray_query.spv"
    if compiler:
        subprocess.run([str(compiler),"-V","--target-env","vulkan1.2","--spirv-val","-o",str(binary),
                        str(SOURCE/"st_ray_query.comp")],check=True)
    data=binary.read_bytes()
    if len(data)%4 or data[:4]!=bytes.fromhex("03022307"):
        raise ValueError("Invalid ray-query compute program")
    words=struct.unpack(f"<{len(data)//4}I",data)
    rows=[",".join(f"0x{v:08x}" for v in words[i:i+8]) for i in range(0,len(words),8)]
    generated="static const uint32_t stRayQueryCode[] = {\n"+",\n".join(rows)+"\n};\n"
    dest=folder/"st_ray_query_program.inc"
    if not dest.is_file() or dest.read_text()!=generated:
        dest.write_text(generated,newline="\n")

    def edit(filename,old,new):
        path=folder/filename
        text=path.read_text()
        if new in text:
            return
        if text.count(old)!=1:
            raise ValueError(f"Unexpected {filename} around {old}")
        path.write_text(text.replace(old,new),newline="\n")

    edit("vk_instance.cpp",'#include "rd-common/tr_public.h"',
         '#include "rd-common/tr_public.h"\n#include "st_ray_device.inc"')
    edit("vk_instance.cpp","flags = 0;\n    count = 0;",
         "appInfo.apiVersion=ST_InstanceAPI(appInfo.apiVersion);\n    flags = 0;\n    count = 0;")
    edit("vk_instance.cpp","result = qvkCreateDevice(physical_device, &device_desc, NULL, &vk.device);",
         "result = ST_CreateRayDevice(physical_device,device_desc,&vk.device);")
    # Each texture's average color, taken while its pixels are in memory.
    edit("tr_local.h","struct image_s *stDaylightFace;","struct image_s *stDaylightFace;\n    float stDiffuse[3];")
    edit("vk_image.cpp",'#include "tr_local.h"','#include "tr_local.h"\n#include "st_ray_scene.h"')
    edit("vk_image.cpp","        if (tr.mapLoading && r_mapGreyScale->value > 0) {",
         "        vec3_t diffuse;\n        stRay::averageDiffuse(pic, width, height, diffuse);\n\n"
         "        if (tr.mapLoading && r_mapGreyScale->value > 0) {")
    edit("vk_image.cpp","    image->stDaylightFace = daylightFace;",
         "    image->stDaylightFace = daylightFace;\n    VectorCopy(diffuse, image->stDiffuse);")
    edit("vk_init.cpp","qvkDestroyDevice(vk.device, NULL);",
         "extern void R_STResetRayDevice();\n        R_STResetRayDevice();\n        qvkDestroyDevice(vk.device, NULL);")
