"""Replay pointer, shoulder and D-pad gestures in an isolated DS emulator."""
import argparse
import hashlib
import json
import logging
import struct
from types import SimpleNamespace
from pathlib import Path

from carte_ds import PACK, configure
from jouer_pc import ROOT, Controls, Player, lr, picture


ADDRESS = {
    "selected":16, "moving":20, "orders":24, "errors":28, "free":32,
    "cx":44, "cy":48, "minimum":64, "ds":72, "drag":76,
    "village":480, "housing":488, "food":496, "wood":500, "gold":504, "stone":508,
    "deliveries":512, "menu":520, "placing":524, "art":532, "state":548,
    "battle":552, "ticks":556, "allies":560, "soldiers":564, "hits":592,
    "advance":608, "queue":620, "built":624, "serial":636, "age":660,
    "focus":700, "workers":704, "army":708, "skin":712, "seed":728, "land":732,
    "home_x":748, "home_y":752, "rival_x":756, "rival_y":760, "map":776,
    "aiming":780, "flag":784, "job":788, "drop":792, "working":800
}


def check_interface(s, pad, out, rounds, local, ui=None):
    results=[]
    def run(n=10):
        display=ui is not None and n>=2
        for _ in range(n-2 if display else n):
            s.run()
            del s.audio.buffer[:]
        if ui is not None:
            if display:
                # Exercise a real two-frame Tk redraw without introducing
                # a wall-clock dependency in the simulation.
                ui.step()
            ui.read_panel()
            ui.root.update()

    run(210)
    ram=s.core.get_memory(2)
    assert len(ram)==4194304
    base=bytes(ram).find(b"RIVS\1\0\0\0")
    assert base>=0
    def read():
        return SimpleNamespace(**{key:struct.unpack_from("<I",ram,base+pos)[0]
                                   for key,pos in ADDRESS.items()})
    def check(title,condition):
        current=read()
        if not condition or current.errors or not current.ds:
            picture(s.video).save(out/"erreur_commandes.png")
            raise AssertionError((title,vars(current)))
        results.append(title)
    def until(title,condition,limit=2500):
        for _ in range(limit//20):
            if condition(read()): break
            run(20)
        check(title,condition(read()))
    def key(name,n=6):
        pad.held={name}
        run(n)
        pad.held.clear()
        run()
    # Use the real Windows callbacks and mouse-to-DS coordinate mapping even
    # without a display. No writes to the emulator's memory are needed.
    player=ui if ui is not None else Player.__new__(Player)
    if ui is None:
        player.w,player.h=512,384
        player.base,player.controls,player.session=base,pad,s
    def mouse(x,y):
        return SimpleNamespace(x=int((x+.5)*player.w/256),y=player.h+8+int((y+.5)*player.h/192))
    def click(x,y,right=False,delay=12):
        e=mouse(x,y)
        if right: player.secondary(e)
        else:
            player.press(e)
            player.release(e)
        run(delay)
    def home():
        key("start")
        check("pause",read().state==2)
        click(92,152,delay=20)
        check("retour au menu",read().state==1)
    sample=Player.__new__(Player)
    def calibrated(width):
        sample.w=width
        sample.h=width*3//4
        for x in range(256):
            y=x%192
            point=SimpleNamespace(x=int((x+.5)*width/256),
                                  y=sample.h+8+int((y+.5)*sample.h/192))
            if sample.coords(point)!=(x,y):
                return False
        return True
    check("precision de chaque pixel sur 65 tailles de fenetre",all(calibrated(w) for w in range(256,513,4)))
    check("accueil",read().state==1 and read().art==int(local))
    if ui is not None:
        title="Age of Empires I" if read().skin else "AOE I DS"
        check("nom de la version chargee",ui.heading.cget("text")==title)
    click(110,75,right=True)
    check("menu insensible au clic droit",read().state==1)
    for cycle in range(rounds):
        # Alternate a raw DS input and a Windows key tap that completes
        # before the next emulated frame has even started.
        if ui is not None and cycle%3==2:
            ui.keys["x"].invoke(); run(16)
        elif cycle%2:
            button=SimpleNamespace(keysym="X")
            pad.key_down(button); pad.key_up(button); run(16)
        else:
            key("x")
        run(42)
        st=read()
        check("ouverture du village",st.state==0 and not st.battle and st.allies==4)
        click(70,115)
        check("clic gauche sur villageois",read().workers==1 and not read().working)
        if ui is not None:
            check("action contextuelle du villageois","Construire" in ui.keys["l"].cget("text"))
        click(140,60)
        check("inspection des baies sans ordre",not read().selected and read().focus==2 and read().orders==0)
        click(40,58,right=True)
        check("ordre sans selection ignore",read().orders==0)
        click(70,115,delay=0)
        click(70,115,delay=20)
        check("double clic rapide de meme type",read().selected==read().workers==3)
        click(210,160)
        check("clic vide sans deplacement",not read().selected and not read().orders)
        player.press(mouse(55,98)); run(6)
        player.drag(mouse(124,130)); run(6)
        check("cadre visible",read().drag)
        player.release(mouse(124,130)); run()
        check("cadre sur trois villageois",read().workers==3 and not read().army)
        key("b")
        player.press(mouse(124,130)); player.drag(mouse(65,100))
        player.release(mouse(55,98)); run(14)
        check("cadre inverse entre deux images",read().workers==3)
        key("l",40)
        check("L long sans stylet ne declenche aucun menu",not read().menu and read().workers==3)
        # Release L before, after or with the stylus. This gesture should never
        # open construction or consume the left click after it.
        pad.held={"l"}; run(46 if cycle%2 else 6)
        check("L seul attend le stylet",not read().menu)
        pad.point=(40,58); run(5)
        if cycle%3==0:
            pad.held.clear(); run(5)
        elif cycle%3==1:
            pad.point=None; run(5)
        pad.point=None; pad.held.clear(); run(10)
        check("L et stylet sur bois",read().working==3 and not read().menu and read().orders==1)
        key("b",36); run(24)
        check("halte sans deselection",read().workers==3 and not read().working and not read().moving)
        key("l")
        check("L court ouvre le chantier",read().menu)
        click(165,146)
        check("deuxieme page de chantier",read().menu)
        click(165,146)
        click(47,73)
        check("choix de la maison",read().placing==5)
        click(90,151,right=True)
        check("clic droit annule la pose",not read().placing and read().wood==st.wood and read().workers==3)
        key("l"); key("b")
        check("B ferme le menu et garde le groupe",not read().menu and read().workers==3)
        click(100,82)
        click(100,82)
        check("aucune recrue par double selection",read().focus==1 and not read().queue and read().food==st.food)
        if ui is not None:
            check("actions du forum","Former" in ui.keys["a"].cget("text") and "ralliement" in ui.keys["l"].cget("text"))
        click(40,58,right=True)
        check("clic droit de ralliement",read().flag and read().job==3 and not read().aiming)
        key("a")
        check("formation unitaire",read().queue==1 and read().food==st.food-50)
        key("l"); key("a")
        check("annulation et remboursement",read().food==st.food and read().queue==0)
        key("b"); click(100,82,right=True)
        check("clic droit retire le drapeau",not read().flag and not read().aiming)
        key("b")
        # After the halt the villagers have advanced a few tiles.
        tile=struct.unpack_from("<H",ram,base+80)[0]
        x,y=tile%64,tile//64
        click(640+10*(x-y)-read().cx,5+5*(x+y)-read().cy-6,delay=0)
        click(140,60,right=True,delay=20)
        check("selection puis clic droit rapproches",read().workers==1 and read().working==1 and not read().menu)
        key("b",36)
        click(190,153,right=True)
        check("clic droit de marche",read().workers==1 and read().moving>0)
        key("b",36)
        x=read().cx
        key("right",12)
        slow=read().cx-x
        key("left",12)
        pad.held={"r"}; run(6)
        pad.held.add("right"); run(12)
        pad.held.discard("right"); run(6)
        pad.held.clear(); run()
        fast=read().cx-x
        check("defilement quatre fois plus rapide",slow>0 and fast==4*slow and read().workers==1)
        pad.held={"y"}; run(36)
        check("grande carte",read().map)
        if cycle%2:
            pad.held.clear(); run(10)
        click(128,96)
        pad.held.clear(); run(10)
        check("saut au centre de la carte",not read().map and abs(read().cx+128-640)<=6 and read().workers==1)
        position=(read().cx,read().cy)
        key("y",36); key("y")
        check("Y referme la carte sans bouger",not read().map and (read().cx,read().cy)==position)
        key("y")
        check("raccourci forum",abs(read().cx+128-read().home_x)<=2)
        home()
        print("Gestures",cycle+1,"OK",slow,fast,flush=True)
    key("x"); run(42)
    key("x"); key("x")
    check("X passe de l eclaireur aux villageois",read().workers==3)
    key("l"); click(47,73); click(90,151)
    check("cout de la maison",read().wood==170)
    until("maison terminee",lambda d:d.housing==9)
    click(140,60,right=True)
    check("trois cueilleurs au travail",read().working==3)
    until("retour des trois charges",lambda d:d.food>=230)
    key("b"); click(100,82)
    click(40,58,right=True); key("a"); key("a")
    check("deux recrues et drapeau",read().queue==2 and read().flag and read().job==3)
    picture(s.video).save(out/"commandes_forum.png")
    until("deux nouveaux bucherons automatiques",lambda d:d.allies==6 and d.working==5,3400)
    home()
    key("start"); run(40)
    key("x")
    check("selection des militaires",read().battle and read().army and not read().workers)
    initial=read().orders
    key("r",40)
    check("R long sans direction ne declenche aucun assaut",read().orders==initial)
    pad.held={"r","left"}; run(12)
    pad.held.clear(); run()
    check("aucun assaut en defilant",read().army and read().orders==initial)
    key("y")
    st=read()
    target=(st.rival_x-st.cx,st.rival_y-st.cy-8)
    check("raccourci du forum adverse",0<=target[0]<256 and 0<=target[1]<192)
    click(*target)
    check("inspection ennemie sans attaque",read().orders==initial and not read().army)
    key("x")
    click(*target,right=True)
    check("assaut au clic droit",read().orders==initial+1 and read().army)
    until("premier coup porte",lambda d:d.hits>0)
    home()
    key("a")
    check("reglage de la carte",read().state==5)
    click(117,62); click(107,90)
    for point in [(43,59),(201,126),(201,126),(45,126),(205,166)]:
        click(*point)
    click(123,150,delay=130)
    check("riviere 1997",read().seed==1997 and read().land==2 and read().state==0)
    key("y",36); click(183,96)
    check("camera sur la grande carte",abs(read().cx+128-915)<=8 and not read().map)
    key("y")
    check("recentrage sur le territoire explore",abs(read().cx+128-read().home_x)<=2)
    click(108,110,delay=0); click(108,110,delay=18)
    check("groupe sur la carte aleatoire",read().workers==3)
    run(12)  # The top screen refreshes every third simulation tick.
    picture(s.video).save(out/"commandes_carte.png")
    pos=(read().cx,read().cy)
    before=read().orders
    key("y",36); click(166,97,right=True)
    check("ordre lointain sans deplacer la vue",not read().map and read().orders==before+1 and
          (read().cx,read().cy)==pos and read().workers==3 and read().moving>0)
    key("select")
    run(50)
    check("ouverture du banc des cent soldats",not read().village)
    click(98,45)
    check("banc selection unitaire",read().selected==1)
    click(130,100)
    check("banc clic gauche sans ordre",not read().selected and not read().orders)
    click(98,45); click(130,100,right=True)
    check("banc clic droit donne un ordre",read().selected==1 and read().orders==1 and read().moving)
    key("select")
    run(50)
    check("carte retrouvee apres le banc",read().village and read().workers==3 and read().seed==1997)
    st=read()
    print("OK",len(results),"checks, free",st.free,"KiB",flush=True)
    return dict(checks=results,cycles=rounds,free_kib=st.free,
                normal_scroll_px=slow,fast_scroll_px=fast)

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--local",action="store_true",help="load private conversion")
    parser.add_argument("--fenetre",action="store_true",help="exercise hidden Tk widgets")
    parser.add_argument("--cycles",type=int,default=3,choices=range(1,21))
    args=parser.parse_args()
    logging.disable(logging.INFO)
    out=ROOT/"results"/("local" if args.local else "standard")
    out.mkdir(exist_ok=True,parents=True)
    core=next((ROOT/".local/melon").rglob("melondsds_libretro.dll"))
    config=configure(lr,core,PACK.read_bytes() if args.local else None,{})
    # Tests run on a disposable ROM and an empty SD, including saved games.
    rom=Path(config["path"].system_dir.decode())/"AoE1DS.nds"
    payload=(ROOT/rom.name).read_bytes()
    rom.write_bytes(payload)
    pad=Controls()
    with lr.Session(str(core),str(rom),**config,
                    input=lr.IterableInputDriver(pad.frames()),video=lr.ArrayVideoDriver) as s:
        ui=None
        if args.fenetre:
            from tkinter import Tk
            root=Tk()
            root.withdraw()
            ui=Player(root,s,pad)
        try:
            stats=check_interface(s,pad,out,args.cycles,args.local,ui)
        finally:
            if ui is not None:
                root.destroy()
    stats.update(rom_sha256=hashlib.sha256(payload).hexdigest(),
                 local=args.local,tk=args.fenetre)
    (out/"commandes.json").write_text(json.dumps(stats,indent=2)+"\n",encoding="utf-8")


if __name__=="__main__":
    main()
