#!/usr/bin/env python3
"""coopqa_n - test for 3 and 4 local co-op players (TEST ONLY, 4-player line).

  coopqa_n.py gen <script-out> --players N [--kbm]
        The script the in-game QA bot plays on N virtual gamepads: each pad alone walks and
        looks while the others rest, then all walk at once; then the last player joins player 1,
        goes down and player 1 revives him; then an enemy-damage check.
        --kbm: keyboard and mouse are player 1's own input (kbm_separate=1, input map 0,1,2..):
        player 1 walks with the bot's W key, players 2.. on pads 0..; no pad may move player 1.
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
import re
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


KBD = 9            # the bot's keyboard in the script ("pad" 9)
JOIN_MS = 1500     # after the join press, before the down
REVIVE_HOLD_MS = 6000
REVIVE_MS = 9000


def pad_of(k, kbm):
    """The bot pad that drives player k (None: the keyboard drives him)."""
    if kbm:
        return None if k == 0 else k - 1
    return k


def build_phases(n, kbm=False, settle_ms=SETTLE_MS, cycles=CYCLES):
    """Phases (walk/look per player, walk all), then the revive window. Returns
    (phases, revive_start, end)."""
    phases = []
    t = settle_ms
    for c in range(cycles):
        s = 1 if c % 2 == 0 else -1
        for k in range(n):
            pad = pad_of(k, kbm)
            hold, tail = WALK
            act = (KBD, "kw" if s > 0 else "ks", 100) if pad is None else (pad, "ly", 100 * s)
            phases.append(Q.Phase("walk%d" % k, c, t, t + hold, t + hold + tail, [act]))
            t += hold + tail + GAP_MS
            if pad is None:
                continue        # no mouse in the bot: the keyboard player does not look
            hold, tail = LOOK
            phases.append(Q.Phase("look%d" % k, c, t, t + hold, t + hold + tail, [(pad, "rx", 100 * s)]))
            t += hold + tail + GAP_MS
        hold, tail = WALKALL
        acts = []
        for k in range(n):
            pad = pad_of(k, kbm)
            acts.append((KBD, "kd" if s > 0 else "ka", 100) if pad is None else (pad, "lx", (100 if k % 2 == 0 else -100) * s))
        phases.append(Q.Phase("walkall", c, t, t + hold, t + hold + tail, acts))
        t += hold + tail + GAP_MS
    revive = t
    t += REVIVE_MS + GAP_MS
    return phases, revive, t


ENEMY_HITS_MS = [1000, 4000, 8000, 13000, 20000]   # after arming: before the enemies wreck the run


REALISTIC_KILL_MS = list(range(500, 150000, 3000))   # killnear every 3 s: the level's spawns keep making enemies


def make_enemy_script(n, realistic=False):
    """--enemy: a level with enemies; only hits on enemies are judged (the bot players stand still
    and enemies attack them, so walking and revive are judged on the quiet first level).
    --realistic: Realistic Co-op; enemies near the players die every 3 s for 2.5 minutes so the
    level's spawns make more (and the extra copies show in the log)."""
    lines = ["# coopqa_n script players=%d enemy=1 realistic=%d settle=%d" % (n, int(realistic), SETTLE_MS)]
    # The bot only switches on (menu presses included) when the script has a controller event:
    # one at rest, so nobody moves.
    lines.append("%d %d 0 rx 0" % (SETTLE_MS - 2000, SETTLE_MS - 1000))
    cmds = [(SETTLE_MS + ms, "dmgtest") for ms in ENEMY_HITS_MS]
    if realistic:
        cmds += [(SETTLE_MS + ENEMY_HITS_MS[-1] + 2000 + ms, "killnear") for ms in REALISTIC_KILL_MS]
    for ms, c in sorted(cmds):
        lines.append("cmd %d %s" % (ms, c))
    lines.append("quit %d" % (max(ms for ms, _ in cmds) + 4000))
    return "\n".join(lines) + "\n"


def check_realistic(log, n):
    """Realistic Co-op: the extra enemies made at the level's own spawns (QA lines 'realistic: extra')."""
    extras = [l for l in log.raw if "realistic: extra " in l]
    if not extras:
        return R("realistic_extras", INFO, "no extra enemy in this run (no level spawn made an enemy)")
    return R("realistic_extras", PASS, "%d extra enemies at the level's spawns, last: %s" % (len(extras), extras[-1].split("realistic: ", 1)[1][:160]))


