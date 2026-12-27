"""Replay a real .nds in melonDS DS. Observe public telemetry, never edit RAM."""
import hashlib
import os
from collections import deque
import json
import logging
from pathlib import Path
import struct
import sys
from types import SimpleNamespace
from PIL import Image
from carte_ds import PACK, configure, load_slots, persist_snapshot, SLOT_NAMES
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parent
sys.path.insert(0,str(ROOT/'.local/py'))
import libretro as lr

ROM = ROOT/'AoE1DS.nds'
LOCAL = '--local' in sys.argv
RESULTS = ROOT/'results'/('local' if LOCAL else 'standard')
RESULTS.mkdir(parents=True,exist_ok=True)
CORE = next((ROOT/'.local/melon').rglob('melondsds_libretro.dll'))
save_test='--save' in sys.argv
config = configure(lr, CORE, PACK.read_bytes() if LOCAL else None,{})
logging.disable(logging.INFO)
walls = (ROOT/'assets/walls.bin').read_bytes()
fields = ('magic version frame vblank selected moving orders errors free fps missed '
          'x y steps demo visible minfree minfps ds drag').split()
eco = 'village people housing training food wood gold stone deposits places menu placing carry local'.split()
war = ('state battle time allies soldiers archers enemies home rival kills lost hits waves raid '
       'toolAge tools axes upgraded queued built barracksX barracksY').split()
record = {'rom_sha256':hashlib.sha256(ROM.read_bytes()).hexdigest(),'checks':[]}
buttons = None

def inputs():
    while True:
        yield buttons

def check(name, condition):
    if not condition:
        raise AssertionError(name)
    print("OK",name, flush=True)
    record['checks'].append(name)

def stats():
    data = SimpleNamespace(**dict(zip(fields,struct.unpack_from('<20I',ram,base))),
                           **dict(zip(eco,struct.unpack_from('<14I',ram,base+480))))
    data.cells = struct.unpack_from('<100H',ram,base+80)[:data.people]
    data.targets = struct.unpack_from('<100H',ram,base+280)[:data.people]
    data.fields,data.shared,data.individual = struct.unpack_from('<III',ram,base+536)
    vars(data).update(zip(war,struct.unpack_from("<22I",ram,base+548)))
    extra='age conquest redFood redWood redUnits redDeposits redAge wheel architecture redBuildings'.split()
    vars(data).update(zip(extra,struct.unpack_from("<10I",ram,base+660)))
    new_fields="skin vox spoken voice seed mapType reveal known rivalVisible homeX homeY redX redY huntX huntY huntHP overview".split()
    vars(data).update(zip(new_fields,struct.unpack_from("<17I",ram,base+712)))
    vars(data).update(zip('aiming flag flagSite lastDelivery toGranary autoWork'.split(),
                          struct.unpack_from("<6I",ram,base+780)))
    if data.errors or not data.ds or not 0<data.free<4096 or (not data.mapType and any(walls[p] for p in data.cells)):
        raise AssertionError(vars(data))
    return data

def run(frames=8, point=None, **keys):
    global buttons
    if point is None:
        buttons=lr.JoypadState(**keys)
    else:
        x,y=point
        buttons=lr.PointerState((lr.Pointer(round((x+.5)*65534/256)-32767,
                                            round((y+192.5)*65534/384)-32767,True),))
    for _ in range(frames):
        session.run()

def tap(x,y):
    run(point=(x,y))
    run()

def press(**keys):
    run(**keys)
    run()

def capture(name):
    screen=session.video.screenshot()
    assert (screen.width,screen.height)==(256,384)
    im=Image.frombytes("RGBA",(screen.width,screen.height),bytes(screen.data)).convert("RGB")
    if not im.getbbox(): raise AssertionError("black screen")
    im.save(RESULTS/(name+'.png'))
    return im

