"""Online Co-op test on Windows: 2 copies of the test build on one PC, scored like run_online.sh.
  python run_online_win.py <package-dir> <data-dir> <work-dir> <out-dir> [level id] [players on each PC, e.g. 1+2]
Text results only (public branch)."""
import os, re, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
BOT = os.path.join(HERE, "coopqa_online.py")


def read(p):
    try:
        with open(p, errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def main(a):
    pkg, data, work, out = (os.path.abspath(p) for p in a[:4])
    level = a[4] if len(a) > 4 else "1040"
    local = [int(x) for x in (a[5] if len(a) > 5 else "1+1").split("+")]
    limit = int(os.environ.get("QA_MAX_SECONDS", "2400"))
    os.makedirs(out, exist_ok=True)
    lines = open(os.path.join(out, "run.txt"), "a")

    def say(t):
        print(t, flush=True)
        lines.write(t + "\n")
        lines.flush()

    roles = ["host", "join", "join2", "join3"][:len(local)]
    say("== level %s, players on each PC %s" % (level, local))
    runs = {}
    lobby = len(set(local)) > 1         # with splitscreen: all meet in the lobby first, the other run joins a running game
    for i, role in enumerate(roles):
        inst, run = os.path.join(work, role, "install"), os.path.join(work, role, "run")
        shutil.rmtree(os.path.join(work, role), ignore_errors=True)
        os.makedirs(run)
        shutil.copytree(data, inst, copy_function=os.link)
        for f in ("A51.exe", "Config.ini"):      # never write through a link
            if os.path.exists(os.path.join(inst, f)):
                os.remove(os.path.join(inst, f))
        shutil.copytree(os.path.join(pkg, "SHADERS"), os.path.join(inst, "SHADERS"), dirs_exist_ok=True)
        for f in os.listdir(pkg):
            if os.path.isfile(os.path.join(pkg, f)):
                shutil.copy2(os.path.join(pkg, f), inst)
        with open(os.path.join(inst, "Config.ini"), "w") as f:
            f.write("AutoCampaign=1\n")
        script = os.path.join(work, role, "script.txt")
        subprocess.check_call([sys.executable, "-I", BOT, "gen", role, script, str(local[i])])
        env = dict(os.environ, A51_DATA_ROOT=inst, A51_QA_SCRIPT=script, A51_QA_MAX_SECONDS=str(limit), A51_QA_WINDOW="320x240",
                   SDL_AUDIODRIVER="dummy", SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS="1", A51_QA_LAZY_PIPELINES="1",
                   A51_QA_ONLINE=role.rstrip("23"), A51_QA_ONLINE_PLAYERS=str(sum(local)), A51_QA_ONLINE_ADDR="127.0.0.1",
                   A51_QA_LEVEL_ID=level, A51_QA_ONLINE_LOCAL=str(local[i]), A51_QA_PADS=str(local[i]))
        if lobby:
            env["A51_QA_ONLINE_LOBBY"] = str(sum(local))
        o = open(os.path.join(work, role, "output.txt"), "w")
        p = subprocess.Popen([os.path.join(inst, "A51.exe")], cwd=inst, env=env, stdout=o, stderr=subprocess.STDOUT)
        runs[role] = (p, inst)
        say("%s started" % role)
        if role == "host" and not lobby:
            t = time.time()
            while time.time() - t < 900 and p.poll() is None and "online probe" not in read(os.path.join(inst, "a51_qa_bot.log")):
                time.sleep(5)
            if "online probe" not in read(os.path.join(inst, "a51_qa_bot.log")):
                say("the host never got into a level, exit code %s" % p.poll())
                break
            say("host in the level after %d s" % (time.time() - t))
    t, gone = time.time(), 0
    while len(runs) == len(roles) and any(p.poll() is None for p, _ in runs.values()) and time.time() - t < limit + 120:
        time.sleep(5)
        if any(p.poll() is not None for p, _ in runs.values()):
            gone = gone or time.time()
            if time.time() - gone > 400:
                say("one copy ended, the others did not finish in time")
                break
    crashed = 0
    for role, (p, run) in runs.items():
        if p.poll() is None:
            p.kill()
        say("%s ended: exit code %s after %d s" % (role, p.wait(), time.time() - t))
        tag = "%s-%s-%s" % (level, "".join(map(str, local)), role)
        log = read(os.path.join(run, "a51_qa_bot.log"))
        with open(os.path.join(out, tag + "-bot.log"), "w") as f:
            f.write(log[:2000000])
        with open(os.path.join(out, tag + "-output-tail.txt"), "w") as f:
            f.write("\n".join(read(os.path.join(work, role, "output.txt")).splitlines()[-60:]))
        probe = read(os.path.join(run, "a51_local_coop_probe.log")) or read(os.path.join(work, role, "install", "a51_local_coop_probe.log"))
        with open(os.path.join(out, tag + "-probe-tail.txt"), "w") as f:
            f.write("\n".join(probe.splitlines()[-60:]))
        crash = read(os.path.join(run, "a51_crash.txt")) or read(os.path.join(work, role, "install", "a51_crash.txt"))
        if crash:
            where = sorted(set(re.findall(r"A51\.exe\+(0x[0-9a-f]+)", crash)))
            exe = os.environ.get("QA_SYMBOL_EXE", "")
            tool = r"C:\Program Files\LLVM\bin\llvm-symbolizer.exe"
            if where and os.path.exists(tool) and os.path.exists(exe):
                r = subprocess.run([tool, "--relative-address", "--no-inlines", "-f=linkage", "-e", exe] + where, capture_output=True, text=True)
                names = [b.splitlines()[0] for b in r.stdout.split("\n\n") if b.strip()]
                for w, n in zip(where, names):
                    crash = crash.replace("A51.exe+%s\n" % w, "A51.exe+%s %s\n" % (w, n))
            atquit = "QA bot shutting down" in log
            say("%s crash report%s:\n%s" % (role, " (after the test, at quit)" if atquit else "", "\n".join(crash.splitlines()[:25])))
            crashed += not atquit
    ok = 1
    if len(runs) == len(roles):
        tag = "%s-%s-" % (level, "".join(map(str, local)))
        r = subprocess.run([sys.executable, "-I", BOT, "score", "kind=lag"] + [os.path.join(out, tag + x + "-bot.log") for x in roles], capture_output=True, text=True)
        say(r.stdout.strip())
        ok = r.returncode
    ok = 0 if ok == 0 and not crashed else 1
    say("RESULT: %s" % ("FAIL" if ok else "PASS"))
    return ok


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
