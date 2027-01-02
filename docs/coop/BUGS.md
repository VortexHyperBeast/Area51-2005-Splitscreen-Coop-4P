# Bug list, in rounds
Owner's way of working (2027-01-02): test everything first, collect all bugs here, fix them all in one build, test the fixes, next round. No build for a single bug. Details of causes: ONLINE-LOG.md.

States: open, built (fix in the code, not seen working in the game), fixed (seen working: cloud or PC), known (left as it is).

## Round 1 (live test of v0.95.69, cloud runs 171 and 173)
1. Joining player can't write in the lobby: fixed (cloud).
2. Random animations of characters on the joining PC: fixed (cloud, own ideas 0), see 7.
3. Black screen after everybody skipped a big movie: fixed (cloud).
4. Vote to skip only for the big movies: fixed (cloud). The original can't skip the small scenes either.
5. Players stand in front of the camera in small cutscenes: fixed (cloud). Its first version let players face backwards after the opening scene (run 173), built.
6. Small cutscenes wrong on the joining PC: built.
7. Enemies and soldiers play wrong animations on the joining PC: cause proven in run 173. Cover, scripts and scenes bring their own set of animations, the host sent only the number in it, so "take cover" became "hit in the face". Built.
8. Joining PC slows down now and then, never with its menu open: cause unknown. Joining PC does less work per frame, `a51_frames.log` names the slow part. In the cloud its game logic costs less than the host's, so look at the graphics side.
9. Host crashes at a level change: fixed (cloud 175, whole campaign).
10. A PC that builds shaders for long at the end of a level is thrown out after 5 s: fixed (45 s, cloud 175).
11. Joining PC crashed when a boss died, empty grey world: likely causes fixed in v0.95.62, no crash file.
12. Lobby: a chat line once went out in two halves (run 171): test fault, the bot's own A button sent it half typed.
13. Scanning another PC's player hit the wrong one twice in run 173 (fight going on): open, look again. Run 177 and PC 3+1: the blue box missing was test timing (the partner had just been moved); the test now aims twice.

