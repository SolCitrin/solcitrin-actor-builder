"""Read-only BSA (v104/v105) lister/extractor for vanilla archives."""
import struct, sys, zlib, os

SEP = chr(92)


def listing(path):
    f = open(path, 'rb')
    magic, ver, off, aflags, nfold, nfile, tfn, tfl, fflags = struct.unpack('<4sIIIIIIII', f.read(36))
    counts = []
    for _ in range(nfold):
        if ver == 105:
            _h, cnt, _p, _o = struct.unpack('<QIIQ', f.read(24))
        else:
            _h, cnt, _o = struct.unpack('<QII', f.read(16))
        counts.append(cnt)
    out = []
    for cnt in counts:
        n = f.read(1)[0]
        folder = f.read(n).rstrip(b'\0').decode('cp1252')
        for _ in range(cnt):
            _h, size, o = struct.unpack('<QII', f.read(16))
            out.append([folder, size, o])
    names = f.read(tfl).split(b'\0')
    for i, e in enumerate(out):
        e.insert(1, names[i].decode('cp1252'))
    return ver, aflags, out


def extract(path, wanted, dest):
    ver, aflags, out = listing(path)
    compressed_default = bool(aflags & 0x4)
    embed = bool(aflags & 0x100)
    f = open(path, 'rb')
    for folder, name, size, o in out:
        full = (folder + SEP + name).lower()
        if full != wanted.lower():
            continue
        comp = compressed_default ^ bool(size & 0x40000000)
        size &= 0x3FFFFFFF
        f.seek(o)
        if embed:
            n = f.read(1)[0]
            f.read(n)
            size -= n + 1
        if comp:
            orig = struct.unpack('<I', f.read(4))[0]
            raw = f.read(size - 4)
            if ver == 105:
                import lz4frame
                data = lz4frame.decompress(raw)
            else:
                data = zlib.decompress(raw)
            assert len(data) == orig
        else:
            data = f.read(size)
        open(dest, 'wb').write(data)
        return len(data)
    return 0


if __name__ == '__main__':
    if sys.argv[1] == 'list':
        _v, _a, out = listing(sys.argv[2])
        for folder, name, size, o in out:
            p = folder + SEP + name
            if all(s.lower() in p.lower() for s in sys.argv[3:]):
                print(p, size & 0x3FFFFFFF)
    else:
        print(extract(sys.argv[2], sys.argv[3], sys.argv[4]))