def settle(predicate,limit=2600):
    for _ in range(limit//20):
        if predicate(stats()):return stats()
        run(20)
    raise AssertionError('timeout '+str(vars(stats())))

def minimum_steps(sources, targets):
    """Independent reference on the walkable grid, with no shared field."""
    def distance(start, goal):
        todo=deque([(start,0)])
        visited={start}
        while todo:
            p,n=todo.popleft()
            if p==goal:
                return n
            for q in (p-64,p+64,p-1,p+1):
                if 0<=q<len(walls) and abs(p%64-q%64)<=1 and not walls[q] and q not in visited:
                    visited.add(q)
                    todo.append((q,n+1))
        raise AssertionError("case inaccessible")
    return [distance(a,b) for a,b in zip(sources,targets,strict=True)]

def army():
    press(select=True)
    run(64)
    first=stats()
    check('100 soldats visibles',first.people==100 and first.visible==100 and not first.village)
    a=capture('armee')
    run(72 if LOCAL else 28)
    b=capture('animation')
    check('animation ecran bas',a.crop((0,192,256,384)).tobytes()!=b.crop((0,192,256,384)).tobytes())
    run(40)
    press(start=True)
    prev=stats()
    start=prev
    seen={1}
    expected=minimum_steps(start.cells,start.targets)
    walked=[0]*100
    minfree=prev.free
    for _ in range(650):
        run(10)
        d=stats()
        seen.add(d.demo)
        minfree=min(minfree,d.free)
        # 5 game ticks between samples; one edge takes 8 ticks.
        for i,(old,new) in enumerate(zip(prev.cells,d.cells)):
            if abs(old//64-new//64)+abs(old%64-new%64)>1:raise AssertionError((old,new))
            walked[i]+=int(old!=new)
        if d.missed!=prev.missed:
            print("Delay tick",d.frame-start.frame,d.demo,d.moving,d.visible,d.individual,d.missed,flush=True)
        if prev.demo==1 and d.demo==2:
            check('trajets minimaux vers la premiere rive',walked==expected)
            expected=minimum_steps(d.cells,d.targets)
            walked=[0]*100
        if d.demo==2 and prev.demo==1:capture('rive_gauche')
        if d.demo==2 and d.x>=495 and prev.x<495:capture('traversee')
        prev=d
        if d.demo==3:break
    check('deux ordres de groupe complets',seen=={1,2,3} and not d.moving and d.cells==d.targets)
    check('trajets minimaux vers la seconde rive',walked==expected)
    check('aucun soldat bloque',d.steps>2000 and len(set(d.cells))==100 and d.errors==0)
    print("Champs / trajets partages / individuels",d.fields,d.shared,d.individual)
    check('calculs mutualises',d.fields==2 and d.shared+d.individual==200 and d.individual+d.fields<200)
    record.update(fields=d.fields,shared_paths=d.shared,individual_paths=d.individual)
    print("Performance",d.minfps,d.missed,minfree,first.free,flush=True)
    check('cadence emulee et memoire stables',d.fps>=28 and d.missed-start.missed<=10 and minfree==first.free)
    run(12)
    capture('bilan')
    record.update(free_kib=minfree,min_simulated_fps=d.minfps,late_frames=d.missed,
                  tile_moves=d.steps,observed_updates=d.frame-start.frame,
                  observed_vblanks=d.vblank-start.vblank)
    press(select=True)
    d=stats()
    check('retour a la partie sans remise a zero',d.village and d.people==4 and d.housing==5)

def bronze():
    press(l=True)
    run(60)
    d=stats()
    record.update(late_after_start=d.missed)
    capture("bronze")
    check("depart au bronze",d.age==2 and d.conquest==2 and d.allies==9 and d.soldiers==5)
    check("constructions du village",all(d.built&(1<<k) for k in (5,6,9,11,13,14,15)) and d.housing==17)
    check("tour et archers adverses",d.redBuildings&(1<<16) and d.redBuildings&(1<<10))
    press(x=True)
    check("cinq militaires",stats().selected==5)
    press(x=True)
    check("retour aux quatre villageois",stats().selected==4)
    press(b=True)
    tap(152,94);press(r=True)
    d=stats()
    check("recherche de l age du fer et cout",d.tools>0 and d.food==200 and d.gold==150)
    d=settle(lambda s:s.age==3,4300)
    check("age fer",d.toolAge and not d.tools)
    tap(92,75);press(a=True)
    check("cavalerie lourde",stats().gold==70 and stats().food==130)
    tap(112,29);press(a=True)
    check("phalange",stats().gold==30 and stats().food==70)
    d=settle(lambda s:s.soldiers==7,2000)
    capture("fer")
    press(x=True)
    press(r=True)
    press(y=True)
    d=settle(lambda s:s.hits>15,2400)
    capture("cavalerie")
    record.update(late_at_contact=d.missed)
    check("combat contre la tour",d.hits>15)
    d=settle(lambda s:s.state in (3,4),10500)
    check("victoire a l age du fer",d.state==3 and d.kills>0 and not d.rival)
    record.update(win_ticks=d.time,kills=d.kills,losses=d.lost,damage_events=d.hits,
                  min_simulated_fps=d.minfps,late_frames=d.missed,free_kib=d.minfree)
    press(a=True)
    check("rejouer au bronze",stats().age==2 and stats().conquest==2 and stats().time<30)


def save_game(folder):
    press(x=True)
    run(80)
    press(start=True)
    run(15)
    capture("pause")
    first_time=stats().time
    check("pause avant sauvegarde",stats().state==2 and first_time>0)
    press(r=True)
    run(70)
    serial,offset,size,storage=struct.unpack_from("<4I",ram,base+636)
    check("slot A ecrit et relu",serial==1 and size>0 and storage)
    persist_snapshot(ram,base,folder)
    press(start=True)
    run(180)
    press(start=True)
    second=stats().time
    tap(90,110)
    run(70)
    check("slot B ecrit",struct.unpack_from("<I",ram,base+636)[0]==2 and second>first_time)
    persist_snapshot(ram,base,folder)
    slots=load_slots(folder)
    check("deux sauvegardes privees",len(slots)==2)
    record.update(first=first_time,second=second,size=size)
    return slots

scenario='sauvegarde' if save_test else 'bronze' if '--battle' in sys.argv else 'armee'
with lr.Session(str(CORE),str(ROM),**config,input=lr.IterableInputDriver(inputs()),
                video=lr.ArrayVideoDriver) as session:
    run(150)
    ram=session.core.get_memory(2)
    check('RAM DS 4 Mio',len(ram)==4194304)
    for _ in range(10):
        base=bytes(ram).find(b'RIVS\1\0\0\0')
        if base>=0:break
        run(50)
    if base>=0 and stats().frame<60:run(125)
    check('demarrage et telemetrie',base>=0 and stats().frame>=60)
    check('chargement des dessins locaux' if LOCAL else 'dessins autonomes',stats().local==int(LOCAL))
    record['emulator']=session.core.get_system_info().library_version.decode()
    if save_test:
        with TemporaryDirectory() as test_folder:
            slots=save_game(Path(test_folder))
    elif scenario=='bronze':bronze()
    else:
        capture("accueil")
        press(x=True)
        run(50)
        capture("village")
        check("village antique et eclaireur",stats().people==4 and stats().soldiers==1)
        if LOCAL:
            check("interface et voix disponibles",stats().vox and stats().skin)
        army()
    del ram

if save_test:
    for mode in ("normal","damaged"):
        files=slots
        cfg=configure(lr,CORE,PACK.read_bytes() if LOCAL else None,files)
        if mode=="damaged":
            # Damage the newest file after the PC has built the temporary card.
            # The DS must detect the incomplete save and load the older one.
            card=Path(os.fsdecode(cfg["path"].save_dir))/"melonDS DS"/"dldi_sd_card.bin"
            second=slots[SLOT_NAMES[1]]
            index=card.read_bytes().index(second)
            with card.open("r+b") as f:
                f.seek(index+len(second)-10)
                f.write(bytes([second[-10]^1]))
        buttons=None
        with lr.Session(str(CORE),str(ROM),**cfg,input=lr.IterableInputDriver(inputs()),
                        video=lr.ArrayVideoDriver) as session:
            run(260)
            ram=session.core.get_memory(2)
            base=bytes(ram).find(b'RIVS\1\0\0\0')
            check("menu apres redemarrage",base>=0 and stats().state==1)
            press(r=True)
            run(16)
            d=stats()
            target=record['first' if mode=="damaged" else 'second']
            check("reprise apres extinction" if mode=="normal" else "repli sur la copie precedente",
                  d.state==0 and target<=d.time<target+60 and not d.battle and d.people==4)
            del ram

(RESULTS/(scenario+'.json')).write_text(json.dumps(record,indent=2)+'\n',encoding='utf-8')
print(len(record['checks']),'verifications reussies')
