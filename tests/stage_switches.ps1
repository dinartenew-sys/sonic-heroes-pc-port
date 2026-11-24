param([Parameter(Mandatory=$true)][string]$HostPath,
      [Parameter(Mandatory=$true)][string]$FixtureTool,
      [Parameter(Mandatory=$true)][string]$ArchiveTool,
      [Parameter(Mandatory=$true)][string]$CollisionTool,
      [Parameter(Mandatory=$true)][string]$SwitchTool,
      [string]$EvidenceDir = '', [string]$AssetsPath = '', [switch]$Hardware)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$tempRoot = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')
$scratch = if ($EvidenceDir) { [IO.Path]::GetFullPath($EvidenceDir) } else {
    Join-Path $tempRoot ('heroes-stage-switches-' + [guid]::NewGuid().ToString('N'))
}
New-Item -ItemType Directory -Path $scratch -Force | Out-Null
function InvokeHost([string[]]$Arguments) {
    $quoted = foreach ($item in $Arguments) { '"' + $item + '"' }
    $p = Start-Process -FilePath $HostPath -ArgumentList $quoted -WindowStyle Hidden -PassThru
    try {
        $null = $p.Handle
        if (!$p.WaitForExit(30000)) { $p.Kill(); $p.WaitForExit(); throw 'Switch stage timed out' }
        return $p.ExitCode
    } finally { $p.Dispose() }
}
try {
    $assets = if ($AssetsPath) { $AssetsPath } else { Join-Path $scratch 'assets' }
    if (!$AssetsPath) {
        $dff = Join-Path $scratch 'model.dff'; $anm = Join-Path $scratch 'clip.anm'
        & $FixtureTool --write-fixtures $dff $anm
        if ($LASTEXITCODE) { throw 'Could not generate model fixture' }
        & $ArchiveTool --write-action-fixtures $assets $dff $anm
        if ($LASTEXITCODE) { throw 'Could not generate team fixtures' }
    }
    $floor = Join-Path $scratch 'floor.cl'; $prefix = Join-Path $scratch 's01'
    & $CollisionTool --write-action-floor $floor
    if ($LASTEXITCODE) { throw 'Could not generate switch terrain' }
    foreach ($team in 0..3) {
        & $SwitchTool --write-layout ($prefix+'_PB.bin') $team
        if ($LASTEXITCODE) { throw 'Could not generate switch placement' }
        foreach ($frames in 49,55,59,70,150) {
            $name = "team-$team-frame-$frames"
            $report = Join-Path $scratch ($name+'.json'); $capture = Join-Path $scratch ($name+'.bmp')
            $arguments = @('--team-assets',$assets,'--team-ring-demo','--stage-prefix',$prefix,
                '--stage-team',"$team",'--team-ground',$floor,'--team-camera','follow',
                '--frames',"$frames",'--report',$report,'--capture',$capture)
            if (!$Hardware) { $arguments += '--warp' }
            if ((InvokeHost $arguments) -ne 0) { throw (Get-Content -LiteralPath $report -Raw) }
            $r = Get-Content -LiteralPath $report -Raw | ConvertFrom-Json
            if (!$r.passed -or !$r.stage.shutdown_clean -or $r.stage.frames -ne $frames -or
                $r.stage.imported_slots -ne 3 -or $r.stage.creations -ne 3 -or
                $r.team_ground.void_recoveries -ne 0 -or $r.stage_switches.live.Count -ne 1) {
                throw "Switch stage lifecycle failed: $name"
            }
            $s = $r.stage_switches.live[0]
            $activated = $frames -ge 55
            $collected = if ($frames -ge 59) { 1 } else { 0 }
            if (!$s.visible -or $s.state -ne (2*[int]$activated) -or $s.transitions -ne [int]$activated -or
                $r.stage_rings.count -ne $collected -or $r.stage_rings.collected -ne $collected) {
                throw "Switch state or ring reward failed: $name"
            }
            if ($frames -eq 49 -and ($r.stage_rings.visible_pixels -ne 0 -or $r.stage_springs.visible_pixels -ne 0 -or
                $r.stage_rings.live.Count -ne 0 -or $r.stage_springs.live.Count -ne 0)) { throw "Locked objects visible: $name" }
            if ($frames -eq 55 -and ($r.stage_rings.visible_pixels -lt 10 -or $r.stage_springs.visible_pixels -lt 10 -or
                $r.stage_springs.total_launches -ne 0)) { throw "Unlock not visible before contact: $name" }
            if ($frames -le 55) {
                if ($r.stage_switches.visible_pixels -lt 10) { throw "Switch plate not visible: $name" }
                $bitmap = [Drawing.Bitmap]::FromFile($capture)
                try {
                    $pixels = 0
                    for ($y=0; $y -lt $bitmap.Height; $y+=2) { for ($x=0; $x -lt $bitmap.Width; $x+=2) {
                        $p = $bitmap.GetPixel($x,$y)
                        if ($activated -and $p.G -gt 120 -and $p.G -gt 2*$p.R -and $p.G -gt 2*$p.B) { ++$pixels }
                        if (!$activated -and $p.R -gt 120 -and $p.R -gt 2*$p.G -and $p.R -gt 2*$p.B) { ++$pixels }
                    } }
                    if ($pixels -lt 5) { throw "Plate state color missing: $name" }
                } finally { $bitmap.Dispose() }
            }
            if ($frames -eq 70 -and ($r.stage_springs.total_launches -lt 1 -or !$r.stage_springs.airborne[0])) {
                throw "Unlocked spring did not launch the leader: $name"
            }
            if ($frames -eq 150 -and ($r.stage_rings.live.Count -ne 0 -or $r.stage.live_objects -ne 2 -or
                $r.stage.retirements -ne 1 -or $r.stage_springs.total_launches -lt 1)) { throw "Reward retirement failed: $name" }
        }
    }
    Write-Output 'Four rosters pressed a visible switch, unlocked and collected a ring, launched from the unlocked spring, and shut down cleanly.'
} finally {
    if (!$EvidenceDir) {
        $target = [IO.Path]::GetFullPath($scratch)
        if ([IO.Path]::GetDirectoryName($target) -ne $tempRoot -or
            [IO.Path]::GetFileName($target) -notmatch '^heroes-stage-switches-[0-9a-f]{32}$') { throw 'Unexpected switch cleanup path' }
        Remove-Item -LiteralPath $target -Recurse -Force
    }
}
