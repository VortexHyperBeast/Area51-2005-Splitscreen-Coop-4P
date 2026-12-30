# Online Co-op: what splitscreen has

Vortex 2026-12-30: online gets everything splitscreen has. Not Realistic Co-op, not monitor layouts or split views.

Done and tested by the bot: host/join, enemies, scripts, lifts, breakables, shared pickups, level change, no friendly fire, enemy health setting.

WRITTEN, NEVER COMPILED (last commit of this branch, 2026-12-30):
- Up to 4 players: one link per partner (`coop_partner`, `s_Partners` in CoopWorld.cpp), player limit 4.
- Downed and revive: each PC decides for its own player, tells it in every packet (`s_Team`); `player::CoopOnlineUpdate`, `net_ghost::CoopSetDown`, HUD text; enemies leave a downed partner alone.
- The host's co-op settings and difficulty count for all (`EV_RULES`); mutants take the co-op damage; mutation rights follow the host.
- A death ends the attempt: fade for all, the host loads the last checkpoint (`m_OnlineRestart`, `EV_RESTART`), the partner reloads the level and joins him.
- A joining player gets the weapons the host carries.
- Cutscenes: end within 10 s of the host's, then nobody is left behind.

To do:
- Saved progress and Continue for the host (own profile, not "Splitscreen P1"; `SilentSaveProfile` returns early online).
- The partner's turret turning, flying orbs, bodies/skins check, pause menu co-op page.
- Tests: `kill0` now puts the client down instead of killing him, so the "client dies and comes back" check must become "goes down, host revives" (host command `gotodown`, then hold Use); new modes for the checkpoint restart and 3 copies.
- Scorer: a hit logged as "partner's hit ignored" is the enemy's own rule, not a lost hit (run 93, 1120).
