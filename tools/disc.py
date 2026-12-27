"""Read the supported French Gold CD without installing the Windows game."""
from contextlib import contextmanager
import hashlib
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory
from zipfile import ZipFile, BadZipFile

SIZE = 672989520
DIGEST = "15620839cfbc62a364c5885a2759dbd5ff501b5a543df3d65577475393a84a2d"


def checked(path):
    if path.stat().st_size == SIZE:
        with path.open("rb") as stream:
            if hashlib.file_digest(stream, "sha256").hexdigest() == DIGEST:
                return path
    raise ValueError("Cette image ne correspond pas au CD français Gold compatible.")


@contextmanager
def original(source, video=True):
    # All media are read from this one verified BIN, including the optional film.
    if source.is_dir():
        source = source/"Aoe1.bin"
    if source.suffix.lower() != ".zip":
        yield checked(source)
        return
    with TemporaryDirectory(prefix="AoE1DS-") as directory:
        image = Path(directory)/"original.bin"
        try:
            with ZipFile(source) as archive:
                files = [f for f in archive.infolist()
                         if f.file_size == SIZE and f.filename.lower().endswith(".bin")]
                if len(files) != 1:
                    raise ValueError("Le ZIP doit contenir l'image BIN de 672 989 520 octets.")
                # Never turn archive paths into local file names.
                with archive.open(files[0]) as src, image.open("xb") as dst:
                    shutil.copyfileobj(src, dst, 1 << 20)
        except BadZipFile as err:
            raise ValueError("Archive ZIP illisible ou incomplète.") from err
        yield checked(image)
