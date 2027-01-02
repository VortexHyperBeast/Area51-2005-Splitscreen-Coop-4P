# Feature checklist

Owner 2027-01-02: online and splitscreen co-op should feel native; test every feature. One line per feature, so gaps show by themselves. Update a line when it is tested again.
How tested: **cloud** (automatic, number of the run), **PC** (automatic on a real PC, several copies), **hand** (somebody played it). "-" = never. Two copies on one PC are not proof for two PCs.
Mixed = several players on one PC and others online (1+2 is what the owner plays).
Bugs with states: BUGS.md. Offline splitscreen works and is left alone (owner 2027-01-02); only its quick cloud check runs with each build.

## Start and lobby
| Feature | Online | Mixed | By hand | Left to do |
|---|---|---|---|---|
| Host, join, splitscreen yes/no page | cloud 175 | cloud 171 | v0.95.69, two PCs over Radmin | |
| Lobby: names, bodies, chat | cloud 175 | cloud 171 | v0.95.69: joiner could not write, fixed in cloud | split chat line (BUGS 12) |
| 4 PCs in the lobby and the game | cloud 175; PC v0.95.69 | - | - | 4 PCs by hand |
| Different versions are refused | cloud 171 | - | - | |
| First movie on all PCs together, vote to skip | cloud 171 (2 PCs) | cloud 171 (1+2) | v0.95.69: host alone, old way | 3 and 4 PCs |
| Common start of a level, "Waiting for players" | built | built | v0.95.69: some were in earlier | |
| Join a running game | cloud 175 (3 PCs) | - | - | 1+2 |

## Level
| Feature | Online | Mixed | By hand | Left to do |
|---|---|---|---|---|
| Players seen by others: body, weapon, light, mutant | cloud 173 | cloud 171 | v0.95.69 | pictures on a PC |
| Enemies: place, health, death, bodies | cloud 175 | cloud 171 | v0.95.69 | |
| Enemies: animations | cloud 175: 1 in 10 wrong, cause found, built | same | v0.95.69: wrong | picture pairs on a PC |
| Hits of a joining player | cloud 175 | cloud 171 | v0.95.62 and later | |
| No friendly fire, soldiers are friends | cloud 175 | cloud 171 | v0.95.69 | |
| In-game scenes the same on all PCs | cloud 173 (campaign) | - | v0.95.69: wrong on joiners, built | start times: new test |
| No players in front of the camera in scenes | cloud 175 | - | - | |
| Consoles, lifts, doors, triggers | cloud 156 (19 levels) | - | v0.95.69 | |
| Turrets | cloud 105 | - | - | again, on a PC |
| Scanner, scanning each other | cloud 164 | - | v0.95.69 | wrong one hit twice (BUGS 13) |
| Flashlight, grenades, melee, mutant powers | cloud 173 | - | - | |
| Downed and revive | cloud 175 | cloud 171 | - | once not downed at 100 ms |
| All dead: back to the checkpoint for all | cloud 133 | - | - | again |
| Boss | cloud 157 (1125) | - | v0.95.50: crash | all bosses |
| Somebody leaves, is killed or closes his window while another is down | cloud 186, 2 and 3 PCs, both directions | - | v0.95.85: host crash when the test closed its window | on the PC |
| Music, voices, sounds | cloud 151 (music list) | - | v0.95.69 | sound only by hand |
| Chat in a level (Enter) | cloud 175 | - | v0.95.69 | |
| Pause menu online | cloud 173 | cloud 171 | v0.95.69 | |

## Campaign and connection
| Feature | Online | Mixed | By hand | Left to do |
|---|---|---|---|---|
| All 19 levels can be loaded and run | cloud 156 | - | first levels | 1+2 through all |
| Level changes, whole campaign in one game | cloud 175, with the outro movie | - | - | |
| Save and continue (host) | cloud 133 | - | - | again |
| Leave, come back, a player's game killed | cloud 175 | - | - | |
| Host's game killed, host quits | cloud 175 (both) | - | - |  |
| Delay 50, 100, 200 ms, lost packets, breaks of 5 and 20 s | cloud 175, all but the animation check | - | - | 1+2 |
| Random buttons, 8 minutes long | cloud 133 | - | - | again |
| Even frame rate on the joining PC | not possible in the cloud | - | v0.95.69: drops | frame log from a PC (BUGS 8) |

## Offline splitscreen (check only)
| Feature | Cloud | By hand |
|---|---|---|
| 2 and 3 players, menus, single player | 175 | works (owner) |
| 4 players, drop in and out, keyboard and mouse player | 124 | works (owner) |