TRACE_KILL_MS = list(range(500, 180000, 2000))    # killnear every 2 s from the start, 3 minutes (run 20: the first room downed player 1 before 17 s)


def make_trace_script(n):
    """--trace: a level's script, traced (A51_QA_TRACE): the players stand still while every
    enemy within 30 m dies every 4 s; the log lists each script action that finishes, so a
    3-player and a 4-player run can be compared (The Last Stand stall with 4 players)."""
    lines = ["# coopqa_n script players=%d trace=1 settle=%d" % (n, SETTLE_MS)]
    lines.append("%d %d 0 rx 0" % (SETTLE_MS - 2000, SETTLE_MS - 1000))   # switches the bot on
    # player 2 fires the turret for 6 s while the others see him (v0.43 crash: its muzzle flash)
    lines.append("%d %d 1 rt 100" % (40000, 46000))
    # from the level start, not after the settle time: the first room downed player 1 at 9 s (run 22)
    # killnear, and the turrets and what carries them (The Last Stand); the script runs in time order
    cmds = [(ms, "killnear") for ms in TRACE_KILL_MS] + [(ms, "turretdump") for ms in (3100, 60100, 150100)] \
        + [(20300, "manturret"), (6300, "ctltest"), (8300, "flashon"), (14300, "flashcheck"), (23300, "turretcheck"), (30300, "turretyaw"), (33300, "turretcheck"), (50300, "turretcheck"), (70300, "leaveturret"), (73300, "turretcheck")]
    for ms, c in sorted(cmds):
        lines.append("cmd %d %s" % (ms, c))
    lines.append("quit %d" % (TRACE_KILL_MS[-1] + 20000))
    return "\n".join(lines) + "\n"


def make_drop_script(n):
    """--drop: drop-in / drop-out (owner 2026-12-01) on The Last Stand, starting with 2 players:
    a 3rd and a 4th join, player 2 leaves (3 and 4 move up), a 4th joins again; killnear keeps
    the room quiet and lets a team death reload the checkpoint with the new count."""
    lines = ["# coopqa_n script players=%d drop=1 settle=%d" % (n, SETTLE_MS)]
    lines.append("%d %d 0 rx 0" % (SETTLE_MS - 2000, SETTLE_MS - 1000))   # switches the bot on
    cmds = [(ms, "killnear") for ms in range(500, 30000, 2000)]
    cmds += [(5100, "dropcheck"), (8100, "dropin"), (10100, "dropcheck"), (12100, "dropin"), (14100, "dropcheck"),
             (16100, "dropout1"), (18100, "dropcheck"), (20100, "dropin"), (22100, "dropcheck"),
             (60100, "dropcheck"), (120100, "dropcheck")]
    for ms, c in sorted(cmds):
        lines.append("cmd %d %s" % (ms, c))
    lines.append("quit %d" % 140000)
    return "\n".join(lines) + "\n"


def make_diff_script(n):
    """--diff: difficulties (owner 2026-12-02).  The game's Campaign Difficulty Easy/Medium/Hard
    (set like the pause menu's Profile Options) and the damage player 1 takes from an enemy's hit
    on each; then our Splitscreen Co-op difficulty Easy/Normal/Hard and the damage enemies take
    from player 1 on each.  Ends on Medium and Normal."""
    lines = ["# coopqa_n script players=%d diff=1 settle=%d" % (n, SETTLE_MS)]
    lines.append("%d %d 0 rx 0" % (SETTLE_MS - 2000, SETTLE_MS - 1000))   # switches the bot on
    cmds, t = [], 4000
    for l in range(3):      # co-op first, while the level's enemies are still alive
        cmds.append((t, "coopdiff%d" % l))
        cmds += [(t + 500 + 700 * k, "dmgtest") for k in range(4)]   # retried: an enemy may ignore pain for a moment
        t += 3500
    for d in range(3):
        cmds.append((t, "gamediff%d" % d))
        cmds += [(t + 400 * (k + 1), "hurttest") for k in range(3)]
        t += 2000
    cmds += [(t, "gamediff1"), (t + 200, "coopdiff1")]
    for ms, c in sorted(cmds):
        lines.append("cmd %d %s" % (ms, c))
    lines.append("quit %d" % (t + 6000))
    return "\n".join(lines) + "\n"


