"""Generate NPCB starter (racial default) RaceMenu presets from vanilla Skyrim.esm (read-only).

Each starter = the race's default chargen head parts for that sex, zero face
sliders (the TreasCorpseCommoner NPCs have none), the commoner's own skin tone
(QNAM) and the race default hair colour. Tint texture = that commoner's vanilla
FaceGen tint, copied unchanged. Format mirrors NPCB's own RaceMenu captures.
"""
import json, os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from esp import records, get, edid
import bsa

SEP = chr(92)
if len(sys.argv) != 4:
    sys.exit(__doc__ + '\nUsage: gen_starters.py <output folder> <path to Skyrim.esm> <path to "Skyrim - Textures0.bsa">')
OUT, ESM, TEXTURES_BSA = sys.argv[1], sys.argv[2], sys.argv[3]
data = open(ESM, 'rb').read()

STARTERS = {
    # key: (race, sex, commoner NPC)
    'NPCB_Start_ArgonianMale': (0x13740, 0, 0x457FE),
    'NPCB_Start_ArgonianFemale': (0x13740, 1, 0x457FB),
    'NPCB_Start_KhajiitMale': (0x13745, 0, 0x45803),
    'NPCB_Start_KhajiitFemale': (0x13745, 1, 0x457FA),
    # 0.7.9: human races too, so every race change can start from a racial default.
    'NPCB_Start_BretonMale': (0x13741, 0, 0x457F6),
    'NPCB_Start_BretonFemale': (0x13741, 1, 0x457FF),
    'NPCB_Start_DarkElfMale': (0x13742, 0, 0x45800),
    'NPCB_Start_DarkElfFemale': (0x13742, 1, 0x457F7),
    'NPCB_Start_HighElfMale': (0x13743, 0, 0x45801),
    'NPCB_Start_HighElfFemale': (0x13743, 1, 0x457F9),
    'NPCB_Start_ImperialMale': (0x13744, 0, 0x457F8),
    'NPCB_Start_ImperialFemale': (0x13744, 1, 0x45802),
    'NPCB_Start_NordMale': (0x13746, 0, 0x45804),
    'NPCB_Start_NordFemale': (0x13746, 1, 0x457F5),
    'NPCB_Start_OrcMale': (0x13747, 0, 0x457FD),
    'NPCB_Start_OrcFemale': (0x13747, 1, 0x45806),
    'NPCB_Start_RedguardMale': (0x13748, 0, 0x48118),
    'NPCB_Start_RedguardFemale': (0x13748, 1, 0x48117),
    'NPCB_Start_WoodElfMale': (0x13749, 0, 0x457FC),
    'NPCB_Start_WoodElfFemale': (0x13749, 1, 0x45805),
}
RACE_IDS = {race for race, _sex, _npc in STARTERS.values()}
NPC_IDS = {npc for _race, _sex, npc in STARTERS.values()}

races, npcs, hdpt, clfm = {}, {}, {}, {}
for kind, form, flags, f in records(data, want={b'RACE', b'NPC_', b'HDPT', b'CLFM'}):
    if kind == 'RACE' and form in RACE_IDS:
        races[form] = f
    elif kind == 'NPC_' and form in NPC_IDS:
        npcs[form] = f
    elif kind == 'HDPT':
        p = get(f, 'PNAM')
        hdpt[form] = (struct.unpack('<I', p[0])[0] if p else -1, edid(f))
    elif kind == 'CLFM':
        c = get(f, 'CNAM')
        clfm[form] = c[0] if c else None


def race_heads(f, sex):
    """Default HEAD parts for one sex from the head-data section (after NAM0+MNAM/FNAM)."""
    sigs = [s for s, _ in f]
    starts = [i for i, s in enumerate(sigs) if s == 'NAM0']
    section = f[starts[sex]:starts[sex + 1] if sex + 1 < len(starts) else len(f)]
    marker = 'MNAM' if sex == 0 else 'FNAM'
    assert section[1][0] == marker, (sex, section[1][0])
    return [struct.unpack('<I', v)[0] for s, v in section if s == 'HEAD']


def race_hair_color(f, sex):
    h = get(f, 'HCLF')[0]
    return struct.unpack_from('<I', h, 4 * sex)[0]


