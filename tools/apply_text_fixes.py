"""Builds patch/RESOURCE/ from game-original/RESOURCE/ with the approved text fixes
(see docs/text-audit.md). Every fix must match exactly the expected number of times,
or the script stops. Files are handled as bytes, so line endings stay as they are.

Dialogue fixes go into both RESOURCE/INI/DIALOGS (the text the game uses: it copies it
over RESOURCE/DIALOGS at start-up) and RESOURCE/DIALOGS, so the two stay in step.

Run from the project root:  python tools/apply_text_fixes.py
"""
import os, sys

SRC = "game-original/RESOURCE"
OUT = "patch/RESOURCE"
SHIPS = "TEXTS/ENGLISH/GOODS/SHIPS/"
GOODS = "TEXTS/ENGLISH/GOODS/"
REC = "TEXTS/RECORDS/"
DLG = "@"   # prefix: a dialogue file, fixed in INI/DIALOGS and DIALOGS

# (file, old, new[, count])
FIXES = [
    # --- ship descriptions ---
    (SHIPS + "Bilander.txt", "Its has weak guns and small crew", "It has weak guns and a small crew"),
    (SHIPS + "VFrigat.txt", "manueverability", "maneuverability"),
    (SHIPS + "abrig.txt", "best  harmonized", "best harmonized"),
    (SHIPS + "bark.txt", "accomodate", "accommodate"),
    (SHIPS + "bark.txt", "6rd class", "6th class"),
    (SHIPS + "bark.txt", "manueverability", "maneuverability"),
    (SHIPS + "barka.txt", "occassional", "occasional"),
    (SHIPS + "battleship.txt", "War Galleon.Once", "War Galleon. Once"),
    (SHIPS + "battleship.txt", "manueverable", "maneuverable"),
    (SHIPS + "brig.txt", "but  these", "but these"),
    (SHIPS + "brig.txt", "plunder.. A respectible", "plunder. A respectable"),
    (SHIPS + "caravel.txt", "recognizible", "recognizable"),
    (SHIPS + "caravel.txt", "against more modern ships", "against more modern ships."),
    (SHIPS + "corvette.txt", "accomodate", "accommodate"),
    (SHIPS + "lineship.txt", "devestating", "devastating"),
    (SHIPS + "nVFrigat.txt", "it comes cost of", "it comes at the cost of"),
    (SHIPS + "nfleit.txt", "hull,and", "hull, and"),
    (SHIPS + "pinas.txt", "is a one of", "is one of"),
    (SHIPS + "pinas.txt", "onboard  to", "onboard to"),
    (SHIPS + "pinas.txt", "combat  it", "combat it"),
    (SHIPS + "pinas.txt", "manueverability", "maneuverability"),
    (SHIPS + "sloop.txt", "The sloop is lightest ship deisgned", "The Sloop is the lightest ship designed"),
    (SHIPS + "warship.txt", "manueverability", "maneuverability"),
    (SHIPS + "warship.txt", "versitile", "versatile"),
    # --- other item texts ---
    (GOODS + "GOODS/knippel.txt", "consists two", "consists of two"),
    (GOODS + "GOODS/knippel.txt", "devestating", "devastating"),
    (GOODS + "OFFICERS/carpenter.txt", "occured", "occurred"),
    (GOODS + "ISLANDS/Inachetla.txt", "gold and jevels this way to English plantations this way",
                                      "gold and jewels to English plantations this way"),
    (GOODS + "ITEMS/Sertificate.nme", "Marriage Sertificate", "Marriage Certificate"),
    (GOODS + "ITEMS/Brin_letter.txt", "Gristone", "Gritstone"),
    (GOODS + "ITEMS/Mercadal_to_Muntral.txt", "Guilabertur", "Guilabertus"),
    ("TEXTS/ENGLISH/INI/interface.ini", "hire new cremembers", "hire new crew members"),
    # --- quest records (the log) ---
    (REC + "quest_4_second_part_no_rank.rcd", "When achieve the neessary", "When I achieve the necessary"),
    (REC + "S_the_ultimatum.rcd", "Archipeligo", "Archipelago"),
    (REC + "Inachetla_meeting_reported.rcd", "Guillabertus", "Guilabertus"),
    (REC + "Muntral_about_Olster.rcd", "Guillabertus", "Guilabertus"),
    (REC + "Manlleu_about_Carla.rcd", "Manleu", "Manlleu", 2),
    (REC + "Manlleu_about_Carla.rcd", "Miguel Qenda", "Miguel Quenda"),
    (REC + "Martos_about_Carla.rcd", "Muguel Quenda", "Miguel Quenda"),
    (REC + "Camentata_letter_refused.rcd", "Mauricio", "Maurikio"),
    (REC + "False_map_Beltrop_friend.rcd", "map,or", "map, or"),
    (REC + "quest_4_done.rcd", "warship . He", "warship. He"),
    (REC + "quest_4_second_part_2_no_money.rcd", "warship . But", "warship. But"),
    # --- dialogue: broken tags and missing lines ---
    (DLG + "theodore_first.d", "\r\n<Perfect. Thanks for the tip.", "\r\n<T Perfect. Thanks for the tip."),
    (DLG + "bertram michaelson_common.d", "exit>\r\nI will. Goodbye!", "exit>\r\n<T I will. Goodbye!>"),
    (DLG + "ricardo ferrer de mercadal_common.d", "<L link_promannowar_4_1,1,1,exit>\r\ncc",
                                                 "<L link_promannowar_4_1,1,1,exit>\r\n<T Goodbye, Excellency.>"),
    (DLG + "Old Fencer_first.d", "Want another hint, no?>]\r\n", "Want another hint, no?>\r\n"),
    (DLG + "jean neuville_common.d", "<N node_cof_4>\r\n\r\n",
                                     "<N node_cof_4>\r\n<T Splendid! A pleasure doing business with you, m'sieur.>\r\n"),
    # --- dialogue: typos ---
    (DLG + "olaf ulsson_common.d", "enought", "enough"),
    (DLG + "olaf ulsson_common.d", "in in your", "in your"),
    (DLG + "fake brin_captured.d", "whhether", "whether"),
    (DLG + "francis dullarse_common.d", "whatewer", "whatever"),
    (DLG + "padre ignacio_agreed.d", "Tiime", "Time"),
    (DLG + "olaf ulsson_big_menace.d", "stength", "strength"),
    (DLG + "eugene huckster_first.d", "portreit", "portrait"),
    (DLG + "ronald the lawer_first.d", "pinnance", "pinnace"),
    (DLG + "ronald the lawer_meeting_again.d", "pinnance", "pinnace"),
    (DLG + "michel guttenshruge_first.d", "scurvey", "scurvy"),
    (DLG + "damien rotnie_first.d", "Beltrops's", "Beltrop's"),
    (DLG + "guilabertus de muntral_common.d", "Isla Bellena", "Isla Ballena"),
    (DLG + "john burtons_common.d", "of Iktal", "of Itkal"),
    (DLG + "jean-paul brienne_common.d", "Montferrant", "Montferrat"),
    (DLG + "english agent_common.d", "goverment", "government"),
    (DLG + "fake montferrat_common.d", "for a a man", "for a man"),
    (DLG + "fake montferrat_common.d", "implore you you to", "implore you to"),
    (DLG + "fake montferrat_surrender.d", "for a a man", "for a man"),
    (DLG + "fake montferrat_surrender.d", "implore you you to", "implore you to"),
    (DLG + "hugo lumbermill_about_manowar.d", "take take a crack", "take a crack"),
    (DLG + "james callow_first_meeting.d", "quake in in your", "quake in your"),
    (DLG + "andrew shoo_first_hire.d", "be back . Good", "be back. Good"),
    (DLG + "arnau manlleu_common.d", "Miguel Qenda", "Miguel Quenda"),
    (DLG + "inquisitor_witch.d", "Miguel Qenda", "Miguel Quenda"),
    # --- dialogue: Pablo Loco's refusals never ran Pablo_refused (see ACTION_ENCODE); only in his
    #     first conversation, so a later refusal doesn't add the log entry again ---
    (DLG + "pablo loco_grass_first.d", "<L link_5_1,1,1,exit>\r\n<T ...>",
                                      "<L link_5_1,1,1,exit>\r\n<A Pablo_refused>\r\n<T ...>"),
    (DLG + "pablo loco_grass_first.d", "<L link_6_1,1,1,exit>\r\n<T ...>",
                                      "<L link_6_1,1,1,exit>\r\n<A Pablo_refused>\r\n<T ...>"),
]


