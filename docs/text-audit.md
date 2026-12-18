# Sea Dogs (GOG 1.06): text audit

Checked by `tools/audit_text.py` (read-only; full output in `.tmp/audit/report.txt`), then by hand.
Status: all fixes below applied by `tools/apply_text_fixes.py` (the developer approved; nbarka left as is).
Paths are under `RESOURCE/`. Dialogue text fixes go in `INI/DIALOGS/*.d`, because the game copies
that text over `DIALOGS/*.d` at start-up.

## 1. Critical: the Heavy War Galleon fix is in a file the game never reads

`WORLDS/Ships.idf` names the type `nwargaleon` (one L), so the game shows
`TEXTS/ENGLISH/GOODS/SHIPS/nwargaleon.txt`. That file still has the War Galleon text pasted in partway
through. The corrected text is in `nwargalleon.txt` (two Ls), which nothing loads.
The other four fixes (barque = Lugger, fgaleon, nfgaleon and wargalleon) are in the files the game uses.

**Decided:** the fix ships as `nwargaleon.txt`, and `nwargalleon.txt` is dropped from the patch.

## 2. Broken dialogue (these show up in game)

| File (INI/DIALOGS) | Problem | Proposed fix |
|---|---|---|
| theodore_first.d, line 33 | Reply written `<Perfect. …>`, missing `T `, so link_4_2 shows no text | `<T Perfect. …>` |
| bertram michaelson_common.d, line 69 | `I will. Goodbye!` sits outside any tag | `<T I will. Goodbye!>` |
| ricardo ferrer de mercadal_common.d, line 561 | Exit reply after "Hasta luego, Senor Nicolas!" reads `cc` | `<T Goodbye, Excellency.>` (how the player addresses him elsewhere) |
| Old Fencer_first.d, line 52 | Stray `]` after a tag | Remove it |
| jean neuville_common.d | node_cof_4 has no text (the player's "Goodbye!" follows it) | `Splendid! A pleasure doing business with you, m'sieur.` (it follows the player agreeing the deal) |
| maurikio camentata_common.d, line 226 | link_camentales_9_2 has no text | Leave: the node can't be reached |

Left alone:
- chest_empty and chest_open are empty by design.
- Unreachable nodes in about nine files are cut content.

## 3. Pasted or copied descriptions

- **nbarka.txt** begins with the Barque's opening sentence.
- **Shark Island** and **Gray Sails** have identical text, and Skullshores is a near-copy.
  - There is no source for the real lore, so I'd report these and not rewrite them.

## 4. Typos

**Ship descriptions (TEXTS/ENGLISH/GOODS/SHIPS)**

- Bilander: "Its has weak guns and small crew complement"
- VFrigat, bark, battleship, pinas, warship: manueverab-
- bark: accomodate, "6rd class"
- corvette: accomodate
- barka: occassional
- battleship: "War Galleon.Once"
- brig: "plunder..", respectible
- caravel: recognizible, and no final full stop
- lineship: devestating
- nVFrigat: "it comes cost of"
- nfleit: "hull,and"
- pinas: "a one of", plus double spaces
- sloop: deisgned
- warship: versitile
- abrig: double space

The developer's own wargalleon.txt also has "accomodate". It's his text, so I'll only fix it if he says so.

**Other item text**

- knippel: devestating, "consists two"
- carpenter: occured
- Inachetla: jevels, plus "this way" written twice
- Sertificate.nme: "Marriage Sertificate"
- Brin_letter: Gristone
- Mercadal_to_Muntral: Guilabertur
- interface.ini: cremembers

**Dialogue (INI/DIALOGS)**

| Typo | File |
|---|---|
| enought | olaf ulsson_common |
| whhether | fake brin_captured |
| whatewer | francis dullarse_common |
| Tiime | padre ignacio_agreed |
| stength | olaf ulsson_big_menace |
| portreit | eugene huckster_first |
| pinnance | ronald the lawer_first, _meeting_again |
| scurvey | michel guttenshruge_first |
| goverment | english agent_common |
| Beltrops's | damien rotnie_first |
| Isla Bellena | guilabertus de muntral_common |
| of Iktal | john burtons_common |
| Montferrant | jean-paul brienne_common |
| "a a man", "you you" | fake montferrat_common, _surrender |
| "you you" | frederick - town guard_rum_take, josephine lodet_ring_give, olaf ulsson_common, Old Fencer_first |
| "take take" | hugo lumbermill_about_manowar |
| "in in your" | james callow_first_meeting, olaf ulsson_common |

**Quest records (*.rcd)**

| Typo | File |
|---|---|
| neessary | quest_4_second_part_no_rank |
| Archipeligo | S_the_ultimatum |
| Guillabertus | Inachetla_meeting_reported, Muntral_about_Olster |
| Manleu | Manlleu_about_Carla |
| Muguel / Qenda | Martos_about_Carla, Manlleu_about_Carla, plus 2 dialogues |
| Mauricio (elsewhere Maurikio) | Camentata_letter_refused |

## 5. Deliberately not touched

- Accents and dialect (zince, 'arvest, shecret).
- Spanish and French phrases.
- American spellings.
- Shnyava, which is a real ship type.
- Ship-name lists (Saphire Dragon, Insolant and so on).
