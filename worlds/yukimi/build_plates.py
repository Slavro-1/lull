"""Cut a winter landscape in layers, at twice the display resolution."""
from math import cos, sin, pi
from pathlib import Path
import random
import sys

import cairo
from PIL import Image, ImageChops, ImageFilter

out = Path(sys.argv[1])
out.mkdir(parents=True, exist_ok=True)
W, H = map(int, sys.argv[2:4] or (1920, 1080))
random.seed(8712)
rand = random.uniform
choice = random.choice
ink, indigo, teal, red, vermilion = '172433', '243d50', '386075', '882e29', 'd5512c'
snow, ice, shadow = 'ffefd4', 'd3e0db', '92b3c0'


def plate():
    surface = cairo.ImageSurface(cairo.FORMAT_ARGB32, W*2, H*2)
    ctx = cairo.Context(surface)
    ctx.scale(W/960, H/540)
    ctx.set_line_cap(cairo.LINE_CAP_ROUND)
    ctx.set_line_join(cairo.LINE_JOIN_ROUND)
    return ctx


c, depth = plate(), plate()
depth.set_source_rgb(0, 0, 0)
depth.paint()


def finish_layer(z):
    group = c.pop_group()
    depth.set_source_rgb(z, z, z)
    depth.mask(group)
    c.set_source(group)
    c.paint()
    c.push_group()


def rgb(col):
    return tuple(x/255 for x in bytes.fromhex(col))


def color(col, opacity=1):
    if isinstance(col, str):
        c.set_source_rgba(*rgb(col), opacity)
    else:
        c.set_source(col)


def grad(y, end, *colors):
    g = cairo.LinearGradient(0, y, 0, end)
    for i, col in enumerate(colors):
        g.add_color_stop_rgb(i/(len(colors)-1), *rgb(col))
    return g


def rect(x, y, w, h, col, a=1):
    color(col, a)
    c.rectangle(x, y, w, h)
    c.fill()


def path(points, col, w=0, a=1):
    color(col, a)
    c.move_to(*points[0])
    for p in points[1:]:
        c.line_to(*p)
    if w:
        c.set_line_width(w)
        c.stroke()
    else:
        c.close_path()
        c.fill()


def dot(x, y, r, col, a=1):
    color(col, a)
    c.arc(x, y, r, 0, pi*2)
    c.fill()


def jagged(p, scale):
    # Successive midpoint displacement, with a little dry-brush chatter.
    result = [p[0]]
    for x, y in p[1:]:
        x0, y0 = result[-1]
        n = max(1, int(abs(x-x0)/2))
        phase = rand(0, 6)
        for i in range(1, n):
            f = i/n
            dy = .45*sin(phase+i*.21)+.24*sin(phase+i*.42)+rand(-.36, .36)
            result.append((x0+(x-x0)*f, y0+(y-y0)*f+scale*dy*sin(pi*f)**.4))
        result.append((x, y))
    return result


def cedar(x, y, h, col, frost=None):
    lean = rand(-.074, .074)*h
    path([(x-1-h*.013, y), (x+lean, y-h), (x+1+h*.013, y)], col)
    for side in [-1, 1]:
        k = .04
        while k < .94:
            dx = h*side*(.012+.145*k**.78)*rand(.74, 1.45)
            a, b = x+lean*(1-k), y-h*(1-k)
            droop = (.055+.11*k)*h*rand(.62, 1.35)
            p = [(a, b), (a+dx*.7, b+droop*.82), (a+dx, b+droop)]
            for i in range(8, -1, -1):
                p.append((a+dx*i*.11, b+droop*(rand(.99, 1.31)-.24*(1-i/8))))
            path(p, col)
            if frost and rand(0, 1) < .8:
                path([(a, b+.05*droop), (a+dx*.7, b+droop*.77), (a+dx, b+droop),
                      (a+dx*.52, b+.84*droop), (a+dx*.19, b+.69*droop)], frost, 0, .76)
            k += rand(.032, .089)


def ridge(points, base, fog, size, z):
    crest = jagged(points, 9)
    top = min(y for x, y in crest)
    wash = grad(top, top+485, base, fog)
    path(crest+[(2020, 1200), (-90, 1200)], wash)
    for i in range(int(11000/size)):
        x, y = choice(crest)
        cedar(x, y+6, rand(.21, 1.2)*size, wash)
    for i in range(170):
        x, y = choice(crest)
        cedar(x, y+rand(10, 65), rand(.8, 1.5)*size, wash)
    finish_layer(z)


