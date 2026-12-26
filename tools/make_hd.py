#!/usr/bin/env python3
"""ANetFLIGHT HD sprites: writes src/hd_data.c and src/hd.h -- one sprite sheet
for SyncTERM's pixel APCs, as a lossless JPEG XL (for SyncTERM builds that
decode JXL) and as a PPM (for the rest), with a PBM mask for both: SyncTERM
ignores a JXL's alpha.
Needs Pillow, cjxl and djxl (libjxl-tools), and the DejaVu fonts.

  python3 tools/make_hd.py [--png sheet.png]

Sheet pixels are screen pixels: an 8x16 text cell is 8 x 16 of them, and one
pixel of the flight view (a half block) is 8 x 8.  There is a sheet like
that for each size of cell SyncTERM's screen modes have (CELLS): the same art,
sampled so that it covers the same cells.

The art is original:
  - an instrument panel: airspeed (one face per aircraft, its own arcs),
    attitude, altimeter, climb, compass, the approach needles and RPM;
    64 x 64 each.  Needles come in 17 steps over a quarter turn; the game
    mirrors them for the other three quarters.  The attitude ball is a set
    of tall strips, one per 5 degrees of bank, that the game slides behind
    the face for pitch.
  - the cowling in front of the pilot, per aircraft, and the marks over
    the view;
  - the three aircraft from the side, nose up and down, for the side view
    (and, twice the size, the briefing);
  - the title, and wings for a good landing.

Everything is drawn at several times the size and shrunk, so edges are
smooth.  Edge pixels are
blended over a dark gray and the mask keeps alpha >= 50%.  PPM samples are
BT.709-encoded (SyncTERM decodes them so), the JXL is sRGB."""
import hashlib, math, pathlib, subprocess, sys, tempfile
from PIL import Image, ImageDraw, ImageFilter, ImageFont

SHEET_W = 640
CELLS = [(8, 16),          # 80x25, LCD 80x25, 80x30, 132x37 and others
         (9, 16),          # VGA 80x25
         (8, 14),          # EGA 80x25, 80x28, 132x28, 132x34
         (8, 8)]           # 80x43, 80x50, 80x60, CGA 80x25, 132x50 ...
