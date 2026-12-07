"""Decodes RESOURCE/ACTIONS/*.a (each byte rotated left by its offset mod 8). Read-only:
writes plain-text copies to the output folder."""
import os, sys
src, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
def rotr(b, n): n %= 8; return ((b >> n) | (b << (8 - n))) & 0xFF
for n in sorted(os.listdir(src)):
    d = open(os.path.join(src, n), "rb").read()
    open(os.path.join(out, n + ".txt"), "wb").write(bytes(rotr(b, i) for i, b in enumerate(d)))
print(len(os.listdir(out)))
