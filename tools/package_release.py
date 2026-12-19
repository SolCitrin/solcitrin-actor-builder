"""Builds the SolCitrin Actor Builder 1.2.1 download: one folder that goes into Data, then one zip.

Sources (each named explicitly; nothing else is shipped):
  build/menu-package       NPCBMenu.dll 1.2.1, the Prisma view, the 28 starter looks (tools/Build.ps1)
  build/pex-scrubbed       the 11 compiled scripts, compiler user/PC name replaced (tools/scrub_pex_header.py)
  src/Scripts/*.psc        their sources -> Source/Scripts
  build/plugin-inputs/...  NPCBuilder.esp, Seq/NPCBuilder.seq, facegeom/*.nif, facetint/*.dds and
                           NPCBBackstageCell.esp, taken from the release download (they are not kept in this repository)
  src/SkyrimNetIntegration/SKSE/...    the two SkyrimNet backstage filters and the child voice prompt
  packaging/1.2.1/         README.txt (top level), licence + third-party notices (next to the DLL)
No source code of the DLL goes in. Nothing is overwritten: the output folder and zip must not exist yet.

Usage: python -I tools/package_release.py
"""
import hashlib
import pathlib
import shutil
import sys
import zipfile

VERSION = '1.2.1'
NAME = f'SolCitrin Actor Builder {VERSION}'
project = pathlib.Path(__file__).resolve().parent.parent
work = project / 'build'
menu = work / 'menu-package'
pex = work / 'pex-scrubbed'
inputs = work / 'plugin-inputs'
packaging = project / 'packaging' / VERSION
stage = project / 'build' / NAME
zip_path = project / 'build' / f'{NAME}.zip'
sha_path = project / 'build' / f'{NAME}.SHA256.txt'

SCRIPTS = ['NPCBAppearance', 'NPCBBackstageAccessEffect', 'NPCBMenuBridge', 'NPCBPoolController', 'NPCB_Router',
           'NPCB_TIF_Dismiss', 'NPCB_TIF_Favor', 'NPCB_TIF_Follow', 'NPCB_TIF_Recruit', 'NPCB_TIF_Trade', 'NPCB_TIF_Wait']
STARTERS = [f'NPCB_Start_{r}{s}' for r in ('Argonian', 'Khajiit', 'Breton', 'DarkElf', 'HighElf', 'Imperial', 'Nord',
                                            'Orc', 'Redguard', 'WoodElf') for s in ('Male', 'Female')]
STARTERS += [f'NPCB_Start_{p}Child{s}' for p in ('Nord', 'Imperial', 'Redguard', 'Breton') for s in ('Male', 'Female')]
FACES = [f'{0x800 + i:08X}' for i in range(20)]

plan = []  # (path in Data, source file)
plan.append(('SKSE/Plugins/NPCBMenu.dll', menu / 'SKSE/Plugins/NPCBMenu.dll'))
plan.append(('SKSE/Plugins/SolCitrinActorBuilder-LICENSE.txt', packaging / 'SolCitrinActorBuilder-LICENSE.txt'))
plan.append(('SKSE/Plugins/SolCitrinActorBuilder-THIRD-PARTY.txt', packaging / 'SolCitrinActorBuilder-THIRD-PARTY.txt'))
for f in ('index.html', 'menu.css', 'menu.js'):
    plan.append((f'PrismaUI/views/NPCBuilder/{f}', menu / 'PrismaUI/views/NPCBuilder' / f))
for k in STARTERS:
    plan.append((f'SKSE/Plugins/CharGen/Exported/{k}.jslot', menu / 'SKSE/Plugins/CharGen/Exported' / f'{k}.jslot'))
    plan.append((f'Textures/CharGen/Exported/{k}.dds', menu / 'Textures/CharGen/Exported' / f'{k}.dds'))
for s in SCRIPTS:
    plan.append((f'Scripts/{s}.pex', pex / f'{s}.pex'))
    plan.append((f'Source/Scripts/{s}.psc', project / 'src/Scripts' / f'{s}.psc'))
