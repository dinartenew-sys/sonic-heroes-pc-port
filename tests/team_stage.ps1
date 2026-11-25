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
function TestPlanarRoster([string[]]$Options, [int]$TeamId, [string]$Names, [int[]]$Locator) {
    $results = foreach ($frames in @(1,30,90)) {
        $report = Join-Path $scratch ("team-$TeamId-frames-$frames.json")
        if ((InvokeHost ($Options + @('--frames',"$frames",'--report',$report))) -ne 0) {
            throw ("Team stage failed: " + (Get-Content -LiteralPath $report -Raw))
        }
        $r = Get-Content -LiteralPath $report -Raw | ConvertFrom-Json
        $team = $r.team_control
        if (!$r.passed -or !$r.software_renderer -or !$r.stage.shutdown_clean -or
            $r.PSObject.Properties.Name -ccontains 'team_camera' -or
            $r.frames -ne $frames -or $r.stage.frames -ne $frames -or
            $r.stage.leader_history_head -ne $frames -or $team.input_mode -ne 'demo' -or
            $r.stage.team -ne $TeamId -or $r.stage.imported_slots -ne ($TeamId + 1) -or
            ($team.member_names -join ',') -cne $Names -or
            $team.member_positions.Count -ne 3 -or $r.object_contribution_pixels.Count -ne 3 -or
            ($team.member_positions[$team.leader] -join ',') -ne ($r.stage.leader_position -join ',')) {
            throw "Wrong roster, SET selection or leader history for team $TeamId at frame $frames"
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
    # The first demo tick moves the speed leader 1.5 units along negative Z.
    if ([Math]::Abs($start[0] - $Locator[0]) -gt 0.01 -or $start[1] -ne $Locator[1] -or
        [Math]::Abs($start[2] - ($Locator[2] - 1.5)) -gt 0.01) {
        throw "Incorrect Seaside Hill start locator for team $TeamId"
    }
    if ([Math]::Abs($end[0] - $start[0]) -lt 10 -or [Math]::Abs($end[2] - $start[2]) -lt 10 -or
        $end[1] -ne $start[1]) { throw 'Expected planar travel along both stage axes' }
    $final = $results[2].team_control
    foreach ($role in 0..2) {
        if ($final.move_ticks[$role] -le 0 -or $final.idle_ticks[$role] -le 0 -or
            $final.final_clips[$role] -ne 'idle') { throw "Role $role did not move and settle" }
    }
}
function TestInputAlias([string[]]$Options, [string]$Path) {
    $before = (Get-FileHash -LiteralPath $Path).Hash
    $alias = Join-Path $scratch ((Split-Path $Path -Leaf) + '.json')
    New-Item -ItemType HardLink -Path $alias -Target $Path | Out-Null
    if ((InvokeHost ($Options + @('--frames','1','--report',$alias))) -eq 0 -or
        (Get-FileHash -LiteralPath $Path).Hash -ne $before) { throw "Output guard failed for $Path" }
}
function TestFollowCamera([string[]]$Options) {
    # The demo starts south, turns west at tick 25, and eventually faces south again.
    # The follow eye can rotate at most 1/32 turn each tick through a handoff.
    foreach ($frames in @(8,25,32,120)) {
        $report = Join-Path $scratch "follow-$frames.json"
        if ((InvokeHost ($Options + @('--team-camera','follow','--frames',"$frames",'--report',$report))) -ne 0) {
            throw ("Follow camera failed at frame $frames. " + (Get-Content -LiteralPath $report -Raw))
        }
        $r = Get-Content -LiteralPath $report -Raw | ConvertFrom-Json
        $camera = $r.team_camera
        $role = if ($frames -eq 8) { 0 } elseif ($frames -lt 120) { 2 } else { 1 }
        if (!$r.passed -or !$r.software_renderer -or !$r.stage.shutdown_clean -or
            $r.frames -ne $frames -or $r.stage.frames -ne $frames -or $camera.ticks -ne $frames -or
            $camera.leader -ne $role -or $r.team_control.leader -ne $role -or
            $camera.eye.Count -ne 3 -or $camera.look.Count -ne 3 -or $camera.view_changed_pixels -lt 64 -or
            $r.team_ground.visible_pixels -lt 64 -or $r.object_contribution_pixels.Count -ne 3 -or
            @($r.object_contribution_pixels -lt 4).Count -gt 0) {
            throw "Missing follow camera, terrain or character render evidence at frame $frames"
        }
        $position = $r.team_control.member_positions[$role]
        $turnTicks = if ($frames -eq 25) { 1 } elseif ($frames -eq 32) { 8 } else { 0 }
        $angle = [Math]::PI + $turnTicks * [Math]::PI / 16
        $focus = $position
        if ($frames -eq 25) {
            # The handoff tick blends the team focus one quarter of the way
            # from the previous leader at frame 24 to the new leader.
            $previousReport = Join-Path $scratch 'follow-24.json'
            if ((InvokeHost ($Options + @('--team-camera','follow','--frames','24','--report',$previousReport))) -ne 0) {
                throw 'Follow camera failed at frame 24'
            }
            $previous = Get-Content -LiteralPath $previousReport -Raw | ConvertFrom-Json
            $old = $previous.team_control.member_positions[$previous.team_control.leader]
            $focus = @(($old[0] + ($position[0]-$old[0])*0.25),
                       ($old[1] + ($position[1]-$old[1])*0.25),
                       ($old[2] + ($position[2]-$old[2])*0.25))
        }
        $expectedEye = @(($focus[0] - 72 * [Math]::Sin($angle)), ($focus[1] + 46),
                         ($focus[2] - 72 * [Math]::Cos($angle)))
        foreach ($axis in 0..2) {
            if ([Math]::Abs($camera.focus[$axis] - $focus[$axis]) -gt 0.03) {
                throw "Follow focus lost the blend path at frame $frames, axis $axis"
            }
            if ([Math]::Abs($camera.eye[$axis] - $expectedEye[$axis]) -gt 0.03) {
                throw "Follow eye lost the moving leader or heading at frame $frames, axis $axis"
            }
        }
        if ([Math]::Abs($camera.look[1] - $focus[1] - 6) -gt 0.03 -or
            [Math]::Abs($camera.look[0] - $focus[0]) -gt 2.43 -or
            [Math]::Abs($camera.look[2] - $focus[2]) -gt 2.43) {
            throw "Follow look point lost the leader at frame $frames"
        }
        if ($turnTicks -eq 0 -and ([Math]::Abs($camera.look[0] - $position[0]) -gt 0.03 -or
            [Math]::Abs($camera.look[2] - $position[2] + 2.4) -gt 0.03)) {
            throw "Straight travel or resting camera lost its forward look at frame $frames"
        }
    }
}
try {
    $dir = Join-Path $scratch 'team archives'
    $allTeamsDir = Join-Path $scratch 'all team archives'
    $prefix = Join-Path $scratch 's01'
    $dff = Join-Path $scratch 'model.dff'
    $anm = Join-Path $scratch 'clip.anm'
    & $FixtureTool --write-fixtures $dff $anm
    if ($LASTEXITCODE) { throw 'Could not generate two-bone fixtures' }
    & $ArchiveTool --write-fixtures $dir $dff $anm
    if ($LASTEXITCODE) { throw 'Could not generate Team Sonic archives' }
    & $ArchiveTool --write-roster-fixtures $allTeamsDir $dff $anm
    if ($LASTEXITCODE) { throw 'Could not generate story team archives' }
    [IO.File]::WriteAllBytes(($prefix + '_PB.bin'), [byte[]]::new(0x18000))
    $rosters = @(
        @{names='Sonic,Knuckles,Tails'; start=@(0,20,2960); alias='so_dff.one'},
        @{names='Shadow,Omega,Rouge'; start=@(0,20,2960); alias='sh_dff.one'},
        @{names='Amy,Big,Cream'; start=@(-4470,45,-10250); alias='bi_anm.one'},
        @{names='Espio,Vector,Charmy'; start=@(0,250,-4530); alias='be.txd'}
    )
    foreach ($id in 0..3) {
        # A different number of System1 records in every P1..P4 layer makes
        # the chosen SET observable, even for teams sharing a start locator.
        $layer = [byte[]]::new(0x18000)
        for ($slot = 0; $slot -le $id; ++$slot) {
            $offset = $slot * 0x30
            $layer[$offset + 0x1b] = 1
            $layer[$offset + 0x22] = 4
            $layer[$offset + 0x28] = 0xff
            $layer[$offset + 0x29] = 0xf0
        }
        [IO.File]::WriteAllBytes(($prefix + "_P$($id + 1).bin"), $layer)
    }
    foreach ($id in 0..3) {
        $roster = $rosters[$id]
        $teamOptions = @('--team-assets',$allTeamsDir,'--team-demo','--warp','--stage-prefix',$prefix,'--stage-team',"$id")
        TestPlanarRoster $teamOptions $id $roster.names $roster.start
        TestInputAlias $teamOptions (Join-Path $allTeamsDir $roster.alias)
    }
    if ((InvokeHost @('--team-assets',$allTeamsDir,'--stage-prefix',$prefix,'--stage-team','4','--warp','--frames','1')) -eq 0) {
        throw 'Accepted a stage team outside the four story rosters'
    }
    $options = @('--team-assets',$dir,'--team-demo','--warp','--stage-prefix',$prefix,'--stage-team','0')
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
            $ground.visible_pixels -lt 64 -or $ground.grounded.Count -ne 3 -or $ground.void_recoveries -ne 0 -or
            ($r.team_control.jump_clip_ticks -join ',') -ne '0,0,0') {
            throw "Missing stage, terrain or contact evidence at frame $frames"
        }
        foreach ($role in 0..2) {
            $p = $r.team_control.member_positions[$role]
            $floor = 10 + ($p[2] - 2960) / 8
            if ($frames -eq 8 -and $role -eq 0) {
                if ($ground.grounded[$role] -or $null -ne $ground.ground_polygon[$role] -or
                    $ground.jumps -ne 1 -or $ground.vertical_speed[$role] -le 0 -or $p[1] -le $floor -or
                    $r.team_control.final_clips[$role] -ne 'move') {
                    throw 'Jump failed to leave the sloped surface'
                }
                $legacyAirborne = $r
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
    $jumpDir = Join-Path $scratch 'forward jump archives'
    & $ArchiveTool --write-jump-fixtures $jumpDir $dff $anm
    if ($LASTEXITCODE) { throw 'Could not generate the forward jump clips' }
    $jumpOptions = @('--team-assets',$jumpDir,'--team-demo','--warp','--stage-prefix',$prefix,
                     '--stage-team','0','--team-ground',$ramp)
    $cameraFloor = Join-Path $scratch 'camera-floor.cl'
    & $CollisionTool --write-camera-floor $cameraFloor
    if ($LASTEXITCODE) { throw 'Could not generate the follow-camera floor fixture' }
    $cameraOptions = @('--team-assets',$jumpDir,'--team-demo','--warp','--stage-prefix',$prefix,
                       '--stage-team','0','--team-ground',$cameraFloor)
    TestFollowCamera $cameraOptions
    $wall = Join-Path $scratch 'camera-wall.cl'
    & $CollisionTool --write-camera-wall $wall
    if ($LASTEXITCODE) { throw 'Could not generate the camera wall fixture' }
    foreach ($frames in @(1, 32)) {
        $report = Join-Path $scratch "wall-$frames.json"
        if ((InvokeHost ($options + @('--team-camera','follow','--team-ground',$wall,
                                       '--frames',"$frames",'--report',$report))) -ne 0) {
            throw ("Camera wall run failed. " + (Get-Content -LiteralPath $report -Raw))
        }
        $r = Get-Content -LiteralPath $report -Raw | ConvertFrom-Json
        $camera = $r.team_camera
        if (!$r.passed -or !$r.stage.shutdown_clean -or $camera.ticks -ne $frames -or
            $r.team_ground.source_triangles -ne 4 -or $r.team_ground.visible_pixels -lt 64 -or
            $r.object_contribution_pixels.Count -ne 3 -or @($r.object_contribution_pixels -lt 4).Count -gt 0) {
            throw "Missing team or terrain behind the camera wall on frame $frames"
        }
        if ($frames -eq 1 -and ($camera.obstruction_polygon -notin @(2,3) -or $camera.eye[2] -ge 3015)) {
            throw 'Camera did not move to the team side of the blocking wall'
        }
        if ($frames -eq 32 -and $null -ne $camera.obstruction_polygon) {
            throw 'Camera still reports an obstruction after the team turned away from the wall'
        }
    }
    $boundedTeam = $jumpOptions + @('--frames','1')
    $stageOnly = @('--stage-prefix',$prefix,'--stage-team','0','--warp','--frames','1')
    if ((InvokeHost ($stageOnly + @('--team-camera','follow'))) -eq 0 -or
        (InvokeHost ($boundedTeam + @('--team-camera','follow','--team-camera','follow'))) -eq 0 -or
        (InvokeHost ($boundedTeam + @('--team-camera','orbit'))) -eq 0 -or
        (InvokeHost ($boundedTeam + @('--team-camera'))) -eq 0) {
        throw 'Accepted a follow camera without a roster, a duplicate option, or an invalid camera value'
    }
    # The short authored jump reaches its final pose at 15 ticks. The first
    # jump changes leader in midair; a second jump exercises the power member.
    $beforeHandoff = $null; $atHandoff = $null; $firstJumpTicks = $null
    foreach ($frames in @(8,23,24,25,90,107,120)) {
        $report = Join-Path $scratch ("jump-clips-$frames.json")
        if ((InvokeHost ($jumpOptions + @('--frames',"$frames",'--report',$report))) -ne 0) {
            throw ("Jump playback failed: " + (Get-Content -LiteralPath $report -Raw))
        }
        $r = Get-Content -LiteralPath $report -Raw | ConvertFrom-Json
        $team = $r.team_control
        $ground = $r.team_ground
        if (!$r.passed -or !$r.stage.shutdown_clean -or $r.stage.frames -ne $frames -or
            $ground.visible_pixels -lt 64 -or $ground.void_recoveries -ne 0 -or
            $r.object_contribution_pixels.Count -ne 3 -or @($r.object_contribution_pixels -lt 4).Count -gt 0 -or
            $team.jump_clip_ticks.Count -ne 3 -or $team.final_clip_seconds.Count -ne 3) {
            throw "Missing terrain, characters, or animation measurements at frame $frames"
        }
        foreach ($role in 0..2) {
            if ($team.move_ticks[$role] + $team.idle_ticks[$role] -ne $frames -or
                $team.sample_frames[$role] -ne $frames -or
                (($team.final_clips[$role] -eq 'forward_jump') -eq $ground.grounded[$role])) {
                throw "Role $role used the wrong action or movement counters at frame $frames"
            }
        }
        if ($frames -eq 90 -or $frames -eq 120) {
            $expectedLandings = if ($frames -eq 90) { 3 } else { 6 }
            if ($ground.landings -ne $expectedLandings -or ($team.final_clips -join ',') -ne 'idle,idle,idle' -or
                @($team.jump_clip_ticks -le 0).Count -gt 0) { throw 'All three roles must animate in the air and settle' }
            if ($frames -eq 90) { $firstJumpTicks = $team.jump_clip_ticks }
        } else {
            $previousTicks = 0
            if ($frames -le 24) { $role = 0; $elapsedTicks = $frames - 7 }
            elseif ($frames -eq 25) {
                $role = 2; $elapsedTicks = $beforeHandoff.jump_clip_ticks[2]
                if ($elapsedTicks -le 0 -or $beforeHandoff.final_clips[2] -ne 'forward_jump') {
                    throw 'Companion must already be jumping before the airborne handoff'
                }
            } else { $role = 1; $elapsedTicks = $frames - 91; $previousTicks = $firstJumpTicks[1] }
            $expectedSeconds = [Math]::Min(0.25, $elapsedTicks / 60.0)
            if ($team.leader -ne $role -or $team.final_clips[$role] -ne 'forward_jump' -or
                $team.jump_clip_ticks[$role] -ne $previousTicks + $elapsedTicks + 1 -or
                [Math]::Abs($team.final_clip_seconds[$role] - $expectedSeconds) -gt 0.00001) {
                throw "Wrong jump clip, age, or end pose at frame $frames for role $role"
            }
        }
        if ($frames -eq 24) { $beforeHandoff = $team }
        if ($frames -eq 25) { $atHandoff = $team }
        if ($frames -eq 8 -and $r.object_contribution_pixels[0] -eq $legacyAirborne.object_contribution_pixels[0]) {
            throw 'The authored jump and locomotion fallback produced the same Sonic pixel contribution'
        }
    }
    # Remove just Tails's optional clip from the generated roster. Sonic's
    # airborne ticks should still select his own jump before the handoff.
    Copy-Item -LiteralPath (Join-Path $dir 'ta_anm.one') -Destination (Join-Path $jumpDir 'ta_anm.one') -Force
    $report = Join-Path $scratch 'mixed-jump-clips.json'
    if ((InvokeHost ($jumpOptions + @('--frames','25','--report',$report))) -ne 0) {
        throw ("Mixed-roster playback failed: " + (Get-Content -LiteralPath $report -Raw))
    }
    $r = Get-Content -LiteralPath $report -Raw | ConvertFrom-Json
    if (!$r.passed -or !$r.stage.shutdown_clean -or $r.team_control.leader -ne 2 -or $r.team_ground.grounded[2] -or
        $r.team_control.jump_clip_ticks[0] -ne $atHandoff.jump_clip_ticks[0] -or
        $r.team_control.jump_clip_ticks[1] -ne $atHandoff.jump_clip_ticks[1] -or
        $r.team_control.jump_clip_ticks[2] -ne 0 -or $r.team_control.final_clips[2] -ne 'move') {
        throw 'The optional jump clip fallback must be independent for each member'
    }
    $groundHash = (Get-FileHash -LiteralPath $ramp).Hash
    $groundAlias = Join-Path $scratch 'slope-alias.json'
    New-Item -ItemType HardLink -Path $groundAlias -Target $ramp | Out-Null
    if ((InvokeHost ($options + @('--team-ground',$ramp,'--frames','1','--report',$groundAlias))) -eq 0 -or
        (Get-FileHash -LiteralPath $ramp).Hash -ne $groundHash) { throw 'Collision input alias guard failed' }
    foreach ($file in @('kn_anm.one','ta.txd')) { TestInputAlias $options (Join-Path $dir $file) }
    Write-Output 'All four story teams passed roster, SET, start locator, movement, handoff and rendering checks. Team Sonic also passed sloped terrain, jump playback, landing and clip fallback.'
} finally {
    $target = [IO.Path]::GetFullPath($scratch)
    if ([IO.Path]::GetDirectoryName($target) -ne $tempRoot -or
        [IO.Path]::GetFileName($target) -notmatch '^heroes-team-stage-[0-9a-f]{32}$') {
        throw 'Unexpected team stage cleanup directory'
    }
    Remove-Item -LiteralPath $target -Recurse -Force
}
