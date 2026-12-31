# Online Co-op: what splitscreen has

Vortex 2026-12-30: online gets everything splitscreen has. Not Realistic Co-op, not monitor layouts or split views.

Passed in the cloud test: host/join, enemies, scripts, lifts, breakables, shared pickups, level change, no friendly fire, enemy health setting.

Written, in test:
- Up to 4 PCs; downed and revive; the host's co-op settings and difficulty for all; death reloads the checkpoint for all; weapons for who joins; cutscenes end together (run 94).
- Splitscreen Yes/No page with the controllers page; several players per PC (modes `online2-1+3`, `online2-2+2`, `online2-3+1`).
- The host gets the splitscreen campaign menu (New, Continue, settings, difficulty, level select) with its own save, profile "Online Co-op" (mode `online2-resume`). A partner's save keeps only what he found.
- The three level movies play on each PC (not testable in the cloud: the test data has no movies).
- Pause menu page "Online Co-op": body per player, seen by all at once (`nextbody` in `join`).
- A manned turret is shown on the other PCs as in splitscreen: arm lifted, turning, flashing (mode `online2-turret`).
- With splitscreen online, one player's pause menu no longer stops the others on his PC.

- The partner's flashlight lights the level on every PC; weapon change, reload, melee, grenade, mutant form and one player's pause menu: mode `online2-looks` (written after run 100).

To do:
- Alien orbs: written, follow the host (which turret or tube they power); first test after run 95.
- Leaving, a lost connection and coming back into the running game: mode `online2-rejoin` (written after run 100).
- Not planned: adding or removing a splitscreen player on a PC in the middle of an online game. He leaves and joins again with the new number of players.
- Level sweep: 17 of 19 levels pass (run 100); 1050, 1070 and 1130 are repeated in run 103 (the test bots both died).
