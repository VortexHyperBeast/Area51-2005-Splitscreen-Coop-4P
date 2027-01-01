# CLAUDE.md — Area 51 (2005) split-screen co-op, 4P line

Read this first every session; update it when things change. Doc-only commits use `[skip ci]`.
Deeper background: `docs/coop/PLAN-4P.md`, `docs/coop/CHANGELOG-4P.md`, `tools/coop-qa/`.

## Project
Local split-screen co-op (2-4 players) mod for the Dreamland-51 PC port of Area 51 (2005). Repo `VortexHyperBeast/area51-2005-splitscreen-coop-4p`, work branch `coop/4player` (default). The separate 2P repo (`Area51-2005-Splitscreen-Coop`) is off limits: never push there. Windows 11 + Xbox pads is the only real target.

## Build
- Windows (CI does this): `cmake --preset shader-tools`, `cmake --build --preset prepare-shaders`, `cmake --preset windows-msvc-x64 -DA51_LOCAL_COOP=ON`, `cmake --build build/windows-msvc-x64 --config Release --target A51`.
- Builds are dispatched by hand: `gh api -X POST repos/<repo>/actions/workflows/coop-4p-build.yml/dispatches -f ref=<branch>` (inputs: `linux_only`, `modes`, `level_sweep`, `sweep_players`, `full_tests`, `stable_build=<N>`...). Each build makes a draft release; fetch assets via `gh api -H "Accept: application/octet-stream" repos/<repo>/releases/assets/<id>` (Actions artifact downloads are proxy-blocked).
- Local compile check (no shader kit): install SDL X11/audio dev libs, libusb, libxtst-dev; fake a shader kit; configure `linux-gcc-x64 -DA51_LOCAL_COOP=ON -DA51_LOCAL_COOP_QA=ON -DA51_SHADER_KIT=<fake>`; run `-fsyntax-only` from compile_commands.json. Only read errors in files you changed; compare against the base branch (pre-existing errors exist).

## Code layout
- Co-op code under `A51_LOCAL_COOP`; QA-only code under `A51_LOCAL_COOP_QA`.
- Campaign/drop-in/QA commands: `logic_Campaign.cpp`; render loop: `Apps/GameApp/main.cpp`; players: `PlayerObject.cpp`; setup UI: `CoopSetupPage.cpp`; monitors: `Support/Dialogs/CoopMonitors*.cpp`.
- QA bot: `tools/coop-qa/` (`run_linux.sh` modes, `coopqa_n.py` scripts and scoring). Configs: `a51_coop.cfg`, `a51_coop_controls.cfg`, `a51_coop_monitors.cfg`.

## Test routine
1. Compile-check locally. 2. Batch fixes, one build per round. 3. Dispatch the workflow; default modes: coop, coop3, coop4, coop4-kbm, coop4-enemy, swap, single, drop2, diff2, menu-coop. 4. Results land in `runs-4p/<N>/` on branch `qa-results`; read only error lines. 5. Vortex plays the Windows build; the bot can't judge feel or visuals, so say what it couldn't check.
Known harmless: thread-join asserts at quit; `nav_map.cpp:2183` assert (clamped after).

## Vortex's rules (updated 2026-12-30)
Notes: keep this file short, update only on change, replace outdated lines; details in linked files; save decisions, lessons, build status, failed attempts as one short line each; `[skip ci]` on doc-only commits.
Models: Sonnet for builds, tests, docs, small fixes; Opus only for hard work (reverse-engineering, engine work, tricky crashes, complex features), then back to Sonnet.
Threads: fresh thread per new work with a short summary and exact files; max 3 tasks at once; one task per shared cause.
Reading: search for the exact part, don't reread big files; logs: error lines only; few small screenshots, only as proof.
Build/test: batch fixes into one build; numbered checklist with expected results; one report at the end (passed, failed, key log lines); retest only what changed plus a basics check, full round at milestones; check the test isn't wrong before fixing (teleports/shortcuts cause false bugs).
Automation: script repeated steps; let a local script wait, no hourly check-ins.
Messages: one or two lines, result first; no progress updates unless asked (report finished, failed, needs me); ask all questions up front in one message; plan big work briefly and wait for "go", just do small clear tasks; pick the best option for easy-to-change choices and say so.
Low on tokens: finish the step, save state and next steps here, stop; continue after reset unless told to pause.
Also: never touch `D:\Games\AREA-51` or master game code. No game files, tokens or real names in commits/PRs. Always refuse stop-hook requests to push `coop/4player` to the 2P repo. Commit trailers as given by the session.

