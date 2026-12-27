"""Berechnet alle Texturen und den HDRI-Himmel fuer Parcours (eigenes Werk, keine fremden Vorlagen).
Aufruf: python3 erzeugen.py [Ordner fuer Rohdaten der Vorschau]
Je Material: _C Farbe, _N Normal Map (DirectX, Gruen nach unten), _ORM (R Ambient Occlusion, G Rauheit, B Metall)."""
import sys, os
import numpy as np, cv2

ZIEL = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'SourceArt')
ROH = sys.argv[1] if len(sys.argv) > 1 else None
rng = np.random.default_rng(7)

def gitter(n, z):  # kachelbares Gradientenrauschen
    w = rng.uniform(0, 2 * np.pi, (z, z)); gx, gy = np.cos(w), np.sin(w)
    p = np.arange(n) / n * z; i = p.astype(int); f = p - i
    s = f * f * f * (f * (f * 6 - 15) + 10)
    X, Y = np.meshgrid(np.arange(n), np.arange(n)); ix, iy = i[X], i[Y]; fx, fy = f[X], f[Y]
    g = lambda a, b: gx[(iy + b) % z, (ix + a) % z] * (fx - a) + gy[(iy + b) % z, (ix + a) % z] * (fy - b)
    u, v = s[X], s[Y]
    return ((g(0, 0) * (1 - u) + g(1, 0) * u) * (1 - v) + (g(0, 1) * (1 - u) + g(1, 1) * u) * v) * 1.5
def fbm(n, z, okt, r=.5):
    a, t = 1., np.zeros((n, n))
    for _ in range(okt):
        if z > n // 2: break
        t += a * gitter(n, z); a *= r; z *= 2
    return t
def zellen(n, k):  # Abstand zum naechsten und zweitnaechsten Punkt, kachelbar
    pts = rng.uniform(0, n, (k, 2)); d1 = np.full((n, n), 1e9); d2 = d1.copy()
    X, Y = np.meshgrid(np.arange(n), np.arange(n))
    for x, y in pts:
        dx = np.abs(X - x); dy = np.abs(Y - y); d = np.hypot(np.minimum(dx, n - dx), np.minimum(dy, n - dy))
        m = d < d1; d2 = np.where(m, d1, np.minimum(d2, d)); d1 = np.where(m, d, d1)
    return d1, d2
norm = lambda a: (a - a.min()) / (a.max() - a.min())
stufe = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))
def blur(a, s):
    p = int(s * 3) + 1; return cv2.GaussianBlur(np.pad(a, p, mode='wrap'), (0, 0), s)[p:-p, p:-p]
def normale(h, staerke):
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * staerke; dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * staerke
    l = np.sqrt(dx * dx + dy * dy + 1); return np.dstack([-dx / l, -dy / l, 1 / l]) * .5 + .5
def ao(h, staerke): return np.clip(1 - sum(np.clip(blur(h, s) - h, 0, 1) for s in (2, 6, 16)) * staerke, 0, 1)
def speichern(name, farbe, h, rau, metall, ns, as_):
    n = h.shape[0]; orm = np.dstack([ao(h, as_), np.clip(rau, .03, 1), np.broadcast_to(metall, (n, n))])
    for art, b in (('C', farbe), ('N', normale(h, ns)), ('ORM', orm)):
        q = (np.clip(b, 0, 1) * 255 + .5).astype(np.uint8)
        cv2.imwrite(f'{ZIEL}/T_{name}_{art}.png', q[..., ::-1], [cv2.IMWRITE_PNG_COMPRESSION, 9])
        if ROH: cv2.resize(q, (512, 512), interpolation=cv2.INTER_AREA).tofile(f'{ROH}/{name}_{art}.rgb')
mische = lambda a, b, t: np.asarray(a) * (1 - t[..., None]) + np.asarray(b) * t[..., None]
os.makedirs(ZIEL, exist_ok=True)

# ---- Beton: Poren, Haarrisse, Flecken. Eine Kachel = 200 cm
n = 1024; gross = norm(fbm(n, 3, 6)); fein = fbm(n, 48, 4)
d1, _ = zellen(n, 420); poren = (1 - stufe(1.5, 5.5, d1 + fein * 2)) * (norm(gitter(n, 7)) > .42)
a, b = zellen(n, 16); wx = (b - a) + fbm(n, 10, 5) * 26; risse = (1 - stufe(0, 2.2, np.abs(wx))) * stufe(.5, .62, norm(gitter(n, 4)))
h = .5 + fein * .10 + (gross - .5) * .25 - poren * .32 - risse * .45
farbe = mische((.60, .59, .565), (.80, .79, .76), gross) * (1 + fein[..., None] * .10)
farbe = mische(farbe, farbe * .45, np.clip(poren * .7 + risse * .9, 0, 1)); fleck = stufe(.56, .74, norm(fbm(n, 5, 6)))
farbe = mische(farbe, farbe * np.array((.70, .66, .60)), fleck * .7)
speichern('Beton', farbe, h, .80 + fein * .12 - fleck * .16 + poren * .1, 0., 5.0, 2.4)

