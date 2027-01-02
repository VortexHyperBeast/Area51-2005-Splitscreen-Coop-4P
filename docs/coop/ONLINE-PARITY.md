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

- The partner's flashlight lights the level on every PC; weapon change, reload, melee, grenade, mutant form and one player's pause menu: mode `online2-looks`, passed (run 105).

To do:
- Alien orbs: written, follow the host (which turret or tube they power); first test after run 95.
- Lobby before the game (player list, skins, chat, waiting for the host): built 2026-12-31, mode `online2-lobby`.
- Leaving, a lost connection and coming back into the running game: mode `online2-rejoin`, passed (run 105).
- Not planned: adding or removing a splitscreen player on a PC in the middle of an online game. He leaves and joins again with the new number of players.
- Level sweep: all 19 levels passed (runs 100 and 103).
- 2027-01-02: every place that asks for "the player" or only knows splitscreen was read again (triggers, things, enemies, turrets, mutation, pickups, shakes). All have their online part. Open: `alien_platform` objects follow only the local player; the test log line `online kinds` shows whether any level has them.