CELL_W, CELL_H = CELLS[0]  # the one being drawn
def X(w): return max(1, (w * CELL_W * 2 + 8) // 16)      # a width in its pixels
def Y(h): return max(1, (h * CELL_H * 2 + 16) // 32)     # and a height
BACK = (28, 30, 34)                  # what PPM edge pixels are blended over
FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
FONT_C = '/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed-Bold.ttf'
SERIF = '/usr/share/fonts/truetype/dejavu/DejaVuSerif-Bold.ttf'

G = 64                               # a gauge
NEEDLE_STEPS = 16                    # a quarter turn in 16 steps (17 images)
AI_HOLE = 52                         # the attitude window
AI_PX_PER_DEG = 1.6
AI_SHIFT = 48                        # the most the window slides (15 degrees at 60 of bank)
AI_ROLLS = 13                        # 0, 5 .. 60 degrees
SIDE_W, SIDE_H = 112, 64             # an aircraft from the side
PITCHES = list(range(-20, 21, 5))

# must match sim.c g_planes[]: name, main and trim paint, the speeds
WHITE_P, LRED_P = (238, 240, 244), (226, 64, 52)
YELLOW_P, BLUE_P = (250, 206, 52), (40, 74, 168)
PLANES = [
    dict(name='pipit', main=WHITE_P, trim=LRED_P, vso=40, vs1=46, vfe=85, vno=110, vne=145, top=180, high=True, tail='tri', retract=False),
    dict(name='heron', main=YELLOW_P, trim=BLUE_P, vso=34, vs1=41, vfe=90, vno=118, vne=150, top=180, high=True, tail='dragger', retract=False),
    dict(name='swift', main=(232, 70, 60), trim=WHITE_P, vso=55, vs1=63, vfe=110, vno=165, vne=200, top=240, high=False, tail='tri', retract=True),
]


def lerp(a, b, t): return tuple(round(a[i] + (b[i] - a[i]) * t) for i in range(3))
def shade(c, k): return lerp(c, (255, 255, 255), k) if k >= 0 else lerp(c, (0, 0, 0), -k)
def rgba(c, a=255): return (c[0], c[1], c[2], a)


class Canvas:
    """drawn k times the size, in pixel units of the final image"""
    def __init__(s, w, h, k=6):
        s.k, s.w, s.h = k, w, h
        s.im = Image.new('RGBA', (w * k, h * k), (0, 0, 0, 0))
        s.d = ImageDraw.Draw(s.im)
    def P(s, pts): return [(x * s.k, y * s.k) for x, y in pts]
    def _d(s, a):
        """a translucent stroke goes on its own layer and is blended in:
        ImageDraw on an RGBA image replaces pixels, alpha and all"""
        if a >= 255: return s.d, None
        layer = Image.new('RGBA', s.im.size, (0, 0, 0, 0))
        return ImageDraw.Draw(layer), layer
    def _blend(s, layer):
        if layer is not None: s.im.alpha_composite(layer); s.d = ImageDraw.Draw(s.im)
    def poly(s, pts, col, a=255):
        d, L = s._d(a); d.polygon(s.P(pts), fill=rgba(col, a)); s._blend(L)
    def ellipse(s, x0, y0, x1, y1, col, a=255, outline=None, width=0):
        d, L = s._d(a)
        d.ellipse([x0 * s.k, y0 * s.k, x1 * s.k, y1 * s.k], fill=rgba(col, a) if col else None,
                  outline=rgba(outline) if outline else None, width=round(width * s.k))
        s._blend(L)
    def circle(s, cx, cy, r, col, a=255, outline=None, width=0): s.ellipse(cx - r, cy - r, cx + r, cy + r, col, a, outline, width)
    def rect(s, x0, y0, x1, y1, col, a=255, r=0):
        box = [x0 * s.k, y0 * s.k, x1 * s.k, y1 * s.k]
        d, L = s._d(a)
        if r: d.rounded_rectangle(box, radius=round(r * s.k), fill=rgba(col, a))
        else: d.rectangle(box, fill=rgba(col, a))
        s._blend(L)
    def line(s, pts, col, width, a=255):
        d, L = s._d(a); d.line(s.P(pts), fill=rgba(col, a), width=max(1, round(width * s.k)), joint='curve'); s._blend(L)
    def arc(s, cx, cy, r, a0, a1, col, width):
        """a0, a1: degrees clockwise from 12 o'clock"""
        s.d.arc([(cx - r) * s.k, (cy - r) * s.k, (cx + r) * s.k, (cy + r) * s.k], a0 - 90, a1 - 90, fill=rgba(col), width=round(width * s.k))
    def text(s, x, y, t, size, col, font=FONT, anchor='mm'):
        f = ImageFont.truetype(font, round(size * s.k))
        s.d.text((x * s.k, y * s.k), t, font=f, fill=rgba(col), anchor=anchor)
    def radial(s, cx, cy, r, inner, outer, a=255):
        """a disc shaded from the middle out"""
        g = Image.new('RGBA', s.im.size, (0, 0, 0, 0))
        gd = ImageDraw.Draw(g)
        n = max(2, round(r * s.k))
        for i in range(n, 0, -1):
            rr = i / s.k
            gd.ellipse([(cx - rr) * s.k, (cy - rr) * s.k, (cx + rr) * s.k, (cy + rr) * s.k], fill=rgba(lerp(inner, outer, (i / n) ** 1.6), a))
        s.im.alpha_composite(g)
    def done(s, size=None): return s.im.resize(size or (X(s.w), Y(s.h)), Image.LANCZOS)


def pol(cx, cy, r, deg):
    a = math.radians(deg)
    return cx + r * math.sin(a), cy - r * math.cos(a)


# ------------------------------------------------------------------ the panel
def bezel(c):
    """the square tile: panel paint, a screwed bezel, a black face"""
    c.rect(0, 0, G, G, (52, 56, 62))
    c.rect(0, 0, G, 1.2, (76, 80, 88)); c.rect(0, G - 1.2, G, G, (30, 32, 36))
    for x, y in ((5, 5), (G - 5, 5), (5, G - 5), (G - 5, G - 5)):
        c.circle(x, y, 1.6, (120, 124, 132)); c.line([(x - 1, y - 1), (x + 1, y + 1)], (60, 62, 68), 0.4)
    c.radial(32, 32, 30.5, (110, 114, 122), (36, 38, 42))
    c.circle(32, 32, 28.2, (14, 15, 18))

def ticks(c, a0, a1, n, r0, r1, col=(236, 236, 236), w=0.9):
    for i in range(n + 1):
        a = a0 + (a1 - a0) * i / n
        c.line([pol(32, 32, r0, a), pol(32, 32, r1, a)], col, w)

def face_asi(c, p):
    bezel(c)
    top = p['top']
    ang = lambda kt: -150 + 300 * kt / top          # 0 kt at 7 o'clock, top speed at 5
    c.arc(32, 32, 25.5, ang(p['vso']), ang(p['vfe']), (236, 236, 236), 1.6)       # white: flaps
    c.arc(32, 32, 23.6, ang(p['vs1']), ang(p['vno']), (40, 190, 70), 2.2)          # green: normal
    c.arc(32, 32, 23.6, ang(p['vno']), ang(p['vne']), (240, 200, 40), 2.2)         # yellow: smooth air only
    c.line([pol(32, 32, 21.5, ang(p['vne'])), pol(32, 32, 27.5, ang(p['vne']))], (230, 40, 40), 1.6)   # red line
    ticks(c, ang(0), ang(top), top // 10, 26.5, 28)
    for kt in range(0, top + 1, 40):
        if kt == 0: continue
        x, y = pol(32, 32, 17.5, ang(kt)); c.text(x, y, str(kt), 5.2, (236, 236, 236), FONT_C)
    c.text(32, 43, 'KNOTS', 3.6, (150, 154, 160))

def face_alt(c):
    bezel(c)
    ticks(c, 0, 360, 50, 26.3, 28)
    ticks(c, 0, 360, 10, 24.5, 28, w=1.3)
    for i in range(10):
        x, y = pol(32, 32, 19.5, i * 36); c.text(x, y, str(i), 6.4, (236, 236, 236))
    c.text(32, 40.5, 'ALT', 3.6, (150, 154, 160)); c.text(32, 23.5, 'x100 FT', 3.0, (150, 154, 160))

def face_vsi(c):
    bezel(c)
    ang = lambda fpm: -90 + 170 * fpm / 2000
    for f in range(-2000, 2001, 500):
        c.line([pol(32, 32, 24.5, ang(f)), pol(32, 32, 28, ang(f))], (236, 236, 236), 1.2)
    for f in (-2000, -1000, 0, 1000, 2000):
        x, y = pol(32, 32, 18.5, ang(f)); c.text(x, y, str(abs(f) // 100) if f else '0', 5.4, (236, 236, 236))
    c.text(38, 26, 'UP', 3.4, (150, 154, 160)); c.text(38, 39, 'DN', 3.4, (150, 154, 160))
    c.text(32, 47, 'CLIMB x100', 2.8, (150, 154, 160))

def face_hdg(c):
    bezel(c)
    ticks(c, 0, 360, 36, 26, 28)
    ticks(c, 0, 360, 12, 24.5, 28, w=1.2)
    for a, t in ((0, 'N'), (90, 'E'), (180, 'S'), (270, 'W')):
        x, y = pol(32, 32, 19.5, a); c.text(x, y, t, 7, (255, 210, 80) if t == 'N' else (236, 236, 236))
    for a in (30, 60, 120, 150, 210, 240, 300, 330):
        x, y = pol(32, 32, 20, a); c.text(x, y, str(a // 10), 4.2, (180, 184, 190))

def face_nav(c):
    bezel(c)
    c.circle(32, 32, 20, None, outline=(90, 94, 100), width=0.6)
    for i in (-2, -1, 1, 2):                         # dots for the needles
        c.circle(32 + i * 8, 32, 1.1, (236, 236, 236)); c.circle(32, 32 + i * 8, 1.1, (236, 236, 236))
    c.circle(32, 32, 2.2, None, outline=(236, 236, 236), width=0.6)
    c.text(32, 52.5, 'APPROACH', 2.8, (150, 154, 160))

def face_tach(c):
    bezel(c)
    ang = lambda rpm: -135 + 270 * rpm / 3000
    c.arc(32, 32, 24.2, ang(2100), ang(2700), (40, 190, 70), 2.4)
    c.line([pol(32, 32, 21.5, ang(2700)), pol(32, 32, 27.5, ang(2700))], (230, 40, 40), 1.6)
    ticks(c, ang(0), ang(3000), 30, 26.5, 28)
    ticks(c, ang(0), ang(3000), 6, 24.5, 28, w=1.2)
    for r in range(0, 3001, 500):
        x, y = pol(32, 32, 18.5, ang(r)); c.text(x, y, str(r // 100), 5, (236, 236, 236), FONT_C)
    c.text(32, 41, 'RPM', 3.6, (150, 154, 160)); c.text(32, 46, 'x100', 2.8, (150, 154, 160))

def face_ai(c):
    """the attitude bezel: a hole in the middle, the bank scale, the little aircraft"""
    bezel(c)
    # cut the hole: everything inside AI_HOLE / 2 goes transparent
    m = Image.new('L', c.im.size, 255)
    r = AI_HOLE / 2 * c.k
    ImageDraw.Draw(m).ellipse([32 * c.k - r, 32 * c.k - r, 32 * c.k + r, 32 * c.k + r], fill=0)
    c.im.putalpha(Image.composite(c.im.getchannel('A'), Image.new('L', c.im.size, 0), m))
    for a in (-60, -30, -20, -10, 10, 20, 30, 60):
        c.line([pol(32, 32, 26.4, a), pol(32, 32, 28.6 if abs(a) in (30, 60) else 27.6, a)], (236, 236, 236), 0.9)
    c.poly([pol(32, 32, 26.2, 0), pol(32, 32, 28.8, -5), pol(32, 32, 28.8, 5)], (255, 255, 255))
    # the aircraft symbol, fixed: wings, a dot, and the bank pointer
    c.line([(13, 33), (25, 33), (28, 36)], (255, 140, 30), 1.6)
    c.line([(51, 33), (39, 33), (36, 36)], (255, 140, 30), 1.6)
    c.circle(32, 33, 1.5, (255, 140, 30))
    c.poly([pol(32, 32, 23.5, 0), pol(32, 32, 20.5, -5), pol(32, 32, 20.5, 5)], (255, 140, 30))

def ai_strip(c, roll):
    """the sky and the ground, banked `roll` degrees right, AI_SHIFT pixels of
    pitch either way of the middle"""
    W, H = AI_HOLE, AI_HOLE + 2 * AI_SHIFT
    cx, cy = W / 2, H / 2
    a = math.radians(roll)
    # the horizon runs along (cos a, -sin a): banked right, its left end rises
    dx, dy = math.cos(a), -math.sin(a)
    nx, ny = -dy, dx                                    # pointing down into the ground... unless flipped
    if ny < 0: nx, ny = -nx, -ny
    far = 400
    sky = [(cx - dx * far, cy - dy * far), (cx + dx * far, cy + dy * far), (cx + dx * far - nx * far, cy + dy * far - ny * far), (cx - dx * far - nx * far, cy - dy * far - ny * far)]
    gnd = [(cx - dx * far, cy - dy * far), (cx + dx * far, cy + dy * far), (cx + dx * far + nx * far, cy + dy * far + ny * far), (cx - dx * far + nx * far, cy - dy * far + ny * far)]
    c.poly(sky, (52, 132, 214)); c.poly(gnd, (142, 92, 50))
    # a little depth: lighter near the horizon
    for k in range(1, 7):
        o = k * 2.2
        c.line([(cx - dx * far - nx * o, cy - dy * far - ny * o), (cx + dx * far - nx * o, cy + dy * far - ny * o)], lerp((52, 132, 214), (120, 178, 232), 1 - k / 7), 2.2, a=120)
        c.line([(cx - dx * far + nx * o, cy - dy * far + ny * o), (cx + dx * far + nx * o, cy + dy * far + ny * o)], lerp((142, 92, 50), (176, 128, 80), 1 - k / 7), 2.2, a=120)
    c.line([(cx - dx * far, cy - dy * far), (cx + dx * far, cy + dy * far)], (250, 250, 250), 0.9)
    for p in (-15, -10, -5, 5, 10, 15):                 # the pitch ladder
        o = p * AI_PX_PER_DEG
        half = 7 if p % 10 == 0 else 4
        x0, y0 = cx - nx * o, cy - ny * o
        c.line([(x0 - dx * half, y0 - dy * half), (x0 + dx * half, y0 + dy * half)], (250, 250, 250), 0.7)

def needle(c, deg, kind):
    """a needle from the middle of a 64x64 gauge, deg clockwise from 12"""
    if kind == 'long':
        tip, tail, w, col = 25.5, 6, 1.7, (250, 250, 250)
    elif kind == 'short':
        tip, tail, w, col = 15.5, 4, 3.0, (250, 250, 250)
    else:                                               # the bearing bug: a yellow wedge at the rim
        c.poly([pol(32, 32, 22, deg), pol(32, 32, 27.5, deg - 7), pol(32, 32, 27.5, deg + 7)], (255, 196, 40))
        return
    a = math.radians(deg)
    ux, uy = math.sin(a), -math.cos(a)
    px, py = -uy, ux
    pts = [(32 + ux * tip, 32 + uy * tip), (32 + ux * (tip - 5) + px * w / 2, 32 + uy * (tip - 5) + py * w / 2),
           (32 - ux * tail + px * w / 2, 32 - uy * tail + py * w / 2), (32 - ux * tail - px * w / 2, 32 - uy * tail - py * w / 2),
           (32 + ux * (tip - 5) - px * w / 2, 32 + uy * (tip - 5) - py * w / 2)]
    c.poly(pts, (10, 10, 12), a=140)                     # a hint of shadow under it
    c.poly([(x + 0.4, y + 0.6) for x, y in pts], (0, 0, 0), a=70)
    c.poly(pts, col)
    c.circle(32, 32, 2.6 if kind == 'long' else 3.2, (60, 62, 68)); c.circle(32, 32, 1.4, (150, 154, 160))

def nav_bar(c, vertical):
    """the approach needles: a bar to slide over the face"""
    if vertical: c.rect(0.4, 0, 2.2, 40, (250, 250, 250)); c.rect(1.0, 0, 1.6, 40, (255, 255, 255))
    else: c.rect(0, 0.4, 40, 2.2, (250, 250, 250))


# ------------------------------------------------------------------ the cockpit
def cowling(c, p):
    """the nose ahead of the pilot: 360 x 48, the view's bottom edge along its foot"""
    W, H = 360, 48
    main, trim = p['main'], p['trim']
    top = [(0, H), (18, 26), (60, 12), (120, 5), (180, 3), (240, 5), (300, 12), (342, 26), (360, H)]
    # the shape, then light from above: a gradient by height, darker at the sides
    m = Image.new('L', c.im.size, 0)
    ImageDraw.Draw(m).polygon(c.P(top), fill=255)
    g = Image.new('RGBA', c.im.size)
    gd = ImageDraw.Draw(g)
    for y in range(c.im.size[1]):
        t = y / c.im.size[1]
        gd.line([(0, y), (c.im.size[0], y)], fill=rgba(shade(main, 0.18 - 0.55 * t)))
    side = Image.new('RGBA', c.im.size, (0, 0, 0, 0))
    sd = ImageDraw.Draw(side)
    for x in range(0, c.im.size[0], 2):
        u = (x / c.im.size[0] - 0.5) * 2
        sd.line([(x, 0), (x, c.im.size[1])], fill=(0, 0, 0, round(110 * u ** 4)), width=2)
    g.alpha_composite(side)
    c.im.paste(g, (0, 0), m)
    # a stripe of trim, the rivets and the seam, a shine
    c.line([(40, 30), (120, 18), (180, 16), (240, 18), (320, 30)], trim, 3.2)
    c.line([(60, 22), (120, 13), (180, 11), (240, 13), (300, 22)], shade(main, 0.6), 1.2, a=150)
    for i in range(1, 12):
        x = 30 + i * 25
        y = 40 - 18 * math.sin(math.pi * (x / 360))
        c.circle(x, y + 3, 0.8, shade(main, -0.45))
    c.line([(180, 3), (180, 48)], shade(main, -0.3), 0.7, a=160)
    # the exhaust stub on the right, the fuel cap on the left
    c.rect(318, 33, 334, 38, (58, 52, 50), r=1.5)
    c.circle(92, 22, 3.2, (150, 154, 160)); c.circle(92, 22, 1.4, (90, 94, 100))
    # the spinner and the hub, peeking over the top
    c.ellipse(168, -2, 192, 12, shade(trim, 0.1)); c.ellipse(172, -1, 182, 6, shade(trim, 0.55), a=200)

def reference(c):
    """the fixed 'wings' straight ahead: -v-"""
    col = (255, 214, 60)
    c.line([(2, 4), (20, 4), (28, 10), (36, 4), (54, 4)], (0, 0, 0), 4.2, a=150)
    c.line([(2, 4), (20, 4), (28, 10), (36, 4), (54, 4)], col, 2.2)

def path_marker(c):
    """where the aircraft is going: a ring with wings and a fin"""
    col = (110, 255, 130)
    for w, cc, a in ((3.6, (0, 40, 10), 170), (1.8, col, 255)):
        c.circle(16, 12, 5, None, outline=cc, width=w)
        c.line([(2, 12), (11, 12)], cc, w, a); c.line([(21, 12), (30, 12)], cc, w, a); c.line([(16, 7), (16, 2)], cc, w, a)


# ------------------------------------------------------------------ the aircraft from the side
def side_plane(c, p, gear=True):
    """facing right, level, in a SIDE_W x SIDE_H frame (center 56, 32)"""
    main, trim = p['main'], p['trim']
    dark = shade(main, -0.35)
    ox, oy = 4, 14                                       # the drawing is laid out on 104 x 36
    def P(pts): return [(ox + x, oy + y) for x, y in pts]
    heron = p['name'] == 'heron'
    swift = p['name'] == 'swift'
    # tail surfaces
    fin = [(6, 4), (16, 4), (24, 15), (6, 15)] if not swift else [(8, 6), (16, 6), (26, 16), (6, 16)]
    c.poly(P(fin), main); c.poly(P([(6, 4), (11, 4), (13, 15), (6, 15)]), trim)
    # fuselage
    if swift:
        body = [(4, 16), (30, 14), (60, 13), (88, 15), (98, 18), (100, 21), (90, 24), (60, 25), (30, 23), (6, 19)]
    elif heron:
        body = [(4, 15), (30, 13), (52, 9), (84, 9), (96, 13), (98, 18), (96, 24), (60, 26), (30, 22), (6, 18)]
    else:
        body = [(4, 16), (30, 14), (54, 10), (82, 10), (94, 14), (97, 19), (94, 23), (60, 25), (30, 22), (6, 19)]
    c.poly(P(body), main)
    c.poly(P([(x, y) for x, y in body if y >= 19] + [(6, 19)]), dark, a=90)        # shade underneath
    # the trim stripe down the side
    c.line(P([(8, 18), (40, 18.5), (90, 19.5)]), trim, 1.6)
    # windows
    if swift:
        c.poly(P([(56, 13), (64, 7), (76, 7), (82, 13)]), (60, 120, 170)); c.poly(P([(60, 12), (65, 8), (70, 8), (70, 12)]), (150, 200, 230), a=200)
    else:
        c.poly(P([(56, 11), (80, 11), (88, 15), (56, 15)]), (60, 120, 170))
        c.poly(P([(58, 11.5), (66, 11.5), (66, 14.5), (58, 14.5)]), (150, 200, 230), a=180)
        c.line(P([(68, 11), (68, 15)]), main, 1)
    # the wing, seen edge on, and its strut
    if p['high']:
        c.poly(P([(46, 7), (84, 7), (86, 9), (48, 10)]), shade(main, -0.1)); c.line(P([(48, 9.5), (84, 8.5)]), trim, 0.8)
        c.line(P([(62, 10), (54, 21)]), shade(main, -0.4), 1.1)
    else:
        c.poly(P([(44, 21), (84, 20), (86, 22), (46, 24)]), shade(main, -0.1)); c.line(P([(46, 23.5), (84, 21.5)]), trim, 0.8)
    # nose: cowling, spinner, the propeller disc
    c.poly(P([(88, 12 if not swift else 15), (97, 14 if not swift else 17), (99, 19), (97, 23), (88, 24)]), shade(main, -0.05))
    c.ellipse(ox + 98, oy + 16.5, ox + 104, oy + 21.5, trim)
    c.ellipse(ox + 101.5, oy + 2, ox + 104, oy + 36, (210, 214, 222), a=60)
    c.line(P([(102.7, 4), (102.7, 34)]), (40, 40, 44), 0.7, a=90)
    # landing gear
    if gear:
        wheel = lambda x, y, r: (c.circle(ox + x, oy + y, r, (20, 20, 22)), c.circle(ox + x, oy + y, r * 0.42, (150, 154, 160)))
        if p['tail'] == 'dragger':                      # big tires up front, a tailwheel
            c.line(P([(70, 24), (74, 31)]), (60, 62, 68), 1.4); wheel(74, 32, 4.2)
            c.line(P([(9, 19), (8, 23)]), (60, 62, 68), 0.9); wheel(8, 24, 1.8)
        else:
            c.line(P([(62, 24), (64, 30)]), (60, 62, 68), 1.4); wheel(64, 31.5, 3)
            c.line(P([(90, 23), (90, 30)]), (60, 62, 68), 1.2); wheel(90, 31.5, 2.5)
            if not swift:
                c.poly(P([(60, 29), (68, 29), (69, 32), (59, 32)]), main, a=230)   # wheel spats
                c.poly(P([(87.5, 29), (92.5, 29), (93, 32), (87, 32)]), main, a=230)

def badge(c, rank):
    """wings for a landing: gold, silver or bronze"""
    col = [(240, 196, 60), (206, 210, 220), (196, 120, 64)][rank]
    for side in (-1, 1):
        for i in range(5):
            y = 12 + i * 3.2
            x0, x1 = 48 + side * 9, 48 + side * (44 - i * 6)
            c.poly([(x0, y), (x1, y - 3 + i * 0.6), (x1 + side * -2, y + 2.6), (x0, y + 3)], shade(col, 0.15 - i * 0.12))
    c.circle(48, 18, 10, shade(col, -0.3)); c.circle(48, 18, 8.4, col)
    c.text(48, 18.5, '★', 10, shade(col, -0.45), font='/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf')

def title_logo(c):
    """ANETFLIGHT in gold over a sky-blue plaque, with a little aircraft"""
    W, H = 480, 144
    c.rect(6, 8, W - 6, H - 8, (14, 34, 92), r=14)
    g = Image.new('RGBA', c.im.size, (0, 0, 0, 0)); gd = ImageDraw.Draw(g)
    for y in range(c.im.size[1]):
        t = y / c.im.size[1]
        gd.line([(0, y), (c.im.size[0], y)], fill=rgba(lerp((40, 92, 176), (12, 30, 82), t)))
    m = Image.new('L', c.im.size, 0)
    ImageDraw.Draw(m).rounded_rectangle([10 * c.k, 12 * c.k, (W - 10) * c.k, (H - 12) * c.k], radius=12 * c.k, fill=255)
    c.im.paste(g, (0, 0), m)
    c.d = ImageDraw.Draw(c.im)
    c.line([(16, 18), (W - 16, 18)], (150, 196, 240), 1.2, a=150)
    # the lettering: a dark drop, then gold shading top to bottom
    f = ImageFont.truetype(SERIF, 52 * c.k)
    text = 'ANETFLIGHT'
    tw = c.d.textlength(text, font=f) / c.k
    x0, y0 = (W - tw) / 2, 38
    c.d.text(((x0 + 3) * c.k, (y0 + 4) * c.k), text, font=f, fill=(4, 10, 30, 220))
    mask = Image.new('L', c.im.size, 0)
    ImageDraw.Draw(mask).text((x0 * c.k, y0 * c.k), text, font=f, fill=255)
    gold = Image.new('RGBA', c.im.size)
    gg = ImageDraw.Draw(gold)
    bb = mask.getbbox()
    for y in range(c.im.size[1]):
        t = 0 if not bb else min(1, max(0, (y - bb[1]) / max(1, bb[3] - bb[1])))
        col = lerp((255, 250, 214), (246, 200, 70), t / 0.5) if t < 0.5 else lerp((246, 200, 70), (176, 110, 24), (t - 0.5) / 0.5)
        gg.line([(0, y), (c.im.size[0], y)], fill=rgba(col))
    c.im.paste(gold, (0, 0), mask)
    c.d = ImageDraw.Draw(c.im)
    # a vapor trail and a little aircraft climbing over the name
    c.line([(40, 122), (150, 112), (300, 104), (410, 92)], (220, 232, 250), 2.2, a=120)
    c.poly([(410, 92), (440, 84), (446, 86), (420, 96)], (246, 246, 250))
    c.poly([(424, 89), (430, 76), (434, 77), (431, 90)], (246, 246, 250))
    c.poly([(426, 92), (436, 100), (432, 101), (422, 94)], (200, 204, 214))
    c.text(W / 2, H - 22, 'FLYING THE SALTWIND COAST', 11, (170, 206, 246))


# ------------------------------------------------------------------ the sheet
def bt709(v):
    s = v / 255
    lin = s / 12.92 if s <= 0.04045 else ((s + 0.055) / 1.055) ** 2.4
    e = 4.5 * lin if lin < 0.018 else 1.099 * lin ** 0.45 - 0.099
    return max(0, min(255, round(e * 255)))

def render(w, h, fn, k=6, out=None):
    c = Canvas(w, h, k)
    fn(c)
    return c.done(out)

def rotate_side(img, pitch):
    """nose up for pitch > 0, about the middle of the frame"""
    big = img.resize((SIDE_W * 4, SIDE_H * 4), Image.LANCZOS)
    big = big.rotate(pitch, resample=Image.BICUBIC, center=(big.width / 2, big.height / 2))
    return big.resize((X(SIDE_W), Y(SIDE_H)), Image.LANCZOS)

def make_sheet():
    """the sheet for CELL_W: a dict of everything the C files need"""
    SHEET_W = X(globals()["SHEET_W"])
    sprites = []                                         # (enum name, image, crop?)
    def add(name, img, crop=True): sprites.append((name, img, crop))

    for p in PLANES: add(f'HD_ASI_{p["name"].upper()}', render(G, G, lambda c, p=p: face_asi(c, p)), False)
    add('HD_AI', render(G, G, face_ai), False)
    add('HD_ALT', render(G, G, face_alt), False)
    add('HD_VSI', render(G, G, face_vsi), False)
    add('HD_HDG', render(G, G, face_hdg), False)
    add('HD_NAV', render(G, G, face_nav), False)
    add('HD_TACH', render(G, G, face_tach), False)
    for r in range(AI_ROLLS):
        add(f'HD_AIS_{r}', render(AI_HOLE, AI_HOLE + 2 * AI_SHIFT, lambda c, r=r: ai_strip(c, r * 5), out=(X(AI_HOLE) + X(AI_HOLE) % 2, Y(AI_HOLE + 2 * AI_SHIFT))), False)      # an even width: it sits in the middle of the face
    for kind in ('long', 'short', 'bug'):
        for i in range(NEEDLE_STEPS + 1):
            add(f'HD_N{kind.upper()}_{i}', render(G, G, lambda c, i=i, kind=kind: needle(c, i * 90 / NEEDLE_STEPS, kind), 8))
    add('HD_NAVV', render(3, 40, lambda c: nav_bar(c, True)), False)
    add('HD_NAVH', render(40, 3, lambda c: nav_bar(c, False)), False)
    for p in PLANES: add(f'HD_COWL_{p["name"].upper()}', render(360, 48, lambda c, p=p: cowling(c, p), 4))
    add('HD_REF', render(56, 14, reference))
    add('HD_FPM', render(32, 18, path_marker))
    for p in PLANES:
        base = render(SIDE_W, SIDE_H, lambda c, p=p: side_plane(c, p, True), 6, (SIDE_W, SIDE_H) if (CELL_W, CELL_H) == CELLS[0] else (SIDE_W * 4, SIDE_H * 4))
        for i, pitch in enumerate(PITCHES): add(f'HD_SIDE_{p["name"].upper()}_{i}', rotate_side(base, pitch))
    swift = PLANES[2]
    base = render(SIDE_W, SIDE_H, lambda c: side_plane(c, swift, False), 6, (SIDE_W, SIDE_H) if (CELL_W, CELL_H) == CELLS[0] else (SIDE_W * 4, SIDE_H * 4))
    for i, pitch in enumerate(PITCHES): add(f'HD_SIDEUP_{i}', rotate_side(base, pitch))
    add('HD_LOGO', render(480, 144, title_logo, 4))
    for r in range(3): add(f'HD_BADGE_{r}', render(96, 36, lambda c, r=r: badge(c, r), 6))

    # each sprite is cropped to what it draws (unless the game slices it);
    # (ox, oy) is where that sits in its frame
    frames = []
    for n, (name, img, crop) in enumerate(sprites):
        bb = img.getchannel('A').point(lambda a: 255 if a >= 8 else 0).getbbox() if crop else None
        bb = bb or (0, 0, img.width, img.height)
        frames.append((bb[0], bb[1], img.width, img.height))
        sprites[n] = (name, img.crop(bb), crop)
    order = sorted(range(len(sprites)), key=lambda i: (-sprites[i][1].height, -sprites[i][1].width))
    pos = {}
    x = y = shelf = 0
    for i in order:
        w, h = sprites[i][1].size
        if x + w > SHEET_W: x, y, shelf = 0, y + shelf + 1, 0
        pos[i] = (x, y); x += w + 1; shelf = max(shelf, h)
    H = y + shelf
    sheet = Image.new('RGBA', (SHEET_W, H), (0, 0, 0, 0))
    for i, (_, img, _) in enumerate(sprites): sheet.paste(img, pos[i])

    W = SHEET_W
    px = sheet.load()
    ppm = bytearray(f'P6\n{W} {H}\n255\n'.encode())
    bits, solid = [], []
    for yy in range(H):
        row = []
        for xx in range(W):
            r, g, b, a = px[xx, yy]
            on = a >= 128
            row.append(1 if on else 0)
            c = lerp(BACK, (r, g, b), a / 255) if on else BACK
            solid.append(tuple(int(round(v)) for v in c))
            ppm += bytes(bt709(v) for v in c)
        bits.append(row)
    pbm = bytearray(f'P4\n{W} {H}\n'.encode())
    for yy in range(H):
        for x0 in range(0, W, 8):
            v = 0
            for k in range(8): v = v << 1 | (bits[yy][x0 + k] if x0 + k < W else 0)
            pbm.append(v)
    def jxl_of(im):                                   # lossless
        with tempfile.TemporaryDirectory() as td:
            png, jxl, back = (pathlib.Path(td) / n for n in ('s.png', 's.jxl', 'b.png'))
            im.save(png)
            subprocess.run(['cjxl', str(png), str(jxl), '-d', '0', '-e', '9', '--quiet'], check=True, capture_output=True)
            subprocess.run(['djxl', str(jxl), str(back), '--quiet'], check=True, capture_output=True)
            if list(Image.open(back).convert(im.mode).getdata()) != list(im.getdata()): sys.exit('JXL round trip changed the pixels')
            return jxl.read_bytes()
    flat = Image.new('RGB', (W, H)); flat.putdata(solid)
    jx = jxl_of(flat)
    # the PPM and PBM keep the names they had when the JXL held the alpha, so
    # that callers who have them needn't get them again
    tag = hashlib.sha256(bytes(ppm) + bytes(pbm) + jxl_of(sheet)).hexdigest()[:10]
    jtag = hashlib.sha256(jx).hexdigest()[:10]
    names = (f'anfhd-{tag}.ppm', f'anfhd-{tag}.pbm', f'anfhd-{jtag}.jxl')

    if '--png' in sys.argv:
        path = pathlib.Path(sys.argv[sys.argv.index('--png') + 1])
        prev = Image.new('RGBA', (W, H), (60, 0, 60, 255)); prev.alpha_composite(sheet)
        prev.resize((W * 2, H * 2), Image.NEAREST).save(path.with_name(f'{path.stem}-{CELL_W}x{CELL_H}{path.suffix}'))

    rect = ',\n'.join(f'    {{ {pos[i][0]}, {pos[i][1]}, {img.width}, {img.height}, {frames[i][0]}, {frames[i][1]}, {frames[i][2]}, {frames[i][3]} }}' for i, (_, img, _) in enumerate(sprites))
    return dict(cw=CELL_W, ch=CELL_H, W=W, H=H, sprites=sprites, names=names, ppm=ppm, pbm=pbm, jx=jx, rect=rect)

def main():
    global CELL_W, CELL_H
    root = pathlib.Path(__file__).resolve().parent.parent
    sheets = []
    for CELL_W, CELL_H in CELLS: sheets.append(make_sheet())
    sprites = sheets[0]['sprites']
    def arr(b): return ',\n'.join(','.join(str(x) for x in b[i:i + 24]) for i in range(0, len(b), 24))
    hdr = ['/* ANetFLIGHT -- the HD sprite sheet (src/hd_data.c).  Generated by tools/make_hd.py: do not edit. */',
           '#ifndef ANF_HD_H', '#define ANF_HD_H', '',
           'typedef struct { short x, y, w, h, ox, oy, fw, fh; } HdRect;   /* in the sheet; offset in, and size of, its frame */', '',
           'enum {']
    hdr += [f'    {n},' for n, _, _ in sprites] + ['    HD_COUNT', '};', '',
            f'#define HD_GAUGE {G}                      /* a gauge is HD_GAUGE square */',
            f'#define HD_NEEDLE_STEPS {NEEDLE_STEPS}               /* steps in a quarter turn */',
            f'#define HD_AI_HOLE {AI_HOLE}', f'#define HD_AI_SHIFT {AI_SHIFT}', f'#define HD_AI_PX_PER_DEG {AI_PX_PER_DEG}',
            f'#define HD_AI_ROLLS {AI_ROLLS}                   /* 0, 5 .. 60 degrees of bank */',
            f'#define HD_SIDE_W {SIDE_W}', f'#define HD_SIDE_H {SIDE_H}',
            f'#define HD_PITCHES {len(PITCHES)}                  /* {PITCHES[0]} .. {PITCHES[-1]} degrees, 5 apart */',
            '#define HD_ASI(plane)   (HD_ASI_PIPIT + (plane))', '#define HD_COWL(plane)  (HD_COWL_PIPIT + (plane))',
            '#define HD_SIDE(plane, i) (HD_SIDE_PIPIT_0 + (plane) * HD_PITCHES + (i))', '',
            '/* one sheet for each size of SyncTERM character cell */',
            'typedef struct {',
            '    int cw, ch;                                              /* the cell in pixels */',
            '    const HdRect *rect;                                      /* [HD_COUNT] */',
            '    const char *ppm_file, *pbm_file, *jxl_file;              /* the names in the cache */',
            '    const unsigned char *ppm, *pbm, *jxl;',
            '    unsigned ppm_size, pbm_size, jxl_size;',
            '} HdSheet;',
            '#define HD_SHEETS 4',
            'extern const HdSheet g_hd_sheets[HD_SHEETS];',
            'extern const HdSheet *g_hds;                                 /* the one in use (caps.c) */', '',
            '#define g_hd_rect     (g_hds->rect)',
            'extern const short g_hd_asi_top[3];       /* each airspeed face: knots at the end of the scale */', '',
'#endif', '']
    out = ['/* ANetFLIGHT -- HD sprite sheets.  Generated by tools/make_hd.py: do not edit. */', '#include "hd.h"', '',
           'const short g_hd_asi_top[3] = { ' + ', '.join(str(p['top']) for p in PLANES) + ' };', '']
    table = []
    for sh in sheets:
        CELL_W, CELL_H = sh['cw'], sh['ch']
        n = f'{CELL_W}X{CELL_H}'
        out += [f'static const HdRect RECT{n}[HD_COUNT] = {{\n{sh["rect"]}\n}};']
        for k, v in (('PPM', sh['ppm']), ('PBM', sh['pbm']), ('JXL', sh['jx'])):
            out += [f'static const unsigned char {k}{n}[{len(v)}] = {{', arr(v), '};']
        a, b, c = sh['names']
        table += [f'    {{ {CELL_W}, {CELL_H}, RECT{n}, "{a}", "{b}", "{c}",',
                  f'      PPM{n}, PBM{n}, JXL{n}, sizeof PPM{n}, sizeof PBM{n}, sizeof JXL{n} }},']
    out += ['const HdSheet g_hd_sheets[HD_SHEETS] = {'] + table + ['};', 'const HdSheet *g_hds = &g_hd_sheets[0];', '']
    (root / 'src/hd.h').write_text('\n'.join(hdr))
    (root / 'src/hd_data.c').write_text('\n'.join(out))
    for sh in sheets:
        print(f'{sh["cw"]}x{sh["ch"]} cells: {len(sprites)} sprites, sheet {sh["W"]}x{sh["H"]}: PPM {len(sh["ppm"])}, PBM {len(sh["pbm"])}, JXL {len(sh["jx"])} bytes ({sh["names"][2]})')

main()
