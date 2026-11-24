param([Parameter(Mandatory=$true)][string]$HostPath,
      [Parameter(Mandatory=$true)][string]$FixtureTool,
      [Parameter(Mandatory=$true)][string]$ArchiveTool,
      [Parameter(Mandatory=$true)][string]$CollisionTool,
      [Parameter(Mandatory=$true)][string]$RingTool,
      [string]$EvidenceDir = '', [string]$AssetsPath = '', [switch]$Hardware)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$tempRoot = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')
$scratch = if ($EvidenceDir) { [IO.Path]::GetFullPath($EvidenceDir) } else {
    Join-Path $tempRoot ('heroes-stage-rings-' + [guid]::NewGuid().ToString('N'))
}
New-Item -ItemType Directory -Path $scratch -Force | Out-Null
function InvokeHost([string[]]$Arguments) {
    $quoted = foreach ($item in $Arguments) { '"' + $item + '"' }
    $p = Start-Process -FilePath $HostPath -ArgumentList $quoted -WindowStyle Hidden -PassThru
    try {
        $null = $p.Handle
        if (!$p.WaitForExit(30000)) { $p.Kill(); $p.WaitForExit(); throw 'Ring stage timed out' }
        return $p.ExitCode
    } finally { $p.Dispose() }
}
function Run([int]$Team, [int]$Frames, [int]$Collected, [switch]$ActionTarget) {
    $name = "team-$Team-frame-$Frames"
    $report = Join-Path $scratch ($name + '.json')
    $demo = if ($ActionTarget) { '--team-action-demo' } else { '--team-ring-demo' }
    $inputMode = if ($ActionTarget) { 'action_demo' } else { 'ring_demo' }
    $argsForHost = @('--team-assets',$assets,$demo,'--stage-prefix',$prefix,
        '--stage-team',"$Team",'--team-ground',$floor,'--team-camera','follow',
        '--frames',"$Frames",'--report',$report,'--capture',(Join-Path $scratch ($name+'.bmp')))
    if (!$Hardware) { $argsForHost += '--warp' }
    if ($ActionTarget) { $argsForHost += '--team-target' }
    if ((InvokeHost $argsForHost) -ne 0) { throw (Get-Content -LiteralPath $report -Raw) }
    $r = Get-Content -LiteralPath $report -Raw | ConvertFrom-Json
    if (!$r.passed -or !$r.stage.shutdown_clean -or $r.stage.frames -ne $Frames -or
        $r.stage.imported_slots -ne 1 -or $r.stage.creations -ne 1 -or
        $r.team_control.input_mode -ne $inputMode -or $r.team_ground.void_recoveries -ne 0 -or
        $r.stage_rings.count -ne $Collected -or $r.stage_rings.collected -ne $Collected -or
        $r.stage_rings.live.Count -ne (3-$Collected) -or $r.stage_rings.hud_pixels -lt 1000 -or
        ($r.stage_rings.member_collected -join ',') -ne "$Collected,0,0") {
        throw "Ring count, disappearance, HUD or cleanup failed: $name"
    }
    if ($Collected -lt 3 -and $r.stage_rings.visible_pixels -lt 10) { throw "Rings were not visible: $name" }
    if ($Collected -eq 3 -and ($r.stage_rings.visible_pixels -ne 0 -or $r.stage.live_objects -ne 0 -or $r.stage.retirements -ne 1)) {
        throw "Collected group was not retired: $name"
    }
    if ($ActionTarget -and (!$r.stage_target.broken -or $r.stage_target.hit_frame -ne 87 -or $r.stage_target.visible_pixels -ne 0)) {
        throw "Rings and power target failed to coexist: $name"
    }
    # Read the actual final capture. A visible background alone cannot prove a
    # count: sample every cell of its three displayed 5x7 digits independently.
    $patterns = @{ '0' = @(14,17,19,21,25,17,14); '2' = @(14,17,1,2,4,8,31); '3' = @(30,1,1,14,1,1,30) }
    $bitmap = [Drawing.Bitmap]::FromFile((Join-Path $scratch ($name+'.bmp')))
    try {
        $label = $bitmap.GetPixel(17,17)
        if ($label.R -lt 240 -or $label.G -lt 180) { throw "RINGS label missing: $name" }
        $digits = '{0:D3}' -f $Collected
        foreach ($digit in 0..2) {
            $mask = $patterns[[string]$digits[$digit]]
            foreach ($row in 0..6) { foreach ($column in 0..4) {
                $pixel = $bitmap.GetPixel((125+$digit*18+$column*3),(17+$row*3))
                $lit = $pixel.R -gt 240 -and $pixel.G -gt 180 -and $pixel.B -lt 80
                if ($lit -ne (($mask[$row] -band (1 -shl (4-$column))) -ne 0)) {
                    throw "Captured ring digit differs from $digits at digit $digit row $row column ${column}: $name"
                }
            } }
        }
    } finally { $bitmap.Dispose() }
    return $r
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
    if ($LASTEXITCODE) { throw 'Could not generate ring terrain' }
    foreach ($team in 0..3) {
        & $RingTool --write-layout ($prefix+'_PB.bin') $team
        if ($LASTEXITCODE) { throw 'Could not generate ring placement' }
        $null = Run $team 49 0
        $null = Run $team 58 2
        $null = Run $team 76 3
        $null = Run $team 90 3 -ActionTarget
    }
    $bounded = @('--team-assets',$assets,'--stage-prefix',$prefix,'--stage-team','0','--frames','1','--warp')
    if ((InvokeHost ($bounded+@('--team-ring-demo'))) -eq 0 -or
        (InvokeHost ($bounded+@('--team-ground',$floor,'--team-ring-demo','--team-demo'))) -eq 0 -or
        (InvokeHost ($bounded+@('--team-ground',$floor,'--team-ring-demo','--team-spring-demo'))) -eq 0) {
        throw 'Accepted incomplete or ambiguous ring demo options'
    }
    Write-Output 'Four rosters passed ring rendering, partial and complete collection, visible count, disappearance and clean retirement.'
} finally {
    if (!$EvidenceDir) {
        $target = [IO.Path]::GetFullPath($scratch)
        if ([IO.Path]::GetDirectoryName($target) -ne $tempRoot -or
            [IO.Path]::GetFileName($target) -notmatch '^heroes-stage-rings-[0-9a-f]{32}$') { throw 'Unexpected ring cleanup path' }
        Remove-Item -LiteralPath $target -Recurse -Force
    }
}
