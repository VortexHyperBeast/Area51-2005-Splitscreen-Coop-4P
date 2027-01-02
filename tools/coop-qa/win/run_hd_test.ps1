# HD body test on a real Windows PC.  Plays 4 splitscreen players with the HD Hazmat 1-4 suits by itself
# (a scripted bot), poses the partners in front of player 1 (front, side, back, aim up/down, strafing),
# takes a screenshot of the screen every 5 seconds and quits.  Everything is written into -Out.
# usage (PowerShell, from this folder):  .\run_hd_test.ps1 -GameDir "<the TEST COPY of the game folder>"
#   -Restore puts the original A51.exe back afterwards (it is saved as A51.exe.play on the first run).
# Uses only the test copy: the test exe and SHADERS are copied into it, nothing else is touched.
param(
  [Parameter(Mandatory=$true)][string]$GameDir,
  [string]$Out = "",
  [int]$MaxSeconds = 1500,
  [string]$Window = "1600x900",
  [string]$Level = "",              # campaign level id to start in (empty = the usual test level), e.g. 1110
  [switch]$Restore
)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$GameDir = (Resolve-Path $GameDir).Path
if ($Restore) {
  if (Test-Path "$GameDir\A51.exe.play") { Copy-Item "$GameDir\A51.exe.play" "$GameDir\A51.exe" -Force; "original A51.exe put back" } else { "nothing to restore" }
  return
}
if (-not (Test-Path "$GameDir\A51.exe")) { throw "no A51.exe in $GameDir (give the test copy of the game folder)" }
if (-not $Out) { $Out = Join-Path $GameDir ("hd-test-out-" + (Get-Date -Format "yyyyMMdd-HHmmss")) }
New-Item -ItemType Directory -Force $Out | Out-Null
if (-not (Test-Path "$GameDir\A51.exe.play")) { Copy-Item "$GameDir\A51.exe" "$GameDir\A51.exe.play" }
# the test build's files into the test copy
Copy-Item "$here\pkg\*" $GameDir -Recurse -Force
Set-Content -Path "$GameDir\Config.ini" -Value "AutoCampaign=1" -Encoding Ascii   # starts the campaign by itself, skips logos and movies
Copy-Item "$here\script.txt" "$Out\script.txt"
Remove-Item "$GameDir\a51_qa_bot.log", "$GameDir\a51_local_coop_probe.log" -ErrorAction SilentlyContinue

$env:A51_DATA_ROOT = $GameDir
$env:A51_QA_SCRIPT = "$Out\script.txt"
$env:A51_QA_MAX_SECONDS = "$MaxSeconds"
$env:A51_QA_WINDOW = $Window
$env:A51_LOCAL_COOP = "4"
$env:A51_COOP_HD = "1"            # every player wears the HD suit of his slot
$env:A51_COOP_HD_DUMP = "1"
$env:A51_QA_SETUP_SELFTEST = "1"
if ($Level) { $env:A51_QA_LEVEL_ID = $Level }
$env:SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS = "1"

Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$screen = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
$p = Start-Process -FilePath "$GameDir\A51.exe" -WorkingDirectory $GameDir -PassThru
"started, pid $($p.Id); screenshots every 5 s into $Out"
$n = 0; $t0 = Get-Date
while (-not $p.HasExited) {
  Start-Sleep -Seconds 5
  if (Test-Path "$GameDir\a51_qa_bot.log") {
    try {
      $bmp = New-Object System.Drawing.Bitmap $screen.Width, $screen.Height
      $g = [System.Drawing.Graphics]::FromImage($bmp)
      $g.CopyFromScreen($screen.Location, [System.Drawing.Point]::Empty, $screen.Size)
      $bmp.Save(("{0}\shot-{1:000}.png" -f $Out, $n), [System.Drawing.Imaging.ImageFormat]::Png)
      $g.Dispose(); $bmp.Dispose()
      $wall = (Select-String -Path "$GameDir\a51_qa_bot.log" -Pattern 'wall=(\d+)' -AllMatches | Select-Object -Last 1).Matches | Select-Object -Last 1
      ("{0:000} {1}" -f $n, $wall.Groups[1].Value) | Add-Content "$Out\times.txt"
      $n++
    } catch { "screenshot failed: $_" }
  }
  if (((Get-Date) - $t0).TotalSeconds -gt ($MaxSeconds + 240)) { "time limit, stopping the game"; Stop-Process -Id $p.Id -Force; break }
}
"game ended after $([int]((Get-Date) - $t0).TotalSeconds) s, $n screenshots"
foreach ($f in "a51_qa_bot.log", "a51_local_coop_probe.log", "a51_crash.txt") { if (Test-Path "$GameDir\$f") { Copy-Item "$GameDir\$f" $Out -Force } }
"results in $Out  (send a51_local_coop_probe.log, a51_qa_bot.log and the shot-*.png)"
