#!/usr/bin/env python3
"""coopqa_n - test for 3 and 4 local co-op players (TEST ONLY, 4-player line).

  coopqa_n.py gen <script-out> --players N
        The script the in-game QA bot plays on N virtual gamepads: each pad alone walks and
        looks while the others rest, then all walk at once; then an enemy-damage check.
  coopqa_n.py score <a51_qa_bot.log> --players N [--json FILE]
        One line per check, then RESULT: PASS or FAIL.
  coopqa_n.py selftest
        A simulated good run must PASS and every simulated fault must be caught.

Built on coopqa.py (the 2-player test): the same game log, parser and thresholds.  What is
judged is only what the game wrote to its own log (a51_qa_bot.log).
"""

import argparse
import json
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import coopqa as Q  # noqa: E402

SETTLE_MS = 15000
CYCLES = 2
GAP_MS = 500
WALK = (2500, 500)
LOOK = (1500, 500)
WALKALL = (2000, 500)
STILL_MAX = Q.STILL_MAX
MOVE_MIN = Q.MOVE_MIN
YAW_MIN = Q.YAW_MIN
YAW_STILL = Q.YAW_STILL
CONTACT = Q.CONTACT


def build_phases(n, settle_ms=SETTLE_MS, cycles=CYCLES):
    """Phases: (kind, player, cycle, start, end, check_end, actions)."""
    phases = []
    t = settle_ms
    for c in range(cycles):
        s = 1 if c % 2 == 0 else -1
        for k in range(n):
            hold, tail = WALK
            phases.append(Q.Phase("walk%d" % k, c, t, t + hold, t + hold + tail, [(k, "ly", 100 * s)]))
            t += hold + tail + GAP_MS
            hold, tail = LOOK
            phases.append(Q.Phase("look%d" % k, c, t, t + hold, t + hold + tail, [(k, "rx", 100 * s)]))
            t += hold + tail + GAP_MS
        hold, tail = WALKALL
        acts = [(k, "lx", (100 if k % 2 == 0 else -100) * s) for k in range(n)]
        phases.append(Q.Phase("walkall", c, t, t + hold, t + hold + tail, acts))
        t += hold + tail + GAP_MS
    return phases, t


def make_script(n):
    phases, end = build_phases(n)
    lines = ["# coopqa_n script players=%d settle=%d cycles=%d" % (n, SETTLE_MS, CYCLES),
             "# start_ms end_ms pad control value   (game time since the bot was armed)"]
    for p in phases:
        lines.append("# %s cycle %d" % (p.kind, p.cycle))
        for (pad, ctrl, val) in p.actions:
            lines.append("%d %d %d %s %d" % (p.start, p.end, pad, ctrl, val))
    lines.append("cmd %d dmgtest" % (end + 1000))
    lines.append("quit %d" % (end + 4000))
    return "\n".join(lines) + "\n"


# --------------------------------------------------------------------------------------------
# The screen parts (Apps/GameApp/main.cpp, LocalCoop_ViewRect)
# --------------------------------------------------------------------------------------------

def view_rect(i, n, w, h):
    mx, my = w // 2, h // 2
    if n == 2:
        return (0, 0, w, my) if i == 0 else (0, my, w, h)
    if n == 3:
        return [(0, 0, w, my), (0, my, mx, h), (mx, my, w, h)][i]
    if n == 4:
        return ((mx if i & 1 else 0), (0 if i < 2 else my), (w if i & 1 else mx), (my if i < 2 else h))
    return (0, 0, w, h)


# --------------------------------------------------------------------------------------------
# Checks
# --------------------------------------------------------------------------------------------

R, PASS, FAIL, NOEV, INFO = Q.Result, Q.PASS, Q.FAIL, Q.NOEV, Q.INFO


def check_startup(log, n):
    if log.armed_wall is None:
        last = ", ".join("%s" % s[2] for s in log.states[-4:]) or "no state change seen"
        return R("startup", FAIL, "the game never started a campaign level (last states: %s)" % last)
    if log.declared_players != n:
        return R("startup", FAIL, "the campaign started with %s players, %d asked for" % (log.declared_players, n))
    counts = [len(log.players.get(i, [])) for i in range(n)]
    if min(counts) < 20:
        return R("startup", FAIL, "too few samples per player: %s" % counts)
    return R("startup", PASS, "level %s, %d players, samples per player %s" % (log.level, n, counts))


