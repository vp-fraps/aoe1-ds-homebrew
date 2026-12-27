"""Original title illustration. Uses only pixel primitives and a hand-lettered wordmark."""
from PIL import Image, ImageDraw
import random
import math


def title():
    rng=random.Random(222)
    canvas=Image.new("RGB",(256,192))
    d=ImageDraw.Draw(canvas)
    stops=[(0,"102032"),(49,"454060"),(90,"d56c4c"),(118,"ffc26b"),
           (128,"ffda8b"),(129,"ee9551"),(152,"7b5760"),(191,"132e40")]
    for (a,start),(b,end) in zip(stops,stops[1:]):
        for y in range(a,b+1):
            t=(y-a)/(b-a)
            rgb=tuple(round(c*(1-t)+v*t) for c,v in zip(bytes.fromhex(start),bytes.fromhex(end)))
            d.line((0,y,255,y),rgb)
    for i in range(66):
        x,y=rng.randrange(256),rng.randrange(58)
        d.point((x,y),rng.choice(("#826385","#dab795","#8c8492")))
    for r,c in ((33,"#ec8952"),(29,"#ffaf55"),(26,"#ffdd79"),(23,"#fff3b1")):
        d.ellipse((151-r,115-r,151+r,115+r),c)
    for i in range(24):
        x,y=rng.randint(0,255),rng.randint(81,117)
        d.line((x,y,x+rng.randint(3,29),y),rng.choice(("#fcab62","#ed885d","#ea8f56")))
    d.polygon([(0,110),(50,125),(114,117),(148,123),(192,115),(215,118),(255,106),(255,130),(0,130)],"#b16247")
    for x,y,w in [(199,98,36),(125,89,46),(84,77,54)]:
        base=127
        d.polygon([(x-w,base),(x,y),(x+w,base)],"#8a4543")
        d.polygon([(x+int(w*.21),base),(x,y),(x+w,base)],"#f4a858")
        for t in range(y+5,base,4):
            span=int(w*(t-y)/(base-y))
            d.line((x-span,t,x+span//5,t),"#804141")
        d.polygon([(x,y),(x-5,y+5),(x+5,y+5)],"#ffe184")
    for x in range(0,256,2):
        ht=int(4+3*math.sin(x/12)+rng.random()*4)
        d.line((x,132-ht,x,132),"#613641",2)
    for i in range(420):
        x,y=rng.randrange(256),rng.randrange(133,192)
        w=rng.randint(2,12)
        cl=rng.choice(("#ac6a59","#623e52","#c7855a","#354155"))
        if abs(x-146)<(y-118)*.48:cl=rng.choice(("#fba361","#ffe48c"))
        d.line((x,y,x+w,y),cl)
    ink="#101f2a"
    d.polygon([(0,137),(28,148),(92,169),(95,173),(47,176),(124,191),(0,191)],ink)
    d.polygon([(256,145),(212,157),(229,164),(185,173),(175,182),(143,192),(256,192)],ink)
    def palm(x,y,h):
        top=x+h//5
        d.line([(x,y),(x-1,y-h//2),(top,y-h)],ink,max(2,h//12))
        d.line([(x+3,y),(x+2,y-h//2),(top+2,y-h)],"#47303b")
        for direction in (-1,1):
            for arch,span in ((0,18),(9,33),(19,24),(12,11)):
                for i in range(span):
                    t=i/span
                    xx=top+direction*i
                    yy=y-h+round(13*t*t-arch*math.sin(2.6*t))
                    d.line((xx,yy,xx+direction*2,yy+rng.randrange(3,9)),ink)
    for x,y,h in ((-3,152,69),(21,158,58),(43,163,32),(225,170,47),(241,159,68),(213,175,25)):
        palm(x,y,h)
    for x,y,size in ((152,148,13),(113,164,18)):
        d.polygon([(x-size,y),(x+size,y-1),(x+size-4,y+3),(x-size+4,y+3)],ink)
        d.line((x-2,y,x-2,y-size-7),ink)
        d.polygon([(x-1,y-size-6),(x+size-3,y-4),(x-1,y-2)],"#fff1b1")
        d.line((x-2,y-size-7,x+size-1,y-5),ink)
    for x,y in [(47,76),(54,72),(173,76),(186,69),(194,74)]:
        d.line([(x-3,y-2),(x,y),(x+3,y-2)],"#3f2a39")
    lettering(d)
    return canvas


def lettering(d):
    # Nine rows per letter. Gold leaf, warmer lower bevel and a cast shadow.
    shapes={
        "C":"1d234140404041221c", "O":"1c224141414141221c",
        "U":"77414141414141221c", "R":"7c2222223c24222273",
        "N":"634251494945454271", "E":"7f212028382820217f",
        "S":"3d4340201c0201615e","M":"416355494141414141",
        "P":"7c4242427c40404040","I":"7f080808080808087f",
    }
    gold=["fffadb","ffedb3","ffe18a","ffc768","d48c3f","ffcc6d","e5a84c","f3cd71","ffecaa"]
    for ox,oy,col in ((1,4,"#12142c"),(-1,0,"#331e31"),(1,1,"#331e31"),(0,2,"#7f3827"),(0,0,None)):
        for i,key in enumerate("EMPIRESI"):
            for j,row in enumerate(bytes.fromhex(shapes[key])):
                for k in range(7):
                    if row&(64>>k):
                        x,y=28+i*25+3*k+ox,26+3*j+oy
                        d.rectangle((x,y,x+2,y+2),col or "#"+gold[j])
                        if not col:
                            d.point((x,y),"#fff5b2")
    for x in (13,144):
        for y in (17,62):
            d.line((x,y,x+98,y),"#daa057")
            d.line((x+15,y+2,x+84,y+2),"#906347")
            for u in (x,x+98):
                d.polygon([(u-3,y),(u,y-2),(u+3,y),(u,y+2)],"#fff1a7")
