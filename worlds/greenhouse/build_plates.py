#!/usr/bin/env python3
"""Perspective ironwork and botanical illustration for the glasshouse.
Blue in the material map marks glass (255) and flexible foliage (128).
"""
import sys
from pathlib import Path
sys.dont_write_bytecode = True
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'rainroom'))
from atelier import *

iron='152d30'
bronze='b99454'
sky='f7d790'

def exterior():
    mat(7,45,255)
    rect(0,0,1920,1080,v(0,735,'578998','bad2be','ffdda0','a6a477'))
    mat()
    halo(1125,270,607,517,'fff2bd',.85)
    for i in range(85):
        x,y=U(0,1920),U(20,550)
        halo(x,y,U(132,323),U(17,85),pick(['fffdeb','ffeacc','a1bdbe']),U(.04,.33))
    for j,shade in enumerate(['b2b494','819c84','607f71']):
        pts=[(-10,800)]
        for x in range(-10,1950,5):
            y=452+52*j+51*sin(x/197.+j)+24*sin(x/52.+5*j)+U(-9,9)
            pts.append((x,y))
        shape(pts+[(1950,800)],v(433+j*53,700,shade,'e4cd99'))
    for i in range(95):
        x,y=U(0,1920),U(495,683)
        b=U(39,144)
        for j in range(6):
            w=(j+1)*.03*b
            t=y+j*b*.11
            shape([(x,t-13),(x-w,t+b*.39),(x+w,t+b*.39)],'3e6658',.33)
    halo(966,636,175,138,'fff4cf',.9)

def flagstones():
    mat(103,156,0,'8013ab')
    rect(0,687,1920,410,'303631')
    levels=[687,699,714,734,761,800,854,931,1040,1194]
    for k,(y,Y) in enumerate(zip(levels,levels[1:])):
        for j in range(-13,14):
            s=(j-.5*(k%2))*.71
            x,X=960+(y-618)*s,960+(Y-618)*s
            w,W=(y-618)*.71,(Y-618)*.71
            if min(x,X)>1920 or max(x+w,X+W)<0: continue
            mat(92+11*k,151,0,'8017ac')
            col=pick(['a59774','a39d84','898979','938c74','807d69','a4997b'])
            pts=[(x+1,y+1),(x+w-1,y+1),(X+W-2,Y-2),(X+1,Y-2)]
            shape(pts,grad(x,y,X+W,Y,mix(col,sky,.16),col,mix(col,iron,.32)))
            mat()
            stroke(pts[:2],'ffe6a6',1,.78)
            save()
            path(pts)
            clip()
            for i in range(38):
                u,t=U(X-14,X+W+14),U(y,Y)
                stroke([(u,t),(u+U(2,33),t+U(-1.5,1.5))],pick([iron,sky]),U(.5,3.8),U(.04,.2))
            restore()
    mat()
    for x in (450,1470):
        halo(x,891,449,348,'0d2f2a',.81)
    halo(1013,792,174,288,'ffd892',.41)
    for i in range(32):
        x,y=U(444,1476),U(785,1080)
        save(x,y,U(-.62,.62))
        shape([(0,0),(12,-5,23,-3,31,1),(23,3,4,6,0,0)],pick(['86521e','675432','a8702a','cab05b']),.81)
        restore()

# All roof ribs recede to the same vanishing point. A double row of
# wrought iron, gilded intersections and open quatrefoils line each truss.
def archpoint(t,a):
    return 960+920*t*cos(a),610-97*t-786*t*sin(a)

def arch(t,width,col):
    stroke([archpoint(t,pi*i/128) for i in range(129)],col,width)

