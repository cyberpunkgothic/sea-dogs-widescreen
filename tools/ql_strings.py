"""Lists the printable strings (with offsets) in each RESOURCE/QUESTS/*.ql file. Read-only."""
import os, re, sys
src, out = sys.argv[1], sys.argv[2]
with open(out, "w", encoding="utf-8") as o:
    for n in sorted(os.listdir(src)):
        d = open(os.path.join(src, n), "rb").read()
        o.write("== %s (%d bytes)\n" % (n, len(d)))
        for m in re.finditer(rb"[\x20-\x7e]{3,}", d):
            prev = d[m.start()-1] if m.start() else 0
            o.write("  %04x%s %s\n" % (m.start(), "" if prev == 0 else "+", m.group().decode()))
