"""Sea Dogs text audit: finds likely typos, pasted-in text and broken dialogue structure.

Usage: python -I tools/audit_text.py <game folder> <report file>

Reads only. Dialogue: the game copies the text of RESOURCE/INI/DIALOGS/*.d over RESOURCE/DIALOGS/*.d
at start-up but keeps the links (flags, targets) of RESOURCE/DIALOGS, so the text is checked in
INI/DIALOGS and the structure in both.
"""
import os
import re
import sys
from collections import Counter, defaultdict

GAME, OUT = sys.argv[1], sys.argv[2]
RES = os.path.join(GAME, "RESOURCE")
out = []


def say(s=""):
    out.append(s)


def read(p):
    return open(p, "rb").read().decode("cp1252", "replace")


# ---- the text, as (where, text) pieces ---------------------------------------------------------
TAG = re.compile(r"<([NTLA]) ?(.*?)>", re.S)


def parse_d(p):
    """-> list of (tag, value, line) and the stray text outside tags"""
    s = read(p)
    items, stray, pos = [], [], 0
    for m in TAG.finditer(s):
        gap = s[pos:m.start()]
        if gap.strip():
            stray.append((s.count("\n", 0, pos) + 1, gap.strip()))
        items.append((m.group(1), m.group(2), s.count("\n", 0, m.start()) + 1))
        pos = m.end()
    if s[pos:].strip():
        stray.append((s.count("\n", 0, pos) + 1, s[pos:].strip()))
    return items, stray, s


pieces = []          # (where, text)
D_INI = os.path.join(RES, "INI", "DIALOGS")
D_RUN = os.path.join(RES, "DIALOGS")
dfiles = sorted(f for f in os.listdir(D_INI) if f.endswith(".d"))
parsed_ini, parsed_run = {}, {}
for f in dfiles:
    parsed_ini[f] = parse_d(os.path.join(D_INI, f))
    if os.path.exists(os.path.join(D_RUN, f)):
        parsed_run[f] = parse_d(os.path.join(D_RUN, f))
    node = "?"
    for tag, val, line in parsed_ini[f][0]:
        if tag == "N":
            node = val.strip()
        elif tag == "T":
            pieces.append(("INI/DIALOGS/%s line %d (%s)" % (f, line, node), val))

REC = os.path.join(RES, "TEXTS", "RECORDS")
for f in sorted(os.listdir(REC)):
    pieces.append(("TEXTS/RECORDS/" + f, read(os.path.join(REC, f))))

ENG = os.path.join(RES, "TEXTS", "ENGLISH")
for d, _, fs in os.walk(ENG):
    for f in sorted(fs):
        p = os.path.join(d, f)
        rel = os.path.relpath(p, RES).replace("\\", "/")
        if f.lower().endswith(".ini"):
            for i, line in enumerate(read(p).splitlines(), 1):
                m = re.match(r"\s*([^=/;\[]+?)\s*=\s*(.*)", line)
                if m and re.search(r"[a-z]{3}", m.group(2)):
                    pieces.append(("%s line %d (%s)" % (rel, i, m.group(1)), m.group(2)))
        else:
            pieces.append((rel, read(p)))

say("Sea Dogs text audit (%d pieces of text)" % len(pieces))

# ---- 1. dialogue structure ---------------------------------------------------------------------
say("\n== 1. Dialogue structure ==")