def score_diff(log, n):
    res = [Q.check_asserts(log, required=True)]
    req = ["asserts", "game_setting", "game_damage", "coop_scaling"]
    raw = getattr(log, "raw", []) or []
    names = ["Easy", "Medium", "Hard"]
    # the game's difficulty is set (Hard too) ...
    sets = []
    for ln in raw:
        m = re.search(r"gamediff: set (\d) now g_Difficulty=(\d) \((\w+)\) profile=(\d) \| (.*)", ln)
        if m:
            sets.append(m.groups())
    ok_set = [s[0] for s in sets[:3]] == ["0", "1", "2"] and all(s[0] == s[1] == s[3] for s in sets)
    res.append(R("game_setting", PASS if ok_set else FAIL, "; ".join("%s -> %s (%s)" % (s[0], s[1], s[2]) for s in sets[:3]) or "no gamediff lines"))
    for s in sets[:3]:
        res.append(R("values_" + names[int(s[0])].lower(), INFO, s[4]))
    # ... and changes the damage player 1 takes from the same enemy hit
    cur, last_pd, per = None, None, {0: [], 1: [], 2: []}
    for ln in raw:
        m = re.search(r"gamediff: set (\d)", ln)
        if m:
            cur = int(m.group(1)); continue
        m = re.search(r"player damage: \S+ difficulty=(\w+) scalar=([-+\d.]+)% raw=([\d.]+) taken=([\d.]+)", ln)
        if m:
            last_pd = m.groups(); continue
        m = re.search(r"hurttest: .*\(lost ([-\d.]+)", ln)
        if m and cur is not None and cur in per:
            per[cur].append((float(m.group(1)), last_pd))
            last_pd = None
    lost = {d: (sum(x[0] for x in v) / len(v) if v else None) for d, v in per.items()}
    detail = ", ".join("%s lost %s (scalar %s)" % (names[d], "%.2f" % lost[d] if lost[d] is not None else "-",
                                                    per[d][0][1][1] + "%" if per[d] and per[d][0][1] else "?") for d in range(3))
    if any(lost[d] is None for d in range(3)):
        res.append(R("game_damage", NOEV, "no hurttest on every difficulty: " + detail))
    elif lost[0] <= lost[1] <= lost[2] and lost[0] < lost[2]:
        res.append(R("game_damage", PASS, detail))
    else:
        res.append(R("game_damage", FAIL, "damage taken does not grow Easy -> Hard: " + detail))
    # our co-op difficulty: enemies take 100/pct of the players' damage
    want = {"Easy": 100.0, "Normal": 150.0, "Hard": 200.0}
    extra = 25.0 * max(0, n - 2)
    cur, seen, bad = None, {}, []
    for ln in raw:
        m = re.search(r"coopdiff: (\w+) ", ln)
        if m:
            cur = m.group(1); continue
        m = re.search(r"enemy damage: .* raw=([\d.]+) taken=([\d.]+) .* pct=(\d+)", ln)
        if m and cur in want:
            r_, t_, p_ = float(m.group(1)), float(m.group(2)), float(m.group(3))
            seen.setdefault(cur, []).append(p_)
            if abs(p_ - (want[cur] + extra)) > 0.5 or abs(t_ - r_ * 100.0 / p_) > 0.02:
                bad.append("%s raw=%.2f taken=%.2f pct=%.0f" % (cur, r_, t_, p_))
    detail = ", ".join("%s %s%% (%d hits)" % (k, "%.0f" % seen[k][0] if seen.get(k) else "-", len(seen.get(k, []))) for k in want)
    if len(seen) < 3:
        res.append(R("coop_scaling", NOEV, "not every co-op difficulty hit an enemy: " + detail))
    else:
        res.append(R("coop_scaling", FAIL if bad else PASS, ("wrong: " + "; ".join(bad[:3])) if bad else detail))
    return res, req


def score_drop(log, n):
    res = [Q.check_asserts(log, required=True)]
    req = ["asserts"]
    text = "\n".join(getattr(log, "raw", []) or [])
    ins = re.findall(r"drop-in: player (\d+) joined .* now (\d+) players, slot=(-?\d+)", text)
    outs = re.findall(r"drop-out: player (\d+) left .* now (\d+) players", text)
    want_in = [("3", "3", "2"), ("4", "4", "3"), ("2", "4", "1")]   # pad 2 rejoins as player 2, 2nd screen
    ok_in = ins[:3] == want_in
    res.append(R("drop_in", PASS if ok_in else FAIL, "joins (player, count, slot): %s, wanted %s" % (ins, want_in)))
    ok_out = outs[:1] == [("2", "3")]
    res.append(R("drop_out", PASS if ok_out else FAIL, "leaves (player, count): %s, wanted [('2', '3')]" % (outs,)))
    checks = re.findall(r"dropcheck: (consistent|MISMATCH)[^\n]*", text)
    bad = [c for c in checks if c != "consistent"]
    res.append(R("counts", PASS if checks and not bad else FAIL,
                 "%d checks, %d mismatched (co-op, network, server, config counts and each player's number)" % (len(checks), len(bad))))
    req += ["drop_in", "drop_out", "counts"]
    return res, req


