"""Two melonDS processes. Only the test ROM's explicit 64-byte radio ports
are connected. The game state itself is never written by the test."""
import argparse
from collections import deque, namedtuple
import logging
import multiprocessing as mp
import struct
import hashlib
import json
import traceback
from jouer_pc import ROOT, Controls, lr, picture
from carte_ds import configure, PACK

ROM=ROOT/"AoE1Cable.nds"
RESULTS=ROOT/"results"/"local"
CORE=next((ROOT/".local/melon").rglob("melondsds_libretro.dll"))
FIELDS={
    "selected":16, "moving":20, "errors":28, "free":32,
    "housing":488, "training":492, "food":496, "wood":500, "gold":504,
    "art":532, "state":548, "ticks":556, "soldiers":564, "home":576, "rival":580,
    "age":660, "flag":784, "site":788, "working":800, "duel":804,
    "guest":808, "connection":812, "link_tick":816
}
Probe=namedtuple("Probe",FIELDS)


def console(pipe,guest):
    logging.disable(logging.INFO)
    try:
        # If imported, test the host's local renderer against a vanilla client.
        controls=Controls()
        config=configure(lr,CORE,PACK.read_bytes() if not guest and PACK.is_file() else None)
        with lr.Session(str(CORE),str(ROM),**config,input=lr.IterableInputDriver(controls.frames()),
                        video=lr.ArrayVideoDriver) as s:
            def frames(n):
                for _ in range(n):
                    s.run()
                del s.audio.buffer[:]
            frames(300)
            controls.button("b")
            frames(20)
            controls.button("x" if guest else "a")
            frames(36)
            ram=s.core.get_memory(2)
            # The compiler can also embed magic constants in the code segment.
            raw=bytes(ram)
            offset=raw.find(b'RIVS\1\0\0\0')
            game_id=struct.pack("<I",0x31445341)
            cable=next(k for k in range(0,len(raw)-140,4) if raw[k:k+4]==b'RDLQ' and
                       raw[k+12:k+16]==game_id)
            assert offset>0 and cable>0
            def word(i):
                return struct.unpack_from("<I",ram,offset+i)[0]
            assert word(548)==6 and word(812)==4,(word(548),word(812))
            while True:
                pipe.send((bytes(ram[cable+12:cable+76]),[word(i) for i in FIELDS.values()]))
                command=pipe.recv()
                if command is None: break
                data,keys,point,photo=command
                if data:
                    assert len(data)==64
                    ram[cable+76:cable+140]=data
                    struct.pack_into("<I",ram,cable+8,1)
                controls.held=set(keys)
                controls.point=point
                frames(2)
                if photo:
                    picture(s.video).save(RESULTS/(photo+str(int(guest))+".png"))
            del ram
    except Exception:
        try: pipe.send(("error",traceback.format_exc()))
        except (BrokenPipeError,EOFError,OSError): pass
    finally:
        pipe.close()


