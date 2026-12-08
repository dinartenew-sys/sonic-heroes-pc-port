param([Parameter(Mandatory=$true)][string]$HostPath,
      [Parameter(Mandatory=$true)][string]$FixtureTool,
      [Parameter(Mandatory=$true)][string]$ArchiveTool,
      [Parameter(Mandatory=$true)][string]$CollisionTool)
$ErrorActionPreference = 'Stop'
$tempRoot = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')
$scratch = Join-Path $tempRoot ('heroes-team-actions-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $scratch | Out-Null
function InvokeHost([string[]]$Arguments) {
    $quoted = foreach ($item in $Arguments) { '"' + $item + '"' }
    $p = Start-Process -FilePath $HostPath -ArgumentList $quoted -WindowStyle Hidden -PassThru
    try {
        $null = $p.Handle
        if (!$p.WaitForExit(30000)) { $p.Kill(); $p.WaitForExit(); throw 'Role action stage timed out' }
        return $p.ExitCode
    } finally { $p.Dispose() }
}
function Run([string[]]$Options, [int]$Frames, [string]$Name) {
    $report = Join-Path $scratch ($Name + '.json')
    if ((InvokeHost ($Options + @('--frames',"$Frames",'--report',$report))) -ne 0) {
        throw ("Role action stage failed: " + (Get-Content -LiteralPath $report -Raw))
    }
    $r = Get-Content -LiteralPath $report -Raw | ConvertFrom-Json
    if (!$r.passed -or !$r.software_renderer -or !$r.stage.shutdown_clean -or
        $r.stage.frames -ne $Frames -or $r.team_control.input_mode -ne 'action_demo' -or
        $r.team_camera.ticks -ne $Frames -or $r.team_ground.void_recoveries -ne 0 -or
        $r.team_ground.visible_pixels -lt 64 -or $r.team_ground.body_limits -ne 0 -or $r.object_contribution_pixels.Count -ne 3 -or
        @($r.object_contribution_pixels -lt 4).Count -gt 0 -or
        @($r.team_control.sample_frames -ne $Frames).Count -gt 0 -or
        ($r.team_control.member_positions[$r.team_control.leader] -join ',') -ne ($r.stage.leader_position -join ',') -or
        $r.stage.ccl_engine_frames -ne $(if ($Options -contains '--no-ccl-engine') { 0 } else { $Frames })) {
        throw "Missing stage, input, rendering, or history evidence in $Name"
    }
    return $r
}
try {
    $assets = Join-Path $scratch 'actions'
    $legacy = Join-Path $scratch 'idle-run-jump'
    $dff = Join-Path $scratch 'model.dff'
    $anm = Join-Path $scratch 'clip.anm'
    $floor = Join-Path $scratch 'floor.cl'
    $prefix = Join-Path $scratch 's01'
    & $FixtureTool --write-fixtures $dff $anm
    if ($LASTEXITCODE) { throw 'Could not generate action model fixtures' }
    & $ArchiveTool --write-action-fixtures $assets $dff $anm
    if ($LASTEXITCODE) { throw 'Could not generate and validate optional action archives' }
    & $ArchiveTool --write-roster-fixtures $legacy $dff $anm
    if ($LASTEXITCODE) { throw 'Could not generate legacy archives' }
    & $CollisionTool --write-action-floor $floor
    if ($LASTEXITCODE) { throw 'Could not generate action terrain' }
    [IO.File]::WriteAllBytes(($prefix + '_PB.bin'), [byte[]]::new(0x18000))
    $rosterNames = @(@('Sonic','Knuckles','Tails'), @('Shadow','Omega','Rouge'),
                     @('Amy','Big','Cream'), @('Espio','Vector','Charmy'))
    foreach ($id in 0..3) {
        $options = @('--team-assets',$assets,'--team-action-demo','--team-target','--warp','--stage-prefix',$prefix,
                     '--stage-team',"$id",'--team-ground',$floor,'--team-camera','follow')
        $start = Run $options 50 "team-$id-start"
        $dash = Run $options 60 "team-$id-dash"
        $strike = Run $options 89 "team-$id-strike"
        $fly = Run ($options + @('--capture',(Join-Path $scratch "team-$id-flight.bmp"))) 160 "team-$id-flight"
        $end = Run $options 270 "team-$id-landed"
        if ($dash.stage_target.broken -or $dash.stage_target.hit_frame -ne 0 -or
            !$strike.stage_target.broken -or $strike.stage_target.hit_frame -ne 87 -or
            $strike.stage_target.visible_pixels -ne 0 -or !$end.stage_target.broken -or
            $end.stage_target.hit_frame -ne 87) { throw "Target reaction failed for team $id" }
        if (($start.team_control.member_names -join ',') -ne ($rosterNames[$id] -join ',') -or
            $dash.team_action.character -ne $rosterNames[$id][0] -or
            $strike.team_action.character -ne $rosterNames[$id][1] -or
            $fly.team_action.character -ne $rosterNames[$id][2]) {
            throw "Character roster or action dispatch failed for team $id"
        }
        if ($dash.team_action.name -ne 'speed_dash' -or $dash.team_action.tick -ne 9 -or
            $dash.team_control.final_clips[0] -ne 'speed_dash' -or
            ($dash.team_action.starts -join ',') -ne '1,0,0' -or
            ($dash.team_control.action_clip_ticks -join ',') -ne '10,0,0') { throw 'Dash did not run its own clip' }
        $origin = $start.stage.leader_position
        $p = $dash.stage.leader_position
        if ([Math]::Abs([Math]::Sqrt([Math]::Pow($p[0]-$origin[0],2) + [Math]::Pow($p[2]-$origin[2],2)) - 45) -gt .01) {
            throw 'Dash did not move ten authored strides'
        }
        if ($strike.team_action.name -ne 'power_strike' -or !$strike.team_action.strike_active -or
            $strike.team_control.final_clips[1] -ne 'power_strike' -or $strike.team_action.tick -ne 8 -or
            ($strike.team_action.starts -join ',') -ne '1,1,0') { throw 'Power strike missed its contact phase' }
        # The strike itself must not move the leader. With the default pair engine (ADR-0001 phase 3) teammates
        # arriving in formation push the leader, so this hold is checked with the engine turned off.
        $isolated = $options + @('--no-ccl-engine')
        $strikeStart = Run $isolated 80 "team-$id-strike-start"
        $strikeIsolated = Run $isolated 89 "team-$id-strike-isolated"
        $p = $strikeIsolated.stage.leader_position
        $q = $strikeStart.stage.leader_position
        if ($strikeIsolated.team_control.leader -ne $strikeStart.team_control.leader -or
            [Math]::Abs($p[0]-$q[0]) -gt .01 -or [Math]::Abs($p[1]-$q[1]) -gt .01 -or
            [Math]::Abs($p[2]-$q[2]) -gt .01) {
            throw 'Strike moved the leader after the completed dash'
        }
        if ($fly.team_action.name -ne 'flight' -or $fly.team_action.flight_remaining -ne 144 -or
            ($fly.team_action.starts -join ',') -ne '1,1,1' -or
            ($fly.team_control.final_clips -join ',') -ne 'carried_flight,carried_flight,flight' -or
            ($fly.team_control.action_clip_ticks -join ',') -ne '18,30,36' -or
            ($fly.team_control.carry_clip_ticks -join ',') -ne '36,36,0' -or
            @($fly.team_ground.grounded -eq $true).Count -ne 0 -or
            @($fly.team_control.member_positions | Where-Object { $_[1] -le 28 }).Count -ne 0) {
            throw 'Flight failed to lift or animate the whole team'
        }
        if ($end.team_action.name -ne 'none' -or $end.team_action.flight_remaining -ne 180 -or
            ($end.team_action.starts -join ',') -ne '1,1,1' -or
            ($end.team_action.ticks -join ',') -ne '18,30,90' -or
            ($end.team_control.final_clips -join ',') -ne 'idle,idle,idle' -or
            @($end.team_ground.grounded -eq $false).Count -ne 0 -or $end.team_control.switch_count -ne 2) {
            throw 'Actions did not finish, land, and recharge'
        }
        if ($id -eq 0) {
            $windup = Run $options 86 'before-target-contact'
            $hit = Run $options 87 'first-target-contact'
            if ($windup.team_action.strike_active -or $windup.stage_target.broken -or
                $windup.stage_target.visible_pixels -lt 30 -or !$hit.team_action.strike_active -or
                !$hit.stage_target.broken -or $hit.stage_target.hit_frame -ne 87 -or
                $hit.stage_target.visible_pixels -ne 0) { throw 'Target must disappear on first strike contact' }
            $reference = $fly
            $actionOptions = $options
            $dashEnd = Run $options 68 'dash-endpoint'
            $strikeEnd = Run $options 110 'strike-endpoint'
            if ($dashEnd.team_control.final_clips[0] -ne 'speed_dash' -or
                $strikeEnd.team_control.final_clips[1] -ne 'power_strike' -or
                [Math]::Abs($dashEnd.team_control.final_clip_seconds[0] - .5) -gt .00001 -or
                [Math]::Abs($strikeEnd.team_control.final_clip_seconds[1] - .5) -gt .00001 -or
                [Math]::Abs($fly.team_control.final_clip_seconds[2] - (5.0/60)) -gt .00001) {
                throw 'Timed actions must reach their endpoint and flight must loop at its clip duration'
            }
        }
    }
    # A room wall interrupts the dash; its ceiling ends flight before exhaustion.
    # The same session, input, task and renderer path must settle cleanly afterward.
    $room = Join-Path $scratch 'body-room.cl'
    & $CollisionTool --write-body-room $room
    if ($LASTEXITCODE) { throw 'Could not generate body collision room' }
    $roomOptions = @('--team-assets',$assets,'--team-action-demo','--warp','--stage-prefix',$prefix,
                     '--stage-team','0','--team-ground',$room,'--team-camera','follow')
    $stopped = Run $roomOptions 60 'wall-stopped'
    $miss = Run ($roomOptions + @('--team-target')) 89 'wall-stops-target-approach'
    if (!$miss.team_action.strike_active -or $miss.stage_target.broken -or $miss.stage_target.hit_frame -ne 0) {
        throw 'A power strike outside target reach must miss'
    }
    $settled = Run $roomOptions 270 'ceiling-landed'
    if ($stopped.team_action.name -ne 'none' -or $stopped.team_ground.wall_contacts[0] -lt 1 -or
        $stopped.stage.leader_position[2] -lt 2924 -or $stopped.stage.leader_position[2] -gt 2924.02 -or
        $settled.team_ground.ceiling_contacts[2] -lt 1 -or $settled.team_ground.landings -ne 1 -or
        $settled.team_ground.carried_landings -ne 2 -or
        $settled.team_action.ticks[2] -ge 90 -or $settled.team_action.flight_remaining -ne 180 -or
        @($settled.team_ground.grounded -eq $false).Count -gt 0 -or
        ($settled.team_action.starts -join ',') -ne '1,1,1') {
        throw 'Stage body failed to stop dash/flight and settle after wall and ceiling contacts'
    }
    # Missing clips change presentation, never the simulation or input behavior.
    $fallback = @('--team-assets',$legacy,'--team-action-demo','--warp','--stage-prefix',$prefix,
                  '--stage-team','0','--team-ground',$floor,'--team-camera','follow')
    $without = Run ($fallback + @('--capture',(Join-Path $scratch 'fallback.bmp'))) 160 'fallback'
    if ($without.PSObject.Properties['stage_target']) { throw 'Default stage unexpectedly spawned a diagnostic target' }
    if (($without.team_action.ticks -join ',') -ne ($reference.team_action.ticks -join ',') -or
        ($without.team_control.action_clip_ticks -join ',') -ne '0,0,0' -or
        ($without.team_control.carry_clip_ticks -join ',') -ne '0,0,0' -or
        ($without.team_control.final_clips -join ',') -ne 'forward_jump,forward_jump,forward_jump' -or
        ($without.team_control.member_positions | ConvertTo-Json -Compress) -ne
        ($reference.team_control.member_positions | ConvertTo-Json -Compress)) { throw 'Legacy fallback changed team behavior' }
    if ((Get-FileHash -LiteralPath (Join-Path $scratch 'team-0-flight.bmp')).Hash -eq
        (Get-FileHash -LiteralPath (Join-Path $scratch 'fallback.bmp')).Hash) {
        throw 'Action and carried clips did not change the rendered frame at identical world positions'
    }
    # Removing only one member's action archive must preserve the other clips.
    Copy-Item -LiteralPath (Join-Path $legacy 'ta_anm.one') -Destination (Join-Path $assets 'ta_anm.one') -Force
    $mixed = Run $actionOptions 160 'mixed'
    if (($mixed.team_control.final_clips -join ',') -ne 'carried_flight,carried_flight,forward_jump' -or
        ($mixed.team_control.action_clip_ticks -join ',') -ne '18,30,0') { throw 'Mixed action roster fallback failed' }
    $bounded = @('--team-assets',$assets,'--warp','--stage-prefix',$prefix,'--stage-team','0','--frames','1')
    if ((InvokeHost ($bounded + @('--team-action-demo'))) -eq 0 -or
        (InvokeHost ($bounded + @('--team-ground',$floor,'--team-action-demo','--team-demo'))) -eq 0 -or
        (InvokeHost ($bounded + @('--team-ground',$floor,'--team-action-demo','--team-action-demo'))) -eq 0 -or
        (InvokeHost ($bounded + @('--team-ground',$floor,'--team-action-demo','--controller','0'))) -eq 0) {
        throw 'Accepted an ambiguous or incomplete action demo'
    }
    Write-Output 'All four rosters passed dash, power strike, carried flight, exhaustion, landing and optional animation stage checks.'
} finally {
    $target = [IO.Path]::GetFullPath($scratch)
    if ([IO.Path]::GetDirectoryName($target) -ne $tempRoot -or
        [IO.Path]::GetFileName($target) -notmatch '^heroes-team-actions-[0-9a-f]{32}$') {
        throw 'Unexpected action stage cleanup directory'
    }
    Remove-Item -LiteralPath $target -Recurse -Force
}
