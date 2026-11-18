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
if (-not $WorldPath) {
    $WorldPath = Join-Path $portRoot 'build\world-validation\s01-ons-10.bsp'
    $archiveTool = Join-Path $buildRoot ($Configuration + '\HeroesArchive.exe')
    & $archiveTool --input (Join-Path $portRoot 'orig\G9SE8P\disc\files\s01.one') --entry 55 --output $WorldPath | Out-Null
    if ($LASTEXITCODE -ne 0) { throw 'Seaside Hill world entry extraction failed.' }
}
if (-not $TexturePath) { $TexturePath = Join-Path $portRoot 'orig\G9SE8P\disc\files\textures\s01.txd' }
$inputFile = (Resolve-Path -LiteralPath $WorldPath).Path
$textureFile = (Resolve-Path -LiteralPath $TexturePath).Path
$outputDirectory = Join-Path $portRoot ('build\world-validation\' + [IO.Path]::GetFileNameWithoutExtension($inputFile))
New-Item -ItemType Directory -Force -Path $outputDirectory | Out-Null
$inspector = Join-Path $buildRoot ($Configuration + '\HeroesWorldInspect.exe')
$hostBinary = Join-Path $buildRoot ($Configuration + '\HeroesPortHost.exe')
if (-not (Test-Path -LiteralPath $inspector) -or -not (Test-Path -LiteralPath $hostBinary)) { throw 'Build the Windows world tools first.' }
& (Join-Path $PSScriptRoot 'verify-reference.ps1')
$dumpPath = Join-Path $outputDirectory 'decoded-world.json'
$decodeReport = Join-Path $outputDirectory 'decode.json'
& $inspector --input $inputFile --dump $dumpPath --report $decodeReport | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'Static world conversion failed; inspect the local decode report.' }
$metadata = Get-Content -LiteralPath $decodeReport -Raw | ConvertFrom-Json
if (-not $metadata.passed) { throw 'World converter did not report success.' }

$oracleReport = Join-Path $outputDirectory 'world-oracle.json'
& (Join-Path $PSScriptRoot 'invoke-python.ps1') -ScriptPath (Join-Path $portRoot 'tests\reference_world_oracle.py') -ScriptArguments @('--input',$inputFile,'--port-dump',$dumpPath,'--port-report',$decodeReport,'--report',$oracleReport)
if ($LASTEXITCODE -ne 0) { throw 'Independent world-data comparison failed.' }
$oracle = Get-Content -LiteralPath $oracleReport -Raw | ConvertFrom-Json
if (-not $oracle.passed) { throw 'Independent world-data report contains differences.' }

$gpuReport = Join-Path $outputDirectory 'gpu.json'
$gpuCapture = Join-Path $outputDirectory 'gpu.bmp'
$gpuArguments = @('--world-self-test', '--world', ('"' + $inputFile + '"'), '--world-textures', ('"' + $textureFile + '"'),
    '--report', ('"' + $gpuReport + '"'), '--capture', ('"' + $gpuCapture + '"'))
$gpuProcess = Start-Process -FilePath $hostBinary -ArgumentList $gpuArguments -WindowStyle Hidden -PassThru -Wait
if ($gpuProcess.ExitCode -ne 0) { throw 'Headless DX11 world check failed; inspect the local GPU report.' }
$gpu = Get-Content -LiteralPath $gpuReport -Raw | ConvertFrom-Json
if (-not $gpu.passed) { throw 'DX11 world test did not report success.' }

if ($Hardware) {
    $hardwareReport = Join-Path $outputDirectory 'hardware.json'
    $hardwareCapture = Join-Path $outputDirectory 'hardware.bmp'
    $hardwareArguments = @('--world', ('"' + $inputFile + '"'), '--world-textures', ('"' + $textureFile + '"'), '--frames', '120',
        '--report', ('"' + $hardwareReport + '"'), '--capture', ('"' + $hardwareCapture + '"'))
    $hardwareProcess = Start-Process -FilePath $hostBinary -ArgumentList $hardwareArguments -WindowStyle Hidden -PassThru -Wait
    if ($hardwareProcess.ExitCode -ne 0) { throw 'Bounded hardware-window world run failed.' }
    $hardwareResult = Get-Content -LiteralPath $hardwareReport -Raw | ConvertFrom-Json
    if (-not $hardwareResult.passed -or $hardwareResult.frames -ne 120) { throw 'Hardware world run did not complete its frame limit.' }
    Write-Output ('Window rendering: ' + $hardwareResult.adapter)
}
$summary = [ordered]@{
    schema_version = 1
    passed = $true
    check = 'Static world data and DX11 textured geometry; no original-game lighting, animation or framebuffer comparison'
    input_name = [IO.Path]::GetFileName($inputFile)
    input_sha256 = (Get-FileHash -LiteralPath $inputFile -Algorithm SHA256).Hash.ToLowerInvariant()
    texture_dictionary = [IO.Path]::GetFileName($textureFile)
    texture_sha256 = (Get-FileHash -LiteralPath $textureFile -Algorithm SHA256).Hash.ToLowerInvariant()
    frame_count = $metadata.frame_count
    geometry_count = $metadata.geometry_count
    atomic_count = $metadata.atomic_count
    vertex_count = $metadata.vertex_count
    triangle_count = $metadata.triangle_count
    mesh_count = $metadata.mesh_count
    material_count = $metadata.material_count
    texture_names = $metadata.texture_names
    independent_world_passed = $oracle.passed
    gpu_world_passed = $gpu.passed
    hardware_window_checked = [bool]$Hardware
}
[IO.File]::WriteAllText((Join-Path $outputDirectory 'summary.json'),($summary | ConvertTo-Json -Depth 5) + [Environment]::NewLine,(New-Object Text.UTF8Encoding($false)))
Write-Output ('Static world verified: {0}, {1} vertices / {2} triangles; data and DX11 checks pass.' -f [IO.Path]::GetFileName($inputFile),$metadata.vertex_count,$metadata.triangle_count)
