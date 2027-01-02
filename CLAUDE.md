# CLAUDE.md — Area 51 (2005) split-screen co-op, 4P line

Read this first every session; update it when things change. Doc-only commits use `[skip ci]`.
Deeper background: `docs/coop/PLAN-4P.md`, `docs/coop/CHANGELOG-4P.md`, `tools/coop-qa/`.

## Project
Local split-screen co-op (2-4 players) mod for the Dreamland-51 PC port of Area 51 (2005). Repo `VortexHyperBeast/area51-2005-splitscreen-coop-4p`, work branch `coop/4player` (default). The separate 2P repo (`Area51-2005-Splitscreen-Coop`) is off limits: never push there. Windows 11 + Xbox pads is the only real target.

## Build
- Windows (CI does this): `cmake --preset shader-tools`, `cmake --build --preset prepare-shaders`, `cmake --preset windows-msvc-x64 -DA51_LOCAL_COOP=ON`, `cmake --build build/windows-msvc-x64 --config Release --target A51`.
- Builds are dispatched by hand: `gh api -X POST repos/<repo>/actions/workflows/coop-4p-build.yml/dispatches -f ref=<branch>` (inputs: `linux_only`, `modes`, `level_sweep`, `sweep_players`, `full_tests`, `stable_build=<N>`...). Each build makes a draft release with the mod zip and the .pdb only (Vortex 2027-01-01: no Stage1/standalone zip; sessions may not delete release files); fetch assets via `gh api -H "Accept: application/octet-stream" repos/<repo>/releases/assets/<id>` (Actions artifact downloads are proxy-blocked).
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
- PR #1: removes Realistic Co-op (owner request 2026-12-15, again 2027-01-01: no extra enemies) into `coop/4player`. Open; already in the online branch, which also has Boss health and Boss damage on the Difficulty page for every difficulty. Don't re-add extra-enemy copies without asking.
- PR #2: Monitors page (Nucleus-style multi-monitor: spanning borderless window, per-monitor layouts, P1-P4 slot assignment, portrait, optional refresh matching), based on PR #1. Open; not yet tested on real hardware (owner has 2 landscape + 1 portrait).
- Note `coop/4player` still contains Realistic Co-op until #1 merges.

