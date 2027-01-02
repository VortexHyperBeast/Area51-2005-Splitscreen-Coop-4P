# HD body test on a real Windows PC.  Plays 4 splitscreen players with the HD Hazmat 1-4 suits by itself
# (a scripted bot), poses the partners in front of player 1 (front, side, back, aim up/down, strafing),
# takes a picture of the GAME WINDOW ONLY (its client area, by window handle; never the desktop) every 5 seconds and quits.  Everything is written into -Out.
# usage (PowerShell, from this folder):  .\run_hd_test.ps1 -GameDir "<the TEST COPY of the game folder>"
#   -Restore puts the original A51.exe back afterwards (it is saved as A51.exe.play on the first run).
# Uses only the test copy: the test exe and SHADERS are copied into it, nothing else is touched.
# Saves, profiles, settings, logs and crash files go to the game folder / working folder = the test copy.
# Only the game process started here is ever stopped.
param(
  [Parameter(Mandatory=$true)][string]$GameDir,
  [string]$Out = "",
  [int]$MaxSeconds = 1500,
  [string]$Window = "1600x900",
  [string]$Level = "",              # campaign level id to start in (empty = the usual test level), e.g. 1110
  [int]$ShotEvery = 5,              # seconds between pictures (2 = more chances to catch the waist flap)
  [switch]$BoneCopy,                # test switch: copy each body's bones when it is submitted (run once without and once with it)
  [switch]$Restore
)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$GameDir = (Resolve-Path $GameDir).Path
if ($Restore) {
  if (Test-Path "$GameDir\A51.exe.play") { Copy-Item "$GameDir\A51.exe.play" "$GameDir\A51.exe" -Force; "original A51.exe put back" } else { "nothing to restore" }
  if (Test-Path "$GameDir\SAVES.play") { if (Test-Path "$GameDir\SAVES") { Remove-Item "$GameDir\SAVES" -Recurse -Force }; Rename-Item "$GameDir\SAVES.play" "SAVES"; "original SAVES put back (the test run's own SAVES were removed)" }
  foreach ($c in "a51_coop.cfg","a51_coop_controls.cfg","a51_coop_monitors.cfg") { if (Test-Path "$GameDir\$c.play") { Copy-Item "$GameDir\$c.play" "$GameDir\$c" -Force; "original $c put back" } }
  if (Test-Path "$GameDir\Config.ini.play") { Copy-Item "$GameDir\Config.ini.play" "$GameDir\Config.ini" -Force; "original Config.ini put back" }
  return
}
if (-not (Test-Path "$GameDir\A51.exe")) { throw "no A51.exe in $GameDir (give the test copy of the game folder)" }
if (-not $Out) { $Out = Join-Path $GameDir ("hd-test-out-" + (Get-Date -Format "yyyyMMdd-HHmmss")) }
$Out = [System.IO.Path]::GetFullPath($Out)
if (-not $Out.StartsWith($GameDir + "\", [System.StringComparison]::OrdinalIgnoreCase)) { throw "-Out must be inside -GameDir" }
New-Item -ItemType Directory -Force $Out | Out-Null
if (-not (Test-Path "$GameDir\A51.exe.play")) { Copy-Item "$GameDir\A51.exe" "$GameDir\A51.exe.play" }
# the test build's files into the test copy
Copy-Item "$here\pkg\*" $GameDir -Recurse -Force
if ((Test-Path "$GameDir\Config.ini") -and -not (Test-Path "$GameDir\Config.ini.play")) { Copy-Item "$GameDir\Config.ini" "$GameDir\Config.ini.play" }
Set-Content -Path "$GameDir\Config.ini" -Value "AutoCampaign=1" -Encoding Ascii   # starts the campaign by itself, skips logos and movies
# The test must run with the same clean settings as the cloud test: the copy's own co-op settings (players, input
# devices, monitor layout) are put aside (as *.play) and a fresh default is made by the game; -Restore puts them back.
foreach ($c in "a51_coop.cfg","a51_coop_controls.cfg","a51_coop_monitors.cfg") {
  if (Test-Path "$GameDir\$c") { if (-not (Test-Path "$GameDir\$c.play")) { Copy-Item "$GameDir\$c" "$GameDir\$c.play" }; Remove-Item "$GameDir\$c" }
}
# fresh profile and saves like the cloud test (a resumable campaign would start single player): the copy's SAVES folder is put aside
if (Test-Path "$GameDir\SAVES.play") { if (Test-Path "$GameDir\SAVES") { Remove-Item "$GameDir\SAVES" -Recurse -Force } }   # the saves of an earlier test run (the original is SAVES.play)
elseif (Test-Path "$GameDir\SAVES") { Rename-Item "$GameDir\SAVES" "SAVES.play" }
Copy-Item "$here\script.txt" "$Out\script.txt"
Remove-Item "$GameDir\a51_qa_bot.log", "$GameDir\a51_local_coop_probe.log" -ErrorAction SilentlyContinue

$env:A51_DATA_ROOT = $GameDir
$env:A51_QA_SCRIPT = "$Out\script.txt"
$env:A51_QA_MAX_SECONDS = "$MaxSeconds"
$env:A51_QA_WINDOW = $Window
$env:A51_LOCAL_COOP = "4"
$env:A51_COOP_PLAYERS = "4"        # the player count also when a settings file says 2
$env:A51_QA_PADS = "4"             # four virtual pads, whatever real pads are plugged in
Remove-Item Env:A51_COOP_KBM_SEPARATE -ErrorAction SilentlyContinue
$env:A51_COOP_HD = "1"            # every player wears the HD suit of his slot
$env:A51_COOP_HD_DUMP = "1"
$env:A51_COOP_SKIN_DIAG = "1"
if ($BoneCopy) { $env:A51_COOP_BONE_COPY = "1" }
$env:A51_QA_SETUP_SELFTEST = "1"
if ($Level) { $env:A51_QA_LEVEL_ID = $Level }
$env:SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS = "1"

Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class WinCap {
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
  [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
}
"@
[void][WinCap]::SetProcessDPIAware()
function Save-GameWindow($hwnd, $path) {
  $r = New-Object WinCap+RECT
  if (-not [WinCap]::GetClientRect($hwnd, [ref]$r)) { return $false }
  $w = $r.Right - $r.Left; $h = $r.Bottom - $r.Top
  if ($w -lt 64 -or $h -lt 64) { return $false }
  $bmp = New-Object System.Drawing.Bitmap $w, $h
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $hdc = $g.GetHdc()
  $ok = [WinCap]::PrintWindow($hwnd, $hdc, 3)          # PW_CLIENTONLY | PW_RENDERFULLCONTENT: the window's own picture
  $g.ReleaseHdc($hdc)
  $bright = 0
  for ($i = 0; $i -lt 300; $i++) { $c = $bmp.GetPixel(($i * 37) % $w, ($i * 91) % $h); $bright += $c.R + $c.G + $c.B }
  if ((-not $ok) -or ($bright -lt 300 * 12)) {
    # the window's own picture came out empty: copy the window's client rectangle from the screen,
    # only when the game window is in front (nothing else is then in that rectangle)
    if ([WinCap]::GetForegroundWindow() -ne $hwnd) { $g.Dispose(); $bmp.Dispose(); return $false }
    $pt = New-Object WinCap+POINT; [void][WinCap]::ClientToScreen($hwnd, [ref]$pt)
    $g.CopyFromScreen($pt.X, $pt.Y, 0, 0, (New-Object System.Drawing.Size $w, $h))
  }
  $g.Dispose()
  $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
  $bmp.Dispose()
  return $true
}
$p = Start-Process -FilePath "$GameDir\A51.exe" -WorkingDirectory $GameDir -PassThru
"started, pid $($p.Id); pictures of the game window every $ShotEvery s into $Out"
$n = 0; $skipped = 0; $checked = $false; $t0 = Get-Date
while (-not $p.HasExited) {
  Start-Sleep -Seconds $ShotEvery
  $p.Refresh()
  if ((Test-Path "$GameDir\a51_qa_bot.log") -and $p.MainWindowHandle -ne [IntPtr]::Zero) {
    try {
      if (Save-GameWindow $p.MainWindowHandle ("{0}\shot-{1:000}.png" -f $Out, $n)) {
        $wall = (Select-String -Path "$GameDir\a51_qa_bot.log" -Pattern 'wall=(\d+)' -AllMatches | Select-Object -Last 1).Matches | Select-Object -Last 1
        ("{0:000} {1}" -f $n, $wall.Groups[1].Value) | Add-Content "$Out\times.txt"
        $n++
      } else { $skipped++ }
    } catch { "picture failed: $_" }
  }
  if (-not $checked -and ((Get-Date) - $t0).TotalSeconds -gt 90) {
    $checked = $true
    $hd = (Test-Path "$GameDir\a51_local_coop_probe.log") -and (Select-String -Path "$GameDir\a51_local_coop_probe.log" -Pattern "COOP-HD" -Quiet)
    if (-not $hd) {
      "STOP: after 90 s the game log has no COOP-HD lines: the HD suits were not loaded (the game is probably not in 4-player co-op)."
      "Last lines of a51_qa_bot.log:"
      if (Test-Path "$GameDir\a51_qa_bot.log") { Get-Content "$GameDir\a51_qa_bot.log" -Tail 25 }
      "Stopping the game process that was started here."
      Stop-Process -Id $p.Id -Force
      break
    }
  }
  if (((Get-Date) - $t0).TotalSeconds -gt ($MaxSeconds + 240)) { "time limit, stopping the game process that was started here"; Stop-Process -Id $p.Id -Force; break }
}
$p.Refresh(); "exit code $($p.ExitCode)"
"game ended after $([int]((Get-Date) - $t0).TotalSeconds) s, $n pictures ($skipped skipped because the game window was not available)"
foreach ($f in "a51_qa_bot.log", "a51_local_coop_probe.log", "a51_crash.txt") { if (Test-Path "$GameDir\$f") { Copy-Item "$GameDir\$f" $Out -Force } }
"results in $Out  (send a51_local_coop_probe.log, a51_qa_bot.log and the shot-*.png)"
foreach ($v in "A51_DATA_ROOT","A51_QA_SCRIPT","A51_QA_MAX_SECONDS","A51_QA_WINDOW","A51_LOCAL_COOP","A51_COOP_PLAYERS","A51_QA_PADS","A51_COOP_HD","A51_COOP_HD_DUMP","A51_COOP_SKIN_DIAG","A51_COOP_BONE_COPY","A51_QA_SETUP_SELFTEST","SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS","A51_QA_LEVEL_ID") { Remove-Item "Env:$v" -ErrorAction SilentlyContinue }
