"""Render an indexed proof of every supplied SVG and TrueType face for local review."""
import argparse
import hashlib
import json
from pathlib import Path
import re
from textwrap import wrap
from xml.etree import ElementTree as ET

from PIL import Image, ImageDraw, ImageFont, ImageOps

from emblem_raster import ink_mask, normalize, render_vector, vector_view, white_rgba


def natural_name(path):
    return [int(part) if part.isdigit() else part.casefold()
            for part in re.split(r"(\d+)", path.name)]


def image_fit(image, size):
    return ImageOps.contain(image, size, Image.Resampling.LANCZOS)


def review_art(source, out):
    paths = sorted(source.glob("*.svg"), key=natural_name)
    names = ImageFont.load_default(size=13)
    cell_w, cell_h, cols, rows = 170, 147, 6, 4
    records = {}
    for i, path in enumerate(paths):
        index = i % (rows * cols)
        if not index:
            sheet = Image.new("RGB", (cols * cell_w, rows * cell_h), "#111820")
            draw = ImageDraw.Draw(sheet)
        x, y = (index % cols)*cell_w, (index // cols)*cell_h
        root = ET.parse(path).getroot()
        original = render_vector(root, vector_view(root), 650)
        base_mask = ink_mask(original)
        bounds = base_mask.point(lambda p: 255 if p >= 24 else 0).getbbox()
        if not bounds:
            raise ValueError(f"No visible ink in {path.name}")
        original = image_fit(original.crop(bounds), (105, 90))
        source_tile = Image.new("RGB", (108, 95), "#d5d5d3")
        source_tile.paste(original, ((108-original.width)//2, (95-original.height)//2), original)
        sheet.paste(source_tile, (x+4, y+4))
        mask = normalize(root)
        for side, y0 in [(46, 5), (22, 54), (12, 80)]:
            small = white_rgba(mask.resize((side, side), Image.Resampling.LANCZOS))
            sheet.paste(small, (x+113+(52-side)//2, y+y0), small)
        label = f"{i+1:03}  {path.stem}"
        for j, part in enumerate(wrap(label, width=22, break_long_words=True)[:3]):
            draw.text((x+4, y+100+14*j), part, font=names, fill="#e8ecf1")
        draw.line((x, y+cell_h-1, x+cell_w, y+cell_h-1), fill="#344454")
        if index == cols*rows-1 or i == len(paths)-1:
            sheet.save(out / f"sources-{i//(cols*rows)+1:02}.png", optimize=True)
        records[path.name] = {"index": i+1, "source_sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
                              "normalized_sha256": hashlib.sha256(mask.tobytes()).hexdigest()}
    (out / "source-index.json").write_text(json.dumps(records, indent=2)+"\n", encoding="utf8")


def review_fonts(source, out):
    from fontTools.ttLib import TTFont
    from pypdf import PdfReader

    paths = sorted(source.rglob("*.ttf"), key=lambda p: (p.parent.name, p.name.casefold()))
    sheet = Image.new("RGB", (1100, 72*len(paths)+30), "#131b25")
    draw = ImageDraw.Draw(sheet)
    label = ImageFont.load_default(size=15)
    draw.text((12, 6), "Face and source file", font=label, fill="white")
    draw.text((355, 6), "Display sample", font=label, fill="white")
    draw.text((697, 6), "Mixed-case player name", font=label, fill="white")
    report = {}
    for i, path in enumerate(paths):
        y = 32 + i*72
        with TTFont(path) as face:
            family = face["name"].getDebugName(1) or ""
            style = face["name"].getDebugName(2) or ""
            info = {str(k): face["name"].getDebugName(k) for k in (0, 1, 2, 4, 8, 13, 14)
                    if face["name"].getDebugName(k)}
            cmap = face.getBestCmap() or {}
            probes = {"Latin":"Player", "Cyrillic":"Игрок", "Greek":"Λέων", "Arabic":"لاعب",
                      "Japanese":"剣士", "Korean":"기사"}
            coverage = {script: all(ord(c) in cmap for c in text) for script,text in probes.items()}
            report[path.name] = {"family": family, "style": style, "sfnt_names": info,
                                 "fsType": face["OS/2"].fsType, "unicode_mappings": len(cmap),
                                 "sample_coverage": coverage, "sha256": hashlib.sha256(path.read_bytes()).hexdigest()}
        draw.text((12,y+4), family + " / " + style, font=label, fill="#e6eff5")
        draw.text((12,y+26), path.name, font=ImageFont.load_default(size=13), fill="#9facc0")
        draw.text((355,y+6), "SABER TRIALS", font=ImageFont.truetype(str(path), 36), fill="#ffdf9b")
        draw.text((697,y+4), "Jaina 07 / Kit Fisto", font=ImageFont.truetype(str(path), 22), fill="#f6f7f7")
        draw.text((697,y+32), "Jaina 07 / Kit Fisto", font=ImageFont.truetype(str(path), 13), fill="#aabac9")
        draw.line((0,y+66,sheet.width,y+66), fill="#344454")
    for path in source.rglob("*.pdf"):
        reader = PdfReader(path)
        report[path.name] = {"sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
                             "pages": [p.extract_text().replace("\xa0", " ") for p in reader.pages]}
    (out / "font-inventory.json").write_text(json.dumps(report, ensure_ascii=False, indent=2)+"\n", encoding="utf8")
    sheet.save(out / "font-specimens.png", optimize=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("art", type=Path)
    parser.add_argument("fonts", type=Path)
    parser.add_argument("destination", type=Path, help="private review directory outside the project")
    args = parser.parse_args()
    if args.destination.resolve().is_relative_to(Path(__file__).resolve().parents[3]):
        parser.error("The proof includes purchased artwork. Choose a review directory outside the project.")
    args.destination.mkdir(parents=True, exist_ok=True)
    review_art(args.art, args.destination)
    review_fonts(args.fonts, args.destination)
