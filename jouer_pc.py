"""Play the locally built DS ROM using the test suite's Windows emulator."""
import logging
from pathlib import Path
import sys
import struct
import time
import tkinter as tk
from collections import deque
from dataclasses import dataclass
from tkinter import messagebox

from PIL import Image, ImageTk
from carte_ds import PACK, configure, load_slots, persist_snapshot
from son_pc import Output

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT / ".local/py"))
import libretro as lr
from libretro.drivers.input.iterable import PortState

KEYS = {k: k for k in ("up", "down", "left", "right", "a", "b", "l", "x", "y", "r")}
KEYS.update(tab="select", space="start", **{"return": "start", "escape": "b"})
BG, PANEL, WHITE, GOLD, MINT = "#090f19", "#15263b", "#fff3dc", "#f1ca7e", "#acd6ea"


@dataclass
class Gesture:
    start: tuple[int,int]
    point: tuple[int,int]
    order: bool
    frames: int=0
    stationary: int=0


class Controls:
    def __init__(self):
        self.release_all()

    def release_all(self, event=None):
        self.held = set()
        self.taps = {}
        self.point = self.contact = None
        self.contacts = deque()
        self.gap = 0

    def touch_down(self, point, order=False):
        # Serialize very quick clicks. A DS release must separate selection
        # from a subsequent right click even if both arrive in one Tk tick.
        self.contact = Gesture(point,point,order)
        self.contacts.append(self.contact)

    def touch_move(self, point):
        if self.contact and self.contact.point != point:
            self.contact.point = point
            self.contact.stationary = 0

    def touch_up(self):
        self.contact = None

    def button(self, key):
        # Even a quick click between two redraws must reach the DS.
        self.taps[key] = 4

    def key_down(self, event):
        key = KEYS.get(event.keysym.lower())
        if key and key not in self.held:
            self.held.add(key)
            self.button(key)
        return "break"

    def key_up(self, event):
        self.held.discard(KEYS.get(event.keysym.lower()))
        return "break"

    def frames(self):
        while True:
            keys = self.held.union(self.taps)
            self.taps = {key: n - 1 for key, n in self.taps.items() if n > 1}
            touch = lr.PointerState()
            point = self.point
            if self.gap:
                self.gap -= 1
            elif self.contacts:
                gesture = self.contacts[0]
                # Preserve both ends of a drag even between two PC redraws.
                point = gesture.start if gesture.frames<3 else gesture.point
                if gesture.order:
                    keys.add("l")
                gesture.frames += 1
                # The ARM7 samples the digitizer separately from the ARM9
                # game loop. Hold the final drag coordinate across both.
                if point == gesture.point:
                    gesture.stationary += 1
                if gesture.frames>=4 and gesture.stationary>=3 and gesture is not self.contact:
                    self.contacts.popleft()
                    self.gap = 3
            if point:
                x, y = point
                touch = lr.PointerState((lr.Pointer(round((x + .5) * 65534 / 256) - 32767,
                                                   round((y + 192.5) * 65534 / 384) - 32767, True),))
            pad = lr.JoypadState(**{key: True for key in keys})
            yield PortState(joypad=pad, pointer=touch)


def emulator(controls, local=True, movie=False):
    core = next((ROOT / ".local/melon").rglob("melondsds_libretro.dll"), None)
    if core is None or not (ROOT / "AoE1DS.nds").is_file():
        raise SystemExit("Compilez AoE1DS.nds et lancez preparer_tests.py avant de jouer.")
    config = configure(lr, core, PACK.read_bytes() if local and PACK.is_file() else None, load_slots(),movie)
    # Keep the build output writable even when playing during development.
    rom = Path(config["path"].system_dir.decode()) / "AoE1DS.nds"
    rom.write_bytes((ROOT / "AoE1DS.nds").read_bytes())
    return lr.Session(str(core), str(rom), **config,
                      input=lr.IterableInputDriver(controls.frames()), video=lr.ArrayVideoDriver)


