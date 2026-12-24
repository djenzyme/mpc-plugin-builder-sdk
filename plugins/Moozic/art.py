#!/usr/bin/env python3
"""Moozic - draws all the artwork: the farm, six cows (film strips), page backgrounds, tile and icon.

    python plugins/Moozic/art.py            (needs Pillow; the PNGs are kept with the project, so building does not)

cow_<name>.png is a film strip of 10 frames, 360 x 288 each, the frame numbers used by src/Moozic.cpp:
    0 empty, 1-4 fading in, 5 mouth shut, 6-9 mouth opening.
Each strip is used twice on a page: big for the soloist, smaller for the herd (the MPC stretches a strip to fit).
"""
import math, os, random, sys
HERE = os.path.dirname(os.path.abspath(__file__))
SDK = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(SDK, "tools"))
import skin_art as A
from PIL import Image, ImageChops, ImageDraw, ImageFilter

ASSETS = os.path.join(HERE, "assets")
W, H, S = 360, 288, 3                       # a cow frame, drawn at 3x
INK = (58, 38, 34)
FADE = [0.0, 0.18, 0.42, 0.68, 0.88]


def shade(c, k):
    return tuple(max(0, min(255, int(v * k))) for v in c[:3])


class Pen:
    """Shapes with an ink outline, in frame coordinates."""
    def __init__(self, w=W, h=H, s=S):
        self.s = s
        self.img = Image.new("RGBA", (w * s, h * s), (0, 0, 0, 0))
        self.d = ImageDraw.Draw(self.img)

    def pts(self, p): return [(x * self.s, y * self.s) for x, y in p]

    def poly(self, p, fill, line=3.0, ink=INK):
        q = self.pts(p)
        self.d.polygon(q, fill=fill)
        if line:
            self.d.line(q + [q[0], q[1]], fill=ink, width=int(line * self.s), joint="curve")

    def blob(self, cx, cy, rx, ry, fill, line=3.0, rot=0.0, power=2.0, ink=INK):
        self.poly(oval(cx, cy, rx, ry, rot, power), fill, line, ink)

    def stroke(self, p, colour, width):
        q = self.pts(p)
        self.d.line(q, fill=colour, width=int(width * self.s), joint="curve")
        r = width * self.s / 2
        for x, y in (q[0], q[-1]):
            self.d.ellipse([x - r, y - r, x + r, y + r], fill=colour)

    def inside(self, mask, paint):
        """Paint only inside a mask polygon (patches on a coat)."""
        m = Image.new("L", self.img.size, 0)
        ImageDraw.Draw(m).polygon(self.pts(mask), fill=255)
        lay = Pen(self.img.width // self.s, self.img.height // self.s, self.s)
        paint(lay)
        lay.img.putalpha(ImageChops.multiply(lay.img.getchannel("A"), m))
        self.img.alpha_composite(lay.img)
        self.d = ImageDraw.Draw(self.img)


def oval(cx, cy, rx, ry, rot=0.0, power=2.0, n=72):
    out, c, s = [], math.cos(math.radians(rot)), math.sin(math.radians(rot))
    for i in range(n):
        a = 2 * math.pi * i / n
        x = rx * math.copysign(abs(math.cos(a)) ** (2 / power), math.cos(a))
        y = ry * math.copysign(abs(math.sin(a)) ** (2 / power), math.sin(a))
        out.append((cx + x * c - y * s, cy + x * s + y * c))
    return out


def curve(points, n=14):
    """Catmull-Rom through the points."""
    p = [points[0]] + list(points) + [points[-1]]
    out = []
    for i in range(1, len(p) - 2):
        for k in range(n):
            t = k / n
            out.append(tuple(0.5 * (2 * p[i][j] + (p[i + 1][j] - p[i - 1][j]) * t + (2 * p[i - 1][j] - 5 * p[i][j] + 4 * p[i + 1][j] - p[i + 2][j]) * t * t
                             + (3 * p[i][j] - p[i - 1][j] - 3 * p[i + 1][j] + p[i + 2][j]) * t ** 3) for j in (0, 1)))
    return out + [points[-1]]


# coat, dark patch or shading, muzzle, and what makes each one itself
COWS = {
    "daisy":   dict(coat=(250, 248, 242), patch=(44, 42, 48), muzzle=(247, 176, 178), flip=False, patches=True, horns="small", flower=True, udder=True, bell=(240, 190, 60)),
    "barry":   dict(coat=(62, 56, 64), patch=(40, 36, 44), muzzle=(140, 118, 122), flip=False, horns="bull", ring=True, bulk=1.16, brow=True, ink=(24, 20, 26)),
    "hamish":  dict(coat=(206, 116, 48), patch=(166, 84, 32), muzzle=(236, 170, 140), flip=False, horns="long", shaggy=True),
    "clover":  dict(coat=(190, 134, 84), patch=(150, 98, 58), muzzle=(90, 66, 62), flip=True, horns=None, lashes=True, udder=True, blaze=True, clover=True),
    "dot":     dict(coat=(252, 238, 214), patch=(196, 112, 62), muzzle=(250, 186, 180), flip=True, horns=None, calf=True, dots=True, bell=(226, 70, 70)),
    "mildred": dict(coat=(196, 200, 212), patch=(150, 156, 174), muzzle=(226, 178, 184), flip=True, horns="crooked", glasses=True, scarf=(200, 48, 74), udder=True, patches=True),
}


def draw_cow(name, mouth):
    c = COWS[name]
    ink = c.get("ink", INK)
    coat, patch = c["coat"], c["patch"]
    calf, bulk = c.get("calf"), c.get("bulk", 1.0)
    P = Pen()
    ground = 276
    # proportions
    if calf: bx, by, brx, bry, leg = 214, 196, 74, 41, 14
    else:    bx, by, brx, bry, leg = 224, 172, 104, 58 * (bulk * .5 + .5), 17 * bulk
    hx, hy, hs = (118, 142, 0.92) if calf else (104, 112, 1.0 * (bulk * .4 + .6))
    lift = mouth * 9                                             # the head goes up for a good moo
    hy -= lift
    # soft shadow on the grass
    sh = Image.new("RGBA", P.img.size, (0, 0, 0, 0))
    ImageDraw.Draw(sh).ellipse([(bx - brx * 1.12) * S, (ground - 11) * S, (bx + brx * 1.08) * S, (ground + 9) * S], fill=(22, 60, 24, 105))
    P.img.alpha_composite(sh.filter(ImageFilter.GaussianBlur(5 * S))); P.d = ImageDraw.Draw(P.img)
    # tail
    tx, ty = bx + brx * 0.93, by - bry * 0.45
    tail = curve([(tx, ty), (tx + 17, ty + 12), (tx + 15, ty + 46), (tx + 19, ty + (62 if calf else 82))])
    P.stroke(tail, ink, 11); P.stroke(tail, shade(coat, 0.93), 5.5)
    P.blob(tail[-1][0], tail[-1][1] + 6, 8, 14, patch, 3, 8, ink=ink)
    # legs: far pair darker
    hoof = shade(patch, 0.7) if name != "barry" else (30, 26, 32)
    top = by + bry * 0.35
    for lx, far in ((bx - brx * .42, 1), (bx + brx * .80, 1), (bx - brx * .70, 0), (bx + brx * .56, 0)):
        col = shade(coat, 0.8 if far else 1.0); g = ground - (6 if far else 0)
        P.poly([(lx - leg * .62, top), (lx + leg * .62, top), (lx + leg * .5, g), (lx - leg * .5, g)], col, 3, ink)
        P.poly([(lx - leg * .55, g - 13), (lx + leg * .55, g - 13), (lx + leg * .62, g), (lx - leg * .62, g)], hoof, 3, ink)
    if c.get("udder"):
        P.blob(bx + brx * .30, by + bry * .92, 25, 17, (246, 176, 176), 3, ink=ink)
        for dx in (-9, 8): P.blob(bx + brx * .30 + dx, by + bry * .92 + 15, 4.5, 7, (240, 156, 160), 2.4, ink=ink)
    # body
    body = oval(bx, by, brx, bry, 0, 2.7)
    P.poly(body, coat, 3.4, ink)

    def coat_paint(L):
        L.blob(bx, by + bry * 1.05, brx * 1.1, bry * .62, shade(coat, 0.86), 0)          # shaded belly
        if c.get("patches"):
            for x, y, rx, ry, r in ((-.42, -.35, .36, .60, 12), (.25, -.72, .34, .52, -8), (.78, .10, .30, .58, 10), (.12, .55, .19, .30, 30)):
                L.blob(bx + brx * x, by + bry * y, brx * rx, bry * ry, patch, 0, r, 2.4)
        if c.get("dots"):
            for x, y, r in ((.02, -.62, 9), (.12, -.10, 11), (.45, -.55, 14), (.70, .10, 11), (-.05, .55, 8), (.32, .40, 7)):
                L.blob(bx + brx * x, by + bry * y, r, r * .9, patch, 0)
        if c.get("shaggy"):
            rnd = random.Random(5)
            for _ in range(130):
                x, y = bx + rnd.uniform(-1, 1) * brx, by + rnd.uniform(-1, 1) * bry
                L.stroke(curve([(x, y), (x + 4, y + 11), (x + rnd.uniform(-3, 3), y + 24)], 5), rnd.choice([patch, shade(coat, 1.13), shade(coat, .9)]), 2.6)
        if name in ("barry", "clover"):
            L.blob(bx - brx * .1, by - bry * .85, brx * .75, bry * .26, shade(coat, 1.22), 0, -2)
    P.inside(body, coat_paint)
    P.d.line(P.pts(body + body[:2]), fill=ink, width=int(3.4 * S), joint="curve")
    if c.get("shaggy"):                                                                   # fringe of hair under the belly
        for i in range(16):
            x = bx - brx * .82 + i * brx * .108; y = by + bry * (.80 + .17 * math.sin(math.pi * i / 15))
            P.poly([(x - 8, y - 9), (x + 8, y - 9), (x + 1, y + 17 + (i % 3) * 4)], patch if i % 2 else coat, 0)

    def h(x, y): return (hx + x * hs, hy + y * hs)

    # neck
    nx, ny = bx - brx * .62, by - bry * .20
    neck = [h(-22, 12), h(28, -22), (nx + 34, by - bry * .92), (nx + 26, by + bry * .55), (nx - 16, by + bry * .62)]
    P.poly(curve(neck + [neck[0]], 8), coat, 3.2, ink)
    P.inside(curve(neck + [neck[0]], 8), lambda L: L.blob(nx + 6, by + bry * .7, 48, 26, shade(coat, .86), 0))
    P.blob(nx + 34, by - bry * .12, 26, bry * .55, shade(coat, 1.0), 0)
    if c.get("patches"): P.blob(nx + 32, by - bry * .28, 22, bry * .42, patch, 0, 12)
    # bell or scarf
    if c.get("scarf"):
        P.poly(curve([h(-34, 38), h(0, 54), h(40, 34), h(48, 48), h(4, 74), h(-38, 54), h(-34, 38)], 8), c["scarf"], 3, ink)
        P.poly([h(30, 52), h(50, 46), h(58, 84), h(38, 88)], shade(c["scarf"], .85), 3, ink)
    if c.get("bell"):
        P.stroke(curve([h(-26, 44), h(4, 62), h(36, 40)], 8), ink, 13); P.stroke(curve([h(-26, 44), h(4, 62), h(36, 40)], 8), (150, 60, 44), 7)
        b = h(8, 76)
        P.poly([(b[0] - 9, b[1] - 13), (b[0] + 9, b[1] - 13), (b[0] + 14, b[1] + 11), (b[0] - 14, b[1] + 11)], c["bell"], 3, ink)
        P.blob(b[0], b[1] + 14, 4.5, 4.5, shade(c["bell"], .7), 2.4, ink=ink)

    # horns behind the head
    bone = (240, 226, 196)
    def horn(pts, w0):
        q = curve(pts, 12); n = len(q); L, R = [], []
        for i, (x, y) in enumerate(q):
            x2, y2 = q[min(i + 1, n - 1)]; x1, y1 = q[max(i - 1, 0)]
            dx, dy = x2 - x1, y2 - y1; m = math.hypot(dx, dy) or 1; w = w0 * (1 - i / (n - 1)) ** .7 + .8
            L.append((x - dy / m * w, y + dx / m * w)); R.append((x + dy / m * w, y - dx / m * w))
        P.poly(L + R[::-1], bone, 3, ink)
        P.poly([L[-6], L[-1], R[-1], R[-6]], shade(bone, .55), 0)
    k = c.get("horns")
    if k == "small":
        horn([h(-24, -40), h(-36, -54), h(-34, -70)], 7); horn([h(24, -40), h(36, -54), h(34, -70)], 7)
    elif k == "bull":
        horn([h(-28, -36), h(-60, -46), h(-66, -74)], 11); horn([h(28, -36), h(60, -46), h(66, -74)], 11)
    elif k == "long":
        horn([h(-26, -36), h(-70, -34), h(-92, -72)], 9); horn([h(26, -36), h(72, -38), h(96, -78)], 9)
    elif k == "crooked":
        horn([h(-24, -38), h(-42, -52), h(-38, -72)], 7); horn([h(24, -38), h(46, -40), h(58, -26)], 7)
    # ears
    ear = 1.25 if calf else 1.0
    for sx in (-1, 1):
        col = patch if (c.get("patches") and sx > 0) or c.get("dots") else coat
        droop = 14 + 5 * mouth
        P.blob(*h(sx * 50, -20), 25 * hs * ear, 12.5 * hs * ear, shade(col, .95), 3, sx * droop, ink=ink)
        P.blob(*h(sx * 51, -19), 15 * hs * ear, 6.5 * hs * ear, (236, 160, 158) if name != "barry" else (120, 92, 98), 0, sx * droop)
    # lower jaw and the inside of the mouth: slides down as it opens
    gape = mouth * 40 * hs
    mz = c["muzzle"]
    if mouth > 0:
        P.blob(hx, hy + 42 * hs + gape, 29 * hs, 17 * hs, shade(mz, .9), 3.2, 0, 2.4, ink)
        P.poly(oval(hx, hy + 38 * hs + gape * .52, 25 * hs, 9 * hs + gape * .56, 0, 2.3), (110, 28, 40), 3, ink)
        inner = oval(hx, hy + 38 * hs + gape * .52, 25 * hs, 9 * hs + gape * .56, 0, 2.3)
        P.inside(inner, lambda L: L.blob(hx + 1, hy + 50 * hs + gape * 1.02, 17 * hs, 8 + gape * .34, (238, 112, 122), 0))
        if mouth > .4:
            P.poly([(hx - 14 * hs, hy + 35 * hs + gape * .98), (hx + 14 * hs, hy + 35 * hs + gape * .98), (hx + 12 * hs, hy + 42 * hs + gape * .98), (hx - 12 * hs, hy + 42 * hs + gape * .98)], (252, 248, 236), 1.6, ink)
    # face
    face = curve([h(-30, -38), h(0, -48), h(30, -38), h(37, -12), h(28, 20), h(24, 40), h(0, 46), h(-24, 40), h(-28, 20), h(-37, -12), h(-30, -38)], 8)
    P.poly(face, coat, 3.2, ink)

    def face_paint(L):
        if c.get("patches"): L.blob(*h(26, -22), 25 * hs, 33 * hs, patch, 0, 12)
        if name == "daisy": L.blob(*h(-32, -26), 17 * hs, 27 * hs, patch, 0, -14)
        if c.get("dots"): L.blob(*h(20, -14), 19 * hs, 21 * hs, patch, 0)
        if c.get("blaze"): L.blob(*h(0, -20), 9 * hs, 44 * hs, (250, 236, 214), 0)
        if name == "barry": L.blob(*h(0, -44), 26 * hs, 12 * hs, shade(coat, 1.25), 0)
    P.inside(face, face_paint)
    P.d.line(P.pts(face + face[:2]), fill=ink, width=int(3.2 * S), joint="curve")
    # muzzle
    P.blob(hx, hy + 32 * hs, 36 * hs, 20 * hs, mz, 3.2, 0, 2.5, ink)
    P.blob(hx - 5 * hs, hy + 22 * hs, 20 * hs, 5 * hs, shade(mz, 1.12), 0)
    for sx in (-1, 1): P.blob(hx + sx * 15 * hs, hy + 30 * hs, 5 * hs, 6.5 * hs, shade(mz, .5), 0, sx * 18)
    if mouth == 0: P.stroke(curve([h(-17, 43), h(0, 47), h(17, 43)], 8), ink, 2.6)
    if c.get("ring"):
        P.d.arc([(hx - 12 * hs) * S, (hy + 30 * hs) * S, (hx + 12 * hs) * S, (hy + 56 * hs) * S], -20, 200, fill=ink, width=8 * S)
        P.d.arc([(hx - 11 * hs) * S, (hy + 31 * hs) * S, (hx + 11 * hs) * S, (hy + 55 * hs) * S], -20, 200, fill=(236, 190, 70), width=4 * S)
    # eyes: they squeeze shut on a loud moo
    ex = 17 * hs; ey = hy - 12 * hs; big = 1.25 if calf else 1.0
    for sx in (-1, 1):
        x = hx + sx * ex
        dark = (c.get("patches") and (sx > 0 or name == "daisy")) or name == "barry"
        if mouth > .8:
            P.stroke(curve([(x - 9 * hs, ey + 3), (x, ey - 5), (x + 9 * hs, ey + 3)], 8), (250, 248, 244) if dark else ink, 3.4)
        else:
            P.blob(x, ey, 9.5 * hs * big, (12 - 4 * mouth) * hs * big, (255, 255, 255), 2.4, ink=ink)
            P.blob(x - 1.5, ey + 1.5, 5.2 * hs * big, (7 - 2 * mouth) * hs * big, (34, 24, 26), 0)
            P.blob(x + .8, ey - 2, 2 * hs * big, 2.2 * hs * big, (255, 255, 255), 0)
        if c.get("lashes"):
            for a in (0, 1, 2): P.stroke([(x + sx * (6 + a * 3) * hs, ey - (9 - a * 3) * hs), (x + sx * (11 + a * 3.4) * hs, ey - (15 - a * 4) * hs)], ink, 2.4)
        if c.get("brow"): P.stroke([(x - sx * 9 * hs, ey - 7 * hs), (x + sx * 11 * hs, ey - 15 * hs)], (24, 20, 26), 5)
    if c.get("glasses"):
        for sx in (-1, 1):
            P.d.ellipse([(hx + sx * ex - 14 * hs) * S, (ey - 14 * hs) * S, (hx + sx * ex + 14 * hs) * S, (ey + 14 * hs) * S], outline=(40, 110, 130), width=int(3.4 * S))
        P.stroke([(hx - 4, ey - 1), (hx + 4, ey - 1)], (40, 110, 130), 3.4)
    # hair on top
    if c.get("shaggy"):
        rnd = random.Random(9)
        for i in range(15):
            x = -28 + i * 4
            P.stroke(curve([h(x * .55, -48), h(x, -26), h(x * 1.12 + rnd.uniform(-3, 3), 4 + rnd.uniform(-7, 7))], 7), patch if i % 2 else shade(coat, 1.1), 5.6)
    elif not c.get("scarf"):
        for dx in (-10, 0, 10): P.blob(*h(dx, -46), 8 * hs, 10 * hs, patch if name != "daisy" else (250, 248, 242), 2.4, dx * 2, ink=ink)
    if c.get("scarf"):
        P.poly(curve([h(-40, -20), h(-30, -50), h(0, -60), h(30, -50), h(40, -20), h(30, -34), h(0, -42), h(-30, -34), h(-40, -20)], 7), c["scarf"], 3, ink)
        for x, y in ((-20, -46), (0, -51), (20, -46)): P.blob(*h(x, y), 3, 3, (255, 240, 220), 0)
    if c.get("flower"):
        fx, fy = h(33, -44)
        for a in range(8): P.blob(fx + 8.5 * math.cos(a * math.pi / 4), fy + 8.5 * math.sin(a * math.pi / 4), 5.6, 4, (255, 255, 255), 1.4, a * 45, ink=(150, 150, 160))
        P.blob(fx, fy, 5.4, 5.4, (250, 200, 50), 1.6, ink=(180, 120, 20))
    if c.get("clover"):
        x, y = h(-30, 47 + gape * .1)
        P.stroke([h(-12, 42), (x, y)], (52, 124, 46), 3)
        for a in (90, 210, 330): P.blob(x - 5 + 6 * math.cos(math.radians(a)), y + 6 * math.sin(math.radians(a)), 6, 6, (74, 168, 62), 1.8, ink=(36, 92, 36))
    img = P.img.resize((W, H), Image.LANCZOS)
    return img.transpose(Image.FLIP_LEFT_RIGHT) if c["flip"] else img


def faded(img, k):
    out = img.copy(); out.putalpha(out.getchannel("A").point(lambda v: int(v * k))); return out


def strips():
    first = {}
    for name in COWS:
        shut = draw_cow(name, 0.0)
        frames = [faded(shut, k) for k in FADE] + [shut] + [draw_cow(name, m) for m in (0.28, 0.52, 0.76, 1.0)]
        A.film_strip(frames, os.path.join(ASSETS, "cow_%s.png" % name))
        first[name] = (shut, frames[-1])
    return first


# ---- the farm ----------------------------------------------------------------------------------------------------
def farm(w=1280, h=628, horizon=212):
    s = 2
    img = Image.new("RGB", (w * s, h * s))
    d = ImageDraw.Draw(img)
    def lerp(a, b, t): return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))
    for y in range(h * s):
        t = y / (horizon * 1.12 * s)
        d.line([(0, y), (w * s, y)], fill=lerp((74, 160, 222), (206, 234, 242), min(1, t)))
    rnd = random.Random(3)
    sun = Image.new("RGB", img.size, (0, 0, 0)); ImageDraw.Draw(sun).ellipse([1010 * s, 14 * s, 1210 * s, 214 * s], fill=(120, 100, 40))
    img = ImageChops.add(img, sun.resize((w // 2, h // 2)).filter(ImageFilter.GaussianBlur(22)).resize(img.size)); d = ImageDraw.Draw(img)
    d.ellipse([1072 * s, 50 * s, 1146 * s, 124 * s], fill=(255, 236, 142))
    def cloud(cx, cy, k):
        for dx, dy, r in ((-48, 6, 20), (-22, -8, 28), (10, -14, 33), (40, -2, 25), (62, 9, 16)):
            d.ellipse([(cx + dx * k - r * k) * s, (cy + dy * k - r * k) * s, (cx + dx * k + r * k) * s, (cy + dy * k + r * k) * s], fill=(255, 255, 255))
        d.rounded_rectangle([(cx - 66 * k) * s, (cy + 4 * k) * s, (cx + 76 * k) * s, (cy + 26 * k) * s], int(11 * k * s), fill=(255, 255, 255))
    cloud(180, 62, 1.0); cloud(560, 44, .72); cloud(880, 86, .85)
    def hill(base, amp, wave, ph, col):
        pts = [(x * s, (base + amp * math.sin(x / wave + ph) + amp * .4 * math.sin(x / wave * 2.3 + ph * 2)) * s) for x in range(0, w + 9, 8)]
        d.polygon(pts + [(w * s, h * s), (0, h * s)], fill=col); return pts
    hill(166, 20, 150, .4, (142, 190, 150)); hill(186, 15, 190, 2.2, (118, 182, 112))
    # patchwork of far fields
    for x, ww, c in ((60, 170, (214, 200, 96)), (420, 130, (160, 200, 96)), (930, 190, (206, 186, 84))):
        d.polygon([(x * s, 206 * s), ((x + ww * .8) * s, 198 * s), ((x + ww) * s, 222 * s), ((x - 20) * s, 226 * s)], fill=c)
    # trees
    for x, y, r in ((36, 190, 24), (74, 198, 19), (1180, 196, 24), (1222, 190, 29), (1262, 200, 21), (640, 200, 13), (664, 203, 11)):
        d.rectangle([(x - 3) * s, y * s, (x + 3) * s, (y + r + 10) * s], fill=(110, 76, 50))
        for dx, dy, k, c in ((0, 0, 1, (62, 130, 62)), (-.35, -.25, .62, (84, 156, 76))):
            d.ellipse([(x + dx * r - r * k) * s, (y + dy * r - r * k) * s, (x + dx * r + r * k) * s, (y + dy * r + r * k) * s], fill=c)
    # barn and silo
    bx, by = 262, 128
    d.rounded_rectangle([(bx + 134) * s, (by - 6) * s, (bx + 170) * s, (by + 98) * s], 17 * s, fill=(196, 202, 210)); d.rectangle([(bx + 134) * s, (by + 40) * s, (bx + 170) * s, (by + 98) * s], fill=(196, 202, 210))
    d.rectangle([(bx + 158) * s, (by + 14) * s, (bx + 170) * s, (by + 98) * s], fill=(168, 176, 188))
    d.polygon([(p[0] * s, p[1] * s) for p in ((bx, by + 34), (bx + 18, by + 8), (bx + 62, by - 14), (bx + 106, by + 8), (bx + 124, by + 34), (bx + 124, by + 98), (bx, by + 98))], fill=(190, 52, 46))
    d.line([(p[0] * s, p[1] * s) for p in ((bx - 7, by + 40), (bx + 15, by + 6), (bx + 62, by - 17), (bx + 109, by + 6), (bx + 131, by + 40))], fill=(96, 62, 58), width=8 * s, joint="curve")
    d.rectangle([(bx + 38) * s, (by + 46) * s, (bx + 86) * s, (by + 98) * s], fill=(142, 34, 34), outline=(250, 240, 230), width=3 * s)
    d.line([((bx + 38) * s, (by + 46) * s), ((bx + 86) * s, (by + 98) * s)], fill=(250, 240, 230), width=3 * s); d.line([((bx + 86) * s, (by + 46) * s), ((bx + 38) * s, (by + 98) * s)], fill=(250, 240, 230), width=3 * s)
    d.rectangle([(bx + 51) * s, (by + 8) * s, (bx + 73) * s, (by + 28) * s], fill=(72, 34, 36), outline=(250, 240, 230), width=3 * s)
    # the field
    for y in range(horizon * s, h * s):
        t = (y / s - horizon) / (h - horizon)
        d.line([(0, y), (w * s, y)], fill=lerp((142, 206, 92), (58, 142, 58), t ** .8))
    for i, y in enumerate((236, 268, 312, 372, 448)):                                # mown stripes, wider as they come closer
        lay = Image.new("RGBA", img.size, (0, 0, 0, 0)); hh = 11 + i * 9
        ImageDraw.Draw(lay).polygon([(x * s, (y + 7 * math.sin(x / 210 + i)) * s) for x in range(0, w + 9, 8)] + [(x * s, (y + hh + 7 * math.sin(x / 210 + i)) * s) for x in range(w + 8, -9, -8)], fill=(255, 255, 170, 26))
        img = Image.alpha_composite(img.convert("RGBA"), lay).convert("RGB")
    d = ImageDraw.Draw(img)
    # far fence
    for x in range(-10, w + 40, 62):
        d.rounded_rectangle([x * s, 206 * s, (x + 7) * s, 238 * s], 2 * s, fill=(246, 240, 226))
    for y in (213, 225): d.rectangle([0, y * s, w * s, (y + 4) * s], fill=(236, 228, 210))
    # grass and flowers
    for _ in range(620):
        y = horizon + 34 + (h - horizon - 34) * rnd.random() ** .8; k = .45 + (y - horizon) / (h - horizon); x = rnd.uniform(0, w)
        col = rnd.choice([(44, 122, 50), (112, 188, 74), (78, 160, 62)])
        for dx in (-3, 0, 3): d.line([(x * s, y * s), ((x + dx * k) * s, (y - 9 * k) * s)], fill=col, width=int(max(2, 2 * k)))
    for _ in range(95):
        y = horizon + 44 + (h - horizon - 50) * rnd.random(); k = 1.2 + 2.2 * (y - horizon) / (h - horizon); x = rnd.uniform(0, w)
        col = rnd.choice([(255, 255, 255), (255, 214, 70), (246, 130, 160)])
        for a in range(5): d.ellipse([(x + k * math.cos(a * 1.257) - k * .72) * s, (y + k * math.sin(a * 1.257) - k * .72) * s, (x + k * math.cos(a * 1.257) + k * .72) * s, (y + k * math.sin(a * 1.257) + k * .72) * s], fill=col)
        d.ellipse([(x - k * .6) * s, (y - k * .6) * s, (x + k * .6) * s, (y + k * .6) * s], fill=(236, 150, 40))
    return img.resize((w, h), Image.LANCZOS).convert("RGBA")


def board(img, rect, title=None, radius=14):
    """A dark wooden board for the controls (light text on it keeps well over 4.5:1 contrast)."""
    x, y, w, h = [int(v) for v in rect]; s = 2
    lay = Image.new("RGBA", (w * s, h * s), (0, 0, 0, 0)); d = ImageDraw.Draw(lay); rnd = random.Random(x + y)
    d.rounded_rectangle([0, 0, w * s - 1, h * s - 1], radius * s, fill=(54, 34, 26, 255))
    grain = Image.new("RGBA", lay.size, (0, 0, 0, 0)); g = ImageDraw.Draw(grain)
    for yy in range(4, h * s, 7):
        ph, am = rnd.uniform(0, 6), rnd.uniform(1, 4)
        g.line([(xx, yy + am * math.sin(xx / 170 + ph)) for xx in range(0, w * s, 16)], fill=rnd.choice([(74, 47, 35, 130), (40, 25, 20, 130)]), width=2)
    m = lay.getchannel("A"); grain.putalpha(ImageChops.multiply(grain.getchannel("A"), m)); lay.alpha_composite(grain)
    d = ImageDraw.Draw(lay); d.rounded_rectangle([1, 1, w * s - 2, h * s - 2], radius * s, outline=(142, 98, 62, 255), width=5)
    for cx, cy in ((13, 13), (w - 13, 13), (13, h - 13), (w - 13, h - 13)): d.ellipse([(cx - 3.5) * s, (cy - 3.5) * s, (cx + 3.5) * s, (cy + 3.5) * s], fill=(178, 170, 160))
    shadow = Image.new("RGBA", img.size, (0, 0, 0, 0)); ImageDraw.Draw(shadow).rounded_rectangle([x, y + 5, x + w, y + h + 5], radius, fill=(10, 30, 10, 120))
    img.alpha_composite(shadow.filter(ImageFilter.GaussianBlur(5)))
    img.alpha_composite(lay.resize((w, h), Image.LANCZOS), (x, y))


def sign(img, text, x, y, w=150, h=30):
    c = A.Canvas(w, h); c.panel((1, 1, w - 2, h - 2), 7, fill="ffe9c98e", outline="ff6a4326", width=2)
    c.text(text, w / 2, h / 2 - 1, 22, "ff3a2016", "Bold", "mm", spacing=1.5); img.alpha_composite(c.image(), (int(x), int(y)))


def pages():
    f = farm()
    p1 = f.copy(); board(p1, A.row_rect(3)); p1.convert("RGB").save(os.path.join(ASSETS, "page_farm.png"))
    for name, titles in (("page_moo", ("THE VOICE", "THE MOO")), ("page_play", ("PLAYING", "THE HERD"))):
        p = f.copy()
        # the same farm seen from further up the hill: shift the field down so cows fit under the boards
        p.paste(f.crop((0, 330, 1280, 628)).resize((1280, 330), Image.LANCZOS), (0, 298))
        for r, t in enumerate(titles):
            board(p, A.row_rect(r)); sign(p, t, 34 if r == 0 else 34, A.SLOT_Y[r] - 27)
        p.convert("RGB").save(os.path.join(ASSETS, name + ".png"))
    return f


def tile_and_icon(f, cows):
    out = os.path.join(HERE, "browser_images"); os.makedirs(out, exist_ok=True)
    k = 4; big = f.resize((1280 * 2, 628 * 2), Image.LANCZOS)
    t = Image.new("RGBA", (270 * k, 110 * k)); t.paste(big.crop((560, 180, 560 + 1080, 180 + 440)), (0, 0))
    t = Image.blend(t, Image.new("RGBA", t.size, (30, 90, 60, 255)), .12)
    cow = cows["daisy"][1].resize((int(W * 1.75), int(H * 1.75)), Image.LANCZOS)
    t.alpha_composite(cow, (-86, -20))
    font = A.font(74 * k * .86, "Black"); L = Image.new("RGBA", t.size, (0, 0, 0, 0)); d = ImageDraw.Draw(L)
    word = "Moozic"; tw = d.textlength(word, font=font); x = (270 * k - tw) / 2 + 26 * k / 2; y = 55 * k
    g = Image.new("L", t.size, 0); ImageDraw.Draw(g).text((x, y), word, font=font, fill=255, anchor="lm", stroke_width=14)
    halo = Image.new("RGBA", t.size, (20, 16, 30, 0)); halo.putalpha(g.filter(ImageFilter.GaussianBlur(13)).point(lambda v: int(v * .8))); t.alpha_composite(halo)
    # white letters with cow patches
    m = Image.new("L", t.size, 0); ImageDraw.Draw(m).text((x, y), word, font=font, fill=255, anchor="lm")
    d.text((x, y), word, font=font, fill=(255, 255, 255, 255), anchor="lm", stroke_width=8, stroke_fill=(40, 30, 36, 255))
    pt = Image.new("RGBA", t.size, (0, 0, 0, 0)); q = ImageDraw.Draw(pt); rnd = random.Random(12)
    for i in range(12): q.polygon(oval(x + tw * (i + .5) / 12 + rnd.uniform(-14, 14), y + rnd.choice([-72, -30, 52, 76]), rnd.uniform(20, 38), rnd.uniform(16, 28), rnd.uniform(0, 90), 2.3), fill=(44, 40, 50, 255))
    pt.putalpha(ImageChops.multiply(pt.getchannel("A"), m)); L.alpha_composite(pt); t.alpha_composite(L)
    mask = Image.new("L", t.size, 0); ImageDraw.Draw(mask).rounded_rectangle([0, 0, t.width - 1, t.height - 1], 4 * k, fill=255); t.putalpha(mask)
    t.resize((270, 110), Image.LANCZOS).save(os.path.join(out, "soundsmode.png"))
    ic = Image.new("RGBA", (256, 256), (112, 196, 92, 255)); ImageDraw.Draw(ic).rectangle([0, 0, 256, 96], fill=(98, 180, 230, 255))
    face = cows["daisy"][0].crop((20, 28, 190, 198)).resize((280, 280), Image.LANCZOS); ic.alpha_composite(face, (0, 0), (0, 0, 256, 256)) if False else ic.paste(face, (-12, 0), face)
    A.track_edit_icon(ic, os.path.join(out, "trackedit.png"))


if __name__ == "__main__":
    os.makedirs(ASSETS, exist_ok=True)
    cows = strips(); f = pages(); tile_and_icon(f, cows)
    print("Moozic art:", ", ".join(sorted(os.listdir(ASSETS))))
