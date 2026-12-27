"""Run two private melonDS instances on this computer with no external network."""
import logging
import multiprocessing as mp
import struct
import sys
import time
import tkinter as tk
from tkinter import messagebox

from jouer_pc import Player, Controls, MINT
from liaison_pc import connected


class Duel(Player):
    def __init__(self,window,session,controls,side,poll,closed):
        self.side=side
        self.closed=closed
        self.invite_at=None
        self.started=False
        self.paired=False
        super().__init__(window,session,controls,poll=poll)
        name="Joueur 2  •  invité" if side else "Joueur 1  •  hôte"
        window.title("AOE I DS   /   "+name)
        self.footer.configure(text=name+"   •   Duel sur ce PC",fg=MINT)
        window.update_idletasks()
        width=window.winfo_reqwidth()
        height=max(490,window.winfo_reqheight())
        x=(window.winfo_screenwidth()//2-width)//2+side*(window.winfo_screenwidth()//2)
        y=max(0,(window.winfo_screenheight()-height-56)//2)
        window.geometry(f"{width}x{height}+{max(0,x)}+{y}")
        window.protocol("WM_DELETE_WINDOW",closed.set)
        self.screen.bind("<Button-1>",lambda e:self.screen.focus_set(),add="+")

    def step(self):
        super().step()
        if not self.status:
            return
        state=self.status[1]
        if state==1 and not self.started:
            self.started=True
            self.controls.button("b")
            self.invite_at=self.refresh+(80 if self.side else 20)
        elif state==6 and self.invite_at is not None and self.refresh>=self.invite_at:
            if not self.status[17]:
                self.controls.button("x" if self.side else "a")
            self.invite_at=None
        elif state==0 and self.status[16]:
            self.paired=True
            self.invite_at=None
        elif state==1 and self.paired:
            self.closed.set()
        if self.invite_at or not self.started:
            self.mode.configure(text="CONNEXION DES DEUX DS")
            self.tip.configure(text="Les deux consoles se connectent.\nChaque joueur contrôle ses bleus.\nClique dans une fenêtre pour lui\ndonner le clavier et le son.")

    def tick(self):
        if self.closed.is_set():
            self.root.destroy()
            return
        super().tick()


def console(pipe,i,closed,test):
    logging.disable(logging.INFO)
    root=tk.Tk()
    root.withdraw()
    controls=Controls()
    try:
        with connected(pipe,i,controls) as (session,poll,counts):
            screen=Duel(root,session,controls,i,poll,closed)
            if test:
                # The two hidden windows follow the same startup routine as the shortcut.
                for n in range(600):
                    before=time.perf_counter()
                    screen.step()
                    root.update()
                    if screen.paired:
                        ram=session.core.get_memory(2)
                        def field(offset):
                            return struct.unpack_from("<I",ram,screen.base+offset)[0]
                        tick=field(816)
                        if 8<=tick<=13: controls.held={"x"}
                        else: controls.held=set()
                        if tick>=45:
                            print("OK",i,tick,counts,field(16),screen.w,screen.h,flush=True)
                            assert field(16)==3 and field(812)==5 and min(counts)>20
                            del ram
                            break
                        del ram
                    time.sleep(max(0,1/30+before-time.perf_counter()))
                else:
                    raise RuntimeError("Échec du lancement du duel.")
                root.destroy()
            else:
                root.deiconify()
                screen.play()
    except Exception as error:
        if not test and not closed.is_set():
            messagebox.showerror("Duel sur PC",str(error),parent=root)
        raise
    finally:
        closed.set()
        pipe.close()


def main(test):
    pipes=mp.Pipe()
    closed=mp.Event()
    players=[mp.Process(target=console,args=(p,i,closed,test)) for i,p in enumerate(pipes)]
    for p in players: p.start()
    for pipe in pipes: pipe.close()
    try:
        while all(p.is_alive() for p in players) and not closed.wait(.25):
            pass
    finally:
        closed.set()
        for p in players:
            p.join(5)
            if p.is_alive():
                p.terminate()
                p.join()
    if test:
        print("Sortie des consoles",[p.exitcode for p in players])
    if any(p.exitcode for p in players):
        raise SystemExit(1)


if __name__=="__main__":
    main("--test" in sys.argv)
