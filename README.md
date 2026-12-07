# Sea Dogs widescreen fix (sdfix)

A fan patch for **Sea Dogs** (Akella, 2000) that runs it at modern widescreen resolutions, such as
2560x1440, on current Windows, and fixes a number of the game's own bugs. Made for, and tested with,
the GOG release (version 1.06).

**Download:** the latest release, [sdfix-1.0.zip](https://github.com/cyberpunkgothic/sea-dogs-widescreen/releases/latest).

## What it does

- Runs the game at your desktop resolution through dgVoodoo 2 (included), with no compatibility
  settings needed.
- Widescreen 3D ("Hor+"): you see more at the sides instead of losing the top and bottom.
- Menus, the travel map and other 2D screens scaled to the full screen height at 4:3; the travel
  map no longer goes black at widescreen resolutions.
- Cutscenes kept at 4:3, as made.
- Using the spyglass would cause the game engine to cull certain polygons to save on system
  resources. Enabling widescreen support made this more obvious, and it has been disabled, as it's
  no longer needed.
- Fast travel at sea fades smoothly to black and back, without letterbox bars.
- Voice cues at scene changes ("Hide your daughters, the captain's in port!") are heard in full.
- The game's fonts are included, and the logo movie still shows under dgVoodoo (which otherwise
  turns it black).
- Text fixes across the game, five corrected ship descriptions, and five broken conversation lines.
- Quest fixes: two payments that were never taken, a quest script the game couldn't read, and a
  letter that never appeared.

Every change, and why it was made, is listed in [patch/README.txt](patch/README.txt) (shipped as
sdfix-README.txt), along with installing, settings and removing it.

## This repository

- `proxy/` the fix itself: a ddraw.dll proxy in C (`sdfix.c`), built with MSVC Build Tools 2022
  (`build.bat`, 32-bit).
- `patch/` the release's README and settings file.
- `tools/` `apply_text_fixes.py` makes the text, script and item fixes from an extracted copy of the
  game; `make_dist.sh` assembles the release. The rest are read-only tools for the game's script
  and data formats, used for the audits.
- `docs/` the text and quest-script audits.

The game's files, the fonts and dgVoodoo aren't in this repository; the release zip includes the
files it needs.

## Licence

MIT (see [LICENSE.txt](LICENSE.txt)), for the fix's own code and text. dgVoodoo 2 is by Dege
(http://dege.fw.hu/), included unmodified in the release under its redistribution terms. Sea Dogs is
(c) Akella.

Written with the help of Claude (Anthropic).