# Bokashi sky. The vermilion disc and its bands are behind all the ridges.
c.push_group()
rect(0, 0, 1920, 1080, grad(0, 595, '31647a', '80a6ac', 'f4c5a0', 'ffe5bd'))
dot(754, 312, 133, grad(180, 450, "d33323", "e85428", "ff923c"))
for i in range(62):
    x, y, w = rand(-200, 1880), rand(215, 468), rand(100, 520)
    h = rand(1, 7)
    path([(x, y), (x+w*.75, y-h), (x+w, y-h*.75),
          (x+w*.4, y+h*.32), (x+w*.25, y+h)], snow, 0, rand(.04, .21))
finish_layer(.02)

# A broken snow line and hundreds of narrow ravines run down the far peak.
summit = [(0, 482), (220, 394), (338, 320), (394, 274), (426, 274),
          (440, 270), (465, 274), (567, 358), (690, 423), (900, 493), (1050, 560)]
crest = jagged(summit, 6)
path(crest+[(1050, 740), (0, 740)], grad(265, 515, 'f9e6c5', 'cfac9e', '9d989a'))
c.save()
path_points = crest+[(1050, 740), (0, 740)]
for p in path_points:
    c.line_to(*p)
c.clip()
for i in range(450):
    x = rand(80, 820)
    y = 306+abs(429-x)*.35+rand(-26, 67)
    f = (x-430)/145
    end = x+(564-y)*f
    p = [(x, y), (x+(564-y)*f*.28, y+(564-y)*.31), (end, 564)]
    path(jagged(p, 8)+[(end-rand(5, 90), 564)], choice(['5f7d91', '598293', 'b29891']), 0,
         rand(.1, .52) if x < 440 else rand(.05, .24))
c.restore()
finish_layer(.09)
ridge([(-10, 442), (242, 539), (558, 460), (775, 544), (1150, 419),
       (1482, 487), (1735, 335), (1950, 302)], '698b9b', 'fae6c6', 17, .18)
ridge([(-10, 425), (176, 502), (458, 557), (652, 620), (840, 650),
       (1130, 559), (1500, 420), (1950, 284)], '3f6b82', 'dde0cf', 36, .27)
ridge([(-10, 582), (228, 566), (540, 699), (890, 773), (1097, 651),
       (1330, 659), (1700, 483), (1950, 443)], '295068', 'd6dfd2', 70, .39)
ridge([(-10, 627), (245, 671), (544, 810), (910, 908), (1250, 734),
       (1635, 635), (1950, 455)], '23495e', '97b5bf', 96, .47)


# The valley is a complete image, including the parts hidden by the temple.
c.pop_group()
valley, valley_depth = c, depth
c, depth = plate(), plate()
c.push_group()


def lamp(x, y, r):
    rect(x-.82*r, y-.98*r, 1.64*r, 1.96*r, red)
    dot(x, y, r, 'ffac35')
    rect(x-r*.55, y-r*.76, r*.96, 1.43*r, 'fff293')
    for k in [-.45, 0, .45]:
        path([(x-r*.88, y+k*r), (x+r*.88, y+k*r)], red, .7, .73)
    for k in [-1, 1]:
        rect(x-.66*r, y+k*r-1, 1.32*r, 2, ink)


