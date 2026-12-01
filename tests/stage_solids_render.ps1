param([Parameter(Mandatory=$true)][string]$HostPath,
      [Parameter(Mandatory=$true)][string]$FixtureTool,
      [Parameter(Mandatory=$true)][string]$ArchiveTool,
      [Parameter(Mandatory=$true)][string]$CollisionTool,
      [Parameter(Mandatory=$true)][string]$OutputDirectory)
$ErrorActionPreference='Stop'
$scratch=Join-Path ([IO.Path]::GetFullPath($OutputDirectory)) ([guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $scratch -Force | Out-Null
$dff=Join-Path $scratch 'model.dff'
$anm=Join-Path $scratch 'clip.anm'
$assets=Join-Path $scratch 'assets'
$prefix=Join-Path $scratch 's01'
$ground=Join-Path $scratch 'floor.cl'
& $FixtureTool --write-fixtures $dff $anm
if ($LASTEXITCODE) { throw 'Solid model fixture failed' }
& $ArchiveTool --write-action-fixtures $assets $dff $anm
if ($LASTEXITCODE) { throw 'Solid animation fixtures failed' }
& $CollisionTool --write-action-floor $ground
if ($LASTEXITCODE) { throw 'Solid floor fixture failed' }
[IO.File]::WriteAllBytes(($prefix+'_PB.bin'),[byte[]]::new(0x18000))
foreach ($team in 0..3) {
    foreach ($frames in @(100,135,175,200)) {
        $stem=Join-Path $scratch "solid-$team-$frames"
        $arguments=@('--team-assets',$assets,'--team-solid-demo','--warp','--stage-prefix',$prefix,
            '--stage-team',"$team",'--team-ground',$ground,'--team-camera','follow','--frames',"$frames",
            '--report',($stem+'.json'),'--capture',($stem+'.bmp'))
        $quoted=foreach($item in $arguments) { '"'+$item+'"' }
        $process=Start-Process -FilePath $HostPath -ArgumentList $quoted -WindowStyle Hidden -PassThru
        try {
            $null=$process.Handle
            if (!$process.WaitForExit(30000)) { $process.Kill(); $process.WaitForExit(); throw 'Solid render timeout' }
            if ($process.ExitCode) { throw "Solid host failed: $stem" }
        } finally { $process.Dispose() }
        $r=Get-Content -LiteralPath ($stem+'.json') -Raw | ConvertFrom-Json
        if (!$r.passed -or !$r.software_renderer -or !$r.stage.shutdown_clean -or $r.stage.frames -ne $frames -or
            $r.team_ground.body_limits -ne 0 -or $r.team_ground.void_recoveries -ne 0) {
            throw "Solid host execution failed: $stem"
        }
        if (@($r.object_contribution_pixels | Where-Object {$_ -ge 4}).Count -ne 3) {
            throw "All three authored members must be visible: $stem"
        }
        if ($r.team_ground.body_overlap.Count -ne 3 -or
            @($r.team_ground.body_overlap | Where-Object {$null -ne $_}).Count -ne 0 -or
            @($r.team_ground.body_overlap_ticks | Where-Object {$_ -ne 0}).Count -ne 0 -or
            @($r.team_ground.body_recoveries | Where-Object {$_ -ne 0}).Count -ne 0) {
            throw "Normal platform travel reported unresolved penetration or recovery: $stem"
        }
        if ($frames -eq 200) {
            if ($r.team_ground.solids.Count -ne 0 -or $r.team_ground.solid_visible_pixels -ne 0 -or
                @($r.team_ground.solid | Where-Object {$null -ne $_}).Count -ne 0) {
                throw "Removed platform retains geometry or support: $stem"
            }
            for ($role=0;$role -lt 3;++$role) {
                if (!$r.team_ground.grounded[$role] -or $null -eq $r.team_ground.ground_polygon[$role] -or
                    [Math]::Abs($r.team_control.member_positions[$role][1]-5) -gt .002) {
                    throw "Platform removal did not return the member to terrain: $stem"
                }
            }
        } else {
            if ($r.team_ground.solids.Count -ne 2 -or $r.team_ground.solid_visible_pixels -lt 64) {
                throw "Elevator and barrier are not present in the rendered scene: $stem"
            }
            $leader=$r.team_control.leader
            if ($r.team_ground.wall_contacts[$leader] -le 0) {
                throw "Elevator did not stop the leader at the authored barrier: $stem"
            }
            if ($frames -eq 135) {
                if ($r.team_ground.jumps -ne 1 -or $null -ne $r.team_ground.solid[$leader] -or $r.team_ground.grounded[$leader]) {
                    throw "Jump did not detach platform support: $stem"
                }
            } else {
                for ($role=0;$role -lt 3;++$role) {
                    if (!$r.team_ground.grounded[$role] -or $null -eq $r.team_ground.solid[$role] -or
                        $r.team_ground.solid[$role].id -ne $r.team_ground.solids[0].id -or
                        [Math]::Abs($r.team_control.member_positions[$role][1]-($r.team_ground.solids[0].position[1]+2)) -gt .002) {
                        throw "Member lost visible platform support: $stem"
                    }
                    for ($axis=0;$axis -lt 3;++$axis) {
                        $anchor=$r.team_ground.solids[0].position[$axis]+$r.team_ground.solid[$role].local[$axis]
                        if ([Math]::Abs($r.team_control.member_positions[$role][$axis]-$anchor) -gt .002) {
                            throw "Rendered transform differs from support anchor: $stem"
                        }
                    }
                }
            }
        }
    }
}
Write-Output "Interacting solids: 16 authored WARP runs passed; evidence $scratch"
