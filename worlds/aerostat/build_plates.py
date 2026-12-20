"""Suspension cables, inhabited terraces and a little rooftop garden."""
from math import pi, sin, cos
from pathlib import Path
import random
import sys

import cairo

out = Path(sys.argv[1])
out.mkdir(parents=True, exist_ok=True)
rng = random.Random(38)
scale = max(2, min(5, int(sys.argv[3]) // 360))
surface = cairo.ImageSurface(cairo.FORMAT_ARGB32, 400*scale, 440*scale)
c = cairo.Context(surface)
c.scale(scale, scale)
c.translate(200, -206)
c.set_line_cap(cairo.LINE_CAP_ROUND)
ink = '101429'
steel = '2c3147'
copper = 'aa6347'
gold = 'ffb05a'
light = 'fff4bf'


def color(hexcode):
    c.set_source_rgb(*(x/255 for x in bytes.fromhex(hexcode)))


def box(x, y, w, h, paint):
    color(paint)
    c.rectangle(x, y, w, h)
    c.fill()


def line(x, y, xx, yy, paint=ink, width=1):
    color(paint)
    c.move_to(x, y)
    c.line_to(xx, yy)
    c.set_line_width(width)
    c.stroke()


def dot(x, y, r, paint):
    color(paint)
    c.arc(x, y, r, 0, 2*pi)
    c.fill()


def railing(left, right, y):
    for x in range(left, right, 6):
        line(x, y-14, x, y)
    line(left, y-14, right, y-14, ink, 1.6)
    line(left, y-15, right, y-15, copper, .7)
    line(left, y-9, right, y-9, ink, .7)


def plant(x, y, height):
    line(x, y, x, y-height, ink, 1.3)
    for i in range(48):
        a = rng.uniform(-pi, pi)
        r = rng.random()*height*.43
        dot(x+r*cos(a)*.65, y-height*.74+r*sin(a), rng.uniform(1, 3), rng.choice((ink, '163043', '1d2538')))
    box(x-5, y-7, 10, 7, steel)


def floor(left, right, y, h):
    box(left, y-h, right-left, h, ink)
    for i, x in enumerate(range(left+3, right-13, 16)):
        lit = rng.random() < .76
        tone = rng.choice(('ffb855', 'f19a4c', 'ffdf8f')) if lit else '394056'
        box(x, y-h+4, 14, h-7, tone)
        box(x, y-h+5, 14, 2, light if lit else '96726b')
        box(x, y-h+8, rng.randrange(2, 7), h-12, copper if lit else steel)
        box(x, y-9, 14, 6, 'ad5539' if lit else steel)
        box(x, y-h+12, 14, 1, ink)
        if i % 3 == 1:
            box(x+8, y-16, 4, 13, steel)
    box(left-8, y-h-6, right-left+16, 7, ink)
    box(left-8, y-h-6, right-left+16, 1.4, gold)
    box(left-4, y-h, right-left+8, 1, copper)


# A pinched neck at y=270. Outriggers take the load at the deck ends.
for sign in (-1, 1):
    for x, xx, y in ((32, 126, 490), (39, 144, 490), (20, 69, 412), (14, 34, 412)):
        line(sign*x, 265, sign*xx, y, ink, 1.65)
        line(sign*x-.7, 265, sign*xx-.7, y, copper, .55)
    for n in range(6):
        dot(sign*(40+15.8*n), 269+34*n, 2, light)
box(-42, 264, 84, 11, ink)
box(-41, 266, 82, 2, gold)
box(-30, 274, 60, 5, copper)
box(-21, 279, 42, 3, ink)
for x in range(-16, 18, 8):
    box(x, 279, 3, 9, gold)
    dot(x+1, 288, 1.9, light)

# Rooftop radio mast and beacon.
line(-18, 418, -18, 334, ink, 2)
for y in (345, 350, 361):
    line(-30, y, -6, y)
line(-18, 355, -48, 415)
line(-18, 355, 17, 415)
dot(-18, 334, 2.3, 'ff5232')
box(-10, 389, 21, 21, steel)
for y in range(390, 411, 4):
    box(-10, y, 21, 1.5, ink)
plant(28, 408, 36)
plant(48, 408, 20)
railing(-58, 60, 408)
floor(-57, 54, 446, 32)
plant(-87, 446, 31)
plant(75, 446, 23)
railing(-102, 96, 446)
floor(-100, 83, 490, 38)
box(-143, 490, 286, 8, ink)
box(-143, 491, 286, 1, gold)
railing(-143, 143, 490)
plant(-124, 490, 26)
# A solitary lookout at the far rail.
dot(108, 461, 3.6, ink)
line(108, 466, 108, 478, ink, 6)
for sign in (-1, 1):
    line(108, 475, 108+sign*3, 489, ink, 2.6)
    line(108, 466, 108+sign*6, 475, ink, 1.7)

for y, w in ((498, 114), (505, 83), (512, 46), (518, 25)):
    box(-w, y, 2*w, 7, ink)
    box(-w, y+1, 2*w, 1.2, copper)
    for x in range(4-w, w, 12):
        dot(x, y+3, 1.4, gold)
for x in (-112, -78, 0, 78, 112):
    end = 548+(74 if x == 0 else 18 if abs(x) == 78 else 0)
    line(x, 496, x, end)
    dot(x, end, 3, ink)
    dot(x, end+1, 1.7, light)
    if x == 0:
        for y in range(541, end, 11):
            dot(x, y, 1.8, gold)
surface.write_to_png(str(out/'albedo.png'))
