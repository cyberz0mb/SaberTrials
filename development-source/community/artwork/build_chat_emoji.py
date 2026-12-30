"""Convert the supplied Noto 2.034 smileys into portable in-game artwork."""
import argparse
import io
import re
import unicodedata
from pathlib import Path
from urllib.request import urlopen

from PIL import Image
import resvg_py

HERE = Path(__file__).resolve().parent
UPSTREAM = "https://raw.githubusercontent.com/googlefonts/noto-emoji/v2.034"
FAVORITES = [0x1F600, 0x1F602, 0x1F605, 0x1F609, 0x1F60E, 0x1F914, 0x1F62E,
             0x1F62D, 0x1F44D, 0x1F44E, 0x1F44F, 0x1F64C, 0x1F91D, 0x1F4AA,
             0x1F525, 0x1F499, 0x1F389, 0x1F3C6, 0x1F3AF, 0x1F680, 0x1F47D,
             0x1F916, 0x1F30C, 0x1F451]
COMBINED = {0x1F62E: "Face exhaling", 0x1F635: "Face with spiral eyes",
            0x1F636: "Face in clouds"}


def build(source):
    images = {}
    for path in sorted(source.glob("*.svg")):
        suffix = re.search(r'v2\.034 ((?:[0-9a-f]+ )*[0-9a-f]+)$', path.stem, re.I)
        if not suffix:
            raise ValueError(f"Unrecognized Noto filename: {path.name}")
        key = tuple(int(code, 16) for code in suffix[1].split())
        if key in images or (len(key) != 1 and not (len(key) == 3 and key[1] == 0x200D)):
            raise ValueError(f"Unexpected emoji sequence: {key}")
        images[key] = path.read_bytes()
    if not images:
        raise ValueError("Choose the Noto 2.034 smileys directory")
    ordered = [(cp,) for cp in FAVORITES]
    # Complete the existing picker shortcuts with the same upstream artwork version.
    for key in ordered:
        if key not in images:
            with urlopen(f"{UPSTREAM}/svg/emoji_u{key[0]:x}.svg", timeout=20) as response:
                images[key] = response.read()
    ordered.extend(sorted(set(images) - set(ordered)))
    data = bytearray()
    entries = []
    for key in ordered:
        cp = key[0]
        name = COMBINED[cp] if len(key) == 3 else unicodedata.name(chr(cp)).capitalize()
        bitmap = resvg_py.svg_to_bytes(svg_string=images[key].decode("utf-8-sig"), width=128, height=128)
        frame = Image.open(io.BytesIO(bitmap)).convert("RGBA")
        if not frame.getchannel("A").getbbox():
            raise ValueError(f"Empty emoji: {key}")
        entries.append(f'{{0x{cp:x},0x{(key[-1] if len(key)>1 else 0):x},"{name}",{len(data)},{len(bitmap)}}},')
        data.extend(bitmap)
    (HERE / "noto-smileys.bin").write_bytes(data)
    (HERE / "noto_entries.inc").write_text("\n".join(entries) + "\n", encoding="ascii")
    print(f"Built {len(ordered)} emoji tiles at 128 x 128.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    build(parser.parse_args().source)
