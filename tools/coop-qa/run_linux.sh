#!/usr/bin/env bash
# Plays the two-controller co-op test on a machine without a graphics card or a screen.
#
# The game (a test build made with -DA51_LOCAL_COOP_QA=ON) runs on a virtual X display with a
# software Vulkan driver.  Its built-in bot drives two virtual gamepads through a timed script
# (walk, look, jump, fire, reload ... on each pad in turn, then on both at once), the game writes
# what happened to its own log, and coopqa.py judges that log.  Nothing but the game's own log is
# used as evidence.
#
# usage: run_linux.sh <mode> <package-dir> <data-dir> <out-dir>
#   mode         coop    two local players asked for (A51_LOCAL_COOP=2), judged as co-op
#                single  control run: co-op not asked for, judged as a one-player game; the same
#                        log judged as co-op has to FAIL (a test that cannot fail proves nothing)
#   package-dir  holds A51 and SHADERS/   (output of cmake/PackageRuntime.cmake)
#   data-dir     game data root: the Asset Pack's Main-Assets with PC-Textures merged in.
#                Never modified; the run uses a hard-linked copy.
#   out-dir      text results only (never game data, never screenshots)
#
# env (all optional):
#   QA_WORK             scratch directory (default: a new temporary one)
#   QA_MAX_SECONDS      wall-clock limit of the whole run                         (default 3300)
#   QA_STARTUP_SECONDS  the bot must be armed (level running) within this time    (default 1200)
#   QA_WINDOW           window size, small so that software rendering keeps up    (default 640x360)
#   QA_CYCLES           how often the script table is repeated                    (default 3)
#   QA_GDB              1 = run under gdb to get a backtrace if the game crashes (default 0)
#
# While the bot plays, a screenshot of the virtual screen is taken every few seconds (needs ImageMagick).
# The images stay in the scratch directory; only numbers made from them go to the out directory.
#
# Prints RESULT: PASS or RESULT: FAIL as the last line and exits 0 only on PASS.
set -uo pipefail

MODE="${1:?mode: coop or single}"
PKG="$(readlink -f "${2:?package dir}")"
DATA="$(readlink -f "${3:?data dir}")"
mkdir -p "${4:?out dir}"
OUT="$(readlink -f "$4")"
HERE="$(cd "$(dirname "$0")" && pwd)"

MAX_SECONDS="${QA_MAX_SECONDS:-3300}"
STARTUP_SECONDS="${QA_STARTUP_SECONDS:-1200}"
WINDOW="${QA_WINDOW:-640x360}"
if [ "$MODE" = coop4-hdwaist ]; then MODE=coop4-hd; export A51_COOP_HD_WAIST=m,0,g,m; fi   # waist methods per colour: yellow m (avatar weights), blue none (build 148), red g (gradient, build 155), green m
# Pose test: the partners aim up and down and strafe / walk backwards, and player 4 wears the normal multiplayer body as the reference.
HDPOSE=""
if [ "$MODE" = coop4-hdpose ]; then MODE=coop4-hd; HDPOSE=1; export A51_COOP_HD_MPSLOT=3 HD_FACE_N=24 HD_FACE_T=270000 HD_EARLY=60 HD_WATCH=1 A51_COOP_SKIN_DIAG=1; fi
if [ "$MODE" = coop4-hd5 ]; then MODE=coop4-hd; export A51_COOP_HD5SLOT=1; fi   # player 2 wears HD Hazmat 5 (Last Stand suit), others HD 1, 3, 4
if [ "$MODE" = coop4-hdlooks ]; then MODE=coop4-hd; HDLOOKS=1; export HD_FACE_N=24 HD_FACE_T=270000; fi   # lit close-ups of the three partners' faces and gear (hdclose1-3)
if [ "$MODE" = coop4-hdswap ]; then MODE=coop4-hd; export A51_HD_MASKS=889,445,113,223; fi   # same test, but with the campaign pairings per soldier (Ramirez, McCann, Crispy, Crispy head gear) to see each look
case "$MODE" in coop4-hd) WINDOW="${QA_WINDOW:-1280x720}" ;; esac
CYCLES="${QA_CYCLES:-3}"

