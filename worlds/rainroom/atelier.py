"""Shared drawing tools for the three illustrated sets. Coordinates in design pixels.

The material plate packs proximity, roughness and an independent effect mask
in RGB. Normals point toward the viewer with positive Y down the illustration.
"""
import sys
from math import cos, sin, pi, tau, atan2, hypot, sqrt
from pathlib import Path
from random import Random

import cairo
from PIL import Image, ImageChops, ImageFilter

out = Path(sys.argv[1])
out.mkdir(parents=True, exist_ok=True)
W,H = tuple(map(int,sys.argv[2:4])) if len(sys.argv)>=4 else (1920,1080)
rng = Random(7391)
U = rng.uniform
pick = rng.choice
ink = '110f15'

def rgb(color):
    return tuple(v / 255 for v in bytes.fromhex(color))

def mix(a,b,t):
    return bytes(round((1-t)*x+t*y) for x,y in zip(bytes.fromhex(a),bytes.fromhex(b))).hex()

def stops(p,colors):
    for i,item in enumerate(colors):
        if isinstance(item,str):
            item = (i/(len(colors)-1),item)
        f,col,*alpha = item
        p.add_color_stop_rgba(f,*rgb(col),alpha[0] if alpha else 1)
    return p

def grad(x,y,X,Y,*colors):
    return stops(cairo.LinearGradient(x,y,X,Y),colors)

def h(x,X,*colors):
    return grad(x,0,X,0,*colors)

def v(y,Y,*colors):
    return grad(0,y,0,Y,*colors)

def radial(x,y,r,*colors):
    return stops(cairo.RadialGradient(x,y,0,x,y,r),colors)

def canvas():
    s = cairo.ImageSurface(cairo.FORMAT_RGB24,2*W,2*H)
    ctx = cairo.Context(s)
    ctx.scale(W/960,H/540)
    ctx.set_line_cap(cairo.LINE_CAP_ROUND)
    ctx.set_line_join(cairo.LINE_JOIN_ROUND)
    return ctx

c,d,n,e = layers = [canvas() for _ in range(4)]

def image(ctx):
    s = ctx.get_target()
    s.flush()
    return Image.frombuffer("RGB",(W*2,H*2),s.get_data(),"raw","BGRX",0,1).resize(
        (W,H),Image.Resampling.LANCZOS)

def noise(w,h,seed):
    # Reproducible fine paper fibres.
    return Image.frombytes('L',(w,h),Random(seed).randbytes(w*h))

def finish(emission=None):
    albedo = image(c)
    grain = noise(W,H,14).point(lambda i: 128+(i-128)*.045)
    albedo = ImageChops.add(albedo,Image.merge('RGB',(grain,)*3),1,-128)
    albedo.save(out/'albedo.png')
    depth = image(d)
    depth.save(out/'depth.png')
    # Combine authored large-scale normals with a fine relief bevel.
    height = Image.blend(depth.getchannel(0),albedo.convert('L'),.23)
    bump = height.filter(ImageFilter.GaussianBlur(1.25*W/1920))
    normal = list(image(n).split())
    for i,kernel in enumerate(((1,0,-1,2,0,-2,1,0,-1),(-1,-2,-1,0,0,0,1,2,1))):
        slope = bump.filter(ImageFilter.Kernel((3,3),kernel,4,128))
        normal[i] = ImageChops.add(normal[i],slope,1,-128)
    Image.merge('RGB',normal).save(out/'normal.png')
    (emission if emission is not None else image(e)).save(out/'emissive.png')

def mat(z=None,rough=160,mask=0,normal='8080ff',emit='000000'):
    global material
    material = None if z is None else (bytes((int(z),rough,mask)).hex(),normal,emit)

mat()
def source(ctx,col,a):
    if isinstance(col,str):
        ctx.set_source_rgba(*rgb(col),a)
    else:
        ctx.set_source(col)

