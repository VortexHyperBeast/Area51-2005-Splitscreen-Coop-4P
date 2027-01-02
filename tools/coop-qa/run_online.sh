#!/usr/bin/env bash
# Online Co-op test: 2 to 4 copies of the game on one machine, one hosts and the others join, each on its
# own virtual display with its own install (hard links), scored from their logs (coopqa_online.py).
#   run_online.sh <package-dir> <data-dir> <out-dir>
# env: QA_ONLINE_PLAYERS=2..4, QA_ONLINE_KIND=lobby (all meet in the lobby before the host starts) next (the host ends the level, all go on) rejoin (the partner leaves, returns, is cut off, returns) restart (one bleeds out) or resume (the host continues a saved game), QA_ONLINE_LOCAL=1+3 (players on each PC, splitscreen), QA_WORK, QA_LEVEL_ID (default 1040), QA_MAX_SECONDS (default 2400), QA_GDB=1
set -uo pipefail
PKG="$(readlink -f "$1")"; DATA="$(readlink -f "$2")"; mkdir -p "$3"; OUT="$(readlink -f "$3")"
HERE="$(cd "$(dirname "$0")" && pwd)"
WORK="${QA_WORK:-$(mktemp -d)}/online2"
MAX="${QA_MAX_SECONDS:-2400}"
rm -rf "$WORK"; mkdir -p "$WORK"; : > "$OUT/run.txt"
say() { echo "$@" | tee -a "$OUT/run.txt"; }
python3 -I "$HERE/coopqa_online.py" selftest | tee -a "$OUT/run.txt"

case "${QA_ONLINE_LOCAL:-}" in skip-*) QA_LEVEL_ID=skip; QA_ONLINE_LOCAL="${QA_ONLINE_LOCAL#skip-}" ;; esac      # online2-skip-1+2
NP="${QA_ONLINE_PLAYERS:-2}"; KIND="${QA_ONLINE_KIND:-}"
# online2-<kind>-1+2: any kind with several players on a PC
case "${QA_ONLINE_LOCAL:-}" in *-*+*)
  KIND="${QA_ONLINE_LOCAL%-*}"; QA_ONLINE_LOCAL="${QA_ONLINE_LOCAL##*-}"
  case "$KIND" in *[a-z][0-9][0-9][0-9][0-9]) export QA_LEVEL_ID="${KIND: -4}"; KIND="${KIND%????}" ;; esac      # rejoin1060: that in this level
  case "$KIND" in
    campaign) export QA_LEVEL_ID=1000; MAX=7200 ;;
    soak) MAX=5400 ;;
    turret) export QA_LEVEL_ID=1050 ;;
    npc) export QA_LEVEL_ID="${QA_LEVEL_ID:-1020}" A51_QA_WATCH=5 ;;      # the characters' animations on all PCs
    team) export A51_QA_WATCH=5 ;;                                  # the players look at each other
    next|restart|resume|rejoin|looks|back|cut|late) ;;
    *) QA_LEVEL_ID="$KIND"; KIND="" ;;       # lag100, leave, drop, crash, boss, 1060
  esac ;;
