#!/usr/bin/env python3
"""Online Co-op test: input scripts and scoring for two copies of the game on one machine.

  gen <host|join> <file>            the bot's script for that copy
  score <host-log> <client-log>     compares what each copy says about itself with what the other
                                    one sees (both log four times a second, with the same clock)
  selftest
"""
import bisect
import difflib
import random
import re
import sys

PROBE = re.compile(r"online probe t=(\d+) role=(\w+) me=(-?\d+) dead=(-?\d+) hp=(-?\d+) weapon=(-?\d+) "
                   r"pos=(-?\d+),(-?\d+),(-?\d+) other=(-?\d+) dead=(-?\d+) weapon=(-?\d+) pos=(-?\d+),(-?\d+),(-?\d+)(?: mine=(\S+))?(?: all(.*))?")

WORLD = re.compile(r"online world t=(\d+) role=\w+ link=(\d) synced=(\d) alive=(\d+) actions=(\d+) bad=(\d+) shots=(\d+) "
                   r"hits=(\d+) missing=(\d+) list(.*)")
ACTION = re.compile(r"online world action (\S+ \w+ \d+): (.*)")

SCRIPTS = {
    "host": ["1000 1500 0 rx 0", "8000 11000 0 ly 100", "12000 14000 0 ly -100", "3500 4000 0 rt 100",
             "22000 23000 0 rt 100", "36000 37000 0 rt 100", "46000 47000 0 rt 100", "50000 52000 0 ly 100",
             "cmd 1000 medic", "cmd 30000 wake", "cmd 42000 breakthing", "cmd 57000 hit", "60000 61000 0 rt 100",
             "54000 54500 9 kret", "cmd 55000 chat", "58000 58500 9 kret", "quit 400000"],
    "join": ["1000 1500 0 rx 0", "cmd 1000 medic", "14000 17000 0 ly 100", "18000 20000 0 ly -100", "26000 27000 0 rt 100",
             "28000 29000 0 rt 100", "cmd 31000 nextbody", "cmd 34000 kill0", "52000 54000 0 ly 100", "cmd 56000 hit", "cmd 59000 hit", "cmd 62000 killenemy", "cmd 70000 killenemy", "72000 73000 0 rt 100", "cmd 76000 breakthing",
             # writes in the level: S must not walk while the bar is open, and walk again after Escape
             "80000 80500 9 kret", "cmd 80600 chat", "80800 82000 9 ks", "96000 96500 9 kret", "97500 98000 9 kret", "98400 98900 9 kesc", "99300 100100 9 ks", "100100 101000 9 ka", "quit 125000"],
    # the host finishes the level; both go on in the next one (the clock stands still while loading)
    "host-next": ["1000 1500 0 rx 0", "cmd 1000 medic", "3000 5000 0 ly 100", "cmd 15000 endlevel", "50000 53000 0 ly 100", "60000 61000 0 rt 100",
                  "cmd 65000 breakthing", "quit 400000"],
    # players 3 and 4
    "join2": ["1000 1500 0 rx 0", "cmd 1000 medic", "10000 13000 0 lx 100", "15000 17000 0 lx -100", "20000 21000 0 rt 100", "cmd 40000 breakthing",
              "50000 52000 0 lx 100", "cmd 66000 killenemy", "quit 125000"],
    "join3": ["1000 1500 0 rx 0", "cmd 1000 medic", "11000 14000 0 lx -100", "16000 18000 0 lx 100", "22000 23000 0 rt 100", "cmd 45000 breakthing",
              "50000 52000 0 lx -100", "quit 125000"],
    # the client goes down and nobody comes: everyone is back at the checkpoint
    "host-restart": ["1000 1500 0 rx 0", "cmd 1000 tough", "3000 5000 0 ly 100", "32000 34000 0 ly 100", "44000 46000 0 ly -100", "60000 63000 0 ly 100", "66000 67000 0 rt 100", "cmd 70000 breakthing", "quit 400000"],
    "join-restart": ["1000 1500 0 rx 0", "3000 5000 0 ly 100", "cmd 12000 kill0", "cmd 30000 tough", "45000 48000 0 ly 100", "50000 51000 0 rt 100",
                     "cmd 60000 killenemy", "quit 80000"],
    # The Last Stand: the client sits in a turret, turns and fires; the host shows it
    "host-turret": ["1000 1500 0 rx 0", "8000 10000 0 ly 100", "22000 23000 0 rt 100", "cmd 1000 tough", "cmd 42000 breakthing", "quit 400000"],
    "join-turret": ["1000 1500 0 rx 0", "cmd 1000 tough", "5000 7000 0 ly 100", "cmd 12000 manturret", "14000 17000 0 rx 60", "18000 24000 0 rt 100",
                    "25000 27000 0 rx -60", "28000 31000 0 rt 100", "cmd 34000 leaveturret", "40000 42000 0 ly 100", "cmd 52000 killenemy", "quit 60000"],
    # what one does, the other must see: weapon change, reload, melee, grenade, flashlight, mutant; and
    # his pause menu does not stop the other
    "host-looks": ["1000 1500 0 rx 0", "cmd 1000 tough", "24000 24500 0 y 100", "26000 26400 0 rs 100", "cmd 28000 light", "cmd 34000 light", "30000 30400 0 b 100",
                   "38000 40000 0 ly 100", "41000 43000 0 ly -100", "45000 48000 0 ly 100", "50000 52000 0 ly -100", "54000 56000 0 ly 100"] +
                  ["%d %d 0 ly %d" % (60000 + 4000 * k, 62000 + 4000 * k, 100 if k % 2 else -100) for k in range(25)] + ["quit 400000"],
    "join-looks": ["1000 1500 0 rx 0", "cmd 1000 tough", "3000 3500 0 rt 100", "5000 5400 0 x 100", "9000 9400 0 y 100", "12000 12400 0 rs 100",
                   "15000 15400 0 b 100", "cmd 19000 light", "cmd 25000 light", "cmd 28000 mutate", "cmd 36000 unmutate", "cmd 42000 menu", "quit 70000"],
    # he leaves and comes back (run_online.sh starts the copies)
    "join-visit": ["1000 1500 0 rx 0", "3000 5000 0 ly 100", "quit 9000"],
    "host-rejoin": ["1000 1500 0 rx 0", "cmd 1000 medic", "cmd 1100 tough", "8000 11000 0 ly 100", "cmd 30000 wake", "quit 900000"],
    # the host quits to his menu and starts again: the guest waits in the lobby and is in the next game
    "host-back": ["1000 1500 0 rx 0", "cmd 1000 tough", "3000 5000 0 ly 100", "cmd 14000 quitgame", "40000 43000 0 ly 100", "quit 900000"],
    "join-back": ["1000 1500 0 rx 0", "cmd 1000 tough", "3000 5000 0 ly 100", "30000 33000 0 ly 100", "cmd 40000 killenemy", "quit 60000"],
    # no connection for 55 s: the guest comes back by himself
    "host-cut": ["1000 1500 0 rx 0", "cmd 1000 tough", "8000 11000 0 ly 100", "cmd 30000 wake", "quit 900000"],
    "join-cut": ["1000 1500 0 rx 0", "cmd 1000 tough", "3000 5000 0 ly 100", "70000 73000 0 ly 100", "cmd 80000 killenemy", "quit 100000"],
    # the host's game is killed: the guest waits in the lobby and is in the host's next game
    "host-crash": ["1000 1500 0 rx 0", "cmd 1000 tough", "20000 23000 0 ly 100", "28000 31000 0 ly -100", "cmd 30000 wake", "quit 900000"],
    "join-crash": ["1000 1500 0 rx 0", "cmd 1000 tough", "3000 5000 0 ly 100", "70000 73000 0 ly 100", "cmd 80000 killenemy", "quit 100000"],
    # somebody leaves while another one is down: first the client beside a host who is down, then (with
    # three PCs) the host while player 3 is down.  leave: the window is closed; drop: run_online.sh kills them.
    "host-leave": ["1000 1500 0 rx 0", "cmd 1000 tough", "3000 5000 0 ly 100", "cmd 20000 down", "65000 68000 0 ly 100", "70000 73000 0 ly -100", "cmd 100000 closeframe", "quit 900000"],
    "join-leave": ["1000 1500 0 rx 0", "cmd 1000 tough", "3000 5000 0 ly 100", "cmd 40000 closewindow", "quit 900000"],
    "join2-leave": ["1000 1500 0 rx 0", "cmd 1000 tough", "3000 5000 0 lx 100", "cmd 55000 medic", "cmd 85000 down", "quit 900000"],
    # the host saves a game alone first, then continues it and the client joins him there
    "host-first": ["1000 1500 0 rx 0", "3000 5000 0 ly 100", "quit 9000"],
    "join-next": ["1000 1500 0 rx 0", "cmd 1000 medic", "3000 5000 0 ly 100", "35000 38000 0 ly 100", "45000 46000 0 rt 100", "cmd 55000 killenemy",
                  "quit 75000"],
}
# the scanner at the end: each player beside the host scans each of the others, a character and himself
for _r in ("host", "join", "join2", "join3"):
    _quit = SCRIPTS[_r].pop()
    SCRIPTS[_r] += ["cmd 104000 scangive"] + [x for k in range(6) for x in
                    ("cmd %d %s" % (107000 + 2500 * k, ["scanaim0", "scanaim1", "scanaim2", "scanaim0", "scanself", "scannpc"][k]), "cmd %d scannow" % (107900 + 2500 * k))] + [_quit]
    # and once with the trigger: the other PCs show the blue box
    SCRIPTS[_r][-1:] = ["cmd 123000 scangive", "cmd 124500 scanaim0", "124700 126000 0 rt 100",
                          "cmd 126300 scangive", "cmd 126800 scanaim0", "cmd 127300 scanaim0", "127400 129000 0 rt 100", _quit if _r == "host" else "quit 165000"]


def watch_scripts(n):
    """npc: the test's camera (watchnpc) shows the same character on all PCs, 2 to 3 m away; everybody goes to one
    character after the other meanwhile.  After 100 s it is a fight: to the enemies, they are woken, shot at, killed."""
    npc = {}
    for role in ("host", "join"):
        s = ["1000 1500 0 rx 0", "cmd 1000 tough", "cmd 6000 watchnpc"]
        for k in range(24):
            t, fight = 12000 + 12000 * k, k >= 8
            for a in (t, t + 6000):
                s += ["cmd %d %s" % (a, "scanfoe" if fight else "scannpc")] + ["%d %d %d ly -100" % (a + 250, a + 700 + 60 * p, p) for p in range(n)]
            if fight:
                s += ["cmd %d wake" % (t + 1000), "cmd %d wake" % (t + 7000)] if role == "host" else ["cmd %d killenemy" % (t + 9000)] if k % 2 else []
                s += ["%d %d %d rt 100" % (a, a + 700, p) for a in (t + 2500, t + 8000) for p in range(n)]
            s += ["%d %d %d ly 100" % (t + 9500, t + 11600, p) for p in range(n)]      # on, to somebody else
        npc[role] = s + ["quit %d" % (900000 if role == "host" else 310000)]
    return npc


TEAM_MOVES = [("strafe left", "lx", -60, 900), ("strafe right", "lx", 60, 900), ("walk forward", "ly", 50, 700), ("walk back", "ly", -50, 900),
              ("run left", "lx", -100, 700), ("run right", "lx", 100, 700), ("crouch", "ls", 100, 300), ("crouched left", "lx", -100, 900), ("crouched right", "lx", 100, 900),
              ("stand up", "ls", 100, 300), ("look up", "ry", 50, 700), ("look down", "ry", -50, 900), ("fire", "rt", 100, 1300), ("reload", "x", 100, 300),
              ("melee", "rs", 100, 300), ("melee again", "rs", 100, 300), ("jump", "a", 100, 300), ("other weapon", "y", 100, 300), ("fire", "rt", 100, 1000)]


def team_script(role, n):
    """Players 1 and 2 of the first joining PC, then the host, twice; the test's camera beside him on all PCs."""
    s, step, t = ["1000 1500 0 rx 0", "cmd 1000 tough"], 2200, 9000
    for actor, pad, slot in (("join", 0, 1), ("join", 1, 2), ("host", 0, 0)) * 2:
        s += ["cmd %d watch%d" % (t, slot), "cmd %d %s" % (t + 200, "scanaim0" if role == "host" else "scanaim%d" % (n - 1))]       # everybody around the host
        for i, (_, axis, value, ms) in enumerate(TEAM_MOVES):
            a = t + 3000 + step * i
            if actor == role and pad < n:
                s += ["%d %d %d %s %d" % (a, a + ms, pad, axis, value)]
        t += 5000 + step * len(TEAM_MOVES)
    return s + ["cmd %d watchoff" % t, "quit %d" % (900000 if role == "host" else t + 3000)]


def clock(text):
    """wall= of a log line -> ms of the day (UTC), from the probes, which hold both."""
    m = re.search(r"wall=(\d+) \S+ online probe t=(\d+)", text)
    day = re.search(r"unix=(\d{13})", text)
    if not m or not day:
        return None
    base = int(day.group(1)) // 100000000 * 100000000
    at = min((base + k * 100000000 + int(m.group(2)) for k in (-1, 0, 1)), key=lambda x: abs(x - int(day.group(1)) - 300000))
    return lambda wall: at + wall - int(m.group(1))


