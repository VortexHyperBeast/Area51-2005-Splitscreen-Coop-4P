<#
  Online Co-op on one PC: a host and 1 to 3 joining copies of the TEST build, each in its own folder, played by
  the test bot.  Nothing outside the work folder is written; only the copies started here are stopped.

    powershell -ExecutionPolicy Bypass -File Online-Test.ps1 -Game <test copy of the game> [options]

    -Tests "1+1+1+1@1040","1+2@1040","1+1@1040:looks"
                       the tests, one after the other: players on each PC (the host first, up to 4 in all) @ level : kind
                       kinds: looks = flashlight, mutant, grenade, melee, pause menu; pictures = all copies show the same view at the same moment;
                       leave = the host is down, a joining copy's window is closed; then (three copies) the host's, with player 3 down;
                       npc = everybody goes to the characters one after the other, later to enemies and fights; a test camera 2 to 3 m beside one
                       of them shows him in the first view of every copy (1000 for talking, 1020 for the fight, about 6 minutes);
                       team = that camera stands beside one player after the other, who walks, strafes, crouches, fires, reloads, hits, jumps
                       (1+2, best in 1040).  Both take pictures every 5 s, the same moment in all copies, and write pictures.txt (what each
                       picture shows, by the time in its name) and compare-join.txt (every animation against the host), without Python;
                       long = walks, fights and changes levels until -Minutes is over; turret; none = the usual round
                       3@1040 = the host alone with 3 players on his PC, online, nobody joins: what the online part costs
                       3@1040:plain = the same walk, window and settings in plain splitscreen, to compare with it (use -ShotEvery 0 for both)
    -Minutes 12        time limit of each test
    -LevelMinutes 5    time limit until everybody is in the level
    -StuckSeconds 90   a copy whose log or picture stands still that long is stuck: its evidence is saved, a joining
                       copy is started again once (and joins the running game), a stuck host ends the test
    -ShotEvery 15      seconds between two series of pictures (0 = none), from the games' own windows only
    -ShotSeries 6      pictures in a series, all copies at the same moment
    -ShotGap 200       ms between two of them
    -Size 800x450      window size of each copy (default: two copies side by side over the whole height,
                       three or four in quarters)
    -Slow              for a handheld or another weak PC: windows of 640x360, low graphics, at most 60 pictures a second,
                       and longer limits (25, 12 and 240 above, pictures every 30 s) unless they are given
    -Sound             with sound (off otherwise)
    -Work <folder>     default: <game>\..\online_test  (must be on the same drive as the game)
