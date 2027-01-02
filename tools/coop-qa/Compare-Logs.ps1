<#
  What the joining copy showed against the host, from the two a51_qa_bot.log files, without Python: each
  character and player by number, every tenth of a second by the clock (give or take 0.3 s), then the
  places, then a list of what each picture shows.  The same rules as coopqa_online.py watch.
    powershell -ExecutionPolicy Bypass -File Compare-Logs.ps1 host-a51_qa_bot.log join-a51_qa_bot.log [-Out compare.txt] [-Pictures pictures.txt]
#>
param( [Parameter(Mandatory=$true)][string]$HostLog, [Parameter(Mandatory=$true)][string]$JoinLog, [string]$Out = '', [string]$Pictures = '', [int]$Slack = 300, [int]$Every = 5 )
$ErrorActionPreference = 'Stop'
$Inv = [Globalization.CultureInfo]::InvariantCulture
# first rule that fits
$Kinds = @( @('die','DEATH|DIE|DYING|RAGDOLL'), @('hit','PAIN|HIT|FLINCH|STAGGER|KNOCK'), @('melee','MELEE|PUNCH|KICK|BITE|CLAW'), @('reload','RELOAD'),
            @('shoot','SHOOT|FIRE|THROW|GRENADE'), @('jump','JUMP|LEAP|LAND|FALL'), @('crouch','CROUCH|DUCK|COVER'), @('strafe','(MOVE_|STRAFE_?)(LEFT|RIGHT)'),
            @('run','RUN\w*(MOVE|FORWARD|BACK)|CHARGE|SPRINT'), @('walk','WALK\w*(MOVE|FORWARD|BACK)|^MOVE'), @('turn','TURN'),
            @('aim','AIM|ALERT|COMBAT'), @('stand','IDLE|STAND|BIND'), @('talk or scene','.') )
$KindOf = @{}
function Kind($a) {
    if( -not $KindOf.ContainsKey($a) ) { foreach( $k in $Kinds ) { if( $a -match $k[1] ) { $KindOf[$a] = $k[0]; break } } }
    return $KindOf[$a]
}
function Hour($ms) { return ([DateTimeOffset]::FromUnixTimeMilliseconds([long]$ms)).ToString('HH:mm:ss') + ' UTC' }