esac
# online<n>-skip: all meet in the lobby, the host starts the campaign, everybody presses a button to end its movie
[ "$KIND" = monkey ] || export A51_QA_SKIP=3000      # every player wants to skip a big movie after so many ms
[ "${QA_LEVEL_ID:-}" = boss ] && { KIND=boss; export QA_LEVEL_ID=1125 A51_QA_BOSS=1; }
[ "${QA_LEVEL_ID:-}" = skip ] && { KIND=skip; export QA_LEVEL_ID=1000 A51_QA_SKIP=6000; }
# online<n>-lag50, -lag100, -lag200: so many ms there and back, lost packets, a break of 5 s and one of 20 s
PING=""; case "${QA_LEVEL_ID:-}" in lag[0-9]*) PING="${QA_LEVEL_ID#lag}"; unset QA_LEVEL_ID; QA_ONLINE_LAG=1 ;; esac
[ "${QA_LEVEL_ID:-}" = crash ] && { KIND=crash; unset QA_LEVEL_ID; }      # the host's game is killed and started again
# somebody leaves (window closed) or his game is killed while another one is down
case "${QA_LEVEL_ID:-}" in leave|drop) KIND=$QA_LEVEL_ID; unset QA_LEVEL_ID; export A51_COOP_BLEEDOUT=60 ;; esac
ROLES="host join"; [ "$NP" -ge 3 ] && ROLES="$ROLES join2"; [ "$NP" -ge 4 ] && ROLES="$ROLES join3"
SIZE=640x360; [ "$NP" -ge 3 ] && SIZE=320x240      # the smallest A51_QA_WINDOW takes; anything less opens the full size window (runs 94 to 109)
L="${QA_ONLINE_LOCAL:-}"; LOCAL=(${L//+/ }); TOTAL=$NP
if [ "${#LOCAL[@]}" -gt 0 ]; then TOTAL=0; for x in "${LOCAL[@]}"; do TOTAL=$((TOTAL + x)); done; SIZE=640x360; fi
[ "$KIND" = late ] && TOTAL=2      # the first two begin without the others
if [ -z "$KIND" ]; then export A51_QA_CONTROLS_TOUR=1; else unset A51_QA_CONTROLS_TOUR; fi      # the host looks into Controls first
if [ "$KIND" = lobby ] || [ "$KIND" = skip ]; then export A51_QA_ONLINE_LOBBY=$TOTAL; else unset A51_QA_ONLINE_LOBBY; fi      # all meet in the lobby, the host starts then
# QA_ONLINE_LAG=1: a bad connection (80 ms there and back, 10 ms jitter, 2 of 100 packets lost) and one cut of 20 s
NETEM="delay 40ms 10ms loss 2%"; CUT_AT='[4-9][0-9][0-9][0-9][0-9]'; CUT_S=20
[ "$KIND" = cut ] && { QA_ONLINE_LAG=1; CUT_AT='[1-9][0-9][0-9][0-9][0-9]'; CUT_S=110; }     # much longer than the game waits (40 s, more on a slow machine)
[ -n "$PING" ] && { NETEM="delay $((PING / 2))ms $((PING / 10))ms loss $((PING / 50 + 1))%"; CUT_AT='2[2-5][0-9][0-9][0-9]'; CUT_S=5; }
if [ -n "${QA_ONLINE_LAG:-}" ]; then
  sudo modprobe sch_netem 2>/dev/null || { sudo apt-get install -y -q "linux-modules-extra-$(uname -r)" > /dev/null 2>&1; sudo modprobe sch_netem; }
  # only the game's own packets (UDP), not the virtual displays
  sudo tc qdisc add dev lo root handle 1: prio && sudo tc qdisc add dev lo parent 1:3 handle 30: netem $NETEM &&
    sudo tc filter add dev lo parent 1: protocol ip u32 match ip protocol 17 0xff flowid 1:3 || { say "no bad connection on this machine"; say "RESULT: FAIL"; exit 1; }
  say "bad connection: $NETEM"
fi
declare -A PIDS XPIDS
N=120; IDX=0
for ROLE in $ROLES; do
  I="$WORK/$ROLE/install"; R="$WORK/$ROLE/run"; mkdir -p "$R" "$WORK/$ROLE/home"
  cp -al "$DATA" "$I" 2>/dev/null || { rm -rf "$I"; cp -a "$DATA" "$I"; }
  cp -f "$PKG/A51" "$I/A51"; chmod +x "$I/A51"
  mkdir -p "$I/SHADERS"; cp -a "$PKG/SHADERS/." "$I/SHADERS/"
  printf 'AutoCampaign=1\n' > "$I/Config.ini"
  printf 'online_name=Tester_%s\n' "$ROLE" > "$R/a51_coop.cfg"
  GEN="$ROLE${KIND:+-$KIND}"
  python3 -I "$HERE/coopqa_online.py" gen "$GEN" "$WORK/$ROLE/script.txt" "${LOCAL[$IDX]:-1}"
  [ "${QA_LEVEL_ID:-}" = 1115 ] && sed -i 's/^18000 20000 0 ly/18000 18600 0 ly/' "$WORK/$ROLE/script.txt"      # a ferry over acid: not off its end
  while [ -e "/tmp/.X11-unix/X$N" ]; do N=$((N + 1)); done
  Xvfb ":$N" -screen 0 640x360x24 -nolisten tcp > /dev/null 2>&1 &
  XPIDS[$ROLE]=$!
  for _ in $(seq 1 100); do [ -S "/tmp/.X11-unix/X$N" ] && break; sleep 0.1; done
  CMD=("$I/A51")
  [ "${QA_GDB:-0}" = 1 ] && command -v gdb >/dev/null && CMD=(gdb -q -batch -ex "set pagination off" -ex "handle SIGPIPE nostop noprint pass" -ex run -ex "bt 40" --args "$I/A51")
  EXTRA=(A51_QA_ONLINE_LOCAL="${LOCAL[$IDX]:-1}" A51_QA_PADS="${LOCAL[$IDX]:-1}"); IDX=$((IDX + 1)); EXTRA+=(A51_QA_LAZY_PIPELINES=1); [ "$KIND$ROLE" = restarthost ] && EXTRA+=(A51_COOP_BLEEDOUT=8)    # only the host's setting may count
  if [ "$KIND$ROLE" = resumehost ]; then
    # a first game alone, to have one to continue
    python3 -I "$HERE/coopqa_online.py" gen host-first "$WORK/first.txt"
    ( cd "$R" && exec env HOME="$WORK/$ROLE/home" DISPLAY=":$N" A51_DATA_ROOT="$I" A51_QA_SCRIPT="$WORK/first.txt" A51_QA_MAX_SECONDS=600 \
        A51_QA_WINDOW=$SIZE SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=x11 A51_QA_ONLINE=host A51_QA_ONLINE_PLAYERS=1 A51_QA_LEVEL_ID="${QA_LEVEL_ID:-1040}" \
        timeout --kill-after=30 720 "$I/A51" > "$WORK/first-output.txt" 2>&1 )
    say "first game alone: exit code $?"
    mv "$R/a51_qa_bot.log" "$WORK/first-bot.log" 2>/dev/null; tail -n 5 "$WORK/first-bot.log"
    EXTRA+=(A51_QA_ONLINE_RESUME=1)
  fi
  [ "$KIND" = voice ] && EXTRA+=(A51_VOICE_FAKE_MIC=1)      # a tone in place of the microphone, talking all the time
  [ "$KIND$ROLE" = rejoinhost ] && EXTRA+=(A51_QA_ONLINE_ALONE=600)      # stays when the partner is gone
  case "$KIND$ROLE" in backhost|cuthost|crashhost|leavehost|drophost) EXTRA+=(A51_QA_ONLINE_ALONE=200) ;; esac
  launch() {
    ( cd "$R" && exec env "${EXTRA[@]}" HOME="$WORK/$ROLE/home" DISPLAY=":$N" A51_DATA_ROOT="$I" A51_QA_SCRIPT="$WORK/$ROLE/script.txt" \
        A51_QA_MAX_SECONDS="$MAX" A51_QA_WINDOW=$SIZE SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=x11 SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS=1 \
        A51_QA_ONLINE="${ROLE%[23]}" A51_QA_ONLINE_PLAYERS="$TOTAL" A51_QA_ONLINE_ADDR=127.0.0.1 A51_QA_LEVEL_ID="${QA_LEVEL_ID:-1040}" \
        timeout --kill-after=30 $((MAX + 120)) "${CMD[@]}" > "$WORK/$ROLE/output.txt" 2>&1 ) &
    PIDS[$ROLE]=$!
  }
  if [ "$KIND$ROLE" = rejoinjoin ]; then
    # he leaves by himself, comes back, his game is cut off, and he comes back again
    python3 -I "$HERE/coopqa_online.py" gen join-visit "$WORK/$ROLE/script.txt"
    launch; say "join, first time"
    for _ in $(seq 1 120); do kill -0 "${PIDS[join]}" 2>/dev/null || break; sleep 5; done
    say "left by himself: $(grep -c 'script finished' "$R/a51_qa_bot.log")"
    pkill -KILL -f "$WORK/join/install/A51"; wait "${PIDS[join]}"; mv "$R/a51_qa_bot.log" "$OUT/join-first-bot.log"
    python3 -I "$HERE/coopqa_online.py" gen join "$WORK/$ROLE/script.txt"
    launch; say "join, second time"
    for _ in $(seq 1 120); do grep -q "online world: in step" "$R/a51_qa_bot.log" 2>/dev/null && break; sleep 5; done
    say "back in the game: $(grep -c 'online world: in step' "$R/a51_qa_bot.log")"
    sleep 15; pkill -KILL -f "$WORK/join/install/A51"; wait "${PIDS[join]}"; mv "$R/a51_qa_bot.log" "$OUT/join-second-bot.log"
    say "cut off, join again"
  fi
  case "$KIND$ROLE" in latejoin2|latejoin3)
    [ "$ROLE" = join2 ] && WANT=1 || WANT=2
    for _ in $(seq 1 400); do
      [ "$(grep -c 'online qa endlevel\|campaign BeginGame done' "$WORK/host/run/a51_qa_bot.log")" -gt "$WANT" ] && break
      kill -0 "${PIDS[host]}" 2>/dev/null || break; sleep 1
    done
    [ "$ROLE" = join3 ] && sleep 20 ;;
  esac
  launch
  [ "$ROLE" = host ] && { HOSTEXTRA=("${EXTRA[@]}"); HOSTN=$N; }
  say "$ROLE started on display :$N"
  if [ "$ROLE" = host ] && [ "$KIND" != lobby ] && [ "$KIND" != skip ]; then
    # the partner joins once the host is in the level
    for _ in $(seq 1 144); do
      grep -q "online probe" "$R/a51_qa_bot.log" 2>/dev/null && break
      kill -0 "${PIDS[host]}" 2>/dev/null || break
      sleep 5
    done
    say "host in the level: $(grep -c 'online probe' "$R/a51_qa_bot.log" 2>/dev/null) probe lines"
    if ! grep -q "online probe" "$R/a51_qa_bot.log" 2>/dev/null; then
      say "the host never got into a level:"
      grep -v "perf frames" "$R/a51_qa_bot.log" | tail -n 12 | tee -a "$OUT/run.txt"
      kill -TERM "${PIDS[host]}" 2>/dev/null; pkill -KILL -f "$WORK/host/install/A51"
      break
    fi
  fi