def score_pictures(texts):
    """The characters near the host in each common picture: the same animation, place and direction on every PC."""
    pics = []
    for t in texts:
        mine = {}
        for n, name, who, pos, yaw, hp, anim, frame in re.findall(r"picture (\d+): (\S.*?) (\d+) at (\S+) yaw=(-?\d+) health=(-?\d+) (\S+) frame (-?\d+)", t):
            mine.setdefault(int(n), {})[int(who)] = (name, [float(x) for x in pos.split(",")], int(yaw), int(hp), anim, int(frame))
        pics.append(mine)
    lines, both, other, apart, turned = [], 0, {}, 0, 0
    for n in sorted(pics[0]):
        for who, h in sorted(pics[0][n].items()):
            row = []
            for k, mine in enumerate(pics[1:]):
                if n not in mine:
                    continue
                j = mine[n].get(who)
                if not j:
                    row.append("PC %d: not there" % (k + 2))
                    continue
                both += 1
                off, turn = dist(h[1], j[1]), abs((h[2] - j[2] + 180) % 360 - 180)
                same = h[4] == j[4]
                apart, turned = apart + (off > 100), turned + (turn > 45)
                if not same:
                    other[(h[4], j[4])] = other.get((h[4], j[4]), 0) + 1
                row.append("PC %d: %s%s frame %d, %d cm off, turned %d" % (k + 2, "" if same else "OTHER ", j[4], j[5], off, turn))
            lines.append((n, "%s %d: host %s frame %d health %d | %s" % (h[0], who, h[4], h[5], h[3], " | ".join(row) or "no picture on the other PC")))
    wrong = sum(other.values())
    res = [("characters have the same animation in the pictures", both > 20 and wrong <= 0.1 * both, "%d compared, %d other: %s" % (both, wrong, ", ".join("%s/%s %d" % (*k, v) for k, v in sorted(other.items(), key=lambda x: -x[1])[:8]))),
           ("and stand in the same place", both > 20 and apart <= 0.05 * both, "%d of %d more than 1 m off" % (apart, both)),
           ("and look the same way", both > 20 and turned <= 0.1 * both, "%d of %d turned by more than 45 degrees" % (turned, both))]
    return res, lines


def picture_list(texts, names, every):
    """For whoever looks at the pictures: what is on them, by the time in their names (local time of this PC)."""
    from datetime import datetime
    out = []
    for n, line in score_pictures(texts)[1]:
        out.append((n * every * 1000 + 1300, line))
    for name, t in zip(names, texts):
        at = clock(t)
        for wall, what in re.findall(r"wall=(\d+) \S+ (pad \d \w+ = -?\d+|command (?!scan)\w+|online look: .*)", t) if at else []:
            if not what.endswith(" = 0"):
                out.append((at(int(wall)), "%s: %s" % (name, what)))
    return ["%s  %s" % (datetime.fromtimestamp(ms / 1000).strftime("%H%M%S_") + "%03d" % (ms % 1000), line) for ms, line in sorted(out)]


SCRIPTS["host-drop"] = [x for x in SCRIPTS["host-leave"] if "closeframe" not in x]
SCRIPTS["join-drop"] = [x for x in SCRIPTS["join-leave"] if "closewindow" not in x]
SCRIPTS["join2-drop"] = SCRIPTS["join2-leave"]
PLAYERS = 2      # in the whole game
KIND = ""        # of the test, where the logs do not show it


def parse(text):
    out = []
    for m in PROBE.finditer(text):
        v = [m.group(1), *m.groups()[2:15]]
        v = [int(x) for x in v]
        everyone = {}
        for item in (m.group(17) or "").split():
            slot, pos, dead, down = item.split(":")
            everyone[int(slot)] = ([float(x) for x in pos.split(",")], int(dead), int(down))
        out.append({"t": v[0], "me": v[1], "dead": v[2], "hp": v[3], "weapon": v[4], "pos": v[5:8],
                    "other": v[8], "odead": v[9], "oweapon": v[10], "opos": v[11:14], "all": everyone,
                    "mine": [int(x) for x in (m.group(16) or "").split(",") if x]})
    return out


def dist(a, b):
    return sum((x - y) ** 2 for x, y in zip(a, b)) ** 0.5


def spread(points):
    return max((dist(p, points[0]) for p in points), default=0.0) if points else 0.0


