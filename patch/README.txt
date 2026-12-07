Sea Dogs widescreen fix (sdfix) 1.0
===================================

A fan patch for Sea Dogs (Akella, 2000) that lets it run at modern widescreen resolutions,
such as 2560x1440, on current Windows.

Made for, and tested with, the GOG release (version 1.06). Other releases are untested.


What it does
------------

- Runs the game at your desktop resolution, through dgVoodoo 2 (included).
- Widescreen 3D: on screens wider than 4:3 you see more at the sides rather than losing
  picture at the top and bottom ("Hor+").
- Using the spyglass would cause the game engine to cull certain polygons to save on system
  resources. Enabling widescreen support made this more obvious, and it has been disabled, as
  it's no longer needed.
- Cutscenes stay framed as they were made (4:3, with black bars at the sides). Widening them
  shows the edges of the cutscene sets.
- Fast travel at sea fades smoothly to black and back, at the game's own pace, without the
  letterbox bars. (The original faded part of the way, then jumped to black, or with dgVoodoo
  froze on a dim picture, and jumped back in from half-dark.)
- Voice cues played as the scene changes, such as the greeting when you arrive in port ("Hide
  your daughters, the captain's in port!"), are heard in full. The game's fade-in on a scene
  change used to swallow their first second and a half.
- Menus, the travel map and the other 2D screens are shown at 4:3, centred and scaled to the
  full screen height, instead of sitting small in the top-left corner. The travel map no
  longer goes black or breaks at widescreen resolutions. The mouse works on all of them.
- The main menu's 3D pointer is the right size again.
- The Akella logo movie at start-up is still shown: running the game through dgVoodoo would
  otherwise turn it black.
- The game's three fonts are included and loaded automatically, so you don't need the CD or
  to install them into Windows. (The original game looked for them on the CD.)
- Corrected descriptions for five ships, which were misspelt, cut off or mixed up with other
  ships' text:
    barque.txt      (the Lugger)
    fgaleon.txt     (the Fast Galleon)
    nfgaleon.txt    (the Plated Fast Galleon)
    nwargaleon.txt  (the Heavy War Galleon: it had the War Galleon's text pasted into it)
    wargalleon.txt  (the War Galleon)
  The game's file names don't match the in-game ship names: barque.txt is the Lugger, while
  the in-game Barque uses a different file. The game never reads nwargalleon.txt (two Ls).
- Text fixes across the game: spelling mistakes in the ship, item and island descriptions,
  the captain's log and the dialogue, and five broken conversation lines that showed up
  blank or as stray characters (Theodore, Bertram Michaelson, Ricardo Ferrer de Mercadal,
  the old fencer and Jean Neuville).
- Quest script fixes: Munito Hernando's 50-gold bribe and Jeremy McMellon's 3000-gold payment
  are now actually taken when you hand them over, and Pablo Loco turning you away now adds its
  log entry and moves the herb quest's conversations on, as intended. Brin's letter to Gritstone
  (English storyline) now actually turns up among your items: the game gave it, but the item had
  never been added to the game's item list.
- No compatibility settings are needed: the fix makes the game DPI aware itself.


Installing
----------

1. If you want to be able to go back, back up these folders from your Sea Dogs folder (the
   patch replaces some of the files in them):
       RESOURCE\ACTIONS   RESOURCE\DIALOGS   RESOURCE\INI\DIALOGS   RESOURCE\TEXTS
       RESOURCE\WORLDS
2. Copy everything in this folder into your Sea Dogs folder (the one with ENGINE.exe), and
   let it replace the files already there.
3. Open engine.ini in the Sea Dogs folder with Notepad and set the resolution to your
   desktop's, for example:
       WINDOW_WIDTH 2560
       WINDOW_HEIGHT 1440
   Leave the colour depth (BPP) at 16.
4. Start the game as usual.

If you set compatibility options on ENGINE.exe yourself in the past (Properties >
Compatibility), you can turn them off; they shouldn't be needed.


Settings
--------

sdfix.ini, in the Sea Dogs folder, has the options, each explained in the file:

- [view] horplus     the widescreen 3D view (1), or the original crop (0)
- [view] cutscenes   4:3 (as made) or wide
- [view] spyglass    1 turns off the spyglass's culling; 0 is the original behaviour
- [view] fades       1 makes fast travel fade smoothly to black and back; 0 is the original
- [view] travelbars  0 drops fast travel's letterbox bars; 1 keeps them
- [sound] cues       1 lets scene-change voice cues play in full; 0 is the original behaviour
- [ui] width/height  the size the 2D screens are laid out at before scaling (0 turns it off)
- [movies] skip      1 skips the logo movies
- [compat] dpiaware  DPI awareness (leave at 1)
- [debug]            logging, for reporting problems

dgVoodoo's own settings are in dgVoodoo.conf. Its watermark is turned off there. You can also
edit them with dgVoodooCpl.exe from the dgVoodoo 2.87.6 download (link below).


Known issues
------------

- If something goes wrong, sdfix.log in the Sea Dogs folder lists what failed. Please include
  it with any report.


Removing it
-----------

Delete these from the Sea Dogs folder:
    ddraw.dll  D3DImm.dll  dgVoodoo.conf  sdfix.ini  sdfix.log  sdfix-README.txt
    sdfix-LICENSE.txt  the sdfix folder
and put your backed-up RESOURCE folders back. Then set engine.ini back to the
resolution you used before.


Every change, and why
---------------------

Display and running

- The fix's own ddraw.dll, with dgVoodoo 2 behind it.
  Why: at high resolutions such as 2560x1440, Windows' own old Direct3D fails to set up the
  game's 3D view (it only works up to about 1280x1024). dgVoodoo runs the game's DirectDraw and
  Direct3D on modern graphics instead. The fix's ddraw.dll sits in front of it to make the
  other changes below. The game also creates DirectDraw in a roundabout way (through COM),
  which the fix sends to dgVoodoo too.
- DPI awareness ([compat] dpiaware).
  Why: GOG's release relies on compatibility settings on ENGINE.exe, and without them the
  game failed at start-up ("Unidentified error"). Of those settings, the fix only needs DPI
  awareness (Windows leaving the game's scaling to it), and it sets that itself, so a plain
  install runs.
- Widescreen 3D ("Hor+", [view] horplus).
  Why: the game keeps the same view across the screen's width whatever its shape, so on a
  widescreen it cut picture off the top and bottom ("Vert-"). The fix widens the view instead,
  so the height stays as it was at 4:3 and you see more at the sides.
- Cutscenes kept at 4:3, with black bars at the sides ([view] cutscenes).
  Why: they were made for 4:3. Widened, they show the edges of the cutscene sets.
- The spyglass's culling is disabled ([view] spyglass).
  Why: using the spyglass would cause the game engine to cull certain polygons to save on
  system resources. Enabling widescreen support made this more obvious, and it has been
  disabled, as it's no longer needed. (Zooming in moved the near clipping plane, where 3D
  drawing starts, further out; the fix keeps the unzoomed one while zoomed.)
- Menus, the travel map and other 2D screens scaled to the full screen height, at 4:3 and
  centred ([ui] width/height).
  Why: the game draws them at a fixed size in pixels, in the top-left corner, so at high
  resolutions they were small. The travel map also went black or broke at widescreen
  resolutions. The mouse is mapped onto the scaled screens. The fix also stops a menu frame
  now and then flashing up unscaled.
- The main menu's 3D pointer is the right size.
  Why: the game sizes it from the real screen width, while the menu around it is drawn at
  4:3 size and scaled up, so it came out about 2.3 times too big.
- The fix draws the Akella logo movie itself ([movies] skip).
  Why: this isn't a bug in the original game, but one the fix would otherwise bring in. The
  game plays the movie through Windows' MCI, which draws it straight to the window. Under
  dgVoodoo's full-screen display that never shows, so the movie came out black.
- The game's three fonts are included (sdfix\fonts).
  Why: the game expects them on the CD or installed in Windows. The fix loads them for the
  game alone while it runs, so nothing is installed into Windows.

Fast travel at sea

- A smooth fade to black and back ([view] fades).
  Why: the game fades only about half way to black while its letterbox wipes in. It then
  copies the screen and shows that copy while the time passes. On Windows' own DirectDraw
  the copy came back black, so the screen jumped to black. With dgVoodoo the copy works, so
  the screen froze on a dim picture for three seconds. The fade back in started from
  half-dark too. The fix carries the game's fade on to black at the same rate it measures
  from the game's own fade, and fades back in from black at that rate.
- No letterbox bars ([view] travelbars).
  Why: the bars were mistaken for a cutscene's, so the view jumped to 4:3 and back, and the
  smooth fade-in outlasted them. The fix draws those frames at full height instead.

Sound

- Voice cues at scene changes are heard in full ([sound] cues).
  Why: on every scene change, the game mutes all sounds and fades them back in over about
  two seconds. Voice cues started at that moment, such as the greeting when you arrive in
  port, lost their first second and a half ("...the captain's in port!"). The fix lets a
  sound that has only just started keep the volume it was started at.

Ship descriptions (RESOURCE\TEXTS\ENGLISH\GOODS\SHIPS)

- Corrected descriptions for the Lugger (barque.txt), the Fast Galleon (fgaleon.txt), the
  Plated Fast Galleon (nfgaleon.txt), the War Galleon (wargalleon.txt) and the Heavy War
  Galleon (nwargaleon.txt), by cyberpunkgothic.
  Why: they had spelling mistakes and sentences cut off partway. The Lugger's broke off
  mid-word ("Even during these short voyages, the Lugger requiresIn late 16th century, the
  keg-like Galleons...") and ran on into the Armored Galleon's description. Its missing
  part was put back together from leftover game files with the same text. The Heavy War
  Galleon's had the War Galleon's text pasted into it partway through. Its file is spelt
  nwargaleon.txt (one L), because that's the file the game reads.

Spelling and wording fixes
  Why: they're mistakes in the game's text. Accents and dialect, Spanish and French phrases,
  American spellings and the ship-name lists were left as they are.

- Ships: Bilander "Its has weak guns and small crew" -> "It has weak guns and a small crew";
  VFrigat, bark, pinas and warship "manueverability" -> "maneuverability"; battleship
  "manueverable" -> "maneuverable"; bark and corvette "accomodate" -> "accommodate"; bark
  "6rd class" -> "6th class"; barka "occassional" -> "occasional"; battleship "War
  Galleon.Once" -> "War Galleon. Once"; brig "plunder.. A respectible" -> "plunder. A
  respectable"; caravel "recognizible" -> "recognizable", and the missing full stop at the
  end; lineship "devestating" -> "devastating"; nVFrigat "it comes cost of" -> "it comes at
  the cost of"; nfleit "hull,and" -> "hull, and"; pinas "is a one of" -> "is one of"; sloop
  "The sloop is lightest ship deisgned" -> "The Sloop is the lightest ship designed";
  warship "versitile" -> "versatile"; double spaces in abrig, brig and pinas.
- Items and islands: knippel "consists two" -> "consists of two" and "devestating" ->
  "devastating"; carpenter "occured" -> "occurred"; Inachetla "gold and jevels this way to
  English plantations this way" -> "gold and jewels to English plantations this way"; "Marriage
  Sertificate" -> "Marriage Certificate"; Brin's letter "Gristone" -> "Gritstone";
  Mercadal's letter "Guilabertur" -> "Guilabertus"; the crew screen "hire new cremembers" ->
  "hire new crew members".
- The captain's log: "When achieve the neessary" -> "When I achieve the necessary";
  "Archipeligo" -> "Archipelago"; "Guillabertus" -> "Guilabertus" (twice); "Manleu" ->
  "Manlleu"; "Miguel Qenda" and "Muguel Quenda" -> "Miguel Quenda"; "Mauricio" -> "Maurikio"
  (his name everywhere else); "map,or" -> "map, or"; "warship . He" and "warship . But" ->
  "warship. He" and "warship. But".
- Dialogue: Olaf Ulsson "enought" -> "enough", "in in your" -> "in your" and "stength" ->
  "strength"; fake Brin "whhether" -> "whether"; Francis Dullarse "whatewer" -> "whatever";
  Padre Ignacio "Tiime" -> "Time"; Eugene Huckster "portreit" -> "portrait"; Ronald the lawyer
  "pinnance" -> "pinnace" (twice); Michel Guttenshruge "scurvey" -> "scurvy"; Damien Rotnie
  "Beltrops's" -> "Beltrop's"; Guilabertus de Muntral "Isla Bellena" -> "Isla Ballena"; John
  Burtons "of Iktal" -> "of Itkal"; Jean-Paul Brienne "Montferrant" -> "Montferrat"; the
  English agent "goverment" -> "government"; fake Montferrat "for a a man" -> "for a man" and
  "implore you you to" -> "implore you to" (in two conversations); Hugo Lumbermill "take take
  a crack" -> "take a crack"; James Callow "quake in in your" -> "quake in your"; Andrew Shoo
  "be back . Good" -> "be back. Good"; Arnau Manlleu and the inquisitor "Miguel Qenda" ->
  "Miguel Quenda".

Broken conversation lines
  Why: these showed up in the game blank or as stray characters. Each dialogue fix is made in
  both RESOURCE\INI\DIALOGS and RESOURCE\DIALOGS, because the game copies the first over the
  second at start-up.

- Theodore: the reply "Perfect. Thanks for the tip." was missing its text tag, so it showed
  blank.
- Bertram Michaelson: "I will. Goodbye!" was outside any tag, so it showed blank.
- Ricardo Ferrer de Mercadal: the goodbye after "Hasta luego, Senor Nicolas!" read "cc". It's
  now "Goodbye, Excellency.", as the player addresses him elsewhere. (New line, written for
  the patch.)
- The old fencer: a stray "]" after one of his lines.
- Jean Neuville: his answer when you agree the deal was empty. It's now "Splendid! A pleasure
  doing business with you, m'sieur." (New line, written for the patch.)

Quest fixes (RESOURCE\ACTIONS, RESOURCE\WORLDS\Items.idf)

- Munito Hernando's 50-gold bribe for news of Ordo (English storyline) is now taken.
  Why: you say "here's your money", but the script never took any.
- Jeremy McMellon's 3000 gold for the revolution (pirate storyline) is now taken.
  Why: both replies where you hand it over said so, but the script never took any. The game
  already checked that you had the 3000.
- Pablo Loco turning you away from the herb quest now adds its log entry and moves Pablo
  and Doctor Alumnus on to their follow-up conversations.
  Why: the script for it was stored unscrambled, unlike every other quest script, so the
  game couldn't read it. Nothing ran it either: his refusals now do, in his first herb
  conversation only, so the log entry isn't added twice.
- Brin's letter to Gritstone (English storyline) now turns up among your items.
  Why: the quest gives it to you and later takes it, and its name and text files exist, but
  it was never added to the game's item list, so nothing appeared. The item list now has it
  as its last entry, so the existing items keep their places.


Credits
-------

- dgVoodoo 2.87.6 by Dege, included unmodified under its redistribution terms (its DDraw.dll
  is in sdfix\dgVoodoo\ as dgddraw.dll, so it can sit behind the fix's own ddraw.dll):
  http://dege.fw.hu/
- The game's fonts (log-russ, log-russ-italic, seawolf), as used by the original game.
- The fix and the text corrections by cyberpunkgothic.
- Sea Dogs is (c) Akella. Apart from the corrected text, quest script and item list
  files, the patch contains none of the game's own files.

The fix was written with the help of Claude (Anthropic).


Licence
-------

The fix is under the MIT licence (sdfix-LICENSE.txt): you're free to use, change and share it, as long
as the copyright notice and licence stay with it. Its source code is in sdfix-1.0-source.zip,
released alongside this one. The licence doesn't cover the dgVoodoo files, the fonts or the game.