case "$MODE" in
  coop)   EXPECT=coop ;;
  coop4-hd) EXPECT=coopn; NPLAYERS=4; HD_BODY=1; KEEP_SHOTS=8 ;;   # 4 players, each with a different HD face and gear
  coop-hd) EXPECT=coop; HD_BODY=1; KEEP_SHOTS=6 ;;   # as coop, players use the experimental hazmat HD body; keeps 6 small screenshots for a look
  coop3)  EXPECT=coopn; NPLAYERS=3 ;;   # 3 local players (coopqa_n.py): own pads, layout, bodies
  coop4)  EXPECT=coopn; NPLAYERS=4 ;;   # 4 local players
  coop3-kbm) EXPECT=coopn; NPLAYERS=3; KBM=1 ;;   # keyboard+mouse player 1's own input (bot keyboard), pads drive players 2-3
  coop4-kbm) EXPECT=coopn; NPLAYERS=4; KBM=1 ;;   # keyboard+mouse player 1, pads drive players 2-4
  reload2|reload4) EXPECT=coopn; NPLAYERS=${MODE#reload}; RELOAD=1 ;;   # reloads: 1st-person arms and gun in sync
  trace3|trace4) EXPECT=coopn; NPLAYERS=${MODE#trace}; TRACE=1; QA_LEVEL_ID="${QA_LEVEL_ID:-1050}" ;;   # a level's script traced (The Last Stand by default)
  drop2) EXPECT=coopn; NPLAYERS=2; DROP=1; QA_LEVEL_ID="${QA_LEVEL_ID:-1050}" ;;   # drop-in / drop-out from 2 players (The Last Stand)
  diff2)  EXPECT=coopn; NPLAYERS=2; DIFF=1; QA_LEVEL_ID="${QA_LEVEL_ID:-1040}" ;;   # difficulties: the game's Easy/Medium/Hard and ours (owner 2026-12-02)
  coop4-enemy) EXPECT=coopn; NPLAYERS=4; ENEMY=1; QA_LEVEL_ID="${QA_LEVEL_ID:-1040}" ;;   # 4 players on a level with enemies (enemy health scaled for 4)
  realistic4) EXPECT=coopn; NPLAYERS=4; ENEMY=1; REAL=1; QA_LEVEL_ID="${QA_LEVEL_ID:-1050}" ;;   # Realistic Co-op, 4 players, The Last Stand: enemies 100%, extra enemies at the spawns
  swap)   EXPECT=coop-swapped ;;   # co-op with the CO-OP-SETTINGS options: controllers swapped, other skins
  single) EXPECT=single ;;
  coop-l2|single-l2) EXPECT=probe ;;   # the second campaign level: cutscene sound report only, never fails
  coop-exit|single-exit) EXPECT=probe; QA_LEVEL_ID="${QA_LEVEL_ID:-1130}" ;;   # The Last Exit (owner's crash, train start): report only
  menu-coop) EXPECT=coop ;;   # co-op chosen in the main menu, no A51_LOCAL_COOP (A51.exe started alone, as the mod)
  coop-descent) EXPECT=probe; QA_LEVEL_ID="${QA_LEVEL_ID:-1125}" ;;   # Descent: a train start that works (owner), to compare with The Last Exit
  chain) EXPECT=probe; QA_LEVEL_ID="${QA_LEVEL_ID:-1000,1010,1020,1030,1040,1050,1060,1070,1075,1080,1090,1095,1100}" ;;   # Invader again after a level and the main menu (owner's fall): report only
  sweep) EXPECT=probe; [ -n "${QA_LEVEL_ID:-}" ] || { echo "sweep needs QA_LEVEL_ID"; exit 2; } ;;   # one level of the all-levels sweep (co-op), report only
  *) echo "mode must be coop, coop-hd, coop4-hd, coop3, coop4, coop3-kbm, coop4-kbm, coop4-enemy, realistic4, diff2, trace3, trace4, drop2, reload2, reload4, swap, single, coop-l2, single-l2, coop-exit, single-exit, coop-descent, menu-coop, chain or sweep"; exit 2 ;;
