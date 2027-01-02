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
9. Host crashes at a level change: built.
10. A PC that builds shaders for long at the end of a level is thrown out after 5 s: built (45 s).
11. Joining PC crashed when a boss died, empty grey world: likely causes fixed in v0.95.62, no crash file.
12. Lobby: a chat line once went out in two halves (run 171): open, seen once.
13. Scanning another PC's player hit the wrong one twice in run 173 (fight going on): open, look again.

## Round 2 (collecting)
1. Animations jump when the joining PC is 9 or more frames off: built (catches up smoothly).
2. To do with the next workflow change (never while a run goes): `Online-Test.ps1` takes `-Tests`, no longer `-Players`; keep the test build's .pdb in the online-test draft.
