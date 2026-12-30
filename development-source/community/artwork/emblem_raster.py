"""Fit a vector mark to a transparent square with white, tintable pixels."""
from io import BytesIO
from xml.etree import ElementTree as ET

from PIL import Image, ImageChops
import resvg_py


SVG = "http://www.w3.org/2000/svg"
ET.register_namespace("", SVG)
ET.register_namespace("xlink", "http://www.w3.org/1999/xlink")


def render_vector(root, view, longest):
    """Set explicit pixel dimensions, including for inch- and point-based SVGs."""
    _, _, width, height = view
    if width <= 0 or height <= 0:
        raise ValueError(f"Empty SVG viewBox {view}")
    factor = longest / max(width, height)
    root.set("viewBox", " ".join(format(n, ".12g") for n in view))
    root.set("width", str(max(1, round(width * factor))))
    root.set("height", str(max(1, round(height * factor))))
    data = resvg_py.svg_to_bytes(svg_string=ET.tostring(root, encoding="unicode"),
                                 skip_system_fonts=True)
    return Image.open(BytesIO(data)).convert("RGBA")


def vector_view(root):
    return tuple(float(n) for n in root.attrib["viewBox"].replace(",", " ").split())


def ink_mask(rgba):
    # Treat white paint as negative space. Fully saturated inks (including blue
    # numerals) retain their density when the caller tints the resulting mark.
    red, green, blue, alpha = rgba.split()
    lightness = ImageChops.darker(ImageChops.darker(red, green), blue)
    density = lightness.point(lambda v: round(255 * min(1, (255 - v) / 175)))
    return ImageChops.multiply(density, alpha)


def normalize(root, *, size=256, view=None):
    """Crop the vector in source coordinates before the antialiased final render."""
    view = view if view is not None else vector_view(root)
    coarse = render_vector(root, view, 640)
    ink = ink_mask(coarse)
    box = ink.point(lambda i: 255 if i >= 24 else 0).getbbox()
    if not box:
        raise ValueError("No visible ink in SVG")
    # Include the original edge pixel and room for final-render antialiasing.
    x0, y0, x1, y1 = box
    x_per_pixel, y_per_pixel = view[2] / coarse.width, view[3] / coarse.height
    view = (view[0] + (x0-2)*x_per_pixel, view[1] + (y0-2)*y_per_pixel,
            (x1-x0+4)*x_per_pixel, (y1-y0+4)*y_per_pixel)
    detail = ink_mask(render_vector(root, view, size * 4))
    detail = detail.crop(detail.getbbox())
    extent = round(size * 0.90625)
    scale = extent / max(detail.size)
    fitted = detail.resize(tuple(max(1, round(s * scale)) for s in detail.size), Image.Resampling.LANCZOS)
    mask = Image.new("L", (size, size))
    mask.paste(fitted, ((size - fitted.width) // 2, (size - fitted.height) // 2))
    return mask


def white_rgba(mask):
    # White RGB even outside the silhouette is intentional. Linear sampling
    # against transparent black produces dark fringes in legacy GL renderers.
    image = Image.new("RGBA", mask.size, (255, 255, 255, 0))
    image.putalpha(mask)
    return image
