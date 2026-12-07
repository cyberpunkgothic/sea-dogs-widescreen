"""Cross-checks the quest scripting of Sea Dogs. Read-only.
  python tools/check_actions.py <game folder> <decoded actions folder (tools/a_decode.py)>
Checks every reference in the action scripts (dialogue links, dialogues, quests, records, items,
goods, people, locations) and every <A action> in the dialogue against what exists."""
import os, re, sys, glob, collections

GAME, ACT = sys.argv[1], sys.argv[2]
R = os.path.join(GAME, "RESOURCE")
low = lambda s: s.lower()

def strings(path):
    return [m.group().decode("latin-1") for m in re.finditer(rb"[\x20-\x7e]{2,}", open(path, "rb").read())]

def idf_values(path, key):
    s = strings(path)
    return {s[i + 1] for i in range(len(s) - 1) if re.fullmatch(r".{0,3}" + key, s[i]) and not s[i].endswith("_" + key)}

# --- dialogue files: nodes and links (the structure the game links into comes from DIALOGS) ---
dlg = {}
for p in glob.glob(os.path.join(R, "DIALOGS", "*.d")):
    t = open(p, encoding="latin-1").read()
    nodes, cur = {}, None
    for m in re.finditer(r"<([NL]) ([^,>]+)", t):
        if m.group(1) == "N":
            cur = m.group(2).strip(); nodes.setdefault(low(cur), set())
        elif cur:
            nodes[low(cur)].add(low(m.group(2).strip()))
    dlg[low(os.path.basename(p)[:-2])] = nodes

dlg_actions = collections.defaultdict(set)   # action name -> dialogue files using it
for p in glob.glob(os.path.join(R, "DIALOGS", "*.d")):
    for a in re.findall(r"<A ([^>]*)>", open(p, encoding="latin-1").read()):
        dlg_actions[a.strip()].add(os.path.basename(p))

actions = {low(os.path.basename(p)[:-6]): p for p in glob.glob(os.path.join(ACT, "*.a.txt"))}
quests = {}
for p in glob.glob(os.path.join(R, "QUESTS", "*.ql")):
    d = open(p, "rb").read()
    names = set()
    for m in re.finditer(rb"[\x20-\x7e]{2,}", d):
        if m.start() >= 8 and d[m.start() - 1] != 0:
            names.add(low(m.group().decode("latin-1")))
    quests[low(os.path.basename(p)[:-3])] = names
records = {low(os.path.basename(p)[:-4]) for p in glob.glob(os.path.join(R, "TEXTS", "RECORDS", "*.rcd"))}
people = {low(os.path.basename(p)[:-4]) for p in glob.glob(os.path.join(R, "CHARACTERS", "*.mtx"))}
items = {low(x) for x in idf_values(os.path.join(R, "WORLDS", "Items.idf"), "name")}
goods = {low(x) for x in idf_values(os.path.join(R, "WORLDS", "Goods.idf"), "name")}
islands = {low(x) for x in idf_values(os.path.join(R, "WORLDS", "Islands.idf"), "name")} | \
    {low(os.path.basename(p)[:-4]) for p in glob.glob(os.path.join(R, "DGLMAPS", "*.dlm"))}
ships = {low(x) for x in idf_values(os.path.join(R, "WORLDS", "Ships.idf"), "name")}
places = {"street", "tavern", "townhall", "ship", "store", "shipyard"}

out = collections.defaultdict(list)
def bad(f, msg): out[f].append(msg)

for name, path in sorted(actions.items()):
    t = open(path, encoding="latin-1").read()
    f = os.path.basename(path)[:-4]
    if re.search(r"[^\t\r\n\x20-\x7e]", t):
        bad(f, "does not decode to text (damaged, or a different format)"); continue
    for ln in t.splitlines():
        if not ln.strip(): continue
        q = re.findall(r'"([^"]*)"', ln)
        for m in re.finditer(r'DLink "([^"]*)"', ln, re.I):
            parts = m.group(1).split(":")
            if len(parts) != 3: bad(f, "odd DLink %r" % m.group(1)); continue
            fl, nd, lk = (low(x.strip()) for x in parts)
            if fl not in dlg: bad(f, "DLink to a missing dialogue file: %r" % m.group(1))
            elif nd not in dlg[fl]: bad(f, "DLink to a missing node: %r" % m.group(1))
            elif lk not in dlg[fl][nd]: bad(f, "DLink to a link not in that node: %r" % m.group(1))
        m = re.search(r'Person "([^"]*)"', ln, re.I)
        person = m.group(1) if m else None
        if person and low(person) not in people: bad(f, "unknown person %r" % person)
        m = re.search(r'Dialog "([^"]*)"', ln, re.I)
        if m and person and low(person + "_" + m.group(1)) not in dlg:
            bad(f, "dialogue %r for %r has no file" % (m.group(1), person))
        m = re.search(r'Story_line "([^"]*)"(?:\s+Quest "([^"]*)")?', ln, re.I)
        if m:
            sl = low(m.group(1))
            if sl not in quests: bad(f, "unknown story line %r" % m.group(1))
            elif m.group(2) and low(m.group(2)) not in quests[sl]:
                bad(f, "story line %r has no quest %r" % (m.group(1), m.group(2)))
        for m in re.finditer(r'Record "([^"]*)"', ln, re.I):
            if low(m.group(1)) not in records: bad(f, "missing record %r" % m.group(1))
        for m in re.finditer(r'Item "([^"]*)"', ln, re.I):
            if low(m.group(1)) not in items: bad(f, "unknown item %r" % m.group(1))
        for m in re.finditer(r'Goods "([^"]*)"', ln, re.I):
            if low(m.group(1)) not in goods: bad(f, "unknown goods %r" % m.group(1))
        for m in re.finditer(r'Officer "([^"]*)"', ln, re.I):
            if low(m.group(1)) not in people: bad(f, "unknown officer %r" % m.group(1))
        for m in re.finditer(r'Location "([^"]*)"', ln, re.I):
            v = m.group(1)
            if low(v) == "void": continue
            isl, _, pl = v.partition(".")
            if low(isl) not in islands or low(pl) not in places: bad(f, "unknown location %r" % v)
        for m in re.finditer(r'(?:ADD|DELETE)\s+Item "money" "(\d+)"', ln, re.I):
            pass

# quest events and dialogue actions that have no script
qevents = set()
for p in glob.glob(os.path.join(R, "QUESTS", "*.ql")):
    d = open(p, "rb").read()
    for m in re.finditer(rb"[\x20-\x7e]{2,}", d):
        s = m.start()
        if s >= 8 and d[s - 1] != 0:
            ev = d[s + 0x80:s + 0x100].split(b"\0")[0].decode("latin-1")
            if ev: qevents.add(ev)
for a, fs in sorted(dlg_actions.items()):
    if low(a) not in actions: bad("(dialogue)", "<A %s> has no ACTIONS file (used in %s)" % (a, ", ".join(sorted(fs))))
for ev in sorted(qevents):
    if low(ev) not in actions: bad("(quests)", "event %r has no ACTIONS file" % ev)

# scripts nothing calls (dialogue <A>, quest events, or ... other scripts?)
called = {low(a) for a in dlg_actions} | {low(e) for e in qevents}
unused = sorted(n for n in actions if n not in called)

for f in sorted(out):
    print(f + ":")
    for m in out[f]: print("   " + m)
print("\n%d action scripts not called from dialogue or quests: %s" % (len(unused), ", ".join(unused)))
