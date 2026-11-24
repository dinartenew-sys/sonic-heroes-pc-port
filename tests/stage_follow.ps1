param([Parameter(Mandatory=$true)][string]$HostPath,
      [Parameter(Mandatory=$true)][string]$FixtureTool,
      [Parameter(Mandatory=$true)][string]$ArchiveTool,
      [Parameter(Mandatory=$true)][string]$FollowTool,
      [string]$EvidenceDir = '', [string]$AssetsPath = '', [switch]$Hardware,
      [string]$TerrainPath = '', [string]$QueryTool = '')
$ErrorActionPreference = 'Stop'
if ($TerrainPath -and !$QueryTool) { throw 'Original terrain verification requires QueryTool' }
$tempRoot = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')
$scratch = if ($EvidenceDir) { [IO.Path]::GetFullPath($EvidenceDir) } else {
    Join-Path $tempRoot ('heroes-stage-follow-' + [guid]::NewGuid().ToString('N'))
}
New-Item -ItemType Directory -Path $scratch -Force | Out-Null
function InvokeHost([string[]]$Arguments) {
    $quoted = foreach ($item in $Arguments) { '"' + $item + '"' }
    $p = Start-Process -FilePath $HostPath -ArgumentList $quoted -WindowStyle Hidden -PassThru
    try {
        $null = $p.Handle
        if (!$p.WaitForExit(30000)) { $p.Kill(); $p.WaitForExit(); throw 'Companion traversal timed out' }
        return $p.ExitCode
    } finally { $p.Dispose() }
}
try {
    $contacts = @(); $manifest = @('heroes_collision_queries 1')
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
        & $FollowTool --write-course $course $team
        if ($LASTEXITCODE) { throw 'Could not generate traversal course' }
        $terrain = if ($TerrainPath) { $TerrainPath } else { Join-Path $course 'course.cl' }
        $before = $null
        foreach ($frames in 56,57,68,97,110,205) {
            $name = "team-$team-frame-$frames"
            $report = Join-Path $scratch ($name+'.json'); $capture = Join-Path $scratch ($name+'.bmp')
            $arguments = @('--team-assets',$assets,'--team-follow-demo','--stage-prefix',(Join-Path $course 's01'),
                '--stage-team',"$team",'--team-ground',$terrain,'--team-camera','follow',
                '--frames',"$frames",'--report',$report,'--capture',$capture)
            if (!$Hardware) { $arguments += '--warp' }
            if ((InvokeHost $arguments) -ne 0) { throw (Get-Content -LiteralPath $report -Raw) }
            $r = Get-Content -LiteralPath $report -Raw | ConvertFrom-Json
            $g = $r.team_ground; $t = $r.team_control
            if (!$r.passed -or !$r.stage.shutdown_clean -or $r.stage.frames -ne $frames -or
                $r.software_renderer -eq [bool]$Hardware -or $r.stage.imported_slots -ne 0 -or
                $t.input_mode -ne 'follow_demo' -or $t.leader -ne 0 -or $t.switch_count -ne 0 -or
                (!$TerrainPath -and $g.source_triangles -ne 6) -or $g.void_recoveries -ne 0 -or $g.body_limits -ne 0 -or
                $g.visible_pixels -lt 64 -or $r.team_camera.ticks -ne $frames -or
                $r.object_contribution_pixels.Count -ne 3 -or
                (Get-Item -LiteralPath $capture).Length -lt 4096) { throw "Traversal lifecycle or render failed: $name" }
            foreach ($role in 0..2) {
                if ($t.sample_frames[$role] -ne $frames -or $r.object_contribution_pixels[$role] -lt 4 -or
                    $g.grounded[$role] -ne ($null -ne $g.ground_polygon[$role]) -or
                    (($t.final_clips[$role] -eq 'forward_jump') -eq $g.grounded[$role])) {
                    throw "Missing character, pose or contact: $name role $role"
                }
            }
            $jumps = if ($frames -lt 57) { 0 } elseif ($frames -lt 99) { 1 } else { 2 }
            $follows = if ($frames -lt 68) { 0 } elseif ($frames -lt 110) { 1 } else { 2 }
            if ($g.jumps -ne $jumps -or ($g.companion_jumps -join ',') -ne "0,$follows,$follows") {
                throw "Jump edge or companion count failed: $name"
            }
            if ($frames -eq 57) {
                if (($g.grounded -join ',') -ne 'False,True,True' -or
                    ($g.pending_companion_jump -join ',') -ne 'False,True,True') {
                    throw "Companions must wait for their takeoff point: $name"
                }
            } else {
                $air = $frames -eq 68 -or $frames -eq 110
                if (@($g.grounded | Where-Object { $_ -eq $air }).Count -or
                    @($g.pending_companion_jump | Where-Object { $_ }).Count) { throw "Traversal phase failed: $name" }
            }
            if ($frames -eq 56) { $before = $r }
            if ($frames -eq 97 -or $frames -eq 205) {
                $landings = 3*$jumps + 3*[int]($team -eq 3)
                if ($g.landings -ne $landings) { throw "Each member must land once per gap: $name" }
                foreach ($p in $t.member_positions) {
                    if (!$TerrainPath -and [Math]::Abs($p[1]-5) -gt 0.001) { throw "Member missed platform height: $name" }
                }
            }
            if ($frames -eq 205) {
                $angle = $before.team_control.yaw * [Math]::PI / 32768
                $origin = $before.team_control.member_positions[0]
                $dx = $t.member_positions[0][0]-$origin[0]; $dz = $t.member_positions[0][2]-$origin[2]
                $forward = $dx*[Math]::Sin($angle) + $dz*[Math]::Cos($angle)
                $side = $dx*[Math]::Cos($angle) - $dz*[Math]::Sin($angle)
                # Each of two sloped landings may discard the unused part of
                # one 1.5-unit stride when it stops at the first foot contact.
                $minimumForward = if ($TerrainPath) { 126 } else { 128.97 }
                if ($forward -lt $minimumForward -or $forward -gt 129.03 -or
                    [Math]::Abs($side-31.5) -gt 0.03 -or
                    ($t.final_clips -join ',') -ne 'idle,idle,idle') { throw "Final turn or settling failed: $name" }
                foreach ($role in 0..2) {
                    if ((!$TerrainPath -and $g.ground_polygon[$role] -lt 4) -or $t.jump_clip_ticks[$role] -lt 2) {
                        throw "Member did not reach the last platform with jump playback: $name role $role"
                    }
                }
            }
            if ($TerrainPath -and ($frames -eq 56 -or $frames -eq 97 -or $frames -eq 205)) {
                foreach ($role in 0..2) {
                    $p = $t.member_positions[$role]
                    $id = "$name-role-$role"
                    $values = @($p[0],($p[1]+0.1),$p[2],0,-0.2,0) | ForEach-Object {
                        ([double]$_).ToString('R',[Globalization.CultureInfo]::InvariantCulture)
                    }
                    $manifest += 'segment "' + $id + '" ' + ($values -join ' ')
                    $contacts += [pscustomobject]@{ id=$id; y=$p[1]; triangles=$g.source_triangles }
                }
            }
        }
    }
    if ($TerrainPath) {
        $queries = Join-Path $scratch 'contacts.queries'; $results = Join-Path $scratch 'contacts.json'
        [IO.File]::WriteAllLines($queries,$manifest,[Text.UTF8Encoding]::new($false))
        & $QueryTool --input $TerrainPath --queries $queries --report $results
        if ($LASTEXITCODE) { throw 'Original terrain contact queries failed' }
        $q = Get-Content -LiteralPath $results -Raw | ConvertFrom-Json
        if (!$q.passed -or $q.results.Count -ne $contacts.Count) { throw 'Missing original terrain contact evidence' }
        for ($i=0; $i -lt $contacts.Count; ++$i) {
            $actual=$q.results[$i]; $expected=$contacts[$i]
            if ($actual.id -ne $expected.id -or !$actual.ok -or !$actual.hit -or $actual.tested_polygons -ne $expected.triangles -or
                [Math]::Abs($actual.contact[1]-$expected.y) -gt 0.001) { throw "Original foot query differs: $($expected.id)" }
        }
        Write-Output 'Four rosters completed two jumps and a turn on original terrain: 24 render runs and 36 exhaustive foot queries. SET objects were disabled.'
    } else {
        Write-Output 'Four rosters crossed two gaps with delayed companion jumps, visible airborne poses, final landings and a turn: 24 host render runs.'
    }
} finally {
    if (!$EvidenceDir) {
        $target = [IO.Path]::GetFullPath($scratch)
        if ([IO.Path]::GetDirectoryName($target) -ne $tempRoot -or
            [IO.Path]::GetFileName($target) -notmatch '^heroes-stage-follow-[0-9a-f]{32}$') { throw 'Unexpected traversal cleanup path' }
        Remove-Item -LiteralPath $target -Recurse -Force
    }
}
