param(
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Release',
    [string]$BuildDirectory,
    [switch]$Hardware
)
$ErrorActionPreference = 'Stop'
$portRoot = Split-Path -Parent $PSScriptRoot
$buildRoot = if ($BuildDirectory) { [IO.Path]::GetFullPath($BuildDirectory) } else { Join-Path $portRoot 'build\win32' }
$inspector = Join-Path $buildRoot ($Configuration + '\HeroesCollisionInspect.exe')
$hostBinary = Join-Path $buildRoot ($Configuration + '\HeroesPortHost.exe')
if (-not (Test-Path -LiteralPath $inspector) -or -not (Test-Path -LiteralPath $hostBinary)) { throw 'Build the collision inspector and Windows host first.' }
$results = @()
foreach ($name in @('s01_wt', 's01_xx', 's01')) {
    $inputFile = (Resolve-Path -LiteralPath (Join-Path $portRoot ('orig\G9SE8P\disc\files\collisions\' + $name + '.cl'))).Path
    $directory = Join-Path $portRoot ('build\collision-validation\' + $name)
    New-Item -ItemType Directory -Force -Path $directory | Out-Null
    $dump = Join-Path $directory 'dump.json'
    & $inspector --input $inputFile --dump $dump --report (Join-Path $directory 'decode.json') | Out-Null
    if ($LASTEXITCODE -ne 0) { throw ('Collision decode failed: ' + $name) }
    $oraclePath = Join-Path $directory 'oracle.json'
    & (Join-Path $PSScriptRoot 'invoke-python.ps1') -ScriptPath (Join-Path $portRoot 'tests\reference_collision_oracle.py') -ScriptArguments @('--input', $inputFile, '--port-dump', $dump, '--report', $oraclePath)
    $oracle = Get-Content -LiteralPath $oraclePath -Raw | ConvertFrom-Json
    if (-not $oracle.passed) { throw ('Independent collision comparison failed: ' + $name) }
    $arguments = @('--collision-self-test', '--collision', ('"' + $inputFile + '"'), '--report', ('"' + (Join-Path $directory 'gpu.json') + '"'), '--capture', ('"' + (Join-Path $directory 'gpu.bmp') + '"'))
    $process = Start-Process -FilePath $hostBinary -ArgumentList $arguments -WindowStyle Hidden -PassThru -Wait
    if ($process.ExitCode -ne 0) { throw ('Collision GPU diagnostic failed: ' + $name) }
    $gpu = Get-Content -LiteralPath (Join-Path $directory 'gpu.json') -Raw | ConvertFrom-Json
    if (-not $gpu.passed -or -not $gpu.collision_preview -or $gpu.verified_texture_bytes -ne 4) { throw 'GPU report did not establish the collision diagnostic.' }
    if ($Hardware) {
        $arguments = @('--collision', ('"' + $inputFile + '"'), '--frames', '120', '--report', ('"' + (Join-Path $directory 'hardware.json') + '"'), '--capture', ('"' + (Join-Path $directory 'hardware.bmp') + '"'))
        $process = Start-Process -FilePath $hostBinary -ArgumentList $arguments -WindowStyle Hidden -PassThru -Wait
        if ($process.ExitCode -ne 0) { throw ('Collision hardware diagnostic failed: ' + $name) }
        $hardwareReport = Get-Content -LiteralPath (Join-Path $directory 'hardware.json') -Raw | ConvertFrom-Json
        if (-not $hardwareReport.passed -or -not $hardwareReport.collision_preview -or $hardwareReport.frames -ne 120) { throw 'Hardware report did not establish the bounded collision preview.' }
    }
    $results += [ordered]@{
        input_name = $name + '.cl'; input_sha256 = (Get-FileHash -LiteralPath $inputFile -Algorithm SHA256).Hash.ToLowerInvariant()
        positions = $gpu.collision_positions; polygons = $gpu.collision_polygons; nodes = $gpu.collision_nodes
        independent_data_passed = $oracle.passed; gpu_passed = $gpu.passed; hardware_checked = [bool]$Hardware
    }
    Write-Output ('Collision verified: {0}, {1} polygons / {2} tree nodes; serialization and static DX11 diagnostic pass.' -f $name, $gpu.collision_polygons, $gpu.collision_nodes)
}
$summary = [ordered]@{ schema_version = 1; passed = $true; check = 'Collision serialization and static diagnostics; no original collision behavior or gameplay'; resources = $results }
[IO.File]::WriteAllText((Join-Path $portRoot 'build\collision-validation\summary.json'), ($summary | ConvertTo-Json -Depth 5) + [Environment]::NewLine, (New-Object Text.UTF8Encoding($false)))
