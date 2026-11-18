param(
    [string]$WorldPath,
    [string]$TexturePath,
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Release',
    [switch]$Hardware,
    [string]$BuildDirectory
)
$ErrorActionPreference = 'Stop'
$portRoot = Split-Path -Parent $PSScriptRoot
$buildRoot = if ($BuildDirectory) { [IO.Path]::GetFullPath($BuildDirectory) } else { Join-Path $portRoot 'build\win32' }
if (-not $WorldPath) { $WorldPath = Join-Path $portRoot 'build\archive-validation\s01\entries\S01_AFNS_07.RG1' }
if (-not $TexturePath) { $TexturePath = Join-Path $portRoot 'orig\G9SE8P\disc\files\textures\s01.txd' }
$inputFile = (Resolve-Path -LiteralPath $WorldPath).Path
$textureFile = (Resolve-Path -LiteralPath $TexturePath).Path
$outputDirectory = Join-Path $portRoot ('build\native-world-validation\' + [IO.Path]::GetFileNameWithoutExtension($inputFile))
New-Item -ItemType Directory -Force -Path $outputDirectory | Out-Null
$inspector = Join-Path $buildRoot ($Configuration + '\HeroesWorldInspect.exe')
$hostBinary = Join-Path $buildRoot ($Configuration + '\HeroesPortHost.exe')
if (-not (Test-Path -LiteralPath $inspector) -or -not (Test-Path -LiteralPath $hostBinary)) { throw 'Build the Windows world tools first.' }
$dumpPath = Join-Path $outputDirectory 'decoded-world.json'
$decodeReport = Join-Path $outputDirectory 'decode.json'
& $inspector --native --input $inputFile --dump $dumpPath --report $decodeReport | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'Native world conversion failed.' }
$oracle = & (Join-Path $PSScriptRoot 'build-native-world-oracle.ps1')
$oracleReport = Join-Path $outputDirectory 'external-oracle.json'
& (Join-Path $PSScriptRoot 'invoke-python.ps1') -ScriptPath (Join-Path $portRoot 'tests\reference_native_world_external_oracle.py') -ScriptArguments @('--input', $inputFile, '--oracle', $oracle, '--source-cache', (Join-Path $portRoot 'local\native-world-oracle\sources'), '--port-dump', $dumpPath, '--report', $oracleReport, '--port-root', $portRoot)
$external = Get-Content -LiteralPath $oracleReport -Raw | ConvertFrom-Json
if (-not $external.ok) { throw 'Constrained external native-data comparison failed.' }
$gpuArguments = @('--world-self-test', '--native', '--world', ('"' + $inputFile + '"'), '--world-textures', ('"' + $textureFile + '"'),
    '--report', ('"' + (Join-Path $outputDirectory 'gpu.json') + '"'), '--capture', ('"' + (Join-Path $outputDirectory 'gpu.bmp') + '"'))
$gpuProcess = Start-Process -FilePath $hostBinary -ArgumentList $gpuArguments -WindowStyle Hidden -PassThru -Wait
if ($gpuProcess.ExitCode -ne 0) { throw 'Native-world DX11 check failed.' }
$gpuReport = Get-Content -LiteralPath (Join-Path $outputDirectory 'gpu.json') -Raw | ConvertFrom-Json
if (-not $gpuReport.passed -or -not $gpuReport.native_world) { throw 'GPU report did not establish a native-world pass.' }
if ($Hardware) {
    $hardwareArguments = @('--native', '--world', ('"' + $inputFile + '"'), '--world-textures', ('"' + $textureFile + '"'), '--frames', '120',
        '--report', ('"' + (Join-Path $outputDirectory 'hardware.json') + '"'), '--capture', ('"' + (Join-Path $outputDirectory 'hardware.bmp') + '"'))
    $hardwareProcess = Start-Process -FilePath $hostBinary -ArgumentList $hardwareArguments -WindowStyle Hidden -PassThru -Wait
    if ($hardwareProcess.ExitCode -ne 0) { throw 'Native-world hardware preview failed.' }
    $hardwareReport = Get-Content -LiteralPath (Join-Path $outputDirectory 'hardware.json') -Raw | ConvertFrom-Json
    if (-not $hardwareReport.passed -or -not $hardwareReport.native_world -or $hardwareReport.frames -ne 120) { throw 'Hardware report did not establish the bounded native run.' }
}
$metadata = Get-Content -LiteralPath $decodeReport -Raw | ConvertFrom-Json
$summary = [ordered]@{
    schema_version = 1; passed = $true
    check = 'Constrained external native-data conversion and static DX11 preview; no original renderer/gameplay parity'
    input_name = [IO.Path]::GetFileName($inputFile)
    input_sha256 = (Get-FileHash -LiteralPath $inputFile -Algorithm SHA256).Hash.ToLowerInvariant()
    vertex_count = $metadata.vertex_count; triangle_count = $metadata.triangle_count
    declared_triangles = $metadata.declared_triangles; dropped_degenerate_triangles = $metadata.degenerate_triangles
    external_oracle_passed = $external.ok; gpu_passed = $gpuReport.passed; hardware_checked = [bool]$Hardware
}
[IO.File]::WriteAllText((Join-Path $outputDirectory 'summary.json'), ($summary | ConvertTo-Json -Depth 4) + [Environment]::NewLine, (New-Object Text.UTF8Encoding($false)))
Write-Output ('Native world verified: {0}, {1} vertices / {2} emitted triangles; constrained external data and DX11 checks pass.' -f [IO.Path]::GetFileName($inputFile), $metadata.vertex_count, $metadata.triangle_count)
