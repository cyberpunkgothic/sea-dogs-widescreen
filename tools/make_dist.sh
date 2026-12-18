#!/bin/sh
# Assembles the release folder dist/sdfix-1.0/ (and a zip of it) from the built proxy, the patch
# files, dgVoodoo 2 (unmodified) and the developer's ship description fixes.
# Run from Git Bash after proxy/build.bat.
set -e
cd "$(dirname "$0")/.."
V=1.0
OUT=dist/sdfix-$V
DGV=tools/dgVoodoo2
SHIPS=patch/ships                       # (cyberpunkgothic's corrected ship descriptions)

if [ -e "$OUT" ]; then echo "$OUT already exists: remove it first"; exit 1; fi
mkdir -p "$OUT/sdfix/dgVoodoo" "$OUT/sdfix/fonts" "$OUT/RESOURCE/TEXTS/ENGLISH/GOODS/SHIPS"

cp proxy/ddraw.dll "$OUT/"
cp "$DGV/MS/x86/DDraw.dll" "$OUT/sdfix/dgVoodoo/dgddraw.dll"
cp "$DGV/MS/x86/D3DImm.dll" "$OUT/"
sed 's/^dgVoodooWatermark\( *\)= true/dgVoodooWatermark\1= false/' "$DGV/dgVoodoo.conf" > "$OUT/dgVoodoo.conf"
cp patch/fonts/*.ttf "$OUT/sdfix/fonts/"
# the text fixes (made by tools/apply_text_fixes.py), then the developer's rewritten ship texts
[ -d patch/RESOURCE ] || { echo "patch/RESOURCE missing: run tools/apply_text_fixes.py"; exit 1; }
cp -r patch/RESOURCE/. "$OUT/RESOURCE/"
for f in barque fgaleon nfgaleon wargalleon; do
    cp "$SHIPS/$f.txt" "$OUT/RESOURCE/TEXTS/ENGLISH/GOODS/SHIPS/"
done
# the game reads the Heavy War Galleon's text from nwargaleon.txt (one L; see WORLDS/Ships.idf)
cp "$SHIPS/nwargalleon.txt" "$OUT/RESOURCE/TEXTS/ENGLISH/GOODS/SHIPS/nwargaleon.txt"
# (Windows line endings for the text files players open in Notepad)
sed 's/\r*$/\r/' patch/sdfix.ini > "$OUT/sdfix.ini"
# (sdfix- names: the game folder has its own readme.txt, and as Windows ignores case, README.txt replaced it)
sed 's/\r*$/\r/' patch/README.txt > "$OUT/sdfix-README.txt"
sed 's/\r*$/\r/' LICENSE.txt > "$OUT/sdfix-LICENSE.txt"

# the source zip: the proxy's source and build files, the release texts and this script
SRC=dist/sdfix-$V-source
mkdir -p "$SRC/proxy" "$SRC/patch" "$SRC/tools"
cp proxy/sdfix.c proxy/ddraw.def proxy/build.bat "$SRC/proxy/"
cp patch/sdfix.ini patch/README.txt "$SRC/patch/"
cp tools/make_dist.sh tools/apply_text_fixes.py "$SRC/tools/"
# (the read-only analysis tools behind the audits, and the quest test set-up)
cp tools/audit_text.py tools/a_decode.py tools/ql_dump.py tools/ql_strings.py tools/check_actions.py \
   tools/idf_dump.py tools/make_quest_test.py "$SRC/tools/"
mkdir -p "$SRC/docs" && cp docs/text-audit.md docs/script-audit.md "$SRC/docs/"
cp LICENSE.txt "$SRC/"

# checks: dgVoodoo files byte-identical, watermark off, fonts present
cmp "$DGV/MS/x86/DDraw.dll" "$OUT/sdfix/dgVoodoo/dgddraw.dll"
cmp "$DGV/MS/x86/D3DImm.dll" "$OUT/D3DImm.dll"
grep -q '^dgVoodooWatermark *= false' "$OUT/dgVoodoo.conf"
[ "$(ls "$OUT/sdfix/fonts" | wc -l)" -eq 3 ]

(cd dist && powershell -NoProfile -Command "Compress-Archive -Path 'sdfix-$V' -DestinationPath 'sdfix-$V.zip' -Force; Compress-Archive -Path 'sdfix-$V-source' -DestinationPath 'sdfix-$V-source.zip' -Force")
find "$OUT" "$SRC" -type f | sort
ls -l "dist/sdfix-$V.zip" "dist/sdfix-$V-source.zip"
