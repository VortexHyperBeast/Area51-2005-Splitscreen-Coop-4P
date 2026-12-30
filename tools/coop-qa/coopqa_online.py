#!/usr/bin/env python3
"""Online Co-op test: input scripts and scoring for two copies of the game on one machine.

  gen <host|join> <file>            the bot's script for that copy
  score <host-log> <client-log>     compares what each copy says about itself with what the other
                                    one sees (both log four times a second, with the same clock)
  selftest
"""
import bisect
import re
import sys

PROBE = re.compile(r"online probe t=(\d+) role=(\w+) me=(-?\d+) dead=(-?\d+) hp=(-?\d+) weapon=(-?\d+) "
                   r"pos=(-?\d+),(-?\d+),(-?\d+) other=(-?\d+) dead=(-?\d+) weapon=(-?\d+) pos=(-?\d+),(-?\d+),(-?\d+)")

SCRIPTS = {
    "host": ["1000 1500 0 rx 0", "8000 11000 0 ly 100", "12000 14000 0 ly -100", "3500 4000 0 rt 100",
             "22000 23000 0 rt 100", "36000 37000 0 rt 100", "46000 47000 0 rt 100", "50000 52000 0 ly 100",
             "60000 61000 0 rt 100", "quit 80000"],
    "join": ["1000 1500 0 rx 0", "14000 17000 0 ly 100", "18000 20000 0 ly -100", "26000 27000 0 rt 100",
             "28000 29000 0 rt 100", "cmd 34000 kill0", "52000 54000 0 ly 100", "quit 70000"],
}


def parse(text):
    out = []
    for m in PROBE.finditer(text):
        v = [m.group(1), *m.groups()[2:]]
        v = [int(x) for x in v]
        out.append({"t": v[0], "me": v[1], "dead": v[2], "hp": v[3], "weapon": v[4], "pos": v[5:8],
                    "other": v[8], "odead": v[9], "oweapon": v[10], "opos": v[11:14]})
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


def score(host_text, client_text):
    h, c = parse(host_text), parse(client_text)
    res = []

    def add(name, ok, note):
        res.append((name, bool(ok), note))

    add("connected", any(s["other"] >= 0 for s in h) and any(s["other"] >= 0 for s in c),
        "found by itself" if "host found by itself" in client_text else
        "by address" if "no host found, connecting" in client_text else "never joined")
    for name, owner, viewer in (("host sees the client move", c, h), ("client sees the host move", h, c)):
        r = seen(owner, viewer)
        if not r:
            add(name, False, "not enough samples of both (%d own, %d seen)" % (len(owner), len(viewer)))
        else:
            add(name, r["own"] > 150 and r["view"] > 0.5 * r["own"] and r["median"] < 100,
                "moved %.0f, seen moving %.0f, median error %.0f, 90%% %.0f (cm, %d samples)" %
                (r["own"], r["view"], r["median"], r["p90"], r["n"]))
    add("host sees the client fire", "online partner weapon event" in host_text,
        "%d weapon events" % host_text.count("online partner weapon event"))
    add("client sees the host fire", "online partner weapon event" in client_text,
        "%d weapon events" % client_text.count("online partner weapon event"))
    k = client_text.find("kill player 0: dying")
    died = [s["t"] for s in parse(client_text[k:]) if s["dead"] == 1] if k >= 0 else []
    if not died:
        add("client dies and comes back", False, "he never died")
    else:
        hs = [s["t"] for s in h if s["odead"] == 1 and s["t"] >= died[0] - 1000]
        back = [s for s in c if s["t"] > died[0] and s["dead"] == 0]
        add("client dies and comes back", hs and back and back[0]["t"] - died[0] < 15000 and
            any(s["weapon"] >= 0 for s in back),
            "seen dead by the host: %s, back after %s s, armed: %s" %
            ("yes" if hs else "no", "%.1f" % ((back[0]["t"] - died[0]) / 1000.0) if back else "-",
             any(s["weapon"] >= 0 for s in back)))
    add("both scripts finished", "script finished" in host_text and "script finished" in client_text,
        "host %s, client %s" % ("script finished" in host_text, "script finished" in client_text))
    joins = client_text.count("SM_ONLINE_LOGIN -> SM_START_GAME")
    add("joined at the first try", joins == 1, "%d logins" % joins)
    return res


def report(res):
    for name, ok, note in res:
        print("%-4s %s: %s" % ("PASS" if ok else "FAIL", name, note))
    ok = all(r[1] for r in res)
    print("ONLINE: %s" % ("PASS" if ok else "FAIL"))
    return 0 if ok else 1


def simulate(fault=None):
    logs = {"host": ["wall=1 qt=1 script finished"], "join": ["wall=1 qt=1 online: host found by itself, joining", "state SM_ONLINE_LOGIN -> SM_START_GAME"]}
    line = "wall=1 qt=1 online probe t=%d role=%s me=%d dead=%d hp=100 weapon=%d pos=%d,0,0 other=%d dead=%d weapon=5 pos=%d,0,0"
    for i in range(300):
        t = i * 250
        hx, cx = min(i, 60) * 10, min(i, 80) * 8 + 200
        dead = int(140 <= i < 160)
        if i == 140:
            logs["join"].append("kill player 0: dying")
        logs["host"].append(line % (t, "host", 0, 0, 5, hx, 1, dead, 200 if fault == "frozen" else cx))
        if not (fault == "norespawn" and i >= 160):
            logs["join"].append(line % (t + 90, "client", 1, dead, 5, cx, 0, 0, hx))
    for k in logs:
        if fault != "nofire":
            logs[k].append("online partner weapon event")
    logs["join"].append("script finished")
    return "\n".join(logs["host"]), "\n".join(logs["join"])


def main(a):
    if a[:1] == ["gen"]:
        with open(a[2], "w") as f:
            f.write("\n".join(SCRIPTS[a[1]]) + "\n")
        return 0
    if a[:1] == ["score"]:
        return report(score(*[open(p, errors="replace").read() for p in a[1:3]]))
    if a[:1] == ["selftest"]:
        good = all(r[1] for r in score(*simulate()))
        bad = [f for f in ("frozen", "norespawn", "nofire") if all(r[1] for r in score(*simulate(f)))]
        print("selftest: good run %s, faults missed: %s" % (good, bad or "none"))
        return 0 if good and not bad else 1
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
