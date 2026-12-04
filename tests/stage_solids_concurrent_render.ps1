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
if ($LASTEXITCODE) { throw 'Concurrent-solid model fixture failed' }
& $ArchiveTool --write-action-fixtures $assets $dff $anm
if ($LASTEXITCODE) { throw 'Concurrent-solid animation fixtures failed' }
& $CollisionTool --write-action-floor $ground
if ($LASTEXITCODE) { throw 'Concurrent-solid floor fixture failed' }
[IO.File]::WriteAllBytes(($prefix+'_PB.bin'),[byte[]]::new(0x18000))
foreach ($team in 0..3) {
    foreach ($frames in @(60,70,80,100)) {
        $stem=Join-Path $scratch "concurrent-$team-$frames"
        $arguments=@('--team-assets',$assets,'--team-concurrent-solid-demo','--warp','--stage-prefix',$prefix,
            '--stage-team',"$team",'--team-ground',$ground,'--team-camera','follow','--frames',"$frames",
            '--report',($stem+'.json'),'--capture',($stem+'.bmp'))
        $quoted=foreach($item in $arguments) { '"'+$item+'"' }
        $process=Start-Process -FilePath $HostPath -ArgumentList $quoted -WindowStyle Hidden -PassThru
        try {
            $null=$process.Handle
            if (!$process.WaitForExit(30000)) { $process.Kill(); $process.WaitForExit(); throw 'Concurrent-solid render timeout' }
            if ($process.ExitCode) { throw "Concurrent-solid host failed: $stem" }
        } finally { $process.Dispose() }
        $r=Get-Content -LiteralPath ($stem+'.json') -Raw | ConvertFrom-Json
        if (!$r.passed -or !$r.software_renderer -or !$r.stage.shutdown_clean -or
            $r.stage.frames -ne $frames -or $r.team_control.input_mode -ne 'concurrent_solid_demo' -or
            $r.team_ground.body_limits -ne 0 -or $r.team_ground.void_recoveries -ne 0 -or
            $r.team_ground.solids.Count -ne 2 -or $r.team_ground.solid_visible_pixels -lt 64) {
            throw "Concurrent-solid host execution or rendering failed: $stem"
        }
        if (@($r.object_contribution_pixels | Where-Object {$_ -ge 4}).Count -ne 3) {
            throw "All three authored members must be visible: $stem"
        }
        if (@($r.team_ground.body_overlap | Where-Object {$null -ne $_}).Count -ne 0 -or
            @($r.team_ground.body_overlap_ticks | Where-Object {$_ -ne 0}).Count -ne 0) {
            throw "Concurrent support motion left a body overlap: $stem"
        }
        $supportIndex=0
        if ($frames -ge 80) { $supportIndex=1 }
        $expectedSolid=$r.team_ground.solids[$supportIndex].id
        $leader=$r.team_control.leader
        if (!$r.team_ground.grounded[$leader] -or $null -eq $r.team_ground.solid[$leader] -or
            $r.team_ground.solid[$leader].id -ne $expectedSolid) {
            throw "Support identity did not match the moving-deck handoff at frame ${frames}: $stem"
        }
        for ($axis=0;$axis -lt 3;++$axis) {
            $anchor=$r.team_ground.solids[$supportIndex].position[$axis]+
                $r.team_ground.solid[$leader].local[$axis]
            if ([Math]::Abs($r.team_control.member_positions[$leader][$axis]-$anchor) -gt .002) {
                throw "Rendered support transform differs from the leader anchor: $stem"
            }
        }
    }
}
Write-Output "Concurrent moving supports: 16 authored WARP runs passed; evidence $scratch"