def skin_tone_index(f, sex):
    starts = [i for i, (s, _) in enumerate(f) if s == 'NAM0']
    section = f[starts[sex]:starts[sex + 1] if sex + 1 < len(starts) else len(f)]
    cur = None
    for s, v in section:
        if s == 'TINI':
            cur = struct.unpack('<H', v)[0]
        elif s == 'TINP' and struct.unpack('<H', v)[0] == 6:
            return cur
    raise ValueError('no skin tone layer')


def ident(form):
    return 'Skyrim.esm|%06X' % (form & 0xFFFFFF)


report = {}
for key, (race, sex, npc) in STARTERS.items():
    rf, nf = races[race], npcs[npc]
    acbs = get(nf, 'ACBS')[0]
    assert (struct.unpack_from('<I', acbs)[0] & 1) == sex, key
    assert struct.unpack('<I', get(nf, 'RNAM')[0])[0] == race, key
    assert not get(nf, 'TPLT') or not (struct.unpack_from('<H', acbs, 22)[0] & 1), key
    # Race defaults first, then the commoner's own parts: ApplyPreset changes them
    # in this order and ChangeHeadPart replaces by type, as the engine does.
    heads = race_heads(rf, sex) + [struct.unpack('<I', v)[0] for v in get(nf, 'PNAM')]
    parts = []
    for h in heads:
        htype, hname = hdpt[h]
        parts.append({'formId': h, 'formIdentifier': ident(h), 'type': htype})
    own_hair = get(nf, 'HCLF')
    hc = clfm[struct.unpack('<I', own_hair[0])[0] if own_hair else race_hair_color(rf, sex)]
    nam9 = get(nf, 'NAM9')
    morphs = list(struct.unpack('<19f', nam9[0])) if nam9 else [0.0] * 19
    nama = get(nf, 'NAMA')
    presets = [v & 0xFFFFFFFF for v in struct.unpack('<4i', nama[0])] if nama else [4294967295] * 4
    hair = hc[0] << 16 | hc[1] << 8 | hc[2]
    q = struct.unpack('<3f', get(nf, 'QNAM')[0])
    skin = 0xFF000000 | (round(q[0] * 255) << 16) | (round(q[1] * 255) << 8) | round(q[2] * 255)
    # Keep NPCB's base body weight (all 20 bases: NAM7 = 50); commoner weights vary (0 or 50).
    weight = 50.0
    preset = {
        'actor': {'hairColor': hair, 'weight': weight},
        'faceTextures': None,
        'headParts': parts,
        'modNames': ['Skyrim.esm'],
        'mods': [{'index': 0, 'name': 'Skyrim.esm'}],
        'morphs': {
            'custom': None,
            # The commoner's NAM9 sliders / NAMA presets (beast commoners have none: zeros / -1).
            'default': {'morphs': morphs, 'presets': presets},
            'sculpt': None,
            'sculptDivisor': 10000,
        },
        # ApplyPreset uses tintInfo[0] as the body/face skin tone (SetSkinFromTint).
        'tintInfo': [{'color': skin, 'index': skin_tone_index(rf, sex),
                      'texture': 'Actors\\Character\\Character Assets\\TintMasks\\SkinTone.dds'}],
        'version': {'formatVersion': 3, 'runtimeVersion': 17039392, 'signature': 1163086675, 'skseVersion': 33685600},
    }
    jdir = os.path.join(OUT, 'SKSE', 'Plugins', 'CharGen', 'Exported')
    tdir = os.path.join(OUT, 'Textures', 'CharGen', 'Exported')
    os.makedirs(jdir, exist_ok=True); os.makedirs(tdir, exist_ok=True)
    with open(os.path.join(jdir, key + '.jslot'), 'w', newline='\n') as fh:
        json.dump(preset, fh, indent=3)
    tint_path = SEP.join(['textures', 'actors', 'character', 'facegendata', 'facetint', 'skyrim.esm', '%08x.dds' % npc])
    size = bsa.extract(TEXTURES_BSA, tint_path, os.path.join(tdir, key + '.dds'))
    assert size > 128, (key, size)
    report[key] = {'source': '%s %08X' % (edid(nf), npc), 'race': edid(rf),
                   'parts': [hdpt[h][1] for h in heads], 'hair': '%06X' % hair, 'skin': '%08X' % skin, 'weight': weight}
print(json.dumps(report, indent=1))
# The eight child starter looks go into the same folder.
import subprocess
subprocess.run([sys.executable, '-I', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'gen_child_starters.py'),
                OUT, ESM], check=True)