def check_players(log, n):
    guids = []
    for i in range(n):
        g = set(s["guid"] for s in Q.before_kill(log, log.players.get(i, [])))
        if len(g) != 1:
            return R("n_players", FAIL, "player %d: guids %s" % (i, sorted(g)))
        guids.append(list(g)[0])
    if len(set(guids)) != n:
        return R("n_players", FAIL, "two players share an object: %s" % guids)
    extra = sorted(k for k in log.players if k >= n)
    if extra:
        return R("n_players", FAIL, "more players than asked for: %s" % extra)
    return R("n_players", PASS, "%d separate player objects" % n)


def check_pads(log, n):
    parts, bad = [], []
    for i in range(n):
        lst = log.players.get(i, [])
        pads = set(s["pad"] for s in lst)
        slots = set(s["slot"] for s in lst)
        parts.append("P%d pad %s slot %s" % (i, sorted(pads), sorted(slots)))
        if pads != {i} or slots != {i}:
            bad.append(i)
    if bad:
        return R("pads", FAIL, "players %s not on their own pad and slot: %s" % (bad, "; ".join(parts)))
    return R("pads", PASS, "; ".join(parts))


def _positions(log, n, t):
    return [Q.at(log.players.get(i, []), t) for i in range(n)]


def _touched(log, n, ph, mover, other):
    """The other player was within body contact of the mover during the phase."""
    for s in Q.between(log.players.get(mover, []), ph.start, ph.check_end):
        o = Q.at(log.players.get(other, []), s["qt"])
        if o is not None and Q.hdist(s, o) <= CONTACT:
            return True
    return False


def ev_walk(log, n, ph, k):
    a, b = _positions(log, n, ph.start), _positions(log, n, ph.check_end)
    if None in a or None in b:
        return None
    m = [Q.hdist(a[i], b[i]) for i in range(n)]
    bad = [i for i in range(n) if i != k and m[i] > STILL_MAX and not (m[i] < m[k] and _touched(log, n, ph, k, i))]
    return (m[k] >= MOVE_MIN, not bad, " ".join("P%d %dcm" % (i, m[i]) for i in range(n)))


def ev_look(log, n, ph, k):
    a, b = _positions(log, n, ph.start), _positions(log, n, ph.check_end)
    if None in a or None in b:
        return None
    m = [abs(Q.yaw_delta(a[i], b[i])) for i in range(n)]
    bad = [i for i in range(n) if i != k and m[i] > YAW_STILL]
    return (m[k] >= YAW_MIN, not bad, " ".join("P%d %.1fdeg" % (i, m[i] / 10.0) for i in range(n)))


def ev_walkall(log, n, ph):
    a, b = _positions(log, n, ph.start), _positions(log, n, ph.check_end)
    if None in a or None in b:
        return None
    m = [Q.hdist(a[i], b[i]) for i in range(n)]
    return (min(m) >= MOVE_MIN, True, " ".join("P%d %dcm" % (i, m[i]) for i in range(n)))


def aggregate(name, per):
    have = [(c, e) for (c, e) in per if e is not None]
    text = "; ".join("c%d: %s" % (c, e[2]) for (c, e) in have) or "no samples in any window"
    cross = [c for (c, e) in have if e[0] and not e[1]]
    good = [c for (c, e) in have if e[0] and e[1]]
    if cross:
        return R(name, FAIL, "another player reacted too (cycle %s). %s" % (cross, text))
    if good:
        return R(name, PASS, text)
    return R(name, NOEV, "the driven player never did it. %s" % text)