def paint(color,a=1,line=0):
    if material is not None:
        path = c.copy_path()
        for ctx,col in zip(layers[1:],material):
            ctx.set_matrix(c.get_matrix())
            ctx.new_path()
            ctx.append_path(path)
            source(ctx,col,a)
            if line:
                ctx.set_line_width(line)
                ctx.stroke()
            else:
                ctx.fill()
    source(c,color,a)
    if line:
        c.set_line_width(line)
        c.stroke()
    else:
        c.fill()

def save(x=0,y=0,angle=0,sx=1,sy=1):
    for ctx in layers:
        ctx.save()
    c.translate(x,y)
    c.rotate(angle)
    c.scale(sx,sy)

def restore():
    for ctx in layers:
        ctx.restore()

def path(points):
    c.new_path()
    c.move_to(*points[0])
    for p in points[1:]:
        if len(p)==6:
            c.curve_to(*p)
        else:
            c.line_to(*p)

def shape(points,col,a=1,line=0):
    path(points)
    paint(col,a,line)

def stroke(points,col,width=1,a=1):
    shape(points,col,a,width)

def clip():
    p = c.copy_path()
    for ctx in layers[1:]:
        ctx.set_matrix(c.get_matrix())
        ctx.new_path()
        ctx.append_path(p)
        ctx.clip()
    c.clip()

def rect(x,y,w,b,col,a=1,r=0,line=0):
    c.new_path()
    if r:
        for i,(u,t) in enumerate(((x+w-r,y+r),(x+w-r,y+b-r),(x+r,y+b-r),(x+r,y+r))):
            c.arc(u,t,r,(i-1)*pi/2,i*pi/2)
        c.close_path()
    else:
        c.rectangle(x,y,w,b)
    paint(col,a,line)

def oval(x,y,w,b,col,a=1,line=0):
    c.new_path()
    c.save()
    c.translate(x,y)
    c.scale(w,b)
    c.arc(0,0,1,0,tau)
    c.restore()
    paint(col,a,line)

def dot(x,y,r,col,a=1,line=0):
    oval(x,y,r,r,col,a,line)

def halo(x,y,w,b,col,a):
    save(x,y,0,w,b)
    dot(0,0,1,radial(0,0,1,(0,col,a),(.42,col,a*.56),(1,col,0)))
    restore()

def text(x,y,label,size,col,font='DejaVu Sans',center=True,bold=False):
    c.select_font_face(font,0,int(bold))
    c.set_font_size(size)
    bx,by,w,b,_,_ = c.text_extents(label)
    c.move_to(x-(bx+w/2 if center else 0),y-by-b/2)
    c.text_path(label)
    paint(col)

def wood(x,y,w,b,count=400,light='eeb475'):
    """Long, wandering grain, with short pores between the growth rings."""
    save(x,y)
    c.rectangle(0,0,w,b)
    clip()
    for _ in range(count):
        t = U(0,b)
        start = U(-.4*w,w)
        length = U(.04,.84)*w
        sway = U(-6,6)
        stroke([(start,t),(start+.4*length,t+sway,start+.5*length,t-sway,start+length,t+U(-2,2))],
               pick([ink,ink,light]),U(.3,1.5),U(.025,.19))
    restore()

def brass(x,w):
    return h(x,x+w,'382021','af6933','ffdb86','ae7031','58311c','351d17','c98c49')

def cylinder(x,w):
    return h(x,x+w,'1580bf','5080f0','8080ff','b080f0','eb80bf')

def screw(x,y,r=4):
    dot(x,y,r+1,'19161a')
    dot(x,y,r,grad(x-r,y-r,x+r,y+r,'e4cb94','67524a','24222a'))
    a = U(0,pi)
    stroke([(x-r*.8*cos(a),y-r*.8*sin(a)),(x+r*.8*cos(a),y+r*.8*sin(a))],ink,r*.36)