plan.append(('NPCBuilder.esp', inputs / 'NPCBuilder.esp'))
plan.append(('NPCBBackstageCell.esp', inputs / 'NPCBBackstageCell.esp'))
plan.append(('Seq/NPCBuilder.seq', inputs / 'Seq/NPCBuilder.seq'))
for f in FACES:
    plan.append((f'Meshes/Actors/Character/FaceGenData/FaceGeom/NPCBuilder.esp/{f}.nif',
                 inputs / 'facegeom' / f'{f}.nif'))
    plan.append((f'Textures/Actors/Character/FaceGenData/FaceTint/NPCBuilder.esp/{f}.dds',
                 inputs / 'facetint' / f'{f}.dds'))
net = 'SKSE/Plugins/SkyrimNet/external/npcb.backstage'
for f in ('manifest.json', 'filters/npcb_backstage_actor.yaml', 'filters/npcb_backstage_memory.yaml',
          'prompts/submodules/system_head/0155_scab_child_voice.prompt'):
    plan.append((f'{net}/{f}', project / 'src/SkyrimNetIntegration' / net / f))
plan.append(('README.txt', packaging / 'README.txt'))

missing = [str(src) for _, src in plan if not src.is_file()]
if missing:
    sys.exit('Missing source files:\n  ' + '\n  '.join(missing))
names = [n.lower() for n, _ in plan]
if len(set(names)) != len(names):
    sys.exit('Two files would land on the same path')
extra = [p for p in menu.rglob('*') if p.is_file() and p.relative_to(menu).as_posix() not in
         {n for n, _ in plan} | {'licenses/PrismaUI-SDK-LICENSE.md', 'PRISMA-DEPENDENCIES.json'}]
if extra:
    sys.exit('The menu package holds files this script does not know: ' + ', '.join(map(str, extra)))
for p in (stage, zip_path, sha_path):
    if p.exists():
        sys.exit(f'Exists, not overwriting: {p}')
def pex_header_names(b):
    # magic, version, game id, compile time, then the length-prefixed source, user and machine names
    i, names = 16, []
    for _ in range(3):
        n = int.from_bytes(b[i:i + 2], 'big')
        names.append(b[i + 2:i + 2 + n].decode('utf-8', 'replace'))
        i += 2 + n
    return names


for src in (pex / f'{s}.pex' for s in SCRIPTS):
    b = src.read_bytes()
    if b[:4] != b'\xfa\x57\xc0\xde' or pex_header_names(b)[1:] != ['SolCitrin', 'SolCitrin']:
        sys.exit(f'Not a scrubbed .pex (run tools/scrub_pex_header.py): {src}')

for name, src in plan:
    dst = stage / name
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(src, dst)

lines = []
with zipfile.ZipFile(zip_path, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for name, _ in plan:
        z.write(stage / name, name)
with zipfile.ZipFile(zip_path) as z:
    bad = z.testzip()
    if bad:
        sys.exit(f'Corrupt entry in the zip: {bad}')
    if z.namelist() != [n for n, _ in plan]:
        sys.exit('zip entries differ from the plan')
    for name, src in plan:
        data = z.read(name)
        if data != src.read_bytes() or data != (stage / name).read_bytes():
            sys.exit(f'Entry differs from its source: {name}')
        lines.append(f'{hashlib.sha256(data).hexdigest().upper()}  {len(data):>8}  {name}')
zip_hash = hashlib.sha256(zip_path.read_bytes()).hexdigest().upper()
lines.append('')
lines.append(f'{zip_hash}  {zip_path.stat().st_size:>8}  {zip_path.name}')
sha_path.write_text('\r\n'.join(lines) + '\r\n', encoding='utf-8')
print('\n'.join(lines))
print(f'PASS: {len(plan)} files staged in {stage.name}, zip opens, every entry matches its source')