def structure(name, items):
    nodes, links, probs = [], [], []
    for tag, val, line in items:
        if tag == "N":
            nodes.append(val.strip())
        elif tag == "L":
            parts = [x.strip() for x in val.split(",")]
            links.append((parts, line))
    for n, c in Counter(nodes).items():
        if c > 1:
            probs.append("node %s defined %d times" % (n, c))
    known = set(nodes) | {"exit"}
    for parts, line in links:
        if len(parts) != 4:
            probs.append("line %d: link with %d fields: %s" % (line, len(parts), ",".join(parts)))
        elif parts[3] not in known:
            probs.append("line %d: link %s goes to missing node %s" % (line, parts[0], parts[3]))
    targets = {p[3] for p, _ in links if len(p) == 4}
    for n in nodes[1:]:
        if n not in targets:
            probs.append("node %s is never linked to (unreachable)" % n)
    # each node should have text; each link should have text
    last = None
    for tag, val, line in items:
        if tag in "NL":
            if last and last[0] in "NL" and not last[2]:
                probs.append("line %d: %s %s has no text" % (last[3], {"N": "node", "L": "link"}[last[0]], last[1]))
            last = [tag, val.split(",")[0].strip(), False, line]
        elif tag == "T" and last:
            last[2] = True
            if not val.strip():
                probs.append("line %d: empty text" % line)
    return probs


bad = 0
for f in dfiles:
    for which, parsed in (("INI/DIALOGS", parsed_ini.get(f)), ("DIALOGS", parsed_run.get(f))):
        if not parsed:
            continue
        items, stray, _ = parsed
        probs = structure(f, items)
        for line, txt in stray:
            probs.append("line %d: text outside any tag: %r" % (line, txt[:80]))
        if probs:
            bad += 1
            say("%s/%s:" % (which, f))
            for p in probs:
                say("   " + p)
    # INI text vs DIALOGS structure: the game merges them, so they must line up
    if f in parsed_run:
        a = [t for t, _, _ in parsed_ini[f][0]]
        b = [t for t, _, _ in parsed_run[f][0]]
        if a != b:
            say("MISMATCH %s: INI/DIALOGS has tags %s, DIALOGS %s" % (f, "".join(a)[:60], "".join(b)[:60]))
missing = sorted(set(os.listdir(D_RUN)) ^ set(os.listdir(D_INI)))
if missing:
    say("files in only one of DIALOGS / INI/DIALOGS: %s" % ", ".join(missing))
say("(%d dialogue files with structural findings)" % bad)

# ---- 2. ship / goods descriptions: wrong item, pasted-in text ----------------------------------
say("\n== 2. Descriptions: does each describe its own item? ==")
GOODS = os.path.join(ENG, "GOODS")
names = {}
for d, _, fs in os.walk(GOODS):
    for f in fs:
        if f.lower().endswith(".nme"):
            names[os.path.join(d, f[:-4])] = read(os.path.join(d, f)).strip()
for base, nm in sorted(names.items()):
    tp = base + ".txt"
    if not os.path.exists(tp):
        continue
    txt = read(tp)
    rel = os.path.relpath(tp, RES).replace("\\", "/")
    folder = os.path.dirname(base)
    others = {n for b, n in names.items() if os.path.dirname(b) == folder and n != nm and len(n) > 3}
    mentioned = sorted(n for n in others if re.search(r"\b%s\b" % re.escape(n), txt) and
                       not re.search(r"\b%s\b" % re.escape(n), nm))
    own = re.search(r"\b%s\b" % re.escape(nm.split()[-1]), txt, re.I)
    flags = []
    if mentioned:
        flags.append("mentions other items: " + ", ".join(mentioned))
    if not own:
        flags.append("never names its own item (%s)" % nm)
    if flags:
        say("%s (%s): %s" % (rel, nm, "; ".join(flags)))
        say("   " + txt.strip()[:400])

# sentences that appear in more than one file (copy/paste)
say("\n== 3. Sentences repeated across different files (possible paste) ==")
sent_where = defaultdict(set)
for where, txt in pieces:
    for s in re.split(r"(?<=[.!?])\s+", txt):
        s = s.strip()
        if len(s) > 60:
            sent_where[s].add(where.split(" line ")[0])
for s, ws in sorted(sent_where.items(), key=lambda x: -len(x[1])):
    if len(ws) > 1 and any("GOODS" in w for w in ws):
        say("%d files: %s\n   %s" % (len(ws), ", ".join(sorted(ws))[:300], s[:200]))

