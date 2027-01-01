"""Original sci-fi menu sounds for Saber Trials. Everything is synthesised here; no film or game audio is used.
Borrowed ideas are only the well-known techniques: a steady hum that swells and glides (energy blade),
gliding synth chirps (droid), and a struck-cable 'high notes arrive first' chirp (energy panel).
Kept from the listening research: strongest tones 400-750 Hz, little at 2-5.5 kHz, soft starts,
natural fades, and no 30-150 Hz flutter (so the hum is built on 220 Hz, not a buzzy low note)."""
import sys, os, json
import numpy as np
from menu_sounds import SR, write, measure
rng = np.random.default_rng(7)
T = lambda d: np.arange(int(SR*d))/SR
def curve(t, pts): return np.interp(t, [p[0] for p in pts], [p[1] for p in pts])
def smooth(t, pts):                      # glide through pitches in octaves, rounded corners
    y = np.interp(t, [p[0] for p in pts], [np.log2(p[1]) for p in pts]); k = np.hanning(int(SR*.018)); k /= k.sum()
    return 2**np.convolve(np.pad(y, len(k)//2, 'edge'), k, 'same')[len(k)//2:len(k)//2+len(t)]
def env(t, a, hold, decay):
    e = np.where(t < a, .5-.5*np.cos(np.pi*np.minimum(t/a,1)), 1.); return e*np.where(t > a+hold, np.exp(-(t-a-hold)/decay), 1.)
def osc(f, harm):
    ph = 2*np.pi*np.cumsum(f)/SR; return sum(a*np.sin(n*ph) for n, a in harm)
def air(d, pts, width):                  # soft moving breath of noise
    t = T(d); n = rng.standard_normal(len(t)); f = curve(t, pts); lo = np.zeros(len(t)); bp = np.zeros(len(t)); l = b = 0.
    g = 2*np.sin(np.pi*f/SR)
    for i in range(len(t)):
        l += g[i]*b; h = n[i]-l-width*b; b += g[i]*h; bp[i] = b
    return bp/np.max(np.abs(bp))
def add(total, *xs):
    o = np.zeros(int(SR*total))
    for at, g, x in xs:
        i = int(SR*at); m = min(len(x), len(o)-i); o[i:i+m] += g*x[:m]
    k = int(SR*.02); o[-k:] *= np.linspace(1, 0, k); return o

HUM = ((1,.55),(2,1),(3,.42),(4,.10))    # 220 Hz family: strongest at 440, next 660
def hum(d, pts, a, hold, dec, wob=5):
    t = T(d); return osc(smooth(t, pts)*(1+.006*np.sin(2*np.pi*wob*t)), HUM)*env(t, a, hold, dec)
def saber():
    return {
     'focus':   add(.20, (0,1,hum(.19,[(0,196),(.05,226),(.19,214)],.018,.01,.035)), (0,.16,air(.19,[(0,500),(.06,1100),(.19,500)],.5)*env(T(.19),.03,0,.035))),
     'confirm': add(.55, (0,1,hum(.54,[(0,110),(.10,232),(.18,220)],.03,.12,.10)), (0,.30,air(.40,[(0,350),(.10,1500),(.4,600)],.6)*env(T(.40),.06,.02,.07))),
     'back':    add(.46, (0,1,hum(.45,[(0,220),(.08,216),(.32,165)],.02,.10,.09)), (0,.24,air(.38,[(0,1300),(.3,350)],.6)*env(T(.38),.04,.05,.08))),
     'open':    add(.75, (0,1,hum(.74,[(0,130),(.22,226),(.34,220)],.10,.18,.13)), (0,.26,air(.6,[(0,300),(.22,1300),(.6,500)],.6)*env(T(.6),.14,.04,.12))),
     'complete':add(1.5,(0,.9,hum(1.45,[(0,146),(.16,228),(.26,220)],.05,.45,.28)), (.20,.55,osc(np.full(int(SR*1.2),659.26),((1,1),))*env(T(1.2),.08,.25,.28)), (0,.24,air(.6,[(0,350),(.18,1500),(.6,600)],.6)*env(T(.6),.1,.04,.12)))}
BIP = ((1,1),(2,.16),(3,.05))
def bip(d, pts, a=.008, hold=.02, dec=.035): t = T(d); return osc(smooth(t, pts), BIP)*env(t, a, hold, dec)
def droid():
    return {
     'focus':   add(.12, (0,1,bip(.11,[(0,600),(.06,700)],hold=.018,dec=.02))),
     'confirm': add(.34, (0,.8,bip(.12,[(0,440),(.05,520)])), (.085,1,bip(.24,[(0,560),(.07,760),(.2,740)],hold=.05,dec=.04))),
     'back':    add(.32, (0,.9,bip(.12,[(0,700),(.06,600)])), (.085,1,bip(.22,[(0,540),(.12,415)],hold=.04,dec=.04))),
     'open':    add(.46, *[(i*.075,.7+.1*i,bip(.2,[(0,f*.93),(.03,f)],dec=.045)) for i,f in enumerate((440,554,659,740))]),
     'complete':add(.95, (0,.8,bip(.14,[(0,440),(.06,560)])), (.11,.8,bip(.14,[(0,620),(.05,520)])), (.22,.9,bip(.16,[(0,520),(.09,740)])), (.36,1,bip(.55,[(0,560),(.10,784),(.18,740),(.26,752),(.34,740)],hold=.16,dec=.10)))}
def cable(d, hi, lo, bend, a, dec):      # pitch falls fast then settles, like a struck cable
    t = T(d); f = lo+(hi-lo)*np.exp(-t/bend); return osc(f, ((1,1),(1.5,.28),(2,.10)))*env(t, a, .005, dec)
def panel():
    sh = lambda d, a, dec: osc(np.full(int(SR*d),659.26),((1,1),))*env(T(d),a,.03,dec)
    return {
     'focus':   add(.15, (0,1,cable(.14,1250,560,.012,.007,.030))),
     'confirm': add(.46, (0,1,cable(.4,1900,440,.026,.008,.085)), (.05,.45,sh(.38,.04,.09))),
     'back':    add(.38, (0,1,cable(.36,1000,430,.026,.010,.085))),
     'open':    add(.64, (0,.8,cable(.4,1500,440,.045,.012,.10)), (.07,.7,sh(.55,.10,.13)), (0,.16,air(.55,[(0,400),(.25,1300),(.55,700)],.5)*env(T(.55),.18,.02,.1))),
     'complete':add(1.4, (0,.8,cable(.6,1700,440,.030,.010,.16)), (.13,.8,cable(.8,2000,659.26,.030,.010,.22)), (.20,.5,sh(1.15,.10,.30)), (.20,.45,osc(np.full(int(SR*1.15),440.),((1,1),))*env(T(1.15),.1,.05,.32)))}

def flutter(x):                          # share of loudness movement at 30-150 Hz, after removing the overall shape
    x = np.asarray(x, float); X = np.fft.fft(x); h = np.zeros(len(x)); h[0] = 1; h[1:len(x)//2] = 2
    e = np.abs(np.fft.ifft(X*h)); on = np.flatnonzero(e > .1*e.max()); e = e[on[0]:on[-1]+1]
    k = np.hanning(int(SR*.045)); k /= k.sum(); s = np.convolve(np.pad(e, len(k), 'edge'), k, 'same')[len(k):-len(k)]
    r = e/np.maximum(s, 1e-9)-1; w = np.hanning(len(r)); R = np.abs(np.fft.rfft(r*w))**2; f = np.fft.rfftfreq(len(r), 1/SR)
    return round(float(100*np.sqrt(2*R[(f>=30)&(f<=150)].sum()/len(r)/np.sum(w*w))), 1)
if __name__ == '__main__':
    out, ref = sys.argv[1:3]; res = {}; DB = dict(focus=-21, confirm=-15, back=-17, open=-17, complete=-14)
    for k, kit in (('saber',saber()),('droid',droid()),('panel',panel())):
        os.makedirs(f'{out}/{k}', exist_ok=True)
        for n, x in kit.items(): y = write(f'{out}/{k}/{n}.wav', x, DB[n]); res[f'{k}/{n}'] = {**measure(y), 'flutter_pct': flutter(y)}
    for n in ('menuroam','button1'): x = np.fromfile(f'{ref}/{n}.f32','<f4'); res['today/'+n] = {**measure(x), 'flutter_pct': flutter(x)}
    t = T(.5); res['check/buzz 100Hz'] = {'flutter_pct': flutter(np.sin(2*np.pi*600*t)*(1+np.sin(2*np.pi*100*t)))}
    for a, b in res.items(): print(a, b)
    json.dump(res, open(ref+'/scifi.json','w'))
