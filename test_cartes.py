"""Exercise both viewport projections in melonDS. No saved game is mounted."""
import hashlib
import json
import logging
import struct
import sys

from carte_ds import PACK, configure
from jouer_pc import ROOT, Controls, lr, picture


def main(local):
    logging.disable(logging.INFO)
    core=next((ROOT/".local/melon").rglob("melondsds_libretro.dll"))
    rom=ROOT/"AoE1DS.nds"
    output=ROOT/"results"/("local" if local else "standard")
    output.mkdir(parents=True,exist_ok=True)
    report={"rom_sha256":hashlib.sha256(rom.read_bytes()).hexdigest(),"checks":[]}
    controls=Controls()
    options=configure(lr,core,PACK.read_bytes() if local else None)
    with lr.Session(str(core),str(rom),**options,input=lr.IterableInputDriver(controls.frames()),
                    video=lr.ArrayVideoDriver) as s:
        def run(count):
            for _ in range(count):
                s.run()
            del s.audio.buffer[:]

        def press(*keys,n=8):
            controls.held=set(keys)
            run(n)
            controls.held.clear()
            run(8)

        def tap(x,y,order=False):
            controls.held={"l"} if order else set()
            controls.point=(x,y)
            run(8)
            controls.held.clear()
            controls.point=None
            run(10)

        run(190)
        ram=s.core.get_memory(2)
        base=bytes(ram).find(b"RIVS\1\0\0\0")
        assert base>=0

        def word(offset):
            return struct.unpack_from("<I",ram,base+offset)[0]

        def check(name,condition):
            assert condition and word(28)==0 and word(72)==1, (
                name,word(548),word(44),word(48),word(28),word(732),word(776))
            report["checks"].append(name)
            print("OK",name,flush=True)

        def cell(unit,goal=False):
            return struct.unpack_from("<H",ram,base+(280 if goal else 80)+unit*2)[0]

        def walk(unit):
            # AI workers may still be moving when our own unit arrives.
            target=cell(unit,True)
            for _ in range(90):
                run(30)
                if cell(unit)==target:
                    return target
            raise AssertionError(("destination non atteinte",unit,cell(unit),target))

        def terrain():
            return picture(s.video).crop((0,192,256,384))

        def go(x,y):
            press("y",n=36)
            assert word(776)
            tap(x,y)
            assert not word(776)
            run(6)
            return word(44),word(48)

        def choose_map(kind,seed,revealed):
            # Use explicit numbers so both sets of graphics exercise the
            # same terrain, independently of time spent loading the card.
            press("a")
            tap(53+75*(kind-1),60)
            tap(119,92)
            for digit in str(seed):
                button=(int(digit)-1) if digit!="0" else 10
                tap(50+77*(button%3),60+35*(button//3))
            tap(205,166)
            if bool(word(736))!=revealed:
                press("x")
            press("a")
            run(190)
            assert word(728)==seed and word(732)==kind

        check("demarrage et donnees de terrain",word(548)==1 and word(532)==int(local))
        picture(s.video).save(output/"ecran_initial.png")
        choose_map(2,1997,True)
        check("rivieres 1997 devoilee en 64 x 64",
              not word(548) and word(728)==1997 and word(732)==2 and word(736)
              and word(748)+word(756)==1280 and word(752)+word(760)==640)
        picture(s.video).save(output/"vallee.png")
        home=word(44),word(48)
        # Choose the leftmost worker just below the home forum.
        tap(108,110)
        check("villageois choisi au depart",word(16)==1)
        delays=word(40)
        for x,y,camera,name in [(128,32,(512,0),"nord"),(255,96,(1024,224),"est"),
                                (128,159,(512,448),"sud"),(1,96,(0,224),"ouest")]:
            cx,cy=go(x,y)
            # Pointer quantisation in melonDS can shift the target by one pixel.
            check("grande carte "+name,
                  abs(cx-camera[0])<=5 and abs(cy-camera[1])<=5 and word(16)==1)
            image=terrain()
            assert image.getbbox()
            assert image.getpixel((0,0))==(0,0,0) or image.getpixel((255,191))==(0,0,0)
        go(128,96)
        cx,cy=word(44),word(48)
        initial=terrain().tobytes()
        check("centre de la carte",abs(cx-512)<=5 and abs(cy-224)<=5)
        picture(s.video).save(output/"gue.png")
        press("r","right",n=86)
        check("defilement accelere a droite",word(44)==1024 and word(48)==cy)
        press("r","left",n=160)
        check("defilement accelere a gauche",word(44)==0 and word(48)==cy)
        go(128,96)
        check("retour exact au meme paysage",terrain().tobytes()==initial)
        press("select")
        run(100)
        check("test des 100 soldats sur la carte fixe",not word(480) and word(484)==100)
        press("select")
        run(150)
        check("restauration du grand terrain",word(480) and (word(44),word(48))==(cx,cy)
              and terrain().tobytes()==initial)
        go(210,96)
        tap(128,96,True)
        check("ordre de franchissement depuis la grande carte",cell(0)!=cell(0,True) and word(16)==1)
        current=walk(0)
        check("arrivee du villageois sur la rive opposee",640+10*(current%64-current//64)>900)
        report.update(late_after_transitions=word(40)-delays,free_kib=word(64),
                      fps_after_crossing=word(36),starting_camera=home)
        for choice,seed,name in [(1,295,"continent"),(3,6252,"lacs")]:
            press("start")
            tap(80,148)
            choose_map(choice,seed,False)
            check(name+" a explorer",not word(548) and word(732)==choice and
                  not word(736) and not word(744) and word(740)>0)
            origin=word(44),word(48)
            explored=word(740)
            press("x")
            check(name+" selection de l'eclaireur",word(16)==1 and word(708)==1)
            go(200,96)
            check(name+" les ennemis sont caches",terrain().getbbox() is None)
            press("y")
            check(name+" recentrage sur le forum",origin==(word(44),word(48)))
            go(128,96)
            tap(128,96,True)
            check(name+" ordre dans le brouillard",cell(3)!=cell(3,True))
            walk(3)
            check(name+" reconnaissance reussie",word(740)>explored and terrain().getbbox())
            picture(s.video).save(output/(name+".png"))
            report[name]={"seed":word(728),"before":explored,"after":word(740)}
        press("start")
        tap(80,148)
        press("x")
        run(120)
        check("village fixe charge",not word(732) and word(748)==560 and word(752)==315)
        picture(s.video).save(output/"carte_fixe.png")
        x,y=go(128,96)
        check("projection du village fixe",abs(x-512)<=4 and abs(y-224)<=4)
        press("r","left",n=100)
        check("limites du village fixe",word(44)==160)
        del ram
    (output/"etendue.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")


if __name__=="__main__":
    main("--local" in sys.argv)