def score_trace(log, n):
    res = [check_startup(log, n), check_players(log, n), Q.check_asserts(log, required=True)]
    req = ["startup", "n_players", "asserts"]
    text = "\n".join(getattr(log, "raw", []) or [])
    done = text.count(" done: ")
    errs = text.count(" ERROR: ")
    kills = sum(int(m) for m in re.findall(r"killnear: (\d+) enemies killed", text))
    res.append(R("trace", INFO, "%d script actions done, %d errors, %d enemies killed" % (done, errs, kills)))
    return res, req


def make_reload_script(n):
    """--reload: every player gets the rifle (and a 2nd for the dual rifles), shotgun and pistol;
    all empty their clip and reload every 3 s, 3 times per gun (rifle, dual rifles,
    shotgun, pistol); half the time everyone walks forward and back.  The game logs
    "reload desync" when the 1st-person arms and the gun don't play the same reload frame for
    frame (owner 2026-11-30: left hand frozen during reloads)."""
    lines = ["# coopqa_n script players=%d reload=1 settle=%d" % (n, SETTLE_MS)]
    lines.append("%d %d 0 rx 0" % (SETTLE_MS - 2000, SETTLE_MS - 1000))   # switches the bot on
    t0 = SETTLE_MS + 1000
    lines.append("cmd %d guns" % t0)
    t = t0 + 4000
    # each of the 4 guns once, 3 reloads each (run 23: the slow test machine ended the longer
    # script before the 3rd gun)
    for gun in range(4):
        if gun:
            lines.append("cmd %d nextgun" % t)
            t += 3000
        for k in range(3):
            lines.append("cmd %d reloadall" % t)
            if (gun + k) % 2:
                for pad in range(n):        # walk forward then back while this reload plays
                    lines.append("%d %d %d ly %d" % (t, t + 1200, pad, 60))
                    lines.append("%d %d %d ly %d" % (t + 1300, t + 2500, pad, -60))
            t += 3000
    lines.append("quit %d" % (t + 3000))
    return "\n".join(lines) + "\n"


def score_reload(log, n):
    res = [check_startup(log, n), check_players(log, n), Q.check_asserts(log, required=True)]
    req = ["startup", "n_players", "asserts", "reload_sync"]
    text = "\n".join(getattr(log, "raw", []) or [])
    starts = len(re.findall(r"reload start slot=", text))
    bad = re.findall(r"reload desync .*", text)
    if starts == 0:
        res.append(R("reload_sync", NOEV, "no reload started"))
    elif bad:
        res.append(R("reload_sync", FAIL, "%d of %d reloads out of sync; first: %s" % (len(bad), starts, bad[0][:160])))
    else:
        res.append(R("reload_sync", PASS, "%d reloads, arms and gun in sync" % starts))
    return res, req


def score_enemy(log, n, realistic=False):
    res = [check_startup(log, n), check_players(log, n), check_pads(log, n),
           Q.check_asserts(log, required=True), check_enemy_health(log, n, realistic)]
    req = ["startup", "n_players", "pads", "asserts", "enemy_health"]
    eh = res[-1]
    if eh.status == INFO:
        res[-1] = R("enemy_health", NOEV, eh.detail if hasattr(eh, "detail") else "no hit on an enemy")
    if realistic:
        # 2.5 minutes standing in a fight: the bots get downed and the checkpoint reload makes new
        # player objects, which is not a player-count fault (run 80)
        if res[1].status == FAIL and any("SM_RELOAD_CHECKPOINT" in l for l in log.raw):
            res[1] = R("n_players", INFO, "players recreated by a checkpoint reload: " + str(getattr(res[1], "detail", "")))
            req.remove("n_players")
        res.append(check_realistic(log, n))     # reported, not required: depends on the level's spawns
    return res, req


