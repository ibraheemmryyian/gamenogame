"""Makes the terrain's tiling ground textures procedurally (ours, so CC0 like the rest of the repo's own assets).

Writes godot/world/assets/terrain/<layer>_albedo.png (RGB colour, A height for blending) and <layer>_normal.png
(RGB tangent-space normal with +y up in G, A roughness) for each layer. Every texture tiles seamlessly.
Run from the repository root:  python3 godot/world/tools/make_textures.py   (needs numpy and Pillow)
"""
import os
import numpy as np
from PIL import Image, ImageDraw

S = 512
OUT = os.path.join(os.path.dirname(__file__), "..", "assets", "terrain")
LAYERS = ["grass", "dirt", "rock", "gravel", "asphalt", "concrete"]


def spectral(seed, beta, lo=1.0, hi=None):
    """tileable noise with a 1/f^beta spectrum, between frequencies lo and hi (cycles per tile), scaled to 0..1"""
    r = np.random.default_rng(seed)
    f = np.fft.fftfreq(S) * S
    fx, fy = np.meshgrid(f, f)
    k = np.hypot(fx, fy)
    k[0, 0] = 1
    amp = k ** (-beta / 2.0)
    amp[k < lo] = 0
    if hi is not None:
        amp[k > hi] = 0
    ph = np.exp(2j * np.pi * r.random((S, S)))
    n = np.real(np.fft.ifft2(amp * ph))
    n -= n.min()
    return n / max(n.max(), 1e-9)


def blur(a, px):
    f = np.fft.fftfreq(S)
    fx, fy = np.meshgrid(f, f)
    g = np.exp(-(fx ** 2 + fy ** 2) * (2 * np.pi * px) ** 2 / 2)
    return np.real(np.fft.ifft2(np.fft.fft2(a) * g))