def structure():
    for j in range(31):
        a=pi*j/30
        p=archpoint(.335,a)
        q=archpoint(1.6,a)
        mat(61,91)
        stroke([p,q],'284443',7 if j%3==0 else 3)
        mat()
        stroke([(p[0]+2,p[1]),(q[0]+3,q[1])],'e3c78d',1.35,.81)
    for k,t in enumerate((.335,.416,.518,.66,.85,1.08)):
        col=mix('537064',iron,k/5)
        mat(57+k*12,79)
        arch(t,24*t,col)
        arch(t*.939,7*t,col)
        mat()
        arch(t*1.009,2*t,'f4d290')
        arch(t*.99,2*t,bronze)
        for j in range(57):
            a=pi*j/56
            x,y=archpoint(t*.969,a)
            mat(59+k*12,88)
            dot(x,y,t*20,col,line=t*3.4)
            mat()
            if j%4==0:
                dot(x,y,t*8,bronze)
                dot(x-1,y-2,t*4,sky)
        for side in [-1,1]:
            x,y=archpoint(t,0 if side==1 else pi)
            b=610+230*t-y
            w=39*t
            mat(60+12*k,86,0,cylinder(x-w*.5,w))
            rect(x-w*.5,y,w,b,h(x-w*.5,x+w*.5,col,'8a9165',col,iron,iron))
            for off,m in [(-12,1.65),(7,1.96),(26,1.49),(46,1.32),(b/t-39,1.46),(b/t-20,1.76)]:
                rect(x-w*m*.5,y+off*t,w*m,t*15,v(y+off*t,y+off*t+t*15,bronze,col,iron),r=t*3)
            mat()
            save(x,y,0,-side*t,t)
            stroke([(0,159),(5,34,54,6,157,-6)],col,10)
            for i in range(4):
                dot(24+i*17,70-i*16,13-i,col,line=3)
            restore()
    # Spoked fanlight, lunette glazing, double doors.
    mat(58,97)
    x,y=960,577
    for i in range(17):
        a=pi*i/16
        stroke([(x+67*cos(a),y-57*sin(a)),archpoint(.315,a)],'476259',3.5)
    for r in [69,78,176,184]:
        stroke([(x+r*cos(pi*j/96),y-r*.85*sin(pi*j/96)) for j in range(97)],'405850',4)
    rect(653,572,614,12,'29443e')
    for i in range(13):
        rect(658+50*i,578,4,111,'37584c')
    for xx in (857,1060):
        rect(xx,574,9,118,brass(xx,9))
    rect(652,682,615,8,'3f5144')
    mat()
    rect(652,574,615,2,'fed78a')
    for x in (948,973):
        dot(x,634,4,bronze)
    halo(972,616,181,131,'ffd990',.27)

def lamp(x,y,s):
    save(x,y,0,s,s)
    mat(117,74)
    stroke([(0,-500),(0,-39)],iron,3.5)
    dot(0,-36,8,iron,line=4)
    shape([(-39,-10),(-7,-32),(6,-32),(39,-10)],brass(-36,72))
    mat(118,79,0,'8080ff','ffae47')
    shape([(-31,-9),(31,-9),(21,52),(-21,52)],v(-9,52,'fca53d','fffcc5','ff932b'))
    mat(119,63)
    for f in [-1,-.47,.47,1]:
        stroke([(f*31,-8),(f*22,53)],iron,3)
    rect(-38,-13,76,7,iron,r=3)
    rect(-27,50,54,7,iron,r=3)
    shape([(-24,57),(24,57),(0,74)],brass(-24,48))
    dot(0,76,4,iron)
    restore()

def pot(x,y,s,z):
    mat()
    halo(x,y+3,s*196,s*32,'0c1513',.93)
    save(x,y,0,s,s)
    mat(z,177,0,cylinder(-103,206))
    body=h(-105,105,'471d18','924127','c76535','ec9656','b65532','64261f')
    shape([(-101,-158),(-73,-11),(-70,7,69,7,73,-11),(101,-158)],body)
    mat()
    for t in range(-139,-6,6):
        w=70-t*.18
        stroke([(-w,t),(0,t+9,w-34,t+9,w,t)],'5c2a1d',U(.55,2.1),U(.16,.41))
    shape([(-101,-150),(101,-150),(93,-119),(-98,-107)],v(-149,-108,(0,'341313',.9),(1,'411a11',0)))
    mat(z+1,153,0,cylinder(-114,228))
    rect(-112,-169,224,38,body,r=8)
    oval(0,-168,112,16,'ec9351')
    oval(0,-167,102,11,'241c19')
    mat()
    for t in [-131,-124,-20]:
        w=105 if t<-80 else 73
        stroke([(-w,t),(0,t+9,w*.66,t+6,w,t)],'f79a50',2,.65)
    for i in range(200):
        dot(U(-68,68),U(-123,-8),U(.3,1.75),pick([ink,sky]),U(.12,.32))
    restore()

def leaf_normal(a,t):
    return bytes((int(128-t*sin(a)),int(128+t*cos(a)),218)).hex()