## Round 2 (collecting)
1. Animations jump when the joining PC is 9 or more frames off: built (catches up smoothly).
2. To do with the next workflow change (never while a run goes): `Online-Test.ps1` takes `-Tests`, no longer `-Players`; keep the test build's .pdb in the online-test draft.
3. Cause of the remaining wrong animations (about 1 in 10, in 1050 most of a grunt's): a character's own set of animations changes on the host (he throws his weapon away, a script), the joining PC kept the old one and played the same number of another set. Built: the host tells it, and names the set while an animation is new. Run 177: that works (1050 passes). Second cause: the host sent the number of the animation asked for next with the name of the one still playing (8 to 25% wrong). Built.
4. PCs don't begin a level together: the host waited, but PCs that were ready already played (owner and PC test, v0.95.69: two in the level, one not). Built: everybody stands still until all are in (90 s at most), "Waiting for players (2 of 4 ready)".
5. First movie only on the host, joiners after it (v0.95.69): fixed in round 1 (cloud 171, 2 PCs). To test with 3 and 4. New test: all PCs begin it, each level and each scene at the same time by the clock.
6. Online problems can't be seen in the play build's logs: built, `a51_online.log` (joins, lobby, waiting, movies, scenes, places of players every 5 s, packets and longest gap; no names or addresses).
7. At a level's start a PC saw no other player nearby, others did (PC test, v0.95.69): open, compare the places in the new log.
8. 100 ms, run 175: not downed: test fault, the host was down at the same moment.
9. Controls page on the host: once no question "save?", once stuck on the gamepad page (run 177, 2+2 never began): test fault, the bot's own A button. Fixed in the test.
10. Host with 2 or 3 splitscreen players drops to 44 to 78 fps, step "submit" 20 to 28 ms (PC test, v0.95.80, four copies on one PC): open, maybe only the shared PC.
11. Host's test script never ended on the PC: test fault (it waits 300 s for a copy to come back); the script now closes it. New test kind `pictures`: all copies show the host's view at the same moment, places and animations of everybody near in the log.
12. A joining PC (PC test, 162 fps) had one frame with 42.7 ms in "objects" 30 s after the start, while enemies appeared: open. `a51_frames.log` now names the slowest kind of object, what was created (how many enemies) and what was loaded from disk. New test kind `long` (30 minutes, a new level every 4) for the PC.

## Round 3 (collecting; run 180 = v0.95.85, PC tests of v0.95.80)
1. Round 2's animation fix works: in 2, 2+2, 2+1+1, 4 PCs and 1050 the joining PC plays 0 to 1% other animations than the host (was 8 to 25%). What was left in the count was each character's first idle before the host's first word (scorer fixed); on a line with 100 ms and more, short ones are missed.
2. A joining PC whose first picture takes longer than 40 s (shaders; cloud, 3 copies) was thrown out by the host and played on alone for minutes without knowing: built (85 s while he loads; the host tells a PC it has given up, which then joins again at once).
3. Joining PC: 44 to 87 ms spike about 33 s in, every time, when enemies appear (PC test): open, wait for the new `a51_frames.log` lines of v0.95.85.
4. Host with splitscreen players slower than expected (PC test: 80 slow seconds with 2, 145 with 3): cloud, per frame: collision 10 ms online and in plain splitscreen, characters 4.5 against 2.4 ms, drawing the same. So hosting costs a little more than splitscreen, not a lot. To measure on the PC: plain splitscreen with 2 and 3 players as comparison.
5. Scanning across PCs failed in 2 of 5 equal runs, "Escape closes only the bar" once (PC test): probably the test's timing (aims twice now), look again with v0.95.85.
6. ENG_01_Blue_Datapad.string can't be loaded: also in plain single player, so not ours; whether the original data lacks it is not checked.
   Run 186 (v0.95.91), seen working in the cloud: 2 (run 184 and 186: nobody thrown out), 6 (six ways of leaving while somebody is down, no crash, no hang), 7 (drawing on 1020 was 38 against 5 ms, now 4.7 and 4.7; 1060 and 1090 equal too; the room is corrected about a second into the level on 12 of 19), 8 (no HUD file read during play).
6. Host "crashed" after the partners had left (PC test): the test script closed its window; the game then called exit() in the middle of a picture, also for a player who uses X or Alt+F4, and lost saves still waiting. Built: the picture is finished first, saves are written, the partners are told. New tests `-leave` (window closed) and `-drop` (killed) while somebody is down, both directions.
7. Joining PC at 23 to 40 fps on 1020, 1030, 1060, 1090 (host 165): the cloud shows it too (drawing 38 against 5 ms at the same place). His player had no room, so nothing behind walls was hidden; the check for wrong rooms took "no room" for right. Built; the log's `view` lines now name the room and the scorer checks it.
8. HUD and voice files loaded in the middle of the action (1 to 9 ms in all, not seconds): built, loaded with the level.

## Round 4 (collecting)
1. Joining PC: one frame of 108 ms when 21 characters appear at once (PC test, v0.95.85, level 1000): built after build 186, the host's news is spread over several frames, and `a51_frames.log` names the slowest event or script action (`step=`).
2. HUD files took 1.1 s to read from that PC's disk in the middle of the fight (round 3, 8 said ms for the cloud only): loaded with the level since build 186; check that `loaded=` names no HUD file during play.
3. A joining PC began the level 4.6 s after the others (run 184, online3-lobby): it said "ready" before its first picture, which took that long. Built: it says so after three pictures.
4. Closing the window by the normal way out (menu, script's end) did not tell the partners, they noticed after 3 s of silence (run 186, `-leave`): built, they are told at once.
5. Run 186 test faults, corrected: splitscreen's scorer did not know the new `room=`; `-leave` closed the partner's window before the host was down; lobby chat in `-skip` is not asked for twice; the PC script on the cloud's slow Windows gets 12 minutes per level start.
6. Hints: raw "{Input:PARASITE}" on the host, no hint at all on the joining PC (PC test, v0.95.85; Vortex saw RELOAD). Cause: the tag was looked for in the message's frame ("<1>"), not in the level's text put into it; and the level's texts are addressed to player 1, who isn't on the joining PC. Built: both, for every tag and everywhere a text is drawn online; the test checks each tag of all texts against the key and button names (`online tag unknown`) and a hint on every PC (`hud text`).
7. Long 1+2: joining PC one level behind at the end of the time. Not a fault by the code: the host's level stands still until all are in it (at most 90 s), so he can't begin the next one while somebody still loads the last. Compare `online: the host begins` if it is seen again.
8. Host's frame dips with 2 or 3 players on his PC: not the missing room (in run 186 the host's views had a room in every line). Open: needs the same level on that PC without the other copies running, to tell the game from four copies on one graphics card.
9. "both scripts finished: host False" was the test: the PC script closes the host's window after the others. Counts now as finished when the host went on for 8 s after them.
10. Picture pair on 1070, the joiner's eyes a little lower: the log line `picture` now has the eyes' height and crouching, to tell.
11. A closed window was not announced (PC test, v0.95.91; 3 s until "nothing heard", 40 s until dropped). Cause: the input code notices the closing first and the game ends through `DoShutdown`, not through the function of round 3. Built: goodbye right when the game ends, before the level is taken down, and again in `network_mgr::Kill`. The 40 s stay for a PC that says nothing (crash, cable): a pause of 20 s must be survived.
12. "Not in the same level" in the long test was the test: `a51_frames.log` has lines only for slow moments, one a minute else. The PC script reads the level from `a51_online.log`, and the last level may still be loading when the time is over. The frames log now starts each level with a line.
13. Cloud runs 189 (combined) and 190 (1+2 in every kind), none crashed. Real: "nothing heard from player 1" 3 s after he had left properly (built: no notice for who is gone; the goodbye itself now arrives, 0.7 s in run 190); PC 3 began 5.1 s late (built: it counted the game's pictures, not the level's: the level's first one is the slow one). Test faults, corrected: 3+1 blue box and chat (the host's slow PC did both after the others had finished, so nothing was missing), soak (slower guest back in the lobby after the host's end), rejoin with two players per PC, looks (host stood still by then). Combined: only the HD mutant body (`coop-hd`), HD thread.
14. PC script: one copy alone waited in the lobby for ever. It starts at once now (a host with 1 to 4 players online, nobody joined). Plain splitscreen of 2 and 3 players on that PC: 164 fps, so drawing several views is not what made the host slow.
15. CRASH (PC test, v0.95.91, in all 8 default tests): the host's window closed in the middle of a level. Cause, from the stack: the closing was noticed while a picture began, and `exit()` then ran the destructors of all global things with the level still loaded; `playsurface_mgr` took its instances off a renderer that was already gone. It depends on the moment, not on host or joiner, and offline too. Built: after saving and the goodbye the process ends at once (`_Exit`), no destructors. Test: `closeframe` closes the host that way in `-leave`, with nobody left (`online2-leave`) and with player 3 still in (`online3-leave`).
16. Run 191 (all fixes up to 14): goodbye heard at once, whole campaign passed, the hints show the joining player's own button. New: a console without a text showed "<:>" on the joining PC, and a text the game lacks "<ENG_02_Black_Datapad:>" (built: nothing is shown). The list of things per level (`online kinds`) has no alien platforms, nothing left that only the host knows.
17. Run 192: the host closed in the middle of a level, in the picture's moment, with nobody left and with player 3 still in: no crash (15 confirmed). `online3-lobby` failed before the level: the test's own blind A button closed both chat bars before their first letter (test fault, corrected).
18. PC list of v0.95.91 complete: long 1+2 on 1010-1130 without a crash or a stuck copy, 1130 to the lobby. Online with one copy is slower than plain splitscreen on 1040 (avg 142 against 164 fps, slow seconds all "submit" = the graphics card's part). Nothing in the code draws more on the host, so first the same walk, window and settings for both: `3@1040` against `3@1040:plain` with `-ShotEvery 0` (new in Online-Test.ps1). CLOSED: with equal conditions online is not slower (3 players on 1040: avg 128, min 74; plain avg 93, min 61 over a longer, busier run). The frames log says the picture's size.
19. Online-Test.ps1 failed at its scoring with one copy alone: nothing to compare there, corrected.

## Round 5 (open)
Round 4 is build 193 = v0.95.98 (online, voice, HD), packages in project files `test-builds/`, PC test running.
1. Run 193: on a slow host (3 pictures a second in the cloud) hits, steps and voice of joining PCs arrived 15 to 25 s late: the game read at most 21 packets per picture, and three PCs with voice send more. Now it reads for up to 10 ms (max 1000). Seen working in the cloud (run 194: lag100 passes, hits arrive within half a second). At 60 pictures a second it could not happen, only after long stops.
2. Scan of a player at 1 m sometimes hits nothing (test, several modes). Test fault: nothing is in the way, he looked where he had looked a picture ago. Corrected.
3. The test hint was not shown on the host in `online3-lobby` and once on the cloud Windows PC. Test fault: sent while the level still waited for the other PCs, when nobody has a HUD. Corrected.
4. `online3-rejoin` is no valid test (the script waits for the third PC, which starts last); use `online2-rejoin` and `online2-rejoin-1+2`.
5. Known: the HD mutant body fails in `coop-hd` (HD work is paused).
