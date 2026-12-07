"""Decodes RESOURCE/QUESTS/*.ql records as far as known. Read-only.
Record: dword kind, dword (pointer), char name[0x80], char event[0x80], then the condition:
byte, byte type, then length-prefixed strings (dword len incl NUL) and dword numbers."""
import os, re, struct, sys
src = sys.argv[1]
def cstr(b): return b.split(b"\0", 1)[0].decode("latin-1")
for n in sorted(os.listdir(src)):
    d = open(os.path.join(src, n), "rb").read()
    print("==", n, "header", struct.unpack_from("<5I", d, 0))
    # a record name starts 8 bytes after its kind dword; find via the 4-byte pointer pattern before names
    for m in re.finditer(rb"[\x20-\x7e]{3,}", d):
        s = m.start()
        if s < 8 or d[s-1] == 0: continue   # names are preceded by a pointer (non-zero byte)
        kind = struct.unpack_from("<I", d, s-8)[0]
        name = cstr(d[s:s+0x80]); ev = cstr(d[s+0x80:s+0x100])
        c = d[s+0x100:s+0x100+0x40]
        # pull length-prefixed strings and dwords from the condition area
        args, i = [], 2
        while i + 4 <= len(c):
            L = struct.unpack_from("<I", c, i)[0]
            if 1 < L < 40 and i+4+L <= len(c) and c[i+4+L-1] == 0 and all(32 <= x < 127 for x in c[i+4:i+4+L-1]):
                args.append(c[i+4:i+4+L-1].decode()); i += 4+L
                if i + 4 <= len(c): args.append(struct.unpack_from("<I", c, i)[0]); i += 4
            else: i += 1
        if len(c) < 2: print("  kind=%#x (end) %s" % (kind, name)); continue
        print("  kind=%#x type=%02x %-26s -> %-28s %s" % (kind, c[1], name, ev, args))
