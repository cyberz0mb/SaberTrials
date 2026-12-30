"""Build a private, evenly lit BSP with a single shadow-casting pillar."""
from pathlib import Path
import struct
import subprocess
from zipfile import ZipFile, ZIP_DEFLATED


def make_court(workspace, compiler, grate=False):
    base=workspace/"base"
    maps, shaders, textures=base/"maps",base/"shaders",base/"textures/stsolar"
    for directory in (maps,shaders,textures): directory.mkdir(parents=True,exist_ok=True)
    surfaces={"stone":(173,170,163),"pillar":(99,114,125)}
    for name,color in surfaces.items():
        header=struct.pack("<BBBHHBHHHHBB",0,0,2,0,0,0,0,0,64,64,24,32)
        data=bytearray()
        for y in range(64):
            for x in range(64):
                data.extend(max(0,c-9*(x<1 or y<1)) for c in reversed(color))
        (textures/(name+".tga")).write_bytes(header+data)
    sky_name="textures/stsolar/skybox"
    for suffix in ("rt","lf","bk","ft","up","dn"):
        (base/(sky_name+"_"+suffix+".tga")).write_bytes(header+bytes((153,113,78))*64*64)
    sky_shader="""textures/stsolar/sky
{
    qer_editorimage textures/stsolar/stone
    surfaceparm sky
    surfaceparm noimpact
    surfaceparm nolightmap
    skyparms textures/stsolar/skybox - -
}
"""
    if grate:
        # A single image controls the shadow silhouette. The three runtime test
        # packages differ only in alpha so their baked lightmaps are identical.
        hdr=struct.pack("<BBBHHBHHHHBB",0,0,2,0,0,0,0,0,64,64,32,40)
        pixels=bytes(v for y in range(64) for x in range(64)
                     for v in (110,110,115,255 if x<18 or y<18 else 0))
        (textures/"grate.tga").write_bytes(hdr+pixels)
        sky_shader+="""
textures/stsolar/grate
{
    qer_editorimage textures/stsolar/grate
    surfaceparm trans
    surfaceparm nonsolid
    cull none
    {
        map textures/stsolar/grate
        alphaFunc GE128
        depthWrite
        rgbGen identity
    }
}
"""
    (shaders/"stsolar.shader").write_text(sky_shader)
    (shaders/"shaderlist.txt").write_text("stsolar\n")
    def box(lo,hi,tex):
        x,y,z=lo; X,Y,Z=hi
        faces=(((X,Y,Z),(X,y,Z),(x,Y,Z)),((X,Y,Z),(x,Y,Z),(X,Y,z)),((X,Y,Z),(X,Y,z),(X,y,Z)),
               ((x,y,z),(X,y,z),(x,Y,z)),((x,y,z),(x,y,Z),(X,y,z)),((x,y,z),(x,Y,z),(x,y,Z)))
        return "{\n"+"".join(" ".join("( %s %s %s )"%p for p in plane)+f" stsolar/{tex} 0 0 0 1 1\n" for plane in faces)+"}\n"
    world="{\n\"classname\" \"worldspawn\"\n\"_ambient\" \"120\"\n\"_minlight\" \"120\"\n"
    for lo,hi,t in [((-540,-540,-24),(540,540,0),"stone"),((-540,-540,384),(540,540,408),"sky"),
        ((-540,-540,0),(-512,540,384),"sky"),((512,-540,0),(540,540,384),"sky"),
        ((-512,-540,0),(512,-512,384),"sky"),((-512,512,0),(512,540,384),"sky"),
        ((-18,-12,0),(18,12,130),"pillar")]:
        world+=box(lo,hi,t)
    if grate:
        world+=box((-192,-150,94),(192,90,95),"grate")
    world+="}\n"
    for classname,pos in (("info_player_deathmatch","0 -265 26"),("info_player_intermission","0 -265 46")):
        world+='{\n"classname" "'+classname+'"\n"origin" "'+pos+'"\n"angle" "90"\n}\n'
    source=maps/"st_sun_court.map"
    source.write_text(world)
    with (workspace/"q3map.log").open("w") as log:
        for stage in (["-meta"],["-vis"],["-light","-samples","2"]):
            subprocess.run([str(compiler),"-game","ja","-fs_basepath",str(workspace),*stage,str(source)],
                           cwd=workspace,stdout=log,stderr=subprocess.STDOUT,check=True)
    if "map leaked" in (workspace/"q3map.log").read_text(errors="replace").lower():
        raise RuntimeError("Private solar fixture leaked")
    package=workspace/"st_sun_court.pk3"
    with ZipFile(package,"w",ZIP_DEFLATED) as pk3:
        for source in [maps/"st_sun_court.bsp",shaders/"stsolar.shader",*textures.glob("*.tga")]:
            pk3.write(source,source.relative_to(base).as_posix())
    return package


if __name__=="__main__":
    import argparse
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("compiler",type=Path)
    p.add_argument("workspace",type=Path)
    p.add_argument("--grate",action="store_true")
    args=p.parse_args()
    print(make_court(args.workspace.resolve(),args.compiler.resolve(),args.grate))
