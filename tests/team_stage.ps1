param([Parameter(Mandatory=$true)][string]$HostPath,
      [Parameter(Mandatory=$true)][string]$FixtureTool,
      [Parameter(Mandatory=$true)][string]$ArchiveTool,
      [Parameter(Mandatory=$true)][string]$CollisionTool)
$ErrorActionPreference = 'Stop'
$tempRoot = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')
$scratch = Join-Path $tempRoot ('heroes-team-stage-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $scratch | Out-Null
function InvokeHost([string[]]$Arguments) {
    $quoted = foreach ($item in $Arguments) { '"' + $item + '"' }
    $p = Start-Process -FilePath $HostPath -ArgumentList $quoted -WindowStyle Hidden -PassThru
    try {
        $null = $p.Handle
        if (!$p.WaitForExit(30000)) { $p.Kill(); $p.WaitForExit(); throw 'Team stage timed out' }
        return $p.ExitCode
    } finally { $p.Dispose() }
}
try {
    $dir = Join-Path $scratch 'team archives'
    $prefix = Join-Path $scratch 's01'
    $dff = Join-Path $scratch 'model.dff'
    $anm = Join-Path $scratch 'clip.anm'
    & $FixtureTool --write-fixtures $dff $anm
    if ($LASTEXITCODE) { throw 'Could not generate two-bone fixtures' }
    & $ArchiveTool --write-fixtures $dir $dff $anm
    if ($LASTEXITCODE) { throw 'Could not generate Team Sonic archives' }
    [IO.File]::WriteAllBytes(($prefix + '_PB.bin'), [byte[]]::new(0x18000))
    $options = @('--team-assets',$dir,'--team-demo','--warp','--stage-prefix',$prefix,'--stage-team','0')
    $results = foreach ($frames in @(1,30,90)) {
        $report = Join-Path $scratch ("frames-$frames.json")
        if ((InvokeHost ($options + @('--frames',"$frames",'--report',$report))) -ne 0) {
            throw ("Team stage failed: " + (Get-Content -LiteralPath $report -Raw))
        }
        $r = Get-Content -LiteralPath $report -Raw | ConvertFrom-Json
        $team = $r.team_control
        if (!$r.passed -or !$r.software_renderer -or !$r.stage.shutdown_clean -or
            $r.frames -ne $frames -or $r.stage.frames -ne $frames -or
            $r.stage.leader_history_head -ne $frames -or $team.input_mode -ne 'demo' -or
            ($team.member_names -join ',') -cne 'Sonic,Knuckles,Tails' -or
            $team.member_positions.Count -ne 3 -or $r.object_contribution_pixels.Count -ne 3 -or
            ($team.member_positions[$team.leader] -join ',') -ne ($r.stage.leader_position -join ',')) {
            throw "Stage or leader history disagrees at frame $frames"
        }
        foreach ($role in 0..2) {
            if ($team.sample_frames[$role] -ne $frames -or
                $team.move_ticks[$role] + $team.idle_ticks[$role] -ne $frames -or
                $r.object_contribution_pixels[$role] -lt 4) {
                throw "Missing pose, tick, or visible contribution for role $role at frame $frames"
            }
        }
        $r
    }
    if (($results.team_control.leader -join ',') -ne '0,2,1' -or
        ($results.team_control.switch_count -join ',') -ne '0,1,2') { throw 'Formation switch order differs' }
    $start = $results[0].stage.leader_position
    $end = $results[2].stage.leader_position
    if ([Math]::Abs($end[0] - $start[0]) -lt 10 -or [Math]::Abs($end[2] - $start[2]) -lt 10 -or
        $end[1] -ne $start[1]) { throw 'Expected planar travel along both stage axes' }
    $final = $results[2].team_control
    foreach ($role in 0..2) {
        if ($final.move_ticks[$role] -le 0 -or $final.idle_ticks[$role] -le 0 -or
            $final.final_clips[$role] -ne 'idle') { throw "Role $role did not move and settle" }
    }
    $ramp = Join-Path $scratch 'slope.cl'
    & $CollisionTool --write-stage-ramp $ramp
    if ($LASTEXITCODE) { throw 'Could not create authored collision slope' }
    foreach ($frames in @(1,8,90)) {
        $report = Join-Path $scratch ("slope-$frames.json")
        if ((InvokeHost ($options + @('--team-ground',$ramp,'--frames',"$frames",'--report',$report))) -ne 0) {
            throw ("Grounded team stage failed: " + (Get-Content -LiteralPath $report -Raw))
        }
        $r = Get-Content -LiteralPath $report -Raw | ConvertFrom-Json
        $ground = $r.team_ground
        if (!$r.passed -or !$r.software_renderer -or !$r.stage.shutdown_clean -or
            $r.stage.frames -ne $frames -or $ground.source_triangles -ne 2 -or
            $ground.visible_pixels -lt 64 -or $ground.grounded.Count -ne 3 -or $ground.void_recoveries -ne 0) {
            throw "Missing stage, terrain or contact evidence at frame $frames"
        }
        foreach ($role in 0..2) {
            $p = $r.team_control.member_positions[$role]
            $floor = 10 + ($p[2] - 2960) / 8
            if ($frames -eq 8 -and $role -eq 0) {
                if ($ground.grounded[$role] -or $null -ne $ground.ground_polygon[$role] -or
                    $ground.jumps -ne 1 -or $ground.vertical_speed[$role] -le 0 -or $p[1] -le $floor) {
                    throw 'Jump failed to leave the sloped surface'
                }
            } elseif (!$ground.grounded[$role] -or $null -eq $ground.ground_polygon[$role] -or
                      [Math]::Abs($p[1] - $floor) -gt 0.01) {
                throw "Member $role disagrees with the authored slope at frame $frames"
            }
        }
        if ($frames -eq 90 -and ($ground.landings -lt 1 -or $ground.airborne_ticks -lt 2 -or
            $r.object_contribution_pixels.Count -ne 3 -or @($r.object_contribution_pixels -lt 4).Count -gt 0)) {
            throw 'Incomplete landing or character render on the ramp'
        }
    }
    $groundHash = (Get-FileHash -LiteralPath $ramp).Hash
    $groundAlias = Join-Path $scratch 'slope-alias.json'
    New-Item -ItemType HardLink -Path $groundAlias -Target $ramp | Out-Null
    if ((InvokeHost ($options + @('--team-ground',$ramp,'--frames','1','--report',$groundAlias))) -eq 0 -or
        (Get-FileHash -LiteralPath $ramp).Hash -ne $groundHash) { throw 'Collision input alias guard failed' }
    foreach ($file in @('so_dff.one','kn_anm.one','ta.txd')) {
        $path = Join-Path $dir $file
        $before = (Get-FileHash -LiteralPath $path).Hash
        $alias = Join-Path $scratch ("$file.json")
        New-Item -ItemType HardLink -Path $alias -Target $path | Out-Null
        if ((InvokeHost ($options + @('--frames','1','--report',$alias))) -eq 0 -or
            (Get-FileHash -LiteralPath $path).Hash -ne $before) { throw "Output guard failed for $file" }
    }
    Write-Output "Team stage passed 1/30/90 frames, two leader switches and three visible members."
} finally {
    $target = [IO.Path]::GetFullPath($scratch)
    if ([IO.Path]::GetDirectoryName($target) -ne $tempRoot -or
        [IO.Path]::GetFileName($target) -notmatch '^heroes-team-stage-[0-9a-f]{32}$') {
        throw 'Unexpected team stage cleanup directory'
    }
    Remove-Item -LiteralPath $target -Recurse -Force
}
