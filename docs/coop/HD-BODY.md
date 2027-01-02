# HD player body (experimental, branch claude/project-thread-9u3lbv)

Own branch and build, separate from coop/4player. Players use the campaign hazmat suit instead of the multiplayer avatar.

## How it works
- `Support/Render/SkinGeom.cpp`: virtual resource `COOP_HD_BODY.skingeom`. Loads `NPC_MIL_HAZMAT_01_LEVELBLUE_SL0-1.skingeom` (only visible while its DFS folder `LEVELS\CAMPAIGN\DREAMLND\RESOURCE` is mounted, so the loader mounts it briefly), folds the 59 campaign bones onto the 19 bones of MP_AVATAR.anim (18 + B_Flag), remaps the bone palette, rigid bodies, masks, mesh nBones=19. Nothing written to disk, no game data in the repo.
- `PlayerObject.cpp` (`PrepLocalCoopAvatar`, `CoopApplySkin`): HD body on by default (`A51_COOP_HD=0` off). vmesh mask per slot: body + helmet (9) + face-in-helmet + gear (tank). Virtual meshes: 0 BODY, 1-3 FACE_IN_HELMET Crispy/McCan/Ramirez, 4-7 GEAR Crispy/CrispyHead/McCann/Ramirez, 8-11 HEAD Crispy/HELMET/McCann/Ramirez, 12 HELMET_InHand.
- QA: `tools/coop-qa/run_linux.sh coop-hd | coop4-hd` (coop4-hd: 4 players, 1280x720, `hdface` command teleports P2 2.5 m ahead of P1 and both face each other). Screenshots kept in draft release `hd-shots-<run>-<mode>`. Log lines `COOP-HD` in `runs-4p/<N>/linux-test-*/coop-hd.txt`.
- Dispatch: `gh api -X POST .../workflows/coop-4p-build.yml/dispatches -f ref=claude/project-thread-9u3lbv -f 'inputs[linux_only]=true' -f 'inputs[modes]=["coop4-hd"]'`. A dispatch cancels a running build on the same ref.

## State (2027-01-01)
- Works in the cloud (2P and 4P pass, no asserts). Tank seen (orange/yellow stripes, biohazard). Head/helmet/face not yet confirmed in a clear front view (check 2 running, run after d1be4baf).
- Windows test build: run 117 (commit ea5ff9ac), draft release v0.95.x test build. Vortex found: head and tank missing (fixed in that build: masks), shotgun front hand flat (fingers).

## Next steps (in order)
1. Confirm head/helmet/face from the front view shots; fix masks if wrong.
2. Hands: MP skeleton has no finger bones, campaign hand mesh is open. Bake a gripping curl into vertices weighted to finger/thumb bones (geom bone local bind in geom::bone gives joint positions).
3. Three more colours: look for team-colour textures (`MIL_Hazmat_Team_*`, see qa-results models/5 hazmat-textures.tsv); a material texture swap per slot, otherwise hue shift at runtime. No game textures in repo.
4. Review all MP animations on the HD body (run, strafe, crouch, jump, aim and reload per weapon, melee, grenade, death, mutant), list what the bot could not see.
5. New Windows test build for Vortex; ROG Allies are in use: never use them.

## Colour variants (run 123, commit a05dc611)
- Loads and runs: 4 suits (slots 0-3 get colours 0-3), no asserts, PASS.
- Screenshots (draft release hd-shots-123-coop4-hd): bodies look different, but the test tunnel is dark and at 960 px
  yellow/red/green cannot be told apart reliably. One suit (slot 2, blue) looks near-black with orange trim.
