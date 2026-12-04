# 4-player split screen: plan (branch `coop/4player`)

Started 2026-11-26 from the 2-player mod at v0.95.55 (`coop/stage1`). Kept private until the
owner decides otherwise: the work lives only in the private repository
`VortexHyperBeast/Area51-2005-Splitscreen-Coop-4P` (same history as the public
`Area51-2005-Splitscreen-Coop`, so either can be merged into the other later). The 2-player line,
its releases and its notes are not touched by anything here. Requirements below are the owner's
(2026-11-26); status under "Progress".

## Requirements (owner)

### 1. Inputs

- The game counts the connected controllers. Each controller is one input.
- Keyboard and mouse together count as one input too.
- An option makes keyboard and mouse an **independent** input for one player. In the 2-player mod,
  keyboard and mouse also drove a player who had a controller; this option separates them.

### 2. Before the Splitscreen Co-op menus: players and inputs screen

Shown when Splitscreen Co-op is chosen, before New Campaign / Resume / Level Select.

- The game detects how many controllers are connected.
- A button (top right): **"Use keyboard and mouse for 1 player"**. When on, keyboard and mouse are
  their own input for one player.
- The inputs are shown as icons at the top of the screen; they can be **dragged** onto a player's
  part of the screen. The input dropped on a part controls that player.
- Pressing a button on a controller makes its icon **flash**, so each person sees which one is theirs.
- **How many players?** 2, 3 or 4 (maximum 4):
  - 2: horizontal split, top and bottom, exactly as in the 2-player mod.
  - 3: player 1 on the top half; the bottom half split vertically into player 2 (left) and
    player 3 (right).
  - 4: four quarters.
- Then the usual menus (New Campaign, Resume, Level Select, ...).

### 3. Difficulty and controller swap

- Difficulty scales with the number of players: Easy / Normal / Hard as now (enemy and boss health
  100% / 150% / 200% for 2 players), plus about **+0.25x per extra player**.
  Proposed table (enemy health): 2 players 1.00 / 1.50 / 2.00, 3 players 1.25 / 1.75 / 2.25,
  4 players 1.50 / 2.00 / 2.50 (to confirm with the owner).
- Controller swap: with 2 players it stays as now (normal / swapped). With more than 2 players,
  Co-op Settings opens the same drag-and-drop screen as above to assign inputs to screen parts.

## Progress

| Part | Status | Where |
|---|---|---|
| Up to 4 players (limits, profiles Splitscreen P1..P4, revive the nearest downed player, regroup to player 1, mutation rights from player 1, HUD texts, spawn spots) | bot PASS (build 8): 3 and 4 players, own pads, walk/look per pad, layout, bodies, revive, no asserts; 2-player co-op, swap, single and the long 2-player modes still PASS | `LocalCoop.hpp`, `NetLimits.hpp`, `StateMgr.cpp`, `PlayerProperties.cpp`, `HudObject.cpp`, `logic_Campaign.cpp` |
| Screen layouts 2 / 3 / 4 (no gaps, divider drawn inside each view) | bot PASS (view sizes per player count) | `main.cpp` (`LocalCoop_ViewRect`), `HudObject.cpp` margins |
| Keyboard and mouse as an input of their own | bot PASS (build 8, runs 12): 3 and 4 players with keyboard/mouse as player 1, no crosstalk to the next player (gamepad events carry the device id) | `e_Input.hpp/.cpp` (`input_SetPadDeviceOffset`), `input_sdl.cpp`, `LocalCoop.hpp` (`kbm_separate`, `input_p1..4`) |
| Players and inputs page (count, keyboard/mouse button, drag icons, controller left/right, flashing icons) | bot PASS for the logic (self-test: moves, drop, keyboard/mouse, save, count restored); drawing and real buttons: owner | `dlg_MainMenu.cpp` (Setup*) |
| Difficulty + 25% enemy health per player beyond 2 | bot PASS (run 9): 12 hits at 200% with 4 players on Normal | `Character.cpp`, `LocalCoop_EnemyHealthPctForPlayers` |
| Realistic Co-op (owner 2026-12-04): Campaign Difficulty after Hard. Game difficulty Medium (100% damage both ways), enemies 100% health at any player count, bosses (Theta / mutant tank) +50% health per player and +50% damage, and extra copies of every plain enemy (placed in the map or made by a spawn / trigger) when it first comes within 35 m of a player: +100% per player beyond the first, out of the enemy's own spot (its map place, spawner or marker; up to 2 m beside it when taken), one by one; copies are made from the enemy's settings without script links (no group, script variable, spawner count, activate/notify on death, turret or name), none during scenes, at most 8 alive per extra player. Settings `realistic_coop`, `realistic_extra_percent`, `realistic_max_extra_alive`, `realistic_boss_health_percent`, `realistic_boss_damage_percent` in `a51_coop.cfg` | written; bot mode `realistic4` (4 players, The Last Stand) and the campaign menu self-check; owner to play | `dlg_CampaignMenu.cpp`, `CoopSettingsPage.cpp`, `LocalCoop.hpp`, `logic_Campaign.cpp` (`LocalCoop_RealisticOnSpawn`), `SpawnerObject.cpp`, `action_create_template.cpp`, `Character.cpp`, `Actor.cpp` |
| Difficulty page (owner 2026-12-04): the co-op campaign menu's "Difficulty..." opens one page with every difficulty option: Campaign (Easy / Medium / Hard / Realistic Co-op), co-op enemy health (fixed 100% on Realistic), extra enemies (Off..+200% per extra player), max extras alive, boss health per player, boss damage. Removed from Co-op Settings and from every co-op Profile Options (pause menu too); Single Player unchanged | menu-coop self-check | `CoopSettingsPage.cpp` (`coop_difficulty_page`), `dlg_CampaignMenu.cpp`, `dlg_ProfileOptions.cpp` |
| Pause menu: body rows for P1..P4 | written; owner to check | `dlg_PauseMain.cpp` |
| Bot test for 3 and 4 players | `coop3`, `coop4`, `coop3-kbm`, `coop4-kbm`, `coop4-enemy`; self-test catches the planted faults | `tools/coop-qa/coopqa_n.py` |