def make_script(n, kbm=False):
    phases, revive, end = build_phases(n, kbm)
    lines = ["# coopqa_n script players=%d kbm=%d settle=%d cycles=%d" % (n, int(kbm), SETTLE_MS, CYCLES),
             "# start_ms end_ms pad control value   (game time since the bot was armed; pad 9 = keyboard)"]
    for p in phases:
        lines.append("# %s cycle %d" % (p.kind, p.cycle))
        for (pad, ctrl, val) in p.actions:
            lines.append("%d %d %d %s %d" % (p.start, p.end, pad, ctrl, val))
    # revive: the last player joins player 1 (Back), goes down, player 1 holds Use beside him
    last = n - 1
    lines.append("# player %d joins player 1, goes down, player 1 revives him" % (last + 1))
    lines.append("%d %d %d back 100" % (revive, revive + 300, pad_of(last, kbm)))
    lines.append("cmd %d down%d" % (revive + JOIN_MS, last))
    p0 = pad_of(0, kbm)
    use = (KBD, "ktab") if p0 is None else (p0, "x")
    lines.append("%d %d %d %s 100" % (revive + JOIN_MS + 1000, revive + JOIN_MS + 1000 + REVIVE_HOLD_MS, use[0], use[1]))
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


def check_pads(log, n, kbm=False):
    """Each player on his own game device: device k (keyboard/mouse separate: device 0 is the
    keyboard and mouse for player 1, devices 1.. the pads)."""
    parts, bad = [], []
    for i in range(n):
        lst = log.players.get(i, [])
        pads = set(s["pad"] for s in lst)
        slots = set(s["slot"] for s in lst)
        parts.append("P%d device %s slot %s" % (i, sorted(pads), sorted(slots)))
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
    elif wrong * 100 > checked:
        # A camera on the wrong player is wrong in nearly every sample.  A stray one comes from
        # the interpolated positions when a player is moved (regroup, revive): 1 of 1752 in
        # build 17.  More than 1% fails.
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
    keys = {}
    for line in log.raw:
        if " key " in line and " = " in line:
            try:
                qt = int(line.split(" qt=")[1].split()[0])
                name = line.split(" key ")[1].split(" = ")[0].strip()
                val = int(line.split(" = ")[1].split()[0])
            except (IndexError, ValueError):
                continue
            keys.setdefault(name, []).append((qt, val))
    total = hit = 0
    for ph in phases:
        for (pad, ctrl, val) in ph.actions:
            total += 1
            if pad == KBD:
                evs = keys.get(ctrl, [])
                if [q for (q, v) in evs if v == 1 and ph.start <= q <= ph.start + 1000] and \
                   [q for (q, v) in evs if v == 0 and ph.end <= q <= ph.end + 1000]:
                    hit += 1
                continue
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


def check_enemy_health(log, n, realistic=False):
    """Damage players deal to enemies: the difficulty's percent plus 25 per player beyond 2.
    Realistic Co-op: 100% for enemies, 100 + 50 per player for bosses."""
    want = 100.0 if realistic else 150.0 + 25.0 * (n - 2)
    hits = []
    for line in log.raw:
        if "enemy damage:" in line and " raw=" in line:
            try:
                raw = float(line.split(" raw=")[1].split()[0])
                taken = float(line.split(" taken=")[1].split()[0])
                players = int(line.split(" players=")[1].split()[0]) if " players=" in line else 2
                boss = int(line.split(" boss=")[1].split()[0]) if " boss=" in line else 0
            except (IndexError, ValueError):
                continue
            hits.append((raw, taken, players, boss))
    if not hits:
        return R("enemy_health", INFO, "no hit on an enemy in this run")

    def want_for(h):
        return (100.0 + 50.0 * n) if (realistic and h[3]) else want
    bad = [h for h in hits if h[2] != n or abs(h[1] - h[0] * 100.0 / want_for(h)) > 0.02]
    if bad:
        return R("enemy_health", FAIL, "%d of %d hits not scaled to %d%% for %d players, e.g. %s" % (len(bad), len(hits), want, n, bad[0]))
    return R("enemy_health", PASS, "%d hits scaled to %d%% (%d players)" % (len(hits), want, n))


