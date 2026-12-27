"""Préparer les données personnelles de Age of Empires Gold pour AOE I DS."""
import argparse
import os
from pathlib import Path
import shutil
import sys
import tempfile

ROOT=Path(__file__).resolve().parent
sys.path.insert(0,str(ROOT/"tools"))
from disc import original
from zipfile import BadZipFile
import importer
import presentation

def write_checked(folder,name,data):
    import hashlib
    folder.mkdir(parents=True,exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=folder,delete=False) as out:
        path=Path(out.name)
        out.write(data)
        out.flush()
        os.fsync(out.fileno())
    try:
        with path.open("rb") as stream:
            if hashlib.file_digest(stream,"sha256").digest()!=hashlib.sha256(data).digest():
                raise OSError("Écriture incomplète de "+name)
        path.replace(folder/name)
    finally:
        path.unlink(missing_ok=True)

def prepare(archive,folder,ffmpeg):
    if folder.resolve().is_relative_to(ROOT) or archive.resolve().is_relative_to(ROOT):
        raise ValueError("Choisir un dossier personnel en dehors du dépôt.")
    rom=ROOT/"AoE1DS.nds"
    if not rom.is_file():
        raise ValueError("Compiler AoE1DS.nds avec compiler.py avant l'import.")
    print("Vérification de la copie du jeu…",flush=True)
    with original(archive,video=bool(ffmpeg)) as files:
        print("Unités, bâtiments et paysages…",flush=True)
        packs={"RIVES3.BIN":importer.convert(files),"RIVESMAP.BIN":presentation.terrain_tiles(files)}
        print("Voix françaises et bruitages…",flush=True)
        packs["RIVESVOX.BIN"]=presentation.words(files)
        packs["RIVESFX.BIN"]=importer.sound_effects(files)
        if ffmpeg:
            from cinema import convert
            print("Cinématique et titre…",flush=True)
            packs["RIVESFMV.BIN"]=convert(files,ffmpeg)
        packs["RIVESUI.BIN"]=presentation.interface(files)
    card=folder/"DS-Lite"
    for name,data in packs.items():
        write_checked(folder,name,data)
        write_checked(card,name,data)
        print(name,len(data),"octets")
    if not ffmpeg and any((base/"RIVESFMV.BIN").exists() for base in (folder,card)):
        print("Une ancienne cinématique est conservée. Déplacer RIVESFMV.BIN pour la désactiver.")
    write_checked(card/"Homebrew",rom.name,rom.read_bytes())
    print("Prêt pour le PC et la DS Lite. Dossier à copier à la racine de la microSD :",card)

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("jeu",type=Path,help="ZIP, image BIN ou dossier du CD Gold français")
    parser.add_argument("--sortie",type=Path,default=Path(os.environ.get("LOCALAPPDATA",Path.home()))/"AoE1DS")
    parser.add_argument("--sans-intro",action="store_true",help="Ne pas convertir le film")
    parser.add_argument("--ffmpeg",type=Path,help="Chemin de FFmpeg")
    args=parser.parse_args()
    ffmpeg=args.ffmpeg or shutil.which("ffmpeg")
    if not ffmpeg and os.name=="nt":
        candidate=Path(os.environ["ProgramFiles"])/"digiKam"/"ffmpeg.exe"
        if candidate.is_file():
            ffmpeg=candidate
    if not ffmpeg and not args.sans_intro:
        parser.error("FFmpeg est nécessaire pour le film. Indiquer --ffmpeg ou utiliser --sans-intro.")
    try:
        prepare(args.jeu,args.sortie,None if args.sans_intro else ffmpeg)
    except (BadZipFile,OSError,ValueError) as err:
        parser.error(str(err))