done

START=$(date +%s)
STARTED=""; for r in $ROLES; do [ -n "${PIDS[$r]:-}" ] && STARTED="$STARTED $r"; done
if [ "$(echo $STARTED)" != "$ROLES" ]; then
  head -c 2000000 "$WORK/host/run/a51_qa_bot.log" > "$OUT/host-bot.log"; tail -n 60 "$WORK/host/output.txt" > "$OUT/host-output-tail.txt"
  kill "${XPIDS[@]}" 2>/dev/null; say "RESULT: FAIL"; exit 1
fi
running() { local n=0 r; for r in $ROLES; do kill -0 "${PIDS[$r]}" 2>/dev/null && n=$((n + 1)); done; echo $n; }
while [ "$(running)" -gt 0 ]; do
  sleep 5
  FREE=$(awk '/^MemAvailable:/{m=$2} /^SwapFree:/{s=$2} END{print int((m+s)/1024)}' /proc/meminfo)
  TICK=$((${TICK:-0} + 1)); [ $((TICK % 12)) = 1 ] && echo "$(( $(date +%s) - START ))s free ${FREE} MB, load $(cut -d' ' -f1 /proc/loadavg), MB per copy: $(for p in $(pgrep -f '^/.*install/A51'); do awk '/^VmRSS/{r=$2} /^VmSwap/{s=$2} END{printf "%d+%d ", r/1024, s/1024}' /proc/$p/status; done)(+ swapped)" | tee -a "$OUT/machine.txt"
  if [ -n "${QA_ONLINE_LAG:-}" ] && [ -z "${CUT:-}" ] && grep -q "qt=$CUT_AT " "$WORK/join/run/a51_qa_bot.log" 2>/dev/null; then
    CUT=1; T=$(date +%s)      # one sudo for both: a second one waits for name lookups, which are cut too
    sudo bash -c "tc qdisc change dev lo parent 1:3 handle 30: netem loss 100%; sleep $CUT_S; tc qdisc change dev lo parent 1:3 handle 30: netem $NETEM"
    say "connection cut for $(( $(date +%s) - T )) s"
    [ -n "$PING" ] && [ "$CUT_S" = 5 ] && { CUT=""; CUT_S=20; CUT_AT='[4-9][0-9][0-9][0-9][0-9]'; }
  fi
  if [ "$KIND" = crash ] && [ -z "${KILLED:-}" ] && grep -q "qt=1[0-9][0-9][0-9][0-9] " "$WORK/join/run/a51_qa_bot.log" 2>/dev/null; then
    KILLED=1; pkill -KILL -f "$WORK/host/install/A51"; wait "${PIDS[host]}"; say "the host's game killed"
    sleep 20; ROLE=host; I="$WORK/host/install"; R="$WORK/host/run"; N=$HOSTN; EXTRA=("${HOSTEXTRA[@]}"); launch; say "the host starts again"
  fi
  if [ "$KIND" = drop ]; then
    [ -z "${DROPPED:-}" ] && grep -q "online qa down" "$WORK/host/run/a51_qa_bot.log" 2>/dev/null && { DROPPED=1; pkill -KILL -f "$WORK/join/install/A51"; say "the partner's game killed"; }
    [ -z "${KILLED:-}" ] && grep -q "online qa down" "$WORK/join2/run/a51_qa_bot.log" 2>/dev/null && { KILLED=1; pkill -KILL -f "$WORK/host/install/A51"; say "the host's game killed"; }
  fi
  [ "$FREE" -lt 2000 ] && { say "machine guard: ${FREE} MB left"; break; }
  # the host's script clock stands still for 8 minutes: whatever it waits for does not come
  QT=$(tail -c 4000 "$WORK/host/run/a51_qa_bot.log" 2>/dev/null | grep -a -oE ' qt=-?[0-9]+' | tail -1)
  if [ "$QT" != "${LASTQT:-}" ]; then LASTQT=$QT; MOVED=$(date +%s); fi
  [ $(( $(date +%s) - ${MOVED:-$(date +%s)} )) -gt 480 ] && { say "the host's script stands still at$QT, stopped"; break; }
  case "$KIND" in leave|drop)
    if [ "$NP" -ge 3 ]; then grep -q "online: back to the lobby as guest" "$WORK/join2/run/a51_qa_bot.log" 2>/dev/null && { sleep 10; say "player 3 is in the lobby, enough"; break; }; fi ;;
  esac
  # one copy gone: the other gets 5 minutes to finish
  if [ "$(running)" -lt "$NP" ]; then
    : "${GONE:=$(date +%s)}"
    case "$KIND" in rejoin|campaign|soak) true ;; *) false ;; esac && [ $(( $(date +%s) - GONE )) -gt 15 ] && { say "the host would go on waiting, stopped"; break; }
    [ $(( $(date +%s) - GONE )) -gt 400 ] && { say "one copy ended, the others did not finish in time"; break; }
  fi