# ---- 4. typos ----------------------------------------------------------------------------------
say("\n== 4. Likely typos ==")
COMMON = {  # common English misspellings -> correction
    "accomodate": "accommodate", "accomodation": "accommodation", "acheive": "achieve",
    "adress": "address", "agressive": "aggressive", "alot": "a lot", "apparant": "apparent",
    "arguement": "argument", "begining": "beginning", "beleive": "believe", "belive": "believe",
    "calender": "calendar", "commited": "committed", "concious": "conscious", "definately": "definitely",
    "dissapear": "disappear", "dissapoint": "disappoint", "embarass": "embarrass", "enviroment": "environment",
    "existance": "existence", "familar": "familiar", "finaly": "finally", "foriegn": "foreign",
    "freind": "friend", "goverment": "government", "gaurd": "guard", "grammer": "grammar",
    "harrass": "harass", "immediatly": "immediately", "independant": "independent", "interupt": "interrupt",
    "knowlege": "knowledge", "liason": "liaison", "libary": "library", "lisence": "licence",
    "maintainance": "maintenance", "manuever": "manoeuvre", "millenium": "millennium", "mischevious": "mischievous",
    "neccessary": "necessary", "necessery": "necessary", "noticable": "noticeable", "occassion": "occasion",
    "occured": "occurred", "occurence": "occurrence", "persue": "pursue", "posession": "possession",
    "prefered": "preferred", "propoganda": "propaganda", "publically": "publicly", "realy": "really",
    "reccomend": "recommend", "recieve": "receive", "refered": "referred", "relevent": "relevant",
    "religous": "religious", "remeber": "remember", "rythm": "rhythm", "seige": "siege", "sieze": "seize",
    "seperate": "separate", "sucess": "success", "succesful": "successful", "supercede": "supersede",
    "suprise": "surprise", "tommorow": "tomorrow", "tommorrow": "tomorrow", "tounge": "tongue",
    "truely": "truly", "untill": "until", "wierd": "weird", "wich": "which", "wiht": "with",
    "teh": "the", "thier": "their", "recieved": "received", "beggining": "beginning", "acording": "according",
    "agression": "aggression", "carribean": "Caribbean", "carribbean": "Caribbean", "caribean": "Caribbean",
    "pirat": "pirate", "captian": "captain", "capitan": "captain", "governer": "governor", "gouvernor": "governor",
    "dissappear": "disappear", "beatiful": "beautiful", "beautifull": "beautiful", "wont": "won't",
    "dont": "don't", "didnt": "didn't", "cant": "can't", "isnt": "isn't", "doesnt": "doesn't",
    "wasnt": "wasn't", "couldnt": "couldn't", "wouldnt": "wouldn't", "shouldnt": "shouldn't", "im": "I'm",
    "youre": "you're", "theyre": "they're", "thats": "that's", "whats": "what's", "lets go": "let's go",
    "loose": "lose (if the verb)", "shure": "sure", "allright": "all right", "alright": "all right?",
    "cannonballs": None,
}
PATTERNS = [
    (r"\b(\w+) \1\b", "doubled word"),
    (r"(?<!\.)\.\.(?!\.)", "two full stops"),
    (r" [,.;:!?](?!\.)", "space before punctuation"),
    (r"[a-z][.!?][A-Z][a-z]", "no space after a sentence"),
    (r"[a-z],[A-Za-z]", "no space after a comma"),
    (r"\b(faster|slower|better|worse|more|less|larger|smaller|bigger|stronger|weaker|heavier|lighter|"
     r"rather|other|greater|higher|lower|older|younger|earlier|later|cheaper) then\b", "'then' for 'than'"),
    (r"\bit's (own|hull|crew|guns|speed|cargo|sails|deck|size|design|range)\b", "'it's' for 'its'"),
    (r"\bits (a|an|the|not|been|time|true|too|very|only|all|so)\b", "'its' for 'it's'"),
    (r"\bshould of\b|\bwould of\b|\bcould of\b", "'of' for 'have'"),
    (r"\b(a) ([aeiouAEIOU]\w+)", "'a' before a vowel"),
    (r"\b(an) ([b-df-hj-np-tv-zB-DF-HJ-NP-TV-Z]\w+)", "'an' before a consonant"),
    (r"\b(your|you) (welcome)\b", "'your welcome'"),
    (r"\bloose\b", "'loose' (lose?)"),
    (r"\b(there|their|they're) (ship|ships|crew|captain|guns|gold)\b", "there/their"),
]
A_OK = re.compile(r"^(one|once|unique|university|use|used|useful|usual|usually|utopia|uniform|union|unit|"
                  r"united|euro|ewe|uniq|user|usurer|eu)", re.I)
