"""Build the DS prototype using the same BlocksDS release on every machine."""
from pathlib import Path
import hashlib
import os
import subprocess
import sys
ROOT = Path(__file__).resolve().parent
SDK = "skylyrac/blocksds@sha256:243a60f699c532b3b3d0a56a3931c1e7226bb3d34b283c0f789a684956c01832"
os.chdir(ROOT)
wire = "--test-link" in sys.argv
subprocess.run([sys.executable, "-B", "tools/art.py"], check=True)
subprocess.run(["docker", "run", "--rm", "--network", "none",
                "--mount", f"type=bind,source={ROOT},target=/work",
                "--workdir", "/work", "--entrypoint", "make", SDK, "-j4", f"TEST_LINK={int(wire)}"], check=True)
name = "AoE1Cable.nds" if wire else "AoE1DS.nds"
rom = Path(name).read_bytes()
print(name, len(rom), "octets", hashlib.sha256(rom).hexdigest())