- Not confirmed by eye: exact hues. Next: a lit area / closer crop, or brighten the blue (variant 1 uses the pack's own BLUE0 texture).
- Still to do: hands curl, animation review, new Windows build.

## Vortex feedback 2027-01-01 (build 117)
- Player 1's body (Ramirez mask, slot 0) loses torso/arms/helmet when others see it; also visible in run 123 face-4 top-right. Test: run coop4-hdswap (masks moved between slots).
- Hands: flat open fingers, and the gun sits above the hands (hands at the grip area but not wrapped). Check hand bone offset vs weapon Attach_R/L as well as finger curl. Compare with the MP body in the same pose.
- Vortex wants a second suit person without glasses (other story hazmat face).

## Campaign hazmat team looks (Vortex screenshots 2027-01-01)
- A: yellow helmet, no glasses, yellow radio backpack with antennas, grey O2 tank with yellow bands (first choice for the no-glasses look).
- B: grey helmet, no glasses, O2 tank with light blue bands, small light blue lights.
- C: dark green backpack, orange stripes, one antenna (what the HD players have now).
- Plan: copy each person's helmet + face + backpack pairing from the campaign's own setup instead of mixing parts. 4th player: one look in another colour, or the Cole face.
- Hands in those pictures show the grip on pistol and rifle; use as reference.

## Open requests (2027-01-01 evening)
- Waist: build 155 (gradient blend) did not fix it; method m (copy torso weights from MP_AVATAR_BIND) being tested by QA mode coop4-hdwaist (colours: yellow m, blue none, red g, green m).
- Mutation: HD players switch to the multiplayer mutant body (Hazmat of the same number) and back (player::CoopSetMutant).
- Face: look 1 uses the Cole face texture (no glasses). Pause menu shows "HD" over the picture of HD Hazmat 1-4.
- Scan cone (all skins): starts beside the head for partners; the lasers start at the hand. Idea, not started, only if it does not hold the build: a second cone effect at the third-person hand, shown per view (owner sees the first-person one, others the hand one). Must not leave a cone behind after mutation, death or level change. A direct move of the single effect to the third-person scanner was tried and reverted (the owner's own cone would move).

## Waist fault: what was tried (2027-01-02)
Fault (Vortex's PC): belly/crotch cloth stretched into a skirt over one thigh, thighs open at the top, legs turned differently from the chest; all four skins; not reproducible in the cloud even in forced poses (aim up/down, strafe, walk backwards, run 170) and even on the no-fix body.
1. Height-gradient blend Root/Spine01/Spine02 (method g, build 155): no effect on the fault.
2. Torso weights copied from the multiplayer body (method m, v0.95.71): worse on the PC.
3. Bind-position retarget: no-op (positions identical). Bind rotations compared (run 169): identical within 0.1 deg for all real bones, so the bone maths equals the multiplayer body's. The fault is therefore weights/mesh or a machine difference.
Next: diagnostic build v0.95.77 (hashes of the built suit, posed matrices in a51_local_coop_probe.log, variants per skin: 1 m, 2 none, 3 g, 4 r stiff). Compare hashes cloud vs PC before any further weight guess.

## Open list for the next HD build (batch rule, Vortex 2027-01-02: collect everything, one build, then test again)
- Waist fault on the real PC (diagnostic v0.95.77 + Windows test package, hashes/matrices compare).
- Mutants for all four HD skins and an old Hazmat skin: check switch, death, checkpoint, level change while mutated.
- Soldier looks A/B/C (yellow helmet, radio pack vs blue tank), yellow helmet vtex check.
- Scan light/cone start near the hand for partners (two-instance idea), HD skins scan like the others.
- HD Hazmat 5 (Delta team, Last Stand suit): needs a skin id outside 0-15, "HD" text, mutant body.
- Online partners: net_ghost uses actor::CoopSetHDBody (voice/combined thread), HD skins first in the lobby.
- Cole face only on look 0; check glasses on the others.

## State 2027-01-02 ~02:00 UTC (HD work PAUSED after the test package; online co-op has priority, Vortex)
- Branch claude/project-thread-9u3lbv. Newest Windows draft: v0.95.77 (test build 172), waist per skin 1 m, 2 none, 3 g, 4 r; probe log a51_local_coop_probe.log has COOP-HD-HASH and COOP-HD-POSE lines. Saved in project files test-builds/ with cloud fingerprints.
- Windows HD test package (job windows-hd-qa, input windows_hd_qa): bot + PowerShell runner, pictures of the game window only, everything inside the test copy; Level via -Level.
- Next when HD resumes: compare hashes/matrices cloud vs Vortex's PC; decide the waist fix from that (no more blind weight variants); then the open list above in one build.

## State 2027-01-02 ~11:00 UTC: waist fault, UNFINISHED (paused at Vortex's request, PC needed)
- Win-188 package ran on the main PC (4 players, no crash). Pictures (hd-shot-033, hd-shot-010 in project files): partners near player 1 in the start corridor, crouched/aiming, upper body turned far away from the legs, floor visible between, cloth sheet dragged sideways. All 8 COOP-HD-HASH lines equal the cloud; sampled COOP-HD-POSE matrices equal too (slot 0 ~3 cm, timing). So mesh and bone maths match; the fault is a pose the cloud pictures never showed.
- Ruled out: the per-skin waist weights (skins 1-4 use m / none / g / r and ALL show the fault), wrong model, PC-only hash difference, bind rotations/positions.
- Working theory (not proven): large torso-vs-legs twist (or crouch lean) in the NORMAL script part (before `hdface`, looking/firing phases) over a thin waist ring. My cloud pictures only kept the time after `hdface`.
- Done: QA keeps `early-NN.jpg` crops (HD_EARLY=40) of player 1's view before hdface in mode coop4-hdpose (run_linux.sh). A cloud run (dispatched ~10:37 UTC, run after 188) may still finish: look at draft release hd-shots-<N>-coop4-hdpose, early-*.jpg.
- Next: find the twisted pose in those crops (script time/phase), compare HD vs MP body (player 4 is the MP reference) bone by bone hips to chest, fix the cause, check pictures of all four skins, then tell the coordinator the commit for the round 5 build. No Windows build of our own.

## 2027-01-02 ~12:00 UTC: Ally 1 pictures (package 188) and what they show
- shot-026 (qt ~103 s, partners aiming DOWN, hdpitch2) and shot-030 (qt ~124 s, after 2nd hdface): one partner has a big black flap/cloak hanging from the waist (past the knees or flared out behind), the other partners in the same view look normal. So NOT every crouched HD body is broken at the same time: looks per instance / per frame, not per pose.
- Poses: PC and cloud COOP-HD-POSE samples have the same pose set (thigh-root 55/31 deg crouch stance, spine 30-48 deg). Earlier statement "matrices match" was too loose (186 of 240 bone lines differ by time) but the pose families are equal. Two real GPUs show the fault, lavapipe does not.
- Read: shader (a51_skin_simple.hlsl: 2 bones per vertex, remap via SkinBoneRemaps, invalid remap -> 0) and FrameCompiler skin path. Pose slots are found by the bone-array POINTER (FrameCompiler_Skin.cpp AddSkinBatchInst / FindSkinPoseSlot) and matrices are read at compile time: suspect a race or stale bone array (render task thread vs animation update) that only shows at real frame rates. Not proven.
- Next: (1) free-camera cloud run (hdwatch1-3, early crops) for the reference look; (2) one diagnostic for the next round: CPU-skin the suit with the UPLOADED matrices and log the max edge stretch per HD instance per frame into the probe log, so PC/Ally logs tell whether the matrices or the GPU path are wrong.

## 2027-01-02 ~12:25 UTC: correction and diagnostic result
- CORRECTION: the black panel in cloud run 197 (early-18) is the suit's normal black apron in a crouch, milder than the Ally pictures. The fault (huge black flap/cloak, torso split from legs) is still seen ONLY on real PCs (main PC, Ally 1).
- CPU skin check (Render.cpp CoopSkinPose, env A51_COOP_SKIN_DIAG=1, run 199, lavapipe): HD suits show no abnormal waist stretch (no Root/Spine/thigh pairs in the top stretched pairs; stretch hot spots are hands and arm/chest links, same kind as the MP body). So with the cloud's matrices the waist is fine; the fault needs what the real PCs have.
- Next (needs a real PC): package with the new Render.cpp switches: run once normal and once with -BoneCopy (A51_COOP_BONE_COPY=1); COOP-SKIN lines go to a51_local_coop_probe.log. If the flap disappears with BoneCopy: the game's bone array changes between submit and compile (race) -> copy per instance is the fix. If not: read COOP-SKIN lines at the faulty times (stretch between Root/Spine/thigh pairs = matrices wrong; none = GPU/shader path).

## 2027-01-02 ~15:15 UTC: open list, state
- Waist flap: Ally plan in project files test-builds/ALLY-BONECOPY-RUNS.md; round-5 exe has the QA switches (f60805c8). Needs Ally runs.
- HD Hazmat 5: splitscreen pushed (0cf63107, a13e0eca: online-safe helpers). Cloud run 205 (mode coop4-hd5, player 2 wears it) to be looked at full size. Online: the skin range must grow to 16 in round 6 (places listed in the note to the online thread).
- Soldier close-ups: QA commands hdclose1-3 and mode coop4-hdlooks pushed (ad18d7fa, 1f89326e); the workflow keep-shots condition still needs `matrix.mode == 'coop4-hdlooks'` (push when no run is in progress), then dispatch ["coop4-hdlooks"].
- Scan light (round 6, own commit, after pictures): 1) scripted scan in a test mode, reuse QaScanCommand (scangive/scannow/scanself) from the online branch claude/project-thread-qyeh35 (logic_Campaign.cpp ~1457, weapon_scanner::QaScan); 2) before pictures from the scanning player's view and a partner's view (cloud if the cone shows, else Ally); 3) two effects after the muzzle flash pattern (new_weapon m_MuzzleFX / m_MuzzleNPCFX, drawn per render state) instead of the single world particle made with CreatePresetParticleAndOrient in WeaponScanner.cpp ~383; the scan itself (range, what it unlocks) unchanged.