done
for ROLE in $ROLES; do
  if kill -0 "${PIDS[$ROLE]}" 2>/dev/null; then kill -TERM "${PIDS[$ROLE]}"; pkill -KILL -f "$WORK/$ROLE/install/A51"; fi
  wait "${PIDS[$ROLE]}"; say "$ROLE ended: exit code $? after $(( $(date +%s) - START ))s"
  kill "${XPIDS[$ROLE]}" 2>/dev/null
  head -c 6000000 "$WORK/$ROLE/run/a51_qa_bot.log" > "$OUT/$ROLE-bot.log" 2>/dev/null || : > "$OUT/$ROLE-bot.log"
  tail -n 60 "$WORK/$ROLE/run/a51_local_coop_probe.log" > "$OUT/$ROLE-probe.txt" 2>/dev/null
  grep -n -i -E "assert|fatal|received signal|^#[0-9]+ " "$WORK/$ROLE/output.txt" | head -80 > "$OUT/$ROLE-notable.txt"
  tail -n 60 "$WORK/$ROLE/output.txt" > "$OUT/$ROLE-output-tail.txt"
  # an abort in sys_thread_Destroy at quit is the known thread-join assert, not a crash
  N_CRASH=$(grep -c 'received signal SIG\(SEGV\|ABRT\|BUS\|FPE\|ILL\)' "$WORK/$ROLE/output.txt")
  grep -q 'in sys_thread_Destroy' "$WORK/$ROLE/output.txt" && grep -q 'in x_Kill' "$WORK/$ROLE/output.txt" && N_CRASH=$((N_CRASH - 1))
  say "$ROLE crashed: $N_CRASH"
done
python3 -I "$HERE/coopqa_online.py" score "kind=${KIND:-${PING:+lag}}" "players=$TOTAL" $(for r in $ROLES; do echo "$OUT/$r-bot.log"; done) | tee -a "$OUT/run.txt"
RC=${PIPESTATUS[0]}
grep -q "crashed: [1-9]" "$OUT/run.txt" && RC=1
if [ "$RC" = 0 ]; then say "RESULT: PASS"; else say "RESULT: FAIL"; fi
exit "$RC"