def check_revive(log, n, revive_qt):
    """The last player goes down (not dead) after lethal damage while the others are up, and
    player 1 holding Use beside him gets him up."""
    last = n - 1
    downed, revived, bled = [], [], []
    for line in log.raw:
        if " coop " not in line or " slot=" not in line:
            continue
        try:
            qt = int(line.split(" qt=")[1].split()[0])
            what = line.split(" coop ")[1].split()[0]
            slot = int(line.split(" slot=")[1].split()[0])
        except (IndexError, ValueError):
            continue
        if slot != last or qt < revive_qt:
            continue
        {"downed": downed, "revived": revived, "bledout": bled}.get(what, []).append(qt)
    cmd = [l for l in log.raw if "down player %d:" % last in l]
    if not cmd:
        return R("revive", NOEV, "the down command for player %d never ran" % (last + 1))
    if "no player" in cmd[0]:
        return R("revive", FAIL, "player %d did not exist for the down command" % (last + 1))
    if not downed:
        return R("revive", FAIL, "player %d did not go down after lethal damage" % (last + 1))
    if not revived:
        return R("revive", FAIL, "player %d went down but was not revived while player 1 held Use%s" % (
            last + 1, " (bled out)" if bled else ""))
    return R("revive", PASS, "player %d of %d went down and player 1 revived him after %d ms" % (last + 1, n, revived[0] - downed[0]))


SETUP_EXPECT = [
    ("start", "players=4 kbm=0 assign=2,3,4,5 present=01111"),
    ("right", "players=4 kbm=0 assign=3,2,4,5 present=01111"),       # pad 1 right: swaps with pad 2
    ("left2", "players=4 kbm=0 assign=0,3,4,5 present=01111"),       # back, then off every part
    ("drop", "players=4 kbm=0 assign=0,3,4,2 present=01111"),        # mouse drop on player 4
    ("kbm", "players=4 kbm=1 assign=1,3,4,2 present=11111"),         # keyboard/mouse takes the free part
    ("saved", "players=4 kbm=1 input=0,2,3,1"),                      # devices: kb/mouse 0, pad p -> p+1
    ("kbm off", "players=4 kbm=1 assign=0,3,4,2 present=11111"),     # KB+M moved off every player
    ("unpaired", "players=4 kbm=0 input=3,1,2,0"),                   # saved as not separate: pad p -> p
]


def check_setup(log, n):
    """The players and inputs page's own code, driven by the game at the main menu
    (A51_QA_SETUP_SELFTEST): moves, drop, the keyboard/mouse button, the save, and keyboard
    and mouse left off every player saved as unpaired (they control PAD 1's player)."""
    got = {}
    done = None
    for line in log.raw:
        if "setup selftest " not in line:
            continue
        rest = line.split("setup selftest ", 1)[1]
        step, _, val = rest.partition(": ")
        if step == "done":
            done = val.strip()
        else:
            got[step] = val.strip()
    if not got:
        return None
    bad = ["%s: got '%s', wanted '%s'" % (st, got.get(st), want) for (st, want) in SETUP_EXPECT if got.get(st) != want]
    if done != "count=%d" % n:
        bad.append("the player count afterwards was '%s', wanted count=%d" % (done, n))
    if bad:
        return R("setup_page", FAIL, "; ".join(bad))
    return R("setup_page", PASS, "moves, drop, keyboard/mouse and save gave the expected inputs (%s), count restored" % got["saved"])


REQUIRED = ["startup", "n_players", "pads", "no_fall", "alive", "bot_drove", "completed",
            "layout", "bodies", "asserts", "walkall", "revive"]


def score(log, n, kbm=False):
    phases, revive, end = build_phases(n, kbm)
    res = [check_startup(log, n), check_players(log, n), check_pads(log, n, kbm),
           Q.check_no_fall(log), Q.check_alive(log), check_bot(log, n, phases),
           Q.check_completed(log, phases)]
    req = list(REQUIRED)
    for k in range(n):
        req.append("walk%d" % k)
        res.append(aggregate("walk%d" % k, [(p.cycle, ev_walk(log, n, p, k)) for p in phases if p.kind == "walk%d" % k]))
        looks = [p for p in phases if p.kind == "look%d" % k]
        if looks:
            req.append("look%d" % k)
            res.append(aggregate("look%d" % k, [(p.cycle, ev_look(log, n, p, k)) for p in looks]))
    res.append(aggregate("walkall", [(p.cycle, ev_walkall(log, n, p)) for p in phases if p.kind == "walkall"]))
    res.append(check_layout(log, n, end))
    res.append(check_bodies(log, n))
    res.append(Q.check_asserts(log, required=True))
    res.append(check_revive(log, n, revive))
    sp = check_setup(log, n)
    if sp is not None:
        res.append(sp)
        req.append("setup_page")
    eh = check_enemy_health(log, n)
    res.append(eh)
    if eh.status != INFO:
        req.append("enemy_health")     # a hit on an enemy must be scaled right
    return res, req


