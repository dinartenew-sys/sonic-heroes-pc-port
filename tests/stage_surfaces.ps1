param([Parameter(Mandatory=$true)][string]$HostPath,
      [Parameter(Mandatory=$true)][string]$FixtureTool,
      [Parameter(Mandatory=$true)][string]$ArchiveTool,
      [Parameter(Mandatory=$true)][string]$CollisionTool,
      [Parameter(Mandatory=$true)][string]$OutputDirectory)
$ErrorActionPreference = 'Stop'
$scratch = Join-Path ([IO.Path]::GetFullPath($OutputDirectory)) ([guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $scratch -Force | Out-Null
$dff=Join-Path $scratch 'model.dff'
$anm=Join-Path $scratch 'clip.anm'
$assets=Join-Path $scratch 'assets'
$prefix=Join-Path $scratch 's01'
& $FixtureTool --write-fixtures $dff $anm
if ($LASTEXITCODE) { throw 'Surface model fixtures failed' }
& $ArchiveTool --write-action-fixtures $assets $dff $anm
if ($LASTEXITCODE) { throw 'Surface animation fixtures failed' }
[IO.File]::WriteAllBytes(($prefix+'_PB.bin'), [byte[]]::new(0x18000))
$fixtures=@{'plain'='--write-action-floor'; 'support'='--write-surface-support'; 'room'='--write-surface-solid-room'; 'excluded'='--write-surface-room'}
foreach ($name in $fixtures.Keys) {
    & $CollisionTool $fixtures[$name] (Join-Path $scratch ($name+'.cl'))
    if ($LASTEXITCODE) { throw "Surface fixture failed: $name" }
}
function Run([string]$Name,[int]$Team,[int]$Frames) {
    $stem=Join-Path $scratch "$Name-$Team-$Frames"
    $arguments=@('--team-assets',$assets,'--team-action-demo','--warp','--stage-prefix',$prefix,
        '--stage-team',"$Team",'--team-ground',(Join-Path $scratch ($Name+'.cl')),
        '--team-camera','follow','--frames',"$Frames",'--report',($stem+'.json'),'--capture',($stem+'.bmp'))
    $quoted=foreach($item in $arguments) { '"'+$item+'"' }
    $process=Start-Process -FilePath $HostPath -ArgumentList $quoted -WindowStyle Hidden -PassThru
    try {
        $null=$process.Handle
        if (!$process.WaitForExit(30000)) { $process.Kill(); $process.WaitForExit(); throw 'Surface host timeout' }
        if ($process.ExitCode) { throw "Surface host failed: $stem" }
    } finally { $process.Dispose() }
    $r=Get-Content -LiteralPath ($stem+'.json') -Raw | ConvertFrom-Json
    if (!$r.passed -or !$r.software_renderer -or !$r.stage.shutdown_clean -or $r.stage.frames -ne $Frames -or
        $r.team_ground.void_recoveries -ne 0 -or $r.team_ground.body_limits -ne 0 -or
        $r.team_ground.visible_pixels -lt 64 -or $r.team_ground.surface.Count -ne 3) {
        throw "Missing surface execution/render evidence: $stem"
    }
    for($role=0;$role -lt 3;++$role) {
        $s=$r.team_ground.surface[$role]
        if ($r.team_ground.grounded[$role]) {
            if ($null -eq $s -or $null -eq $r.team_ground.ground_polygon[$role]) { throw 'Grounded metadata missing' }
            $expectedAttribute=if($Name -ne 'plain') {1073741824} else {0}
            $expectedGroup=if($expectedAttribute) {33059} else {0}
            if ($s.attribute -ne $expectedAttribute -or $s.group -ne $expectedGroup -or ($s.normal -join ',') -ne '0,1,0') {
                throw 'Raw support metadata or geometric normal differs'
            }
        } elseif ($null -ne $s) { throw 'Airborne member retains stale support metadata' }
    }
    return $r
}
foreach($team in 0..3) {
    foreach($frame in @(60,160,270)) {
        $plain=Run 'plain' $team $frame
        $filtered=Run 'support' $team $frame
        for($role=0;$role -lt 3;++$role) {
            for($axis=0;$axis -lt 3;++$axis) {
                if ([Math]::Abs($plain.team_control.member_positions[$role][$axis]-$filtered.team_control.member_positions[$role][$axis]) -gt .001) {
                    throw 'Excluded overlay altered normal team movement or landing'
                }
            }
        }
        if (@($plain.object_contribution_pixels -ge 4).Count -ne 3) { throw 'Reference roster did not render all members' }
        if($frame -eq 160 -and @($filtered.object_contribution_pixels -ge 4).Count -ne 3) {
            throw 'All three airborne members must render above excluded support'
        }
    }
}
$blocked=Run 'room' 0 60
$free=Run 'excluded' 0 60
if ($blocked.team_ground.wall_contacts[0] -lt 1 -or $free.team_ground.wall_contacts[0] -ne 0 -or
    $free.team_control.member_positions[0][2] -ge $blocked.team_control.member_positions[0][2]-1) {
    throw 'Excluded wall did not permit the normal dash through its geometry'
}
$roof=Run 'room' 0 213
$sky=Run 'excluded' 0 213
if ($roof.team_ground.ceiling_contacts[2] -lt 1 -or $sky.team_ground.ceiling_contacts[2] -ne 0 -or
    $sky.team_control.member_positions[2][1] -le 65 -or
    @($sky.object_contribution_pixels -ge 4).Count -ne 3) {
    throw 'Excluded ceiling did not permit visible carried flight through its geometry'
}
Write-Output "Static surface host: 28 WARP runs passed across four rosters, support metadata, wall/ceiling response and clean shutdown. Evidence: $scratch"
