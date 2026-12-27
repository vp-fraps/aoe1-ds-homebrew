"""Original pixel art for the DS. Deterministic, no commercial game files."""
from pathlib import Path
import math
import random
from PIL import Image, ImageDraw

out = Path("assets")
out.mkdir(exist_ok=True)
rng = random.Random(127)
pick = rng.choice
rand = rng.randint

def save(name, data):
    dst = out / (name + ".bin")
    if not dst.exists() or dst.read_bytes() != data:
        dst.write_bytes(data)

def rgb15(rgb):
    r,g,b = rgb
    return 32768 | (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)

def bitmap(name, im):
    import array
    pixels = array.array('H',map(rgb15,im.get_flattened_data() if hasattr(im,'get_flattened_data') else im.getdata()))
    save(name, pixels.tobytes())

W,H = 960,480
world = Image.new("RGB",(W,H),"#e7bc72")
d = ImageDraw.Draw(world)
def centre(a,b):
    return 480+10*(a-b),5+5*(a+b)

def river(y):
    return round(480+20*math.sin((y-235)/40)*min(1,abs(y-235)/165))

def ford(y):
    return min(abs(y-v) for v in (115,235,365)) <= 9

def palm(x,y):
    lean = pick([-4,2,4,0])
    h=rand(13,20)
    d.ellipse((x-8,y-2,x+4,y+2),'#80783b')
    d.line((x-4,y,x+lean-8,y-4),'#897537',2)
    d.line((x,y,x+lean,y-h),'#6b472e',3)
    d.line((x,y-1,x+lean,y-h),'#d39854')
    x+=lean
    y-=h
    for side in (-1,1):
        for dx,dy in [(8,6),(11,1),(8,-4),(3,-7)]:
            dx*=side
            mid=(x+dx//2,y+dy//2-3)
            d.line([(x,y),mid,(x+dx,y+dy)],'#203f2b',3)
            d.line([(x,y-1),mid,(x+dx,y+dy-1)],pick(['#3a793d','#37704c','#548637']),2)
            d.line([(x,y-2),(mid[0],mid[1]-1),(x+dx,y+dy-2)],pick(['#95b745','#bccc56']))
    d.rectangle((x-2,y,x+1,y+2),'#904c21')
    d.point((x-1,y),'#ffd04c')

def temple(x,y):
    # Terraced sandstone shrine with a pair of tall towers, seen from above.
    for i in range(4):
        w,h=35-i*3,16-i
        t=y-i*2
        d.polygon([(x-w,t),(x,t-h),(x+w,t),(x,t+h)],fill='#edb85c',outline='#855331')
        d.line([(x-w,t),(x,t-h),(x+w,t)],'#fff0ae')
    def slab(x,y,w,h,top,west,east):
        r=w//2
        d.polygon([(x-w,y),(x-w,y-h),(x,y+r-h),(x,y+r)],west,'#693e28')
        d.polygon([(x,y+r),(x,y+r-h),(x+w,y-h),(x+w,y)],east,'#653927')
        d.polygon([(x-w,y-h),(x,y-r-h),(x+w,y-h),(x,y+r-h)],top,'#ffecaa')
    slab(x,y-8,20,13,'#edc879','#e69d4b','#a25836')
    slab(x,y-20,21,3,'#ffda88','#25a7aa','#145361')
    for s in (-1,1):
        xx=x+s*13
        slab(xx,y-5,10,21,'#ffd678','#edb856','#b46933')
        slab(xx,y-24,11,3,'#f8d484','#41b4ad','#225764')
        slab(xx,y-27,12,2,'#ffe49e','#e89932','#98542d')
        d.line((xx-5,y-6,xx-5,y-20),'#fff2b0',2)
        d.line((xx+4,y-6,xx+4,y-20),'#884124',2)
    d.rectangle((x-4,y-13,x+4,y+1),'#422f29')
    d.rectangle((x-5,y-15,x+5,y-13),'#ffdf78')
    d.line((x,y-25,x,y-46),'#5a4432')
    d.polygon([(x+1,y-46),(x+14,y-43),(x+1,y-39)],'#c44225')
    d.line((x+1,y-45,x+8,y-43),'#ffbd50')

def rock(x,y):
    for i in range(3):
        q=x+rand(-7,6)
        k=y+rand(-2,2)
        a=rand(3,6)
        d.polygon([(q-a,k),(q-a+2,k-a),(q+2,k-a),(q+a,k-1),(q,k+2)],'#825438','#654334')
        d.polygon([(q-a+1,k-1),(q-a+2,k-a),(q+2,k-a),(q,k-1)],'#df9954')
        d.line((q-a+2,k-a,q+1,k-a),'#fff0ac')

# Dunes, irrigated fields and eddies.
for y in range(H):
    for x in range(W):
        dx=abs(x-river(y))
        n=math.sin(.03*x+.05*y)+math.cos(.07*x-.09*y)+math.sin(.14*y-.06*x)
        if dx<=19:
            c=('#087388','#098799','#12969d','#2eb9ac','#86d2ab')[min(4,dx//4)]
        elif dx<23:
            c='#ffe59a'
        elif dx<70+11*n and not ford(y):
            c=pick(['#8ba84d','#88a142','#95af4b']) if n<.4 else '#a7b752'
        elif n>1.3: c='#f3cb7c'
        elif n<-.8: c='#dca75d'
        else: c='#eab968'
        d.point((x,y),c)
for _ in range(17700):
    x,y=rand(1,W-2),rand(1,H-2)
    dx=abs(x-river(y))
    if dx<=17: c=pick(['#91f7d8','#56cdc5','#007884'])
    elif world.getpixel((x,y))[0]<180:
        c=pick(['#698636','#5b8730','#c5cc5b'])
    else: c=pick(['#ffd884','#cc914b','#f4c578'])
    d.line((x,y,x+rand(0,3),y),c)
for y in (115,235,365):
    x=river(y)
    for k in range(-9,10,4):
        for i in range(-30,30,7):
            a=x+i+(k%3)*2
            d.rectangle((a,y+k,a+6,y+k+3),pick(['#bc7f43','#d0914c','#bd804c']),outline='#895836')
            d.line((a+1,y+k,a+5,y+k),'#fada88')
    for a in (x-23,x+21):
        for b in (y-10,y+10):
            d.rectangle((a-2,b-5,a+2,b+1),'#855335')
            d.rectangle((a-2,b-5,a+1,b-4),'#ffe799')
blocked=bytearray(48*48)
objects=[]
for a in range(48):
    for b in range(48):
        x,y=centre(a,b)
        i=a+b*48
        if abs(x-river(y))<=19 and not ford(y):
            blocked[i]=1
            continue
        if abs(y-235)<=55 and abs(x-480)<=130: continue
        if abs(x-river(y))<25 or ford(y): continue
        if any(abs(x-u)+2*abs(y-v)<46 for u,v in [(417,172),(580,327),(288,257),(701,248),(474,65)]): continue
        if rng.random()<(.145 if abs(x-river(y))<85 else .057):
            blocked[i]=1
            objects.append((y,x,pick([palm,palm,rock])))
for u,v in [(417,172),(580,327),(288,257),(701,248)]:
    objects.append((v,u,temple))
    for a in range(48):
        for b in range(48):
            x,y=centre(a,b)
            if abs(x-u)+2*abs(y-v)<31:blocked[a+b*48]=1
for x,y in [(372,171),(381,159),(453,162),(597,172),(606,181),(361,307),(376,316),(536,316),(552,164),(583,160),(568,173)]:
    objects.append((y,x,palm))
    for a in range(48):
        for b in range(48):
            u,v=centre(a,b)
            if abs(x-u)+2*abs(y-v)<10:blocked[a+b*48]=1
for y,x,kind in sorted(objects,key=lambda obj:obj[0]): kind(x,y)
# Only the component connected to the main ford can receive orders.
reachable = {23*48+23}
todo = list(reachable)
for p in todo:
    for q in (p+1,p-1,p+48,p-48):
        if 0<=q<48*48 and abs(p%48-q%48)<=1 and not blocked[q] and q not in reachable:
            reachable.add(q)
            todo.append(q)
blocked=bytearray(int(i not in reachable) for i in range(48*48))
fixed = bytearray([1]) * (64 * 64)
for row in range(48):
    start=(row+8)*64+8
    fixed[start:start+48]=blocked[row*48:(row+1)*48]
save('walls',fixed)
# Feed the same obstacle and river coordinates to the local terrain converter.
from struct import pack
import itertools
save('scenery',pack('<480H',*(river(y) for y in range(H)))+b''.join(
    pack('<HHH', x,y, [palm,rock,temple].index(kind)) for y,x,kind in objects))
indexed=world.quantize(256,dither=Image.Dither.NONE)
colors=bytes(indexed.getpalette()).ljust(768,b'\0')
encoded=bytearray(pack('<256H',*(rgb15(colors[i:i+3]) for i in range(0,768,3))))
for v,group in itertools.groupby(indexed.tobytes()):
    n=sum(1 for _ in group)
    while n:
        encoded.extend((min(255,n),v))
        n-=min(255,n)
save("world",encoded)

# Font shared with C. Code points 32..90, one byte per row.
glyphs={
' ': '00000', 'A':'699F99','B':'E9E99E','C':'788887','D':'E9999E','E':'F8E88F','F':'F8E888',
'G':'789997','H':'99F999','I':'E4444E','J':'111196','K':'9ACA99','L':'88888F','M':'9FF999',
'N':'9DDB99','O':'699996','P':'E99E88','Q':'6999A5','R':'E99EA9','S':'78611E','T':'F44444',
'U':'999996','V':'999966','W':'999FF9','X':'996699','Y':'996444','Z':'F1248F',
'0':'699996','1':'4C444E','2':'69124F','3':'E1611E','4':'99F111','5':'F8E11E','6':'68E996','7':'F12444',
'8':'696996','9':'699716','-':'00F000','/':'112448','+':'044F44','.':'000004',':':'040040','>':'842248',
'!':'444404','?':'E12404','%':'922449','<':'124421'
}
save("letters",bytes(int(c,16) for i in range(32,91) for c in glyphs.get(chr(i),'').ljust(6,'0')))
navy='#112532'
ink='#0a1a25'
cream='#fff0c1'
gold='#ffbc4c'
muted='#a3bfba'
teal='#63e4ca'
panel=Image.new('RGB',(256,192),navy)
d=ImageDraw.Draw(panel)
def label(x,y,s,c=cream,k=1):
    for a in s:
        for i,row in enumerate(glyphs.get(a,'')):
            for j in range(4):
                if int(row,16)&(8>>j):
                    d.rectangle((x+j*k,y+i*k,x+(j+1)*k-1,y+(i+1)*k-1),c)
        x+=k*5
d.rectangle((0,0,255,31),ink)
d.line((0,31,255,31),'#79633c')
for i in range(3):
    d.line((8+i*2,17+i*3,28-i*2,17+i*3),[gold,'#dc8143','#a65a32'][i])
d.ellipse((12,5,24,17),gold)
d.line((9,18,27,18),ink)
label(36,9,'AOE I',cream,2)
label(95,12,'LE GUE DU NIL',gold)
label(209,12,'DS / 01',muted)
label(9,41,'CARTE',gold)
label(151,41,'SELECTION',gold)
d.rectangle((8,54,139,126),ink,outline='#947443')
mini=world.resize((128,64),Image.Resampling.BOX)
for x in range(128):
    for y in range(64):
        if abs(x-64)+2*abs(y-32)<=63:
            panel.putpixel((x+10,y+58),mini.getpixel((x,y)))
label(190,60,'/ 100',muted)
label(151,80,'EN MARCHE',muted)
label(151,96,'GROUPES  L +',gold)
for i in range(4):
    x=151+i*24
    d.rectangle((x,108,x+20,124),'#1c3947',outline='#417073')
    label(x+8,113,str(i+1),cream)
d.line((8,133,247,133),'#496162')
label(9,143,'X  TOUS',teal)
label(92,143,'B  ANNULER',teal)
label(185,143,'START  TEST',teal)
d.rectangle((0,160,255,191),ink)
label(10,169,'IPS',gold)
label(72,169,'RAM LIBRE',gold)
label(148,169,'KIO',muted)
label(186,169,'UNITES',gold)
bitmap("panel",panel)

# Alternate dashboard for the settlement. The terrain remains unobstructed.
d.rectangle((0,0,255,31),ink)
for i,(txt,col) in enumerate(zip(['NOURR.','BOIS','OR','PIERRE'],['#ff8560','#fbcd7c','#ffd93d','#bdccda'])):
    x=9+i*62
    d.rectangle((x,6,x+4,10),col)
    label(x+9,6,txt,col)
d.line((0,31,255,31),'#79633c')
d.rectangle((145,37,255,131),navy)
label(151,41,'POPULATION',gold)
label(151,78,'SELECTION',gold)
d.rectangle((0,136,255,158),navy)
bitmap("village",panel)
from title import title
bitmap("title",title())

def hut(x,y,size):
    a=size
    b=size//2
    d.ellipse((x-a-2,y-b,x+a+2,y+b+1),'#895634')
    d.polygon([(x-a,y-9),(x,y+b-9),(x+a,y-9),(x+a,y),(x,y+b),(x-a,y)],'#e4ae65','#663725')
    d.polygon([(x,y+b-9),(x+a,y-9),(x+a,y),(x,y+b)],'#995130','#643023')
    d.rectangle((x-6,y-5,x-3,y+1),'#4d3025')
    d.polygon([(x-a-2,y-9),(x,y-12-a),(x+a+2,y-9),(x,y+b-9)],'#d99439','#794127')
    for i in range(-a,a+1,3):
        d.line((x,y-11-a,x+i,y-10+b-abs(i)//2),'#ffdf84' if i<=0 else '#ae6826')
    d.line([(x-a-1,y-9),(x,y+b-9),(x+a+1,y-9)],'#215e84',2)

import array
icons=array.array('H')
for kind in range(18):
    tile=Image.new('RGB',(48,48),'#ff00ff')
    d=ImageDraw.Draw(tile)
    if kind==0:
        hut(13,31,9)
        hut(34,31,9)
        hut(24,36,13)
        d.line((24,12,24,1),'#302723')
        d.polygon([(25,1),(39,4),(25,7)],'#296ac9')
        d.line((25,2,31,3),'#82ebfb')
    elif kind==1:
        for x,y in [(17,33),(28,33),(23,38)]:
            d.ellipse((x-7,y-7,x+7,y+3),'#285132','#2f401b')
            d.ellipse((x-6,y-8,x+4,y),'#71a62e')
            for _ in range(6):
                xx,yy=x+rand(-5,4),y+rand(-6,-1)
                d.rectangle((xx,yy,xx+2,yy+2),'#ab3228')
                d.point((xx,yy),'#ffad56')
    elif kind==2:
        palm(16,34); palm(31,35); palm(24,39)
    elif kind in (3,4):
        for x,y in [(23,31),(15,36),(29,36),(24,39)]:
            d.ellipse((x-7,y-5,x+7,y+2),'#684937')
            d.polygon([(x-7,y),(x-3,y-9),(x+3,y-8),(x+6,y-1),(x,y+1)],'#967347' if kind==3 else '#64727b','#4a4543')
            d.polygon([(x-6,y-2),(x-3,y-8),(x+2,y-8),(x+1,y-4)],'#ffcc39' if kind==3 else '#c2c8bc')
            d.line((x-3,y-7,x-2,y-5),'#fff7b2')
    elif kind==5: hut(24,36,10)
    elif kind==6:
        for x,y in [(18,32),(30,33),(24,39)]:
            d.rectangle((x-5,y-12,x+5,y),'#d58941','#723e29')
            d.ellipse((x-5,y-14,x+5,y-9),'#ffde82','#723e29')
            d.line((x-4,y-6,x+4,y-6),'#225e91',2)
    elif kind==7:
        hut(20,33,10)
        for i in range(4):
            d.line((22+i*3,40,34+i*3,34),'#70372a',3)
            d.line((22+i*3,39,34+i*3,33),'#eca95b')
    elif kind==12:
        d.polygon([(2,32),(23,19),(46,31),(25,44)],'#784125','#4c3019')
        for i in range(7):
            d.line((6+i*3,31-i*2,24+i*3,41-i*2),'#f1cb56',2)
    elif kind==17:
        for xx in (19,26):
            d.line((xx,32,xx+1,38),'#452817')
        d.ellipse((15,28,29,34),'#b4652e','#5b3928')
        d.line((27,31,31,24),'#f4b770',3)
        d.ellipse((29,22,34,25),'#a55725')
        d.line((30,22,27,17),'#331509')
        d.line((32,23,30,17),'#331509')
        d.line((18,33,25,33),'#f3d09e')
    elif kind==16:
        d.polygon([(14,35),(18,13),(31,13),(35,35),(24,41)],'#d29150','#4a3023')
        d.polygon([(14,35),(18,13),(24,16),(24,40)],'#fae1a2')
        d.rectangle((15,9,33,16),'#a4562d','#482718')
        for x in range(15,34,6):
            d.rectangle((x,6,x+3,11),'#ffe097','#623f2a')
        d.rectangle((21,21,24,27),'#241714')
        d.line((14,17,34,17),'#2d7fd2',2)
    elif kind in (14,15):
        for k in range(3):
            d.rectangle((4+2*k,38-3*k,44-2*k,40-3*k),'#eed197','#694b35')
        d.rectangle((10,20,37,32),'#7a4324')
        for x in (11,18,26,33):
            d.rectangle((x,16,x+3,32),'#ffe7ba','#ce975e')
        d.polygon([(4,17),(24,4),(43,17)],'#e37f36' if kind==14 else '#366aa3','#47281c')
        d.line((6,18,41,18),'#fff1c9',2)
        d.ellipse((21,10,26,15),'#ffed86')
    elif kind in (9,10,11,13):
        hut(17,30,11)
        hut(31,35,10)
        for i in range(9):
            x=5+i*4
            y=34+min(i,8-i)*2
            d.line((x,y,x,y-8),'#704227',3)
            d.line((x,y-1,x,y-9),'#edc07c')
        if kind==13:
            d.polygon([(16,31),(15,19),(10,22),(8,18),(18,10),(24,19),(26,32)],'#b86134','#35261a')
            d.line((16,12,23,20,26,31),'#3b2818',3)
            d.point((14,16),'#171b21')
            d.line((12,34,29,34),'#2973c2',2)
        if kind==9:
            d.line((24,35,24,1),'#352219',2)
            d.polygon([(25,2),(39,5),(25,9)],'#296ac9')
            d.ellipse((18,24,29,35),'#3977bd','#fff2c0',2)
        if kind==10:
            for size,color in ((7,'#fff6ca'),(5,'#c73d32'),(3,'#fff6cd'),(1,'#c73d32')):
                d.ellipse((22-size,28-size,22+size,28+size),color)
    else:
        for x,y in [(12,34),(24,28),(36,34),(24,40)]:
            d.line((x,y,x,y-10),'#783716',2)
        d.line([(12,26),(24,20),(36,26),(24,32),(12,26)],'#894d24',2)
        d.line([(12,28),(24,34),(36,28)],'#fff3a1')
    pixels = tile.get_flattened_data() if hasattr(tile,'get_flattened_data') else tile.getdata()
    icons.extend(0 if c==(255,0,255) else rgb15(c) for c in pixels)
save('objects',icons.tobytes())

# Four companies of bronze-age spearmen. Tiles are stored in OBJ 8-bit order.
colors=['000000','403326','b0683b','f6b967','fff1bd','fbba40','665439','e5d4a0','79fae5','ffee65',
        '104577','2384df','762c24','dc4727','204e3f','29a383','502d62','ac60bc','fffbce','253340']
save("palette",b''.join(rgb15(bytes.fromhex(c)).to_bytes(2,'little') for c in colors))
frames=bytearray()
for team in range(18):
    dark=10+2*(team if team<4 else team%2)
    for selected in (0,1):
        for phase in range(4):
            im=Image.new("P",(16,16))
            d=ImageDraw.Draw(im)
            d.ellipse((2,11,13,14),fill=6,outline=8 if selected else 6)
            if selected: d.line((5,15,10,15),18)
            j=[0,0,1,1][phase]
            k=[0,1,0,-1][phase]
            for a,b in [(6,6-k),(9,9+k)]:
                d.line((a,10,b,12),2)
                d.line((b,13,b+1,13),1)
            d.line((11,12,12+k,2),1)
            d.point((12+k,1),18)
            d.line((12+k,2,13+k,3),7)
            d.rectangle((5,6+j,10,9+j),1)
            d.rectangle((6,6+j,9,9+j),dark+1)
            d.line((5,9+j,10,9+j),5)
            d.line((5,10+j,10,10+j),4)
            d.rectangle((6,2+j,9,6+j),1)
            d.rectangle((7,4+j,9,5+j),3)
            d.point((9,4+j),1)
            d.line((6,3+j,9,3+j),5)
            d.line((7,2+j,8,2+j),4)
            d.line((10,7+j,11,7+j),3)
            d.ellipse((3,6+j,7,10+j),dark,outline=1)
            d.line((4,7+j,6,7+j),dark+1)
            d.point((5,8+j),5)
            if team in (4,5):
                # Unarmed villager with tunic and headband.
                d.rectangle((0,0,15,10),0)
                d.rectangle((5,5+j,10,9+j),1)
                d.rectangle((6,6+j,9,9+j),3)
                d.rectangle((6,2+j,9,5+j),1)
                d.rectangle((7,3+j,9,5+j),3)
                d.point((9,4+j),1)
                d.line((5,3+j,9,3+j),dark+1)
                d.line((5,6+j,4-k,8+j),2,2)
                d.line((10,6+j,11+k,8+j),2,2)
                d.rectangle((5,9+j,10,10+j),4)
                d.line((5,9+j,10,9+j),dark)
            elif team in (6,7):
                # Strung bow, quiver and armband.
                d.rectangle((10,0,15,11),0)
                d.rectangle((2,6,6,10),0)
                d.line((4,4,5,9),2,2)
                d.line([(10,3+j),(14,6+j),(14,8+j),(10,11+j)],1)
                d.line((10,3+j,10,11+j),7)
                d.line((7,7+j,15,7+j),5)
                d.point((15,7+j),4)
                d.line((5,8+j,9,8+j),dark+1)
            elif team in (12,13,14,15):
                d.line((11,13,14,0),1)
                d.line((13,2,14,0),4,2)
                d.ellipse((2,5+j,9,12+j),dark,outline=5 if team<14 else 4)
                d.ellipse((4,7+j,7,10+j),dark+1)
                d.point((5,8+j),4)
                d.line((7,1+j,10,2+j),5 if team<14 else dark+1,2)
            elif team>=8:
                # Side-on horse with three different sets of tack.
                d.rectangle((0,0,15,11),0)
                hide=2 if team<10 else 7 if team<16 else 19
                for a,b in [(4,4-k),(10,10+k)]:
                    d.line((a,9,b,13),1,2)
                d.line((2,8+j,0,11),1,2)
                d.ellipse((1,6+j,12,11+j),hide,1)
                d.polygon([(9,7+j),(11,3+j),(14,4+j),(15,7+j),(12,6+j),(11,10+j)],hide,1)
                d.point((13,5+j),4)
                d.line((4,7+j,9,7+j),dark,2)
                d.rectangle((5,3+j,8,7+j),dark+1,1)
                d.rectangle((5,0+j,8,3+j),3,1)
                d.line((5,1+j,8,1+j),5 if team<16 else 4)
                d.line((6,7+j,8,10+j),1)
                if team>=10:
                    d.line((8,5+j,12,0+j),4)
                    d.point((12,0+j),5)
            for y in [0,8]:
                for x in [0,8]:frames.extend(im.crop((x,y,x+8,y+8)).tobytes())
save('troops',frames)