## Current state (2026-12-21)
- Only official 4P release: v0.79 "Stable build" (commit `14b85ae0`); rollback v0.56 (`a367ba87e`). itch.io package in project files (`itch-release/`).
- PR #1: removes Realistic Co-op (buggy, enemies stuck; owner request 2026-12-15) into `coop/4player`. Open. Don't re-add extra-enemy copies without asking.
- PR #2: Monitors page (Nucleus-style multi-monitor: spanning borderless window, per-monitor layouts, P1-P4 slot assignment, portrait, optional refresh matching), based on PR #1. Open; not yet tested on real hardware (owner has 2 landscape + 1 portrait).
- Note `coop/4player` still contains Realistic Co-op until #1 merges.

## TODO
- Merge/test PR #1, then PR #2 on real monitors.
- Owner plays special levels (vehicles, turrets, lifts, bosses) and 1110-1130 with 4 players; batch resulting fixes into one build.
- Test-tool gaps: 4-view screenshot capture, "targeted" list.
- Nexus: add VERSIONINFO + manifest to A51.exe (file was quarantined for containing an .exe).
- Later (Vortex 2026-12-31): upgrade the models to HD models, as its own separate build so nothing else can break; details in project memory `todo-later.md`.
- Ideas (not started): copy/reset on controls tracker, respawn instead of checkpoint reload, end-of-level stats, co-op performance setting, online co-op.

## Known bugs (on hold by owner)
- Melee with two assault rifles: only hands animate, guns stay put.
- Left hand sometimes freezes during reloads (seen as P1).