def leaf(x,y,angle,L,w,col,z,split=False):
    """Two twisted blades, a folded midrib and a translucent vein network."""
    save(x,y,angle,L/210,w/80)
    tint=mix(col,'cbd25e',U(.16,.47))
    shadow=mix(col,'031d21',.59)
    for s in [-1,1]:
        save(0,0,0,1,s)
        if split:
            pts=[(0,0),(-57,46,-9,88,35,81),(16,65,9,36,18,24),
                 (19,57,52,86,83,74),(55,63,52,38,42,28),
                 (64,60,92,78,125,56),(93,51,83,28,76,19),
                 (110,48,138,59,159,39),(139,36,113,17,109,13),
                 (157,36,180,23,210,0),(142,5,51,-1,0,0)]
        else:
            pts=[(0,0),(24,62,96,98,210,0),(159,17,54,-2,0,0)]
        mat(z,89,128,v(0,83,leaf_normal(angle,s*74),leaf_normal(angle,-s*49)))
        shape(pts,grad(24,0,139,65,col if s>0 else tint,shadow if s>0 else col,tint))
        mat()
        save()
        path(pts)
        clip()
        for i in range(15):
            u=i*11+6
            end=U(28,79)
            stroke([(u,1),(u+22,12,u+23,end*.76,u+67,end)],tint,1.4 if i%3==0 else .56,.64 if i%3==0 else .48)
        restore()
        stroke(pts[:-1] if split else pts[:2],tint,1.35,.63)
        restore()
    stroke([(0,0),(61,1,152,6,210,0)],tint,2.15,.82)
    restore()

def aroid(x,y,s,z,count,split=True):
    for i in range(count):
        a=i/count*pi*1.37-2.18+U(-.28,.28)
        X=x+s*(sin(a)*U(79,195))
        Y=y-s*(U(81,166)+cos(a)*U(80,185))
        color=pick(['1c6751','407341','407842','245948','28614e','5c8838'])
        mat(z,124,128)
        stem=[(x+U(-24,24)*s,y),(x,y-113*s,X+U(-32,32)*s,Y+46*s,X,Y)]
        stroke(stem,'284429',7*s)
        stroke(stem,'91a94c',2.3*s)
        leaf(X,Y,a-1.48+U(-.68,.68),s*U(115,212),s*U(48,87),color,z+i,split)

def palm(x,y,X,Y,bow,span,z):
    # Pendulous alternate pinnae, tapering towards the blade tip.
    def at(t):
        return (x+(X-x)*t,y+(Y-y)*t-4*bow*t*(1-t))
    stem=[at(i/60) for i in range(61)]
    mat(z,130,128)
    stroke(stem,'2c5234',span*.033)
    stroke(stem,'b8b55a',span*.011)
    base=pick(['175344','2e603c','3d6b32','286140','1c563d'])
    for side in (-1,1):
        for i in range(31):
            t=.17+i*.027+U(-.009,.009)
            u,f=at(t)
            a=atan2(Y-y-4*bow*(1-2*t),X-x)
            d=span*(.17+.83*sin(t*pi)**.71)*U(.68,1.12)
            angle=a+side*U(.47,1.32)
            endx=u+cos(angle)*d
            endy=f+sin(angle)*d+d*.51
            dx,dy=cos(angle)*d*.54,sin(angle)*d*.54
            wx,wy=-sin(angle)*d*.07,cos(angle)*d*.07
            col=mix(base,'b0bf50',U(0,.49))
            mat(z,105,128,leaf_normal(angle,side*60))
            shape([(u,f),(u+dx+wx,f+dy+wy,endx+wx,endy-d*.24+wy,endx,endy),
                   (endx-wx,endy-d*.28-wy,u+dx-wx,f+dy-wy,u,f)],
                  grad(u,f,endx,endy,col,mix(base,'072c2a',.53)))
            mat()
            stroke([(u,f),(u+dx,f+dy,endx,endy-d*.26,endx,endy)],'b7cc60',.9,.49)

def fern(x,y,s,z):
    for j in range(12):
        a=j*.32-1.81
        dx=sin(a)*U(170,307)*s
        dy=-cos(a)*U(128,211)*s
        sag=s*U(88,167)
        def pos(t):
            return (x+dx*t,y+dy*t-sag*sin(t*pi))
        pts=[pos(i/28) for i in range(29)]
        mat(z,119,128)
        stroke(pts,'839343',2*s)
        shade=pick(['85ab4d','4d822f','438143','9cb241','517638'])
        for i in range(4,28):
            t=i/28
            u,f=pts[i]
            direction=atan2(dy-sag*pi*cos(t*pi),dx)
            for side in [-1,1]:
                scale=s*(.35+sin(pi*t)*.8)*U(.64,1.28)
                save(u,f,direction+side*U(.44,1.05),scale,side*scale)
                mat(z+j,112,128,leaf_normal(direction,side*50))
                shape([(0,0),(6,-1,20,-12,29,-9),(33,-4),(29,-2),(36,2),(33,6),(28,6),
                       (28,11),(16,13,10,3,0,0)],h(0,33,'204738',shade,'a4bf69'))
                restore()

