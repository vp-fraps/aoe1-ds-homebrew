"""Provide a small, isolated FAT16 card to melonDS DS. No save sync or host mounts."""
from pathlib import Path
import os
from struct import pack_into, unpack_from
import tempfile

PACK = Path(os.environ["LOCALAPPDATA"]) / "AoE1DS" / "RIVES3.BIN"


SAVE_FOLDER = PACK.parent / "Parties"
SLOT_NAMES = ("AOE1A.SAV", "AOE1B.SAV")


def checked_snapshot(data):
    if not 16 <= len(data) <= 128*1024:
        return False
    magic, size, serial, expected = unpack_from("<4sIII", data)
    if magic != b"AE1S" or not serial or len(data)!=size:
        return False
    h=2166136261
    for b in data[:12]+data[16:]:
        h=((h^b)*16777619)&0xffffffff
    return h==expected


def load_slots(folder=SAVE_FOLDER):
    files={}
    for name in SLOT_NAMES:
        path=folder/name
        if path.is_file() and path.stat().st_size<=128*1024:
            data=path.read_bytes()
            if checked_snapshot(data):
                files[name]=data
    return files


def persist_snapshot(ram, base, folder=SAVE_FOLDER):
    serial, start, size = unpack_from("<III", ram, base+636)
    if not 16<=size<=128*1024 or start+size>len(ram):
        raise ValueError("Instantané de sauvegarde hors limites")
    data=bytes(ram[start:start+size])
    if not checked_snapshot(data) or unpack_from("<I",data,8)[0]!=serial:
        raise ValueError("Sauvegarde incomplète")
    folder.mkdir(parents=True,exist_ok=True)
    target=folder/SLOT_NAMES[(serial-1)%2]
    if target.exists() and (target.stat().st_size>128*1024 or target.read_bytes()[:4]!=b"AE1S"):
        raise ValueError("Nom de fichier de sauvegarde déjà utilisé")
    if any(unpack_from("<I",old,8)[0]>=serial for old in load_slots(folder).values()):
        raise ValueError("Une autre fenêtre a déjà sauvegardé. Relance le jeu.")
    with tempfile.NamedTemporaryFile(dir=folder,delete=False) as out:
        out.write(data)
        out.flush()
        os.fsync(out.fileno())
    os.replace(out.name,target)
    return serial


def virtual_card(folder, data, saves=None, movie=False):
    # Use a larger FAT16 volume only when the optional movie is present.
    film=PACK.with_name("RIVESFMV.BIN")
    large=bool(movie and data and film.is_file() and film.stat().st_size==70451712)
    sectors,spc,fats=(262144,8,128) if large else (16384,2,32)
    cluster=512*spc
    if data is not None and not 0 < len(data) <= 2*1024*1024:
        raise ValueError("Taille du fichier RIVES3.BIN hors limites")
    boot = bytearray(512)
    boot[:11] = b"\xeb\x3c\x90RIVESDS "
    pack_into("<HBHBHHBHHHII",boot,11,512,spc,1,2,64,0 if large else sectors,
              0xf8,fats,32,16,0,sectors if large else 0)
    pack_into("<BBBI11s8s", boot, 36, 0x80, 0, 0x29, 1, b"RIVES      ", b"FAT16   ")
    boot[-2:] = b"\x55\xaa"
    fat = bytearray(fats * 512)
    pack_into("<HH",fat,0,0xfff8,0xffff)
    root=bytearray(64 * 32)
    content=bytearray()
    files=[(b"RIVES3  BIN",0x21,data)] if data else []
    effects=PACK.with_name("RIVESFX.BIN")
    if data and effects.is_file() and 60<=effects.stat().st_size<=90*1024:
        files.append((b"RIVESFX BIN",0x21,effects.read_bytes()))
    for stem,limit in (("RIVESVOX",184),("RIVESUI",320),("RIVESMAP",100)):
        extra=PACK.with_name(stem+".BIN")
        if data and extra.is_file() and 4<=extra.stat().st_size<=limit*1024:
            files.append((stem.ljust(8).encode("ascii")+b"BIN",0x21,extra.read_bytes()))
    for name in SLOT_NAMES:
        if saves and name in saves and checked_snapshot(saves[name]):
            files.append(((Path(name).stem.ljust(8)+"SAV").encode("ascii"),0x20,saves[name]))
    if large: files.append((b"RIVESFMVBIN",0x21,None))
    for slot,(name,attr,blob) in enumerate(files):
        length=len(blob) if blob is not None else film.stat().st_size
        first=2+len(content)//cluster
        clusters=(length+cluster-1)//cluster
        for i in range(first,first+clusters):
            pack_into("<H",fat,i*2,i+1 if i+1<first+clusters else 0xffff)
        pack_into("<11sB14xHI",root,slot*32,name,attr,first,length)
        if blob is not None: content.extend(blob.ljust(clusters*cluster,b"\0"))
    with (Path(os.fsdecode(folder)) / "dldi_sd_card.bin").open("xb") as card:
        card.write(boot + fat + fat + root)
        card.write(content)
        if large:
            import shutil
            with film.open("rb") as source: shutil.copyfileobj(source,card)
        card.truncate(sectors*512)


def configure(lr, core, pack, saves=None, movie=False):
    paths = lr.TempDirPathDriver(str(core))
    active = pack is not None or saves is not None
    if active:
        directory = Path(os.fsdecode(paths.save_dir)) / "melonDS DS"
        directory.mkdir(exist_ok=True)
        virtual_card(directory, pack, saves, movie)
    options = lr.DictOptionDriver(variables={
        "melonds_homebrew_sdcard": "enabled" if active else "disabled",
        "melonds_homebrew_readonly": "enabled" if saves is None else "disabled", "melonds_homebrew_sync_sdcard_to_host": "disabled",
        "melonds_console_mode": "ds", "melonds_touch_mode": "touch",
        "melonds_render_mode": "software", "melonds_show_cursor": "never",
        "melonds_screen_layout1": "top-bottom"})
    return dict(options=options, path=paths)
