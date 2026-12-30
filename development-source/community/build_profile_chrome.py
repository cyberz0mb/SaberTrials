"""Bake original Saber Trials profile instruments into ordinary RGBA game textures."""
from io import BytesIO
from pathlib import Path
from PIL import Image, ImageFilter
import resvg_py

DEST = Path(__file__).resolve().parents[2] / "assets/runtime-packages/community/gfx/st_profile"
DEFS = """
<linearGradient id="glass" x2="0" y2="1" gradientUnits="objectBoundingBox"><stop stop-color="#103444" stop-opacity=".96"/><stop offset=".22" stop-color="#071722" stop-opacity=".94"/><stop offset=".65" stop-color="#03121c" stop-opacity=".94"/><stop offset="1" stop-color="#104052" stop-opacity=".94"/></linearGradient>
<linearGradient id="rail" x2=".13" y2="1"><stop stop-color="#79fffc"/><stop offset=".12" stop-color="#10cee9"/><stop offset=".35" stop-color="#18617c"/><stop offset=".52" stop-color="#92faff"/><stop offset=".68" stop-color="#0ca4c4"/><stop offset=".85" stop-color="#244459"/><stop offset="1" stop-color="#95fffc"/></linearGradient>
<linearGradient id="metal" x2="1" y2=".16"><stop stop-color="#21445a"/><stop offset=".25" stop-color="#8ba7a7"/><stop offset=".46" stop-color="#162c38"/><stop offset=".78" stop-color="#758b8f"/><stop offset="1" stop-color="#183d4b"/></linearGradient>
<linearGradient id="gold" x2=".9" y2=".2"><stop stop-color="#8c5725"/><stop offset=".28" stop-color="#ffe894"/><stop offset=".45" stop-color="#fff5b2"/><stop offset=".7" stop-color="#ce9039"/><stop offset="1" stop-color="#ffe39b"/></linearGradient>
<pattern id="lines" width="6" height="4" patternUnits="userSpaceOnUse"><path d="M0 3.5h6" stroke="#82d8e4" stroke-opacity=".13" stroke-width=".6"/></pattern>"""

def image(name, w, h, body, size, halo=0):
    svg=f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{size[0]}" height="{size[1]}"><defs>{DEFS}</defs>{body}</svg>'
    im=Image.open(BytesIO(resvg_py.svg_to_bytes(svg_string=svg))).convert("RGBA")
    if halo:
        im=Image.alpha_composite(im.filter(ImageFilter.GaussianBlur(halo)),im)
    im.save(DEST / (name+".png"),optimize=True)

def build_team_plate_masks():
    # A neutral copy carries the original highlights and transparency through
    # vertex tinting, including red and orange on the formerly cyan rails.
    for name in ("plate", "plate_light", "pointer", "avatar_ring"):
        with Image.open(DEST / (name + ".png")) as art:
            value = art.convert("HSV").getchannel("V")
            neutral = Image.merge("RGBA", (value, value, value, art.getchannel("A")))
            neutral.save(DEST / (name + "_team.png"), optimize=True)