# Quest scripts (RESOURCE/ACTIONS/*.a: text with byte i rotated left by i mod 8; see
# docs/script-audit.md): (script, line to add at the end)
ACTION_FIXES = [
    # "here's your money" to Munito Hernando, but the 50 gold was never taken
    ("E_hernando_Ordo", 'DELETE Item "money" "50"'),
    # "Here's your money" to Jeremy McMellon (both replies), but the 3000 gold was never taken
    ("P_McMellon_paid", 'DELETE Item "money" "3000"'),
]


# Scripts the developers left unscrambled, so the game reads them as garbage: scrambled as the rest.
# Pablo_refused: when Pablo Loco turns you away, adds the log entry and moves Pablo and Doctor
# Alumnus on to their follow-up conversations.
ACTION_ENCODE = ["Pablo_refused"]


# Items missing from WORLDS/Items.idf (see docs/script-audit.md): (name the scripts use, picture, text
# files' base name).  Brin's letter: E-Brin_warned gives it and E_Gritstone_lineship takes it, and its
# Brin_letter.nme/.txt exist, but it was never added, so it never showed up.
ITEM_ADD = [
    ("Brin's letter to Gritstone", "letter", "Brin_letter"),
]
ITEMS = "WORLDS/Items.idf"
IDF_MAGIC = 0x00060499