def picture(video):
    # The pinned software driver stores BGRX. Let Pillow convert it in native code.
    dims = video._frame_dims
    if not dims:
        return None
    if video.pixel_format != lr.PixelFormat.XRGB8888 or (dims.width, dims.height) != (256, 384):
        shot = video.screenshot()
        return Image.frombytes("RGBA", (shot.width, shot.height), bytes(shot.data)).convert("RGB")
    return Image.frombytes("RGB", (256, 384), video._frame, "raw", "BGRX", dims.pitch, 1)


class Player:
    def __init__(self, window, session, controls, *, poll=None):
        self.root, self.session, self.controls = window, session, controls
        self.poll=poll
        self.output=None
        window.title("AOE I DS   •   Antiquité   /   melonDS")
        window.configure(bg=BG)
        window.resizable(False, False)
        self.w = min(512, int((window.winfo_screenheight() - 132) * 2 / 3)) // 4 * 4
        if poll:
            available=(window.winfo_screenwidth()//2-380)//4*4
            self.w=min(self.w,max(256,available))
        self.h = self.w * 3 // 4
        self.screen = tk.Canvas(window, width=self.w, height=2*self.h+8, bg=BG,
                                highlightthickness=0, cursor="arrow")
        self.screen.pack(side="left", padx=12, pady=12)
        self.panes = [self.screen.create_image(0, y, anchor="nw") for y in (0, self.h + 8)]
        self.photos = [ImageTk.PhotoImage("RGB", (self.w, self.h)) for pane in self.panes]
        for pane, photo in zip(self.panes, self.photos):
            self.screen.itemconfigure(pane, image=photo)
        self.last_top = None
        self.screen.bind("<ButtonPress-1>", self.press)
        self.screen.bind("<B1-Motion>", self.drag)
        self.screen.bind("<ButtonRelease-1>", self.release)
        self.screen.bind("<ButtonPress-3>", self.secondary)
        self.screen.bind("<Motion>", self.cursor)
        window.bind("<KeyPress>", controls.key_down)
        window.bind("<KeyRelease>", controls.key_up)
        window.bind("<FocusOut>", controls.release_all)
        window.bind("<KeyPress-m>", self.mute)
        side = tk.Frame(window, bg=PANEL, width=318, height=534, padx=16, pady=10)
        side.pack_propagate(False)
        side.pack(side="right", fill="y", padx=(0, 12), pady=12)

        compact=self.w<484
        def label(text, color=WHITE, size=15, bold=False, above=0, **other):
            node=tk.Label(side, text=text, fg=color, bg=PANEL, justify="left", anchor="w",
                          font=("Georgia" if bold else "Segoe UI", -size, "bold" if bold else "normal"), **other)
            node.pack(fill="x", pady=(above, 0))
            return node

        self.heading=label("AOE I DS", GOLD, 20 if compact else 23, True)
        self.skin=False
        self.mode=label("CHARGEMENT DE LA DS", MINT, 13, True, 8 if compact else 12)
        self.tip=label("Préparation du village…", WHITE, 14, False, 6, height=4)
        self.tip.configure(anchor="nw")
        if self.w>=410:
            label("COMMANDES", GOLD, 13, True, 6 if compact else 16)
            label("Clic gauche ou cadre pour sélectionner\nClic droit ou L + stylet pour ordonner\nR + flèches pour défiler 4× plus vite\nY maintenu pour la carte",WHITE,14)
        else:
            label("Clic gauche pour choisir, droit pour agir\nR + flèches pour défiler, Y pour la carte",WHITE,13)
        self.keys={}
        for key in ("l", "a", "x", "r", "y", "b", "start", "select"):
            button=tk.Button(side, text=" ", command=lambda k=key: controls.button(k),
                             font=("Segoe UI", -14, "bold"), anchor="w", takefocus=False,
                             fg=MINT if key in ("select","start") else WHITE, bg="#28425b", disabledforeground="#9daec0",
                             activebackground=MINT, activeforeground=BG, cursor="hand2",
                             relief="raised", bd=1, padx=10, pady=1 if compact else 5)
            button.pack(fill="x", pady=(2 if compact else 7, 0))
            self.keys[key]=button
            if key in ("b","y","start","r"):
                button.bind("<ButtonPress-1>",lambda e,k=key:self.hold(e,k))
                button.bind("<ButtonRelease-1>",lambda e,k=key:self.unhold(e,k))
        self.footer=label("Entrée puis R pour enregistrer.", "#dfc29b", 13, above=4 if compact else 8)
        self.sound_label=label("M    Couper le son", MINT, 13)
        self.sound_label.configure(cursor="hand2")
        self.sound_label.bind("<Button-1>",self.mute)
        self.serial=None
        self.base=-1
        self.status=None
        self.overview=False
        self.refresh=0
        self.guidance(None)

    def hold(self,event,key):
        if event.widget.cget("state")!="disabled":
            self.controls.button(key)
            self.controls.held.add(key)
            event.widget.configure(relief="sunken")
        return "break"

    def unhold(self,event,key):
        self.controls.held.discard(key)
        event.widget.configure(relief="raised")
        return "break"

    def guidance(self, values):
        if values is None:
            mode="ANTIQUITÉ    /    MENU PRINCIPAL"
            tip="X ouvre un village pour t’entraîner.\nA prépare une carte aléatoire.\nL démarre au bronze avec une armée.\nB ouvre le duel local."
            names=["Âge du bronze","Carte aléatoire","Village libre","Charger" if self.serial else "—","Conquête",
                   "Duel local","Bataille","Test des soldats"]
        else:
            (village, state, battle, soldiers, age, barracks, queued, selected, menu,
             placing, conquest, focus, workers, army, advancing, aiming, duel, link, landscape, discovered) = values
            names=["Construire" if workers else "—","Recentrer",
                   "Choisir les soldats" if soldiers and not army else "Choisir les villageois",
                   "Assaut du forum" if battle and army else "Villageois libre suivant",
                   "Forum / tenir pour la carte","Désélectionner","Pause","Test des soldats"]
            if state==7:
                mode="CINÉMATIQUE D’OUVERTURE"
                tip="Clique sur l’écran du bas ou appuie\nsur Entrée pour passer au menu.\nM coupe et réactive le son."
                names=["—","Passer","—","—","—","Passer","Passer","—"]
            elif not village:
                mode="TEST DES 100 SOLDATS"
                tip="Maintiens L et une flèche pour choisir\nun groupe. Clic droit au sol pour\ndéplacer les soldats. Entrée lance\nle parcours chronométré."
                names=["Groupe + flèche","Recentrer","Tous","—","—","Annuler","Parcours automatique","Retour"]
            elif state==1:
                return self.guidance(None)
            elif state==6:
                mode="DUEL LOCAL"
                tip="L’hôte crée la partie et son adversaire\nla rejoint. Sur PC, Duel sur PC.cmd\nouvre les deux fenêtres. Chacun\ndirige les bleus sur son écran."
                names=["—","Créer" if not link else "—","Rejoindre" if not link else "—","—","—","Retour","—","—"]
            elif state==5:
                mode="CARTE ALÉATOIRE"
                tip="Choisis le terrain puis le numéro.\nX active ou désactive le brouillard.\nUne même carte et un même numéro\nredonnent le même terrain."
                names=["—","Commencer","Exploration","—","Autre numéro","Retour","Commencer","Test des soldats"]
            elif duel and state in (3,4):
                mode="VICTOIRE" if state==3 else "DÉFAITE"
                tip="La partie est terminée.\nA permet de quitter le duel."
                names=["—","Quitter","—","—","—","Quitter","Quitter","—"]
            elif state>=2:
                mode={2:"PAUSE",3:"VICTOIRE",4:"DÉFAITE"}.get(state,"EMPIRES")
                tip="R sauvegarde ta partie.\nAttends la confirmation, puis\nutilise Entrée pour reprendre." if state==2 else "Rejoue la partie avec Entrée ou\nreviens à l’accueil avec le bouton\nde l’écran tactile."
                names=["—","Continuer" if state==2 else "Rejouer","—","Sauvegarder" if state==2 else "—","—",
                       "Reprendre" if state==2 else "—","Reprendre" if state==2 else "Rejouer","Test des soldats"]
            elif self.overview:
                mode="CARTE DU MONDE"
                tip="Clic gauche pour déplacer la vue.\nClic droit pour envoyer ton groupe\nou fixer le point de ralliement.\nB ferme la carte sans bouger."
                names=["—","—","—","—","Fermer la carte","Fermer la carte","Pause","Test des soldats"]
            elif aiming:
                mode="POINT DE RALLIEMENT"
                names=["Retour","Annuler une recrue","—","—","Voir la carte","Retour","Pause","Test des soldats"]
                tip="Clique au sol ou sur une ressource.\nLe bâtiment lui-même efface le\npoint. A annule la dernière recrue\net rend son coût."
            elif menu or placing:
                mode="EMPLACEMENT" if placing else "CONSTRUCTIONS"
                tip=("Maintiens le clic gauche au sol.\nDéplace le losange jusqu’à ce qu’il\nsoit vert, puis relâche pour bâtir.\nB ou clic droit annule." if placing else
                     "Clique à gauche sur un bâtiment.\nSuite affiche les autres choix.\nB ou clic droit ferme le menu en\ngardant les villageois sélectionnés.")
                names=["Annuler","—","—","—","—","Annuler","Pause","Test des soldats"]
            elif focus==1:
                mode="FORUM"
                names[1]="Former un villageois"
                names[3]="Changer d’âge" if age<3 and not advancing else "—"
                if advancing:
                    tip="Le changement d’âge est en cours.\nLe temps restant s’affiche en haut.\nContinue à donner des ordres à tes\nvillageois et à tes soldats."
                elif queued:
                    tip="Clic droit sur une ressource pour\ny envoyer les prochaines recrues.\nUne maison offre quatre places.\nL puis A annule la dernière recrue."
                else:
                    tip=["Outil • 500 de nourriture et deux\nbâtiments parmi grenier, caserne\net puits de stockage.\nClic droit pour placer le drapeau.",
                         "Bronze • 800 de nourriture et deux\nbâtiments parmi archerie, écurie\net marché. Clic droit pour placer\nle drapeau.",
                         "Fer • 1 000 de nourriture, 800 d’or,\nune académie et un gouvernement.\nR pour passer à l’âge suivant.\nClic droit pour placer le drapeau.",
                         "Tu as atteint l’âge du fer.\nA forme un villageois contre 50\nde nourriture. Clic droit pour\nplacer le drapeau."][age]
            elif focus in (10,11,14,15):
                mode={10:"CASERNE",11:"ARCHERIE",14:"ÉCURIE",15:"ACADÉMIE"}[focus]
                unit={10:"guerrier",11:"archer",14:["éclaireur","éclaireur","cavalier","cavalier lourd"][age],
                      15:"hoplite" if age<3 else "soldat de phalange"}[focus]
                tip="A ajoute une recrue à la file.\nClic droit au sol ou sur un bâtiment\nennemi pour définir le ralliement.\nL puis A annule la dernière recrue."
                names[1]=f"Former un {unit}"
                names[3]="Haches" if focus==10 and age>0 else "—"
            elif focus in (12,16):
                mode={12:"MARCHÉ",16:"GOUVERNEMENT"}[focus]
                names[3]={12:"Roue",16:"Architecture"}[focus]
                tip={12:"Dès l’âge du bronze, la roue accélère\nles villageois. La recherche coûte\n175 de nourriture et 75 de bois.",
                     16:"L’architecture renforce les bâtiments\net accélère les travaux. Coût de\n150 de nourriture et 175 de bois."}[focus]
            elif focus in (7,8):
                mode={7:"GRENIER",8:"PUITS DE STOCKAGE"}[focus]
                cargo={7:"les baies et les récoltes des fermes",8:"le bois, l’or, la pierre et la chasse"}[focus]
                tip=f"Ce bâtiment reçoit\n{cargo}.\nClic droit ici avec un porteur pour\nlivrer sa charge immédiatement."
            elif focus:
                mode={2:"BAIES",3:"ARBRE",4:"OR",5:"PIERRE",6:"MAISON",13:"FERME",17:"TOUR",18:"GAZELLE"}.get(focus,"VILLAGE")
                tip=("Choisis tes villageois puis fais un\nclic droit sur cette ressource pour\ncommencer la récolte." if focus in (2,3,4,5,13,18) else
                     "Avec un villageois sélectionné,\nclic droit sur un bâtiment endommagé\npour lancer les réparations.")
            elif workers and not army:
                mode="VILLAGEOIS"
                tip="Clic droit sur une ressource ou une\ngazelle pour récolter, sur un bâtiment\nabîmé pour le réparer. L ouvre les\nconstructions. A recentre la vue."
                names[3]="Villageois libre suivant"
            elif army:
                mode="ARMÉE" if battle else "ÉCLAIREUR"
                tip="Clic droit au sol pour marcher.\nClic droit sur un ennemi pour\nl’attaquer. X passe aux villageois.\nR lance l’assaut du forum rouge."
                names[2]="Choisir les villageois"
                if not battle or (landscape and not discovered):
                    tip="Clic droit au sol pour explorer.\nR + flèches déplace la caméra 4×\nplus vite. Maintiens Y pour ouvrir\nla grande carte."
                elif battle:
                    names[3]="Attaquer le forum"
            elif landscape and not discovered:
                mode="À LA DÉCOUVERTE"
                tip="Sélectionne ton éclaireur, puis\nclic droit sur une zone sombre.\nCherche le forum adverse et les\nressources de départ."
            elif battle:
                mode="DÉFENDRE LE FORUM BLEU"
                tip="Détruis le forum rouge. Choisis\nl’armée avec X et attaque avec R.\nUn second appui sur X sélectionne\nles villageois. L ouvre le chantier."
            else:
                mode=("ÂGE DE PIERRE","ÂGE DE L’OUTIL","ÂGE DU BRONZE","ÂGE DU FER")[age]
                tip="Double-clic sur un villageois pour\nchoisir tous ceux à l’écran, puis\nclic droit sur des baies ou un arbre.\nL ouvre les constructions."
            if village and state==0:
                if selected and not (menu or placing or self.overview):
                    names[5]="Désélection / tenir pour arrêter"
                if focus in (1,10,11,14,15) and not aiming and not self.overview:
                    names[0]="Point de ralliement"
                if duel:
                    names[6]="Maintenir pour quitter"
                    names[7]="—"
        self.mode.configure(text=mode)
        self.tip.configure(text=tip)
        for key,title,name in zip(self.keys.values(), ["L","A","X","R","Y","B","Entrée","Tab"],names):
            key.configure(text=f"{title}     {name}",state="disabled" if name=="—" else "normal")

    def read_panel(self):
        ram=self.session.core.get_memory(2)
        if self.base<0:
            self.base=bytes(ram).find(b"RIVS\1\0\0\0")
            if self.base<0: return
        def field(offset):
            return struct.unpack_from("<I",ram,self.base+offset)[0]
        if self.skin!=bool(field(712)):
            self.skin=bool(field(712))
            self.heading.configure(text="Age of Empires I" if self.skin else "AOE I DS")
        serial=field(636)
        # During the film only the movie fields are live. Loading the existing
        # save serial at the title does not mean the player requested a save.
        changed=serial!=self.serial
        if self.serial is None or not field(644):
            self.serial=serial
        elif not self.poll and serial>self.serial:
            self.serial=serial
            try:
                persist_snapshot(ram,self.base)
                self.footer.configure(text="Partie enregistrée sur ce PC.",fg=MINT)
            except (OSError,ValueError) as exc:
                self.footer.configure(text="Échec de la copie sur le PC.",fg=GOLD)
                messagebox.showwarning("Sauvegarde sur le PC impossible",str(exc),parent=self.root)
        values=(field(480),field(548),field(552),bool(field(564)),field(660),
                bool(field(624)&512),bool(field(492)),bool(field(16)),field(520),field(524),field(664),
                field(700),bool(field(704)),bool(field(708)),bool(field(608)),
                bool(field(780)),bool(field(804)),field(812),field(732),bool(field(744)))
        overview=bool(field(776))
        if self.status!=values or self.overview!=overview or changed:
            self.overview=overview
            self.status=values
            self.guidance(values)

    def cursor(self, event):
        self.screen.configure(cursor="crosshair" if event.y >= self.h + 8 else "arrow")

    def mute(self, event):
        if self.output and self.output.handle:
            self.output.muted=not self.output.muted
            self.sound_label.configure(text="M    Activer le son" if self.output.muted else
                                      "M    Couper le son")
        return "break"

    def coords(self, event):
        # Match the pixel centres used by nearest-neighbour scaling. This
        # also covers duel windows with a non-integer display scale.
        x = max(0, min(255, (2 * event.x + 1) * 128 // self.w))
        y = max(0, min(191, (2 * (event.y - self.h - 8) + 1) * 96 // self.h))
        return x, y

    def press(self, event):
        if event.y >= self.h + 8:
            self.controls.touch_down(self.coords(event),"l" in self.controls.held)

    def secondary(self,event):
        if event.y<self.h+8 or self.base<0:
            return
        ram=self.session.core.get_memory(2)
        def field(offset):
            return struct.unpack_from("<I",ram,self.base+offset)[0]
        if field(480) and field(548)!=0:
            return
        self.controls.touch_down(self.coords(event),order=True)
        self.controls.touch_up()

    def drag(self, event):
        self.controls.touch_move(self.coords(event))

    def release(self, event):
        self.controls.touch_move(self.coords(event))
        self.controls.touch_up()

    def step(self):
        for _ in range(2):
            if self.poll:
                self.poll()
            self.session.run()
        if self.output and (not self.poll or self.root.focus_displayof() is not None):
            self.output.send(self.session.audio.buffer)
        else:
            del self.session.audio.buffer[:]
        self.refresh+=1
        if self.refresh%6==1 or (self.status and self.status[1]==2):
            self.read_panel()
        image = picture(self.session.video)
        if image is None:
            return
        # Keep both Tk images alive. Replacing a displayed image object can
        # expose an empty canvas between two Windows paint events.
        upper=image.crop((0,0,256,192))
        if upper!=self.last_top:
            self.photos[0].paste(upper.resize((self.w,self.h),Image.Resampling.NEAREST))
            self.last_top=upper
        self.photos[1].paste(image.crop((0,192,256,384)).resize((self.w,self.h),Image.Resampling.NEAREST))

    def tick(self):
        self.step()
        # Two DS refreshes per update. A 15 fps movie picture spans two
        # updates. Coarse Windows timer deadlines can make them very uneven.
        cinema=bool(self.status and self.status[1]==7)
        if cinema and not self.movie_timer:
            self.movie_timer=self.output.api.timeBeginPeriod(1)==0
        elif not cinema and self.movie_timer:
            self.output.api.timeEndPeriod(1)
            self.movie_timer=False
        now = time.perf_counter()
        interval=self.movie_interval if cinema else 1/30
        self.deadline = max(self.deadline + interval, now - 0.05)
        self.root.after(max(1, round(1000 * (self.deadline - now))), self.tick)

    def play(self):
        timing=self.session.audio.system_av_info.timing
        self.movie_interval=2/timing.fps
        self.movie_timer=False
        try:
            self.output=Output(round(timing.sample_rate))
            if not self.output.handle:
                self.sound_label.configure(text="Sortie audio indisponible")
            self.deadline=time.perf_counter()
            self.tick()
            self.root.mainloop()
        finally:
            if self.movie_timer:
                self.output.api.timeEndPeriod(1)
            if self.output:
                self.output.close()


if __name__ == "__main__":
    logging.disable(logging.INFO)
    controls = Controls()
    with emulator(controls, local="--standard" not in sys.argv, movie="--sans-intro" not in sys.argv) as session:
        Player(tk.Tk(), session, controls).play()
