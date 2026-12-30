"""Build the turntable's original machined surfaces and hangar lighting plates."""
from pathlib import Path
import numpy as np
from PIL import Image, ImageFilter

HERE = Path(__file__).resolve().parent
ART = HERE / "profile-stage-assets/gfx/st_profile_stage"
ROOT = HERE.parents[1]


def rgb(value):
    return np.array(value, dtype=np.float32)


def glow(image, mask, color):
    image += mask[..., None] * rgb(color)


def band(value, width):
    return np.exp(-np.square(value / width))


def noise(x, y):
    return np.mod(np.sin(x * 28.173 + y * 50.927) * 33182.93, 1) - .5


def save(name, image, alpha=None):
    if alpha is not None:
        image = np.dstack((image, alpha))
    Image.fromarray(np.uint8(np.clip(image, 0, 255))).save(ART / (name + ".png"), optimize=True)


def chamber():
    n = 1024
    y, x = np.mgrid[0:n, 0:n] / (n - 1)
    original = Image.open(ROOT / "ui/assets/sabertrials/arena.tga").convert("RGB")
    w, h = original.size
    # The installed arena supplies the distant gallery's original steelwork.
    back = original.crop((int(w * .20), int(h * .08), int(w * .85), int(h * .92)))
    back = back.resize((n, n), Image.Resampling.LANCZOS).filter(ImageFilter.GaussianBlur(3.1))
    lum = np.array(back, dtype=np.float32).mean(axis=2) / 255
    image = np.zeros((n, n, 3), dtype=np.float32) + rgb((4, 12, 18))
    glow(image, lum ** 1.25, (21, 35, 44))
    glow(image, band(x - .47, .35) * band(y - .51, .59), (2, 9, 13))
    for mid, width, light, top, end in [
        (.16, .041, (29, 153, 206), .05, .36), (.247, .021, (40, 118, 165), .58, .70),
        (.77, .036, (21, 171, 232), .09, .36), (.84, .027, (244, 154, 65), .43, .58),
        (.059, .037, (58, 116, 149), .36, .47), (.943, .047, (25, 125, 167), .34, .50)
    ]:
        # Recessed lighting fins, inner metal bevels, split LED diffusers.
        d = (x - mid - (y - .5) * (mid - .5) * .10) / width
        shaft = np.exp(-np.maximum(0, y - .78) * 55)
        glow(image, band(d, 1.5) * shaft, (-2, -6, -7))
        glow(image, (band(d + .84, .11) + .35 * band(d - 1.15, .16)) * shaft, (17, 29, 32))
        glow(image, band(d - .71, .105) * shaft, (8, 13, 15))
        cap = np.clip((y - top) * 90, 0, 1) * np.clip((end - y) * 100, 0, 1)
        joint = .78 + .22 * np.minimum(1, np.abs(np.sin((y - top) * 63)) * 8)
        glow(image, band(d, 1.1) * cap * .24, light)
        glow(image, band(d, .25) * cap * joint * .72, light)
        glow(image, band(d, .081) * cap * joint, (76, 94, 99))
        reflected = np.clip((y - .76) * 12, 0, 1) * np.exp(-np.maximum(0, y - .80) * 9)
        ripple = .36 + .64 * ((.5 + .5 * np.sin(y * 1105 + 2.1 * np.sin(x * 44))) ** 1.7)
        glow(image, band(d - 1.8 * (y - .78), .8 + 4 * np.maximum(0, y - .78)) * reflected * ripple * .32, light)
    for row, intensity in [(0.26, .25), (.52, .31), (.735, .70), (.757, .38), (.798, .31), (.847, .20), (.934, .15)]:
        lv = y - row - .022 * (x - .5) ** 2
        glow(image, band(lv, .0025) * intensity, (15, 34, 44))
        glow(image, band(lv + .005, .003) * intensity, (-4, -8, -10))
    glow(image, band(y - .764, .025) * (.28 + .72 * band(x - .71, .36)), (2, 8, 13))
    vignette = np.clip(1.12 - .37 * ((x - .5) ** 2 + (y - .45) ** 2), .72, 1)
    save("chamber", image * vignette[..., None])