def idf_add(data, name, picture, text):
    """Appends an item (a 4-field record, laid out as the others) to Items.idf and counts it in."""
    import struct, zlib
    magic, count, nf = struct.unpack_from("<3I", data, 0)
    if magic != IDF_MAGIC or nf != 4:
        sys.exit(ITEMS + ": not as expected")
    ids, o = set(), 12
    for r in range(count):                       # (walk it: the records must end exactly at the end)
        n, rid = struct.unpack_from("<2I", data, o)
        if n != 4:
            sys.exit(ITEMS + ": record %d has %d fields" % (r, n))
        if data[o + 8 + 64:o + 8 + 128].split(b"\0")[0].lower() == name.lower().encode("latin-1"):
            sys.exit(ITEMS + ": already has " + name)
        ids.add(rid)
        o += 8 + n * 128 + (n - 1) * 4
    if o != len(data):
        sys.exit(ITEMS + ": records end at %d, file at %d" % (o, len(data)))
    rid = zlib.crc32(name.encode("latin-1"))     # (any number no other item has)
    while rid in ids:
        rid = (rid + 1) & 0xFFFFFFFF
    def s64(t):
        b = t.encode("latin-1")
        assert len(b) < 64
        return b + b"\0" * (64 - len(b))
    fields = [("name", name), ("class", "unclassified"), ("filename", picture), ("description", text)]
    rec = struct.pack("<2I", 4, rid) + (b"\0" * 4).join(s64(k) + s64(v) for k, v in fields)
    return struct.pack("<3I", magic, count + 1, nf) + data[12:] + rec


def rot(data, sign):
    return bytes(((b << (sign * i % 8)) | (b >> (8 - sign * i % 8))) & 0xFF for i, b in enumerate(data))


def main():
    if os.path.exists(OUT):
        sys.exit(OUT + " already exists: move it aside first")
    files = {}
    if ITEM_ADD:
        with open(os.path.join(SRC, ITEMS), "rb") as f:
            files[ITEMS] = f.read()
        for item in ITEM_ADD:
            files[ITEMS] = idf_add(files[ITEMS], *item)
    for name in ACTION_ENCODE:
        p = "ACTIONS/%s.a" % name
        with open(os.path.join(SRC, p), "rb") as f:
            text = f.read()
        if not text.startswith(b"SET_FOR ") or any(c > 126 for c in text):
            sys.exit("%s: not plain text as expected" % p)
        files[p] = rot(text, 1)
        assert rot(files[p], -1) == text
    for name, line in ACTION_FIXES:
        p = "ACTIONS/%s.a" % name
        with open(os.path.join(SRC, p), "rb") as f:
            text = rot(f.read(), -1)            # decode (rotate right)
        if not text.endswith(b"\n") or b"money" in text:
            sys.exit("%s: not as expected" % p)
        new = text + line.encode("latin-1") + b"\n"
        files[p] = rot(new, 1)                   # encode (rotate left)
        assert rot(files[p], -1) == new
    for fx in FIXES:
        path, old, new = fx[:3]
        count = fx[3] if len(fx) > 3 else 1
        paths = ["INI/DIALOGS/" + path[1:], "DIALOGS/" + path[1:]] if path.startswith(DLG) else [path]
        for p in paths:
            if p not in files:
                with open(os.path.join(SRC, p), "rb") as f:
                    files[p] = f.read()
            o, n = old.encode("latin-1"), new.encode("latin-1")
            found = files[p].count(o)
            if found != count:
                sys.exit("%s: %r found %d times, expected %d" % (p, old, found, count))
            files[p] = files[p].replace(o, n)
    for p, data in sorted(files.items()):
        dst = os.path.join(OUT, p)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        with open(dst, "wb") as f:
            f.write(data)
        print(p)
    print("%d fixes, %d files" % (len(FIXES), len(files)))


if __name__ == "__main__":
    main()
