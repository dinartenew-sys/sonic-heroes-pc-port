param([Parameter(Mandatory=$true)][string]$HostPath,
      [Parameter(Mandatory=$true)][string]$FixtureTool,
      [Parameter(Mandatory=$true)][string]$ArchiveTool,
      [Parameter(Mandatory=$true)][string]$RouteTool,
      [string]$EvidenceDir = '', [string]$AssetsPath = '', [switch]$Hardware)
$ErrorActionPreference = 'Stop'
$tempRoot = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')
$scratch = if ($EvidenceDir) { [IO.Path]::GetFullPath($EvidenceDir) } else {
    Join-Path $tempRoot ('heroes-stage-route-' + [guid]::NewGuid().ToString('N'))
}
New-Item -ItemType Directory -Path $scratch -Force | Out-Null
function InvokeHost([string[]]$Arguments) {
    $quoted = foreach ($item in $Arguments) { '"' + $item + '"' }
    $p = Start-Process -FilePath $HostPath -ArgumentList $quoted -WindowStyle Hidden -PassThru
    try {
        $null = $p.Handle
        if (!$p.WaitForExit(30000)) { $p.Kill(); $p.WaitForExit(); throw 'Ground route timed out' }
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
    foreach ($team in 0..3) {
        $course = Join-Path $scratch "course-$team"
        & $RouteTool --write-course $course $team
        if ($LASTEXITCODE) { throw 'Could not generate ground-route course' }
        $start = $null
        foreach ($frames in 50,90,130,180,284) {
            $name = "team-$team-frame-$frames"
            $report = Join-Path $scratch ($name+'.json'); $capture = Join-Path $scratch ($name+'.bmp')
            $arguments = @('--team-assets',$assets,'--team-route-demo','--stage-prefix',(Join-Path $course 's01'),
                '--stage-team',"$team",'--team-ground',(Join-Path $course 'course.cl'),'--team-camera','follow',
                '--frames',"$frames",'--report',$report,'--capture',$capture)
            if (!$Hardware) { $arguments += '--warp' }
            if ((InvokeHost $arguments) -ne 0) { throw (Get-Content -LiteralPath $report -Raw) }
            $r = Get-Content -LiteralPath $report -Raw | ConvertFrom-Json
            $g = $r.team_ground; $t = $r.team_control
            if (!$r.passed -or !$r.stage.shutdown_clean -or $r.stage.frames -ne $frames -or
                $r.software_renderer -eq [bool]$Hardware -or $r.stage.imported_slots -ne 0 -or
                $t.input_mode -ne 'route_demo' -or $t.leader -ne 0 -or $t.switch_count -ne 0 -or
                $g.source_triangles -ne 22 -or $g.void_recoveries -ne 0 -or $g.body_limits -ne 0 -or
                $g.jumps -ne 0 -or ($g.route_wait_ticks -join ',') -ne '0,0,0' -or $g.route_points -gt 512 -or
                $g.visible_pixels -lt 64 -or $r.team_camera.ticks -ne $frames -or
                $r.object_contribution_pixels.Count -ne 3 -or
                (Get-Item -LiteralPath $capture).Length -lt 4096) { throw "Ground-route lifecycle or rendering failed: $name" }
            foreach ($role in 0..2) {
                # Single file can occlude a small member behind Big. Require
                # every member's pixels at the clear start/final formation;
                # intermediate frames still verify sampling and body state.
                if ($t.sample_frames[$role] -ne $frames -or
                    (($frames -eq 50 -or $frames -eq 284) -and $r.object_contribution_pixels[$role] -lt 4) -or
                    !$g.grounded[$role] -or $null -eq $g.ground_polygon[$role] -or $g.wall_contacts[$role] -ne 0 -or
                    $g.ceiling_contacts[$role] -ne 0 -or $g.companion_jumps[$role] -ne 0) {
                    throw "Missing member, support or collision clearance: $name role $role"
                }
            }
            if ($frames -eq 50) { $start = $r }
            if ($frames -eq 90 -or $frames -eq 130 -or $frames -eq 180) {
                if (@($r.object_contribution_pixels | Where-Object { $_ -ge 4 }).Count -lt 2) {
                    throw "Route view obscured the whole formation: $name"
                }
                if (!$g.following_route[1] -or !$g.following_route[2] -or
                    $g.route_ticks[1] -eq 0 -or $g.route_ticks[2] -eq 0) { throw "Companions did not use the narrow route: $name" }
                $a=$t.member_positions[1]; $b=$t.member_positions[2]
                $separation=[Math]::Sqrt([Math]::Pow($a[0]-$b[0],2)+[Math]::Pow($a[2]-$b[2],2))
                if ($separation -lt 5) { throw "Single-file members converged: $name" }
            }
            if ($frames -eq 284) {
                if (($g.following_route -join ',') -ne 'False,False,False' -or
                    ($t.final_clips -join ',') -ne 'idle,idle,idle' -or $g.landings -ne (3*[int]($team -eq 3))) {
                    throw "Formation did not settle after the route: $name"
                }
                $angle=$start.team_control.yaw*[Math]::PI/32768
                $origin=$start.team_control.member_positions[0]
                foreach ($role in 0..2) {
                    $p=$t.member_positions[$role]
                    $dx=$p[0]-$origin[0]; $dz=$p[2]-$origin[2]
                    $forward=$dx*[Math]::Sin($angle)+$dz*[Math]::Cos($angle)
                    $side=$dx*[Math]::Cos($angle)-$dz*[Math]::Sin($angle)
                    $expectedSide=@(72,65,79)[$role]; $expectedForward=@(159,149,149)[$role]
                    if ([Math]::Abs($side-$expectedSide) -gt 0.03 -or [Math]::Abs($forward-$expectedForward) -gt 0.03 -or
                        [Math]::Abs($p[1]-17.5) -gt 0.001) { throw "Wrong final formation: $name role $role" }
                }
            }
        }
    }
    Write-Output 'Four rosters passed narrow-route single-file movement, two turns, a rising walkway and formation restoration: 20 host render runs.'
} finally {
    if (!$EvidenceDir) {
        $target = [IO.Path]::GetFullPath($scratch)
        if ([IO.Path]::GetDirectoryName($target) -ne $tempRoot -or
            [IO.Path]::GetFileName($target) -notmatch '^heroes-stage-route-[0-9a-f]{32}$') { throw 'Unexpected route cleanup path' }
        Remove-Item -LiteralPath $target -Recurse -Force
    }
}
