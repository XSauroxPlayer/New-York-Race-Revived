"""Builds the game folder from the disc image.

Usage: python tools/build.py [--iso iso/NY_RACE.iso] [--exe disc|installed] [--out game]

The game's program comes from the disc's own folder (14 November 2001), newer than the one the installer copies
(19 October 2001; --exe installed). Films and music stay on the disc in a normal installation: here they are copied
next to the data. The Indeo 5 codec (Ir50_32.dll) comes from the disc's IV5SETUP.EXE.
The work files stay in extracted/; the player's files in game/ (Save, NYR.ini, the port's settings) are kept."""
import argparse
import pathlib
import shutil
import subprocess
import sys
import tempfile

import iscab

ROOT = pathlib.Path(__file__).resolve().parent.parent
SEVENZIP = r'C:\Program Files\7-Zip\7z.exe'


def indeo(setup, dst):
    """Ir50_32.dll from the codec's installer on the disc (a self-extracting archive holding an InstallShield 5 cab)"""
    (ROOT / 'scratch').mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ROOT / 'scratch') as tmp:
        subprocess.run([SEVENZIP, 'x', '-y', f'-o{tmp}', str(setup)], check=True, stdout=subprocess.DEVNULL)
        disk = pathlib.Path(tmp) / 'Disk1'
        data = (disk / 'data1.cab').read_bytes()
        for f in iscab.read_header((disk / 'data1.hdr').read_bytes()):
            if f['name'].lower() == 'ir50_32.dll':
                dst.write_bytes(iscab.extract(f, data))
                return
    raise SystemExit('Ir50_32.dll not found in IV5SETUP.EXE')


ap = argparse.ArgumentParser()
ap.add_argument('--iso', default=str(ROOT / 'iso' / 'NY_RACE.iso'))
ap.add_argument('--exe', choices=('disc', 'installed'), default='disc')
ap.add_argument('--out', default=str(ROOT / 'game'))
a = ap.parse_args()

disc, cab, game = ROOT / 'extracted' / 'disc', ROOT / 'extracted' / 'cab', pathlib.Path(a.out).resolve()
if not (disc / 'Music').is_dir():
    subprocess.run([SEVENZIP, 'x', '-y', f'-o{disc}', a.iso, '-x!directx.cab', '-x!dxnt.cab', '-x!bda*.cab'],
                   check=True, stdout=subprocess.DEVNULL)
if not (cab / 'Data').is_dir():
    subprocess.run([sys.executable, str(ROOT / 'tools' / 'is6cab.py'), str(disc), str(cab)], check=True)

files = {}
installed = cab / 'App Executables'
files['NYR.exe'] = (disc if a.exe == 'disc' else installed) / 'NYR.exe'
for f in (cab / 'Data' / 'DATA').iterdir():
    files[f'Data/{f.name}'] = f
for d in ('Movies', 'Music'):
    for f in (disc / d).iterdir():
        files[f'{d}/{f.name}'] = f
for name, src in files.items():
    dst = game / name
    dst.parent.mkdir(parents=True, exist_ok=True)
    if not dst.exists() or dst.stat().st_size != src.stat().st_size or name == 'NYR.exe':
        shutil.copyfile(src, dst)
indeo(disc / 'IV5SETUP.EXE', game / 'Ir50_32.dll')
assert len(files) == 1 + 33 + 4 + 14, f'{len(files)} files'
print(f'{game}: {len(files)} files, {sum(f.stat().st_size for f in game.rglob("*") if f.is_file()) >> 20} MB')