def temple(x, base):
    c.save()
    c.translate(x, base)
    # Stone plinth
    for i in range(7):
        rect(-154+5*i, 14-i*6, 308-10*i, 6, indigo)
        rect(-154+5*i, 14-i*6, 308-10*i, 2.3, ice)
    for level in range(5):
        y = -28-level*83
        w = 111-level*10
        # Lantern-lit shoji and overlapping bracket complexes
        rect(-w, y-90, 2*w, 90, ink)
        for j in range(-3, 3):
            x0 = j*w/3
            pane = choice(['e89745', 'ffd578', 'b45a31', 'ffbd54'])
            rect(x0+2, y-51, w/3-4, 47, grad(y-51, y, red, pane, 'ffd97c'))
            for k in range(1, 7):
                rect(x0+w*k/21, y-52, 1.35, 51, ink)
            for k in range(5):
                rect(x0, y-10*k, w/3, 1.4, ink)
            rect(x0-4, y-64, 8, 65, red)
            rect(x0-3, y-62, 2.2, 58, vermilion)
        for j in range(-10, 11):
            a = j*w/9
            rect(a-4, y-67, 9, 13, red)
            rect(a-7, y-61, 15, 2, 'd07742')
            rect(a-3, y-58, 5, 2, 'ebad66')
        if level:
            rect(-w-21, y-3, 2*w+42, 7, red)
            for i in range(-10, 11):
                a = i*(w+15)/10
                rect(a-2, y-20, 4, 18, vermilion)
                dot(a, y-21, 1.8, snow)
            rect(-w-24, y-19, 2*w+48, 3, ink)
            rect(-w-24, y-21, 2*w+48, 2, ice)
        # Swept tiled eaves
        b = w+74
        def edge(t):
            return y-62-31*abs(t)**3
        def roof(t):
            return edge(t)-12-(1-abs(t))**2*(90 if level==4 else 54)
        xs = [i/70 for i in range(-70, 71)]
        path([(b*t, roof(t)) for t in xs]+[(b*t, edge(t)) for t in xs[::-1]], ink)
        for i in range(-36, 37):
            t = i/36
            path([(b*t*.79, roof(t*.79)), (b*t, edge(t)-2)], teal, 1.6)
            dot(b*t, edge(t)-2, 1.15, 'a5754a')
        path([(b*t, edge(t)) for t in xs], red, 4)
        path([(b*t, edge(t)-2) for t in xs], vermilion, 1.3)
        path([(b*t, roof(t)-3) for t in xs]+[(b*t, roof(t)+rand(3, 9)) for t in xs[::-1]], ice)
        path([(b*t, roof(t)-3) for t in xs], snow, 4)
        for k in [-1, 1]:
            a = k*(b-26)
            path([(a, edge(.86)), (a, edge(.86)+26)], ink, 1.6)
            lamp(a, edge(.86)+26, 6)
            path([(b*k, edge(1)), ((b+7)*k, edge(1)-26)], ink, 3)
            dot((b+7)*k, edge(1)-27, 2.5, 'ffb24f')
    top = roof(0)
    path([(0, top+1), (0, top-105)], ink, 3)
    for k in range(10):
        r = 14-k*.87
        rect(-r, top-8-k*7, 2*r, 3.8, ink)
        rect(-r, top-9-k*7, r*1.3, 1., 'e0a762')
    dot(0, top-79, 6, ink)
    dot(0, top-88, 3.5, 'fed996')
    c.restore()


for i in range(75):
    x = rand(1030, 1950)
    y = 751-.2*(x-1200)
    cedar(x, y, rand(84, 267), choice([indigo, '294b5c', '244355']), '8fa8ac')
temple(1372, 709)
finish_layer(.64)

# An arched vermilion footbridge. Inner and outer chords follow the same camber.
def span(t):
    return (367+835*t, 895-145*t-97*sin(t*pi))


for i in range(45):
    t = i/44
    x, y = span(t)
    y += 16
    x1, y1 = span(t+.023)
    path([(x, y), (x-5, y+14+137*(1-sin(t*pi)))], ink, 6)
    path([(x, y), (x1, y1+30+137*(1-sin(t*pi)))], red, 3)
for dy, col, width, camber in [(33, ink, 26, 134), (31, red, 14, 134), (26, vermilion, 3, 134),
                               (13, ink, 18, 0), (8, vermilion, 6, 0), (0, snow, 7, 0),
                               (-13, red, 4, 0), (-30, red, 7, 0), (-33, snow, 3, 0)]:
    path([(x, y+dy+camber*(1-sin(pi*i/130))) for i, (x, y) in
          enumerate(span(k/130) for k in range(131))], col, width)
for i in range(85):
    x, y = span(i/84)
    h, w = (39, 7) if i%4 == 0 else (29, 3)
    rect(x-w*.5, y-h, w, h+3, red)
    rect(x-w*.5, y-h, w*.34, h+3, vermilion)
    if i%4 == 0:
        dot(x, y-h-2, 4.5, ink)
        dot(x, y-h-4.7, 3.3, snow)
    if i%12 == 4:
        rect(x-2, y-h-34, 4, 44, ink)
        lamp(x, y-h-30, 8)
        path([(x-14, y-h-39), (x, y-h-49), (x+14, y-h-39)], ink)
        path([(x-13, y-h-42), (x, y-h-51), (x+13, y-h-42)], ice, 3)
finish_layer(.72)