def deck():
    n = 1024
    y, x = (np.mgrid[0:n, 0:n] / (n-1) - .5) * 2
    r, a = np.hypot(x, y), np.arctan2(y, x)
    grain = noise(np.round(r * n), np.floor(a * 480))
    steel = 5 * np.cos(a * 2 - .72) + 2.7 * np.cos(a * 5 + .31) + grain * 4
    image = np.zeros((n, n, 3), dtype=np.float32) + rgb((17, 33, 44)) + steel[..., None]
    groove = (1 + np.sin(r * 1300)) * .5
    glow(image, groove * .8 + np.maximum(0, 1-r) * 3, (1, 1.6, 1.9))
    for pos, width, color in [
        (.987,.012,(13,40,54)),(.984,.0027,(91,136,153)),(.960,.007,(-15,-23,-29)),
        (.936,.005,(22,47,59)),(.897,.012,(-16,-26,-32)),(.844,.004,(17,32,39)),
        (.765,.008,(-15,-26,-34)),(.720,.004,(16,40,47)),(.51,.002,(8,15,19)),(.493,.006,(-8,-13,-15))
    ]:
        glow(image, band(r - pos, width), color)
    segments = np.abs(np.sin(8 * a))
    split = np.clip(segments * 12, .08, 1)
    for ring, strength in [(.903, 1), (.789, .79), (.698, .35)]:
        glow(image, band(r-ring, .045) * strength, (1, 34, 55))
        glow(image, band(r-ring, .009) * split * strength, (4, 131, 194))
        glow(image, band(r-ring-.001, .0038) * split * strength, (105, 103, 94))
    sector = np.abs(np.sin(12*a))
    glow(image, band(sector, .045) * ((r>.912) & (r<.973)), (-19,-28,-36))
    for rr, k in [(.949,24),(.747,16)]:
        nx = r-rr
        ny = (np.mod(a+np.pi/k,2*np.pi/k)-np.pi/k)*rr
        rrivet=np.hypot(nx,ny)
        glow(image,band(rrivet,.009),(-24,-35,-42))
        glow(image,band(rrivet-.0073,.0019)*(.5+.5*np.cos(np.arctan2(ny,nx)+.6)),(45,56,60))
    # Cross-stage softbox reflections cross the satin surface, remaining subtle
    # enough to allow a visible contact shadow under light and dark footwear.
    glow(image,band(x+.18+.25*y,.15)*band(y-.28,.61),(5,16,22))
    glow(image,band(x-.55-.18*y,.041)*band(y+.25,.45),(18,16,12))
    save("deck", image)


def rim():
    ny, nx = 256, 512
    y,x=np.mgrid[0:ny,0:nx]/np.array([ny-1,nx-1])[:,None,None]
    grain = noise(np.floor(x*nx*.4), y*ny)
    base=14+8*np.cos(y*19+.3)+3*np.cos(x*2*np.pi)+grain*4
    image=np.zeros((ny,nx,3),dtype=np.float32)+rgb((1,7,11))+base[...,None]
    for line,width,color in [(.045,.022,(49,66,71)),(.14,.022,(-9,-16,-24)),(.18,.008,(40,54,61)),
       (.68,.024,(53,53,46)),(.745,.018,(-11,-16,-22)),(.83,.012,(41,55,63)),(.95,.02,(-8,-11,-13))]:
        glow(image,band(y-line,width),color)
    bevel=.045*np.maximum(0,2*np.abs(y-.45)-.08)
    bezel=np.abs(x-.5)+bevel
    lit=np.clip((.386-bezel)*90,0,1)*np.clip((.132-np.abs(y-.435))*70,0,1)
    glow(image,band(y-.43,.24)*np.clip((.44-bezel)*8,0,1),(46,16,2))
    glow(image,lit,(217,120,31));glow(image,lit*band(y-.419,.057),(44,75,87))
    for gap in (.33,.67):
        glow(image,band(x-gap,.006)*lit,(-162,-100,-49))
    for side in (.05,.95):
        rr=np.hypot((x-side)*1.9,y-.42)
        glow(image,band(rr,.042),(-17,-23,-27));glow(image,band(rr-.036,.008),(70,66,56))
    save("rim",image)


def floor_and_contact():
    n=512
    y,x=(np.mgrid[0:n,0:n]/(n-1)-.5)*2
    r,a=np.hypot(x,y),np.arctan2(y,x)
    stretch=np.exp(-3*np.maximum(0,r-.37))
    ripple=.41+.59*np.sin(190*x+2*np.sin(y*80)+4*np.sin(x*90+y*52))**2
    image=np.zeros((n,n,3),dtype=np.float32)+rgb((0,0,0))
    glow(image,band(r-.415,.074)*(.45+.55*np.cos(a*8)**6)*ripple,(18,57,76))
    glow(image,band(r-.420,.032)*(.5+.5*np.cos(16*a))**5*ripple,(122,65,19))
    glow(image,band(y+.19,.042)*stretch*ripple,(3,16,23))
    glow(image,band(y-.24,.084)*stretch*ripple,(2,13,18))
    save("floor",image)
    shadow=255*np.maximum(0,1-r*r)**2.8
    save("contact",np.zeros_like(image),shadow)
    refl=np.zeros_like(image)
    glow(refl,band(x+.55,.095)*band(y+.1,.56),(14,30,40))
    glow(refl,band(x-.55,.16)*band(y-.12,.57),(22,19,12))
    save("softbox",refl)
    # Aperture metering fades at the walls and on the platform's bright LEDs.
    # It also works when the player's renderer disables dynamic lights in menus.
    field=np.exp(-np.square(x/.65)**2)*np.exp(-np.square((y+.13)/.86)**3)
    field*=np.clip((.84-y)*4,0,1)
    meter=np.zeros_like(image)
    glow(meter,field,(252,226,202))
    save("exposure",meter)


if __name__=="__main__":
    ART.mkdir(parents=True,exist_ok=True)
    chamber()
    deck()
    rim()
    floor_and_contact()
