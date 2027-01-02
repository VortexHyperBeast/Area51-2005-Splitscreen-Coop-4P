#!/usr/bin/env bash
# Packages for a hand test and a PC test out of a Windows draft build: the play zip, the test zip with the newest
# scripts, their checksums.   pack_test.sh <run number> <version, e.g. 0.95.91> <READ-ME text file> <target folder>
set -euo pipefail
N="$1"; V="$2"; READ="$(readlink -f "$3")"; T="$4"; HERE="$(cd "$(dirname "$0")" && pwd)"
R=repos/vortexhyperbeast/area51-2005-splitscreen-coop-4p
W="$(mktemp -d)"; cd "$W"
get() { gh api -H "Accept: application/octet-stream" "$R/releases/assets/$1" > "$2"; }
id() { gh api "$R/releases?per_page=100" --jq ".[]|select(.tag_name==\"$1\")|.assets[]|select(.name|endswith(\".zip\"))|.id"; }
P="Area51-SplitscreenCoop-v$V.zip"; D="Area51-online-test-v$V"
get "$(id "coop-4p-run$N")" "$P"; get "$(id "online-test-$N")" t.zip
mkdir u; unzip -q t.zip -d u; mv u/* "$D"
cp "$HERE/Online-Test.ps1" "$HERE/Compare-Logs.ps1" "$HERE/coopqa_online.py" "$D/"; rm -rf "$D/scripts"; mkdir "$D/scripts"
for r in host join join2 join3 host-looks join-looks host-turret join-turret host-long join-long join2-long join3-long host-leave join-leave join2-leave host-npc join-npc join2-npc join3-npc host-team join-team; do
  for n in 1 2 3; do python3 -I "$HERE/coopqa_online.py" gen "$r" "$D/scripts/$r-$n.txt" "$n"; done
done
HD="$HERE/win/run_hd_test.ps1"      # the HD suits' waist test, with the same exe (folder game instead of pkg)
if [ -f "$HD" ]; then
  sed 's/\$here\\pkg\\/$here\\game\\/' "$HD" > "$D/run_hd_test.ps1"; grep -q 'here\\game' "$D/run_hd_test.ps1"
  python3 -I "$HERE/coopqa_n.py" gen "$D/script.txt" --players 4; sed -i '/^quit /d' "$D/script.txt"
  # the poses are written down once, in the workflow's HD package step
  printf "$(grep -o "HD body pose test.*quit 150000" "$HERE/../../.github/workflows/coop-4p-build.yml" | sed 's/^/# /')\n" >> "$D/script.txt"
  tail -1 "$D/script.txt" | grep -q '^quit 150000$'
fi
{ cat "$READ"; echo; cat "$HERE/../../docs/coop/LEVELS.md"; } | sed 's/\r$//; s/$/\r/' > "$D/READ-ME.txt"
zip -qr "$D.zip" "$D"
for f in "$P" "$D.zip"; do sha256sum "$f" > "${f%.zip}.sha256.txt"; cp "$f" "${f%.zip}.sha256.txt" "$T/"; done
mkdir -p "$T/online-test-scripts"; cp "$HERE/Online-Test.ps1" "$HERE/Compare-Logs.ps1" "$HERE/coopqa_online.py" "$HERE/../../docs/coop/LEVELS.md" "$T/online-test-scripts/"
cat ./*.sha256.txt; cd /; rm -rf "$W"
