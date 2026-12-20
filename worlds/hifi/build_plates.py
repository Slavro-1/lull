#!/usr/bin/env python3
"""A walnut console, an original jazz sleeve and a push-pull valve amplifier."""
import sys
from pathlib import Path
sys.dont_write_bytecode = True
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'rainroom'))
from atelier import *

black = '100f12'
paper = 'ead7ae'
steel = 'd6c5ad'

def metal(x,w):
    return h(x,x+w,'312d2b','91857a','e7dcc1','8a8780','453f3d','847b6c','312825')

def room():
    mat(18,169)
    rect(0,0,1920,1080,v(0,650,'352222','140e12'))
    for x in range(-8,1937,23):
        rect(x,0,16,634,h(x,x+16,'140f13','533021','301c1c'))
        rect(x+14,0,1,634,'a1693e')
    mat(74,161,0,'801db3')
    rect(0,77,1920,1003,v(77,1080,'231518','814127','46231f','191116','6b3822'))
    mat()
    wood(0,78,1920,990,2300)
    halo(824,934,1530,112,black,.89)
    rect(0,1035,1920,45,v(1035,1080,'ab6a39','482323','211316'))
    wood(0,1035,1920,45,220)

def chassis():
    for x in [144,1043,1295,1721]:
        mat(125,97,0,cylinder(x,108))
        rect(x,912,108,68,metal(x,108),r=12)
        rect(x,933,108,31,black,r=5)
    for x,w,y in [(72,1124,66),(1220,633,90)]:
        mat(129,139,0,'8026c0')
        rect(x,y,w,939-y,v(y,945,'a25a30','6e3f2a','9b542b','54301f','b66c39','472820'),r=17)
        mat()
        wood(x+4,y+5,w-8,929-y,1200)
        rect(x+2,y+2,w-4,930-y,'faca84',.53,14,2)
        rect(x+5,638,w-10,8,black,.86)
        rect(x+5,646,w-10,3,'d69354',.57)
    mat(163,85,0,'8029c8')
    rect(102,94,1064,516,black,r=13)
    rect(105,97,1058,509,grad(112,85,1029,649,'877d6e','383434','51463d','29262a'),r=11)
    mat()
    wood(112,102,1042,493,1050,'fdfad4')
    for x in [121,1146]:
        for y in [113,588]:
            screw(x,y,6)
    for i in range(17):
        rect(1043,356+i*8,82,3.6,black,r=1.8)
    text(1081,542,'33   •   45',13,steel)
    for x in (1054,1106):
        dot(x,503,20,black)
        dot(x,501,17,metal(x-17,34))
    mat(204,55,0,'8080ff','ff5c0a')
    dot(1054,501,4,'fe8835')
    for x in [156,202]:
        mat(182,65)
        rect(x-16,518,36,51,black,r=5)
        rect(x-15,515,34,48,v(515,563,'d4cbb7','80786a','ddd3bc'),r=4)
        mat()
        rect(x-10,523,23,3,'363336')
    text(181,580,'S T A R T    /    C U E',8,steel)

def platter():
    save(557,324,0,1,.557)
    mat()
    halo(18,61,498,481,'08080a',.97)
    mat(176,81,0,cylinder(-434,868))
    for yy,r,col in [(49,437,black),(42,433,metal(-433,866)),(29,435,black),(22,434,metal(-434,868)),(10,432,'18171a'),(0,423,'252124')]:
        dot(0,yy,r,col)
    for j in range(153):
        a=j*pi/152
        for y in (19,38):
            oval(432*cos(a),432*sin(a)+y,3.9*sin(a)+.4,4.1,'b9ae97')
    mat(185,56,255,'801fac')
    dot(0,0,419,radial(0,0,418,'14131a','0c0f14','18181b'))
    mat()
    for j in range(147,417,2):
        dot(0,0,j,pick(['0a090e','605451','494947','090a0b']),U(.08,.46),U(.49,1.25))
    for r in (147,171,219,275,342,406,414):
        dot(0,0,r,'030508',.85,4)
        dot(0,0,r-2,'615d5a',.64,.94)
    dot(0,0,130,'03070a')
    dot(0,0,123,'d14d26')
    dot(0,0,115,'ffbc68',.92,1.5)
    dot(0,0,81,'1b2227')
    for i in range(7):
        dot(0,0,32+i*7,'fab556',.82,2.6)
    dot(0,0,24,paper)
    text(0,-96,'R E V E R I E',14,paper,bold=True)
    text(0,96,'S T E R E O    •    0 7',11,paper)
    text(-96,0,'A',23,paper,bold=True)
    mat(203,38)
    rect(-9,-23,18,26,metal(-9,18))
    dot(0,-23,9,steel)
    restore()

