<div align="center">

<img src="docs/images/Area%2051_%20Splitscreen%20Co-Op.png" alt="Area 51 Split-Screen Co-op banner with orange frame" width="100%">

# AREA 51

## SPLIT-SCREEN CO-OP / 2 to 4 Players

**Up to four players. One PC. The campaign — together.**

An unofficial, experimental local co-op modification for the **Area 51 (2005) PC port**.

[![4P co-op build](https://github.com/VortexHyperBeast/Area51-2005-Splitscreen-Coop-4P/actions/workflows/coop-4p-build.yml/badge.svg?branch=coop%2F4player)](https://github.com/VortexHyperBeast/Area51-2005-Splitscreen-Coop-4P/actions/workflows/coop-4p-build.yml)
[![Latest release](https://img.shields.io/github/v/release/VortexHyperBeast/Area51-2005-Splitscreen-Coop-4P?display_name=release&label=latest%20release)](https://github.com/VortexHyperBeast/Area51-2005-Splitscreen-Coop-4P/releases/latest)
![Platform](https://img.shields.io/badge/platform-Windows%20x64-blue)
![Players](https://img.shields.io/badge/players-2%20to%204%20local-purple)
![Status](https://img.shields.io/badge/status-Stable-brightgreen)

[**Download v0.79 (Stable build)**](https://github.com/VortexHyperBeast/Area51-2005-Splitscreen-Coop-4P/releases/latest/download/AREA51_SplitscreenCoop_4P_v0.79.zip) · [**All releases**](https://github.com/VortexHyperBeast/Area51-2005-Splitscreen-Coop-4P/releases) · [**4-player source branch**](https://github.com/VortexHyperBeast/Area51-2005-Splitscreen-Coop-4P/tree/coop/4player) · [**2-player mod**](https://github.com/VortexHyperBeast/Area51-2005-Splitscreen-Coop) · [**Report a bug**](https://github.com/VortexHyperBeast/Area51-2005-Splitscreen-Coop-4P/issues)

</div>

---

<div align="center">

<img src="docs/images/header-4p-squad.jpg" alt="Area 51 Split-Screen Co-op character artwork" width="100%">

</div>

## The idea

Return to the facility with your squad. This project adds **two-, three- and four-player local split-screen co-op** to the Dreamland-51 PC port of *Area 51*.

Everyone shares one game session, but each player gets their own view of the action:

- **Split-screen for 2, 3 or 4 players**, with an independent camera and HUD for each player.
- **One controller per player** (keyboard and mouse can be a player of their own), with independent movement, aiming, firing, reloading and weapon use.
- **Visible player characters** — everyone can see everyone else in the world.
- **Drop in and drop out** while playing: a free controller presses START to join, and players 2–4 can leave from the pause menu.
- **A shared campaign world**, with scripted scenes and cutscenes shown full-screen.

This is a local co-op mod for up to four players on one PC. It is not online co-op.

This is the **4-player line** of the mod. The original 2-player mod, its releases and its notes stay in [Area51-2005-Splitscreen-Coop](https://github.com/VortexHyperBeast/Area51-2005-Splitscreen-Coop) and are not changed by this project.

## Split-screen showcase

These in-game screenshots show local players exploring and fighting through the same encounter, each from their own view.

<div align="center">

<img src="docs/images/splitscreen-4-players.jpg" alt="Four-player split-screen co-op: four views in quarters, each player fighting in the same room" width="100%">

<em>Four players, four views, one fight.</em>

</div>

<div align="center">

<table>
<tr>
<td width="50%"><img src="docs/images/splitscreen-1.jpg" alt="Split-screen co-op gameplay showing the upper and lower player views" width="100%"></td>
<td width="50%"><img src="docs/images/splitscreen-2.jpg" alt="Split-screen co-op gameplay from both players' perspectives" width="100%"></td>
</tr>
</table>

<em>Two players: top and bottom.</em>

</div>

### Screen layouts

| Players | Layout |
| --- | --- |
| 2 | Top and bottom, as in the 2-player mod |
| 3 | Player 1 on the top half; the bottom half split into Player 2 (left) and Player 3 (right) |
| 4 | Four quarters |

## Project status

<table>
<tr><td><strong>Development stage</strong></td><td>4-player line — experimental</td></tr>
<tr><td><strong>Official release</strong></td><td><a href="https://github.com/VortexHyperBeast/Area51-2005-Splitscreen-Coop-4P/releases/latest">v0.79 (Stable build)</a> — the first and current official 4-player release</td></tr>
<tr><td><strong>Development branch</strong></td><td><a href="https://github.com/VortexHyperBeast/Area51-2005-Splitscreen-Coop-4P/tree/coop/4player">coop/4player</a></td></tr>
<tr><td><strong>Players supported</strong></td><td>2, 3 or 4 local players</td></tr>
<tr><td><strong>Platform</strong></td><td>Windows 64-bit build</td></tr>
</table>

The mod version is shown in the top-left corner of the in-game main menu. v0.79 (Stable build) is the one official 4-player release so far. The project is still experimental; a successful automated test or level start does not mean that every mission and encounter has been completed in a full human playthrough.

---

## Co-op features

### Up to four independent players

- Separate player movement, input, camera, HUD, health and damage for every player.
- All player characters are visible to each other.
- Independent weapon handling, including firing, reloading and switching weapons.
- Co-op enemy targeting lets enemies consider every player. Behaviour still needs broader campaign playtesting.
- Scripted scenes are synchronized, with all players brought into the shared full-screen scene view.
- Rumble works on every controller.
- Partners spawn next to Player 1 at checkpoints.
- A player's own body and gun no longer cast shadows from their own flashlight in the other players' views.

### Drop-in and drop-out

- **Join:** while playing, press **START** on a controller that is not in use. The new player appears next to a living teammate with a copy of that teammate's weapons.
- **Leave:** pause with Player 2, 3 or 4 and choose **Leave game (Player N)** (shown with 3 or more players). The controller is freed and can join again with START.
- **Pad N is Player N:** each controller keeps its own player number, profile, settings and body. A controller that rejoins returns to its own screen position.
- Player 1 is permanent, and the game never goes below 2 players.
- No one can join during cutscenes, while the whole team is down, or in the first 3 seconds of a level. Joining uses controllers only.
- The new player count and controller assignments are remembered for the next session.

### Shared inventory, individual health

The co-op rules intentionally keep pickups shared:

| Shared between players | Kept separate |
| --- | --- |
| Weapons | Health |
| Ammunition | Damage taken |
| Grenades | Downed / alive state |
| Equipment and unlocks | Player movement and view |

Collecting a weapon, ammunition, grenade or equipment unlock for one player makes it available to the others as well. Health and damage remain individual.

### Downed and revive system

When a player is incapacitated while a teammate is still active, they can be revived instead of immediately forcing a checkpoint restart.

<div align="center">

<img src="docs/images/revive.jpg" alt="Split-screen co-op revive system showing a downed player and the partner reviving them" width="100%">

<em>A downed player can be brought back by a teammate.</em>

</div>

**Default co-op rules:**

- Stand near the downed player's body and hold **USE** (X on an Xbox controller) to revive. With several players down, you revive the nearest one.
- A revive takes **4 seconds**.
- The revived player returns with **35% health**.
- The default bleedout timer is **25 seconds**.
- If every player is down, or a downed player bleeds out, the game returns to the checkpoint.
- A downed player cannot shoot, use grenades, melee or activate mutation.

### Mutation for every player

<div align="center">

<img src="docs/images/mutation.jpg" alt="Split-screen co-op mutation gameplay" width="100%">

<em>Mutation working in split-screen co-op.</em>

</div>

- Each player can mutate independently.
- One player's mutation does not force the others to mutate.
- Every player can use the mutant form and its attacks.
- Mutated players take **50% damage** by default in co-op.
- Mutant visuals are shown on the player's in-world character as well.

### Turrets

- Any player can man a turret; the player who pressed use is the one who gets in.
- The gunner sits in the lifted turret pod as the NPC gunners do, and the other players see the arm, pod and glass, the turret turning with the gunner's aim, and its muzzle flashes.
- Only the gunner gets a narrower view while in the turret; it goes back to normal on leaving.

### Characters, profiles and controls

- Each player has their own profile, **Splitscreen P1** to **Splitscreen P4**, separate from the normal single-player profile. Player 1's profile holds the campaign save.
- Choose a body for each player in **Pause Menu → Splitscreen Co-op**, from **12 human character appearances**: Hazmat, Spec Ops and Technician styles, with four colour variants per style.
- **Control settings per controller:** sensitivity, invert, toggle aim, toggle crouch and vibration are kept separately for PAD 1–4 and for keyboard and mouse. A tracker at the top of the pause menu's Controls, Mouse and Gamepad pages chooses which device you are editing (or **ALL**). Graphics, audio and all other settings stay shared and unchanged.
- **Controllers Swap** moves controllers between players; each player's profile, body and control settings follow their controller.

### Players and inputs screen

Choosing **Splitscreen Co-op** in the main menu opens the players and inputs screen first:

- Choose **2, 3 or 4 players**.
- Turn on **Use keyboard and mouse for 1 player** to make keyboard and mouse an input of their own.
- Drag the input icons onto a player's part of the screen (or move them with left/right on the controller). Pressing a button on a controller makes its icon flash, so everyone sees which one is theirs.
- Press **Start** to continue to the campaign menu.

### Campaign menu

After choosing the players and pressing Start, the Splitscreen Co-op campaign menu shows:

| Entry | What it does |
| --- | --- |
| New Campaign / Resume Campaign | Start or continue the co-op campaign |
| Edit Profiles / Campaign | Profile options (the campaign difficulty is on this menu instead) |
| Campaign Difficulty | The game's own **Easy / Medium / Hard** for the campaign save; **A** or left/right to change, saved at once. Hard is always available. |
| Co-op Settings | The co-op options below, and Controllers Swap |
| Extras | **Level Select**, **Databank**, **Secrets** and **Bonus Content** (the game's own Extras: movies and unlockables) |

Single Player keeps the original menus. Both modes stay separate in the main menu: **Single Player** and **Splitscreen Co-op**.

- The co-op Level Select provides access to the story missions; the multiplayer arenas are excluded.
- Every player receives the selected mission's starting loadout.

### Two difficulty settings

The mod has two difficulty settings, and they stack:

- **Campaign Difficulty (the game's own):** changes the damage players take and how much ammo and loot they find. Measured: an enemy hit takes **20% less** on Easy and **20% more** on Hard than on Medium. Ammo from pickups and enemy drops get scarcer from Easy to Hard.
- **Co-op difficulty (in Co-op Settings):** changes enemy and boss health, and grows with the number of players:

| Co-op difficulty | 2 players | 3 players | 4 players |
| --- | ---: | ---: | ---: |
| Easy | 100% | 125% | 150% |
| Normal (default) | 150% | 175% | 200% |
| Hard | 200% | 225% | 250% |

Single Player is not affected by the co-op difficulty. If a custom enemy-health percentage is entered manually in `a51_coop.cfg`, the menu displays it as **Custom**.

---

## Screens, options and configuration

### Co-op Settings

Open **Splitscreen Co-op → players → Start → Co-op Settings**. Select a row and press **A** or left/right to change it. A help line explains the selected option, and **Back** (or B) returns to the campaign menu.

| Option | Choices |
| --- | --- |
| Difficulty | Easy / Normal / Hard enemy and boss health (see the table above) |
| Downed and revive | On / Off |
| Bleed-out time | 15 / 25 / 40 / 60 seconds |
| Revive time | 2 / 4 / 6 seconds |
| Revive health | 25 / 35 / 50 / 100% |
| Controllers Swap... | Assign controllers (and keyboard and mouse) to players |

Changes are saved immediately to `a51_coop.cfg` beside `A51.exe`; no restart is required. Settings apply to every Splitscreen Co-op campaign, including existing saves, and do not affect Single Player.

### Pause-menu co-op settings

The **Splitscreen Co-op** page in the pause menu includes Controllers Swap and the body selection for each player. Player-specific Options use the profile and controls of the player who paused. Players 2–4 also find **Leave game** on the main pause page.

### Optional configuration files

The in-game menus manage the usual co-op settings automatically. Advanced users can also edit `a51_coop.cfg` beside `A51.exe`, one setting per line:

| Setting | Default | Purpose |
| --- | ---: | --- |
| players | 2 | Number of players (2 to 4) |
| kbm_separate | 0 | 1 makes keyboard and mouse an input of their own |
| input_p1 … input_p4 | automatic | The input of each player (-1 or missing = automatic) |
| swap_pads | 0 | 1 swaps the controller assignments (2 players) |
| downed | 1 | 0 disables the downed/revive system |
| bleedout_seconds | 25 | Time available for a revive |
| revive_seconds | 4 | Time required to complete a revive |
| revive_health_percent | 35 | Health restored after a revive |
| mutant_damage_percent | 50 | Incoming damage while mutated; 100 is normal damage |
| enemy_health_percent | 150 | Enemy and boss health for 2 players relative to single player (+25% per extra player); the menu shows non-standard values as Custom |

Example:

```ini
players=4
kbm_separate=0
downed=1
bleedout_seconds=25
revive_seconds=4
revive_health_percent=35
mutant_damage_percent=50
enemy_health_percent=150
```

The per-controller control settings are kept in `a51_coop_controls.cfg`, which the game writes itself.

---

## Download and installation

<div align="center">

### [GET v0.79 (STABLE BUILD)](https://github.com/VortexHyperBeast/Area51-2005-Splitscreen-Coop-4P/releases/latest)

</div>

There is one official 4-player release: **v0.79 (Stable build)**. The 2-player mod has its own releases in [Area51-2005-Splitscreen-Coop](https://github.com/VortexHyperBeast/Area51-2005-Splitscreen-Coop/releases/latest).

1. Download [AREA51_SplitscreenCoop_4P_v0.79.zip](https://github.com/VortexHyperBeast/Area51-2005-Splitscreen-Coop-4P/releases/latest/download/AREA51_SplitscreenCoop_4P_v0.79.zip) from the [latest release](https://github.com/VortexHyperBeast/Area51-2005-Splitscreen-Coop-4P/releases/latest). It is intended for an existing Dreamland-51 PC port installation.
2. Back up your original `A51.exe` and `SHADERS` folder.
3. Extract the contents of the co-op ZIP into the Dreamland-51 game folder containing `A51.exe`. Allow the co-op files to replace the existing executable and shader files.
4. Keep your existing game data in place. The co-op package does **not** include the original Area 51 game data or an asset downloader.
5. Connect your controllers, run `A51.exe`, select **Splitscreen Co-op**, choose the number of players and press **Start**.

**Recommended:** one Xbox-compatible controller per player. Keyboard and mouse can also be used for one player, either together with the first controller or as a player of their own.

---

## Testing and compatibility

This project uses both manual playtesting and automated tests with 2, 3 and 4 simulated controllers.

### Manually checked

Confirmed by the mod author on Windows, including:

- Split-screen gameplay with 2, 3 and 4 players.
- The players and inputs screen, controller swapping and per-player bodies.
- Drop-in and drop-out, with each controller keeping its player number, profile and body.
- Control settings per controller, including the device tracker.
- Turrets for every player: getting in, the lifted pod, aiming, the gunner's view and muzzle flashes.
- The flashlight shadow fix, rumble on every controller and partners spawning next to Player 1.
- The game's Easy / Medium / Hard campaign difficulty, including Hard without finishing the game.

### Automated checks

Every build runs automated tests for 2-, 3- and 4-player co-op (with and without keyboard and mouse as a separate player), enemies, controller swapping, starting from the Splitscreen Co-op menu, Single Player, drop-in/drop-out, both difficulty settings and a self-check of every co-op campaign menu page.

A level sweep on v0.46 started all story maps with 2, 3 and 4 players (57 level runs) without crashes or safety-check stops. The bot generally checks only the opening portion of a map, so these results do not mean every level, boss, objective, cutscene or late-game checkpoint has been fully completed in a full human playthrough.

### Known limitations

- **Melee with two assault rifles:** only the hands animate; the guns stay in place.
- **Left hand during reloads:** sometimes freezes.
- The campaign is still undergoing compatibility testing with 3 and 4 players. Some later encounters and less common progression paths may need additional fixes.
- Rendering three or four full views is much more demanding than single player; performance depends on the PC and graphics settings.

---

## Bug reports

When reporting a problem, please include:

- The version shown in the main menu.
- The number of players, the level and what each player was doing when it happened.
- Which controllers (or keyboard and mouse) were in use.
- The log files below, if they were created.

The game can write these files beside `A51.exe`:

- `a51_local_coop_probe.log` — co-op session diagnostics.
- `a51_crash.txt` and `a51_crash.dmp` — created after a crash.

[**Open an issue on GitHub**](https://github.com/VortexHyperBeast/Area51-2005-Splitscreen-Coop-4P/issues)

---

## Source code and development

The 4-player co-op implementation is developed on the **`coop/4player`** branch, the default branch of this repository.

Clone it:

```bash
git clone --branch coop/4player --single-branch https://github.com/VortexHyperBeast/Area51-2005-Splitscreen-Coop-4P.git
cd Area51-2005-Splitscreen-Coop-4P
```

- [4-player source code](https://github.com/VortexHyperBeast/Area51-2005-Splitscreen-Coop-4P/tree/coop/4player)
- [Build and test workflow](https://github.com/VortexHyperBeast/Area51-2005-Splitscreen-Coop-4P/actions/workflows/coop-4p-build.yml)
- [2-player mod](https://github.com/VortexHyperBeast/Area51-2005-Splitscreen-Coop)
- [Upstream Dreamland-51 PC port](https://github.com/Source2Spy/area51-pc)

This project builds on the Dreamland-51 PC port, an independent community project. The upstream port and the co-op modifications are separate contributions.

---

## Credits and legal notice

**Split-screen co-op mod:** VortexHyperBeast.

Built on the Dreamland-51 PC port of *Area 51* (2005), with thanks to the upstream project and its contributors.

This is a free, unofficial community modification. It is not affiliated with, endorsed by or sponsored by the original game's developers or publishers. *Area 51*, its original code, game data, assets and trademarks remain the property of their respective rights holders. This repository does not grant a licence to redistribute those materials, and the mod does not include the original game data.