def check_layout(log, n, last_qt):
    views = {i: [v for v in log.views.get(i, []) if 0 <= v["qt"] < last_qt] for i in range(n)}
    if any(len(views[i]) < 3 for i in range(n)):
        return R("layout", NOEV, "view lines per view: %s" % [len(views[i]) for i in range(n)])
    vps = {i: set(v["vp"] for v in views[i]) for i in range(n)}
    if any(len(vps[i]) != 1 for i in range(n)):
        return R("layout", FAIL, "viewports change during the run: %s" % {i: sorted(vps[i]) for i in range(n)})
    vp = {i: list(vps[i])[0] for i in range(n)}
    w = max(r[2] for r in vp.values())
    h = max(r[3] for r in vp.values())
    bad = []
    for i in range(n):
        want = view_rect(i, n, w, h)
        if any(abs(vp[i][j] - want[j]) > 2 for j in range(4)):
            bad.append("view %d %s, wanted %s" % (i, vp[i], want))
    counts = sorted(set(v["views"] for i in range(n) for v in views[i]))
    if counts != [n]:
        bad.append("the renderer drew %s views" % counts)
    # each camera on its own player, when the players stand apart
    checked = wrong = 0
    for i in range(n):
        for v in views[i]:
            p = [Q.at_lerp(log.players.get(k, []), v["qt"]) for k in range(n)]
            if None in p:
                continue
            d = [math.hypot(v["eye"][0] - q["x"], v["eye"][2] - q["z"]) for q in p]
            others = [d[k] for k in range(n) if k != i]
            if min(others) - d[i] < 150 and d[i] > 60:
                continue        # too close together to tell
            checked += 1
            if d[i] > min(others):
                wrong += 1
    if checked == 0:
        bad.append("no view sample with the players apart enough to tell them apart")
    elif wrong:
        bad.append("%d of %d view samples sat nearer to another player" % (wrong, checked))
    if bad:
        return R("layout", FAIL, "; ".join(bad))
    return R("layout", PASS, "%d views %s on a %dx%d screen, %d eye samples on their own player" % (
        n, [vp[i] for i in range(n)], w, h, checked))


def check_bodies(log, n):
    if not log.bodies:
        return R("bodies", NOEV, "no body lines")
    bad, parts = [], []
    for v in range(n):
        lst = [b for b in log.bodies.get(v, []) if b[2] >= 1]
        if not lst:
            bad.append("view %d: no body lines" % v)
            continue
        wrong_count = len([1 for (d, f, o, w) in lst if o != n - 1])
        missing = len([1 for (d, f, o, w) in lst if w < o])
        drawn = sum(d for (d, f, o, w) in lst)
        if wrong_count:
            bad.append("view %d: not %d other players in %d seconds" % (v, n - 1, wrong_count))
        if missing:
            bad.append("view %d: another player had no body in %d seconds" % (v, missing))
        if drawn == 0:
            bad.append("view %d: no other player's body was ever drawn" % v)
        parts.append("view %d: bodies drawn in %d frames" % (v, drawn))
    if bad:
        return R("bodies", FAIL, "; ".join(bad))
    return R("bodies", PASS, "; ".join(parts))


def check_bot(log, n, phases):
    problems = []
    if sorted(log.attached) != list(range(n)) or not all(log.attached.values()):
        problems.append("virtual pads attached: %s" % log.attached)
    if log.errors:
        problems.append("bot errors: %s" % log.errors[:2])
    seen = {}
    for (qt, pad, name, raw) in log.controls:
        seen.setdefault((pad, name), []).append((qt, raw))
    total = hit = 0
    for ph in phases:
        for (pad, ctrl, val) in ph.actions:
            total += 1
            evs = seen.get((pad, ctrl), [])
            want = Q.raw_value(ctrl, val)
            pressed = [q for (q, r) in evs if r == want and ph.start <= q <= ph.start + 1000]
            released = [q for (q, r) in evs if r == Q.rest_value(ctrl) and ph.end <= q <= ph.end + 1000]
            if pressed and released:
                hit += 1
    if total == 0 or hit < 0.95 * total:
        problems.append("only %d of %d scheduled control changes appear in the log" % (hit, total))
    return R("bot_drove", FAIL if problems else PASS,
             "; ".join(problems) if problems else "%d of %d control changes seen, %d pads" % (hit, total, n))


