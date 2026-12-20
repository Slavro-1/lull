"""Engrave a north polar equidistant atlas and its stationary brass furniture."""
import csv
from math import cos, sin, radians, tau, asin, atan2
from pathlib import Path
import sys

import cairo
from PIL import Image, ImageFilter

out = Path(sys.argv[1])
out.mkdir(exist_ok=True, parents=True)
W, H = map(int, sys.argv[2:4] or (1920, 1080))
# Keep the atlas square and oversample its rotating pinpoints.
S = max(1024, int(H * 1.6))
gold, pale, shade = 'dbac69', 'ffe2a2', '785438'
blue, black, white = '122538', '061121', 'ffffff'


def canvas(w, h, size):
    surface = cairo.ImageSurface(cairo.FORMAT_RGB24, w*2, h*2)
    ctx = cairo.Context(surface)
    ctx.translate(w, h)
    ctx.scale(2*w/size[0], 2*h/size[1])
    ctx.set_line_cap(cairo.LINE_CAP_ROUND)
    ctx.set_line_join(cairo.LINE_JOIN_ROUND)
    return ctx


def finish():
    s = c.get_target()
    w, h = s.get_width(), s.get_height()
    s.flush()
    im = Image.frombytes('RGB', (w, h), bytes(s.get_data()), 'raw', 'BGRX')
    return im.resize((w//2, h//2), Image.Resampling.LANCZOS)


def ink(col, alpha=1):
    c.set_source_rgba(*(v/255 for v in bytes.fromhex(col)), alpha)


def circle(r, col, width=0, alpha=1, xy=(0, 0)):
    ink(col, alpha)
    c.arc(*xy, r, 0, tau)
    if width:
        c.set_line_width(width)
        c.stroke()
    else:
        c.fill()


def line(points, col, width=1, alpha=1):
    ink(col, alpha)
    c.move_to(*points[0])
    for p in points[1:]:
        c.line_to(*p)
    if width:
        c.set_line_width(width)
        c.stroke()
    else:
        c.close_path()
        c.fill()


def label(text, y, size, col):
    c.select_font_face('serif', cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_NORMAL)
    c.set_font_size(size)
    x0, y0, w, h = c.text_extents(text)[:4]
    ink(col)
    c.move_to(-x0-w/2, y-y0-h/2)
    c.show_text(text)


def polar(a, r):
    return r*sin(a), -r*cos(a)


def ticks(count, radius, lengths, col, width=1):
    for i in range(count):
        a = tau*i/count
        n = lengths[0 if i % 5 else 1 if i % 10 else 2]
        line([polar(a, radius), polar(a, radius-n)], col, width)


def petal(r, end, w, col):
    line([(0, -r), (w, -r*.6-end*.4), (0, -end),
          (-w, -r*.6-end*.4)], col, 0)


def rosette(n, r, amp, col, width):
    for sign in (-1, 1):
        line([polar(a, r+amp*sign*sin(n*a))
              for a in (tau*i/(n*28) for i in range(n*28+1))], col, width)


c = canvas(W, H, (1920, 1080))
ink(black)
c.paint()
# Concentric engine-turning on the enamel, interrupted by the two subdials.
for side in [-1, 1]:
    c.save()
    c.translate(side*701, 0)
    for r in range(236, 761, 35):
        circle(r, '31445a', .85, .6)
    for i in range(48):
        c.rotate(tau/48)
        line([(0, -210), (0, -690)], shade, .77, .6)
    for sign in [-1, 1]:
        c.save()
        c.translate(0, sign*375)
        for r in [107, 113, 138, 192]:
            circle(r, shade, .9)
        rosette(12, 77, 34, shade, .95)
        for i in range(16):
            c.rotate(tau/16)
            petal(8, 83 if i%4 == 3 else 49, 3.5, gold)
        circle(9, black)
        circle(6, pale, 1.4)
        c.restore()
    for r, col in [(220, shade), (218, black), (203, gold), (201, blue),
                   (165, shade), (163, black), (131, gold), (129, blue),
                   (120, shade), (118, black)]:
        circle(r, col)
    ticks(180, 215, (3, 6, 9), gold)
    rosette(36, 183, 14, gold, 1.2)
    rosette(36, 183, 10, shade, .9)
    for i in range(36):
        c.rotate(tau/36)
        circle(1.9, pale, xy=(0, -183))
    if side == -1:
        ticks(60, 118, (5, 11, 11), pale, 1.5)
        for i in range(12):
            label(str(i or 12), -144, 18, pale)
            c.rotate(tau/12)
        for i in range(60):
            petal(29, 95 if i%5 == 0 else 76, 1.9, gold if i%5 == 0 else shade)
            c.rotate(tau/60)
    else:
        for i in range(30):
            circle(3 if i%5 else 5, gold, 1.35, xy=(0, -146))
            c.rotate(tau/30)
        ticks(120, 117, (3, 6, 9), gold)
    c.restore()

for r, col in [(509, shade), (506, black), (498, gold), (496, blue),
               (474, shade), (471, black), (456, gold), (454, shade), (449, black)]:
    circle(r, col)
rosette(96, 486, 7.5, gold, 1.)
ticks(360, 470, (3, 6, 9), pale)
for i in range(24):
    petal(476, 497, 5, pale)
    c.rotate(tau/24)
petal(444, 474, 8, pale)
for inset, col in [(18, gold), (24, shade), (32, gold)]:
    x, y = 960-inset, 540-inset
    line([(-x,-y), (x,-y), (x,y), (-x,y), (-x,-y)], col, 1.45)
for sx in [-1, 1]:
    for sy in [-1, 1]:
        c.save()
        c.translate(928*sx, 508*sy)
        for r in (47, 57, 73, 82):
            circle(r, gold, 1.25)
        c.restore()
finish().save(out/'albedo.png')


def project(ra, dec):
    # Right ascension increases clockwise in the texture. The meridian
    # index is at twelve, and the outer edge reaches -36 degrees.
    return polar(ra, (90-dec)*420/126)


stars = {}
with Path(__file__).with_name('bright.csv').open() as file:
    for row in csv.DictReader(file):
        dec = float(row['dec_deg'])
        if dec >= -38:
            stars[int(row['hip'])] = (project(float(row['ra_hours'])*tau/24, dec),
                                      float(row['mag']), float(row['bv'] or .4))

c = canvas(S, S, (960, 960))
for xy, mag, bv in sorted(stars.values(), key=lambda s: -s[1]):
    col = 'a9d5ff' if bv < .18 else 'ffcc89' if bv > .92 else 'fff9e4'
    strength = max(.19, min(1., 1.57-mag*.196))
    radius = .51 + .142*max(0, 6.6-mag)**1.47
    if mag < 2.65:
        for k in (5, 3, 2):
            circle(radius*k, col, 0, .042*k**-.3, xy)
        c.save()
        c.translate(*xy)
        for i in range(4):
            petal(0, radius*4.4, .62, col)
            c.rotate(tau/4)
        c.restore()
    circle(radius, col, 0, strength, xy)
    if mag < 3.4:
        circle(radius*.62, white, xy=xy)
stars_img = finish()
stars_img.save(out/'emissive.png')

c = canvas(S, S, (960, 960))
for r in range(50, 421, 50):
    circle(r, white, 1.14 if r == 300 else .7)
for i in range(24):
    line([(0,-12), (0,-421)], white, .67)
    label(str(i), -435, 15, white)
    c.rotate(tau/24)
ticks(240, 427, (3, 5, 8), white, .9)
circle(420, white, 1.4)
circle(447, white, 1.1)
grid = finish().getchannel('R')

# Asterisms indexed directly into the supplied Hipparcos subset.
figures = [
    [67301,65378,62956,59774,54061,53910,58001,59774],
    [11767,85822,82080,77055,79822,75097,72607,77055],
    [746,3179,4427,6686,8886], [91262,91971,92420,93194,92791,91971],
    [102098,100453,98110,95947], [97165,100453,102488,104732],
    [27989,25336,25930,26311,26727,27989], [25930,24436,27366,26727],
    [677,113881,113963,1067,677,3092,5447,9640], [5447,4436,3881],
    [28380,28360,24608,23453,23015,25428,28380],
    [21421,20889,20205,20455,20648,25428], [20455,18724],
    [36850,34693,31681,30343], [37826,35550,32362,35350],
    [49669,50583,54879,57632,54872,50335,50583,51056,47908,48455],
    [69673,72105,74666,73555,71075,69673], [68702,68933,70090],
    [91262,102098,97649,91262], [98036,97649,97278,95501,93747],
    [80763,81266,82396,82514,82729,84143,86228,87073,86670,85927],
    [85696,85927], [80763,80112,78401,78265], [80112,78820],
    [32349,33579,34444,35904,33579], [65474,61941,60129,57757],
    [77070,76267,75695,75458,78159,78493],
    [84345,83207,81693,80816,84345], [81693,81833,84379,86112],
    [7588,5447], [14576,15863,14328,13268,8068],
]
c = canvas(S, S, (960, 960))
for ids in figures:
    for i, j in zip(ids, ids[1:]):
        if i in stars and j in stars:
            line([stars[i][0], stars[j][0]], white, 1.12)
traces = finish().getchannel('R')
c = canvas(S, S, (960, 960))
tilt = radians(23.439)
for i in range(360):
    a = radians(i)
    xy = project(atan2(sin(a)*cos(tilt), cos(a)), asin(sin(a)*sin(tilt))*360/tau)
    circle(1.85 if i%30 == 0 else .86, white, xy=xy)
Image.merge('RGB', (grid, traces, finish().getchannel('R'))).save(out/'normal.png')
# Separate halo scales so faint stars can scintillate without moving their cores.
l = stars_img.convert('L')
Image.merge('RGB', tuple(l.filter(ImageFilter.GaussianBlur(k*S/960))
                         for k in (1.8, 5., 13.))).save(out/'depth.png')