#  Per level: who -> list of (ms, animation), who -> list of (ms, x, y, z, health)
function Read-Copy($File) {
    $Rx   = New-Object regex '^wall=(\d+) .*? (enemy|player) anim (\d+) (\S+) (.+?) alive='
    $Pos  = New-Object regex ' (\d+):\d:(-?\d+),(-?\d+),(-?\d+):(\d+):\d+'
    $Pl   = New-Object regex ' (\d):(-?\d+),(-?\d+),(-?\d+):'
    $Levels = New-Object Collections.ArrayList; $L = $null; $Off = $null; $Pics = @{}; $Skip = @{}; $Before = [long]0; $Done = New-Object Collections.ArrayList
    $f = [IO.File]::Open((Resolve-Path $File).ProviderPath, 'Open', 'Read', 'ReadWrite,Delete'); $r = New-Object IO.StreamReader($f)
    try { while( $null -ne ($Line = $r.ReadLine()) ) {
        # half seconds not compared: while a copy stands still (loads), and while a player watches a scene, where nobody sees him
        $k = $Line.IndexOf(' ')
        if( $Line.StartsWith('wall=') -and ($k -gt 5) ) {
            $w = [long]$Line.Substring(5, $k - 5)
            if( $Before -and ($w - $Before -gt 1000) -and ($null -ne $Off) ) { for( $q = [Math]::Floor(($Before + $Off) / 500); $q -lt [Math]::Floor(($w + $Off) / 500) + 4; $q++ ) { $Skip["_$q"] = 1 } }
            $Before = $w
            if( $Line.Contains(' story t=') -and ($null -ne $Off) -and ($Line -match ' player=(\d+) .*cinema=1') ) { $c = [Math]::Floor(($w + $Off) / 500); for( $q = $c - 6; $q -lt $c + 7; $q++ ) { $Skip["p$($Matches[1])_$q"] = 1 } }
        }
        if( $Line.Contains('enemy anims: new level') -and ($Line -match '^wall=(\d+) .*unix=(\d+)') ) {
            if( $null -eq $Off ) { $Off = [long]$Matches[2] - [long]$Matches[1] }
            $L = @{ Anim = @{}; Place = @{}; Dead = @{} }; [void]$Levels.Add($L); continue
        }
        if( $null -eq $L ) { continue }
        if( $Line.Contains(' anim ') ) {
            $m = $Rx.Match($Line)
            if( $m.Success ) {
                $w = if( $m.Groups[2].Value -eq 'enemy' ) { $m.Groups[3].Value + ' ' + $m.Groups[4].Value } else { 'p' + $m.Groups[3].Value }
                if( -not $L.Anim.ContainsKey($w) ) { $L.Anim[$w] = New-Object Collections.ArrayList }
                [void]$L.Anim[$w].Add( @(([long]$m.Groups[1].Value + $Off), $m.Groups[5].Value) )
            }
        }
        elseif( $Line -match '^wall=(\d+) .* enemy (\d+) dies here$' ) { $L.Dead[$Matches[2]] = [long]$Matches[1] + $Off }
        elseif( $Line.Contains(' online world t=') -or $Line.Contains(' online probe t=') ) {
            $World = $Line.Contains(' online world t='); $t = [long][regex]::Match($Line, '^wall=(\d+)').Groups[1].Value + $Off
            foreach( $m in $(if( $World ) { $Pos.Matches($Line) } else { $i = $Line.IndexOf(' all '); if( $i -ge 0 ) { $Pl.Matches($Line.Substring($i)) } }) ) {
                $w = if( $World ) { $m.Groups[1].Value } else { 'p' + $m.Groups[1].Value }
                if( -not $L.Place.ContainsKey($w) ) { $L.Place[$w] = New-Object Collections.ArrayList }
                [void]$L.Place[$w].Add( @($t, [int]$m.Groups[2].Value, [int]$m.Groups[3].Value, [int]$m.Groups[4].Value, $(if( $World ) { [int]$m.Groups[5].Value } else { 1 })) )
            }
        }
        elseif( $Line -match ' picture (\d+): (watches .*|level=.*|\S.*? \d+ at .*)$' ) {
            $n = [long]$Matches[1]; if( -not $Pics.ContainsKey($n) ) { $Pics[$n] = New-Object Collections.ArrayList }
            [void]$Pics[$n].Add($Matches[2])
        }
        elseif( $Line -match '^wall=(\d+) \S+ (pad \d \w+ = -?[1-9]\d*|command (?!scan)\w+|online look: .*|watch: .*)' ) { [void]$Done.Add( @(([long]$Matches[1] + $Off), $Matches[2]) ) }
    } } finally { $r.Dispose(); $f.Dispose() }
    return @{ Levels = @($Levels | Where-Object { $_.Anim.Count }); Pics = $Pics; Done = $Done; Skip = $Skip }
}
#  When he was last seen alive, 0 if never
function Alive($Level, $Who) {
    if( -not $Level.Place.ContainsKey($Who) ) { return 0 }
    $p = $Level.Place[$Who]
    for( $i = $p.Count - 1; $i -ge 0; $i-- ) { if( $p[$i][4] -gt 0 ) { return $p[$i][0] } }
    return 0
}
function Dist($a, $b) { $x = $a[1] - $b[1]; $y = $a[2] - $b[2]; $z = $a[3] - $b[3]; return [Math]::Sqrt($x * $x + $y * $y + $z * $z) }

