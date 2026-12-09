import struct, zlib
def records(data, start=0, end=None, want=None):
    end = len(data) if end is None else end
    while start < end:
        kind, size = struct.unpack_from('<4sI', data, start)
        if kind == b'GRUP':
            label = data[start+8:start+12]; gtype = struct.unpack_from('<I', data, start+12)[0]
            if gtype == 0 and want and label not in want:
                start += size; continue
            yield from records(data, start + 24, start + size, want)
            start += size; continue
        flags, form = struct.unpack_from('<II', data, start + 8)
        payload = data[start + 24:start + 24 + size]
        if flags & 0x40000:
            payload = zlib.decompress(payload[4:])
        fields = []; pos, ext = 0, None
        while pos < len(payload):
            sig, length = struct.unpack_from('<4sH', payload, pos); pos += 6
            if sig == b'XXXX':
                ext = struct.unpack_from('<I', payload, pos)[0]; pos += length; continue
            length = ext if ext is not None else length; ext = None
            fields.append((sig.decode('ascii'), payload[pos:pos+length])); pos += length
        yield kind.decode('ascii'), form, flags, fields
        start += 24 + size
def get(fields, sig):
    return [v for s, v in fields if s == sig]
def edid(fields):
    e = get(fields, 'EDID'); return e[0].rstrip(b'\0').decode('cp1252') if e else ''
