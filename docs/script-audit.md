# Sea Dogs (GOG 1.06): quest script audit

Read-only check of the quest scripting (2026-12-07).

## Formats

- `RESOURCE/ACTIONS/*.a`: plain-text scripts (`SET_FOR`, `ADD`, `DELETE`, `LAUNCH`, `OPEN` and so on).
  - Each byte is rotated left by (its offset mod 8).
  - `tools/a_decode.py` decodes them.
- `RESOURCE/QUESTS/*.ql`: binary quest conditions.
  - Each record is: a kind dword, a pointer, a name (0x80 bytes), an event (0x80 bytes), then the condition.
  - The condition is a type byte, followed by length-prefixed strings and a dword amount.
  - When a condition is met, the script named by the event runs.
  - `tools/ql_dump.py` lists them.
- `tools/check_actions.py` cross-checks every reference made by the scripts:
  - dialogue links (`file:node:link`), dialogues, story lines and quests;
  - records, items, goods, people and locations;
  - each dialogue `<A action>` and each quest event, which must have a script.

## Result

The scripting holds together well:
- All 508 dialogue links resolve.
- Every dialogue action and quest event has a script.
- Every amount a quest checks for matches the amount the following step takes.

## Real bugs

1. **FIXED (tools/apply_text_fixes.py, ITEM_ADD; tested in game 7 December 2026):** **"Brin's letter to Gritstone" never appears** (English storyline).
   - The fix appends the item to `Items.idf` (a 4-field record like Morton's letters: picture `letter`, text `Brin_letter`).
   - `Items.idf` layout: magic 0x00060499, record count, fields per record (4); each record is a field count, a 4-byte ID (unique, no known formula), then key/value pairs of 64-byte strings with a zero dword between pairs.
   - `E-Brin_warned.a` adds the item and `E_Gritstone_lineship.a` removes it.
   - `WORLDS/Items.idf` has no item by that name, so the player never gets the letter.
   - Its name and description files (`Brin_letter.nme/.txt`) exist, so this is an oversight, not a cut.
   - The quest doesn't check for the letter, so the quest still works; only the letter is missing.
2. **FIXED (tools/apply_text_fixes.py):** **Munito Hernando's 50-gold bribe is never taken** (English line, the Ordo lead).
   - The player says "here's your money", but `E_hernando_Ordo.a` takes no money.
3. **FIXED (tools/apply_text_fixes.py):** **Jeremy McMellon's 3000-gold payment is never taken** (pirate line).
   - Both "Here's your money" replies run `P_McMellon_paid.a`, which takes no money.
   - `P_3000_check` does make sure the player has 3000.

## Harmless (left alone)

- `Pablo_refused.a` is stored unencoded, so the game would read it as garbage. Nothing calls it.
  - It was meant for when Pablo Loco turns you away (Doctor Alumnus's herb quest, too low a reputation).
  - It would add the log entry "Pablo Loco refused to talk with me..." (`Pablo_refused.rcd`, which exists).
  - It would also switch Pablo to his `Grass_after` dialogue and Doctor Alumnus to `undone_second`.
  - The refusal replies (nodes 5 and 6 of Pablo's dialogue) have no action, so it never runs.
- `test_dima.a` and `test_quest_set.a` are developer test scripts. Nothing calls them.
- Some uncalled scripts point at dialogues that don't exist (cut content): `Gorrando_wait`, `Take_Gorrando`, `Spy_next_dialog`, `Remove_spy`, `remove_friend` and `Ultimatum_complete`.
- Some scripts are misnamed but do the right thing:
  - `Fickler_bought` is Bretier's sale.
  - `P_dOrange_captured` is the pirates' capture of Ballena.
  - `GA_Tendales_captured` is the French capture of Grand Avilia.
- Some quest records are misnamed: `check_50_gold` checks 100, which matches the priest's price, and `Check_134_linen` checks 133, which matches the 133 the player is given.
