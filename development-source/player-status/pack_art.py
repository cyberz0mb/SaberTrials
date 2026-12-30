"""Pack the two Blender animations and the supplied Aurebesh letter chart for the client."""
import argparse
from pathlib import Path

from PIL import Image, ImageDraw, ImageEnhance, ImageFilter, ImageOps


def glow(mask, ink, outer, spread):
    halo = Image.new("RGBA", mask.size, outer)
    halo.putalpha(mask.filter(ImageFilter.GaussianBlur(spread)).point(lambda x: min(255, x * 1.9)))
    core = Image.new("RGBA", mask.size, ink)
    core.putalpha(mask)
    return Image.alpha_composite(halo, core)


def holocron(frames, kind):
    tile = 128
    sheet = Image.new("RGBA", (8 * tile, 4 * tile))
    for i in range(32):
        source = Image.open(frames / kind / f"{i:02d}.png").convert("RGBA")
        w, h = source.size
        alpha = source.getchannel("A")
        art = ImageEnhance.Brightness(ImageEnhance.Color(source.convert("RGB")).enhance(1.2)).enhance(1.5)
        art.putalpha(alpha)
        rgb = (20, 174, 255) if kind == "jedi" else (255, 45, 16)
        edge = alpha.filter(ImageFilter.MaxFilter(3))
        underlay = Image.new("RGBA", source.size, rgb)
        underlay.putalpha(edge.filter(ImageFilter.GaussianBlur(3)).point(lambda a: a * .41))
        art = Image.alpha_composite(underlay, art)
        period = 3.0 if kind == "jedi" else 2.8
        t = i * period / 32
        begin, end = (1.04, 2.45) if kind == "jedi" else (1.50, 2.50)
        intensity = max(0, min(1, (t-begin)/.2, (end-t)/.2))
        if intensity:
            mask = Image.new("L", source.size)
            ink = ImageDraw.Draw(mask)
            cx, cy = w * .5, h * (.50 if kind == "jedi" else .58)
            for x in (-5, 5):
                ink.rounded_rectangle((cx+x-2.8,cy-11,cx+x+2.8,cy+11), radius=2,
                                      fill=round(255*intensity))
            art = Image.alpha_composite(art, glow(mask,(255,238,178), (255,155,37),3.5))
        tile_image = art.resize((tile,tile), Image.Resampling.LANCZOS)
        sheet.paste(tile_image, (i%8*tile,i//8*tile))
    return sheet


def aurebesh(chart):
    source = Image.open(chart).convert("L")
    if source.size != (474,423):
        raise ValueError("Expected the supplied 474 by 423 Aurebesh chart")
    sheet = Image.new("RGBA",(512,256))
    for i in range(26):
        row, col = divmod(i,9)
        cx = (23,76,129,181,235,289,342,395,448)[col]
        top, bottom = ((24,52),(78,105),(132,160))[row]
        crop = ImageOps.invert(source.crop((cx-23,top,cx+23,bottom))).point(lambda x: max(0,min(255,(x-65)*1.6)))
        crop = crop.crop(crop.getbbox())
        crop.thumbnail((48,37), Image.Resampling.LANCZOS)
        # Scale short glyphs up while preserving the distinctive angular strokes.
        scale = min(46/crop.width,35/crop.height)
        crop = crop.resize((round(scale*crop.width),round(scale*crop.height)), Image.Resampling.LANCZOS)
        mask = Image.new("L",(64,64))
        mask.paste(crop,((64-crop.width)//2,(64-crop.height)//2))
        sheet.paste(glow(mask,(171,255,126),(39,255,40),3.0),(i%8*64,i//8*64))
    return sheet


def energy():
    size = 128
    sheet = Image.new("RGBA",(size*2,size*2))
    for i in range(4):
        mask=Image.new("L",(size,size))
        draw=ImageDraw.Draw(mask)
        if i<2:
            start=180 if i==0 else 0
            draw.arc((8,13,120,112),start,start+180,fill=220,width=3)
            draw.arc((10,17,118,110),start+12,start+77,fill=110,width=2)
            draw.arc((8,15,119,111),start+86,start+121,fill=240,width=3)
        elif i==2:
            draw.polygon([(64,13),(69,54),(101,64),(70,70),(64,113),(58,70),(26,64),(58,58)],fill=242)
        else:
            draw.polygon([(64,10),(91,63),(64,116),(38,64)],outline=245,width=5)
            draw.line((64,34,64,92),fill=238,width=3)
        sheet.paste(glow(mask,(183,231,255),(23,103,255),4),(i%2*size,i//2*size))
    return sheet


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("frames",type=Path)
    parser.add_argument("chart",type=Path)
    args=parser.parse_args()
    art=Path(__file__).resolve().parent/"art"
    art.mkdir(exist_ok=True)
    for kind in ("jedi","sith"):
        holocron(args.frames,kind).save(art/(kind+".png"),optimize=True)
    aurebesh(args.chart).save(art/"aurebesh.png",optimize=True)
    energy().save(art/"energy.png",optimize=True)