$H = Read-Copy $HostLog; $C = Read-Copy $JoinLog
$Rows = @{}; $Pairs = @{}; $Far = 0; $nPlace = 0; $FarWho = @{}; $Died = 0; $DiedOff = 0; $Lost = New-Object Collections.ArrayList; $Text = New-Object Collections.ArrayList
for( $n = 0; $n -lt [Math]::Min($H.Levels.Count, $C.Levels.Count); $n++ ) {
    $A = $H.Levels[$n]; $B = $C.Levels[$n]; $End = [long]::MaxValue
    foreach( $x in $A, $B ) {
        $Src = if( $x.Place.Count ) { $x.Place } else { $x.Anim }; $Last = 0
        foreach( $v in $Src.Values ) { if( $v[$v.Count - 1][0] -gt $Last ) { $Last = $v[$v.Count - 1][0] } }
        if( $Last -lt $End ) { $End = $Last }
    }
    foreach( $Who in $A.Anim.Keys ) {
        if( -not $B.Anim.ContainsKey($Who) ) { continue }
        $a1 = $A.Anim[$Who]; $b1 = $B.Anim[$Who]
        $Group = if( $Who -match '^p\d+$' ) { 'players' } else { 'characters' }
        if( -not $Rows.ContainsKey($Group) ) { $Rows[$Group] = @{} }
        $G = $Rows[$Group]
        foreach( $e in $a1 ) { $k = Kind $e[1]; if( -not $G.ContainsKey($k) ) { $G[$k] = @(0, 0, 0, 0, '') }; if( $e[0] -gt $b1[0][0] ) { $G[$k][0]++ } }
        $Id = $Who.Split(' ')[0]; $Stop = $End
        foreach( $x in $A, $B ) { $z = Alive $x $Id; if( $z -and ($z -lt $Stop) ) { $Stop = $z } }      # the dead lie still
        if( $B.Dead.ContainsKey($Id) -and ($B.Dead[$Id] -lt $Stop) ) { $Stop = $B.Dead[$Id] }
        $i = 0; $j = 0; $lo = 0; $hi = 0; $Run = 0; $Since = 0
        for( $t = [Math]::Max($a1[0][0], $b1[0][0]) + 1000; $t -lt $Stop; $t += 100 ) {
            while( ($i + 1 -lt $a1.Count) -and ($a1[$i + 1][0] -le $t) ) { $i++ }
            while( ($j + 1 -lt $b1.Count) -and ($b1[$j + 1][0] -le $t) ) { $j++ }
            $q = [Math]::Floor($t / 500)
            if( $H.Skip.ContainsKey("_$q") -or $C.Skip.ContainsKey("_$q") -or (($Group -eq 'players') -and ($H.Skip.ContainsKey("${Who}_$q") -or $C.Skip.ContainsKey("${Who}_$q"))) ) { $Run = 0; continue }
            $Row = $G[(Kind $a1[$i][1])]; $Row[1]++
            $Mine = $b1[$j][1]
            if( $Mine -eq $a1[$i][1] ) { $Run = 0; continue }
            while( ($lo + 1 -lt $a1.Count) -and ($a1[$lo + 1][0] -le $t - $Slack) ) { $lo++ }
            if( $hi -lt $lo ) { $hi = $lo }
            while( ($hi + 1 -lt $a1.Count) -and ($a1[$hi + 1][0] -le $t + $Slack) ) { $hi++ }
            $Same = $false; for( $q = $lo; $q -le $hi; $q++ ) { if( $a1[$q][1] -eq $Mine ) { $Same = $true; break } }
            if( $Same ) { $Run = 0; continue }
            if( $Run -eq 0 ) { $Since = $t }
            $Run++; $Row[2]++
            $Key = "host $($a1[$i][1]), here $Mine"; $Pairs[$Key] = 1 + $Pairs[$Key]
            if( $Run -gt $Row[3] ) { $Row[3] = $Run; $Row[4] = "$Who at $(Hour $Since): $Key" }
        }
    }
    foreach( $Who in $A.Place.Keys ) {
        if( -not $B.Place.ContainsKey($Who) ) { continue }
        $x = Alive $A $Who; $y = Alive $B $Who
        if( ($Who[0] -ne 'p') -and $x -and $y -and ([Math]::Min($x, $y) -lt $End - 3000) ) {
            $Died++; $d = [Math]::Abs($x - $y)
            if( $d -lt 1500 ) { $DiedOff = [Math]::Max($DiedOff, $d) } else { [void]$Lost.Add([string]::Format($Inv, '{0}: last alive {1:0.0} s {2} than on the host', $Who, ($d / 1000), $(if( $y -gt $x ) { 'later' } else { 'earlier' }))) }
        }
        $a1 = $A.Place[$Who]; $b1 = $B.Place[$Who]; $j = 0
        for( $i = 0; $i + 1 -lt $a1.Count; $i++ ) {
            while( ($j -lt $b1.Count) -and ($b1[$j][0] -le $a1[$i][0]) ) { $j++ }
            if( ($j -eq 0) -or ($j -ge $b1.Count) -or ($a1[$i][4] -le 0) -or ($b1[$j][4] -le 0) ) { continue }
            $nPlace++; $d = 1e9
            for( $q = [Math]::Max(0, $j - 2); $q -lt [Math]::Min($b1.Count, $j + 2); $q++ ) { $d = [Math]::Min($d, (Dist $b1[$q] $a1[$i])) }
            if( $d -gt 100 + 1.5 * (Dist $a1[$i] $a1[$i + 1]) ) { $Far++; if( -not $FarWho.ContainsKey($Who) -or ($d -gt $FarWho[$Who][0]) ) { $FarWho[$Who] = @($d, (Hour $a1[$i][0])) } }
        }
    }
}
foreach( $Group in ($Rows.Keys | Sort-Object) ) {
    [void]$Text.Add("${Group}: kind, times seen on the host, seconds, seconds with another animation here, longest stretch")
    $All = 0; $Bad = 0; $Long = 0
    foreach( $k in $Kinds ) {
        $r = $Rows[$Group][$k[0]]
        if( -not $r ) { [void]$Text.Add(('  {0,-13} never seen' -f $k[0])); continue }
        $All += $r[1]; $Bad += $r[2]; $Long = [Math]::Max($Long, $r[3])
        [void]$Text.Add([string]::Format($Inv, '  {0,-13} {1,5} x {2,7:0.0} s, wrong {3,6:0.0} s ({4,4:0.0} %), longest {5:0.0} s {6}', $k[0], $r[0], ($r[1] / 10), ($r[2] / 10), (100 * $r[2] / [Math]::Max(1, $r[1])), ($r[3] / 10), $r[4]))
    }
    [void]$Text.Add([string]::Format($Inv, "{0} $Group show the host's animation at the same time: {1:0} s compared, {2:0.0} s other ({3:0.0} %), longest {4:0.0} s", $(if( ($All -gt 100) -and ($Bad -le 0.05 * $All) ) { 'PASS' } else { 'FAIL' }), ($All / 10), ($Bad / 10), (100 * $Bad / [Math]::Max(1, $All)), ($Long / 10)))
}
$Pairs.GetEnumerator() | Sort-Object Value -Descending | Select-Object -First 12 | ForEach-Object { [void]$Text.Add([string]::Format($Inv, 'most often: {0}: {1:0.0} s', $_.Key, ($_.Value / 10))) }
$FarWho.GetEnumerator() | Sort-Object { $_.Value[0] } -Descending | Select-Object -First 8 | ForEach-Object { [void]$Text.Add("another place: $($_.Key), up to $([int]$_.Value[0]) cm at $($_.Value[1])") }
if( $Died ) { [void]$Text.Add([string]::Format($Inv, '{0} characters die or go when they do on the host: {1}, at most {2:0.0} s apart; {3}', $(if( $Lost.Count ) { 'FAIL' } else { 'PASS' }), $Died, ($DiedOff / 1000), $(if( $Lost.Count ) { @($Lost | Select-Object -First 6) -join '; ' } else { 'nobody else' }))) }
[void]$Text.Add("$(if( ($nPlace -gt 20) -and ($Far -le 0.03 * $nPlace) ) { 'PASS' } else { 'FAIL' }) everybody stands where the host has him: $Far of $nPlace places more than 1 m off")
$Text
if( $Out ) { $Text | Set-Content $Out }

#  By the time in the pictures' names (local time of this PC)
if( $Pictures ) {
    $List = New-Object Collections.ArrayList
    foreach( $x in @('host', $H), @('join', $C) ) {
        foreach( $n in $x[1].Pics.Keys ) { foreach( $l in $x[1].Pics[$n] ) { [void]$List.Add( @(($n * $Every * 1000 + 1300), "$($x[0]): picture ${n}: $l") ) } }
        foreach( $d in $x[1].Done ) { [void]$List.Add( @($d[0], "$($x[0]): $($d[1])") ) }
    }
    $List | Sort-Object { $_[0] } | ForEach-Object { ([DateTimeOffset]::FromUnixTimeMilliseconds([long]$_[0])).ToLocalTime().ToString('HHmmss_fff') + '  ' + $_[1] } | Set-Content $Pictures
}