## TODO
- Merge/test PR #1, then PR #2 on real monitors.
- Owner plays special levels (vehicles, turrets, lifts, bosses) and 1110-1130 with 4 players; batch resulting fixes into one build.
- Test-tool gaps: 4-view screenshot capture, "targeted" list.
- Nexus and virus scanners: A51.exe has version info and a manifest from the build after 164 on (`Apps/GameApp/A51.rc`, `A51.manifest`; check both in that build's exe). Signing and reporting false alarms: owner decides.
- Later (Vortex 2026-12-31): upgrade the models to HD models, as its own separate build so nothing else can break; details in project memory `todo-later.md`.
- Later (Vortex 2027-01-01): a custom difficulty (extra enemies and the like), when it can be made to work well.
- Ideas (not started): copy/reset on controls tracker, respawn instead of checkpoint reload, end-of-level stats, co-op performance setting, online co-op.

## Known bugs (on hold by owner)
- Melee with two assault rifles: only hands animate, guns stay put.
- Left hand sometimes freezes during reloads (seen as P1).

## Online co-op (branch `claude/project-thread-qyeh35`)
Bugs are collected in rounds in `docs/coop/BUGS.md` (test everything, fix all in one build, retest; never a build for one bug). Details: `docs/coop/ONLINE-PARITY.md` (what splitscreen has and online needs), `docs/coop/FEATURES.md` (every feature, how last tested), `docs/coop/ONLINE-LOG.md` (every run, cause and decision; search it, add one line per run).
- Code: `Support/Dialogs/dlg_OnlineCoop.cpp` (page), `Support/NetworkMgr/Game/CoopLobby.cpp` + `Support/Dialogs/CoopLobbyPanel.cpp` (lobby, chat), `Support/Dialogs/CoopChat.cpp` (chat during a level: Enter; `coop_chat::IsWriting()` while the keyboard belongs to it), `Support/NetworkMgr/Game/CoopWorld.cpp` (enemies, scripts, lifts, things, revive), `Online*` in `logic_Campaign.cpp` (host, respawn). UDP 3658.
- Design: the host runs enemies and scripts; joining PCs show puppets, repeat the host's script actions, and send their hits, use button and focus. Up to 4 players, splitscreen and online mixed.
- Tests: `tools/coop-qa/run_online.sh`, `coopqa_online.py`, modes `online<2-4>`, `-next`, `-restart`, `-resume`, `-rejoin`, `-looks`, `-turret`, `-back`, `-cut`, `-crash` (host killed), `-leave` and `-drop` (somebody leaves or is killed while another is down), `-lag` (after any mode), `-lag50/100/200`, `-campaign` (all 19 levels in one game), `-soak` (8 minutes in one level), `-lobby[-1+2]`, `-skip` (everybody skips the first big movie, also `-skip-1+2`), `-boss`, `-1+3` (players per PC), `-<level id>`; `windows_online=true` also plays on a cloud Windows PC. Text results only (public branch).
- Never dispatch while a run is going on this branch. ROG Allies only as in next step 0.
- Not testable here, needs a person: real GPU and real network/Radmin, how things look and sound, the Kofi line, movies.

### Next steps (2027-01-02)
0. Round 5 goes on in the cloud. Vortex's main PC is off limits; ROG Ally 1 only through its own thread and the coordinator, ROG Ally 2 never. Code ready = run 200 (animation tests) and one more campaign run green. Then the voice thread merges exactly this branch + HD commit `f60805c8` (not newer) into `claude/voice-combined-test`, this thread starts the one build. The test package also needs `tools/coop-qa/win/run_hd_test.ps1` (-BoneCopy); the play exe must not hold `A51_COOP_SKIN_DIAG`/`A51_COOP_BONE_COPY` (line 168 of the workflow checks it).
1. Newest Windows build: 193 (v0.95.98, round 4, from `claude/voice-combined-test`: online, voice, HD), packages in project files `test-builds/` (made by `tools/coop-qa/pack_test.sh`). From round 4 on: fixes are pushed here, the voice thread merges this branch into `claude/voice-combined-test` once per round, and this thread starts that round's one build from there. Work goes in rounds while Vortex is away: collect in `docs/coop/BUGS.md` (round 5 is open), fix all, one build, retest; PC tests come through the coordinator. Level numbers: `docs/coop/LEVELS.md`. Open: a crash on the joining PC when a boss died (likely cause fixed, no crash file yet).
2. Merge tested fixes of the thread "Make splitscreen stable and smooth" when there are any. Stutter cannot be measured in the cloud (software renderer).
3. Never push workflow changes while a build runs (no release then).
4. Combined build with the HD models (branch `claude/project-thread-9u3lbv`; only when Vortex says both work): skins 12-15 are "HD Hazmat 1-4", list order from `LocalCoop_SkinListAt/Pos` in LocalCoop.hpp. Raise the limit of 12 skins in `CoopLobby.cpp` (SetSkin), `CoopLobbyPanel.cpp` (SkinName, next skin, IsTaken loop) and `CoopWorld.cpp` (team Skin 0-11, QA nextbody), and check that remote bodies draw the HD suit, not the Grey alien.
The hourly restart task belongs to that thread; don't create another.

## Splitscreen stability (thread "Make splitscreen stable and smooth", branch `claude/project-thread-f2k6bf`)
- 2027-01-01: full mode set (run 124, build of 122) all PASS; 4P level sweep run 126: 19 levels, no crash/assert/safety stop, all players spawn, lifts/cutscenes OK (black screenshots = known tool gap). Fixed test tool: "targeted" now lists players 1-4.
- Dispatch with inputs needs a JSON body: `echo '{"ref":"<br>","inputs":{"linux_only":"true",...}}' | gh api -X POST .../dispatches --input -`. `test_run` skips the level sweep.
- Logs: only notable lines are a missing string ENG_01_Blue_Datapad (also in single player, base data) and a 20-30 s pipeline prewarm on the CI software renderer (not measurable on real GPU).
- Next: code review of logic_Campaign.cpp/PlayerObject.cpp co-op paths (drop-in/out, checkpoint reload, level change); sweep 3P; merge tested fixes into `claude/project-thread-qyeh35`.

## Voice chat (branch `claude/project-thread-uvbk1l`, from the online co-op branch)
- Code: `Support/NetworkMgr/Voice/CoopVoice.cpp` (SDL3 mic + speakers, Opus 16 kHz, helmet radio filter, proximity gain/pan, push-to-talk = the player's Voice Chat binding, mute list by name), packet `CONN_PACKET_COOP_VOICE` (clients to host, host relays), menu: Online Co-op > Voice chat (`dlg_OnlineCoop.cpp`). Config keys in a51_coop.cfg: voice_mode, voice_mic, voice_mic_volume, voice_volume, voice_range_m, voice_muted.
- Test: mode `online<2-4>-voice` (fake tone as mic, `A51_VOICE_FAKE_MIC=1`); real sound, microphones and the menu need Vortex.