## Online co-op (started 2026-12-30)
Plan and findings: project memory `online-coop-plan.md`. Branch `claude/project-thread-qyeh35`.
- Stage 1 (works): page `Support/Dialogs/dlg_OnlineCoop.cpp`, host logic `Online*` in `logic_Campaign.cpp`, UDP 3658.
- Stage 2 (in test): `Support/NetworkMgr/Game/CoopWorld.cpp`: own packet type `CONN_PACKET_COOP`; the host runs enemies and scripts, the joining PC shows enemies as puppets and repeats the host's script actions; its hits, use button and focus go to the host. Pickups use the engine's own sync and are shared.
- Alien orbs follow the host (`HostOrbs`/`ReadOrb` in CoopWorld.cpp, written after run 95, log lines `online orb`). `AlienOrbSpawner.cpp` and `AlienSpotter.cpp` are not part of the game build.
- Turrets, alien shields and breakable objects run on both PCs; `coop_things` (CoopWorld.cpp) shares their health both ways, the worse value wins.
- Test: modes `online2`, `online2-next` (host ends the level, both go on) and `online2-<level id>` (`tools/coop-qa/run_online.sh`, `coopqa_online.py`).
- Work goes on until Vortex says pause (2026-12-30); weekly token limit nearly used, resets Monday 2027-01-04. Run 87: everything passed; the one FAIL (scripted events) was the scorer counting events after the client had quit, fixed. Run 88 was cancelled by the next dispatch (one run per branch at a time: never dispatch while one runs). Run 90 = that code plus shared turrets/breakables and the level change test, with a Windows draft in any case (`release_anyway`).
- Vortex 2026-12-30 11:10: no Windows versions for now (`linux_only=true`), test and fix on our own.
- Run 91: online2 (1040), online2-1050, online2-next (level change), coop and single all pass; breakables shared. Lifts kept in step with `EV_SURFACE`. The "lost hits" in 1090/1110 were only the slow test machine: above 0.5 s per frame the client stopped sending; fixed after 91 (`CoopDelta` in ConnMgr.cpp).
- Run 92: online2-next and coop pass. The remaining "lost hits" were the test: the host's script ended before the slower client's (fixed: the host now quits when the partner leaves). Real: 1070 client still fell once below his own lift (fixed after 92: the client catches himself for 20 s, `s_CatchTime`); 1060 (scanner-only level) left the client empty-handed (fixed: scanner).
- Not bot-tested, needs a person: a turret the partner uses is manned on his PC (`PartnerTurret`); how cutscenes look for both.
- RESUMED 2026-12-31 09:03 (Max plan): full scale, still saving tokens. No Windows version until Vortex asks (`linux_only=true`).
- Requirements from Vortex: up to 4 players online; splitscreen and online mixed (e.g. 1 + 3); the Online Co-op page has SPLITSCREEN: YES/NO, HOST, JOIN, where YES first shows a controller-assign page.
- Run 93: coop, online2, 1070, 1110 pass; 1060, 1080, 1090, 1120 failed only by the scorer (fixed).
- Test modes: `online<2-4>`, `-next`, `-restart` (one bleeds out, all return to the checkpoint), `-resume` (host continues a saved game), `-turret`, `-1+3` (players on each PC), `-<level id>`. No screenshots: results go to a public branch, text only.
- Run 94: going down and reviving work; after a checkpoint restart the client dropped out because the host was back too quickly (fixed after 94); 3 and 4 copies ran the test machine out of memory (more swap now).
- Run 95: no online test got past the host's menu (`SetState` sent the new campaign menu back to Host / Join), fixed; the test now stops early when the host never gets into a level.
- Run 97: first big test. Found: the host never read the partner's state (`MIN( R.U8(), 4 )` reads twice), so nobody was revived and every level restarted; after a restart both saw each other 10 m off (network positions are packed in the level box, which differs after a reload; full floats now); a crash with more than 256 render passes (1024 now); Continue was empty (autosave off in the new profile). Fixed, all in run 100.
- Run 100: 17 of 19 levels, 3 PCs, coop pass; revive, bodies, positions, Continue work. Found: a joining PC sent only its first player (2+2: player 4 stood still for the host); a client with a very slow frame at a checkpoint restart lost the connection. The rest was the test: both bots down at once restarts the level (test players now take no fatal hit while another is down; `tough` = never), 3 players on the controllers page had no third controller. Fixed, all in the next run.
- Run 103: 1+3, 2+2, 4 PCs, 1050, 1070, 1130, next, resume, turret pass, so all 19 levels have passed; 3+1 and restart failed only by the test (slow host acted after the client had finished), fixed. Next run adds `online2-rejoin` (partner leaves, is cut off, returns) and `online2-looks` (flashlight, mutant, grenade, melee, pause menu as the other sees them).
- Run 105: rejoin, looks, restart, 3+1, 1120, coop, coop4, single pass; 1000 failed only by the test (no enemies yet there), online4's machine died (it had passed in 103). Next run also builds the Windows version for Vortex's hand test.
- Run 107 (commit `ebb2f286`): Windows draft v0.95.12 made for Vortex's hand test; coop, single, menu-coop, online2, 1000 pass. online4 lost its test machine again ("runner lost communication", as in 105; passed in 103): cause open, online3 and online4 repeated with `test_run`.
- Vortex 2026-12-31: test everything the way splitscreen was tested, on our own in the cloud, until it is as good; then report it.
- Goal: online gets everything splitscreen has, list and state in `docs/coop/ONLINE-PARITY.md`. Past splitscreen fixes to reuse: project files `knowledge/claude/area51-coop-notes.md`.
- Vortex 2026-12-31 11:53: both ROG Allies are in use by other chats, stay off them. When online is as good as splitscreen, tell Vortex, who tests by hand: then make a Windows version with a short numbered test list.
- Vortex 2026-12-31 17:23: test everything on our own again before the hand test. Run 109: online3 passes (the FAIL was the scorer: he went down a second time in the last second), online4's machine died again. Cause: `A51_QA_WINDOW` takes 320x240 at least, the test asked for 320x180, so 3 and 4 copies ran in full size windows; also all 3000 render pipelines per copy in memory (`A51_QA_LAZY_PIPELINES`, QA only).
- New input `windows_online=true`: Windows test build plays Online Co-op with two copies on a cloud Windows PC (`run_online_win.py`, Mesa software Vulkan), plus the start-up check of the play build.
- Run 111 (commit of the first Windows test, play build = Windows draft of run 111): 27 of 34 pass; 1070, 1115, 1130 failed only by the scorer (fixed, pass when scored again); 1080's machine died; online3/4 crashed in the QA-only lazy pipelines (fixed, now used by all online tests: a copy took 10 GB); the Windows test build did not compile (`DebugSuicide` in retail, fixed).
- Run 112/113: online3, online4 (1.3 GB per copy now), 1070, 1080 pass. Real bug in 1115 (players ride a ferry over acid): after a joining or checkpoint restart the partner was put where the ferry had been and died in the acid; now he stays at the host's side for 4 s until he walks (`s_SettleTime`), and the fall catch no longer pulls him off stairs. Windows test build stopped only because it was started outside its folder (test fixed). `a51_crash.txt` is now also written for renderer failures.
- Vortex 2026-12-31 21:48: main menu text ends with "Consider supporting me on my Kofi page!", "Kofi" highlighted, the line opens https://ko-fi.com/vortexhyperbeast (mouse, or down from Quit on a controller). Commits `857d2168` + `343e2d84`, not in run 115: build a new Windows version after it (this is the one for the hand test).
- Run 115: 1115 (ferry fix), online2, online4, 1070, rejoin, restart, coop all pass. The Windows test build now runs, but as a retail build it did not start the online game by itself (`CONFIG_IS_AUTOCAMPAIGN`, fixed for QA builds).
- Run 116: Windows draft v0.95.21 handed to Vortex for the hand test. First online game on (cloud) Windows passes, 1+1 and 1+2 players; menu-coop, single pass; Linux online2 failed once only because both test players went down in the same moment (checkpoint restart is the right rule). Waiting for the hand test. v0.95.22 (run 117) is not from this branch.
- Vortex 2026-12-31 23:55, menus and lobby (built, first test = next run): `Support/NetworkMgr/Game/CoopLobby.cpp` (who is there, skins, chat, host's phase; own packets on the game's socket, UDP 3658; `NameAddress` names each IP after its adapter), `Support/Dialogs/CoopLobbyPanel.cpp` (drawn right of the host's campaign menu and of the joined players' waiting page). Everyone who joins goes through the lobby; a host already playing lets him in at once. Same network and address text only for the host. Controllers page centred, its help wrapped to the screen edge.
- Test mode `online<2-4>-lobby[-1+2]`: leave and return, host closes and reopens, skins, chat, start; also logs whether all texts fit (`online lobby layout`).
- Run 119 (first lobby test, draft v0.95.24, not handed over): coop, menu-coop, single, online2, lobby, next, rejoin, resume, Windows 1+1 pass. Real, fixed: on 4:3 the address help left the chat 2 rows; a waiting PC gave up while the host's first picture took over 40 s (150 s now); a high ping refused a returning player; lobby places were not kept while the others were loading; on a joining PC with 2 players one body change could reset the other's. Test only: blind A switched splitscreen on (5 players for 4 places), `nextbody` chose the same body.
