"""Set up a private game copy on Windows without running the original installer."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import venv
from zipfile import BadZipFile

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT / "tools"))
from disc import original


def choose_source():
    import tkinter as tk
    from tkinter.filedialog import askopenfilename
    root = tk.Tk()
    root.withdraw()
    try:
        return askopenfilename(title="Sélectionner sa copie de Age of Empires Gold",
                               filetypes=[("CD ou archive", "*.zip *.bin"), ("Tous les fichiers", "*")])
    finally:
        root.destroy()


def run():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("jeu", nargs="?", help="Chemin du ZIP ou de l'image du CD")
    parser.add_argument("--verifier", action="store_true", help="Vérifier la copie sans installation")
    parser.add_argument("--sans-intro", action="store_true", help="Ne pas convertir l'introduction")
    parser.add_argument("--ds", action="store_true", help="Ne pas installer l'émulateur Windows")
    args = parser.parse_args()
    if sys.version_info < (3, 12) or sys.maxsize < 2**32:
        parser.error("Il faut Python 3.12 ou plus récent en 64 bits.")
    source = args.jeu or choose_source()
    if not source:
        print("Installation annulée.")
        return
    archive = Path(source).resolve()
    if archive.is_relative_to(ROOT):
        parser.error("Déplacer le CD ou le ZIP personnel en dehors du projet avant de continuer.")
    video = not args.sans_intro and bool(shutil.which("ffmpeg") or
            (Path(os.environ.get("ProgramFiles", "C:/Program Files"))/"digiKam"/"ffmpeg.exe").is_file())
    if args.verifier:
        with original(archive, video=video):
            print("Copie compatible avec Age of Empires Gold.")
        return
    if os.name != "nt":
        parser.error("L'assistant vise Windows. Voir README.md pour la compilation manuelle.")
    if not shutil.which("docker"):
        parser.error("Installer et démarrer Docker Desktop en mode conteneurs Linux.")
    subprocess.run(["docker", "version", "--format", "{{.Server.Version}}"], check=True)
    env = ROOT / ".venv"
    exe = env / "Scripts" / "python.exe"
    if not exe.exists():
        venv.create(env, with_pip=True)
    def python(*params):
        subprocess.run([exe, "-B", *params], cwd=ROOT, check=True)
    print("Installation des dépendances Python et compilation de la ROM…", flush=True)
    python("-m", "pip", "install", "--only-binary=:all:", "-r", "requirements.txt")
    python("compiler.py")
    if not video:
        print("Conversion sans vidéo. Pour l'ajouter, installer FFmpeg puis refaire l'import.")
    python("importer_jeu.py", str(archive), *([] if video else ["--sans-intro"]))
    if not args.ds:
        python("preparer_tests.py")
        print("Pour jouer, ouvrir Jouer sur PC.cmd ou Duel sur PC.cmd.")


if __name__ == "__main__":
    try:
        run()
    except (OSError, ValueError, BadZipFile, subprocess.CalledProcessError) as err:
        raise SystemExit(f"Échec de la préparation. {err}") from err
