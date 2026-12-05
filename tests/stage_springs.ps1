param([Parameter(Mandatory=$true)][string]$HostPath,
      [Parameter(Mandatory=$true)][string]$FixtureTool,
      [Parameter(Mandatory=$true)][string]$ArchiveTool,
      [Parameter(Mandatory=$true)][string]$CollisionTool,
      [Parameter(Mandatory=$true)][string]$SpringTool)
$ErrorActionPreference = 'Stop'
$tempRoot = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')
$scratch = Join-Path $tempRoot ('heroes-stage-springs-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $scratch | Out-Null
function InvokeHost([string[]]$Arguments) {
    $quoted = foreach ($item in $Arguments) { '"' + $item + '"' }
    $p = Start-Process -FilePath $HostPath -ArgumentList $quoted -WindowStyle Hidden -PassThru
    try {
        $null = $p.Handle
        if (!$p.WaitForExit(30000)) { $p.Kill(); $p.WaitForExit(); throw 'Spring stage timed out' }
        return $p.ExitCode
    } finally { $p.Dispose() }
}
function Run([int]$Team, [int]$Frames, [string]$Name, [string]$Ground) {
    $report = Join-Path $scratch ($Name + '.json')
    $argsForHost = @('--team-assets',$assets,'--team-spring-demo','--warp','--stage-prefix',$prefix,
        '--stage-team',"$Team",'--team-ground',$Ground,'--team-camera','follow',
        '--frames',"$Frames",'--report',$report,'--capture',(Join-Path $scratch ($Name+'.bmp')))
    if ((InvokeHost $argsForHost) -ne 0) { throw (Get-Content -LiteralPath $report -Raw) }
    $r = Get-Content -LiteralPath $report -Raw | ConvertFrom-Json
    if (!$r.passed -or !$r.software_renderer -or !$r.stage.shutdown_clean -or $r.stage.frames -ne $Frames -or
        $r.stage.imported_slots -ne 1 -or $r.stage.creations -ne 1 -or $r.stage.live_objects -ne 1 -or
        $r.stage.object_execs -ne ($Frames-2) -or $r.team_control.input_mode -ne 'spring_demo' -or
        $r.team_ground.void_recoveries -ne 0 -or $r.team_ground.body_limits -ne 0 -or
        $r.stage_springs.live.Count -ne 1 -or
        ($r.stage_springs.member_launches | Measure-Object -Sum).Sum -ne $r.stage_springs.total_launches) {
        throw "Missing stage, spring, or cleanup evidence: $Name"
    }
    return $r
}
try {
    $assets = Join-Path $scratch 'assets'
    $dff = Join-Path $scratch 'model.dff'
    $anm = Join-Path $scratch 'clip.anm'
    $floor = Join-Path $scratch 'floor.cl'
    $prefix = Join-Path $scratch 's01'
    & $FixtureTool --write-fixtures $dff $anm
    if ($LASTEXITCODE) { throw 'Could not generate model fixture' }
    & $ArchiveTool --write-action-fixtures $assets $dff $anm
    if ($LASTEXITCODE) { throw 'Could not generate team fixtures' }
    & $CollisionTool --write-action-floor $floor
    if ($LASTEXITCODE) { throw 'Could not generate spring terrain' }
    foreach ($team in 0..3) {
        & $SpringTool --write-layout ($prefix+'_PB.bin') $team
        if ($LASTEXITCODE) { throw 'Could not generate spring layout' }
        $rise = Run $team 58 "team-$team-rising" $floor
        if ($rise.stage_springs.total_launches -ne 1 -or
            ($rise.stage_springs.member_launches -join ',') -ne '1,0,0' -or
            ($rise.stage_springs.no_control_ticks -join ',') -ne '6,0,0' -or
            ($rise.stage_springs.live[0].cooldown -join ',') -ne '2,0,0' -or
            $rise.stage_springs.visible_pixels -lt 100 -or $rise.stage_springs.deformed_pixels -lt 100 -or
            $rise.team_control.final_clips[0] -ne 'forward_jump' -or $rise.team_ground.grounded[0] -or
            $rise.team_ground.vertical_speed[0] -ne 6 -or
            [Math]::Abs($rise.stage.leader_position[1]-41) -gt .001 -or
            $rise.team_action.name -ne 'none' -or $rise.team_action.ticks[0] -ne 2) {
            throw "Spring did not interrupt dash, animate and launch team $team"
        }
        $end = Run $team 150 "team-$team-landed" $floor
        if (@($end.team_ground.grounded -eq $false).Count -gt 0 -or
            @($end.stage_springs.no_control_ticks -ne 0).Count -gt 0 -or
            $end.stage_springs.member_launches[0] -ne 1 -or
            $end.team_ground.landings -lt $end.stage_springs.total_launches -or $end.team_action.name -ne 'none') {
            throw "Spring team $team did not move clear, land and release the control lock"
        }
        foreach ($variant in @('angled','side')) {
            & $SpringTool "--write-$variant-layout" ($prefix+'_PB.bin') $team
            if ($LASTEXITCODE) { throw "Could not generate $variant spring" }
            $rise = Run $team 58 "team-$team-$variant-rising" $floor
            $n = if ($variant -eq 'angled') { 4 } else { 6 }
            $axis = $rise.stage_springs.live[0].axis
            $velocity = 6 / [Math]::Sqrt(2)
            if ($rise.stage_springs.total_launches -ne 1 -or $rise.stage_springs.visible_pixels -lt 30 -or
                $rise.stage_springs.deformed_pixels -lt 30 -or !$rise.stage_springs.airborne[0] -or
                $rise.team_control.final_clips[0] -ne 'forward_jump' -or $rise.team_action.name -ne 'none' -or
                [Math]::Abs($rise.stage.leader_position[1]-(5+$velocity*$n)) -gt .01 -or
                [Math]::Abs($rise.team_ground.vertical_speed[0]-$velocity) -gt .001 -or
                [Math]::Abs($axis[1]-1/[Math]::Sqrt(2)) -gt .00001) {
                throw "Missing oriented launch or visible deformation: team $team $variant"
            }
            if ($variant -eq 'angled') {
                if ($axis[2] -gt -.707 -or [Math]::Abs($rise.stage_springs.planar_velocity[0][1]+$velocity) -gt .001 -or
                    [Math]::Abs($rise.stage.leader_position[2]-($rise.stage_springs.live[0].position[2]-3-$velocity*$n)) -gt .02) {
                    throw "Pitch failed to carry forward launch momentum: team $team, position $($rise.stage.leader_position -join ',')"
                }
            } else {
                if ($axis[0] -lt .707 -or [Math]::Abs($rise.stage_springs.planar_velocity[0][0]-$velocity) -gt .001 -or
                    [Math]::Abs($rise.stage.leader_position[0]-($rise.stage_springs.live[0].position[0]+$velocity*$n)) -gt .02) {
                    throw "Roll failed to carry sideways launch momentum: team $team, position $($rise.stage.leader_position -join ',')"
                }
            }
            $end = Run $team 180 "team-$team-$variant-landed" $floor
            if (@($end.team_ground.grounded -eq $false).Count -gt 0 -or
                @($end.stage_springs.airborne -eq $true).Count -gt 0 -or
                @($end.stage_springs.no_control_ticks -ne 0).Count -gt 0 -or
                $end.stage_springs.member_launches[0] -ne 1 -or $end.team_ground.body_limits -ne 0) {
                throw "Directional spring did not settle: team $team $variant"
            }
        }
    }
    & $SpringTool --write-layout ($prefix+'_PB.bin') 0
    $rest = Run 0 50 'before-contact' $floor
    $hit = Run 0 52 'contact' $floor
    if ($rest.stage_springs.total_launches -ne 0 -or $rest.stage_springs.visible_pixels -lt 100 -or
        $rest.stage_springs.deformed_pixels -ne 0 -or
        $hit.stage_springs.member_launches[0] -ne 1 -or $hit.team_ground.vertical_speed[0] -ne 6 -or
        $hit.stage_springs.no_control_ticks[0] -ne 12 -or $hit.stage_springs.live[0].cooldown[0] -ne 8) {
        throw 'Creation, first contact, or source cooldown ordering failed'
    }
    $room = Join-Path $scratch 'room.cl'
    & $CollisionTool --write-body-room $room
    if ($LASTEXITCODE) { throw 'Could not generate ceiling fixture' }
    $ceiling = Run 0 76 'ceiling-contact' $room
    if ($ceiling.team_ground.ceiling_contacts[0] -lt 1 -or $ceiling.stage.leader_position[1] -gt 57.001) {
        throw 'Spring launch bypassed the body ceiling sweep'
    }
    & $SpringTool --write-angled-layout ($prefix+'_PB.bin') 0
    $wall = Run 0 60 'angled-wall' $room
    if ($wall.team_ground.wall_contacts[0] -lt 1 -or
        $wall.stage.leader_position[2] -lt 2924 -or $wall.stage.leader_position[2] -gt 2924.02 -or
        ($wall.stage_springs.planar_velocity[0] -join ',') -ne '0,0') {
        # Host policy: the wall stops the planar impulse; the vertical climb continues along the face.
        throw ("Directional spring tunneled through wall or retained blocked momentum: walls " +
               "$($wall.team_ground.wall_contacts[0]) z $($wall.stage.leader_position[2]) planar " +
               "$($wall.stage_springs.planar_velocity[0] -join ',') vy $($wall.team_ground.vertical_speed[0])")
    }
    $bounded = @('--team-assets',$assets,'--warp','--stage-prefix',$prefix,'--stage-team','0','--frames','1')
    if ((InvokeHost ($bounded+@('--team-spring-demo'))) -eq 0 -or
        (InvokeHost ($bounded+@('--team-ground',$floor,'--team-spring-demo','--team-demo'))) -eq 0 -or
        (InvokeHost ($bounded+@('--team-ground',$floor,'--team-spring-demo','--team-action-demo'))) -eq 0) {
        throw 'Accepted ambiguous or incomplete spring demo options'
    }
    Write-Output 'Four rosters passed upright, pitched and rolled springs, visible deformation, ballistic travel, landing, control locks and wall/ceiling impact.'
} finally {
    $target = [IO.Path]::GetFullPath($scratch)
    if ([IO.Path]::GetDirectoryName($target) -ne $tempRoot -or
        [IO.Path]::GetFileName($target) -notmatch '^heroes-stage-springs-[0-9a-f]{32}$') {
        throw 'Unexpected spring test cleanup directory'
    }
    Remove-Item -LiteralPath $target -Recurse -Force
}
