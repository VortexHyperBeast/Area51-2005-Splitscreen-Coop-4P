HD body test package (test build, not for players; contains no game data)
1. Make a COPY of the game folder (the test copy); never use the real one.
2. PowerShell in this folder:  .\run_hd_test.ps1 -GameDir "<test copy>"
   (about 10 minutes; the game plays by itself: 4 splitscreen players, skins HD Hazmat 1-4)
3. Results: <test copy>\hd-test-out-<time>\  (shot-*.png of the game window only, every 5 s, a51_local_coop_probe.log, a51_qa_bot.log)
4. .\run_hd_test.ps1 -GameDir "<test copy>" -Restore   puts the original A51.exe back.
The script copies the test exe and SHADERS into the test copy, writes Config.ini there (AutoCampaign=1) and
sets environment variables for its own process only.  Nothing outside the test copy is touched by the script.
Privacy: the pictures show only the game window (taken from the window itself; if that is not possible, from the
screen only while the game window is in front).  Saves, profiles, settings and logs are written to the test copy
(the game uses the data folder for saves; logs and crash files go to the working folder, which is the test copy).
The GPU driver may keep its own shader cache outside the test copy; the game cannot redirect that.
The script only stops the game process it started itself.
