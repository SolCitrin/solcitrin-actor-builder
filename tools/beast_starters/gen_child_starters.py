"""Generate the eight SCAB child starters (1.1.0-test16) from vanilla Skyrim.esm (read-only).

1.1.0-test19 (FEATURE-ROADMAP 133): the hair is Actor Builder's own copy of the vanilla child hair record (NPCBuilder.esp
001520-001525, tools/build_child_records_esp.py), because RS Children Overhaul and others change the vanilla ones to hair
for their own child head. Face, mouth and eyes stay the vanilla records.

Each child starter = the vanilla child race's own default head parts for that sex (HEAD list: face, mouth,
eyes, and one boy / one girl hair), zero face sliders, that race's default hair colour and the normal child
skin colour of the race (QNAM of vanilla child NPCs).
No Bethesda file is copied: the presets only name Skyrim.esm and NPCBuilder.esp records, and the skin colour picture (.dds) is
our own, one flat colour. Same preset format as gen_starters.py.

Usage: python -I gen_child_starters.py <output folder> <path to Skyrim.esm>
"""
import json, os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from esp import records, get, edid

SIZE = 64  # the picture is one colour, so it needs no detail; mip levels down to 1x1

# people: (vanilla child race, skin R,G,B, boy hair, girl hair). Hair: the race's own default hair, see check below.
PEOPLES = {
    'Nord': (0x02C65B, (112, 97, 86), 0x01C22E, 0x01C558),
    'Imperial': (0x02C659, (97, 83, 73), 0x01C290, 0x01C559),
    'Redguard': (0x02C65A, (81, 61, 53), 0x01C298, 0x01C4CC),
    'Breton': (0x02C65C, (112, 97, 86), 0x01C290, 0x01C558),
}
FACE, MOUTH, EYES = 0x051401, 0x0511CA, 0x0511CB
OWN_HAIR = {0x01C22E: 0x1520, 0x01C290: 0x1521, 0x01C298: 0x1522, 0x01C4CC: 0x1523, 0x01C558: 0x1524, 0x01C559: 0x1525}


def flat_dds(rgb):
    """Uncompressed 32-bit BGRA picture of one opaque colour, with mip levels."""
    sizes = []
    s = SIZE
    while s:
        sizes.append(s)
        s //= 2
    # DDSD_CAPS|HEIGHT|WIDTH|PITCH|PIXELFORMAT|MIPMAPCOUNT
    head = struct.pack('<4s7I44x', b'DDS ', 124, 0x1 | 0x2 | 0x4 | 0x8 | 0x1000 | 0x20000, SIZE, SIZE, SIZE * 4, 0, len(sizes))
    # DDPF_RGB | DDPF_ALPHAPIXELS, 32 bit, masks for B8G8R8A8
    head += struct.pack('<2I4x5I', 32, 0x41, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000)
    head += struct.pack('<I16x', 0x1000 | 0x400000 | 0x8)  # DDSCAPS_TEXTURE | MIPMAP | COMPLEX
    assert len(head) == 128
    pixel = bytes((rgb[2], rgb[1], rgb[0], 255))
    return head + b''.join(pixel * (n * n) for n in sizes)


def section(f, sex):
    starts = [i for i, (s, _) in enumerate(f) if s == 'NAM0']
    part = f[starts[sex]:starts[sex + 1] if sex + 1 < len(starts) else len(f)]
    assert part[1][0] == ('MNAM' if sex == 0 else 'FNAM')
    return part


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    out, esm = sys.argv[1], sys.argv[2]
    data = open(esm, 'rb').read()
    wanted = {p[0] for p in PEOPLES.values()}
    races, hdpt, clfm = {}, {}, {}
    for kind, form, _flags, f in records(data, want={b'RACE', b'HDPT', b'CLFM'}):
        if kind == 'RACE' and form in wanted:
            races[form] = f
        elif kind == 'HDPT':
            p = get(f, 'PNAM')
            hdpt[form] = (struct.unpack('<I', p[0])[0] if p else -1, edid(f))
        elif kind == 'CLFM':
            c = get(f, 'CNAM')
            clfm[form] = c[0] if c else None
    jdir = os.path.join(out, 'SKSE', 'Plugins', 'CharGen', 'Exported')
    tdir = os.path.join(out, 'Textures', 'CharGen', 'Exported')
    os.makedirs(jdir, exist_ok=True)
    os.makedirs(tdir, exist_ok=True)
    report = {}
    for people, (race, rgb, boy, girl) in PEOPLES.items():
        for sex, sexname in enumerate(('Male', 'Female')):
            rf = races[race]
            own = [struct.unpack('<I', v)[0] for s, v in section(rf, sex) if s == 'HEAD']
            hair = boy if sex == 0 else girl
            heads = [FACE, MOUTH, EYES, hair]
            color_id = struct.unpack_from('<I', get(rf, 'HCLF')[0], 4 * sex)[0]
            c = clfm[color_id]
            skin = 0xFF000000 | rgb[0] << 16 | rgb[1] << 8 | rgb[2]
            # formId: the number in a load order of just these two plugins; RaceMenu goes by formIdentifier.
            part = lambda form: (0x01000000 | OWN_HAIR[form], 'NPCBuilder.esp|%06X' % OWN_HAIR[form]) if form in OWN_HAIR else (form, 'Skyrim.esm|%06X' % form)
            preset = {
                'actor': {'hairColor': c[0] << 16 | c[1] << 8 | c[2], 'weight': 50.0},
                'faceTextures': None,
                'headParts': [{'formId': part(h)[0], 'formIdentifier': part(h)[1], 'type': hdpt[h][0]} for h in heads],
                'modNames': ['Skyrim.esm', 'NPCBuilder.esp'],
                'mods': [{'index': 0, 'name': 'Skyrim.esm'}, {'index': 1, 'name': 'NPCBuilder.esp'}],
                'morphs': {'custom': None, 'default': {'morphs': [0.0] * 19, 'presets': [4294967295] * 4},
                           'sculpt': None, 'sculptDivisor': 10000},
                'tintInfo': [{'color': skin, 'index': 1,
                              'texture': 'Actors\\Character\\Character Assets\\TintMasks\\SkinTone.dds'}],
                'version': {'formatVersion': 3, 'runtimeVersion': 17039392, 'signature': 1163086675, 'skseVersion': 33685600},
            }
            key = f'NPCB_Start_{people}Child{sexname}'
            jp, tp = os.path.join(jdir, key + '.jslot'), os.path.join(tdir, key + '.dds')
            for p in (jp, tp):
                if os.path.exists(p):
                    sys.exit('Exists, not overwriting: ' + p)
            with open(jp, 'w', newline='\n') as fh:
                json.dump(preset, fh, indent=3)
            with open(tp, 'wb') as fh:
                fh.write(flat_dds(rgb))
            report[key] = {'race': edid(rf), 'raceHEAD': [hdpt[h][1] for h in own], 'parts': [hdpt[h] for h in heads],
                           'hairFromRaceList': hair in own, 'hairColor': '%06X from CLFM %06X' % (preset['actor']['hairColor'], color_id),
                           'skin': '%08X' % skin}
    print(json.dumps(report, indent=1))


main()
