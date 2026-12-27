"""Download only the Windows x64 test tools, under the ignored .local/ folder."""
from pathlib import Path
import hashlib
import io
import subprocess
import sys
import urllib.request
import zipfile

ROOT = Path(__file__).resolve().parent
cache = ROOT/'.local'
cache.mkdir(exist_ok=True)
if sys.platform!='win32' or sys.maxsize < 2**32 or sys.version_info < (3,12):
    raise SystemExit("Windows 64 bits et Python 3.12+ sont requis pour ce lanceur.")
name='melondsds_libretro-win32-x86_64-Release'
url='https://github.com/JesseTG/melonds-ds/releases/download/v1.4.0/'+name+'.zip'
expected='f03af0318fee91a83880f438b369a1368fea6b5c1524a09dde849ca8fa68603f'
archive=cache/'melonds.zip'
if not archive.is_file():
    with urllib.request.urlopen(url,timeout=60) as response:
        payload=response.read(5_000_000)
else:
    payload=archive.read_bytes()
if hashlib.sha256(payload).hexdigest()!=expected:
    raise SystemExit("Le fichier melonDS ne correspond pas a la version verifiee.")
if not archive.is_file():
    archive.write_bytes(payload)
with zipfile.ZipFile(io.BytesIO(payload)) as z:
    z.extractall(cache/'melon')
subprocess.run([sys.executable,'-m','pip','install','--only-binary=:all:',
                '--upgrade','--target',str(cache/'py'),'libretro.py==0.15.0'],check=True)
print('Pret. Lancez python test_ds.py')