AN_OK = re.compile(r"^(hour|honest|honou?r|heir|herb)", re.I)

words = Counter()
word_where = defaultdict(list)
for where, txt in pieces:
    for w in re.findall(r"[A-Za-z][a-z']+", txt):
        lw = w.lower().strip("'")
        words[lw] += 1
        if len(word_where[lw]) < 3:
            word_where[lw].append(where)

hits = []
for where, txt in pieces:
    for w in re.findall(r"[A-Za-z']+", txt):
        lw = w.lower()
        if lw in COMMON and COMMON[lw]:
            hits.append((where, "%s -> %s" % (w, COMMON[lw]), txt))
    for pat, what in PATTERNS:
        for m in re.finditer(pat, txt):
            if what == "'a' before a vowel" and A_OK.match(m.group(2)):
                continue
            if what == "'an' before a consonant" and not AN_OK.match(m.group(2)):
                pass
            elif what == "'an' before a consonant":
                continue
            if what == "doubled word" and m.group(1).lower() in ("ha", "no", "yes", "very", "that", "had", "is"):
                continue
            a, b = max(0, m.start() - 40), min(len(txt), m.end() + 40)
            hits.append((where, what + ": ..." + txt[a:b].replace("\n", " ") + "...", None))
for where, what, _ in hits:
    say("%s: %s" % (where, what))
say("(%d)" % len(hits))

# rare words one letter away from a common word
say("\n== 5. Rare words close to a common one (review: many are names) ==")
common = {w for w, c in words.items() if c >= 4 and len(w) >= 4}
by_len = defaultdict(list)
for w in common:
    by_len[len(w)].append(w)


def close(a, b):
    if a == b:
        return False
    if len(a) == len(b):
        d = [i for i in range(len(a)) if a[i] != b[i]]
        return len(d) == 1 or (len(d) == 2 and d[1] == d[0] + 1 and a[d[0]] == b[d[1]] and a[d[1]] == b[d[0]])
    if abs(len(a) - len(b)) == 1:
        s, l = (a, b) if len(a) < len(b) else (b, a)
        for i in range(len(l)):
            if l[:i] + l[i + 1:] == s:
                return True
    return False


SUFFIX_OK = re.compile(r"(s|es|ed|d|ly|er|ers|ing|'s|y)$")
for w, c in sorted(words.items()):
    if c > 2 or len(w) < 5:
        continue
    cands = [x for n in (len(w) - 1, len(w), len(w) + 1) for x in by_len[n] if close(w, x)]
    cands = [x for x in cands if not (x.startswith(w) or w.startswith(x)) or not SUFFIX_OK.search(
        x[len(w):] if x.startswith(w) else w[len(x):])]
    if cands:
        say("%s (x%d) ~ %s   in %s" % (w, c, ", ".join(sorted(cands)[:3]), "; ".join(word_where[w])[:200]))

open(OUT, "w", encoding="utf-8").write("\n".join(out) + "\n")
print("report:", OUT, "lines:", len(out))