#>
param(
    [Parameter(Mandatory=$true)][string]$Game,
    [string[]]$Tests = @('1+2@1040','1+1+1+1@1040','2+1+1@1040','2+2@1040','1+3@1040','3+1@1040','1+1@1040:looks','1+1@1040:pictures','1+1+1@1040:leave'),
    [double]$Minutes = 12,
    [double]$LevelMinutes = 5,
    [int]$StuckSeconds = 90,
    [int]$ShotEvery = 15,
    [int]$ShotSeries = 6,
    [int]$ShotGap = 200,
    [string]$Size = "",
    [switch]$Slow,
    [switch]$Sound,
    [string]$Work = ""
)
$ErrorActionPreference = 'Stop'
if( $Slow ) {
    if( -not $PSBoundParameters.ContainsKey('Minutes') )      { $Minutes = 25 }
    if( -not $PSBoundParameters.ContainsKey('LevelMinutes') ) { $LevelMinutes = 12 }
    if( -not $PSBoundParameters.ContainsKey('StuckSeconds') ) { $StuckSeconds = 240 }
    if( -not $PSBoundParameters.ContainsKey('ShotEvery') )    { $ShotEvery = 30 }
    if( -not $Size ) { $Size = '640x360' }
}
$Pkg   = Split-Path -Parent $MyInvocation.MyCommand.Path
$Game  = (Resolve-Path $Game).Path.TrimEnd('\')
if( -not $Work ) { $Work = Join-Path (Split-Path -Parent $Game) 'online_test' }
$Work  = [IO.Path]::GetFullPath($Work)
$Mark  = Join-Path $Work 'online-test-folder.txt'
if( (Test-Path $Work) -and -not (Test-Path $Mark) -and (Get-ChildItem $Work -Force | Select-Object -First 1) ) { throw "$Work exists and was not made by this script" }
if( ($Work + '\').StartsWith($Game + '\', 'OrdinalIgnoreCase') ) { throw "the work folder must not be inside the game folder" }
$Tests = @($Tests | ForEach-Object { $_ -split ',' } | Where-Object { $_ })      # -File hands a list over as one text
$Plan  = @(foreach( $t in $Tests ) {
    if( $t -notmatch '^([1-4](?:\+[1-4]){0,3})@(\d{4})(?::(\w+))?$' ) { throw "a test looks like 1+2@1040, 1+1@1040:looks or 3@1040 (one copy alone), not '$t'" }
    $n = @($Matches[1].Split('+') | ForEach-Object { [int]$_ })
    if( ($n | Measure-Object -Sum).Sum -gt 4 ) { throw "at most 4 players: '$t'" }
    if( ($Matches[3] -eq 'plain') -and ($n.Count -ne 1) ) { throw "plain splitscreen is one copy: 3@1040:plain, not '$t'" }
    New-Object PSObject -Property @{ Name = ($t -replace '[@:]', '_'); Players = $n; Level = $Matches[2]; Kind = [string]$Matches[3] }
})
$OnWindows = [IO.Path]::DirectorySeparatorChar -eq '\'
New-Item -ItemType Directory -Force $Work | Out-Null
Set-Content $Mark "made by Online-Test.ps1"
$Out   = Join-Path $Work ("result_" + (Get-Date -Format 'yyyyMMdd_HHmmss'))
New-Item -ItemType Directory -Force $Out | Out-Null
$All   = $Out
function Say($t) { Write-Host $t; Add-Content (Join-Path $All 'result.txt') $t }
function ReadLog($p) {
    if( -not (Test-Path $p) ) { return "" }
    $f = [IO.File]::Open($p, 'Open', 'Read', 'ReadWrite,Delete')
    try { $r = New-Object IO.StreamReader($f); return $r.ReadToEnd() } finally { $f.Dispose() }
}

if( $OnWindows ) {
Add-Type -ReferencedAssemblies System.Drawing @"
using System; using System.Drawing; using System.Drawing.Imaging; using System.Runtime.InteropServices;
public static class OnlineTestWin {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
    [DllImport("user32.dll")] static extern bool GetClientRect( IntPtr w, out RECT r );
    [DllImport("user32.dll")] static extern bool PrintWindow( IntPtr w, IntPtr dc, uint flags );
    [DllImport("user32.dll")] static extern bool SetWindowPos( IntPtr w, IntPtr after, int x, int y, int cx, int cy, uint flags );
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern int GetSystemMetrics( int i );
    // no change of size or order, no focus taken
    public static void Move( IntPtr w, int x, int y ) { SetWindowPos( w, IntPtr.Zero, x, y, 0, 0, 0x0001 | 0x0004 | 0x0010 ); }
    // the window's own picture, not the desktop's: also right when something lies over it
    public static Bitmap Shot( IntPtr w ) {
        RECT r; if( !GetClientRect( w, out r ) || r.R < 8 || r.B < 8 ) return null;
        Bitmap b = new Bitmap( r.R, r.B, PixelFormat.Format24bppRgb );
        using( Graphics g = Graphics.FromImage( b ) ) { IntPtr dc = g.GetHdc(); PrintWindow( w, dc, 3 ); g.ReleaseHdc( dc ); }
        return b;
    }
    public static void Save( Bitmap b, string file ) { b.Save( file, ImageFormat.Jpeg ); b.Dispose(); }
    // some hundred points, to see whether the picture still changes
    public static string Points( IntPtr w ) {
        Bitmap b = Shot( w ); if( b == null ) return "";
        System.Text.StringBuilder t = new System.Text.StringBuilder();
        for( int y = 4; y < b.Height; y += Math.Max( 1, b.Height / 18 ) ) for( int x = 4; x < b.Width; x += Math.Max( 1, b.Width / 32 ) ) t.Append( b.GetPixel( x, y ).ToArgb() );
        b.Dispose(); return t.ToString();
    }
}
"@
[void][OnlineTestWin]::SetProcessDPIAware()
}
function WindowOf($R) { if( -not $OnWindows -or $R.P.HasExited ) { return [IntPtr]::Zero }; $R.P.Refresh(); return $R.P.MainWindowHandle }
function Snap($R, $File) {
    $h = WindowOf $R
    if( $h -eq [IntPtr]::Zero ) { return }
    $b = [OnlineTestWin]::Shot($h)
    if( $b ) { New-Item -ItemType Directory -Force (Split-Path -Parent $File) | Out-Null; [OnlineTestWin]::Save($b, $File) }
}
# a few hundred points of the picture, to see whether it still changes
function Look($R) {
    $h = WindowOf $R
    if( $h -eq [IntPtr]::Zero ) { return '' }
    return [OnlineTestWin]::Points($h)
}


#  One copy's folder, new for each test.
function Prepare($Role) {
    $Dir = Join-Path $Work $Role
    if( Test-Path $Dir ) { Remove-Item $Dir -Recurse -Force }
    New-Item -ItemType Directory -Force $Dir | Out-Null
    # big game files are linked (the game only reads them), small ones copied; no saves, settings or logs come along
    Get-ChildItem $Game -Recurse -Force -File | ForEach-Object {
        $Rel = $_.FullName.Substring($Game.Length + 1)
        if( ($Rel -match '^(SAVES|_claude|online_test)') -or ($Rel -match '(^|[\\/])a51_[^\\/]*\.(cfg|log|txt)$') -or ($Rel -match '\.(exe|pdb|log)$') -or ($Rel -match 'cache') ) { return }
        $To = Join-Path $Dir $Rel
        New-Item -ItemType Directory -Force (Split-Path -Parent $To) | Out-Null
        if( $_.Length -gt 1MB ) {
            try { New-Item -ItemType HardLink -Path $To -Value $_.FullName -ErrorAction Stop | Out-Null } catch { Copy-Item -LiteralPath $_.FullName $To }
        } else { Copy-Item -LiteralPath $_.FullName $To }
    }
    # the test build over it; never write through a link
    $Build = Join-Path $Pkg 'game'
    Get-ChildItem $Build -Recurse -File | ForEach-Object {
        $To = Join-Path $Dir $_.FullName.Substring($Build.Length + 1)
        New-Item -ItemType Directory -Force (Split-Path -Parent $To) | Out-Null
        if( Test-Path -LiteralPath $To ) { Remove-Item -LiteralPath $To -Force }
        Copy-Item -LiteralPath $_.FullName $To
    }
    Set-Content (Join-Path $Dir 'Config.ini') "AutoCampaign=1" -Encoding Ascii
    Set-Content (Join-Path $Dir 'a51_coop.cfg') "online_name=Tester_$Role" -Encoding Ascii
    return $Dir
}

#  Starts it, or starts it again ($Again: joins the running game, without the lobby).
function Launch($R, $Test, $Total, $Again) {
    $n = $Test.Players[$R.Index]
    $Script = Join-Path (Join-Path $Pkg 'scripts') "$($R.Role)-$($Test.Kind)-$n.txt"
    if( -not $Test.Kind -or -not (Test-Path $Script) ) { $Script = Join-Path (Join-Path $Pkg 'scripts') "$($R.Role)-$n.txt" }
    $S = New-Object Diagnostics.ProcessStartInfo
    $S.FileName = Join-Path $R.Dir 'A51.exe'; $S.WorkingDirectory = $R.Dir; $S.UseShellExecute = $false
    $E = $S.EnvironmentVariables
    $E['A51_DATA_ROOT'] = $R.Dir
    $E['A51_QA_SCRIPT'] = $Script
    $E['A51_QA_MAX_SECONDS'] = [string][int]($Minutes * 60)
    $E['A51_QA_WINDOW'] = $R.Size
    if( $Slow ) { $E['A51_QA_LOW'] = '1' }
    if( $Test.Kind -eq 'plain' ) { $E['A51_LOCAL_COOP'] = [string]$n }
    else {
    $E['A51_QA_ONLINE'] = $(if( $R.Index ) { 'join' } else { 'host' })
    $E['A51_QA_ONLINE_PLAYERS'] = [string]$Total
    if( -not $Again -and ($Test.Players.Count -gt 1) ) { $E['A51_QA_ONLINE_LOBBY'] = [string]$Total }        # all meet in the lobby, then the host starts
    if( -not $R.Index ) { $E['A51_QA_ONLINE_ALONE'] = '300' }               # waits for a joining copy that is started again
    $E['A51_QA_ONLINE_ADDR'] = '127.0.0.1'
    $E['A51_QA_ONLINE_LOCAL'] = [string]$n
    }
    $E['A51_QA_PADS'] = [string]$n
    if( $Test.Kind -in 'npc','team' ) { $E['A51_QA_WATCH'] = '5' }
    if( $Test.Kind -eq 'pictures' ) { $E['A51_QA_MEET'] = [string]$ShotEvery }      # all see the host's view while the pictures are taken
    if( $Test.Kind -eq 'leave' ) { $E['A51_COOP_BLEEDOUT'] = '60' }
    $E['A51_QA_LEVEL_ID'] = $Test.Level
    $E['A51_QA_SKIP'] = '3000'                                              # everybody votes to skip a big movie
    $E['SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS'] = '1'
    if( -not $Sound ) { $E['SDL_AUDIODRIVER'] = 'dummy' }
    $R.P = [Diagnostics.Process]::Start($S)
    $R.Placed = $false; $R.LogSize = -1; $R.LogAt = Get-Date; $R.Clock = ''; $R.ClockAt = Get-Date; $R.Picture = ''; $R.PictureAt = Get-Date
    $R.InLevel = $false; $R.StartedAt = Get-Date
}

#  Why this copy counts as stuck, or nothing.
function Stuck($R, $Plain) {
    $Now  = Get-Date
    $File = Join-Path $R.Dir 'a51_qa_bot.log'
    $Size = if( Test-Path $File ) { (Get-Item $File).Length } else { 0 }
    if( $Size -ne $R.LogSize ) {
        $R.LogSize = $Size; $R.LogAt = $Now
        $Text = ReadLog $File
        $Tail = $Text.Substring([Math]::Max(0, $Text.Length - 6000))
        $q = [regex]::Matches($Tail, ' qt=(-?\d+)')
        $c = if( $q.Count ) { $q[$q.Count - 1].Groups[1].Value } else { '' }
        if( $c -ne $R.Clock ) { $R.Clock = $c; $R.ClockAt = $Now }
        if( -not $R.InLevel -and ($Text.Contains('online probe') -or ($Plain -and ($Text -match ' qt=\d'))) ) { $R.InLevel = $true; $R.PictureAt = $Now; $R.ClockAt = $Now }
    }
    # the game writes a line every 5 s from its main loop, also in menus; a level may load for longer
    $Limit = if( $R.InLevel ) { $StuckSeconds } else { [Math]::Max($StuckSeconds, 180) }
    if( ($Now - $R.LogAt).TotalSeconds -gt $Limit ) { return "its log stands still for $Limit s" }
    if( $R.InLevel ) {
        $v = Look $R
        if( $v -and ($v -ne $R.Picture) ) { $R.Picture = $v; $R.PictureAt = $Now }
        if( $v -and (($Now - $R.PictureAt).TotalSeconds -gt $StuckSeconds) ) { return "its picture stands still for $StuckSeconds s" }
        # the test's clock stands still while a level loads or a movie plays
        if( ($Now - $R.ClockAt).TotalSeconds -gt (2 * $StuckSeconds) ) { return "its game clock stands still at $($R.Clock) for $(2 * $StuckSeconds) s" }
    }
    elseif( ($Now - $R.StartedAt).TotalMinutes -gt $LevelMinutes ) { return "not in the level after $LevelMinutes minutes" }
    return ''
}

function Evidence($Runs, $Dir) {
    New-Item -ItemType Directory -Force $Dir | Out-Null
    foreach( $R in $Runs ) {
        Snap $R (Join-Path $Dir "$($R.Role).jpg")
        foreach( $f in 'a51_qa_bot.log','a51_frames.log','a51_online.log','a51_crash.txt','a51_crash.dmp' ) { if( Test-Path (Join-Path $R.Dir $f) ) { Copy-Item (Join-Path $R.Dir $f) (Join-Path $Dir "$($R.Role)-$f") } }
        if( -not $R.P.HasExited ) { Add-Content (Join-Path $Dir 'state.txt') "$($R.Role): responding=$($R.P.Responding) processor time=$([int]$R.P.TotalProcessorTime.TotalSeconds) s memory=$([int]($R.P.WorkingSet64 / 1MB)) MB" }
    }
}
function Stop-Copy($R) { if( $R.P -and -not $R.P.HasExited ) { $R.P.Kill(); [void]$R.P.WaitForExit(10000) } }

#  Closes the window like a player would, so that the log is complete.
function Close-Copy($R) {
    if( $R.P -and -not $R.P.HasExited ) { [void]$R.P.CloseMainWindow(); [void]$R.P.WaitForExit(15000) }
    Stop-Copy $R
}

function Run-Test($Test) {
    $Out   = Join-Path $All $Test.Name
    New-Item -ItemType Directory -Force $Out | Out-Null
    $Total = ($Test.Players | Measure-Object -Sum).Sum
    $Roles = @('host','join','join2','join3')
    $Cols = 2; $Rows = if( $Test.Players.Count -eq 2 ) { 1 } else { 2 }
    if( $Size ) { $W, $H = $Size.Split('x') | ForEach-Object { [int]$_ } }
    else {
        $W = 1600; $H = 900
        if( $OnWindows ) { $W = [OnlineTestWin]::GetSystemMetrics(16); $H = [OnlineTestWin]::GetSystemMetrics(17) }      # the desktop without the taskbar
        $W = [Math]::Max( 640, [int][Math]::Floor( $W / $Cols ) - 16 ); $H = [Math]::Max( 360, [int][Math]::Floor( $H / $Rows ) - 24 )
    }
    $Runs  = @(); $Notes = @(); $nSeries = 0; $Ok = $true; $nFail = 0
    Say ""; Say "== $($Test.Name)"
    try {
        for( $i = 0; $i -lt $Test.Players.Count; $i++ ) {
            $R = New-Object PSObject -Property @{ Role = $Roles[$i]; Index = $i; Dir = (Prepare $Roles[$i]); P = $null; Placed = $false; LogSize = -1; LogAt = $null; Clock = ''; ClockAt = $null
                Picture = ''; PictureAt = $null; InLevel = $false; StartedAt = $null; Again = 0; X = ($i % $Cols) * ($W + 16); Y = [int][Math]::Floor($i / $Cols) * ($H + 36); Size = "${W}x$H" }
            $Runs += $R
        }
        foreach( $R in $Runs ) { Launch $R $Test $Total $false }
        $T0 = Get-Date; $Next = $T0.AddSeconds(20); $Check = $T0; $Gone = $null; $End = ''
        while( -not $End ) {
            Start-Sleep -Milliseconds 500
            if( ((Get-Date) - $T0).TotalMinutes -ge $Minutes ) { $End = "time limit of $Minutes minutes"; break }
            $Alive = @($Runs | Where-Object { -not $_.P.HasExited })
            if( $Alive.Count -eq 0 ) { break }
            if( $Alive.Count -lt $Runs.Count ) {
                if( -not $Gone ) { $Gone = Get-Date }
                if( ($Test.Kind -ne 'leave') -and ($Alive.Count -eq 1) -and ($Alive[0].Index -eq 0) -and (((Get-Date) - $Gone).TotalSeconds -gt 15) ) {
                    Close-Copy $Alive[0]; Say 'all joined copies are through, the host was closed'; break
                }
                if( ((Get-Date) - $Gone).TotalSeconds -gt $(if( $Test.Kind -eq 'leave' ) { 100 } else { 45 }) ) { if( $Test.Kind -eq 'leave' ) { Say 'seen enough' } else { $End = 'the others went on for 45 s after one copy had ended' }; break }
            }
            foreach( $R in $Alive ) {
                if( $R.Placed ) { continue }
                $h = WindowOf $R
                if( $h -ne [IntPtr]::Zero ) { [OnlineTestWin]::Move($h, $R.X, $R.Y); $R.Placed = $true }
            }
            if( (Get-Date) -ge $Check ) {
                $Check = (Get-Date).AddSeconds(5)
                foreach( $R in $Alive ) {
                    $Why = Stuck $R ($Test.Kind -eq 'plain')
                    if( -not $Why ) { continue }
                    $Ok = $false
                    $n  = @(Get-ChildItem $Out -Directory -Filter 'stuck*').Count + 1
                    Say "STUCK: $($R.Role), $Why (evidence: $($Test.Name)\stuck$n)"
                    Evidence $Runs (Join-Path $Out "stuck$n")
                    Stop-Copy $R
                    # before the level there is no running game to join
                    if( ($R.Index -eq 0) -or ($R.Again -gt 0) -or -not $Runs[0].InLevel ) { $End = "$($R.Role) was stuck"; break }
                    $R.Again++
                    foreach( $f in 'a51_qa_bot.log','a51_frames.log','a51_online.log' ) { Remove-Item (Join-Path $R.Dir $f) -ErrorAction SilentlyContinue }
                    Launch $R $Test $Total $true
                    Say "$($R.Role) started again, joins the running game"
                }
                if( $End ) { break }
            }
            if( ($ShotEvery -gt 0) -and ((Get-Date) -ge $Next) -and $OnWindows ) {
                if( $Test.Kind -in 'pictures','npc','team' ) {
                    # the same moment by the clock as in the game (QaMeet, TickWatch), 1.3 to 3.3 s after each full step
                    $Phase = [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds() % (1000 * $(if( $Test.Kind -eq 'pictures' ) { $ShotEvery } else { 5 }))
                    if( ($Phase -lt 1300) -or ($Phase -gt 2300) ) { continue }
                }
                $nSeries++
                $List = @()
                for( $k = 0; $k -lt $ShotSeries; $k++ ) {
                    $Stamp = (Get-Date).ToString('HHmmss_fff')
                    foreach( $R in $Alive ) {
                        $h = WindowOf $R
                        if( $h -eq [IntPtr]::Zero ) { continue }
                        $B = [OnlineTestWin]::Shot($h)
                        if( $B ) { $List += ,@($B, ("s{0:000}_{1}_{2}_{3}.jpg" -f $nSeries, $k, $Stamp, $R.Role)) }
                    }
                    Start-Sleep -Milliseconds $ShotGap
                }
                New-Item -ItemType Directory -Force (Join-Path $Out 'shots') | Out-Null
                foreach( $x in $List ) { [OnlineTestWin]::Save($x[0], (Join-Path $Out "shots\$($x[1])")) }
                $Next = (Get-Date).AddSeconds( $(if( $Test.Kind -eq 'pictures' ) { 4 } elseif( $Test.Kind -in 'npc','team' ) { 1.5 } else { $ShotEvery }) )
            }
        }
        if( $End ) { Say "ended: $End" }
    }
    finally { foreach( $R in $Runs ) { Stop-Copy $R } }

    # what happened
    $Logs = @(); $Levels = @()
    foreach( $R in $Runs ) {
        foreach( $f in 'a51_qa_bot.log','a51_frames.log','a51_online.log','a51_crash.txt','a51_crash.dmp','a51_local_coop_probe.log' ) {
            if( Test-Path (Join-Path $R.Dir $f) ) { Copy-Item (Join-Path $R.Dir $f) (Join-Path $Out "$($R.Role)-$f") }
        }
        $T = ReadLog (Join-Path $R.Dir 'a51_qa_bot.log')
        $Logs += Join-Path $Out "$($R.Role)-a51_qa_bot.log"
        $Most = 0
        foreach( $m in [regex]::Matches($T, 'online probe .* all (.*)') ) { $n = [regex]::Matches($m.Groups[1].Value, '(^|\s)\d+:-?\d').Count; if( $n -gt $Most ) { $Most = $n } }
        # a line every 5 seconds says the level (a51_frames.log has lines for slow moments only)
        $Lv = @([regex]::Matches((ReadLog (Join-Path $R.Dir 'a51_online.log')), 'level (\d+), \d+ characters') | ForEach-Object { $_.Groups[1].Value } | Select-Object -Unique) -join ','
        $Levels += $Lv
        $Crash = Test-Path (Join-Path $R.Dir 'a51_crash.txt')
        $Slow  = [regex]::Matches((ReadLog (Join-Path $R.Dir 'a51_frames.log')), 'SLOW').Count
        Say "$($R.Role): saw $Most of $Total players, level $Lv, crashed: $Crash, slow seconds: $Slow, script finished: $($T.Contains('script finished'))"
        if( (($Most -ne $Total) -and ($Test.Kind -ne 'plain')) -or $Crash ) { $Ok = $false }
    }
    # the time may be over while somebody still loads the host's newest level
    $Before = if( $Levels[0].Contains(',') ) { $Levels[0].Substring(0, $Levels[0].LastIndexOf(',')) } else { $Levels[0] }
    if( @($Levels | Where-Object { ($_ -ne $Levels[0]) -and -not ($End -and ($_ -eq $Before)) }).Count ) { $Ok = $false; Say "not everybody was in the same level" }
    $Py = Get-Command python, py -ErrorAction SilentlyContinue | Where-Object { $_.Source -notmatch 'WindowsApps' } | Select-Object -First 1
    # one copy alone has nobody to compare with
    if( $Py -and ($Logs.Count -gt 1) -and ($Test.Kind -in '','leave','npc','team') ) { (& $Py.Source -I (Join-Path $Pkg 'coopqa_online.py') score "kind=$(if( $Test.Kind ) { $Test.Kind } else { 'lobby' })" @Logs 2>&1) | ForEach-Object { Say "  $_"; if( "$_" -match '^\s*FAIL ' ) { $nFail++ } } }
    $Compare = Join-Path $Pkg 'Compare-Logs.ps1'
    for( $i = 1; (Test-Path $Compare) -and ($i -lt $Logs.Count) -and ($Test.Kind -in 'pictures','npc','team'); $i++ ) {
        $Role = $Runs[$i].Role
        try {
            & $Compare $Logs[0] $Logs[$i] -Out (Join-Path $Out "compare-$Role.txt") -Pictures (Join-Path $Out $(if( $i -eq 1 ) { 'pictures.txt' } else { "pictures-$Role.txt" })) -Every $(if( $Test.Kind -eq 'pictures' ) { $ShotEvery } else { 5 }) |
                Where-Object { $_ -match '^(PASS|FAIL) ' } | ForEach-Object { Say "  ${Role}: $_"; if( $_ -match '^FAIL' ) { $nFail++ } }
        } catch { Say "  ${Role}: the logs could not be compared: $($_.Exception.Message)" }
    }
    Say "$($Test.Name), all together in one level and nothing stuck: $(if( $Ok ) { 'PASS' } else { 'FAIL' })"
    $script:Summary += "$($Test.Name): $(if( $Ok ) { 'PASS' } else { 'FAIL' })$(if( $nFail ) { ", $nFail of the checks failed" })"
    if( -not $Ok ) { $script:Bad++ }
}

$Summary = @(); $Bad = 0
foreach( $Test in $Plan ) {
    try { Run-Test $Test }
    catch { $Bad++; $Summary += "$($Test.Name): FAIL ($($_.Exception.Message))"; Say "the script failed in this test: $($_.Exception.Message) at $($_.InvocationInfo.ScriptLineNumber)" }
}
Say ""; Say "SUMMARY"; $Summary | ForEach-Object { Say $_ }
Say "results: $All"
if( $Bad ) { exit 1 }
