"""TEST ONLY, never shipped: writes a new-game start script (ACTIONS/add_medallion.a) into a test
copy of the game that sets up the three fixed quest scripts for testing straight away.

At the start of a new game you then have 5000 extra gold, and:
  - in his shop at Gray Sails: Munito Hernando, with "I need information about a man named Ordo" and the 50-gold
    bribe ("here's your money") already open: E_hernando_Ordo should take 50 gold
  - Highrock street: Pablo Loco on his herb conversation (grass_first): either refusal should add the
    "Pablo_refused" log entry, and he should then be on his follow-up conversation
  - Highrock tavern: Jeremy McMellon on his "third" conversation with "Yes. Here is the money" open:
    P_McMellon_paid should take 3000 gold

Run from the project root:  python tools/make_quest_test.py game-test
(the original start script is kept as add_medallion.a.orig beside it, and put back with --undo)
"""
import os, sys, shutil

LINES = [
    'ADD Item "money" "5000"',
    'ADD Item "Brin\'s letter to Gritstone" "1"',     # (the item added to Items.idf: as E-Brin_warned gives it)
    # (Munito stays in his shop at Gray Sails: moved to Highrock's street or tavern, he didn't show up)
    'SET State "1" DLink "Munito Hernando_common:node_quest:link_ordo"',
    'SET State "1" DLink "Munito Hernando_common:node_ordo_1:link_ordo_1_1"',
    'SET_FOR Person "Pablo Loco" Location "Highrock.street"',
    'SET_FOR Person "Pablo Loco" Dialog "Grass_first"',
    'SET_FOR Person "Jeremy McMellon" Location "Highrock.tavern"',
    'SET_FOR Person "Jeremy McMellon" Dialog "Third"',
    'SET State "1" DLink "Jeremy McMellon_Third:node_1:link_1_1"',
]


def rot(data, sign):
    return bytes(((b << (sign * i % 8)) | (b >> (8 - sign * i % 8))) & 0xFF for i, b in enumerate(data))


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    path = os.path.join(sys.argv[1], "RESOURCE", "ACTIONS", "add_medallion.a")
    orig = path + ".orig"
    if "--undo" in sys.argv:
        shutil.move(orig, path)
        print("put back", path)
        return
    if os.path.exists(orig):
        sys.exit(orig + " already exists: the test script is in (use --undo first)")
    with open(path, "rb") as f:
        data = f.read()
    text = rot(data, -1)
    if not text.startswith(b"ADD Item") or b"Medallion" not in text:
        sys.exit(path + ": not the expected start script")
    if not text.endswith(b"\n"):
        text += b"\n"
    new = text + "".join(l + "\n" for l in LINES).encode("latin-1")   # (the game's scripts use LF)
    shutil.copy2(path, orig)
    with open(path, "wb") as f:
        f.write(rot(new, 1))
    print(new.decode("latin-1"))
    print("written", path)


if __name__ == "__main__":
    main()
