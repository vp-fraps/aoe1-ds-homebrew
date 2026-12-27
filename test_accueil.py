"""Test the PC launcher from the optional intro through the first berry order."""
from types import SimpleNamespace
import hashlib
import json
import logging
import struct
import tkinter as tk

from carte_ds import PACK, configure
from jouer_pc import Player, Controls, ROOT, lr, picture


def main():
    logging.disable(logging.INFO)
    out=ROOT/"results"/"local"
    out.mkdir(exist_ok=True,parents=True)
    core=next((ROOT/".local/melon").rglob("melondsds_libretro.dll"))
    config=configure(lr,core,PACK.read_bytes(),{},movie=True)
    rom=ROOT/"AoE1DS.nds"
    pad=Controls()
    checks=[]
    def check(title,value):
        if not value:
            raise AssertionError(title)
        checks.append(title)
        print("OK",title,flush=True)
    with lr.Session(str(core),str(rom),**config,
                    input=lr.IterableInputDriver(pad.frames()),video=lr.ArrayVideoDriver) as s:
        window=tk.Tk()
        window.withdraw()
        ui=Player(window,s,pad)
        def run(n):
            for _ in range(n):
                ui.step()
        def click(x,y,right=False):
            event=SimpleNamespace(x=int((x+.5)*ui.w/256),y=ui.h+8+int((y+.5)*ui.h/192))
            if right:
                ui.secondary(event)
            else:
                ui.press(event)
                ui.release(event)
            run(15)
        def word(offset):
            return struct.unpack_from("<I",s.core.get_memory(2),ui.base+offset)[0]
        try:
            run(140)
            check("film dans le lanceur",ui.status[1]==7 and word(824)>0)
            click(128,140)
            run(145)
            check("menu du CD apres avoir passe le film",ui.status[1]==1 and ui.skin)
            click(146,105)
            run(40)
            check("village libre",ui.status[1]==0 and word(532) and word(716))
            before=word(720)
            click(70,115)
            check("reponse vocale du villageois",word(720)>before and 1<=word(724)<=5)
            click(140,60,right=True)
            check("voix de cueilleur",word(720)>=before+2 and word(724)==12)
            run(30)
            picture(s.video).save(out/"cueillette.png")
            pad.button("start")
            run(25)
            check("pause",ui.status[1]==2)
            pad.button("start")
            run(20)
            check("reprise apres la fiche des commandes",ui.status[1]==0)
            for _ in range(50):
                run(20)
                if word(512):
                    break
            check("livraison de nourriture au forum",word(512)>0 and word(496)>200)
        finally:
            window.destroy()
    report={"checks":checks,"rom_sha256":hashlib.sha256(rom.read_bytes()).hexdigest()}
    (out/"accueil.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")


if __name__=="__main__":
    main()