# --------------------------------------------------------------------------------------------
# Self-test: a simulated log written the way the game writes it
# --------------------------------------------------------------------------------------------

FAULTS = ["missing_player", "crossed_pad", "frozen_pad", "wrong_layout", "no_body", "one_pad_two_players",
          "assert", "no_finish", "wrong_health", "no_revive", "bled_out"]
KBM_FAULTS = ["pad_moves_kbm_player", "keyboard_dead"]


def simulate(n, fault=None, kbm=False):
    phases, revive, end = build_phases(n, kbm)
    w, h = 640, 360
    lines = []
    wall0 = 20000

    def L(qt, msg):
        lines.append("wall=%d qt=%d %s" % (wall0 + max(qt, 0), qt, msg))

    nn = n - 1 if fault == "missing_player" else n
    npads = n           # the bot attaches one pad per player (in --kbm mode the last one rests)
    for k in range(npads):
        L(-5000, "pad %d attached: instance id %d, is_gamepad=1" % (k, k + 1))
    L(-1000, "campaign BeginGame done: players=%d level=1000" % nn)
    L(0, "armed: settle")
    pos = {i: [i * 150.0, 0.0] for i in range(n)}
    yaw = {i: 0 for i in range(n)}
    # who a control drives: pad p -> player (p + 1 if kbm else p); keyboard -> player 0
    for ph in phases:
        for (pad, ctrl, val) in ph.actions:
            if pad == KBD:
                if True:
                    L(ph.start, "key %s = 1" % ctrl)
                    L(ph.end, "key %s = 0" % ctrl)
            else:
                L(ph.start, "pad %d %s = %d" % (pad, ctrl, Q.raw_value(ctrl, val)))
                L(ph.end, "pad %d %s = %d" % (pad, ctrl, Q.rest_value(ctrl)))
    t = 0
    while t <= end + 3000:
        for ph in phases:
            if ph.start <= t < ph.end:
                for (pad, ctrl, val) in ph.actions:
                    if pad == KBD:
                        movers = [] if fault == "keyboard_dead" else [0]
                    else:
                        movers = [pad + 1 if kbm else pad]
                        if fault == "crossed_pad" and pad == 0:
                            movers.append(n - 1)
                        if fault == "pad_moves_kbm_player" and pad == 0:
                            movers.append(0)
                        if fault == "frozen_pad" and movers[0] == n - 1:
                            movers = []
                    for m in movers:
                        if ctrl in ("ly", "kw", "ks"):
                            pos[m][1] += 0.5 * 200 * (1 if (val > 0 and ctrl != "ks") else -1)
                        elif ctrl in ("lx", "kd", "ka"):
                            pos[m][0] += 0.5 * 200 * (1 if (val > 0 and ctrl != "ka") else -1)
                        elif ctrl == "rx":
                            yaw[m] = (yaw[m] + 150) % 3600
        for i in range(nn):
            if fault == "no_finish" and t > end - 4000:
                continue
            dev = i
            if fault == "one_pad_two_players" and i == n - 1:
                dev = 0
            L(t, "player %d guid=%X slot=%d pad=%d pos=%d,100,%d yaw=%d pitch=0 hp=100 weapon=pistol ammo=50 inclip=10 perclip=10 cinema=0"
              % (i, 0xA000 + i, i, dev, pos[i][0], pos[i][1], yaw[i]))
        if t % 1000 == 0:
            for i in range(nn):
                r = view_rect(i, n, w, h)
                if fault == "wrong_layout" and i == 0:
                    r = (0, 0, w, h)
                L(t, "view %d viewport=%d,%d,%d,%d eye=%d,172,%d frames=60 views=%d" % (i, r[0], r[1], r[2], r[3], pos[i][0], pos[i][1], nn))
                wb = (n - 2) if (fault == "no_body" and i == 1) else (n - 1)
                L(t, "bodies view=%d drawn=50 frames=60 others=%d with_body=%d" % (i, nn - 1, wb))
        t += 500
    last = n - 1
    L(revive + JOIN_MS, "command down%d (hook set)" % last)
    L(revive + JOIN_MS, "down player %d: lethal damage" % last)
    L(revive + JOIN_MS + 50, "coop downed slot=%d bleedout=25.0" % last)
    if fault == "bled_out":
        L(revive + JOIN_MS + 8000, "coop bledout slot=%d t=0.0" % last)
    elif fault != "no_revive":
        L(revive + JOIN_MS + 5200, "coop revived slot=%d health=35" % last)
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
    for (n, kbm) in ((3, False), (4, False), (3, True), (4, True)):
        tag = "players=%d%s" % (n, " kbm" if kbm else "")
        res, req = score(Q.parse_log(simulate(n, None, kbm)), n, kbm)
        ok, failed, noev = Q.verdict(res, req)
        print("%s good run: %s %s" % (tag, "PASS" if ok else "FAIL", (failed, noev) if not ok else ""))
        if not ok:
            bad += 1
            print(Q.render(res, req, ok, failed, noev))
        for f in FAULTS + (KBM_FAULTS if kbm else []):
            res, req = score(Q.parse_log(simulate(n, f, kbm)), n, kbm)
            ok, failed, noev = Q.verdict(res, req)
            fails = [r.name for r in res if r.status == FAIL]
            caught = (not ok) or fails
            print("%s fault %-22s %s  (failed: %s)" % (tag, f, "caught" if caught else "MISSED", ",".join(fails) or ",".join(noev)))
            if not caught:
                bad += 1
    # enemy mode: scaled hits pass, no hit or wrong scale fail
    base = simulate(4)
    for name, text, want_ok in (("enemy good", base, True),
                                ("enemy no hit", "\n".join(l for l in base.split("\n") if "enemy damage" not in l) + "\n", False),
                                ("enemy wrong scale", simulate(4, "wrong_health"), False)):
        ok = Q.verdict(*score_enemy(Q.parse_log(text), 4))[0]
        print("%-20s %s" % (name, "ok" if ok == want_ok else "WRONG"))
        if ok != want_ok:
            bad += 1
    # the players and inputs page check: the expected log passes, a wrong move fails
    good = "".join("wall=100 qt=-100 setup selftest %s: %s\n" % (st, v) for (st, v) in SETUP_EXPECT) + \
        "wall=100 qt=-100 setup selftest done: count=4\n"
    for name, text, want_ok in (("setup good", good, True),
                                ("setup wrong move", good.replace("assign=3,2,4,5", "assign=2,3,4,5"), False),
                                ("setup count lost", good.replace("count=4", "count=1"), False)):
        res, req = score(Q.parse_log(text + simulate(4)), 4)
        ok = Q.verdict(res, req)[0]
        print("%-20s %s" % (name, "ok" if ok == want_ok else "WRONG"))
        if ok != want_ok:
            bad += 1
    print("SELFTEST: %s" % ("PASS" if bad == 0 else "FAIL (%d)" % bad))
    return 0 if bad == 0 else 1


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd")
    g = sub.add_parser("gen")
    g.add_argument("out")
    g.add_argument("--players", type=int, required=True, choices=[2, 3, 4])
    g.add_argument("--kbm", action="store_true")
    g.add_argument("--enemy", action="store_true")
    g.add_argument("--trace", action="store_true")
    g.add_argument("--reload", action="store_true")
    g.add_argument("--drop", action="store_true")
    g.add_argument("--diff", action="store_true")
    g.add_argument("--realistic", action="store_true")
    s = sub.add_parser("score")
    s.add_argument("log")
    s.add_argument("--players", type=int, required=True, choices=[2, 3, 4])
    s.add_argument("--json")
    s.add_argument("--kbm", action="store_true")
    s.add_argument("--enemy", action="store_true")
    s.add_argument("--trace", action="store_true")
    s.add_argument("--reload", action="store_true")
    s.add_argument("--drop", action="store_true")
    s.add_argument("--diff", action="store_true")
    s.add_argument("--realistic", action="store_true")
    sub.add_parser("selftest")
    a = ap.parse_args(argv)
    if a.cmd == "gen":
        with open(a.out, "w") as f:
            f.write(make_diff_script(a.players) if a.diff else
                    make_drop_script(a.players) if a.drop else
                    make_reload_script(a.players) if a.reload else
                    make_trace_script(a.players) if a.trace else
                    make_enemy_script(a.players, a.realistic) if a.enemy else make_script(a.players, a.kbm))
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
        res, req = (score_diff(log, a.players) if a.diff else
                    score_drop(log, a.players) if a.drop else
                    score_reload(log, a.players) if a.reload else
                    score_trace(log, a.players) if a.trace else
                    score_enemy(log, a.players, a.realistic) if a.enemy else score(log, a.players, a.kbm))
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