def lilies(x,y,s,z):
    for i in range(8):
        X=x+U(-97,84)*s
        Y=y-U(56,161)*s
        mat(z,121,128)
        stroke([(x,y),(x,y-58*s,X-8*s,Y+49*s,X,Y)],'709242',3*s)
        save(X,Y,U(-.69,.69),s,s)
        mat(z+1,112,128,h(-24,24,'2048bd','8080ff','dc71d2'))
        shape([(0,0),(-21,-12,-24,-44,16,-60),(9,-34,28,-16,0,0)],
              grad(-21,-43,10,0,'fff7cb','f6e7ad','aec266','528142'))
        mat()
        stroke([(0,-4),(-5,-34)],'dfa237',4)
        restore()

def orchid(x,y,s,side):
    # A spray of moth orchids set against the broad leaves.
    save(x,y,0,s*side,s)
    for j in range(2):
        w=136 if j==0 else 218
        b=280 if j==0 else 191
        pts=[(w*t*t,-b*(1.45*t-.45*t*t)-24*sin(t*pi)) for t in (i/40 for i in range(41))]
        mat(227,116,128)
        stroke(pts,'576434',4)
        for i in range(23,41,3):
            u,f=pts[i]
            k=(1.3-(i-23)*.043)*U(.75,1.14)
            X,Y=u+U(-20,14),f+(-1 if i%2 else 1)*U(9,25)
            mat(229,106,128)
            stroke([(u,f),(X,Y)],'998b4f',2)
            save(X,Y,U(-.8,.8),k,k)
            for a in [0,2.47,-2.47,1.28,-1.28]:
                save(0,0,a)
                mat(232,95,128,v(-24,0,'8080ff','80d5c1'))
                shape([(0,0),(-24,-26,-2,-35,8,-24),(16,-16,6,-3,0,0)],
                      v(-29,1,'fff0bd','f89462','d44b32','923323'))
                mat()
                stroke([(0,-1),(3,-12),(1,-19)],'f4a06a',1)
                restore()
            dot(0,3,6,'9c3226')
            dot(0,1,3.5,'fdd36a')
            restore()
    restore()

def hanging(x,y,s,z):
    for side in (-1,1):
        mat(z,125)
        stroke([(x,y-318*s),(x+side*89*s,y+14*s)],bronze,2*s)
    pot(x,y+103*s,.68*s,z)
    for j in range(14):
        xx=x+U(-77,77)*s
        yy=y-U(10,82)*s
        b=U(71,252)*s
        a=U(0,6)
        pts=[(xx+s*16*sin(a+i*.45),yy+i*b/20) for i in range(21)]
        mat(z+5,163,128)
        stroke(pts,'52682e',2*s)
        for i in range(0,21,2):
            u,f=pts[i]
            k=s*(1.2-i*.033)
            leaf(u,f,U(.41,2.74),k*34,k*16,pick(['4d7738','859c45','254c32']),z+6)

exterior()
flagstones()
structure()
for side in (-1,1):
    for i in range(8):
        x=960+side*(138+44*i)
        y=695+i*9
        pot(x,y,.31+i*.022,105+i)
        aroid(x,y-51-i*3,.38+i*.043,110+i,8,False)
    lamp(960+side*159,466,.53)
    lamp(960+side*355,326,.8)
    for i in range(6):
        palm(960+side*603,739,960+side*U(120,752),U(126,622),U(106,178),U(64,120),137)
    for j in range(3):
        x=960+side*(298+j*135)
        y=789+j*37
        pot(x,y,.65+j*.16,147+j*6)
        aroid(x,y-99-j*23,.63+j*.18,150+j*6,7)
        lilies(x,y-101-j*23,.83+j*.06,166)
    hanging(960+side*516,146+.0+side*45,.94,169)
    for i in range(9):
        palm(960+side*899,865,960+side*U(255,1100),U(-61,618),U(123,299),U(120,246),181)
    x=960+side*718
    pot(x,982,1.39,191)
    aroid(x,745,1.4,199,13)
    fern(960+side*506,845,.91,213)
    pot(960+side*458,959,.76,212)
    fern(960+side*458,834,.72,216)
    aroid(960+side*962,1149,1.64,226,12)
    orchid(960+side*812,910,1.0+side*.11,-side)
    fern(960+side*702,1128,1.33,238)
lamp(960,267,1.11)
finish()