def run(host_attacks=False):
    attacker=int(not host_attacks)
    defender=1-attacker
    tag="duel_host" if host_attacks else "duel"
    RESULTS.mkdir(parents=True,exist_ok=True)
    links=[]
    result={"rom_sha256":hashlib.sha256(ROM.read_bytes()).hexdigest(),"checks":[],"host_local":PACK.is_file()}
    def check(title,ok):
        assert ok,title
        print("OK",title,flush=True)
        result["checks"].append(title)
    for guest in (False,True):
        parent,child=mp.Pipe()
        task=mp.Process(target=console,args=(child,guest))
        task.start()
        child.close()
        links.append((parent,task))
    try:
        history=[deque(maxlen=5),deque(maxlen=5)]
        totals=[0,0]
        last=0
        first_move=None
        # One surviving archer may need 9,000 ticks to destroy a full forum.
        for n in range(16000):
            states=[]
            for side,(pipe,_) in enumerate(links):
                if not pipe.poll(40): raise TimeoutError("console "+str(side))
                packet,fields=pipe.recv()
                if packet=="error": raise RuntimeError(fields)
                history[side].append(packet)
                states.append(Probe(*fields))
            h,g=states
            attack,defence=states[attacker],states[defender]
            if n%500==0 or n==20:
                print(n,"ticks",h.ticks,g.ticks,"forums",h.home,g.home,flush=True)
            assert all(s.connection in (4,5) for s in states),states
            if n==20:
                check("deux DS et deux camps inverses",all(s.duel and s.connection==5 for s in states)
                      and not h.guest and g.guest)
                check("depart a egalite",all(s.soldiers==3 and s.food==500 and s.housing==8 and s.age==2 for s in states))
                check("rendu local de l'hote et standard de l'invite",h.art==result["host_local"] and not g.art)
            if n==105:
                check("recrutement de chaque camp",all(s.training>0 and s.food==450 for s in states))
                check("ralliement independant au bois et a l'or",h.flag and g.flag
                      and h.flag!=g.flag and h.site==3 and g.site==9)
            if 176<=n<220 and defence.selected==3 and attack.selected==0 and defence.moving>=3:
                if first_move is None:
                    first_move=n
            if n==220:
                # The two emulators may accept the order on different host frames.
                print("Group departure",first_move,defence.ticks,defence.selected,defence.moving,flush=True)
                check("sortie des trois defenseurs via L et stylet",first_move is not None)
            if n==720:
                check("deux nouvelles recrues en activite",all(s.working>=1 for s in states))
            if n==870:
                check("seule l'armee attaquante reste selectionnee",attack.selected==3 and not defence.selected)
            if n==1400:
                check("livraisons des deux recrues",h.wood>500 and g.gold>250)
            if n>100 and h.state in (3,4) and g.state in (3,4):
                if last==0: last=n
                if n-last>=10:
                    check("victoire et defaite concordantes",h.state+g.state==7 and h.ticks==g.ticks)
                    check("victoire militaire du camp attaquant",attack.state==3 and not defence.home and attack.home>0)
                    check("deux forums vus des deux cotes",h.home==g.rival and g.home==h.rival)
                    check("aucune divergence",h.connection==g.connection==5 and h.link_tick==g.link_tick)
                    check("aucune erreur de trajet",h.errors==g.errors==0)
                    result.update(ticks=h.ticks,dropped=totals[0],replayed=totals[1],result=h.state,free_kib=[h.free,g.free])
                    break
            for side,(pipe,_) in enumerate(links):
                key=()
                point=None
                if 30<=n<34: point=(128,86)
                if 46<=n<50: key=("a",)
                # Guest uses the explicit rally mode; host uses L + stylus.
                if side and 62<=n<66: key=("l",)
                if 78<=n<82:
                    point=(208,120) if side else (128,40)
                    if not side: key=("l",)
                if 120<=n<124: key=("b",)
                if side==defender:
                    if 150<=n<154: key=("x",)
                    if 175<=n<179:
                        key=("l",)
                        point=(244 if side else 12,95)
                    if 220<=n<224: key=("b",)
                else:
                    if 845<=n<849: key=("x",)
                    if 885<=n<889: key=("r",)
                    if 990<=n<994: key=("y",)
                # Repeated bursts and out-of-order datagrams on independent links.
                other=history[1-side]
                if (n+side*7)%29<3:
                    data=None; totals[0]+=1
                elif n>10 and (n+side)%19==0:
                    data=other[-5]; totals[1]+=1
                else: data=other[-1]
                shot={23:tag+"_camp",105:tag+"_flag",200:tag+"_flanc",1080:tag+"_assaut"}.get(n)
                if n==last+4 and last: shot=tag+"_fin"
                pipe.send((data,key,point,shot))
        else:
            raise TimeoutError("Match inacheve")
        (RESULTS/(tag+".json")).write_text(json.dumps(result,indent=2)+"\n",encoding="utf-8")
    finally:
        for pipe,task in links:
            try: pipe.send(None)
            except (BrokenPipeError,EOFError,OSError): pass
            pipe.close()
            task.join(6)
            if task.is_alive(): task.terminate(); task.join()


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--host-attacks",action="store_true",help="Inverser le sens de l'assaut")
    run(parser.parse_args().host_attacks)