esac

say() { echo "$@" | tee -a "$OUT/run.txt"; }
: > "$OUT/run.txt"

fail_early() { say "$1"; say "RESULT: FAIL ($1)"; exit 1; }

[ -x "$PKG/A51" ]     || fail_early "package has no A51 binary: $PKG"
[ -d "$PKG/SHADERS" ] || fail_early "package has no SHADERS directory: $PKG"
[ -d "$DATA/LEVELS" ] || fail_early "data dir does not look like game data (no LEVELS): $DATA"
command -v Xvfb >/dev/null 2>&1 || fail_early "Xvfb is not installed"
command -v python3 >/dev/null 2>&1 || fail_early "python3 is not installed"

WORK="${QA_WORK:-$(mktemp -d)}/$MODE"
INSTALL="$WORK/install"
RUN="$WORK/run"
rm -rf "$WORK"
mkdir -p "$RUN"

say "mode=$MODE expect=$EXPECT window=$WINDOW cycles=$CYCLES max=${MAX_SECONDS}s startup-gate=${STARTUP_SECONDS}s"
say "host: $(uname -srm), $(nproc) cpus"

#------------------------------------------------------------------------------
# An isolated install: hard links to the data (fast, no extra disk), then the game itself.
#------------------------------------------------------------------------------
if ! cp -al "$DATA" "$INSTALL" 2>/dev/null; then
  say "hard links not possible here, copying the data"
  rm -rf "$INSTALL"
  cp -a "$DATA" "$INSTALL" || fail_early "cannot copy the game data"
