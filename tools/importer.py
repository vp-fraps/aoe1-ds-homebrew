"""Convert only the local French Gold CD's base-game graphics. No CD writes."""
from pathlib import Path
from struct import pack, unpack_from
import zlib

from PIL import Image, ImageDraw
from math import sin, cos
import random

# SLP 2.0 command reference: https://github.com/SFTtech/openage/blob/master/doc/media/slp-files.md
def number(data, offset):
    return unpack_from("<I", data, offset)[0]


def cd_files(stream, names=(b"GRAPHICS.DRS", b"INTERFAC.DRS", b"EMPIRES.DAT"),
             folder_name=b"DATA",max_bytes=32*1024*1024):
    """Read only the ISO 9660 directory entries on the MODE1/2352 data track."""
    def sectors(start, size):
        if not 0 < size <= max_bytes:
            raise ValueError("Taille de fichier inattendue")
        stream.seek(start * 2352)
        raw = stream.read(((size+2047)//2048)*2352)
        if len(raw) != ((size+2047)//2048)*2352:
            raise ValueError("Piste de données incomplète")
        return b"".join(raw[i+16:i+2064] for i in range(0, len(raw), 2352))[:size]

    header = sectors(16, 2048)
    if header[:7] != b"\x01CD001\x01":
        raise ValueError("Image attendue au format BIN MODE1/2352")

    def get(row):
        return sectors(number(row, 2), number(row, 10))

    def lookup(folder, name):
        data = get(folder)
        i = 0
        while i < len(data):
            if not data[i]:
                i = (i // 2048 + 1) * 2048
                continue
            row = data[i:i+data[i]]
            i += len(row)
            if row[33:33+row[32]].split(b";")[0].upper() == name:
                return row
        raise ValueError(f"Fichier absent du CD : {name!r}")

    folder = lookup(lookup(header[156:], b"GAME"), folder_name)
    return [get(lookup(folder, name)) for name in names]


def entries(drs, extension):
    for i in range(number(drs, 56)):
        tag, offset, count = unpack_from("<4sII", drs, 64+12*i)
        if tag[::-1].strip() != extension:
            continue
        if offset+12*count > len(drs):
            raise ValueError("Table DRS tronquée")
        for j in range(count):
            key, pos, size = unpack_from("<III", drs, offset+12*j)
            if pos+size > len(drs):
                raise ValueError("Données DRS tronquées")
            yield key, memoryview(drs)[pos:pos+size]


def resources(path):
    with path.open("rb") as stream:
        graphics, interface, data = cd_files(stream)
    raw = bytes(dict(entries(interface, b"bina"))[50500]).splitlines()
    colors = [tuple(map(int, row.split())) + (255,) for row in raw[3:259]]
    if raw[:3] != [b"JASC-PAL", b"0100", b"256"] or len(colors) != 256:
        raise ValueError("Palette de jeu introuvable")
    rules = zlib.decompressobj(-15).decompress(data, 4*1024*1024)
    if not rules.startswith(b"VER 3.7\0"):
        raise ValueError("Seule la version 3.7 des données a été vérifiée")
    return dict(entries(graphics, b"slp")), colors, rules


def decode(slp, frame, palette):
    if bytes(slp[:4]) != b"2.0N" or frame >= number(slp, 4):
        raise ValueError("Version ou image SLP inconnue")
    table, edges, _, _, w, h, ax, ay = unpack_from("<4I4i", slp, 32+32*frame)
    if not (0 < w <= 1024 and 0 < h <= 768):
        raise ValueError("Dimensions SLP hors limites")
    image = Image.new("RGBA", (w, h))
    pixels = image.load()
    for y in range(h):
        x, right = unpack_from("<HH", slp, edges+y*4)
        if (x | right) & 0x8000:
            continue
        p = number(slp, table+4*y)
        while True:
            cmd = slp[p]
            p += 1
            if cmd == 15:
                break
            kind = cmd & 15
            if cmd & 3 in (0, 1):
                kind, length = cmd & 3, cmd >> 2
            elif kind in (2, 3):
                kind, length = kind-2, (cmd >> 4)*256 + slp[p]
                p += 1
            elif kind in (6, 7, 10, 11):
                length = cmd >> 4
            elif cmd in (0x4e, 0x6e):
                kind, length = 1, 1
            elif cmd in (0x5e, 0x7e):
                kind, length = 1, slp[p]
                p += 1
            else:
                raise ValueError(f"Commande SLP non gérée 0x{cmd:02x}")
            if not length:
                length = slp[p]
                p += 1
            if not length or x + length > w:
                raise ValueError("Ligne SLP invalide")
            if kind not in (1, 11):
                for i in range(length):
                    index = slp[p + (i if kind in (0, 6) else 0)]
                    pixels[x+i, y] = palette[index + (16 if kind in (6, 10) else 0)]
                p += length if kind in (0, 6) else 1
            x += length
        if x + right != w:
            raise ValueError("Largeur SLP incohérente")
    return image, ax, ay


# The order matches the animation and place enums in the DS program.
ACTIONS = ("Fidget Basic", "Walk Basic", "Walk Build", "Walk Forage", "Walk Lumber",
           "Walk Ore", "Man Builder", "Man Forager", "Man Lumber", "Man Ore",
           "Carry Lumber", "Carry Gold", "Carry Ore",
           "Fidget Inf1", "Walk Inf1", "Battle Inf1", "Fidget Inf2", "Walk Inf2",
           "Battle Inf2", "Fidget Arch1", "Walk Archer1", "Battle Arch1", "Man Attack", "Man Farm",
           "Fidget Scout", "Walk Scout", "Battle Scout", "Fidget Cav1", "Walk Cav1", "Battle Cav1",
           "Fidget Phal1", "Walk Phal1", "Battle phal1", "Fidget Phal2", "Walk Phal2", "Battle phal2",
           "Fidget Cav2", "Walk Cav2", "Battle Cav2")
SITES = ("TownCentr1", "Tree Berry", "Tree17", "Mine-Gold", "Mine-Stone",
         "House", "EGranary1", "Store Pit1", "House Constr", "Barrack1", "ERange1", "Market1", "Farm",
         "EStable1", "EAcademy", "EGovernment1", "Sentry Twr",
         "ETownCentr2", "EHouse1", "EBarrack2", "EStore Pit2", "EMarket2")


def info(rules, label):
    i = rules.index(label.encode().ljust(21, b"\0"))
    key = number(rules, i+34)
    count, views = unpack_from("<HH", rules, i+57)
    period = round(unpack_from("<f", rules, i+65)[0] * 1000)
    return key, count, views, period


def rgb15(color):
    r, g, b = color[:3]
    return (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10) | 0x8000


def fit(source, size, anchor, scale):
    image, ax, ay = source
    x, y = anchor
    width, height = size
    scale = min(scale, x/max(1, ax), (width-x)/max(1, image.width-ax),
                y/max(1, ay), (height-y)/max(1, image.height-ay))
    bounds = (-round(ax*scale), -round(ay*scale),
              round((image.width-ax)*scale), round((image.height-ay)*scale))
    l, t, r, b = bounds
    result = Image.new("RGBA", size)
    result.paste(image.resize((r-l, b-t), Image.Resampling.LANCZOS), (x+l, y+t))
    return result


# Shared 4-bit palette. Entry 0 is transparent, entry 15 marks selection.
COLORS = ("000000", "18141b", "472923", "72402c", "905331", "bc784c", "d59862",
          "efb989", "ffdcad", "101d5e", "243481", "4473c1", "99b9e8", "857567",
          "fbd749", "83ffbd")
RGB = [tuple(bytes.fromhex(value)) for value in COLORS]


def tiles(image):
    ref = Image.new("P", (1, 1))
    ref.putpalette(bytes(c for color in RGB[1:15] for c in color) + bytes(RGB[1])*242)
    indexed = image.convert("RGB").quantize(palette=ref, dither=Image.Dither.NONE)
    raw = bytes((i+1 if i < 14 else 1) if alpha >= 102 else 0
                for i, alpha in zip(indexed.tobytes(), image.getchannel("A").tobytes()))
    out = bytearray()
    for by in range(0, 32, 8):
        for bx in range(0, 32, 8):
            for y in range(by, by+8):
                for x in range(bx, bx+8, 2):
                    p = 32*y+x
                    out.append(raw[p] | (raw[p+1] << 4))
    return out


def terrain(path, slps, palette, rules):
    # Rebuild the decorative layer on PC. The DS reads one indexed map at boot.
    geometry=(Path(__file__).resolve().parents[1]/"assets/scenery.bin").read_bytes()
    river=unpack_from("<480H",geometry)
    with path.open("rb") as stream:
        tileset=dict(entries(cd_files(stream,(b"TERRAIN.DRS",))[0], b"slp"))
    rng=random.Random(137)
    def texture(key):
        slp=tileset[key]
        # The remaining frames depict sloped terrain, with different outlines.
        tiles=[decode(slp,i,palette)[0] for i in range(4 if key==15002 else 9)]
        base=Image.new("RGB",(640,320),tiles[0].getpixel((32,16))[:3])
        for y in range(-16,320,16):
            for x in range(-32 if y%32 else 0,640,64):
                tile=rng.choice(tiles)
                base.paste(tile,(x,y),tile)
        # Deep water can include genuinely black pixels. Check the outline.
        if any(t.size!=(65,33) or t.getchannel("A").histogram()[255]!=1057 for t in tiles):
            raise ValueError("Relief non compatible avec la carte plane")
        return base.resize((240,120),Image.Resampling.LANCZOS)
    sand,grass,water=[texture(i).load() for i in (15000,15001,15002)]
    world=Image.new("RGB",(960,480))
    pix=world.load()
    def mix(a,b,t):
        if t>=1:return b
        if t<=0:return a
        return tuple(round(j*(1-t)+k*t) for j,k in zip(a,b))
    for y,cx in enumerate(river):
        for x in range(960):
            dx=abs(x-cx)
            uv=(x%240,y%120)
            noise=sin(x*.057+y*.021)+sin(y*.092-x*.038)+cos(.067*y+.059*x)
            jitter=rng.random()
            if dx<21:
                c=mix(water[uv],(63,164,166),.23+dx*.012)
                c=mix(c,(190,213,181),(dx-14+jitter*1.6)/7)
                if dx==19 and jitter<.67:c=(237,232,193)
            else:
                g=(100+noise*19+jitter*15-dx)/35
                if x<415 and 170<y<320:g-=(min(415-x,y-170,320-y)/48)
                c=mix(sand[uv],grass[uv],g)
                c=mix(c,(224,198,150),(27-dx+jitter)/6)
            pix[x,y]=c
    d=ImageDraw.Draw(world)
    for y in (115,235,365):
        x=river[y]
        d.rectangle((x-26,y-7,x+26,y+11),'#544333')
        for xx in range(x-25,x+26,3):
            d.rectangle((xx,y-8,xx+2,y+7),rng.choice(('#9d724a','#b48757','#bc9567')))
            d.line((xx,y-8,xx,y+7),'#64472f')
            d.line((xx+1,y-7,xx+1,y+5),'#d0ae7a')
        for yy in (y-7,y+9):
            d.line((x-26,yy-3,x+26,yy-3),'#68422d',2)
            d.line((x-26,yy-4,x+26,yy-4),'#d6b282')
            for xx in range(x-24,x+25,12):
                d.rectangle((xx-1,yy-6,xx+1,yy),'#50352b')
                d.line((xx-1,yy-6,xx+1,yy-6),'#f1cb85')
    def sprite(label,scale):
        key=info(rules,label)[0]
        im,ax,ay=decode(slps[key],0,palette)
        return (im.resize((round(im.width*scale),round(im.height*scale)),Image.Resampling.LANCZOS),
                round(ax*scale),round(ay*scale))
    palms=[sprite("Tree"+str(i),.40) for i in range(16,21)]
    oaks=[sprite("Tree0"+str(i),.41) for i in (7,8,9)]
    rocks=[sprite("Terr Rock d"+str(i),.44) for i in (1,2,3)]
    def plant(item,x,y):
        im,ax,ay=item
        world.paste(im,(x-ax,y-ay),im)
    for x,y,kind in sorted((unpack_from("<HHH",geometry,i) for i in range(960,len(geometry),6)),
                            key=lambda row:row[1]):
        if kind==2:
            for a,b in [(-15,-4),(0,-5),(13,-1),(-7,6),(8,6)]:
                plant(rng.choice(oaks if x>480 else palms),x+a,y+b)
        else:
            plant(rng.choice(rocks if kind else oaks if x>500 and x<650 else palms),x,y)
    index=world.quantize(256,dither=Image.Dither.NONE)
    colors=index.getpalette()
    return pack("<256H",*(rgb15(colors[i:i+3]) for i in range(0,768,3)))+index.tobytes()


def convert(path, scale=0.44):
    slps, palette, rules = resources(path)
    clips, frames, sites = bytearray(), bytearray(), bytearray()
    for label in ACTIONS:
        key, count, views, period = info(rules, label)
        slp = slps[key]
        if views != 8 or number(slp, 4) != 5*count or not period:
            raise ValueError(f"Séquence non reconnue : {label}")
        # Keep a consistent pivot and the source duration for all five views.
        keep=min(10,count)
        clips.extend(pack("<4H",len(frames)//512,keep,round(period*count/keep),0))
        poses=[decode(slp,v*count+i*count//keep,palette) for v in range(5) for i in range(keep)]
        zoom=scale
        for image,x,y in poses:
            zoom=min(zoom,16/max(1,x,image.width-x),22/max(1,y),10/max(1,image.height-y))
        for pose in poses:
            frames.extend(tiles(fit(pose,(32,32),(16,22),zoom)))
    for label in SITES:
        key, *_ = info(rules, label)
        sprite = decode(slps[key], 1 if label == "House Constr" else 0, palette)
        anchor = (32, 36) if label in ("Tree Berry", "Tree17") else (32, 30)
        image = fit(sprite, (64, 48), anchor, 0.43)
        sites.extend(pack("<3072H", *(rgb15(p) if p[3] >= 100 else 0
                                      for p in image.get_flattened_data())))
    return (pack("<4sI", b"RVG3", len(frames)//512) + clips +
            pack("<16H", *(rgb15(c) for c in RGB)) + sites + frames + terrain(path,slps,palette,rules))


# Only discrete work and impact effects from the CD data track.
# The audio tracks, music, and all other samples stay on the original CD.
def sound_effects(path):
    import io
    import wave
    with path.open("rb") as stream:
        raw, data=cd_files(stream,(b"SOUNDS.DRS", b"EMPIRES.DAT"))
    source=dict(entries(raw,b"wav"))
    rules=zlib.decompressobj(-15).decompress(data,4*1024*1024)
    names=rules[:11000].lower()
    result=bytearray(b"RVFX")
    for name in ("build","hammer","chops2","forage1","sword1","arrow1","arrow2"):
        i=names.index((name+".wav").encode().ljust(13,b"\x00"))
        with wave.open(io.BytesIO(source[number(rules,i+13)]),"rb") as sample:
            rate,n=sample.getframerate(),sample.getnframes()
            if sample.getnchannels()!=1 or sample.getsampwidth()!=2 or rate not in (16000,22050) or not 1<=n<=16000:
                raise ValueError(f"Format sonore inattendu pour {name}")
            pcm=sample.readframes(n)
            pcm+=bytes(-len(pcm)%4)
            result.extend(pack("<II",rate,len(pcm)))
            result.extend(pcm)
    return bytes(result)
