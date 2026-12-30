"""Check resolved gallery textures at both optical sizes and draw proofs from the shipped bytes."""
from hashlib import sha256
from io import BytesIO
from itertools import combinations
import json
from zipfile import ZipFile

from PIL import Image, ImageDraw, ImageFont


def decode(data, expected, shader):
    with Image.open(BytesIO(data)) as im:
        if im.mode != "RGBA" or im.size != (expected, expected):
            raise ValueError(f"{shader}: expected a {expected}px RGBA square, got {im.size} {im.mode}")
        alpha = im.getchannel("A")
        if alpha.getextrema() != (0,255) or len(alpha.getcolors(256)) < 3:
            raise ValueError(f"{shader}: the emblem needs clear, solid and antialiased pixels")
        return alpha


def sample_nameplate(mask, size, dx=0., dy=0.):
    # A NoMip GL texture uses four source samples, even on minification. An
    # affine transform with bilinear sampling models that instead of filtering
    # a wider region, as Pillow's ordinary resize does when shrinking an image.
    sx, sy = mask.width/size, mask.height/size
    return mask.transform((size,size), Image.Transform.AFFINE, (sx,0,dx*sx,0,sy,dy*sy),
                          resample=Image.Resampling.BILINEAR)


def sheet(rows, destination, title):
    cols, cell_w, cell_h = 6, 169, 108
    label = ImageFont.load_default(size=14)
    small_type = ImageFont.load_default(size=12)
    sheet = Image.new("RGB", (cols*cell_w+24, 53+((len(rows)+cols-1)//cols)*cell_h), "#101922")
    draw = ImageDraw.Draw(sheet)
    draw.text((14, 11), title, font=ImageFont.load_default(size=24), fill="#e9eee9")
    for i, (name, large, small) in enumerate(rows):
        x, y = 12+(i%cols)*cell_w, 48+(i//cols)*cell_h
        draw.rounded_rectangle((x+1, y, x+cell_w-5, y+cell_h-6), radius=5, fill="#182632")
        big = large.resize((53,53), Image.Resampling.LANCZOS)
        sheet.paste("#f0d9a5", (x+11,y+9,x+64,y+62), big)
        for side, offset in [(19,12), (12,41)]:
            mark = sample_nameplate(small, side)
            sheet.paste("#e2f5ff", (x+72,y+offset,x+72+side,y+offset+side), mark)
            draw.text((x+97, y+offset+(side-13)//2), "Pilot", font=small_type, fill="#d1dce4")
        font = label if draw.textlength(name,font=label) <= cell_w-19 else small_type
        draw.text((x+10,y+74), name, font=font, fill="#f4f5f2")
    sheet.save(destination, optimize=True)


def verify(rows, public, pack_path, out, marker, title, categories):
    out.mkdir(parents=True, exist_ok=True)
    rows = [row for row in rows if row[0] != 0]
    public_files = {p.relative_to(public).as_posix():p.read_bytes() for p in public.rglob("*") if p.is_file()}
    private_prefix = "gfx/st_identity/local/"
    if any(k.startswith(private_prefix) for k in public_files):
        raise ValueError("Local artwork directory present in the public community package")
    if max(len(ref)+4 for _,_,_,path,_,small in rows for ref in (path,small)) >= 64:
        raise ValueError("A shader filename reaches the engine's MAX_QPATH boundary")
    if len({row[1].casefold() for row in rows}) != len(rows):
        raise ValueError("Duplicate picker labels")
    nameplates, gallery, glyphs = [], [], []
    small_bits, pixels, expected, marks = [], set(), {marker, "licenses/st-profile-local-art.txt"}, set()
    least_ink = None
    with ZipFile(pack_path) as pack:
        members = set(pack.namelist())
        if len(members) != len(pack.namelist()) or pack.testzip() is not None or not pack.read(marker).strip():
            raise ValueError("Local pack members or presence marker failed verification")
        for id_, name, category, path, local, small_path in rows:
            big_key = path + (".tga" if id_ <= 6 else ".png")
            small_key = small_path + ".png"
            if local:
                expected.update((big_key, small_key))
                big_data, small_data = pack.read(big_key), pack.read(small_key)
            else:
                big_data, small_data = public_files[big_key], public_files[small_key]
                marks.update(n for n in (big_key,small_key) if "/marks/" in n)
            big = decode(big_data, 128 if id_ <= 6 else 256, big_key)
            small = decode(small_data, 32, small_key)
            shape = sha256(big.tobytes()).hexdigest()
            if shape in pixels:
                raise ValueError(f"Duplicate full resolution mark: {name}")
            pixels.add(shape)
            positions = ((0,0),(.25,0),(0,.25),(.25,.25),(.5,.5),(.75,.75))
            samples = (sample_nameplate(small, 12, dx, dy) for dx,dy in positions)
            ink = round(min(sum(n*v for n,v in stamp.getcolors(256))/255 for stamp in samples),2)
            if ink < 3:
                raise ValueError(f"Insufficient visible area at nameplate size: {name}")
            if least_ink is None or ink < least_ink[0]:
                least_ink = (ink, name)
            binary = bytes(int(v >= 112)*255 for v in small.tobytes())
            bits = int.from_bytes(Image.frombytes("L", (32,32), binary).convert("1").tobytes(), "big")
            small_bits.append((name,bits))
            cell = (name, big, small)
            if not local:
                nameplates.append(cell)
            elif category in ("Initials","Monograms","Numbers"):
                glyphs.append(cell)
            else:
                gallery.append(cell)
        if title+".png" in members:
            expected.add(title+".png")
            with Image.open(BytesIO(pack.read(title+".png"))) as im:
                if im.mode != "RGBA" or im.size != (512,64) or im.getchannel("A").getextrema() != (0,255):
                    raise ValueError("Incorrect static title texture")
        if expected != members:
            raise ValueError(f"Unexpected or missing local files: {sorted(members ^ expected)}")
        owned_public = {n for n in public_files if n.startswith("gfx/st_identity/marks/")}
        if owned_public != marks:
            raise ValueError(f"Unexpected or missing public emblems: {sorted(owned_public ^ marks)}")
        private_digests = {sha256(pack.read(n)).digest() for n in members if n.endswith(".png")}
        if any(sha256(data).digest() in private_digests for data in public_files.values()):
            raise ValueError("An exact local texture also exists in the public package")
    public_hashes = {sha256(data).hexdigest() for data in public_files.values()}
    art_audit = pack_path.with_suffix(".audit.json")
    if art_audit.exists():
        audit = json.loads(art_audit.read_text(encoding="utf8"))
        raw_art = {a["source_sha256"] for a in audit["selected"]} | {a["sha256"] for a in audit["omitted"]}
        if public_hashes & raw_art:
            raise ValueError("An original collection file exists in the public community package")
    font_audit = out/"font-inventory.json"
    if font_audit.exists():
        inventory = json.loads(font_audit.read_text(encoding="utf8"))
        if public_hashes & {a["sha256"] for a in inventory.values()}:
            raise ValueError("A supplied font bundle file exists in the public community package")
    near = []
    for (name_a, a), (name_b, b) in combinations(small_bits, 2):
        overlap = (a & b).bit_count() / (a | b).bit_count()
        if overlap == 1:
            raise ValueError(f"Identical nameplate silhouettes: {name_a}, {name_b}")
        if overlap >= .86:
            near.append((round(overlap, 4), name_a, name_b))
    sheet(gallery, out/"collection-emblems.png", "Collection emblems")
    sheet(glyphs, out/"collection-letters.png", "Initials, monograms and numbers")
    result = {"selectable":len(rows), "public":len(nameplates), "local":len(gallery)+len(glyphs),
              "categories":list(categories), "distinct_full_masks":len(pixels), "distinct_nameplate_masks":len(small_bits),
              "local_archive_members":len(members), "public_emblem_files":len(marks),
              "public_local_texture_hash_overlap":0, "least_12px_ink_area":least_ink,
              "similar_nameplate_masks":sorted(near, reverse=True), "pk3_sha256":sha256(pack_path.read_bytes()).hexdigest()}
    (out/"texture-verification.json").write_text(json.dumps(result, indent=2)+"\n",encoding="utf8")
    return result