def arm():
    for y,r,col in [(202,89,black),(194,85,metal(932,170)),(178,82,black),(174,70,'45403c'),
                    (169,63,metal(954,126)),(155,58,'373331')]:
        mat(190,64)
        oval(1017,y,r,r*.64,col)
    mat()
    for i in range(26):
        a=pi*i/25
        stroke([(1017+77*cos(a),180+49*sin(a)),(1017+72*cos(a),180+45*sin(a))],paper,1.4)
    pts=[(1043,115),(1004,218),(983,393,943,407,885,435),(832,465)]
    mat(211,51)
    for l,col in [(25,'111115'),(19,'978f82'),(13,'514b45'),(6,'e7dbc4'),(2,'fff2d6')]:
        stroke(pts,col,l)
    save(1016,152,.28)
    for y,w,b,col in [(-69,88,56,metal(-44,88)),(-25,79,32,black),(10,62,50,metal(-31,62))]:
        rect(-w/2,y,w,b,col,r=6)
    mat()
    for j in range(20):
        rect(j*4-40,-62,1,43,'130e14',.72)
    dot(0,26,15,'2c2827')
    screw(0,26,9)
    restore()
    save(861,451,-.5)
    mat(219,74)
    rect(-96,-21,103,44,'101216',r=5)
    rect(-96,-29,100,44,v(-29,15,'706761','322f30','151518'),r=5)
    rect(-95,11,63,9,'ae361e',r=2)
    mat()
    for j in range(3):
        rect(-64+j*15,-20,8,24,black,r=4)
    screw(-82,-9,5)
    stroke([(-14,-27),(-15,-50),(9,-58)],paper,4)
    restore()

def meter(x,channel):
    for w,b,col in [(268,174,'ddd0b9'),(265,171,'403631'),(256,162,'141112'),(244,150,'36251b')]:
        mat(194,75)
        rect(x-w/2,792-b/2,w,b,col,r=13)
    mat(180,64,0,'8080ff',radial(x,850,151,'ffaf41','df6b11','351509'))
    rect(x-117,722,234,141,radial(x,820,155,'edb767','ca7939','603014'),r=8)
    mat()
    mat(180,64)
    for i in range(45):
        a=(i-22)*.038
        save(x,853,a)
        color='a02414' if i>32 else '30211c'
        rect(-.85,-111,1.7,10 if i%4==0 else 5,color)
        rect(-2.2,-99,4.4,5 if i>32 else 2,color)
        if i%4==0 and i>0:
            text(0,-121,['20','10','7','5','3','2','1','0','1','2','3'][int(i/4)-1],10,color,bold=True)
        restore()
    text(x,798,'VU',22,'291917','DejaVu Serif',bold=True)
    text(x,818,channel,10,'4d2a19')
    mat()
    rect(x-116,725,231,134,v(725,859,(0,'321616',.42),(.22,'fda741',0),(1,'fcd483',.15)),r=8)
    for s in (-1,1):
        screw(x+s*118,717,3.4)
        screw(x+s*118,866,3.4)

def panel():
    mat(205,104)
    rect(99,673,1068,238,'241d1a',r=8)
    rect(104,676,1058,230,grad(107,651,1198,892,'978172','d5c3a9','a69b8a','625a51','ada18b'),r=6)
    mat()
    wood(108,678,1050,225,1340,'fff9ed')
    for x in (118,1149):
        for y in (692,889):
            screw(x,y,5)
    for x,channel in [(453,'L E F T'),(735,'R I G H T')]:
        meter(x,channel)
    for i in range(39):
        a=-2.43+i*.128
        stroke([(208+69*sin(a),789-69*cos(a)),(208+sin(a)*(78 if i%4==0 else 74),789-cos(a)*(78 if i%4==0 else 74))],black,1.6)
    for y,r,col in [(795,64,black),(790,60,metal(148,120)),(785,56,grad(164,728,252,839,'efe3c9','a4998a','4c4844','c0b6a0'))]:
        mat(213,64)
        dot(208,y,r,col)
    mat()
    for r in range(7,55,2):
        dot(208,785,r,'453b31',.38,.6)
    stroke([(183,753),(175,742)],black,4)
    text(208,885,'V O L U M E',11,black,bold=True)
    mat(188,37)
    rect(897,739,238,103,'352b26',r=10)
    rect(901,743,230,95,'100e0f',r=7)
    mat()
    rect(907,748,218,83,v(748,829,(0,'8a5230',.29),(.47,'854521',0),(1,'ce6c33',.1)),r=5)
    text(1016,712,'R E V E R I E',18,black,bold=True)
    text(1016,868,'S T E R E O    /    M O D E L    0 7',10,black)