def check_enemy_health(log, n):
    """Damage players deal to enemies: the difficulty's percent plus 25 per player beyond 2."""
    want = 150.0 + 25.0 * (n - 2)
    hits = []
    for line in log.raw:
        if "enemy damage:" in line and " raw=" in line:
            try:
                raw = float(line.split(" raw=")[1].split()[0])
                taken = float(line.split(" taken=")[1].split()[0])
                players = int(line.split(" players=")[1].split()[0]) if " players=" in line else 2
            except (IndexError, ValueError):
                continue
            hits.append((raw, taken, players))
    if not hits:
        return R("enemy_health", INFO, "no hit on an enemy in this run")
    bad = [h for h in hits if h[2] != n or abs(h[1] - h[0] * 100.0 / want) > 0.02]
    if bad:
        return R("enemy_health", FAIL, "%d of %d hits not scaled to %d%% for %d players, e.g. %s" % (len(bad), len(hits), want, n, bad[0]))
    return R("enemy_health", PASS, "%d hits scaled to %d%% (%d players)" % (len(hits), want, n))


REQUIRED = ["startup", "n_players", "pads", "no_fall", "alive", "bot_drove", "completed",
            "layout", "bodies", "asserts", "walkall"]


def score(log, n):
    phases, end = build_phases(n)
    res = [check_startup(log, n), check_players(log, n), check_pads(log, n),
           Q.check_no_fall(log), Q.check_alive(log), check_bot(log, n, phases),
           Q.check_completed(log, phases)]
    req = list(REQUIRED)
    for k in range(n):
        req += ["walk%d" % k, "look%d" % k]
        res.append(aggregate("walk%d" % k, [(p.cycle, ev_walk(log, n, p, k)) for p in phases if p.kind == "walk%d" % k]))
        res.append(aggregate("look%d" % k, [(p.cycle, ev_look(log, n, p, k)) for p in phases if p.kind == "look%d" % k]))
    res.append(aggregate("walkall", [(p.cycle, ev_walkall(log, n, p)) for p in phases if p.kind == "walkall"]))
    res.append(check_layout(log, n, end))
    res.append(check_bodies(log, n))
    res.append(Q.check_asserts(log, required=True))
    eh = check_enemy_health(log, n)
    res.append(eh)
    if eh.status != INFO:
        req.append("enemy_health")     # a hit on an enemy must be scaled right
    return res, req


# --------------------------------------------------------------------------------------------
# Self-test: a simulated log written the way the game writes it
# --------------------------------------------------------------------------------------------

FAULTS = ["missing_player", "crossed_pad", "frozen_pad", "wrong_layout", "no_body", "one_pad_two_players",
          "assert", "no_finish", "wrong_health"]


def simulate(n, fault=None):
    phases, end = build_phases(n)
    w, h = 640, 360
    lines = []
    wall0 = 20000

    def L(qt, msg):
        lines.append("wall=%d qt=%d %s" % (wall0 + max(qt, 0), qt, msg))

    nn = n - 1 if fault == "missing_player" else n
    for k in range(nn):
        L(-5000, "pad %d attached: instance id %d, is_gamepad=1" % (k, k + 1))
    L(-1000, "campaign BeginGame done: players=%d level=1000" % nn)
    L(0, "armed: settle")
    # positions and yaws by time
    pos = {i: [i * 150.0, 0.0] for i in range(n)}
    yaw = {i: 0 for i in range(n)}
    # controls
    for ph in phases:
        for (pad, ctrl, val) in ph.actions:
            L(ph.start, "pad %d %s = %d" % (pad, ctrl, Q.raw_value(ctrl, val)))
            L(ph.end, "pad %d %s = %d" % (pad, ctrl, Q.rest_value(ctrl)))
    t = 0
    while t <= end + 3000:
        for ph in phases:
            if ph.start <= t < ph.end:
                for (pad, ctrl, val) in ph.actions:
                    movers = [pad]
                    if fault == "crossed_pad" and pad == 0:
                        movers = [0, n - 1]
                    if fault == "frozen_pad" and pad == n - 1:
                        movers = []
                    for m in movers:
                        if ctrl == "ly":
                            pos[m][1] += 0.5 * 200 * (1 if val > 0 else -1)
                        elif ctrl == "lx":
                            pos[m][0] += 0.5 * 200 * (1 if val > 0 else -1)
                        elif ctrl == "rx":
                            yaw[m] = (yaw[m] + 150) % 3600
        for i in range(nn):
            if fault == "no_finish" and t > end - 4000:
                continue
            pad = i
            if fault == "one_pad_two_players" and i == n - 1:
                pad = 0
            L(t, "player %d guid=%X slot=%d pad=%d pos=%d,100,%d yaw=%d pitch=0 hp=100 weapon=pistol ammo=50 inclip=10 perclip=10 cinema=0"
              % (i, 0xA000 + i, i, pad, pos[i][0], pos[i][1], yaw[i]))
        if t % 1000 == 0:
            for i in range(nn):
                r = view_rect(i, n, w, h)
                if fault == "wrong_layout" and i == 0:
                    r = (0, 0, w, h)
                L(t, "view %d viewport=%d,%d,%d,%d eye=%d,172,%d frames=60 views=%d" % (i, r[0], r[1], r[2], r[3], pos[i][0], pos[i][1], nn))
                wb = (n - 2) if (fault == "no_body" and i == 1) else (n - 1)
                L(t, "bodies view=%d drawn=50 frames=60 others=%d with_body=%d" % (i, nn - 1, wb))
        t += 500
    pct = 150.0 + 25.0 * (n - 2)
    if fault == "wrong_health":
        pct = 150.0
    L(end + 1500, "enemy damage: character from player raw=10.00 taken=%.2f health=50.0 max=50.0 pct=%.0f players=%d" % (10.0 * 100.0 / pct, pct, n))
    if fault == "assert":
        L(end - 2000, "ASSERT #1 PlayerLoco.cpp:149 Weapon not supported in mp!")
    if fault != "no_finish":
        L(end + 4000, "script finished")
    lines.sort(key=lambda s: int(s.split()[0][5:]))
    return "\n".join(lines) + "\n"