def normal_from(h, strength):
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 0.5 * strength
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 0.5 * strength
    n = np.dstack([-dx, -dy, np.ones_like(h)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    return n


def strokes(seed, count, length, width, angle_spread, colours, base=None):
    """short wrapped strokes (grass blades, needles): returns colour image and a height image"""
    r = np.random.default_rng(seed)
    img = Image.new("RGB", (S, S)) if base is None else Image.fromarray(base)
    hgt = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(img)
    dh = ImageDraw.Draw(hgt)
    for _ in range(count):
        x, y = r.random() * S, r.random() * S
        a = r.normal(0, angle_spread) + r.choice([0, np.pi])
        L = length * (0.5 + r.random())
        c = colours[r.integers(len(colours))]
        v = 0.7 + 0.6 * r.random()
        col = tuple(int(min(255, ch * v)) for ch in c)
        hv = int(90 + 165 * r.random())
        x2, y2 = x + np.sin(a) * L, y + np.cos(a) * L
        for ox in (-S, 0, S):
            for oy in (-S, 0, S):
                d.line([(x + ox, y + oy), (x2 + ox, y2 + oy)], fill=col, width=width)
                dh.line([(x + ox, y + oy), (x2 + ox, y2 + oy)], fill=hv, width=width)
    return np.asarray(img).astype(np.float32) / 255, np.asarray(hgt).astype(np.float32) / 255


def pebbles(seed, count, rmin, rmax, colours, base):
    r = np.random.default_rng(seed)
    img = Image.fromarray((np.clip(base, 0, 1) * 255).astype(np.uint8))
    hgt = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(img)
    dh = ImageDraw.Draw(hgt)
    for _ in range(count):
        x, y = r.random() * S, r.random() * S
        rx, ry = r.uniform(rmin, rmax), r.uniform(rmin, rmax)
        c = colours[r.integers(len(colours))]
        v = 0.75 + 0.5 * r.random()
        col = tuple(int(min(255, ch * v)) for ch in c)
        for ox in (-S, 0, S):
            for oy in (-S, 0, S):
                box = [x - rx + ox, y - ry + oy, x + rx + ox, y + ry + oy]
                d.ellipse(box, fill=col)
                dh.ellipse(box, fill=int(150 + 100 * r.random()))
    h = blur(np.asarray(hgt).astype(np.float32) / 255, 1.2)
    return np.asarray(img).astype(np.float32) / 255, h


def tint(rgb, n, lo, hi):
    lo = np.array(lo, np.float32) / 255
    hi = np.array(hi, np.float32) / 255
    return lo + (hi - lo) * n[..., None]


def grass():
    n1 = spectral(11, 2.2, 1, 24)
    n2 = spectral(12, 1.6, 8)
    base = tint(None, n1 * 0.7 + n2 * 0.3, (34, 44, 18), (80, 86, 38))
    blades = [(58, 80, 26), (74, 92, 32), (96, 100, 44), (110, 104, 56), (48, 66, 24), (124, 116, 70)]
    col, h = strokes(13, 26000, 9, 1, 0.5, blades, (np.clip(base, 0, 1) * 255).astype(np.uint8))
    col2, h2 = strokes(14, 9000, 12, 2, 0.6, blades, (col * 255).astype(np.uint8))
    hgt = np.maximum(h * 0.8, h2) * 0.7 + n2 * 0.3
    soil = spectral(15, 2.0, 2, 40) > 0.78  # a few bare patches between tufts
    col2[soil] = col2[soil] * 0.55 + np.array([70, 58, 40]) / 255 * 0.45
    return col2, hgt, normal_from(blur(hgt, 0.6), 2.2), 0.92


def dirt():
    n1 = spectral(21, 2.0, 1, 30)
    n2 = spectral(22, 1.2, 16)
    base = tint(None, n1 * 0.75 + n2 * 0.25, (58, 44, 30), (112, 90, 64))
    col, peb = pebbles(23, 900, 1.0, 3.2, [(120, 108, 92), (90, 80, 70), (140, 128, 110)], base)
    clods = spectral(24, 2.6, 4, 60)
    hgt = np.clip(clods * 0.6 + peb * 0.6 + n2 * 0.2, 0, 1)
    return col, hgt, normal_from(hgt, 3.0), 0.95


def worley(seed, g, wx=0.0, wy=0.0):
    """tileable cellular noise on a g x g jittered grid: distance to nearest and second nearest point, nearest cell id"""
    r = np.random.default_rng(seed)
    jit = r.random((g, g, 2))
    yy, xx = np.mgrid[0:S, 0:S] / S * g
    xx = xx + wx * g; yy = yy + wy * g
    ci, cj = np.floor(xx).astype(int), np.floor(yy).astype(int)
    d1 = np.full((S, S), 9.0); d2 = np.full((S, S), 9.0); idn = np.zeros((S, S), int)
    for oy in (-1, 0, 1):
        for ox in (-1, 0, 1):
            ni, nj = (ci + ox) % g, (cj + oy) % g
            px = ci + ox + jit[nj, ni, 0]; py = cj + oy + jit[nj, ni, 1]
            d = np.hypot(xx - px, yy - py)
            closer = d < d1
            d2 = np.where(closer, d1, np.minimum(d2, d))
            idn = np.where(closer, nj * g + ni, idn)
            d1 = np.where(closer, d, d1)
    return d1, d2, idn


def rock():
    # angular plates (each cell of a cellular pattern tilted its own way), cracks between them, fine grain and lichen
    r = np.random.default_rng(37)
    hgt = np.zeros((S, S), np.float32); crack = np.zeros((S, S), np.float32)
    warp_x = (spectral(34, 2.4, 2, 20) - 0.5) * 0.12; warp_y = (spectral(35, 2.4, 2, 20) - 0.5) * 0.12
    for g, w, cw, seed in [(4, 0.5, 0.9, 31), (9, 0.3, 0.35, 32), (19, 0.2, 0.0, 33)]:
        d1, d2, idn = worley(seed, g, warp_x, warp_y)
        tilt = r.normal(0, 1, (g * g, 2))
        yy, xx = np.mgrid[0:S, 0:S] / S * g
        plate = tilt[idn, 0] * (xx % 1) + tilt[idn, 1] * (yy % 1)
        plate = (plate - plate.min()) / (plate.max() - plate.min())
        edge = np.clip((d2 - d1) * 4, 0, 1)
        hgt += w * (plate * 0.6 + edge * 0.4)
        crack = np.maximum(crack, (1 - np.clip((d2 - d1) * 18, 0, 1)) * cw)
    grain = spectral(41, 0.2, 90)
    hgt = np.clip(hgt * 0.85 + grain * 0.15 - crack * 0.25, 0, 1)
    shade = spectral(39, 1.8, 2, 16)
    v = np.clip(hgt * 0.55 + shade * 0.45, 0, 1)
    col = tint(None, v, (54, 50, 45), (128, 122, 112))
    col *= (1 - np.clip(crack, 0, 1) * 0.35)[..., None]
    lichen = (spectral(40, 2.2, 6, 80) > 0.72) & (hgt > 0.5)
    col[lichen] = col[lichen] * 0.6 + np.array([118, 122, 78]) / 255 * 0.4
    return col, hgt, normal_from(blur(hgt, 0.7), 6.0), 0.85


def gravel():
    n1 = spectral(51, 2.0, 1, 20)
    base = tint(None, n1, (70, 64, 56), (110, 102, 90))
    col, peb = pebbles(52, 5200, 1.2, 3.6, [(130, 124, 114), (96, 90, 82), (150, 142, 128), (84, 76, 66)], base)
    hgt = np.clip(peb * 0.9 + n1 * 0.1, 0, 1)
    return col, hgt, normal_from(hgt, 3.5), 0.9


def asphalt():
    n1 = spectral(61, 2.2, 1, 16)
    fine = spectral(62, 0.4, 60)
    base = tint(None, n1 * 0.5 + fine * 0.5, (30, 30, 31), (58, 57, 56))
    col, peb = pebbles(63, 7000, 0.5, 1.2, [(96, 94, 90), (72, 70, 68), (120, 116, 110)], base)
    hgt = np.clip(fine * 0.5 + peb * 0.5, 0, 1)
    return col, hgt, normal_from(hgt, 1.6), 0.82


def concrete():
    n1 = spectral(71, 2.4, 1, 12)
    fine = spectral(72, 0.6, 40)
    col = tint(None, n1 * 0.6 + fine * 0.4, (118, 116, 110), (164, 160, 152))
    stains = spectral(73, 2.6, 2, 20)
    col *= (0.85 + 0.15 * stains)[..., None]
    col, peb = pebbles(74, 6000, 0.4, 1.0, [(100, 98, 92), (176, 172, 164), (136, 132, 124)], col)
    col = col * 0.8 + (col * (0.85 + 0.3 * fine[..., None])) * 0.2
    hgt = np.clip(fine * 0.6 + n1 * 0.2 + peb * 0.2, 0, 1)
    return col, hgt, normal_from(hgt, 1.0), 0.88


def save(name, col, hgt, nrm, rough):
    a = np.dstack([np.clip(col, 0, 1), np.clip(hgt, 0, 1)])
    Image.fromarray((a * 255 + 0.5).astype(np.uint8), "RGBA").save(os.path.join(OUT, name + "_albedo.png"), optimize=True)
    n = np.dstack([nrm[..., 0] * 0.5 + 0.5, nrm[..., 1] * 0.5 + 0.5, nrm[..., 2] * 0.5 + 0.5, np.full((S, S), rough)])
    Image.fromarray((np.clip(n, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA").save(os.path.join(OUT, name + "_normal.png"), optimize=True)


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    for name in LAYERS:
        save(name, *globals()[name]())
        print("wrote", name)
