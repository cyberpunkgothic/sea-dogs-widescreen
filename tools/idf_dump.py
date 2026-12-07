"""Read-only: dumps a WORLDS/*.idf file (a 20-byte header, then 64-byte strings) as offset: string,
with anything that isn't a 64-byte string slot shown as hex.
Run:  python tools/idf_dump.py game-original/RESOURCE/WORLDS/Items.idf"""
import struct, sys

data = open(sys.argv[1], "rb").read()
print("header", struct.unpack_from("<5I", data, 0), "size", len(data))
o = 20
while o + 64 <= len(data):
    s = data[o:o + 64]
    z = s.find(b"\0")
    text, rest = (s[:z], s[z:]) if z >= 0 else (s, b"")
    if text and all(32 <= c < 127 for c in text) and not rest.strip(b"\0"):
        print("%05x: %s" % (o, text.decode("latin-1")))
        o += 64
    else:
        print("%05x: hex %s" % (o, data[o:o + 4].hex()))
        o += 4
if o < len(data):
    print("%05x: tail %s" % (o, data[o:].hex()))