def selftest():
    bad = 0
    for n in (3, 4):
        res, req = score(Q.parse_log(simulate(n)), n)
        ok, failed, noev = Q.verdict(res, req)
        print("players=%d good run: %s %s" % (n, "PASS" if ok else "FAIL", (failed, noev) if not ok else ""))
        if not ok:
            bad += 1
            print(Q.render(res, req, ok, failed, noev))
        for f in FAULTS:
            res, req = score(Q.parse_log(simulate(n, f)), n)
            ok, failed, noev = Q.verdict(res, req)
            fails = [r.name for r in res if r.status == FAIL]
            caught = (not ok) or fails
            print("players=%d fault %-20s %s  (failed: %s)" % (n, f, "caught" if caught else "MISSED", ",".join(fails) or ",".join(noev)))
            if not caught:
                bad += 1
    print("SELFTEST: %s" % ("PASS" if bad == 0 else "FAIL (%d)" % bad))
    return 0 if bad == 0 else 1


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd")
    g = sub.add_parser("gen")
    g.add_argument("out")
    g.add_argument("--players", type=int, required=True, choices=[3, 4])
    s = sub.add_parser("score")
    s.add_argument("log")
    s.add_argument("--players", type=int, required=True, choices=[3, 4])
    s.add_argument("--json")
    sub.add_parser("selftest")
    a = ap.parse_args(argv)
    if a.cmd == "gen":
        with open(a.out, "w") as f:
            f.write(make_script(a.players))
        print("wrote %s for %d players" % (a.out, a.players))
        return 0
    if a.cmd == "selftest":
        return selftest()
    if a.cmd == "score":
        try:
            text = open(a.log, errors="replace").read()
        except IOError as e:
            print("cannot read %s: %s\nRESULT: FAIL (no log)" % (a.log, e))
            return 1
        log = Q.parse_log(text)
        res, req = score(log, a.players)
        ok, failed, noev = Q.verdict(res, req)
        print("coopqa_n score: players=%d log=%s (%d lines)" % (a.players, a.log, log.lines))
        print(Q.render(res, req, ok, failed, noev))
        if a.json:
            with open(a.json, "w") as f:
                json.dump({"players": a.players, "ok": ok, "failed": failed, "no_evidence": noev,
                           "results": [r.as_dict() for r in res]}, f, indent=1)
        return 0 if ok else 1
    ap.print_help()
    return 2


if __name__ == "__main__":
    sys.exit(main())
