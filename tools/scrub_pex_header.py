"""scrub_pex_header.py - replace the user name and computer name a Papyrus compiler writes into a .pex header.

Why: PapyrusCompiler.exe (and Caprica) store the Windows user name and PC name in every compiled .pex
(header: magic, version, timestamp, source file name, user name, machine name). A public release must not carry
them. The header strings are length-prefixed and nothing in a .pex points at byte offsets, so a different length is
safe. Everything after the header is copied byte for byte.

Usage: python scrub_pex_header.py <in.pex> <out.pex> [--name SolCitrin]
Prints the old and new header values. Refuses to write over the input file. Check the result with Champollion.
Written 2026-12-05 for Beast Form Respawn Fix 1.1.0 (any of the user's mods can use it).
"""
import struct
import sys


def read_wstring(b, i):
    n = struct.unpack_from(">H", b, i)[0]
    return b[i + 2:i + 2 + n].decode("utf-8", "replace"), i + 2 + n


def wstring(s):
    e = s.encode("utf-8")
    return struct.pack(">H", len(e)) + e


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    name = "SolCitrin"
    if "--name" in sys.argv:
        name = sys.argv[sys.argv.index("--name") + 1]
        args.remove(name)
    if len(args) != 2:
        sys.exit(__doc__)
    src, dst = args
    if src == dst:
        sys.exit("refusing to write over the input")
    b = open(src, "rb").read()
    if b[:4] != b"\xfa\x57\xc0\xde":
        sys.exit("not a Skyrim .pex (big-endian magic FA57C0DE expected)")
    i = 4 + 2 + 2 + 8  # magic, major/minor version, game id, compile time
    source, i = read_wstring(b, i)
    user_start = i
    user, i = read_wstring(b, i)
    machine, i = read_wstring(b, i)
    out = b[:user_start] + wstring(name) + wstring(name) + b[i:]
    open(dst, "wb").write(out)
    print("source:", source)
    print("user:", repr(user), "->", repr(name))
    print("machine:", repr(machine), "->", repr(name))


if __name__ == "__main__":
    main()
