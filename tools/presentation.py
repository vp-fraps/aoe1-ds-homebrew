"""Convert the owner's base-game interface and short unit acknowledgements."""
from pathlib import Path
from struct import pack
import io
import wave
import zlib
from PIL import Image, ImageDraw, ImageFont
from importer import cd_files, entries, decode, rgb15, number, resources, info, fit


def words(path):
    # The sound groups and individual job commands come from EMPIRES.DAT.
    with path.open("rb") as stream:
        raw, data = cd_files(stream, (b"SOUNDS.DRS", b"EMPIRES.DAT"))
    clips = dict(entries(raw, b"wav"))
    rules = zlib.decompressobj(-15).decompress(data, 4*1024*1024)[:11000]
    names = rules.lower()
    speech = ("roggan", "calara", "danay", "oklama", "uri", "papa", "rudkin", "horwin", "hrsnort",
              "alamas", "homus", "zokanta", "somas", "epartada", "aissa", "darwini", "mayte",
              "eretus", "jonez", "plurbis", "gallop")
    result = bytearray(b"VOX1")
    for name in speech:
        i = names.index((name+".wav").encode().ljust(13, b"\x00"))
        with wave.open(io.BytesIO(clips[number(rules, i+13)]), "rb") as sample:
            rate, n = sample.getframerate(), sample.getnframes()
            if sample.getnchannels()!=1 or sample.getsampwidth()!=2 or rate not in (11025,16000,22050) or n>rate*3:
                raise ValueError(f"Format sonore inattendu pour {name}")
            pcm = memoryview(sample.readframes(n)).cast("h")
            # Box filter before decimation. DS PCM8 is signed, unlike WAV PCM8.
            peak = max(1, max(map(abs, pcm)))
            gain = min(3., 29500/peak)
            step = 2 if rate>=16000 else 1
            out = bytearray()
            for j in range(0, n-step+1, step):
                v = sum(pcm[j:j+step])*gain/(256*step)
                out.append(max(-127, min(127, round(v))) & 255)
            out.extend(bytes(-len(out)%4))
            result += pack("<II",rate//step,len(out)) + out
    if len(result)>184*1024:
        raise ValueError("Banque de voix trop grande")
    return bytes(result)


def pixels(image):
    return pack(f"<{image.width*image.height}H", *(rgb15(c) for c in image.convert("RGB").get_flattened_data()))


def indexed(image):
    p=image.convert("RGB").quantize(256,dither=Image.Dither.NONE)
    raw=bytes(p.getpalette()).ljust(768,b"\0")
    return pack("<256H",*(rgb15(raw[j:j+3]) for j in range(0,768,3)))+p.tobytes()


def font(size):
    for name in ("georgiab.ttf","timesbd.ttf","DejaVuSerif-Bold.ttf"):
        try:
            return ImageFont.truetype(name,size)
        except OSError:
            pass
    return ImageFont.load_default(size=size)


def frame(draw, box, light="#ffdf96", dark="#44271b", inner="#94582b"):
    x,y,a,b=box
    draw.rectangle((x,y,a,b),outline=dark)
    draw.line((x+1,b-1,x+1,y+1,a-1,y+1),light)
    draw.line((a-1,y+2,a-1,b-1,x+2,b-1),inner)


def terrain_tiles(path):
    with path.open("rb") as stream:
        raw,defs=cd_files(stream,(b"TERRAIN.DRS",b"INTERFAC.DRS"))
    tiles=dict(entries(raw,b"slp"))
    pal=bytes(dict(entries(defs,b"bina"))[50500])
    colors=[tuple(map(int,row.split()))+(255,) for row in pal.splitlines()[3:259]]
    result=bytearray(b"MAP2")
    for kind in range(5):
        for j in range(8):
            def tile(key):
                img=decode(tiles[key],j%(4 if key==15002 else 9),colors)[0]
                return img.resize((20,10),Image.Resampling.LANCZOS).convert("RGB")
            sand=tile(15000)
            if kind==0: img=tile(15001)
            elif kind==1: img=Image.blend(tile(15001),sand,.73)
            elif kind==2: img=tile(15002)
            elif kind==3: img=Image.blend(sand,Image.new("RGB",(20,10),"#ffe1a0"),.30)
            else: img=Image.blend(tile(15002),sand,.65)
            result+=pixels(img)
    # The different canopies are grouped around the same harvest position.
    slps,palette,rules=resources(path)
    for group in [
        (("Tree16",-8,-3),("Tree18",7,-1),("Tree17",0,3)),
        (("Tree07",-8,-2),("Tree11",9,0),("Tree08",-1,3)),
        (("Tree04",-8,-3),("Tree05",7,-1),("Tree03",0,4)),
        (("Forage-Apple",-8,-1),("Forage-Apple",7,-1),("Forage-Apple",-1,3))]:
        sheet=Image.new("RGBA",(64,48))
        d=ImageDraw.Draw(sheet)
        d.ellipse((20,33,43,38),"#5d5530")
        for label,x,y in group:
            im,ax,ay=decode(slps[info(rules,label)[0]],0,palette)
            scale=.47 if label=="Forage-Apple" else min(.40,31/max(1,ay))
            im=fit_tile(im,scale)
            sheet.alpha_composite(im,(32+x-round(ax*scale),36+y-round(ay*scale)))
        if group[0][0]=="Forage-Apple":
            for x,y in [(20,27),(25,23),(26,29),(32,30),(38,27),(41,30),(35,24),(30,33)]:
                d.rectangle((x,y,x+1,y+1),"#dd2d14")
                d.point((x,y),"#ff9b43")
        result+=pack("<3072H",*(rgb15(c) if c[3]>=100 else 0 for c in sheet.get_flattened_data()))
    for label,frames in [("Gazelle Grze",6),("Gazelle Leap",4),("Gazelle Dead",1)]:
        key,n,_,_=info(rules,label)
        for side in range(5):
            for j in range(frames):
                animal=fit(decode(slps[key],side*n+(j*n)//frames,palette),(20,20),(10,15),.53)
                result+=pack("<400H",*(rgb15(c) if c[3]>=85 else 0 for c in animal.get_flattened_data()))
    return bytes(result)


def fit_tile(im,scale):
    return im.resize((round(im.width*scale),round(im.height*scale)),Image.Resampling.LANCZOS)


def interface(path):
    with path.open("rb") as stream:
        source=dict(entries(cd_files(stream,(b"INTERFAC.DRS",))[0],b"slp"))
        stream.seek(0)
        palettes=dict(entries(cd_files(stream,(b"INTERFAC.DRS",))[0],b"bina"))

    def get(key,index=0,pal=0):
        colors=[tuple(map(int,row.split()))+(255,) for row in
                bytes(palettes[50500+pal]).splitlines()[3:259]]
        return decode(source[key],index,colors)[0].convert("RGB")

    def fit(im,w,h):
        return im.resize((w,h),Image.Resampling.LANCZOS)

    title=fit(get(50100,0,1),256,192)
    menu=fit(get(50107,0,2),256,192)
    d=ImageDraw.Draw(menu)
    def line(x,y,txt,size,color):
        f=font(size)
        d.text((x+1,y+1),txt,font=f,fill="#180c04",anchor="mm")
        d.text((x,y),txt,font=f,fill=color,anchor="mm")
    options=[(21,48,"Carte aléatoire","A"),(53,81,"Bataille","START"),
             (87,116,"Village libre","X"),(122,151,"Conquête","Y"),(156,181,"Départ au bronze","L")]
    for y,b,name,key in options:
        area=menu.crop((19,y,237,b+1))
        shade=Image.new("RGB",area.size,"#231308")
        menu.paste(Image.blend(area,shade,.71),(19,y))
        frame(d,(18,y,237,b))
        d.line((54,y+4,54,b-4),"#976b37")
        line(36,(y+b)//2,key,8 if key=="START" else 12,"#e0ad5e")
        line(143,(y+b)//2,name,15,"#ffdf95")
    stone=get(50733,1)
    hud=fit(stone.crop((136,1,405,126)),256,192)
    d=ImageDraw.Draw(hud)
    # Parchment reliefs, original map surround, and the original food/wood order.
    hud.paste(fit(get(50733,0),256,24),(0,0))
    hud.paste(fit(stone.crop((0,0,135,126)),120,85),(2,42))
    hud.paste(fit(stone.crop((408,0,640,126)),136,85),(120,42))
    for k,i in enumerate((0,2,3,1)):
        x=64*k
        hud.paste(fit(get(50731,i),21,15),(x+3,4))
        frame(d,(x,0,x+63,23))
        d.rectangle((x+25,3,x+61,20),'#e0bd88')
    for y,b in [(24,41),(126,156),(175,191)]:
        area=hud.crop((0,y,256,b+1))
        hud.paste(Image.blend(area,Image.new("RGB",area.size,"#30190b"),.84),(0,y))
        frame(d,(0,y,255,b))
    for x,y,a,b in [(5,46,117,60),(51,63,117,102),(5,104,117,122),(0,157,255,174)]:
        area=hud.crop((x,y,a+1,b+1))
        hud.paste(Image.blend(area,Image.new("RGB",area.size,"#edcc9e"),.78),(x,y))
        frame(d,(x,y,a,b))
    frame(d,(6,62,49,103))
    frame(d,(123,48,252,117))
    d.rectangle((124,49,251,116),"#0d0904")
    # Icons are in DS building order, then unit order, then command order.
    icons=[(50704,33),(50730,36),(50730,35),(50730,39),(50730,38),
           (50704,16),(50704,11),(50704,28),(50721,2),(50704,3),(50704,1),
           (50704,21),(50704,10),(50704,24),(50704,0),(50704,19),(50704,26),(50730,37),
           (50730,0),(50730,2),(50730,6),(50730,31),(50730,11),(50730,16),(50730,17),(50730,13),
           (50721,0),(50721,4),(50721,5),(50721,11),(50721,3),(50721,10)]
    result=bytearray(b"HUD1")+indexed(title)+indexed(menu)+pixels(hud)
    for k,j in icons:
        icon=get(k,j)
        for size in (38,20):
            result+=pixels(fit(icon,size,size))
    return bytes(result)