def bank(points):
    crest = jagged(points, 12)
    path(crest+[(points[-1][0], 1200), (points[0][0], 1200)], grad(718, 1090, teal, ink))
    for _ in range(1300):
        x, y = choice(crest)
        y += rand(5, 355)
        dx, h = rand(5, 65), rand(20, 115)
        path([(x-dx, y), (x, y-7), (x+dx*.5, y+h*.58), (x+dx, y+h), (x, y+h*.74)],
             choice([indigo, ink, teal]), 0, rand(.24, .84))
        if rand(0, 1) < .35:
            path([(x-dx, y), (x, y-8), (x+5, y+2), (x-dx*.65, y+6)],
                 choice([shadow, ice]), 0, rand(.26, .86))
    path(crest+[(x, y+22+9*sin(.054*x)) for x, y in crest[::-1]], ice)
    path(crest, snow, 7)


bank([(890, 1150), (966, 980), (1002, 951), (1055, 821), (1097, 777),
      (1164, 745), (1261, 713), (1503, 715), (1701, 661), (2000, 623)])
bank([(-60, 762), (188, 768), (342, 844), (490, 850), (587, 996), (746, 1098)])
for i in range(75):
    x = rand(1210, 2010)
    y = 882-.15*(x-1350)+rand(0, 285)
    if x > 1555 or y > 955:
        cedar(x, y, rand(135, 385), choice([ink, indigo, '183445']), choice([shadow, ice]))
for i in range(33):
    x = rand(-15, 493)
    cedar(x, 888+rand(0, 240), rand(128, 338), choice([ink, indigo]), shadow)
finish_layer(.83)


def bough(x, y, length, width, angle, forks):
    # Twisted black pine limbs taper into fans of needles and caps of snow.
    bend = rand(-.39, .47)
    for i in range(6):
        angle += bend*.26+rand(-.21, .21)
        x1, y1 = x+length*cos(angle)/6, y+length*sin(angle)/6
        w = width*(1-.075*i)
        path([(x, y), (x1, y1)], ink, w)
        path([(x, y-w*.27), (x1, y1-w*.27)], '496577', w*.14, .55)
        if abs(cos(angle)) > .35 and w > 6:
            path([(x, y-w*.52), (x1, y1-w*.52)], ice, w*.23)
        x, y = x1, y1
        if forks and i in (2, 4, 5):
            a = rand(-.91, -.36) if i == 2 else rand(-.43, .59)
            bough(x, y, length*rand(.48, .72), w*.59, angle+a, forks-1)
    if not forks:
        size = rand(.6, 1.45)
        for _ in range(20):
            a, b = x+rand(-43, 43)*size, y+rand(-18, 12)*size
            path([(x, y), (a, b)], ink, 3)
            for j in range(11):
                v, r = rand(0, 2*pi), rand(8, 19)*size
                path([(a, b), (a+r*cos(v), b+r*.78*sin(v))], choice([ink, ink, indigo]), rand(.7, 2.4))
            if b < y:
                v = size*rand(6, 16)
                w = size*rand(7, 17)
                c.save()
                c.translate(a, b-7)
                c.scale(1.55, .69)
                dot(0, 0, v, shadow)
                dot(-1, -2, v*.88, ice)
                dot(-3, -4, min(w, v*.84), snow)
                c.restore()


bough(-75, 1020, 403, 79, -1.18, 3)
bough(-64, 751, 302, 37, -.37, 3)
bough(-71, 318, 322, 34, -.64, 3)
finish_layer(.96)
c.pop_group()


def image(ctx):
    # Cairo stores premultiplied pixels. Resize in that space to avoid ink
    # fringes around the fine branches, then export straight PNG alpha.
    surface = ctx.get_target()
    surface.flush()
    return Image.frombytes('RGBa', (2*W, 2*H), bytes(surface.get_data()), 'raw',
                           'BGRa').resize((W, H), Image.Resampling.LANCZOS).convert('RGBA')


image(valley).convert('RGB').save(out/'albedo.png')
foreground = image(c)
foreground.save(out/'normal.png')
Image.merge('RGB', (image(valley_depth).getchannel('R'), image(depth).getchannel('R'),
                    foreground.getchannel('A'))).save(out/'depth.png')

# Restrict the spill to amber pigment on the bridge and pagoda.
r, g, b, alpha = foreground.split()
light = ImageChops.multiply(alpha, ImageChops.subtract(g, b).point(
    lambda x: max(0, min(255, (x-52)*4))))
Image.merge('RGB', (light, light.filter(ImageFilter.GaussianBlur(6*W/1920)),
                    light.filter(ImageFilter.GaussianBlur(28*W/1920)))).save(out/'emissive.png')
