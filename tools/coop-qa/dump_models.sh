#!/usr/bin/env bash
# Lists the character skin meshes and animation files of the Asset Pack and the text strings
# (bone names) found in a few of them.  Text reports only; nothing from the pack is published.
# usage: dump_models.sh <report-dir> <work-dir>   env: GH_TOKEN, ASSET_REPO, ASSET_TAG
set -uo pipefail
OUT="$(realpath -m "${1:?}")"; WORK="${2:?}"; mkdir -p "$OUT" "$WORK/dl" "$WORK/data"
command -v 7z >/dev/null 2>&1 || sudo apt-get install -y p7zip-full >/dev/null 2>&1
gh release download "$ASSET_TAG" --repo "$ASSET_REPO" --dir "$WORK/dl" --clobber
for f in "$WORK"/dl/*.zip; do 7z x -y -o"$WORK/data" "$f" >/dev/null 2>&1; done
cd "$WORK/data"
find . -type f -iname '*.skingeom' -printf '%s\t%p\n' | sort -k2 > "$OUT/skingeom.tsv"
find . -type f -iname '*.anim' -printf '%s\t%p\n' | sort -k2 > "$OUT/anim.tsv"
find . -type f \( -iname '*cole*' -o -iname '*avatar*' \) -printf '%s\t%p\n' | sort -k2 > "$OUT/cole-avatar-files.tsv"
: > "$OUT/strings.txt"
{ grep -i -E 'avatar|cole|player|hero|hazmat' "$OUT/skingeom.tsv" "$OUT/anim.tsv" | cut -d: -f2 | cut -f2 | head -40; } | while read -r f; do
  echo "=== $f ($(stat -c %s "$f") bytes)" >> "$OUT/strings.txt"
  strings -n 4 "$f" | head -150 >> "$OUT/strings.txt"
done

# Bone names in file order, for the skeleton comparison.
: > "$OUT/bones.txt"
for f in $(find . -type f \( -iname 'MP_AVATAR*' -o -iname 'FP_PLAYERARMS.ANIM' -o -iname 'NPC_MILITARY*.ANIM' -o -iname 'NPC_MIL_HAZMAT*.SKINGEOM' -o -iname 'NPC_GRUNT_MILITARY*.SKINGEOM' -o -iname 'NPC_MIL_SPEC4*.SKINGEOM' \) | sort); do
  n=$(grep -a -o -E 'B_[0-9]+_[A-Za-z0-9_]+|Attach_[A-Za-z0-9_]+' "$f" | wc -l)
  echo "=== $f  names=$n  distinct=$(grep -a -o -E 'B_[0-9]+_[A-Za-z0-9_]+|Attach_[A-Za-z0-9_]+' "$f" | sort -u | wc -l)" >> "$OUT/bones.txt"
  grep -a -o -E 'B_[0-9]+_[A-Za-z0-9_]+|Attach_[A-Za-z0-9_]+' "$f" | awk '!s[$0]++' | tr '\n' ' ' >> "$OUT/bones.txt"
  echo >> "$OUT/bones.txt"
done
# Texture names for the colour variants (names and sizes only).
find . -type f -iname '*.xbmp' -printf '%s\t%p\n' | grep -i -E 'hazmat|MP_SKIN|HazFace|breather' | sort -k2 > "$OUT/hazmat-textures.tsv"
find . -type f -iname '*.anim' -printf '%s\t%p\n' | sort -k2 | grep -i -E 'MP_|avatar|PLR|player' > "$OUT/mp-anims.tsv"
# run 5
# push

# First-person arms: parts, textures and bones of the arm mesh, plus every glove/plate/arm texture name (names only).
{
  for f in $(find . -type f \( -iname 'FP_PLR_HUMAN_BIND.SKINGEOM' -o -iname 'FP_PLAYERARMS.ANIM' \)); do
    echo "=== $f"; strings -n 3 "$f" | awk '!s[$0]++' | head -400
  done
  echo "=== textures"; find . -type f -iname '*.xbmp' -printf '%s\t%p\n' | grep -i -E 'glove|plate|FP_|arms|hand|hazmat_arm' | sort -k2
  echo "=== other first-person files"; find . -type f \( -iname 'FP_*' -o -iname '*GLOVE*' \) -printf '%s\t%p\n' | sort -k2
} > "$OUT/fp-arms.txt" 2>&1
