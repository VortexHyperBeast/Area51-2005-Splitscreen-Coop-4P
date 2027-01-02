<#
  Online Co-op on one PC: a host and 1 to 3 joining copies of the TEST build, each in its own folder, played by
  the test bot.  Nothing outside the work folder is written; only the copies started here are stopped.

    powershell -ExecutionPolicy Bypass -File Online-Test.ps1 -Game <test copy of the game> [options]

    -Players 1,1,1,1   players on each PC, the host first (up to 4 in all); 1,2 = the joining PC plays splitscreen
    -Level 1040        level number
    -Kind ""           looks = flashlight, mutant, grenade, melee, pause menu; "" = the usual round
    -Minutes 12        stops everything after that time
    -ShotEvery 15      seconds between two series of pictures (0 = none), from the games' own windows only
    -ShotSeries 6      pictures in a series, all copies at the same moment
    -ShotGap 200       ms between two of them
    -Size 800x450      window size of each copy
    -Sound             with sound (off otherwise)
    -Work <folder>     default: <game>\..\online_test  (must be on the same drive as the game)
#>
param(
    [Parameter(Mandatory=$true)][string]$Game,
    [int[]]$Players = @(1,1,1,1),
    [int]$Level = 1040,
    [string]$Kind = "",
    [double]$Minutes = 12,
    [int]$ShotEvery = 15,
    [int]$ShotSeries = 6,
    [int]$ShotGap = 200,
    [string]$Size = "800x450",
    [switch]$Sound,
    [string]$Work = ""
)
$ErrorActionPreference = 'Stop'
$Pkg   = Split-Path -Parent $MyInvocation.MyCommand.Path
$Game  = (Resolve-Path $Game).Path.TrimEnd('\')
if( -not $Work ) { $Work = Join-Path (Split-Path -Parent $Game) 'online_test' }
$Work  = [IO.Path]::GetFullPath($Work)
$Mark  = Join-Path $Work 'online-test-folder.txt'
if( (Test-Path $Work) -and -not (Test-Path $Mark) -and (Get-ChildItem $Work -Force | Select-Object -First 1) ) { throw "$Work exists and was not made by this script" }
if( ($Work + '\').StartsWith($Game + '\', 'OrdinalIgnoreCase') ) { throw "the work folder must not be inside the game folder" }
$Total = ($Players | Measure-Object -Sum).Sum
if( ($Players.Count -lt 2) -or ($Players.Count -gt 4) -or ($Total -gt 4) ) { throw "2 to 4 copies and at most 4 players" }
New-Item -ItemType Directory -Force $Work | Out-Null
Set-Content $Mark "made by Online-Test.ps1"
$Out   = Join-Path $Work ("result_" + (Get-Date -Format 'yyyyMMdd_HHmmss'))
New-Item -ItemType Directory -Force $Out | Out-Null
function Say($t) { Write-Host $t; Add-Content (Join-Path $Out 'result.txt') $t }
function ReadLog($p) {
    if( -not (Test-Path $p) ) { return "" }
    $f = [IO.File]::Open($p, 'Open', 'Read', 'ReadWrite,Delete')
    try { $r = New-Object IO.StreamReader($f); return $r.ReadToEnd() } finally { $f.Dispose() }
}

Add-Type -ReferencedAssemblies System.Drawing @"
using System; using System.Drawing; using System.Drawing.Imaging; using System.Runtime.InteropServices;
public static class OnlineTestWin {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
    [DllImport("user32.dll")] static extern bool GetClientRect( IntPtr w, out RECT r );
    [DllImport("user32.dll")] static extern bool PrintWindow( IntPtr w, IntPtr dc, uint flags );
    [DllImport("user32.dll")] static extern bool SetWindowPos( IntPtr w, IntPtr after, int x, int y, int cx, int cy, uint flags );
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    // no change of size or order, no focus taken
    public static void Move( IntPtr w, int x, int y ) { SetWindowPos( w, IntPtr.Zero, x, y, 0, 0, 0x0001 | 0x0004 | 0x0010 ); }
    // the window's own picture, not the desktop's: also right when something lies over it
    public static Bitmap Shot( IntPtr w ) {
        RECT r; if( !GetClientRect( w, out r ) || r.R < 8 || r.B < 8 ) return null;
        Bitmap b = new Bitmap( r.R, r.B, PixelFormat.Format24bppRgb );
        using( Graphics g = Graphics.FromImage( b ) ) { IntPtr dc = g.GetHdc(); PrintWindow( w, dc, 3 ); g.ReleaseHdc( dc ); }
        return b;
    }
}
"@
[void][OnlineTestWin]::SetProcessDPIAware()

$Roles = @('host','join','join2','join3')[0..($Players.Count - 1)]
$Runs  = @()
$W, $H = $Size.Split('x') | ForEach-Object { [int]$_ }
Say "Online Co-op test: level $Level, players on each copy $($Players -join '+'), kind '$Kind'"
try {
    for( $i = 0; $i -lt $Roles.Count; $i++ ) {
        $Role = $Roles[$i]
        $Dir  = Join-Path $Work $Role
        if( Test-Path $Dir ) { Remove-Item $Dir -Recurse -Force }
        New-Item -ItemType Directory -Force $Dir | Out-Null
        # big game files are linked (the game only reads them), small ones copied; no saves, settings or logs come along
        Get-ChildItem $Game -Recurse -Force -File | ForEach-Object {
            $Rel = $_.FullName.Substring($Game.Length + 1)
            if( ($Rel -match '^(SAVES|_claude|online_test)') -or ($Rel -match '(^|\\)a51_[^\\]*\.(cfg|log|txt)$') -or ($Rel -match '\.(exe|pdb|log)$') -or ($Rel -match 'cache') ) { return }
            $To = Join-Path $Dir $Rel
            New-Item -ItemType Directory -Force (Split-Path -Parent $To) | Out-Null
            if( $_.Length -gt 1MB ) {
                try { New-Item -ItemType HardLink -Path $To -Value $_.FullName -ErrorAction Stop | Out-Null } catch { Copy-Item -LiteralPath $_.FullName $To }
            } else { Copy-Item -LiteralPath $_.FullName $To }
        }
        # the test build over it; never write through a link
        Get-ChildItem (Join-Path $Pkg 'game') -Recurse -File | ForEach-Object {
            $To = Join-Path $Dir $_.FullName.Substring((Join-Path $Pkg 'game').Length + 1)
            New-Item -ItemType Directory -Force (Split-Path -Parent $To) | Out-Null
            if( Test-Path -LiteralPath $To ) { Remove-Item -LiteralPath $To -Force }
            Copy-Item -LiteralPath $_.FullName $To
        }
        Set-Content (Join-Path $Dir 'Config.ini') "AutoCampaign=1" -Encoding Ascii
        Set-Content (Join-Path $Dir 'a51_coop.cfg') "online_name=Tester_$Role" -Encoding Ascii
        $Name = if( $Kind ) { "$Role-$Kind" } else { $Role }
        $Script = Join-Path $Pkg "scripts\$Name-$($Players[$i]).txt"
        if( -not (Test-Path $Script) ) { $Script = Join-Path $Pkg "scripts\$Role-$($Players[$i]).txt" }

        $S = New-Object Diagnostics.ProcessStartInfo
        $S.FileName = Join-Path $Dir 'A51.exe'; $S.WorkingDirectory = $Dir; $S.UseShellExecute = $false
        $E = $S.EnvironmentVariables
        $E['A51_DATA_ROOT'] = $Dir
        $E['A51_QA_SCRIPT'] = $Script
        $E['A51_QA_MAX_SECONDS'] = [string][int]($Minutes * 60)
        $E['A51_QA_WINDOW'] = $Size
        $E['A51_QA_ONLINE'] = $(if( $i ) { 'join' } else { 'host' })
        $E['A51_QA_ONLINE_PLAYERS'] = [string]$Total
        $E['A51_QA_ONLINE_LOBBY'] = [string]$Total        # all meet in the lobby, then the host starts
        $E['A51_QA_ONLINE_ADDR'] = '127.0.0.1'
        $E['A51_QA_ONLINE_LOCAL'] = [string]$Players[$i]
        $E['A51_QA_PADS'] = [string]$Players[$i]
        $E['A51_QA_LEVEL_ID'] = [string]$Level
        $E['A51_QA_SKIP'] = '3000'                        # everybody votes to skip a big movie
        $E['SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS'] = '1'
        if( -not $Sound ) { $E['SDL_AUDIODRIVER'] = 'dummy' }
        $P = [Diagnostics.Process]::Start($S)
        $Runs += New-Object PSObject -Property @{ Role = $Role; Dir = $Dir; P = $P; Placed = $false; X = ($i % 2) * ($W + 16); Y = [int][Math]::Floor($i / 2) * ($H + 40) }
        Say "$Role started"
    }

    $T0 = Get-Date; $Next = $T0.AddSeconds(20); $nSeries = 0; $SawAll = $false; $Gone = $null
    $Jpg = [Drawing.Imaging.ImageFormat]::Jpeg
    while( ((Get-Date) - $T0).TotalMinutes -lt $Minutes ) {
        Start-Sleep -Milliseconds 500
        $Alive = @($Runs | Where-Object { -not $_.P.HasExited })
        if( $Alive.Count -eq 0 ) { break }
        if( $Alive.Count -lt $Runs.Count ) {
            if( -not $Gone ) { $Gone = Get-Date }
            if( ((Get-Date) - $Gone).TotalSeconds -gt 90 ) { Say "one copy ended, the others stopped after 90 s"; break }
        }
        foreach( $R in $Alive ) {
            if( $R.Placed ) { continue }
            $R.P.Refresh()
            if( $R.P.MainWindowHandle -ne [IntPtr]::Zero ) { [OnlineTestWin]::Move($R.P.MainWindowHandle, $R.X, $R.Y); $R.Placed = $true }
        }
        if( ($ShotEvery -gt 0) -and ((Get-Date) -ge $Next) ) {
            $nSeries++
            $List = @()
            for( $k = 0; $k -lt $ShotSeries; $k++ ) {
                $Stamp = (Get-Date).ToString('HHmmss_fff')
                foreach( $R in $Alive ) {
                    if( $R.P.HasExited -or ($R.P.MainWindowHandle -eq [IntPtr]::Zero) ) { continue }
                    $B = [OnlineTestWin]::Shot($R.P.MainWindowHandle)
                    if( $B ) { $List += ,@($B, ("s{0:000}_{1}_{2}_{3}.jpg" -f $nSeries, $k, $Stamp, $R.Role)) }
                }
                Start-Sleep -Milliseconds $ShotGap
            }
            New-Item -ItemType Directory -Force (Join-Path $Out 'shots') | Out-Null
            foreach( $x in $List ) { $x[0].Save((Join-Path $Out "shots\$($x[1])"), $Jpg); $x[0].Dispose() }
            $Next = (Get-Date).AddSeconds($ShotEvery)
        }
    }
}
finally {
    foreach( $R in $Runs ) { if( -not $R.P.HasExited ) { Say "$($R.Role) was still running, stopped"; $R.P.Kill(); [void]$R.P.WaitForExit(10000) } }
}

# what happened
$Ok = $true; $Logs = @(); $Levels = @()
foreach( $R in $Runs ) {
    foreach( $f in 'a51_qa_bot.log','a51_frames.log','a51_crash.txt','a51_local_coop_probe.log' ) {
        if( Test-Path (Join-Path $R.Dir $f) ) { Copy-Item (Join-Path $R.Dir $f) (Join-Path $Out "$($R.Role)-$f") }
    }
    $T = ReadLog (Join-Path $R.Dir 'a51_qa_bot.log')
    $Logs += Join-Path $Out "$($R.Role)-a51_qa_bot.log"
    $Most = 0
    foreach( $m in [regex]::Matches($T, 'online probe .* all (.*)') ) { $n = [regex]::Matches($m.Groups[1].Value, '(^|\s)\d+:-?\d').Count; if( $n -gt $Most ) { $Most = $n } }
    $Lv = @([regex]::Matches($T, 'frames: .*? level=(\d+) (host|joined)') | ForEach-Object { $_.Groups[1].Value } | Select-Object -Unique)
    $Levels += ($Lv -join ',')
    $Crash = Test-Path (Join-Path $R.Dir 'a51_crash.txt')
    $Slow  = [regex]::Matches((ReadLog (Join-Path $R.Dir 'a51_frames.log')), 'SLOW').Count
    Say "$($R.Role): saw $Most of $Total players, level $($Lv -join ','), crashed: $Crash, slow seconds: $Slow, script finished: $($T.Contains('script finished'))"
    if( ($Most -ne $Total) -or $Crash ) { $Ok = $false }
}
if( @($Levels | Select-Object -Unique).Count -ne 1 ) { $Ok = $false; Say "not everybody was in the same level" }
$Py = Get-Command python, py -ErrorAction SilentlyContinue | Where-Object { $_.Source -notmatch 'WindowsApps' } | Select-Object -First 1
if( $Py -and -not $Kind ) { (& $Py.Source -I (Join-Path $Pkg 'coopqa_online.py') score "kind=lobby" @Logs 2>&1) | ForEach-Object { Say "$_" } }
Say "ALL TOGETHER IN ONE LEVEL: $(if( $Ok ) { 'PASS' } else { 'FAIL' })"
Say "results: $Out"
if( -not $Ok ) { exit 1 }