def seen(owner, viewer):
    """The owner's own track against where the viewer sees him."""
    own = [s for s in owner if s["me"] >= 0 and s["dead"] == 0]
    view = [s for s in viewer if s["other"] >= 0 and s["odead"] == 0]
    if len(own) < 20 or len(view) < 20:
        return None
    ts = [s["t"] for s in own]
    errors, o, v = [], [], []
    for s in view:
        i = bisect.bisect_left(ts, s["t"])
        near = [own[k] for k in (i - 1, i) if 0 <= k < len(own)]
        near = min(near, key=lambda x: abs(x["t"] - s["t"]))
        if abs(near["t"] - s["t"]) > 400:
            continue
        errors.append(dist(near["pos"], s["opos"]))
        o.append(near["pos"])
        v.append(s["opos"])
    if len(errors) < 20:
        return None
    errors.sort()
    return {"n": len(errors), "median": errors[len(errors) // 2], "p90": errors[len(errors) * 9 // 10],
            "own": spread(o), "view": spread(v)}


def world(text):
    out = []
    for m in WORLD.finditer(text):
        t, link, synced, alive, actions, bad, shots, hits, missing = (int(x) for x in m.groups()[:9])
        who = {}
        for item in m.group(10).split():
            i, active, pos, hp, anim = item.split(":")
            who[int(i)] = (int(active), [float(x) for x in pos.split(",")], float(hp), int(anim))
        out.append({"t": t, "link": link, "synced": synced, "alive": alive, "actions": actions, "bad": bad,
                    "shots": shots, "hits": hits, "missing": missing, "who": who})
    return out


def score_world(host_text, client_text, add):
    """Enemies and scripts: the client's world against the host's."""
    h, c = world(host_text), [s for s in world(client_text) if s["synced"]]
    add("client gets the host's world", c and "in step with the host" in client_text,
        "%d characters, %d of them unknown here" % (c[0]["alive"], c[0]["missing"]) if c else "never in step")
    broken = [n for n, text in (("host", host_text), ("client", client_text)) if "online: broken packet" in text]
    add("every packet is understood", not broken, "broken ones at: %s" % (", ".join(broken) or "none"))
    if not c or not h:
        return
    ts = [s["t"] for s in h]
    same, far, near_n, anims, n = 0, [], 0, 0, 0
    for s in c:
        if s["t"] < c[0]["t"] + 3000:
            continue
        i = bisect.bisect_left(ts, s["t"])
        o = min((h[k] for k in (i - 1, i) if 0 <= k < len(h)), key=lambda x: abs(x["t"] - s["t"]))
        if abs(o["t"] - s["t"]) > 400:
            continue
        n += 1
        same += abs(o["alive"] - s["alive"]) <= (1 if o["alive"] > 3 else 0)
        for k, v in s["who"].items():
            if k in o["who"]:
                far.append(dist(v[1], o["who"][k][1]))
                if o["who"][k][0]:
                    near_n += 1
                    anims += v[3] == o["who"][k][3]
    add("same enemies alive on both", n >= 10 and same >= 0.85 * n, "%d of %d samples" % (same, n))
    far.sort()
    if far:
        add("enemies stand in the same places", far[len(far) // 2] < 60 and far[len(far) * 9 // 10] < 250,
            "median %.0f, 90%% %.0f, worst %.0f cm (%d samples, %d awake, %d%% of those in the same animation)" %
            (far[len(far) // 2], far[len(far) * 9 // 10], far[-1], len(far), near_n, 100 * anims // max(1, near_n)))
    else:
        add("enemies stand in the same places", False, "no enemy seen on both")
    add("host's enemies act", h[-1]["shots"] == 0 or c[-1]["shots"] > 0, "%d shots on the host, %d shown to the client" % (h[-1]["shots"], c[-1]["shots"]))

    # (not those after the host's game was over)
    over, kills, at = max(ts) + 1000, [], 0
    for m in re.finditer(r"qa killenemy: id=(\d+)", client_text):
        at = max([at] + [int(w.group(1)) for w in WORLD.finditer(client_text, max(0, m.start() - 20000), m.start())])
        if at < over:
            kills.append(int(m.group(1)))
    if not kills:
        # Welcome to Dreamland starts without guns, and at first without enemies
        early = "level=1000" in host_text and "qa killenemy: nobody" in client_text
        add("client kills an enemy", early, "no enemy to kill")
    else:
        # as long as both played: the host may have gone back to a checkpoint after that
        last = min(h, key=lambda s: abs(s["t"] - c[-1]["t"]))["who"], c[-1]["who"]
        def killed(k, side, t0):
            """He was there and then not any more (a checkpoint restart may bring him back later)."""
            there = False
            for s in side:
                if s["t"] >= t0 - 5000:
                    if there and k not in s["who"] and s["alive"] > 0:
                        return True
                    there = there or k in s["who"]
            return False
        gone = [k for k in kills if (k not in last[0] and k not in last[1]) or
                (killed(k, h, c[0]["t"]) and killed(k, c, c[0]["t"]))]
        # an enemy that a script protects ignores the hit on the host as well: the hit did arrive
        spared = len(re.findall("partner's hit ignored", host_text))
        add("client kills an enemy", len(gone) + spared >= len(kills) and re.search("partner hit|hit ignored", host_text),
            "%d of %d dead on both, %d hits taken by the host, %d ignored by protected enemies" %
            (len(gone), len(kills), len(re.findall("partner hit", host_text)), spared))

    k = host_text.find("online world: partner in the level")
    # only what happened while the client was still playing
    stop = max((m.start() for m in WORLD.finditer(host_text) if int(m.group(1)) <= c[-1]["t"] - 2000), default=0)
    # and not between a checkpoint restart and his return
    live_text, at = "", max(k, 0)
    while at < max(stop, k, 0):
        away = host_text.find("-> SM_RELOAD_CHECKPOINT", at)
        if away < 0 or away > stop:
            live_text += host_text[at:max(stop, k, 0)]
            break
        live_text += host_text[at:away]
        at = host_text.find("online world: partner in the level", away)
        if at < 0:
            break
    live = [m.group(1) for m in ACTION.finditer(live_text)]
    got = [m.group(1) for m in ACTION.finditer(client_text)]
    lost = list(live)
    for a in got:
        if a in lost:
            lost.remove(a)
    here = client_text.count(": NOT HERE")
    add("scripted events reach the client", len(lost) <= 2 and here <= max(2, 0.05 * len(got)) and got,
        "%d on the host since he joined, %d missed, %d past ones replayed, %d not found here" %
        (len(live), len(lost), client_text.count("(past)"), here))


def finished(host_text, client_text):
    """The PC script closes the host's window once all joined copies are through: then it must have gone on after them."""
    if "script finished" in host_text:
        return True
    h, c = parse(host_text), parse(client_text)
    return bool("script finished" in client_text and h and c and h[-1]["t"] > c[-1]["t"] + 8000)


def score_texts(texts, add):
    """Texts on the HUD: no raw {Input:...} tag, and the joining PCs show the level's hints too."""
    shown = [re.findall(r"hud text player \d+: (.*)", t) for t in texts]
    raw = sorted({m for s in shown for m in s if "{Input" in m} | {m for t in texts for m in re.findall(r"online tag unknown: (.*)", t) if "IDS_ICON" not in m})
    if any("online tags:" in t for t in texts):
        add("hints on every PC", all(any("TEST: " in m for m in s) for s in shown), "%s" % [sum("TEST: " in m for m in s) for s in shown])
    add("no raw key tags in texts", not raw, "; ".join(raw[:4]) or "%s texts shown" % [len(s) for s in shown])


def score_things(host_text, client_text, add):
    """Turrets, shields, breakable objects: what one side broke is broken on the other."""
    tried, notes, ok = 0, [], True
    last = max((s["t"] for s in parse(client_text)), default=0)
    for name, mine, other in (("host", host_text, client_text), ("client", client_text, host_text)):
        for m in re.finditer(r"qa breakthing: (\S+:\S+) type=\d+ distance=\S+ broken=(\d)", mine):
            guid, broken = m.groups()
            if name == "host" and max((s["t"] for s in parse(mine[max(0, m.start() - 20000):m.start()])), default=0) > last - 3000 and last:
                notes.append("host broke %s after the client had finished" % guid)
                continue
            tried += 1
            there = re.search("online thing %s from the partner: stage=255" % guid, other)
            ok = ok and broken == "1" and there
            notes.append("%s broke %s (%s), partner %s" % (name, guid, broken, "too" if there else "did not get it"))
    asked = len(re.findall("qa breakthing", host_text + client_text))
    add("broken objects agree", ok and asked, "; ".join(notes) or "nothing breakable near (%d tries)" % asked)


def score_next(host_text, client_text):
    """The host ended the level: both must be in the next one, together."""
    res = []

    def add(name, ok, note):
        res.append((name, bool(ok), note))

    k = host_text.find("online qa endlevel: level=")
    first = re.search(r"online qa endlevel: level=(\d+)", host_text)
    nh = re.search(r"campaign BeginGame done: players=\d+ level=(\d+)", host_text[max(k, 0):]) if k >= 0 else None
    levels = [(m.start(), m.group(1)) for m in re.finditer(r"online: client level begins, level=(\d+)", client_text)]
    add("host reaches the next level", nh and nh.group(1) != first.group(1),
        "%s -> %s" % (first.group(1) if first else "never ended", nh.group(1) if nh else "nothing"))
    add("client follows", nh and len(levels) == 2 and levels[1][1] == nh.group(1), "levels: %s" % ", ".join(x[1] for x in levels))
    if not nh or len(levels) < 2:
        return res
    ht, ct = host_text[k + nh.start():], client_text[levels[1][0]:]
    h, c = parse(ht), parse(ct)
    slot = next((s["me"] for s in c if s["me"] > 0), 1)         # with 3 and 4 PCs the order of arrival decides
    hv = [dict(s, other=slot, odead=s["all"][slot][1], opos=s["all"][slot][0]) for s in h if slot in s["all"]]
    for name, owner, viewer in (("host sees the client move there", c, hv), ("client sees the host move there", h, c)):
        r = seen(owner, viewer)
        add(name, r and r["own"] > 100 and r["view"] > 0.5 * r["own"] and r["median"] < 100,
            "moved %.0f, seen moving %.0f, median error %.0f (%d samples)" % (r["own"], r["view"], r["median"], r["n"]) if r else
            "not enough samples (%d own, %d seen)" % (len(owner), len(viewer)))
    add("client is armed there", any(s["weapon"] >= 0 for s in c), "%d samples" % len(c))
    score_world(ht, ct, add)
    score_things(ht, ct, add)
    add("both scripts finished", finished(ht, ct) and "script finished" in ct,
        "host %s, client %s" % (finished(ht, ct), "script finished" in ct))
    joins = client_text.count("SM_ONLINE_LOGIN -> SM_START_GAME")
    add("no second login needed", joins == 1, "%d logins" % joins)
    return res


def score_down(host_text, client_text, add):
    """The client goes down instead of dying and the host revives him."""
    k = client_text.find("kill player 0: dying")
    me = next((s["me"] for s in parse(client_text) if s["me"] >= 0), -1)
    down = [s["t"] for s in parse(client_text[max(k, 0):]) if s["all"].get(me, (0, 0, 0))[2]] if k >= 0 else []
    seen_down = [s["t"] for s in parse(host_text) if s["all"].get(me, (0, 0, 0))[2]]
    up = re.compile(r"coop revived slot=0 health=(\d+)").search(client_text, max(k, 0))     # enemies may have downed him before
    if up:      # he can go down again later, even in the last second (run 109)
        first = client_text.find("coop downed slot=")
        t = [s["t"] for s in parse(client_text[max(k, 0):up.end()]) if s["all"].get(me, (0, 0, 0))[2]]
        down = t or down
        again = client_text.find("coop downed slot=0", up.end())
        cut = parse(client_text[:again])[-1]["t"] if again > 0 and first >= 0 else None
    after = [s for s in parse(client_text) if down and s["t"] > down[-1] and not (up and cut and s["t"] > cut)]
    dead = any(s["dead"] for s in after)
    hp = [s["hp"] for s in after[:12]] or ([int(up.group(1))] if up else [])      # the enemies who downed him may do it again at once (1115, run 111)
    add("client goes down, the host revives him", down and seen_down and up and hp and max(hp) > 1,
        "down: %s, seen by the host: %s, revived: %s, health after: %s, died: %s" %
        ("%.1f s" % ((down[-1] - down[0]) / 1000.0) if down else "never", bool(seen_down), bool(up), hp[:3], dead))


def score_extra(host_text, texts, add):
    """Three or four copies: everyone sees everyone where he is."""
    logs = [parse(t) for t in [host_text] + texts]
    slots = [next((s["me"] for s in g if s["me"] >= 0), -1) for g in logs]
    mine = [max((s["mine"] for s in g), key=len, default=[]) for g in logs]
    count = sum(len(m) for m in mine)
    add("everyone has his own place", len(set(sum(mine, []))) == count >= len(logs) and -1 not in slots, "players on each PC: %s" % mine)
    add("everyone sees all players", all(any(len(s["all"]) == count for s in g) for g in logs),
        ", ".join("%d" % max((len(s["all"]) for s in g), default=0) for g in logs))
    for i, own in enumerate(logs):
        for j, view in enumerate(logs):
            for slot in mine[i]:
                if i == j or slot == slots[i] and i + j == 1:
                    continue
                o = [dict(s, dead=s["all"][slot][1], pos=s["all"][slot][0]) for s in own if slot in s["all"]]
                v = [dict(s, other=slot, odead=s["all"][slot][1], opos=s["all"][slot][0]) for s in view if slot in s["all"]]
                r = seen(o, v)
                add("PC %d sees player %d move" % (j + 1, slot + 1), r and r["own"] > 100 and r["view"] > 0.5 * r["own"] and r["median"] < 100,
                    "moved %.0f, seen %.0f, median error %.0f (%d samples)" % (r["own"], r["view"], r["median"], r["n"]) if r else "not enough samples")
    for i, text in enumerate(texts[1:]):
        sub = []
        score_world(host_text, text, lambda n, ok, note: sub.append((n, ok, note)))
        for name, ok, note in sub:
            if name != "client kills an enemy" or "qa killenemy: id=" in text:
                add("player %d: %s" % (i + 3, name), ok, note)
        add("player %d finished" % (i + 3), "script finished" in text, "script finished" in text)


def score_restart(host_text, client_text):
    """The client bled out: everyone goes back to the checkpoint and plays on."""
    res = []

    def add(name, ok, note):
        res.append((name, bool(ok), note))

    rules = re.search(r"online rules: downed=(\d) bleedout=(\d+)", client_text)
    add("the host's settings count", rules and rules.group(1) == "1" and rules.group(2) == "8", rules.group(0) if rules else "never received")
    add("client bleeds out", "coop bledout" in client_text, "coop downed" in client_text)
    k = host_text.find("back to checkpoint")
    begun = host_text.find("campaign BeginGame done", max(k, 0))
    levels = [(m.start(), m.group(1)) for m in re.finditer(r"online: client level begins, level=(\d+)", client_text)]
    add("host restarts", k >= 0 and begun >= 0, "restart ordered: %s, level begun again: %s" % (k >= 0, begun >= 0))
    add("client is back in the same level", len(levels) == 2 and levels[0][1] == levels[1][1], "levels: %s" % ", ".join(x[1] for x in levels))
    if k < 0 or begun < 0 or len(levels) < 2:
        return res
    ht, ct = host_text[begun:], client_text[levels[1][0]:]
    h, c = parse(ht), parse(ct)
    slot = next((s["me"] for s in c if s["me"] > 0), 1)
    hv = [dict(s, other=slot, odead=s["all"][slot][1], opos=s["all"][slot][0]) for s in h if slot in s["all"]]
    for name, owner, viewer in (("host sees the client move there", c, hv), ("client sees the host move there", h, c)):
        r = seen(owner, viewer)
        add(name, r and r["own"] > 100 and r["view"] > 0.5 * r["own"] and r["median"] < 100,
            "moved %.0f, seen moving %.0f, median error %.0f (%d samples)" % (r["own"], r["view"], r["median"], r["n"]) if r else
            "not enough samples (%d own, %d seen)" % (len(owner), len(viewer)))
    add("both live and are armed", any(s["weapon"] >= 0 and not s["dead"] for s in c) and any(s["weapon"] >= 0 and not s["dead"] for s in h), "")
    score_world(ht, ct, add)
    add("both scripts finished", finished(ht, ct) and "script finished" in ct,
        "host %s, client %s" % (finished(ht, ct), "script finished" in ct))
    return res


def score_turret(host_text, client_text):
    res = []
    me = re.search(r"manturret: in turret=1", client_text)
    res.append(("client gets into a turret", bool(me), "" if me else "no"))
    got = re.search(r"online turret: player \d+ is in (\w+), arm lifted=(\d)", host_text)
    res.append(("host shows him in it", bool(got), got.group(0) if got else "never"))
    out = re.search(r"online turret: player \d+ is out of \w+", host_text)
    res.append(("host sees him leave", bool(out), out.group(0) if out else "never"))
    r = seen(parse(client_text), parse(host_text))
    res.append(("host sees the client move", bool(r and r["own"] > 100 and r["median"] < 100), str(r)))
    res.append(("both scripts finished", finished(host_text, client_text) and "script finished" in client_text, ""))
    return res


def score_rejoin(host_text, client_text):
    """The client left, came back, was cut off and came back: only the last visit is compared."""
    res = []

    def add(name, ok, note):
        res.append((name, bool(ok), note))

    visits = [m.start() for m in re.finditer(r"online: player \d+ in at .* local=0", host_text)]
    slots = re.findall(r"online: player (\d+) in at .* local=0", host_text)
    n = PLAYERS - 1                                     # players on his PC
    add("three visits", len(visits) == 3 * n, "%d" % len(visits))
    # cut off, he may come back before the host has given up waiting for the old connection (40 s)
    add("same place after leaving by himself", len(slots) >= 2 * n and slots[:n] == slots[n:2 * n], ", ".join(slots))
    if not visits:
        return res
    ht = host_text[visits[-1]:]
    ht = ht[:ht.find("online qa: alone")] if "online qa: alone" in ht else ht
    h, c = parse(ht), parse(client_text)
    late = h[len(h) * 3 // 4:]
    add("nobody left over", late and max(len(s["all"]) for s in late) == PLAYERS, "%d players" % (max(len(s["all"]) for s in late) if late else 0))
    for name, owner, viewer in (("host sees the client move", c, h), ("client sees the host move", h, c)):
        r = seen(owner, viewer)
        add(name, r and r["median"] < 100 and (r["own"] < 100 or r["view"] > 0.5 * r["own"]), str(r))
    score_down(ht, client_text, add)
    score_world(ht, client_text, add)
    add("client's script finished", "script finished" in client_text, "")
    return res


def score_leave(host_text, client_text, *more):
    """Somebody leaves (or his game dies) while another one is down.  The rest goes on, nobody hangs."""
    res = []
    add = lambda n, ok, note: res.append((n, bool(ok), note))
    add("the host goes down", "online qa down" in host_text and "coop downed slot=" in host_text, "")
    h = parse(host_text)
    hdown = [s["t"] for s in h if s["all"].get(s["me"], (0, 0, 0))[2]]
    last = parse(client_text)[-1]["t"] if parse(client_text) else 0
    add("his partner leaves meanwhile", hdown and last and hdown[0] < last, "down at %s, partner's last word at %s" % (hdown[:1], last))
    after = [s for s in h if s["t"] > last + 15000]
    up = [s for s in after if not s["dead"] and not s["all"].get(s["me"], (0, 0, 1))[2]]
    add("the host plays on", len(up) > 20, "%d samples on his feet" % len(up))
    if KIND == "leave":
        add("the partner's window closes", "online qa closewindow" in client_text, "")
        add("the host hears it at once", after and "says goodbye" in host_text and not re.search(r"nothing heard from player 1 ", host_text[host_text.find("says goodbye"):]), "")
    if more:
        add("player 3 revives the host", "coop revived slot=" in host_text, "")
        g = parse(more[0])
        gdown = [s["t"] for s in g if s["all"].get(s["me"], (0, 0, 0))[2]]
        end = h[-1]["t"] if h else 0
        add("player 3 is down when the host goes", "online qa down" in more[0] and gdown and abs(end - gdown[-1]) < 60000, "")
        add("player 3 is back in the lobby", "online: back to the lobby as guest" in more[0], "")
    return res


def score_back(host_text, client_text):
    """The game ended for the guest without his doing; he came back through the lobby by himself."""
    res = []

    def add(name, ok, note):
        res.append((name, bool(ok), note))

    begins = [m.start() for m in re.finditer(r"online: client level begins", client_text)]
    back = re.findall(r"online: back to the lobby as guest, reason (-?\d+)", client_text)
    add("the guest is back in the lobby by himself", len(back) == 1, "%d times" % len(back))
    add("and then in the game again", len(begins) == 2, "%d times in the level" % len(begins))
    if "online qa quitgame" in host_text:
        add("the host opens his lobby again", "online: back to the lobby as host" in host_text, "")
    elif KIND == "crash":
        add("the guest is told that the host is silent", "nothing heard from the host" in client_text, "")
    else:
        add("both are told that the other is silent", "nothing heard from the host" in client_text and "nothing heard from player" in host_text, "")
    visits = [m.start() for m in re.finditer(r"online: player \d+ in at .* local=0", host_text)]
    if len(begins) < 2 or len(visits) < 2:
        return res
    ht, ct = host_text[visits[-1]:], client_text[begins[-1]:]
    ht = ht[:ht.find("online qa: alone")] if "online qa: alone" in ht else ht
    h, c = parse(ht), parse(ct)
    for name, owner, viewer in (("host sees the client move", c, h), ("client sees the host move", h, c)):
        r = seen(owner, viewer)
        add(name, r and r["median"] < 100 and (r["own"] < 100 or r["view"] > 0.5 * r["own"]), str(r))
    late = h[len(h) * 3 // 4:]
    add("nobody left over", late and max(len(s["all"]) for s in late) == PLAYERS, "")
    score_world(ht, ct, add)
    add("client's script finished", "script finished" in client_text, "")
    return res


def score_looks(host_text, client_text):
    """What each player does shows on the other PC."""
    res = []
    for who, own, view in (("client", client_text, host_text), ("host", host_text, client_text)):
        looks = re.findall(r"online look: player \d+ weapon=(-?\d+) mutant=(\d) light=(\d)", view)
        res.append(("%s changes weapon" % who, len({x[0] for x in looks if x[1] == "0"}) >= 2, "weapons seen: %s" % ", ".join(x[0] for x in looks)))
        lit = "online qa light: on=1" in own
        res.append(("%s's flashlight" % who, not lit or any(a[2] == "1" and b[2] == "0" for a, b in zip(looks, looks[1:])),
                    "switched on: %s, seen: %s" % (lit, "".join(x[2] for x in looks))))
        acts = [a for a in ("melee", "grenade") + (("reload",) if who == "client" else ()) if not re.search(r"online look: player \d+.* %s" % a, view)]
        res.append(("%s's melee, grenade and reload" % who, not acts, "not seen: %s" % (", ".join(acts) or "none")))
        if who == "client":
            res.append(("client turns mutant and back", "online qa mutate: mutant=1" in own and any(x[1] == "1" for x in looks) and looks[-1][1] == "0",
                        "seen: %s" % "".join(x[1] for x in looks)))
    k = client_text.find("online qa menu: paused=1")
    t0 = next((s["t"] for s in parse(client_text[max(k, 0):])), 0)
    during = [s["pos"] for s in parse(host_text) if t0 < s["t"] < t0 + 60000]
    res.append(("the menu of one does not stop the other", k >= 0 and len(during) > 5 and spread(during) > 50, "host moved %.0f meanwhile" % (spread(during) if during else 0)))
    res.append(("both scripts finished", finished(host_text, client_text) and "script finished" in client_text, ""))
    return res


LOBBY = re.compile(r"online lobby: link=(\d) phase=(\d) lines=(\d+) players=(\d+)(.*)")


def score_lobby(host_text, texts):
    """Everyone met in the lobby before the host started, and took his body into the game."""
    res = []

    def add(name, ok, note):
        res.append((name, bool(ok), note))

    starts = host_text.find("online lobby host: starts")
    add("host waits in his menu and starts when all are there", starts >= 0, "")
    add("address names", "online lobby address test: ok" in host_text, "")
    add("the home address is covered until clicked", re.search(r"online lobby address covered \d+: FAILED", host_text) is None and "online lobby address covered" in host_text,
        ", ".join(re.findall(r"address covered (.*)", host_text)))
    add("another version of the mod is named", "online lobby version test: ok" in host_text, "")
    last = [None] * (1 + len(texts))
    for i, text in enumerate([host_text[:max(starts, 0)]] + list(texts)):
        # the last list before the game begins (a host who is playing shows only himself)
        seen_lists = [m.groups() for m in LOBBY.finditer(text) if m.group(2) == "0" and m.group(1) in "13"]
        if seen_lists:
            last[i] = sorted(re.sub(r"/mine|/host", "", x) for x in re.findall(r" (\S+(?: \(\d\))?=\d+(?:/\w+)*)", seen_lists[-1][4]))
    add("everyone sees the same lobby", last[0] and all(x == last[0] for x in last), " | ".join(str(x) for x in last))
    bodies = sorted(int(x.split("=")[1]) for x in last[0] or [])
    add("no two alike", bodies and len(set(bodies)) == len(bodies), str(bodies))
    game = {int(m.group(1)): int(m.group(2)) for m in re.finditer(r"online: player (\d+) connects with body (\d+)", host_text)}
    add("the bodies chosen there are worn in the game", bodies and sorted(game.values()) == bodies, "%s in the lobby, %s in the game" % (bodies, game))
    for i, text in enumerate(texts):
        who = "player on PC %d" % (i + 2)
        add(who + " leaves and comes back", "online lobby join: left, still here=0" in text and "online lobby join: focus in=1 out=1 still here=1" in text, "")
        add(who + " is sent back when the host closes", LOBBY.search(text) and "online lobby: link=5" in text, "")
        add(who + " reads the host", ": hello from the host, a longer line that has to be broken in two" in host_text and
            any(m.group(1) == "3" and int(m.group(3)) >= 3 for m in LOBBY.finditer(text)), "")
    said = re.findall(r"online lobby line \d+: \S+: (.*)", host_text)
    add("the host reads everyone", said.count("hello") >= len(texts) and (KIND == "skip" or said.count("A Second LINE, 100% plain: <b>? {x}") >= len(texts)), "%d lines" % len(said))
    sent = [len(re.findall(r"online lobby bar: sent \d+ letters", t)) for t in [host_text, *texts]]
    add("the chat's bar lets go after each message", "still writing=1" not in host_text + "".join(texts) and "still writing=0" in host_text, "")
    hints = [(int(a), int(b)) for a, b in re.findall(r"online lobby address hint: '.*' (\d+) of (\d+)", host_text)]
    add("the longest home address fits with (hide)", hints and all(a <= b or b < 180 for a, b in hints), str(hints))      # (a 4:3 window shows it on two rows)
    add("typed in the chat's bar and sent at once", sent[0] >= 1 and all(n >= (1 if KIND == "skip" else 2) for n in sent[1:]), "messages sent per PC: %s" % sent)
    layouts = re.findall(r"online lobby layout: (\w+) (.*)", host_text + "".join(texts))
    bad = [x[1] for x in layouts if x[0] != "ok"]
    add("texts fit beside the menu", layouts and not bad, bad[0] if bad else "%d checks, e.g. %s" % (len(layouts), layouts[-1][1] if layouts else ""))
    return res


def score(host_text, client_text, *more):
    if KIND == "voice":
        return score_game(host_text, client_text, *more) + score_voice(host_text, client_text, *more)
    if KIND in ("npc", "team"):
        texts = [host_text, client_text, *more]
        res = []
        fps = sorted(float(x) for t in texts for x in re.findall(r" fps=([\d.]+)", t))
        slack = 1500 if fps and fps[len(fps) // 2] < 15 else 300         # a test machine with 5 pictures a second
        for k, t in enumerate(texts[1:]):
            part, lines = score_watch(host_text, t, slack)
            print("PC %d\n  " % (k + 2) + "\n  ".join(lines))
            res += [("PC %d: %s" % (k + 2, name), ok, note) for name, ok, note in part]
        res += score_pictures(texts)[0][1:] if slack == 300 else []
        seen = [set(re.findall(r"online look: player (\d+)", t)) for t in texts]
        res.append(("every PC sees the others", all(seen), str([sorted(s) for s in seen])))
        return res + [("the script is finished", any("script finished" in t for t in texts[1:]), "")]
    if "online lobby host:" in host_text and KIND != "leave":
        return score_lobby(host_text, [client_text, *more]) + score_game(host_text, client_text, *more)
    return score_game(host_text, client_text, *more)


def score_voice(host_text, client_text, *more):
    """voice kind: every PC sends a test tone (A51_VOICE_FAKE_MIC); each must hear all the others."""
    res = []
    texts = [("host", host_text), ("client 1", client_text)] + [("client %d" % (k + 2), t) for k, t in enumerate(more)]
    want = len(texts) - 1
    for who, text in texts:
        heard = {}
        for m in re.finditer(r"voice: slot (\d+) frames=(\d+) lost=(\d+) gain=([\d.]+) pan=(-?[\d.]+) mutant=(\d)", text):
            heard[m.group(1)] = (int(m.group(2)), int(m.group(3)), m.group(4), m.group(5))
        sent = [int(x) for x in re.findall(r"voice: mode=\d+ mic=\d+ sent=(\d+)", text)]
        res.append((who + " sends its voice", bool(sent) and max(sent) >= 100, "sent %s" % (max(sent) if sent else 0)))
        good = {k: v for k, v in heard.items() if v[0] >= 100}
        res.append((who + " hears the %d others" % want, len(good) >= want, "slots %s" % {k: v[0] for k, v in heard.items()}))
        mixed = [int(x) for x in re.findall(r" mixed=(\d+)", text)]
        res.append((who + " plays what it hears", bool(mixed) and max(mixed) >= 100, "mixed %s" % (max(mixed) if mixed else 0)))
    return res


def too_late(text, command, others):
    """Two games on one slow machine: did this PC do that only when another one had already finished?"""
    k = text.find("command " + command)
    done = parse(text[:k])[-1:] if k > 0 else []
    return bool(done) and any("script finished" in t and parse(t) and done[0]["t"] > parse(t)[-1]["t"] - 3000 for t in others)


def score_chat(host_text, texts, add):
    """Written during the level: everybody reads it, and the keys move nobody meanwhile."""
    for who, line, readers in (("host", "All here? GO, 100%!", texts), ("client", "Hello from the LEVEL, a longer line that needs two rows here", [host_text] + texts[1:])):
        got = ["online chat line: " in t and re.search(r"online chat line: \S[^:]*: " + re.escape(line), t) is not None for t in readers]
        late = who == "host" and too_late(host_text, "chat", texts)
        add("the %s's message in the level reaches the others" % who, all(got) or late, "written after the others had finished" if late else str(got))
    client = texts[0]
    still = [int(x) for x in re.findall(r"online chat: closed, moved (-?\d+)", client)]
    after = re.findall(r"online chat: after it moved (-?\d+), paused=(\d)", client)
    jumped = "coop join: player" in client[client.find("online chat: opened"):] if "online chat: opened" in client else False
    add("writing moves nobody", len(still) == 2 and (max(still) < 40 or jumped), "moved %s cm while the bar was open" % still)
    add("Escape closes only the bar, then the keys walk again", after and after[-1][1] == "0" and int(after[-1][0]) > 20, str(after))
    layouts = re.findall(r"online chat layout: (\w+) (.*)", host_text + "".join(texts))
    add("messages fit in the view", layouts and all(x[0] == "ok" for x in layouts), layouts[-1][1] if layouts else "none")


def score_story(texts):
    """One of Them (1060): the level makes everybody a mutant at once, and every PC sees all of them so."""
    notes, ok, seen = [], True, False
    for k, t in enumerate(texts):
        for m in re.finditer(r"(?:campaign BeginGame done: players=\d+|online: client level begins,) level=(\d+)", t):
            if m.group(1) != "1060":
                continue
            rest = t[m.end():]
            rest = rest[:(re.search(r"campaign BeginGame done|client level begins", rest) or re.search(r"\Z", rest)).start()]
            forms = {}
            mine = (re.search(r" mine=([\d,]+)", rest) or re.search("()", "")).group(1).split(",")     # alone on his PC his own body is never drawn
            for p, mutant, body in re.findall(r"online friends: player (\d+) faction=\w+ mutant=(\d)[^\n]*?(?: body=(\w+))?\n", rest):
                forms.setdefault(p, []).append("b" if mutant == "1" and body and p not in mine and not int(body, 16) & 0xAAAAAAAA else mutant)      # b: a mutant who looks human
            if not forms or max(len(v) for v in forms.values()) < 4:
                continue
            seen = True
            human = sorted(p for p, v in forms.items() if "1" not in v[:6])      # within the first 18 s
            ok = ok and not human and len(forms) >= len(texts)
            notes.append("PC %d: %s" % (k + 1, " ".join("%s:%s" % (p, "".join(v[:6])) for p, v in sorted(forms.items()))))
    return ("everybody turns into the mutant in One of Them", ok, "; ".join(notes)) if seen else None


def looks_mutant(mask):
    """A mutant's body uses only the odd mesh bits; an HD suit (always human) mixes odd and even ones."""
    return bool(mask & 0xAAAAAAAA) and not mask & 0x55555555


# What the story makes of a player must be the same for everybody.  The short list of what may differ:
# the weapon in his hands, ammunition, grenades, health, mutagen (never compared), and below.
STORY_TICKS = 5         # so many samples in a row, 2 s apart: a difference only counts when it lasts


def story_may_differ(field, a, b):
    if field == "mutant":
        return a["can"] & b["can"] & 8                          # each one changes as he likes
    if field in ("hidearms", "holster", "cinema", "jump"):
        return a["seat"] or b["seat"]                           # one sits in a turret
    return False


def parse_story(text):
    own, seen, said, tick, level = {}, {}, {}, None, None
    for line in text.splitlines():
        m = re.search(r" story t=(\d+) level=(-?\d+) player=(\d+) (.*)", line)
        if m:
            tick, level = int(m.group(1)), int(m.group(2))
            f = {k: int(v, 16 if k in ("body", "arms", "items") else 10) for k, v in re.findall(r"(\w+)=(-?\w+)", m.group(4))}
            f["level"] = level
            f["held"] = f.get("held", 0) or -1                  # nothing in his hands: 0 here, -1 in others' logs
            f["qt"] = int((re.search(r" qt=(-?\d+)", line) or [0, -1])[1])
            own.setdefault(int(m.group(3)), {})[tick] = f
            continue
        m = re.search(r" story seen t=(\d+) level=(-?\d+) player=(\d+) mutant=(\d) body=(\w+) held=(-?\d+)", line)
        if m:
            seen.setdefault(int(m.group(3)), {})[int(m.group(1))] = {"mutant": int(m.group(4)), "body": int(m.group(5), 16), "held": int(m.group(6)) or -1, "qt": int((re.search(r" qt=(-?\d+)", line) or [0, -1])[1]), "level": int(m.group(2))}
            continue
        m = re.search(r" hud text player (\d+): \x18\s*(.*)", line)
        if m and tick is not None and "TEST" not in m.group(2):
            said.setdefault(int(m.group(1)), []).append((tick, level, m.group(2).strip()))
    return own, seen, said


def longest(ticks, differ):
    """The longest stretch of samples that differ: (samples, first tick)."""
    best, n, first = (0, 0), 0, 0
    for t in ticks:
        if differ(t):
            n, first = n + 1, first if n else t
            best = max(best, (n, first), key=lambda x: x[0])
        else:
            n = 0
    return best


def changing(s, at, n):
    """Under 3 s of the game's own time (a slow test machine needs far longer for it): he is just turning into the other body."""
    last = max(t for t in s if t < at + n)
    return s[at]["qt"] >= 0 and s[last]["qt"] - s[at]["qt"] < 3000


def score_same(texts):
    """All players are in the same story at the same moments, and everybody sees the others as they are."""
    logs = [parse_story(t) for t in texts]
    own = {p: s for log in logs for p, s in log[0].items()}
    if len(own) < 2 or not all(own.values()):
        return None
    tested = {p for log, t in zip(logs, texts) for p in log[0] if "online qa mutate" in t or "mutate1 player" in t}
    bad, count, first = [], 0, min(own)
    both = lambda p, q: [t for t in sorted(own[p]) if t in own[q] and own[p][t]["level"] == own[q][t]["level"] and own[p][t]["up"] and own[q][t]["up"]]
    by_level = lambda ticks, p: [[t for t in ticks if own[p][t]["level"] == lv] for lv in sorted({own[p][t]["level"] for t in ticks})]
    for q in sorted(own):
        for ticks in by_level(both(first, q), q) if q != first else []:
            count += len(ticks)
            for field in ("cinema", "mutant", "can", "tutorial", "arms", "items", "maxhp", "maxmut", "jump", "hidearms", "holster", "candie"):
                if field in ("mutant", "arms") and tested & {first, q}:
                    continue
                n, at = longest(ticks, lambda t: own[first][t][field] != own[q][t][field] and not story_may_differ(field, own[first][t], own[q][t]))
                if n >= STORY_TICKS:
                    a, b = own[first][at], own[q][at]
                    if field == "arms" and n <= 8 and not (a[field] and b[field]):
                        continue        # Level Select: the first weapons come to everybody within the first seconds, not at the same moment
                    bad.append("%d %s: player %d has %x, player %d has %x for %d s" % (b["level"], field, first, a[field], q, b[field], 2 * n))
    for log in logs:
        for p, s in log[0].items():                 # a body of this PC, seen in the other view
            n, at = longest(sorted(s), lambda t: looks_mutant(s[t]["body"]) != bool(s[t]["mutant"])) if len(log[0]) > 1 else (0, 0)
            if n >= STORY_TICKS and not changing(s, at, n):
                bad.append("%d body: player %d mutant=%d, his body %x for %d s" % (s[at]["level"], p, s[at]["mutant"], s[at]["body"], 2 * n))
        for p, s in log[1].items():
            ticks = [t for t in sorted(s) if p in own and t in own[p] and own[p][t]["level"] == s[t]["level"] and own[p][t]["up"]]
            for field, differ in (("mutant", lambda t: s[t]["mutant"] != own[p][t]["mutant"]), ("held", lambda t: s[t]["held"] != own[p][t]["held"] and not own[p][t]["seat"]),
                                  ("body", lambda t: looks_mutant(s[t]["body"]) != bool(s[t]["mutant"]))):
                n, at = longest(ticks, differ)
                if n >= STORY_TICKS and not (field == "body" and changing(s, at, n)):
                    bad.append("%d %s: player %d is %d, seen by player %d as %d for %d s" % (s[at]["level"], field, p, own[p][at].get(field, 0), min(log[0] or {-1: 0}), s[at][field], 2 * n))
    said = {p: list(s) for log in logs for p, s in log[2].items()}
    if len(texts) == 1:
        said = {}               # plain splitscreen: texts only in player 1's view, as Vortex wants it (2027-01-02)
    for p, lines in said.items():
        for t, level, line in lines:
            for q in own:
                here = [u for u in range(t - 3, t + 11) if u in own[q] and own[q][u]["level"] == level]
                if len(here) >= 8 and min(here) < t and not any(x[2] == line and abs(x[0] - t) <= 15 for x in said.get(q, [])):
                    bad.append("%d text: player %d did not see '%s' (player %d did)" % (level, q, line[:50], p))
    bad = sorted(set(bad))
    return ("the same story for everybody", not bad and count > 5, "%d moments compared, %d differences: %s" % (count, len(bad), "; ".join(bad[:25])))


def score_forms(text, players):
    """The same in plain splitscreen (run_linux.sh story2 to story4)."""
    rows = [re.findall(r" (\d):(\d):(\w+):(\d+)", line) for line in re.findall(r"forms(.*)", text)]
    rows = [r for r in rows if len(r) == players][:15]           # the first 30 s
    human = [p for p in range(players) if not any(r[p][1] == "1" and int(r[p][2], 16) & 0xAAAAAAAA for r in rows)]
    return bool(rows) and not human, " | ".join(" ".join("%s:%s:%s:%s" % x for x in r) for r in rows[:6])


def score_rules(texts, add):
    scenes = [re.findall(r"cutscene bodies: (hidden|shown again|DRAWN|drawn 100)", x) for x in texts]
    if any("hidden" in s for s in scenes):
        add("no player stands in a cutscene, all are back after it", not any("DRAWN" in s for s in scenes) and all(s.count("shown again") >= s.count("hidden") - 1 for s in scenes) and
            any("drawn 100" in s[s.index("shown again"):] for s in scenes if "shown again" in s), str([(s.count("hidden"), s.count("shown again"), s.count("drawn 100")) for s in scenes]))
    starts = score_scene_starts(texts)
    if starts and "late" not in KIND:
        add(*starts)
    def level_begins(text, what):
        m = re.search(r"wall=(\d+) .*?enemy anims: new level unix=(\d+)", text)
        return [int(x) + int(m.group(2)) - int(m.group(1)) for x in re.findall(r"wall=(\d+) .*?" + what, text)] if m else []
    host = level_begins(texts[0], r"online: all in,")
    for i, text in enumerate(texts[1:]):
        mine = level_begins(text, r"online: the host begins, waited")
        if host and mine:                            # each start of the host has one here within a second and a half
            gaps = [min(abs(h - m) for m in mine) for h in host]
            add("PC %d: the level begins when the host's does" % (i + 2), min(gaps) < 1500, "ms apart: %s" % gaps[:20])
    for i, text in enumerate(texts[1:]):
        scene = score_scenes(texts[0], text)
        if scene:
            add(*scene)
        kinds = score_enemy_anims(texts[0], text)
        if kinds:
            add(*kinds)
        name, ok, note = score_anims(text)
        add("PC %d: %s" % (i + 2, name), ok, note)
    """What splitscreen does by itself: one side, one world, bodies, readable hints, one start."""
    friends = [m.groups() for t in texts for m in re.finditer(r"online friends: player (\d+) faction=(\w+) mutant=(\d) allies=(\d+) hostile=(\d+) red=(\d+) playersagainst=(\d+)", t)]
    bad = [f for f in friends if f[2] == "0" and (f[1] != "1" or f[4] != "0" or f[5] != "0" or f[6] != "0")]
    add("everyone is on the soldiers' side", friends and not bad, "%d checks, up to %s allies, bad: %s" % (len(friends), max([int(f[3]) for f in friends] or [0]), bad[:2]))
    story = score_story(texts)
    if story:
        add(*story)
    same = score_same(texts)
    if same:
        add(*same)
    hints = re.findall(r"online hint: (.*)", "".join(texts))
    add("hints name the key", hints and not any("{" in h for h in hints), str(hints[:1]))
    nobody = [x for t in texts for x in re.findall(r"online world: dead enemy \d+ taken away without a body.*", t)]
    dies = len(re.findall(r"online world: enemy \d+ dies here", "".join(texts)))
    gone = len(re.findall(r"taken away, alive for the host", "".join(texts)))
    shots = sum(len(re.findall(r"online qa hit: on", t)) for t in texts[1:])
    own = sorted({m for m in re.findall(r"from player raw=([0-9.]+)", texts[0])})
    partner = re.findall(r"online world: partner hit \S+ damage=([0-9.]+)", texts[0])
    cries = sum(len(re.findall(r"online hit: cry of pain here", t)) for t in texts[1:])
    old = re.findall(r"online hit: on the joining PC, his own rules would have (\w+) it \(state (\w+)", "".join(texts[1:]))
    add("a joining player's shots do damage", not shots or [d for d in partner if float(d) < 200] or "partner's hit ignored by" in texts[0] or "partner's hit too late" in texts[0],     # asleep: he ignores the host's too
        "%d times 3 hits, arrived %s, the host's own %s, cries of pain %d, without the fix: %s" % (shots, partner[:8], own[:4], cries, {o: old.count(o) for o in set(old)}))
    music = [re.findall(r"music: (\S+) state", t) for t in texts]
    add("the same music everywhere", all(set(music[0][:-1]) <= set(m) for m in music[1:]), " | ".join(" ".join(m[:8]) for m in music))
    near = [int(x) for x in re.findall(r"online world: enemy \d+ gone after \S+ s, bodies near: (\d+)", "".join(texts))]
    add("the dead leave a body", not nobody and (len(near) < 4 or sum(x > 0 for x in near) > 0.7 * len(near)),
        "%d died on joining PCs (%d of %d with a body there), %d taken away by the level, %s" % (dies, sum(x > 0 for x in near), len(near), gone, nobody[:1]))
    zones = [x for t in texts for x in re.findall(r"zone: player \d+ was in .*", t)]
    add("everyone's room is right", len(zones) < 12 * len(texts), "%d corrected %s" % (len(zones), zones[:1]))
    rooms = [[int(x) for x in re.findall(r"view \d+ viewport=.* room=(\d+)", t)] for t in texts]
    none = [sum(x == 0 for x in r) for r in rooms]
    add("every view starts in a room (else the whole level is drawn)", all(n <= 3 + len(r) // 10 for n, r in zip(none, rooms)), "without: %s" % ["%d of %d" % (n, len(r)) for n, r in zip(none, rooms)])
    late = [m.groups() for t in texts for m in re.finditer(r"online: all in, (\d+) of (\d+) after (\S+) s", t)]
    add("the level waits for everyone", all(a == b for a, b, c in late), ", ".join("%s of %s after %s s" % x for x in late))


def score_skip(host_text, texts):
    """The campaign's first movie from the lobby: all PCs begin it together, and it ends when everybody has pressed."""
    res = []
    add = lambda name, ok, note: res.append((name, bool(ok), note))
    every = [host_text] + texts
    here = [re.findall(r"movie vote: begins, movie (\d), (\d) players here", t) for t in every]
    add("every PC shows the movie once", all(len(x) == 1 and x[0][0] == "1" for x in here), str(here))
    total = sum(int(x[0][1]) for x in here if x)
    lines = [re.findall(r"movie line: (Skip: (\d) of (\d).*)", t) for t in every]
    add("the line names the key", all(l and "press" in l[0][0] for l in lines), str([l[0][0] for l in lines if l]))
    add("one press does not end it", all(any(v == "1" for _, v, n in l) for l in lines) and all(int(n) <= total for l in lines for _, v, n in l), " | ".join(",".join(v + "/" + n for _, v, n in l) for l in lines))
    add("everybody is counted", any(int(n) == total for l in lines[:1] for _, v, n in l), "%d players" % total)
    ends = [re.findall(r"movie vote: over after (\S+) s, skipped=(\d)", t) for t in every]
    add("all end it together", all(len(e) == 1 and e[0][1] == "1" for e in ends) and max(float(e[0][0]) for e in ends) - min(float(e[0][0]) for e in ends) < 4, str(ends))
    clock = [re.findall(r"movie vote: begins, .*unix=(\d+)", t) for t in every]
    add("all begin it at the same time", all(clock) and max(int(x[0]) for x in clock) - min(int(x[0]) for x in clock) < 3000, "ms after the first: " + str([int(x[0]) - min(int(y[0]) for y in clock if y) for x in clock if x]))
    add("then all are in the level", all("in step with the host" in t for t in texts), "")
    late = re.findall(r"online: all in, (\d+) of (\d+) after (\S+) s", host_text)
    add("the level waits for everyone", late and all(a == b for a, b, c in late), str(late))
    return res


def score_anims(text):
    """Joining PC: its characters do what the host says and nothing of their own."""
    last = re.findall(r"online anims: (\d+) frames, the host changed (\d+), set here (\d+), jumps (\d+), own ideas (\d+)", text)
    if not last:
        return ("characters move as on the host", False, "no count")
    n, news, sets, jumps, own = (int(x) for x in last[-1])
    return ("characters move as on the host", own == 0 and sets <= 1.3 * news + 40, "%d frames, %d changes by the host, %d set here, %d jumps, %d own ideas" % (n, news, sets, jumps, own))


SCENE = re.compile(r"wall=(\d+) .*?scene (\S+) t=([\d.]+) who=(\d+) active=(\d) anim=(-?\d+) frame=([-\d.]+) pos=(-?\d+),(-?\d+),(-?\d+) yaw=(-?\d+)")


def scene_points(text):
    out = {}
    for m in SCENE.finditer(text):
        v = m.groups()
        out.setdefault((v[1], int(float(v[2])), int(v[3])), (float(v[2]), int(v[4]), int(v[5]), float(v[6]), [int(x) for x in v[7:10]], int(v[10])))
    return out


def score_scenes(host_text, client_text):
    """In-game cutscenes: each character, second by second, as on the host."""
    h, c = scene_points(host_text), scene_points(client_text)
    names = {k[0] for k in h} & {k[0] for k in c}
    if not names:
        return None
    last = {n: max(k[1] for k in c if k[0] == n) for n in names}        # the test may end inside a scene
    lost = anim = frame = place = turn = n = 0
    bad = []
    for k, a in h.items():
        if k[0] not in names or k[1] > last[k[0]]:
            continue
        n += 1
        b = c.get(k)
        if not b:
            lost += 1
            bad.append("%s t=%d who=%d missing" % k)
            continue
        dt = 30 * (b[0] - a[0])
        off = (a[2] != b[2], a[2] == b[2] and abs(b[3] - a[3] - dt) > 6, max(abs(x - y) for x, y in zip(a[4], b[4])) > 40 + 20 * abs(dt) / 3, abs((a[5] - b[5] + 180) % 360 - 180) > 20)
        anim, frame, place, turn = anim + off[0], frame + off[1], place + off[2], turn + off[3]
        if any(off):
            bad.append("%s t=%d who=%d" % k + " host=%s join=%s" % (a[1:], b[1:]))
    for x in bad[:12]:
        print("  scene differs: " + x)
    return ("characters in in-game cutscenes do the same as on the host", n > 0 and lost + anim + frame + place + turn <= 0.05 * n + 1,
            "%d scenes, %d points: %d missing, %d other animation, %d other moment, %d other place, %d turned" % (len(names), n, lost, anim, frame, place, turn))


def score_scene_starts(every):
    """In-game cutscenes: every PC begins each one at the same moment (the copies run on one PC, one clock)."""
    begin = []
    for t in every:
        m = re.search(r"wall=(\d+) .*?enemy anims: new level unix=(\d+)", t)
        if not m:
            return None
        off, out = int(m.group(2)) - int(m.group(1)), {}
        for s in SCENE.finditer(t):                  # the scene's own clock says when it began
            out.setdefault(s.group(2), int(s.group(1)) + off - 1000 * float(s.group(3)))
        begin.append(out)
    names = sorted(set().union(*begin))
    if not names:
        return None
    never = ["%s on PC %d" % (n, i + 1) for n in names for i, b in enumerate(begin) if n not in b]
    gaps = {n: max(b[n] for b in begin if n in b) - min(b[n] for b in begin if n in b) for n in names}
    return ("every PC begins each in-game cutscene at the same time", not never and max(gaps.values()) < 2000,
            "%d scenes, at most %.1f s apart (%s)%s" % (len(names), max(gaps.values()) / 1000, max(gaps, key=gaps.get), ", missing: " + ", ".join(never[:6]) if never else ""))


def score_enemy_anims(host_text, client_text):
    """Every kind of character: the order of animations on the joining PC is the host's."""
    def read(text):
        out, level = {}, 0
        for line in text.splitlines():
            if "enemy anims: new level" in line:
                level += 1
            m = re.search(r"wall=(\d+) .*?enemy anim (\d+) (\S+) (.+) alive=", line)
            if m:
                out.setdefault((level, int(m.group(2)), m.group(3)), []).append((int(m.group(1)), m.group(4)))
        return out
    h, c = read(host_text), read(client_text)
    levels = {k[0] for k in h}, {k[0] for k in c}
    if levels[0] != levels[1]:                       # counted from the first level that has enemies
        order = [sorted(x) for x in levels]
        h, c = ({(order[i].index(k[0]),) + k[1:]: v for k, v in d.items()} for i, d in enumerate((h, c)))
    kinds = {}
    for k in set(h) & set(c):
        a, b = h[k], c[k]
        hn, cn = [x[1] for x in a], [x[1] for x in b]
        same = difflib.SequenceMatcher(None, hn, cn, autojunk=False).get_matching_blocks()
        ha, cb = set(), set()
        for m in same:
            ha.update(range(m.a, m.a + m.size))
            cb.update(range(m.b, m.b + m.size))
        first = min(ha) if ha else len(hn)
        last = max(ha) if ha else -1                 # before he was known here, or after this PC stopped
        lost = [i for i in range(first, last) if i not in ha and a[i + 1][0] - a[i][0] > 300]
        own = [i for i in range(1, len(cn)) if i not in cb]     # (the first one is from before the host's first word)
        t = kinds.setdefault(k[2], [0, 0, 0, 0])
        t[0] += 1
        t[1] += len(cn)
        t[2] += len(own)
        t[3] += len(lost)
        for i in own[:1]:
            if t[2] < 4:
                print("  %s %d: %s only here (host then: %s)" % (k[2], k[1], cn[i], hn[max(0, first):][:6]))
    if not kinds:
        return None
    n, own, lost = (sum(t[i] for t in kinds.values()) for i in (1, 2, 3))
    return ("each kind of enemy moves as on the host", own <= 0.05 * n + 2 and lost <= (0.3 if KIND == "lag" else 0.08) * n + 2,     # (a bad line: short ones are over before they arrive)
            ", ".join("%s (%d): %d animations, %d not the host's, %d missed" % (k, *t) for k, t in sorted(kinds.items())))


ANIM_KINDS = [("die", r"DEATH|DIE|DYING|RAGDOLL"), ("hit", r"PAIN|HIT|FLINCH|STAGGER|KNOCK"), ("melee", r"MELEE|PUNCH|KICK|BITE|CLAW"), ("reload", r"RELOAD"),
              ("shoot", r"SHOOT|FIRE|THROW|GRENADE"), ("jump", r"JUMP|LEAP|LAND|FALL"), ("crouch", r"CROUCH|DUCK|COVER"), ("strafe", r"(MOVE_|STRAFE_?)(LEFT|RIGHT)"),
              ("run", r"RUN\w*(MOVE|FORWARD|BACK)|CHARGE|SPRINT"), ("walk", r"WALK\w*(MOVE|FORWARD|BACK)|^MOVE"), ("turn", r"TURN"),
              ("aim", r"AIM|ALERT|COMBAT"), ("stand", r"IDLE|STAND|BIND"), ("talk or scene", r".")]


def anim_kind(name):
    return next(k for k, rule in ANIM_KINDS if re.search(rule, name.upper()))


def watch_read(text):
    """One copy's log -> per level: {who: [(unix ms, animation)]}, {who: [(unix ms, x, y, z, health)]}; players are called p0 to p3."""
    m = re.search(r"wall=(\d+) .*?enemy anims: new level unix=(\d+)", text)
    off = int(m.group(2)) - int(m.group(1)) if m else 0
    levels, before = [({}, {}, {})], 0
    watch_read.skip = skip = {}         # half seconds not compared: "" while a copy stands still (loads), "p0" while that player watches a scene, where nobody sees him
    for line in text.splitlines():
        w = re.match(r"wall=(\d+) ", line)
        if not w:
            continue
        t = int(w.group(1)) + off
        if before and t - before > 1000:
            skip.setdefault("", set()).update(range(before // 500, t // 500 + 4))
        before = t
        m = re.search(r" story t=\d+ .*player=(\d+) .*cinema=1", line)
        if m:
            skip.setdefault("p" + m.group(1), set()).update(range(t // 500 - 6, t // 500 + 7))
        if "enemy anims: new level" in line:
            levels.append(({}, {}, {}))
            continue
        anims, places, dead = levels[-1]
        m = re.search(r" (enemy|player) anim (\d+) (\S+) (.+?) alive=(\d)", line)
        if m:
            who = m.group(2) + " " + m.group(3) if m.group(1) == "enemy" else "p" + m.group(2)
            anims.setdefault(who, []).append((t, m.group(4)))
        elif line.endswith(" dies here"):
            dead[line.split()[-3]] = t
        elif " online world t=" in line:
            for i, x, y, z, hp in re.findall(r" (\d+):\d:(-?\d+),(-?\d+),(-?\d+):(\d+):\d+", line):
                places.setdefault(i, []).append((t, int(x), int(y), int(z), int(hp)))
        elif " online probe t=" in line:
            for i, x, y, z in re.findall(r" (\d):(-?\d+),(-?\d+),(-?\d+):", " " + line.split(" all ")[-1]):
                places.setdefault("p" + i, []).append((t, int(x), int(y), int(z), 1))
    return [l for l in levels if l[0]]


def score_watch(host_text, client_text, slack=300):
    """Each character, every tenth of a second: does the joining PC show what the host shows (give or take `slack` ms)?
    Then how often each kind of animation was seen, for how long it was another one, and the longest such stretch."""
    from bisect import bisect_right
    from datetime import datetime, timezone
    hour = lambda t: datetime.fromtimestamp(t / 1000, timezone.utc).strftime("%H:%M:%S")
    table, pairs, far, n_place, far_who = {}, {}, 0, 0, {}
    host, skip = watch_read(host_text), watch_read.skip
    other = watch_read(client_text)
    skip = {k: skip.get(k, set()) | watch_read.skip.get(k, set()) for k in set(skip) | set(watch_read.skip) | {""}}
    for (ha, hp, _), (ca, cp, dead) in zip(host, other):
        end = min(max(v[-1][0] for v in d.values()) for d in (hp or ha, cp or ca))
        for who in sorted(set(ha) & set(ca)):
            h, c = ha[who], ca[who]
            ht, ct = [x[0] for x in h], [x[0] for x in c]
            group = table.setdefault("players" if who[0] == "p" and who[1:].isdigit() else "characters", {})
            for i, (t, a) in enumerate(h):
                if t > ct[0]:
                    group.setdefault(anim_kind(a), [0, 0, 0, 0, ""])[0] += 1
            alive = [[x[0] for x in d.get(who.split()[0], []) if x[4] > 0] for d in (hp, cp)]     # the dead lie still
            gone, run, since = min([end, dead.get(who.split()[0], end)] + [x[-1] for x in alive if x]), 0, 0
            for t in range(max(ht[0], ct[0]) + 1000, gone, 100):
                if t // 500 in skip[""] or t // 500 in skip.get(who, ()):
                    run = 0
                    continue
                mine = c[bisect_right(ct, t) - 1][1]
                now = h[bisect_right(ht, t) - 1][1]
                near = {h[i][1] for i in range(max(0, bisect_right(ht, t - slack) - 1), bisect_right(ht, t + slack))}
                k = group.setdefault(anim_kind(now), [0, 0, 0, 0, ""])
                k[1] += 1
                if mine in near:
                    run = 0
                    continue
                since = t if not run else since
                run += 1
                k[2] += 1
                pairs[(now, mine)] = pairs.get((now, mine), 0) + 1
                if run > k[3]:
                    k[3], k[4] = run, "%s at %s UTC: host %s, here %s" % (who, hour(since), now, mine)
        for who in set(hp) & set(cp):
            ct = [x[0] for x in cp[who]]
            for a, b in zip(hp[who], hp[who][1:]):
                i = bisect_right(ct, a[0])
                if 0 < i < len(ct) and a[4] > 0 and cp[who][i][4] > 0:
                    n_place += 1
                    room = 100 + 1.5 * dist(a[1:4], b[1:4])
                    d = min(dist(x[1:4], a[1:4]) for x in cp[who][max(0, i - 2):i + 2])
                    if d > room:
                        far += 1
                        f = far_who.setdefault(who, [0, 0, ""])
                        f[0] += 1
                        if d > f[1]:
                            f[1], f[2] = d, hour(a[0])
    died, off, lost = 0, [], []                     # dead on the host: how much later here (the host writes twice a second)
    for (_, hp, _), (_, cp, dead) in zip(watch_read(host_text), watch_read(client_text)):
        end = min([max(v[-1][0] for v in d.values()) for d in (hp, cp) if d] or [0]) - 3000
        for who in set(hp) & set(cp):
            a, b = (max([x[0] for x in d[who] if x[4] > 0] or [0]) for d in (hp, cp))
            if who[0] != "p" and a and b and min(a, b) < end:
                died += 1
                if who in dead and b < a < dead[who] + 1500:        # he writes the moment itself; his last sign of life before it can be seconds old
                    b = a if dead[who] - a < 3000 else dead[who]
                (off if abs(a - b) < 1500 else lost).append((b - a) if abs(a - b) < 1500 else "%s: last alive %.1f s %s than on the host" % (who, abs(b - a) / 1000, "later" if b > a else "earlier"))
    out, res = [], []
    for group, rows in sorted(table.items()):
        out.append("%s: kind, times seen on the host, seconds, seconds with another animation here, longest stretch" % group)
        for kind, _ in ANIM_KINDS:
            r = rows.get(kind)
            out.append("  %-13s %s" % (kind, "%5d x %7.1f s, wrong %6.1f s (%4.1f %%), longest %.1f s %s" % (r[0], r[1] / 10, r[2] / 10, 100 * r[2] / max(1, r[1]), r[3] / 10, r[4]) if r else "never seen"))
        total, wrong = sum(r[1] for r in rows.values()), sum(r[2] for r in rows.values())
        res.append(("%s show the host's animation at the same time" % group, total > 100 and wrong <= 0.05 * total, "%.0f s compared, %.1f s other (%.1f %%), longest %.1f s" %
                    (total / 10, wrong / 10, 100 * wrong / max(1, total), max(r[3] for r in rows.values()) / 10)))
    out += ["most often: host %s, here %s: %.1f s" % (*k, n / 10) for k, n in sorted(pairs.items(), key=lambda x: -x[1])[:12]]
    out += ["another place: %s, %d times, up to %d cm at %s UTC" % (w, *f) for w, f in sorted(far_who.items(), key=lambda x: -x[1][1])[:8]]
    if died:
        res.append(("characters die or go when they do on the host", not lost, "%d, at most %.1f s apart; %s" % (died, max([abs(x) for x in off] or [0]) / 1000, "; ".join(lost[:6]) or "nobody else")))
    res.append(("everybody stands where the host has him", n_place > 20 and far <= 0.03 * n_place, "%d of %d places more than 1 m off" % (far, n_place)))
    return res, out


def score_game(host_text, client_text, *more):
    if KIND == "skip":
        return score_skip(host_text, [client_text, *more])
    if KIND in ("leave", "drop"):
        return score_leave(host_text, client_text, *more)
    if KIND == "boss":
        return score_boss(host_text, client_text, *more)
    if KIND == "monkey":
        return score_monkey(host_text, client_text, *more)
    if "online qa mutate" in client_text:
        return score_looks(host_text, client_text)
    if KIND != "crash" and host_text.count("online qa endlevel") > 3:     # the host is through first and quits
        return score_campaign(host_text, client_text, *more)
    if max([int(x) for x in re.findall(r" qt=(\d{6,}) ", host_text[-3000:])] or [0]) > 450000 and "script finished" in host_text:
        return score_soak(host_text, client_text, *more)        # (a slower guest is back in the lobby when the host is through)
    if KIND == "crash" or "online: back to the lobby" in client_text:
        return score_back(host_text, client_text)
    if "manturret:" in client_text:
        return score_turret(host_text, client_text)
    if host_text.count("online qa endlevel") > 1:
        return score_campaign(host_text, client_text, *more)
    if max([int(x) for x in re.findall(r" qt=(\d{6,}) ", host_text[-3000:])] or [0]) > 450000:
        return score_soak(host_text, client_text, *more)
    if "online qa endlevel" in host_text:
        res = score_next(host_text, client_text)
        for k, text in enumerate(more):
            if text.count("online: client level begins") < 2:
                res += [("late client %d: %s" % (k + 2, n), ok, note) for n, ok, note in score_late(host_text, text)]
                continue
            res += [("client %d: %s" % (k + 2, n), ok, note) for n, ok, note in score_next(host_text, text) if note != "no enemy to kill"]
        return res
    left = host_text.count("online qa: alone")
    if left and KIND != "lobby":                    # the PC test's host also says it when the others are through
        return score_rejoin(host_text, client_text)
    if "online qa medic" not in host_text:
        return score_restart(host_text, client_text)
    h, c = parse(host_text), parse(client_text)
    res = []
    tour = re.search(r"controls tour: ((?:PASS|FAIL).*)", host_text)
    if tour:
        res.append(("Controls in the host's menu", tour.group(1).startswith("PASS"), tour.group(1)))
    names = sorted(set(re.findall(r"online: player \d+ is called '(.*?)'", host_text)))
    if any("Tester" in x for x in names):       # Linux: run_online.sh gives each PC its name
        res.append(("names", all(x.startswith("Tester_") for x in names) and len(names) >= 2 + len(more), ", ".join(names)))
    body = re.search(r"online qa nextbody: player (\d+) body (\d+)", client_text)
    if body:
        res.append(("host sees the client's new body", "player %s body %s, was" % body.groups() in host_text, body.group(0)))
    cont = re.search(r"continue: level=(\d+) checkpoint=(-?\d+) (.*)", host_text)
    if cont:
        res.append(("host continues his saved game", cont.group(3) == "chosen" and len(h) > 20, cont.group(0)))

    def add(name, ok, note):
        res.append((name, bool(ok), note))

    add("connected", any(s["other"] >= 0 for s in h) and any(s["other"] >= 0 for s in c),
        "found by itself" if "host found by itself" in client_text else
        "by address" if "no host found, connecting" in client_text else "never joined")
    if "host found by itself" in client_text and "online join row" in client_text + host_text:
        rows = re.findall(r"online join row (\d+): (.*)", client_text)
        add("the Join page lists the host once, by name", rows and all(r[0] == "0" and re.match(r"\S.*  (\d of \d|\(full\))$", r[1]) for r in rows), str(rows))
    hs, cs = (next((s["me"] for s in g if s["me"] >= 0), -1) for g in (h, c))
    track = lambda g, slot: [dict(s, other=slot, odead=s["all"][slot][1], opos=s["all"][slot][0]) for s in g if slot in s["all"]] or g
    for name, owner, viewer in (("host sees the client move", c, track(h, cs)), ("client sees the host move", h, track(c, hs))):
        r = seen(owner, viewer)
        if not r:
            add(name, False, "not enough samples of both (%d own, %d seen)" % (len(owner), len(viewer)))
        else:
            add(name, r["own"] > 150 and (r["view"] > 0.5 * r["own"] or r["p90"] < 60) and r["median"] < 100,
                "moved %.0f, seen moving %.0f, median error %.0f, 90%% %.0f (cm, %d samples)" %
                (r["own"], r["view"], r["median"], r["p90"], r["n"]))
    unarmed = lambda s: all(x["weapon"] in (-1, 1, 12) for x in s)      # a level that starts with the scanner only
    add("host sees the client fire", "online partner weapon event" in host_text or unarmed(c),
        "%d weapon events" % host_text.count("online partner weapon event"))
    add("client sees the host fire", "online partner weapon event" in client_text or unarmed(h) or "coop downed" in host_text,
        "%d weapon events" % client_text.count("online partner weapon event"))
    score_down(host_text, client_text, add)
    score_world(host_text, client_text, add)
    score_things(host_text, client_text, add)
    scans = [re.findall(r"scan player \d+: (ok|WRONG) wanted (\S.*?) got", t) for t in (host_text, client_text, *more)]
    if "command scangive" in client_text:
        # a fight goes on there: characters move, and somebody may step in between once
        mates = [[n for n in s if "NPC" not in n[1]] for s in scans]
        every = [n for s in mates for n in s]
        wrong = [n for n in every if n[0] != "ok"] if sum(n[0] == "ok" for n in every) < 0.5 * len(every) else []
        add("players scan each other across PCs", not wrong and all(any("host" in n[1].lower() for n in s) for s in scans[1:]),
            "%s%s" % (["%d scans" % len(s) for s in scans], " WRONG %s" % wrong[:4] if wrong else ""))
    boxes = [sorted(set(re.findall(r"scan box of player (\d+) around (\w+)", x))) for x in (host_text, client_text, *more)]
    if "command scangive" in client_text:
        late = too_late(host_text, "scannow", (client_text, *more))
        add("the blue box is seen on the other PCs", any(boxes) or late, "scanned after the others had finished" if late else str(boxes))      # (who is beside whom at that moment is up to the fight)
    if "command chat" in client_text:
        score_chat(host_text, [client_text, *more], add)
    score_rules([host_text, client_text, *more], add)
    add("both scripts finished", finished(host_text, client_text) and "script finished" in client_text,
        "host %s, client %s" % (finished(host_text, client_text), "script finished" in client_text))
    joins = client_text.count("SM_ONLINE_LOGIN -> SM_START_GAME")
    add("joined at the first try", joins == 1, "%d logins" % joins)
    score_texts((host_text, client_text, *more), add)
    if more or any(len(s["mine"]) > 1 for s in h + c):
        score_extra(host_text, [client_text, *more], add)
    return res


def report(res):
    for name, ok, note in res:
        print("%-4s %s: %s" % ("PASS" if ok else "FAIL", name, note))
    ok = all(r[1] for r in res)
    print("ONLINE: %s" % ("PASS" if ok else "FAIL"))
    return 0 if ok else 1


def simulate(fault=None):
    logs = {"host": ["wall=1 qt=1 script finished", "online qa medic: revives whoever goes down"], "join": ["wall=1 qt=1 online: host found by itself, joining", "state SM_ONLINE_LOGIN -> SM_START_GAME"]}
    line = "wall=1 qt=1 online probe t=%d role=%s me=%d dead=%d hp=100 weapon=%d pos=%d,0,0 other=%d dead=%d weapon=5 pos=%d,0,0 mine=%d all 1:%d,0,0:0:%d"
    for i in range(300):
        t = i * 250
        hx, cx = min(i, 60) * 10, min(i, 80) * 8 + 200
        down = int(140 <= i < 160)
        dead = int(i >= 160 and fault == "norespawn")
        if i == 160 and not dead:
            logs["join"].append("coop revived slot=0 health=35")
        if i == 140:
            logs["join"].append("kill player 0: dying")
        logs["host"].append(line % (t, "host", 0, 0, 5, hx, 1, dead, 200 if fault == "frozen" else cx, 0, 200 if fault == "frozen" else cx, down))
        logs["join"].append(line % (t + 90, "client", 1, dead, 5, cx, 0, 0, hx, 1, cx, down))
    # the shared world: two enemies, one killed by the client
    entry = " 1:1:%d,0,0:100:5" + " 2:0:900,0,0:100:7"
    logs["host"].append("online world: partner in the level, 3 past actions, 2 characters")
    logs["join"].append("online world: in step with the host, 3 past actions, 2 characters (0 missing)")
    for i in range(150):
        t, x = i * 500, i * 4
        for role, off in (("host", 0), ("join", 90)):
            who = entry % (x if role == "host" or fault != "enemyfar" else x + 5000)
            alive = 2
            if i > 120 and not (fault == "nokill" and role == "host"):
                who, alive = " 2:0:900,0,0:100:7", 1
            if fault == "ghosts" and role == "join":
                alive = 6
            logs[role].append("online world t=%d role=%s link=1 synced=%d alive=%d actions=5 bad=0 shots=4 hits=1 missing=0 list%s" %
                              (t + off, "host" if role == "host" else "client", int(role == "join"), alive, who))
            if i % 30 == 0 and not (fault == "noevents" and role == "join"):
                logs[role].append("online world action 00000001:%08X if 0: Door" % i)
    logs["join"].append("online world qa killenemy: id=1 health=100")
    logs["host"].append("online world: partner hit 00000001:00000002 damage=400.0 health=100.0 -> 0.0")
    logs["join"].append("online qa breakthing: 0000000A:0000000B type=5 distance=1300 broken=1 of 9 things")
    if fault != "nobreak":
        logs["host"].append("online thing 0000000A:0000000B from the partner: stage=255 health=0")
    for k in logs:
        logs[k].append("online hint: Press R to reload")
        logs[k].append("online friends: player 1 faction=%s mutant=0 allies=2 hostile=%d red=0 playersagainst=0" % (("8000", 2) if fault == "foe" else ("1", 0)))
        if fault != "nofire":
            logs[k].append("online partner weapon event")
    logs["join"].append("online anims: 9000 frames, the host changed 120, set here %d, jumps 3, own ideas %d" % ((900, 700) if fault == "anims" else (118, 0)))
    logs["join"].append("script finished")
    return "\n".join(logs["host"]), "\n".join(logs["join"])


def long_scripts():
    """campaign: the host ends every level after 24 s, its boss dies before, all go through all 19. soak: one level for a long time."""
    walk = lambda t, s: ["%d %d 0 ly %d" % (t, t + 2000, s), "%d %d 0 ly %d" % (t + 3000, t + 5000, -s), "%d %d 0 rt 100" % (t + 6000, t + 7000)]
    out = {"host-campaign": ["1000 1500 0 rx 0", "cmd 1000 medic", "cmd 1500 tough"], "join-campaign": ["1000 1500 0 rx 0", "cmd 1000 medic", "cmd 1500 tough", "quit 900000"],
           "host-soak": ["1000 1500 0 rx 0", "cmd 1000 medic"], "join-soak": ["1000 1500 0 rx 0", "cmd 1000 medic", "quit 900000"]}
    for k in range(19):
        for r, s in (("host", 100), ("join", -100)):
            out[r + "-campaign"] += walk(4000 + 24000 * k, s)
        out["host-campaign"] += ["cmd %d wakeboss" % (3000 + 24000 * k), "cmd %d killboss" % (9000 + 24000 * k)]
        out["join-campaign"] += ["cmd %d press" % (15000 + 24000 * k)]
        if k < 18:
            out["host-campaign"].append("cmd %d endlevel" % (23000 + 24000 * k))
    # boss: everybody stands beside the last levels' boss for a minute, then he dies
    out["host-boss"] = ["1000 1500 0 rx 0", "cmd 1000 medic", "cmd 1500 tough", "cmd 6000 wakeboss", "cmd 20000 wakeboss", "cmd 35000 wakeboss", "cmd 65000 killboss", "quit 95000"]
    for r in ("join", "join2", "join3"):
        out[r + "-boss"] = ["1000 1500 0 rx 0", "cmd 1000 medic", "cmd 1500 tough", "cmd 15000 hit", "cmd 25000 hit", "cmd 45000 hit", "quit 85000"]
    for k in range(20):
        for r, s in (("host", 100), ("join", -100)):
            out[r + "-soak"] += walk(3000 + 25000 * k + (0 if r == "host" else 4000), s if k % 2 else -s)
        out["host-soak"] += ["cmd %d wake" % (12000 + 25000 * k)]
        out["join-soak"] += ["cmd %d killenemy" % (20000 + 25000 * k)]
    # late: PC 3 joins while the others load the next level, PC 4 when they are in it
    still = sum((walk(25000 + 12000 * k, 100 if k % 2 else -100) for k in range(18)), [])
    out["host-late"] = ["1000 1500 0 rx 0", "cmd 1000 medic", "cmd 15000 endlevel", "cmd 70000 breakthing", "quit 400000"] + still
    out["join-late"] = ["1000 1500 0 rx 0", "cmd 1000 medic", "cmd 60000 killenemy", "cmd 80000 breakthing", "quit 240000"] + still
    for r in ("join2-late", "join3-late"):
        out[r] = ["1000 1500 0 rx 0", "cmd 1000 medic", "5000 8000 0 ly 100", "9000 12000 0 ly -100", "13000 14000 0 rt 100", "25000 28000 0 ly 100", "cmd 30000 killenemy",
                  "38000 41000 0 lx 100", "quit 55000"]
    # monkey: everybody presses everything at random (not the pause menu), always the same way; nothing may crash
    for n, r in enumerate(("host", "join", "join2", "join3")):
        rnd, mine = random.Random(51 + n), ["cmd 1000 medic"]
        for c, every, hold in (("ly", 2500, 2200), ("lx", 4000, 1500), ("rx", 3000, 900), ("ry", 5000, 500), ("rt", 4000, 1200), ("lt", 9000, 400), ("a", 6000, 300),
                               ("b", 9000, 300), ("x", 4500, 700), ("y", 7000, 300), ("rs", 8000, 300), ("ls", 9000, 300), ("lb", 11000, 300), ("rb", 11000, 300)):
            at = 1500 + rnd.randrange(every)
            while at < 290000:
                mine.append("%d %d 0 %s %d" % (at, at + rnd.randrange(hold // 3, hold), c, rnd.choice((-100, -60, 60, 100)) if c[0] in "lr" and c[1:] in "xy" else 100))
                at += hold + rnd.randrange(every)
        mine += ["cmd %d %s" % (20000 + 30000 * k, "wake" if r == "host" else "killenemy") for k in range(9)]
        out[r + "-monkey"] = mine + ["quit %d" % (400000 if r == "host" else 300000)]
    # long: 30 minutes of walking, fighting and a new level every 4 minutes, on a person's PC.  The PC's own time limit ends it.
    for n, r in enumerate(("host", "join", "join2", "join3")):
        rnd, mine = random.Random(510 + n), ["cmd 1000 medic", "cmd 1500 tough"]
        for at in range(3000 + 700 * n, 1800000, 15000):
            way = rnd.choice((100, 100, -100))
            mine += ["%d %d 0 ly %d" % (at, at + 4000, way), "%d %d 0 rx %d" % (at + 4000, at + 4000 + rnd.randrange(300, 1200), rnd.choice((-60, 60))),
                     "%d %d 0 lx %d" % (at + 6000, at + 8000, rnd.choice((-100, 100))), "%d %d 0 rt 100" % (at + 9000, at + 11000)]
            if (at // 15000) % 3 == n % 3:
                mine.append("cmd %d %s" % (at + 12000, "wake" if r == "host" else "killenemy"))
        if r == "host":
            mine += ["cmd %d endlevel" % (240000 * k) for k in range(1, 8)]
        out[r + "-long"] = mine + ["quit 1800000"]
    out["host-campaign"].append("quit 470000")
    out["host-soak"].append("quit 505000")
    return out


SCRIPTS.update(long_scripts())


def score_campaign(host_text, client_text, *more):
    res = []
    levels = [re.findall(r"campaign BeginGame done: players=\d+ level=(\d+)", host_text)]
    for text in (client_text,) + more:
        levels.append(re.findall(r"online: client level begins, level=(\d+)", text))
    res.append(("the host goes through the whole campaign", len(set(levels[0])) == 19, "%d levels: %s" % (len(set(levels[0])), " ".join(levels[0]))))
    story = score_story((host_text, client_text) + more)
    if story:
        res.append(story)
    same = score_same((host_text, client_text) + more)
    if same:
        res.append(same)
    for k, mine in enumerate(levels[1:]):
        res.append(("client %d follows through every level" % (k + 1), mine == levels[0], "%d levels: %s" % (len(set(mine)), " ".join(mine))))
    for k, text in enumerate((client_text,) + more):
        begins = [m.start() for m in re.finditer(r"online: client level begins", text)] + [len(text)]
        bad = [levels[k + 1][i] for i in range(len(begins) - 1) if "in step with the host" not in text[begins[i]:begins[i + 1]]]
        res.append(("client %d gets the world in every level" % (k + 1), not bad, "not in: %s" % (" ".join(bad) or "none")))
        res.append(("client %d: one login, never back in the menus" % (k + 1), text.count("SM_ONLINE_LOGIN -> SM_START_GAME") == 1, ""))
    used = sum(int(x) for x in re.findall(r"online qa press: .*, (\d+) used", client_text))
    took = len(re.findall(r"online world: a partner used .* starts", host_text))
    runs = len(re.findall(r"online world: partner's script \S+ runs", host_text))
    res.append(("consoles and lifts answer to the joining player", used > 0 and took >= 0.85 * used and runs > 0,       # the level may end in the same frame
                "%d used, the host started %d, %d ran; per level %s" % (used, took, runs, re.findall(r"online qa press: (\d+) consoles, (\d+) with.*?(\d+) used", client_text))))
    died = len(re.findall(r"online qa killboss: \S+ active", host_text))
    res.append(("bosses die for everybody", died > 0, "%d killed, %s" % (died, re.findall(r"online qa killboss: \S+ .*", host_text)[:4])))
    broken = [k for k, text in enumerate((host_text, client_text) + more) if "online: broken packet" in text]
    res.append(("every packet is understood", not broken, str(broken)))
    res.append(("the host's script finished", ("script finished" in host_text or "movie begins: CinemaOutro" in host_text), ""))
    return res


def score_boss(host_text, *more):
    res = [("the boss is there and dies on the host", "online qa killboss: " in host_text and re.search(r"killboss: \S+ active", host_text) is not None,
            str(re.findall(r"online qa killboss: .*", host_text)[:1]))]
    for k, text in enumerate(more):
        events = re.findall(r"online world: boss event (\w+) left to the host \(canister (-?\d+)\)", text)
        res.append(("client %d sees him die and plays on" % (k + 1), "dies here" in text and "script finished" not in text[:200],
                    "deaths %d, events that wrote over his data before: %s, hits %d" % (text.count("dies here"), events[:6], text.count("online qa hit: on"))))
        res.append(("client %d stays to the end" % (k + 1), "SM_ONLINE_LOGIN -> SM_START_GAME" in text and "online: broken packet" not in text, ""))
    return res


def score_monkey(host_text, client_text, *more):
    """Everybody pressed everything.  Nobody may be thrown out, and the worlds still agree."""
    res, h = [], parse(host_text)
    add = lambda n, ok, note: res.append((n, bool(ok), note))
    for k, text in enumerate((client_text,) + more):
        c = parse(text)
        slot = next((s["me"] for s in c if s["me"] > 0), 1)
        hv = [dict(s, other=slot, odead=s["all"][slot][1], opos=s["all"][slot][0]) for s in h if slot in s["all"]]
        for name, owner, viewer in (("host sees client %d move" % (k + 1), c, hv), ("client %d sees the host move" % (k + 1), h, c)):
            r = seen(owner, viewer)
            add(name, r and r["own"] > 100 and r["view"] > 0.5 * r["own"] and r["median"] < 150, str(r))
        add("client %d: one login, never back in the menus" % (k + 1), text.count("SM_ONLINE_LOGIN -> SM_START_GAME") == 1, "")
        score_world(host_text, text, lambda n, ok, note: add("client %d: %s" % (k + 1, n), ok or note == "no enemy to kill", note))
        late = h and c and c[-1]["t"] > h[-1]["t"]             # a slow PC: the host's script was over first
        add("client %d: script finished" % (k + 1), "script finished" in text or (late and "script finished" in host_text), "after the host's" if late else "")
    return res


def score_late(host_text, client_text):
    """He joined a game that was already in its second level, or just loading it."""
    res = []
    add = lambda n, ok, note: res.append((n, bool(ok), note))
    at = [m for m in re.finditer(r"campaign BeginGame done: players=\d+ level=(\d+)", host_text) if m.start() > host_text.find("online qa endlevel:")]
    mine = re.findall(r"online: client level begins, level=(\d+)", client_text)
    add("lands in the level the others are in", at and mine[:1] == [at[0].group(1)], "%s, host in %s" % (" ".join(mine) or "never in", at[0].group(1) if at else "none"))
    if not at or not mine:
        return res
    ht = host_text[at[0].start():]
    h, c = parse(ht), parse(client_text)
    slot = next((s["me"] for s in c if s["me"] > 0), 1)
    hv = [dict(s, other=slot, odead=s["all"][slot][1], opos=s["all"][slot][0]) for s in h if slot in s["all"]]
    for name, owner, viewer in (("host sees him move", c, hv), ("he sees the host move", h, c)):
        r = seen(owner, viewer)
        add(name, r and r["own"] > 100 and r["view"] > 0.5 * r["own"] and r["median"] < 100, str(r))
    add("he sees everybody", max((len(s["all"]) for s in c), default=0) >= 3, "%d players" % max((len(s["all"]) for s in c), default=0))
    score_world(ht, client_text, add)
    add("his script finished", "script finished" in client_text, "")
    return res


def score_soak(host_text, client_text, *more):
    """After a long time everything still has to work: only the last part counts."""
    h, res = parse(host_text), []

    def part(text, a, b):
        ms = [m for m in PROBE.finditer(text) if a <= int(m.group(1)) <= b]
        return text[ms[0].start():ms[-1].end()] if ms else ""

    add = lambda n, ok, note: res.append((n, bool(ok), note))
    for k, text in enumerate((client_text,) + more):
        # the last minutes in which this client's script (475 s) was still walking; the clocks of the PCs differ
        ts = [int(t) for q, t in re.findall(r" qt=(\d+) online probe t=(\d+)", text) if 300000 < int(q) < 490000] or [0]
        ht, ct = part(host_text, ts[0], ts[-1]), part(text, ts[0], ts[-1]) + "\nin step with the host"
        c, hv = parse(ct), parse(ht)
        slot = next((s["me"] for s in c if s["me"] > 0), 1)
        hv = [dict(s, other=slot, odead=s["all"][slot][1], opos=s["all"][slot][0]) for s in hv if slot in s["all"]]
        for name, owner, viewer in (("host still sees client %d move" % (k + 1), c, hv), ("client %d still sees the host move" % (k + 1), parse(ht), c)):
            r = seen(owner, viewer)
            add(name, r and r["own"] > 100 and r["view"] > 0.5 * r["own"] and r["median"] < 100, str(r))
        add("client %d is still connected" % (k + 1), text.count("SM_ONLINE_LOGIN -> SM_START_GAME") == 1, "")
        score_world(ht, ct, lambda n, ok, note: add("client %d: %s" % (k + 1, n), ok or note == "no enemy to kill", note))
    add("the host's script finished", "script finished" in host_text, "%d s played" % ((h[-1]["t"] - h[0]["t"]) // 1000 if h else 0))
    return res


def splitscreen(n):
    """What players 2 to n of one PC do, on their own controllers."""
    out = []
    for k in range(1, n):
        t = 8000 + 5000 * k
        out += ["%d %d %d lx %d" % (t, t + 2000, k, 100 if k % 2 else -100), "%d %d %d lx %d" % (t + 2200, t + 4200, k, -100 if k % 2 else 100),
                "%d %d %d rt 100" % (t + 4300, t + 4900, k), "%d %d %d ly 100" % (50000 + 1000 * k, 52000 + 1000 * k, k)]
    return out


def main(a):
    if a[:1] == ["gen"] and a[1].split("-")[-1] in ("npc", "team"):
        role, kind = a[1].split("-")
        n = int(a[3]) if len(a) > 3 else 1
        mine = watch_scripts(n)[role if role == "host" else "join"] if kind == "npc" else team_script(role, n)
        with open(a[2], "w") as f:
            f.write("\n".join(mine) + "\n")
        return 0
    if a[:1] == ["watch"]:          # watch <log of the host> <log of a joining PC>: every animation, compared by the clock
        res, lines = score_watch(*[open(p, errors="replace").read() for p in a[1:3]])
        print("\n".join(lines))
        for name, ok, note in res:
            print("%s %s: %s" % ("PASS" if ok else "FAIL", name, note))
        return 0
    if a[:1] == ["pictures"]:       # pictures <seconds between them> <log of the host> <logs of the others>: what is on them
        texts = [open(p, errors="replace").read() for p in a[2:]]
        print("\n".join(picture_list(texts, ["host", "join", "join2", "join3"], int(a[1]))))
        return 0
    if a[:1] == ["gen"]:
        if a[1] not in SCRIPTS:
            if a[1] not in SCRIPTS and a[1].endswith(("-campaign", "-soak")):
                a[1] = "join-" + a[1].split("-")[1]
            extra = a[1].endswith("-restart")           # nobody may revive the one who bleeds out
            a[1] = a[1] if a[1] in SCRIPTS else a[1].split("-")[0]
            if extra:
                SCRIPTS[a[1]] = [x for x in SCRIPTS[a[1]] if "medic" not in x]
        mine, n = SCRIPTS[a[1]], int(a[3]) if len(a) > 3 else 1
        if a[1].endswith(("-monkey", "-long")):                    # players 2 to 4 of this PC: the same presses, a little later
            more = []
            for k in range(1, n):
                for x in (x.split() for x in mine if x[0].isdigit()):
                    more.append("%d %d %d %s %s" % (int(x[0]) + 1700 * k, int(x[1]) + 1700 * k, k, x[3], x[4]))
        else:
            more = splitscreen(n)
        with open(a[2], "w") as f:
            f.write("\n".join(mine + more) + "\n")
        return 0
    if a[:1] == ["score"]:
        if a[1].startswith("kind="):
            global KIND
            KIND = a.pop(1)[5:]
        if a[1].startswith("players="):
            global PLAYERS
            PLAYERS = int(a.pop(1)[8:])
        return report(score(*[open(p, errors="replace").read() for p in a[1:]]))
    if a[:1] == ["same"]:           # one log of plain splitscreen, or the logs of all PCs
        res = score_same([open(p, errors="replace").read() for p in a[1:]]) or ("the same story for everybody", False, "no story lines")
        print("%s %s: %s" % ("PASS" if res[1] else "FAIL", res[0], res[2].replace("; ", "\n     ")))
        return 0 if res[1] else 1
    if a[:1] == ["forms"]:
        ok, note = score_forms(open(a[1], errors="replace").read(), int(a[2]))
        print("%s everybody turns into the mutant in One of Them (player:mutant:body:abilities): %s" % ("PASS" if ok else "FAIL", note))
        print("RESULT: %s" % ("PASS" if ok else "FAIL"))
        return 0 if ok else 1
    if a[:1] == ["selftest"]:
        good = all(r[1] for r in score(*simulate()))
        bad = [f for f in ("frozen", "norespawn", "nofire", "enemyfar", "nokill", "ghosts", "noevents", "nobreak", "foe", "anims") if all(r[1] for r in score(*simulate(f)))]
        # the same-story check: a good pair, and one fault of each kind
        line = "x story t=%d level=1060 player=%d up=1 cinema=0 seat=0 mutant=%d body=2 can=1 tutorial=1 arms=%s items=0 maxhp=100 maxmut=100 jump=1 hidearms=0 holster=0 candie=1 held=12"
        view = "x story seen t=%d level=1060 player=%d mutant=%d body=2 held=12"
        def pair(mutant=1, arms="801", sees=1, text=True):
            pcs = ["\n".join(x for t in range(40) for x in (line % (t, p, mutant if p else 1, arms if p else "801"), view % (t, 1 - p, sees if p else mutant)) +
                             (("x hud text player %d: \x18 OBJECTIVE: Go" % p,) if t == 10 and (text or not p) else ())) for p in (0, 1)]
            return score_same(pcs)[1]
        bad += [n for n, r in (("same-good", not pair()), ("same-mutant", pair(mutant=0)), ("same-arms", pair(arms="1")), ("same-seen", pair(sees=0)), ("same-text", pair(text=False))) if r]
        print("selftest: good run %s, faults missed: %s" % (good, bad or "none"))
        return 0 if good and not bad else 1
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