fi
cp -f "$PKG/A51" "$INSTALL/A51" || fail_early "cannot install the binary"
chmod +x "$INSTALL/A51"
mkdir -p "$INSTALL/SHADERS"
cp -a "$PKG/SHADERS/." "$INSTALL/SHADERS/" || fail_early "cannot install the shaders"
# the co-op mod's start screen, as in the play zip (the probe log reports whether it loads)
SCREENS_SRC="$(cd "$(dirname "$0")/../coop-play/SCREENS" 2>/dev/null && pwd)"
if [ -n "$SCREENS_SRC" ]; then mkdir -p "$INSTALL/SCREENS"; cp -f "$SCREENS_SRC"/*.XBMP "$INSTALL/SCREENS/" 2>/dev/null || true; fi
printf 'AutoCampaign=1\n' > "$INSTALL/Config.ini"
say "install ready ($(find "$INSTALL/SHADERS" -name '*.ecs' | wc -l) shader packages)"

if [ "$EXPECT" = coopn ]; then
  python3 -I "$HERE/coopqa_n.py" gen "$WORK/script.txt" --players "$NPLAYERS" ${KBM:+--kbm} ${ENEMY:+--enemy} ${TRACE:+--trace} ${RELOAD:+--reload} ${DROP:+--drop} ${DIFF:+--diff} ${REAL:+--realistic} | tee -a "$OUT/run.txt"
elif [ "$MODE" = chain ]; then
  python3 -I "$HERE/coopqa.py" gen "$WORK/script.txt" --chain | tee -a "$OUT/run.txt"
elif [ "$MODE" = sweep ]; then
  python3 -I "$HERE/coopqa.py" gen "$WORK/script.txt" --cycles 1 --sweep | tee -a "$OUT/run.txt"
else
  python3 -I "$HERE/coopqa.py" gen "$WORK/script.txt" --cycles "$CYCLES" | tee -a "$OUT/run.txt"
fi
if [ "$MODE" = coop4-hd ]; then
  # HD body check: after the usual script, player 2 walks back, then players 1 and 2 face each other.
  sed -i '/^quit /d' "$WORK/script.txt"
  if [ -n "${HDLOOKS:-}" ]; then
    # player 1 stands in front of partner 1, 2, 3 for 8 s each, after the normal script (hdface first so they stand apart)
    printf '84000 86500 1 ly -100\ncmd 87500 hdface\ncmd 95000 hdclose1\ncmd 103000 hdclose2\ncmd 111000 hdclose3\ncmd 119000 hdclose1\ncmd 127000 hdclose2\ncmd 135000 hdclose3\nquit 143000\n' >> "$WORK/script.txt"
  fi
  if [ -n "${HD_WATCH:-}" ]; then
    # free-camera look at the partners during the normal script: player 1 stands behind partner 1/2/3 in turn
    for t in 16 20 24 28 32 36 40 44 48 52 56 60 64 68 72 76; do
      k=$(( (t / 4) % 3 + 1 ))
      printf 'cmd %d000 hdwatch%d\n' "$t" "$k" >> "$WORK/script.txt"
    done
  fi
  if [ -n "$HDPOSE" ]; then
    # hdface 87.5 s; aim up 95 s; aim down 101 s; level again and move 107-115 s (player 2 strafes right, 3 walks backwards, 4 strafes left); facing again 117 s
    printf '# HD body pose test\n84000 86500 1 ly -100\ncmd 87500 hdface\ncmd 95000 hdpitch1\ncmd 101000 hdpitch2\ncmd 107000 hdpitch0\n107500 114500 1 lx 100\n107500 114500 2 ly 100\n107500 114500 3 lx -100\ncmd 118000 hdface\nquit 132000\n' >> "$WORK/script.txt"
  elif [ -z "${HDLOOKS:-}" ]; then
  printf '# HD body front view\n84000 86500 1 ly -100\ncmd 87500 hdface\ncmd 97000 hdside\ncmd 106000 hdback\ncmd 112000 mutate1\ncmd 124000 unmutate1\nquit 134000\n' >> "$WORK/script.txt"
  fi
fi
cp "$WORK/script.txt" "$OUT/script.txt"

#------------------------------------------------------------------------------
# Environment of the run
#------------------------------------------------------------------------------
export A51_DATA_ROOT="$INSTALL"
export A51_QA_SCRIPT="$WORK/script.txt"
export A51_QA_MAX_SECONDS="$MAX_SECONDS"
export A51_QA_WINDOW="$WINDOW"
export SDL_AUDIODRIVER=dummy
export SDL_VIDEODRIVER=x11
export SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS=1
if [ "$MODE" = coop ] || [ "$MODE" = coop-hd ] || [ "$MODE" = swap ] || [ "$MODE" = coop-l2 ] || [ "$MODE" = coop-exit ] || [ "$MODE" = sweep ] || [ "$MODE" = chain ] || [ "$MODE" = coop-descent ]; then export A51_LOCAL_COOP=2; else unset A51_LOCAL_COOP; fi
# the 4P line's sweep can run with 3 or 4 players (every level, owner 2026-11-30)
if [ "$MODE" = sweep ] && [ -n "${SWEEP_PLAYERS:-}" ]; then export A51_LOCAL_COOP="$SWEEP_PLAYERS"; export A51_COOP_PLAYERS="$SWEEP_PLAYERS"; fi
if [ "$EXPECT" = coopn ]; then export A51_LOCAL_COOP="$NPLAYERS"; fi
if [ -n "${HD_BODY:-}" ]; then export A51_COOP_HD_DUMP=1; export A51_COOP_HD=1; else export A51_COOP_HD=0; fi
if [ -n "${KBM:-}" ]; then export A51_COOP_KBM_SEPARATE=1; else unset A51_COOP_KBM_SEPARATE; fi
# Realistic Co-op: the realistic4 mode, or a sweep started with the workflow's "realistic" input
if [ -n "${REAL:-}" ]; then export A51_COOP_REALISTIC=1; fi
# 4-player runs also check the players and inputs page's code at the main menu
if [ -n "${TRACE:-}" ]; then export A51_QA_TRACE=1; else unset A51_QA_TRACE; fi
if [ "${NPLAYERS:-}" = 4 ] && [ "$MODE" != coop4-enemy ] && [ "$MODE" != realistic4 ] && [ -z "${TRACE:-}" ] && [ -z "${RELOAD:-}" ]; then export A51_QA_SETUP_SELFTEST=1; else unset A51_QA_SETUP_SELFTEST; fi
if [ "$MODE" = menu-coop ]; then export A51_QA_MENU_COOP=1; else unset A51_QA_MENU_COOP; fi
# the co-op campaign menu's pages (owner 2026-12-02: Co-op Settings and the Extras page) checked by the game itself
case "$MODE" in coop|coop4|menu-coop) export A51_QA_CAMPAIGN_MENU_SELFTEST=1; CM_SELFTEST=1 ;; *) unset A51_QA_CAMPAIGN_MENU_SELFTEST; CM_SELFTEST= ;; esac
if [ "$EXPECT" = probe ]; then export A51_QA_LEVEL_ID="${QA_LEVEL_ID:-1010}"; elif [ "$EXPECT" = coopn ] && [ -n "${QA_LEVEL_ID:-}" ]; then export A51_QA_LEVEL_ID="$QA_LEVEL_ID"; else unset A51_QA_LEVEL_ID; fi
if [ "$MODE" = swap ]; then
  export A51_COOP_SWAP_PADS=1 A51_COOP_SKIN_P1=6 A51_COOP_SKIN_P2=9
else
  unset A51_COOP_SWAP_PADS A51_COOP_SKIN_P1 A51_COOP_SKIN_P2
fi

# Diagnostics that help when the very first start fails.
{
  echo "--- missing shared libraries:"
  ldd "$INSTALL/A51" 2>&1 | grep -i "not found" || echo "(none)"
  echo "--- vulkan drivers:"
  ls /usr/share/vulkan/icd.d 2>&1
  if command -v vulkaninfo >/dev/null 2>&1; then
    echo "--- vulkaninfo --summary:"
    vulkaninfo --summary 2>&1 | head -60
  fi
} > "$OUT/environment.txt" 2>&1

# Virtual display.
N=99
while [ -e "/tmp/.X11-unix/X$N" ] || [ -e "/tmp/.X$N-lock" ]; do N=$((N + 1)); done
# The virtual screen is exactly as big as the game window, so a screenshot of the whole screen is the game.
Xvfb ":$N" -screen 0 "${WINDOW}x24" -nolisten tcp > "$OUT/xvfb.txt" 2>&1 &
XPID=$!
trap 'kill "$XPID" 2>/dev/null || true' EXIT
for _ in $(seq 1 100); do
  [ -S "/tmp/.X11-unix/X$N" ] && break
  sleep 0.1
done
[ -S "/tmp/.X11-unix/X$N" ] || fail_early "the virtual display did not start (see xvfb.txt)"
export DISPLAY=":$N"

#------------------------------------------------------------------------------
# Run the game, with a watchdog on the startup gate
#------------------------------------------------------------------------------
CMD=("$INSTALL/A51")
if [ "${QA_GDB:-0}" = 1 ] && command -v gdb >/dev/null 2>&1; then
  CMD=(gdb -q -batch -ex "set pagination off" -ex "handle SIGPIPE nostop noprint pass" -ex run -ex "bt 40" --args "$INSTALL/A51")
  say "running under gdb"
fi

ulimit -f 4000000 2>/dev/null || true
cd "$RUN"
START="$(date +%s)"
timeout --signal=TERM --kill-after=30 "$((MAX_SECONDS + 300))" "${CMD[@]}" > "$WORK/game-output.txt" 2>&1 &
GPID=$!
say "game started, pid $GPID"

# Screenshots stay in $WORK/shots on this machine (they show game content); only numbers made from
# them are published.
SHOTS="$WORK/shots"
mkdir -p "$SHOTS"
NSHOTS=0
if ! command -v import >/dev/null 2>&1; then say "ImageMagick 'import' is not installed: no screenshots"; fi

REASON=""
while kill -0 "$GPID" 2>/dev/null; do
  sleep 5
  ELAPSED=$(( $(date +%s) - START ))
  if [ "$NSHOTS" -lt 400 ] && grep -q ' armed: ' "$RUN/a51_qa_bot.log" 2>/dev/null && command -v import >/dev/null 2>&1; then
    if timeout 20 import -window root -depth 8 "ppm:$SHOTS/$(printf '%03d' "$NSHOTS").ppm" 2>/dev/null; then
      # the game's clock at about the time of the shot (its last log line), to place the shot
      printf '%03d %s\n' "$NSHOTS" "$(grep -a -o 'wall=[0-9]*' "$RUN/a51_qa_bot.log" 2>/dev/null | tail -n 1 | cut -d= -f2)" >> "$SHOTS/times.txt"
      NSHOTS=$((NSHOTS + 1))
    fi
  fi
  # Memory and disk guard: stop the game before it takes the test machine down (the machine would
  # then publish nothing).  The numbers go into machine.txt.
  MEMFREE=$(awk '/^MemAvailable:/{m=$2} /^SwapFree:/{s=$2} END{print int((m+s)/1024)}' /proc/meminfo)
  DISKFREE=$(df -Pm "$WORK" | awk 'NR==2{print $4}')
  printf '%ss mem+swap free %s MB, disk free %s MB, game output %s KB, bot log %s KB\n' "$ELAPSED" "$MEMFREE" "$DISKFREE" \
    "$(( $(stat -c %s "$WORK/game-output.txt" 2>/dev/null || echo 0) / 1024 ))" \
    "$(( $(stat -c %s "$RUN/a51_qa_bot.log" 2>/dev/null || echo 0) / 1024 ))" >> "$WORK/machine.txt"
  if [ "${MEMFREE:-9999}" -lt 300 ] || [ "${DISKFREE:-9999}" -lt 300 ]; then
    REASON="machine guard: only ${MEMFREE} MB memory+swap and ${DISKFREE} MB disk left"
    break
  fi
  if ! grep -q ' armed: ' "$RUN/a51_qa_bot.log" 2>/dev/null && [ "$ELAPSED" -gt "$STARTUP_SECONDS" ]; then
    REASON="startup gate: the level was not running after ${STARTUP_SECONDS}s"
    break
  fi
done
if [ -n "$REASON" ]; then
  say "$REASON; stopping the game"
  kill -TERM "$GPID" 2>/dev/null || true
  sleep 5
  kill -KILL "$GPID" 2>/dev/null || true
fi
wait "$GPID"
RC=$?
END="$(date +%s)"
say "game ended: exit code $RC after $((END - START))s (124 = stopped by timeout, 137/143 = killed, 139 = crash)"

kill "$XPID" 2>/dev/null || true

#------------------------------------------------------------------------------
# Collect text only
#------------------------------------------------------------------------------
if [ -f "$RUN/a51_qa_bot.log" ]; then head -c 3000000 "$RUN/a51_qa_bot.log" > "$OUT/a51_qa_bot.log"; else echo "(the game wrote no a51_qa_bot.log)" > "$OUT/a51_qa_bot.log"; fi
if [ -f "$WORK/machine.txt" ]; then { head -n 20 "$WORK/machine.txt"; echo ...; tail -n 60 "$WORK/machine.txt"; } > "$OUT/machine.txt"; fi
if [ -f "$RUN/a51_local_coop_probe.log" ]; then tail -n 120 "$RUN/a51_local_coop_probe.log" > "$OUT/probe-tail.txt"; fi
if [ -f "$RUN/a51_local_coop_probe.log" ]; then grep -a "COOP-SKIN" "$RUN/a51_local_coop_probe.log" | head -n 200 > "$OUT/coop-skin.txt"; fi
{
  echo "=== first 150 lines"
  head -n 150 "$WORK/game-output.txt"
  echo "=== last 300 lines"
  tail -n 300 "$WORK/game-output.txt"
} > "$OUT/game-output.txt" 2>&1
{ grep -a "COOP-HD" "$WORK/game-output.txt"; grep -a "COOP-HD" "$RUN/a51_qa_bot.log"; } 2>/dev/null | head -60 > "$OUT/coop-hd.txt" || true
grep -n -i -E "error|assert|fail|fatal|vulkan|segmentation|abort|cannot|unable" "$WORK/game-output.txt" | head -150 > "$OUT/game-output-notable.txt" || true
{
  echo "--- run directory:"
  ls -la "$RUN"
  echo "--- files the game created or changed in the install (names only):"
  find "$INSTALL" -type f -newer "$WORK/script.txt" 2>/dev/null | sed "s#^$INSTALL/##" | head -80
} > "$OUT/files.txt" 2>&1
say "game output: $(wc -l < "$WORK/game-output.txt") lines, a51_qa_bot.log: $(wc -l < "$OUT/a51_qa_bot.log") lines"

#------------------------------------------------------------------------------
# Score
#------------------------------------------------------------------------------
say "screenshots taken: $NSHOTS"
# Experimental HD body: keep a few small JPEGs (outside the published results) so they can be looked at.
if [ -n "${KEEP_SHOTS:-}" ] && [ "$NSHOTS" -gt 0 ] && command -v convert >/dev/null 2>&1; then
  KEEP="${QA_WORK:-/tmp}/keep-shots"; mkdir -p "$KEEP"
  for k in $(seq 1 "$KEEP_SHOTS"); do
    idx=$(( NSHOTS * k / (KEEP_SHOTS + 1) ))
    f="$SHOTS/$(printf '%03d' "$idx").ppm"
    [ -f "$f" ] && convert "$f" -resize 960x -quality 60 "$KEEP/shot-$k.jpg" 2>/dev/null
  done
  # shots taken 4 to 60 s of wall time after the "hdface" command (players 1 and 2 face each other)
  HFW="$(grep -a 'hdface: players' "$RUN/a51_qa_bot.log" 2>/dev/null | head -n 1 | grep -a -o 'wall=[0-9]*' | cut -d= -f2)"
  if [ -n "$HFW" ] && [ -f "$SHOTS/times.txt" ]; then
    c=0
    for idx in $(awk -v h="$HFW" -v HDPOSE_T="${HD_FACE_T:-0}" '$2+0 >= h+4000 && $2+0 <= h+(HDPOSE_T?HDPOSE_T:44000) {print $1}' "$SHOTS/times.txt" | awk -v M="${HD_FACE_N:-8}" '{a[NR]=$0} END{n=NR; m=(n<M)?n:M; for(i=0;i<m;i++) print a[int(i*n/m)+1]}'); do
      c=$((c+1)); convert "$SHOTS/$idx.ppm" -crop 50%x50%+0+0 +repage -quality 85 "$KEEP/face-$c.jpg" 2>/dev/null
    done
  fi
  # HD_EARLY=N: N crops of player 1's view spread over the time BEFORE the hdface command (the normal script: looking, moving, firing)
  if [ -n "${HD_EARLY:-}" ] && [ -n "$HFW" ] && [ -f "$SHOTS/times.txt" ]; then
    c=0
    for idx in $(awk -v h="$HFW" '$2+0 >= 8000 && $2+0 <= h {print $1}' "$SHOTS/times.txt" | awk -v M="$HD_EARLY" '{a[NR]=$0} END{n=NR; m=(n<M)?n:M; for(i=0;i<m;i++) print a[int(i*n/m)+1]}'); do
      c=$((c+1)); convert "$SHOTS/$idx.ppm" -crop 50%x50%+0+0 +repage -quality 85 "$KEEP/early-$(printf '%02d' $c).jpg" 2>/dev/null
    done
  fi
  for k in 1 2 3; do
    idx=$(( NSHOTS - k ))
    f="$SHOTS/$(printf '%03d' "$idx").ppm"
    [ "$idx" -ge 0 ] && [ -f "$f" ] && convert "$f" -resize 960x -quality 60 "$KEEP/last-$k.jpg" 2>/dev/null
  done
  say "kept $(ls "$KEEP" | wc -l) screenshots in $KEEP"
fi
python3 -I "$HERE/coopqa.py" shots "$SHOTS" --log "$OUT/a51_qa_bot.log" --out "$OUT/shots.txt" 2>&1 | tee -a "$OUT/run.txt"
python3 -I "$HERE/coopqa.py" audio "$OUT/a51_qa_bot.log" > "$OUT/audio.txt" 2>&1
say "cutscene sound: $(head -c 2000 "$OUT/audio.txt")"
if [ "$MODE" = sweep ] || [ "$MODE" = chain ]; then
  python3 -I "$HERE/coopqa.py" sweep "$OUT/a51_qa_bot.log" --level "${QA_LEVEL_ID##*,}" --probe "$RUN/a51_local_coop_probe.log" --shots "$OUT/shots.txt" > "$OUT/sweep.txt" 2>&1
  cat "$OUT/sweep.txt" | tee -a "$OUT/run.txt"
fi
if [ "$EXPECT" = probe ]; then
  grep "level list\|campaign BeginGame" "$OUT/a51_qa_bot.log" | head -30 >> "$OUT/run.txt"
  echo "RESULT: PASS (probe run, report only)" | tee -a "$OUT/run.txt"
  exit 0
fi
if [ "$EXPECT" = coopn ]; then
  python3 -I "$HERE/coopqa_n.py" score "$OUT/a51_qa_bot.log" --players "$NPLAYERS" ${KBM:+--kbm} ${ENEMY:+--enemy} ${TRACE:+--trace} ${RELOAD:+--reload} ${DROP:+--drop} ${DIFF:+--diff} ${REAL:+--realistic} --json "$OUT/score.json" > "$OUT/score.txt" 2>&1
else
  python3 -I "$HERE/coopqa.py" score "$OUT/a51_qa_bot.log" --script "$WORK/script.txt" --expect "$EXPECT" --shots "$OUT/shots.txt" --json "$OUT/score.json" > "$OUT/score.txt" 2>&1
fi
SCORE_RC=$?
cat "$OUT/score.txt"

FINAL=$SCORE_RC
if [ -n "${CM_SELFTEST:-}" ]; then
  CM_LINE="$(grep -a "campaign menu selftest: \(PASS\|FAIL\)" "$OUT/a51_qa_bot.log" | tail -n 1)"
  grep -a "campaign menu selftest" "$OUT/a51_qa_bot.log" | head -40 > "$OUT/campaign-menu.txt"
  say "campaign menu: ${CM_LINE:-no selftest line (the co-op campaign menu never opened)}"
  case "$CM_LINE" in *"selftest: PASS"*) ;; *) FINAL=1 ;; esac
fi
if [ "$MODE" = single ]; then
  # The control twin: the very same log judged as a co-op run must fail.
  python3 -I "$HERE/coopqa.py" score "$OUT/a51_qa_bot.log" --script "$WORK/script.txt" --expect coop --shots "$OUT/shots.txt" > "$OUT/score-twin-as-coop.txt" 2>&1
  TWIN_RC=$?
  say "control twin (single-player log judged as co-op): $(tail -n 1 "$OUT/score-twin-as-coop.txt")"
  if [ "$TWIN_RC" -eq 0 ]; then
    say "the control run passed as co-op, so the co-op test cannot tell the two apart"
    FINAL=1
  fi
fi

if [ "$FINAL" -eq 0 ]; then
  echo "RESULT: PASS" | tee -a "$OUT/run.txt"
else
  echo "RESULT: FAIL" | tee -a "$OUT/run.txt"
fi
exit "$FINAL"
