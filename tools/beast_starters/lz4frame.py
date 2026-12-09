"""Minimal pure-Python LZ4 frame decoder (read-only use on SSE BSA entries)."""
import struct


def block(src, out):
    i, n = 0, len(src)
    while i < n:
        token = src[i]; i += 1
        lit = token >> 4
        if lit == 15:
            while True:
                b = src[i]; i += 1; lit += b
                if b != 255:
                    break
        out += src[i:i + lit]; i += lit
        if i >= n:
            break
        off = src[i] | (src[i + 1] << 8); i += 2
        ml = token & 15
        if ml == 15:
            while True:
                b = src[i]; i += 1; ml += b
                if b != 255:
                    break
        ml += 4
        start = len(out) - off
        if off <= 0 or start < 0:
            raise ValueError('bad offset')
        for k in range(ml):
            out.append(out[start + k])
    return out


def decompress(data):
    if struct.unpack_from('<I', data, 0)[0] != 0x184D2204:
        raise ValueError('not an LZ4 frame')
    flg = data[4]
    pos = 6  # magic(4) FLG BD
    if flg & 0x08:
        pos += 8  # content size
    if flg & 0x01:
        pos += 4  # dict id
    pos += 1  # header checksum
    block_checksum = bool(flg & 0x10)
    out = bytearray()
    while True:
        size = struct.unpack_from('<I', data, pos)[0]; pos += 4
        if size == 0:
            break
        raw = size & 0x80000000
        size &= 0x7FFFFFFF
        chunk = data[pos:pos + size]; pos += size
        if raw:
            out += chunk
        else:
            block(chunk, out)
        if block_checksum:
            pos += 4
    return bytes(out)