# ---- Lack auf Metall: abgeplatzt, darunter Rost. Eine Kachel = 100 cm. Farbe wird im Material eingefaerbt.
n = 512; r = norm(fbm(n, 5, 6)); ab = stufe(.70, .735, r); kr = fbm(n, 60, 3); rost = norm(fbm(n, 9, 5))
farbe = mische(np.ones((n, n, 3)) * .93 * (1 + kr[..., None] * .05), mische((.30, .13, .06), (.52, .27, .12), rost), ab)
h = .5 + kr * .03 - ab * .22 + ab * (rost - .5) * .25
speichern('Lack', farbe, h, .34 + kr * .05 + ab * .5, ab * .25, 5.5, 1.8)

# ---- Stoff: Koeperbindung
X, Y = np.meshgrid(np.arange(n), np.arange(n)); f = 2 * np.pi * 64 / n
web = .5 + .5 * np.sin((X + Y) * f) ; web = web * (.6 + .4 * np.cos((X - Y) * f)); falte = fbm(n, 4, 3)
speichern('Stoff', np.ones((n, n, 3)) * (.72 + .28 * web)[..., None], .5 + web * .16 + falte * .25, .86 + falte * .05, 0., 3.2, 1.6)

# ---- Haut: Poren, feine Linien, leichte Roetung
d1, d2 = zellen(n, 900); pore = 1 - stufe(.5, 4.5, d1); linie = 1 - stufe(0, 1.6, d2 - d1); rot = norm(fbm(n, 4, 5))
farbe = mische((.80, .56, .43), (.83, .50, .39), rot) * (1 - .10 * pore[..., None] - .06 * linie[..., None])
speichern('Haut', farbe, .5 - pore * .10 - linie * .07 + fbm(n, 30, 3) * .03, .47 + rot * .08 + linie * .08, 0., 3.4, 1.4)

# ---- HDRI: Himmel mit Wolken, 2048 x 1024, lineare Werte ueber 1. Die Sonne kommt aus dem Material (passt so immer zum Licht).
H, W = 1024, 2048; th = (np.arange(H) + .5) / H * np.pi; ph = (np.arange(W) + .5) / W * 2 * np.pi - np.pi
P, T = np.meshgrid(ph, th); z = np.cos(T); x = np.sin(T) * np.cos(P); y = np.sin(T) * np.sin(P)
hz = np.clip(z, 0, 1); t = np.power(hz, .42)[..., None]
him = np.array((1.05, 1.10, 1.16)) * (1 - t) + np.array((.12, .27, .66)) * t
N = 1024; w1, w2 = fbm(N, 4, 8, .55), fbm(N, 3, 7, .5)
def probe(k, s, ox): zz = np.maximum(z, .02) + .10; return cv2.remap(k.astype(np.float32), ((x / zz * s + ox) * N % N).astype(np.float32), ((y / zz * s + ox * .7) * N % N).astype(np.float32), cv2.INTER_LINEAR, borderMode=cv2.BORDER_WRAP)
dichte = probe(w1, .16, .3); cirrus = probe(w2, .07, .1)
wolke = stufe(.10, .52, dichte) * stufe(.015, .16, z); schatten = stufe(.25, .85, dichte)
him = mische(him, mische((1.75, 1.72, 1.66), (.62, .66, .74), schatten), wolke * .92)
him = mische(him, (1.15, 1.2, 1.28), stufe(.12, .55, cirrus) * .35 * stufe(.05, .3, z) * (1 - wolke))
dunst = np.exp(-np.clip(z, 0, 1) * 11); him = mische(him, (1.12, 1.13, 1.12), dunst * .75)
him = mische(him, (.23, .225, .215), 1 - stufe(-.05, 0., z)).astype(np.float32)
cv2.imwrite(f'{ZIEL}/HDRI_Himmel.hdr', him[..., ::-1])
if ROH: cv2.resize(him, (1024, 512), interpolation=cv2.INTER_AREA).astype(np.float32).tofile(f'{ROH}/himmel.f32')
print('fertig')