def build():
    DEST.mkdir(parents=True,exist_ok=True)
    outline="M4 26 24 6H106l6 4h99l6-4h181l5 4h75l8-4h10l12 15v77l-20 22H392l-7-5H116l-8 5H22L4 101Z"
    body=f'<path d="{outline}" fill="url(#glass)" stroke="#06151e" stroke-width="7"/><path d="{outline}" fill="url(#lines)" stroke="url(#metal)" stroke-width="3"/>'
    body+='<path d="M7 37v-9l20-18h48m-63 72v16l17 16h70M504 40V26l-12-14h-30m36 77v10l-16 16h-55" fill="none" stroke="url(#rail)" stroke-width="6"/>'
    body+='<path d="M17 34 32 18h449l14 15v61l-15 15H32L17 94Z" fill="none" stroke="#276376" stroke-width="2"/><path d="M32 20h448M31 106h448" fill="none" stroke="#8bfff4" stroke-opacity=".38"/>'
    body+='<path d="m122 6 8-5h54l4 4h111l7-4h68l-9 7H134Z M146 114h215l-8 10H157Z" fill="url(#gold)"/><path d="M164 120h180" stroke="#fff7d9" stroke-width="2"/>'
    for x in (78,84,90,414,420,426):
        body+=f'<path d="m{x} 8 4 5h4l-4-5z" fill="#7fe8eb"/>'
    image("plate",512,128,body,(1024,256))
    edge=f'<path d="{outline}" fill="none" stroke="#16e6ff" stroke-width="5"/><path d="M151 118h206M130 6h235" stroke="#ffca68" stroke-width="4"/>'
    image("plate_light",512,128,edge,(512,128),3)
    image("pointer",64,32,'<path d="M4 3h56L32 29Z" fill="#08242c" stroke="#12c0d8" stroke-width="2"/><path d="M10 6h44L32 23Z" fill="url(#rail)"/><path d="M15 7h34" stroke="#dbfffb" stroke-width="2"/>',(128,64),1)
    image("avatar_ring",128,128,'<circle cx="64" cy="64" r="59" fill="none" stroke="#051820" stroke-width="6"/><circle cx="64" cy="64" r="59" fill="none" stroke="url(#rail)" stroke-width="3"/><path d="M12 39a57 57 0 0 1 74-28M115 89a57 57 0 0 1-71 29" fill="none" stroke="#beffff" stroke-width="2"/>',(256,256),1)
    build_team_plate_masks()
    for name,lit in (("panel",False),("gold_button",True),("tab",False)):
        tint='url(#gold)' if lit else 'url(#rail)'
        poly="M2 19 19 2h184l9 4h25l17 19v81l-21 20H22L2 106Z"
        fill="#281f12" if lit else 'url(#glass)'
        art=f'<path d="{poly}" fill="{fill}" fill-opacity=".94" stroke="{tint}" stroke-width="2"/><path d="M8 22 22 8h112M246 95v8l-15 16h-59" fill="none" stroke="{tint}" stroke-width="3"/><path d="M15 32v-8l10-10h29m148 100h25l12-12" fill="none" stroke="#a9c3c7" stroke-opacity=".30"/><path d="M28 121h39m-34 2h12" stroke="{tint}" stroke-width="1.4"/>'
        image(name,256,128,art,(512,256),1)
    glyphs={
        "identity":'<circle cx="32" cy="19" r="9"/><path d="M12 52v-4c0-16 40-16 40 0v4z"/>',
        "card":'<rect x="5" y="12" width="54" height="39" rx="5"/><circle cx="21" cy="26" r="5"/><path d="M12 42c0-10 17-10 17 0m6-17h15m-15 10h12"/>',
        "appearance":'<path d="m20 12-15 9 8 13 8-5v26h22V29l8 5 8-13-15-9c-4 9-20 9-24 0Z"/>',
        "image":'<rect x="6" y="10" width="52" height="43" rx="5"/><circle cx="22" cy="24" r="4"/><path d="m10 47 13-12 8 7 11-15 12 17"/>',
        "styles":'<path d="m9 53 9-9m-6-4 11 11m-4-10 30-32 5-1-1 6-31 29m10-10 7 7m-22-28 10 11m11 18 11 12m-12-6 9-9"/>',
        "plate":'<path d="m5 20 8-8h38l8 8v21l-8 7H13l-8-7Zm20 30 7 7 7-7"/><circle cx="17" cy="29" r="6"/><path d="M29 29h19"/>',
        "save":'<path d="M9 8h38l8 8v39H9Zm9 0v16h26V8M20 54V34h24v20"/>',
        "load":'<path d="M5 47V16h20l5 6h24v9M5 50l9-20h45l-8 20z"/>',
        "globe":'<circle cx="32" cy="32" r="24"/><ellipse cx="32" cy="32" rx="11" ry="24"/><path d="M8 32h48m-43-12h38m-38 24h38"/>',
    }
    for n,g in glyphs.items():
        image("icon_"+n,64,64,f'<g fill="none" stroke="#fff" stroke-width="3" stroke-linejoin="round" stroke-linecap="round">{g}</g>',(128,128))

if __name__=="__main__":
    build()
