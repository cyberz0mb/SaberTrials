"""Build the small country and original player-mark atlases from flag-icons 7.5.0."""
import argparse
import io
import json
from pathlib import Path
import tarfile

from PIL import Image
import pycountry
import resvg_py

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "assets/runtime-packages/community"
INK = 'fill="none" stroke="#ddf9ff" stroke-width="4" stroke-linecap="round" stroke-linejoin="round"'
MARKS = [
    ('jedi', '<path d="M32 6v39m-4-29 4-11 4 11M11 24q-4 23 19 30Q17 43 17 32m36-8q4 23-19 30 13-11 13-22"/>'),
    ('sith', '<path d="m32 6 7 15 15-6-8 16 9 17-18-6-5 15-5-15-18 6 9-17-8-16 15 6z"/><path d="m32 22 7 10-7 10-7-10z"/>'),
    ('droid', '<path d="M14 31a18 18 0 0 1 36 0zM16 32v17h32V32M11 39v13m42-13v13M25 40h14"/><circle cx="33" cy="23" r="3"/>'),
    ('holocron', '<path d="m32 7 25 43-25 7L7 50zM32 7v50M7 50l25-12 25 12M21 30l11 8 11-8"/>'),
    ('visor', '<path d="m12 35 4-17 16-7 16 7 4 17-9 17-8-7V32l13-5-16 3-16-3 13 5v13l-8 7z"/>'),
    ('starfighter', '<path d="m32 6 4 24 20 16-19-6-5 16-5-16-19 6 20-16zM12 16l1 16m38-16-1 16"/>'),
    ('single', '<path stroke="#70dcff" d="M22 41 47 10"/><path d="m12 54 10-12m-4-3 8 6"/>'),
    ('dual', '<path stroke="#87dfff" d="m18 40 24-29m3 29L22 11"/><path d="m10 51 8-10m35 10-8-10"/>'),
    ('staff', '<path stroke="#ffc05d" d="m9 53 19-19m9-9L55 7"/><path d="m25 37 14-14"/>'),
]

def raster(svg, width, height):
    return Image.open(io.BytesIO(resvg_py.svg_to_bytes(svg_string=svg, width=width, height=height))).convert("RGBA")

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("flags", type=Path, help="npm flag-icons-7.5.0.tgz")
    args = ap.parse_args()
    directory = OUT / "gfx/st_identity"
    directory.mkdir(parents=True, exist_ok=True)
    countries = sorted(pycountry.countries, key=lambda c: c.alpha_2)
    names = {"TR":"Türkiye","TW":"Taiwan","US":"United States","GB":"United Kingdom","KR":"South Korea",
             "KP":"North Korea","RU":"Russia","VN":"Vietnam","BO":"Bolivia","IR":"Iran","VE":"Venezuela",
             "TZ":"Tanzania","MD":"Moldova","CD":"DR Congo","CG":"Republic of the Congo","PS":"Palestine"}
    atlas = Image.new("RGBA", (1024, 1024))
    with tarfile.open(args.flags) as tg:
        license_path = next(p for p in tg.getnames() if p.lower().endswith('/license'))
        credits = OUT / "licenses/flag-icons.txt"
        credits.parent.mkdir(parents=True, exist_ok=True)
        credits.write_bytes(tg.extractfile(license_path).read())
        for i,c in enumerate(countries):
            svg=tg.extractfile(f"package/flags/4x3/{c.alpha_2.lower()}.svg").read().decode()
            atlas.paste(raster(svg,56,42),((i%16)*64+4,(i//16)*64+11))
    atlas.save(directory / "flags.png", optimize=True)
    header = ["/* ISO 3166-1 order also indexes the flag atlas. */",
              "static const struct { const char *code,*name; } stRegions[] = {"]
    for c in countries:
        name = names.get(c.alpha_2,getattr(c,"common_name",c.name))
        header.append('    {"'+c.alpha_2+'",'+json.dumps(name, ensure_ascii=True)+'},')
    header.extend(["};", "static int STRegionIndex(const char *code) {",
                   "    unsigned i; for(i=0;i<sizeof(stRegions)/sizeof(stRegions[0]);++i)",
                   "        if(!strcmp(code,stRegions[i].code)) return (int)i;",
                   "    return -1;", "}"])
    Path(__file__).with_name("regions.h").write_text("\n".join(header)+"\n",encoding="ascii")
    masks=["/* Generated from the same art as the profile emblem picker. */","static const unsigned char stMarkMask[6][1024]={"]
    for index,(name,drawing) in enumerate(MARKS):
        svg=f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="64" height="64"><g {INK}>{drawing}</g></svg>'
        raster(svg,128,128).save(directory / f"{name}.tga")
        if index < 6:
            alpha=raster(svg,32,32).getchannel("A").tobytes()
            masks.append("{")
            for i in range(0,len(alpha),32):masks.append(",".join(map(str,alpha[i:i+32]))+",")
            masks.append("},")
    masks.append("};")
    Path(__file__).with_name("identity_marks.h").write_text("\n".join(masks)+"\n",encoding="ascii")

if __name__=="__main__":
    main()