def sleeve():
    x,y=1300,128
    mat(133,146)
    for margin,col in [(31,'281814'),(28,brass(1270,532)),(23,'623523'),(14,'b6733b'),(10,'1b1312')]:
        rect(x-margin,y-margin,472+margin*2,472+margin*2,col,r=3)
    mat()
    for a in (0,pi/2,pi,pi*1.5):
        save(x+236,y+236,a)
        wood(-250,-257,496,12,57)
        stroke([(-265,-265),(-246,-246)],black,1.5)
        restore()
    save(x,y)
    mat(144,211)
    rect(0,0,472,472,paper)
    mat()
    c.rectangle(0,0,472,472)
    clip()
    red,blue,teal='cf4127','162027','216768'
    text(24,46,'blue hour',67,blue,'Lato',False,True)
    text(29,97,'A O I    T R I O',20,red,'Lato',False,True)
    text(417,42,'R  /  07',15,blue,'Lato',True,True)
    text(417,62,'STEREO',10,blue)
    dot(302,243,134,red)
    for i in range(14):
        u=27+i*14
        shape([(u,462),(u,154+i*8),(u+8,141+i*8),(u+8,451)],blue)
    for i in range(9):
        col=[teal,blue,teal,blue,blue,red,teal,blue,blue][i]
        yy = 163+32*i
        shape([(-12,yy),(184,yy+223,314,yy-130,498,yy+37),(498,yy+83),
               (342,yy-77,173,yy+234,-12,yy+26)],col)
    rect(0,448,472,24,paper)
    text(27,460,'R E V E R I E    R E C O R D S',9,blue,'Lato',False,True)
    restore()
    mat(156,138)
    rect(1250,624,569,14,v(624,638,'d39656','61331d','281717'),r=4)

def valve(x):
    mat(190,61,0,cylinder(x-44,88))
    rect(x-47,857,94,28,metal(x-47,94),r=9)
    rect(x-43,836,86,36,h(x-43,x+43,'1c1716','4f372b','0e0d0e','372823'),r=12)
    shell=[(x-34,850),(x-42,822,x-43,748,x-39,734),(x-38,711,x-11,709,x-5,701),
           (x,694),(x+5,701),(x+14,709,x+38,711,x+39,734),(x+43,748,x+42,822,x+34,850)]
    shape(shell,h(x-43,x+43,'924525','3a1f13','100f12','230f0d','6c3219'))
    mat()
    stroke(shell,'e29a55',1.3,.82)
    for j in [-20,-9,9,20]:
        rect(x+j-2,728,4,120,metal(x+j-2,4))
    for j in range(12):
        rect(x-25,745+j*7,50,3,'97614a',.8)
    for s in [-1,1]:
        mat(197,58,0,'8080ff','ff5708')
        stroke([(x+s*18,837),(x+s*15,745),(x+s*8,733),(x+s*5,833)],'ff941e',2.6)
        mat()
        halo(x+s*11,794,29,87,'ff4a0b',.63)
    for yy in [730,819,834]:
        rect(x-26,yy,52,6,v(yy,yy+6,'c88a4c','4b291a','140e0e'),r=2)
    stroke([(x-31,780),(x-33,727,x-31,730,x-18,718)],'fff5cb',3.2,.62)
    stroke([(x+32,753),(x+35,800,x+33,815,x+27,837)],'ffd991',1.5,.54)
    text(x,857,'6L6',11,'bd986d')

def amplifier():
    mat(156,130)
    rect(1250,672,571,238,'ad693b',r=9)
    rect(1253,674,565,233,'171315',r=8)
    mat()
    for x in range(1268,1810,8):
        rect(x,689,3,201,'573326',.65)
    rect(1262,867,546,27,v(867,894,'3f3025','1d1515','0b0b10'))
    for x in [1326,1466,1606,1746]:
        halo(x,796,112,147,'ec410d',.52)
        valve(x)
    for x in (1264,1807):
        for y in (684,895):
            screw(x,y,5)
    text(1536,925,'P U S H    /    P U L L',10,paper)

room()
chassis()
platter()
arm()
panel()
sleeve()
amplifier()
finish()