Not covered by the bot (owner to test): the players and inputs page (drag and drop, controller
left/right, flashing icons, keyboard and mouse as their own player), the 3- and 4-player HUD
look, pause menu body rows for P3/P4.

Private runners: 2 CPUs, 7 GB, one disk of about 13 GB free.  Loading 3 or 4 views with software
Vulkan takes about 9.5 GB, so the tests make up to 10 GB of swap and keep 1.5 GB of disk; a guard
in `run_linux.sh` stops the game before memory or disk run out and logs both in `machine.txt`.
Up to 400 screenshots (the pause comes later on the slower machine).  `modes` reruns chosen bot
modes only.  A full build costs about 250 of the 2,000
monthly minutes; `test_run` re-runs the tests on an earlier build without compiling.

## Releases on this line

- Builds: workflow `.github/workflows/coop-4p-build.yml` (own build numbers), results under
  `runs-4p/` on the private repository's `qa-results` branch. To save the private repository's
  build minutes, a push runs the Windows build, the Linux build and the core bot tests (coop, swap,
  single); everything else (all bot modes, Windows start-up checks, asset check, level sweep)
  runs when started by hand with `full_tests` / `level_sweep`.
- Test builds: drafts titled "AREA 51 SPLITSCREEN CO-OP 4P v<version> (test build N)", files
  `AREA51_SplitscreenCoop_4P_v<version>...`.
- Official releases: `AREA51_SplitscreenCoop_4P_v<version>_<name>`, description from
  [CHANGELOG-4P.md](CHANGELOG-4P.md) (heading `## 4P_v<version>_<name>`), kept on `milestones`
  in a folder `4P_v<version>_<name>`.

## To do (owner, 2026-11-27)

Owner's report, word for word:

> Also I found a bug in the last stand mission at the start, after clearing the first room of
> ennemies, I cannot proceed further, because I cannot interact with the console, nor do I see a
> objective marker. It happens with 4 players. but it works perfectly fine with 2 players or 3
> players.
>
> another thing I noticed, in the last stand, when somebody controls the turret, the turret has no
> body only guns in front, it was most likely designed that way because game was singleplayer to
> save assets and animations I assume, but the thing is when npc's use both turrets, the whole
> turret is there and animated with them inside. Would it be possible to do the same for the player
> when he is inside? Maybe not animations but atleast have the body of the turret and player inside
> and it rotates normaly based on where the player looks. Since from other players perspective, he
> is just floating in the air, if it cant be done now, add this whole text to the TODO list

1. **The Last Stand (1050), 4 players: stuck after the first room.** Console can't be used, no
   objective marker; fine with 2 or 3 players.  Started: a test-only script trace
   (`A51_QA_TRACE`, "trace trigger ... action ... done/ERROR" in a51_qa_bot.log) and a bot command
   `killnear` (kills enemies within 30 m of any player).  Next: a bot mode for 1050 with 3 and with
   4 players that clears the room with `killnear` and logs the trace; compare the two runs to see
   which script step does not happen with 4 players.  Things that differ with 4 players: the 4th
   spawn spot (100 cm behind player 1), enemy health +50%, net/object limits.
2. **Turret: show the turret body (and the gunner) to the other players.**  In the player's turret
   the turret objects are hidden (`player::ManTurret` hides the turret and its 2 parts) and only
   the 1st-person guns show; the others see the gunner floating.  Idea: in split screen hide the
   turret only in the gunner's own view, show it in the others' views and turn it with the
   gunner's look (yaw/pitch); the gunner's body sits at the anchor.
3. Done 2026-11-27 (build 17): any of the 2-4 players can man a turret (the nearest one; it was
   always player 1), the turret exit takes out whoever is in it, no regroup while in a turret.
   Owner to test on The Last Stand with someone other than player 1.
