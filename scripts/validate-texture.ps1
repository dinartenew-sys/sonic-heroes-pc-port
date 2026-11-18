param(
    [string]$TexturePath,
    [ValidateRange(0, 4095)][int]$TextureIndex = 0,
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Release',
    [switch]$Hardware
)
$ErrorActionPreference = 'Stop'
$portRoot = Split-Path -Parent $PSScriptRoot
if (-not $TexturePath) { $TexturePath = Join-Path $portRoot 'orig\G9SE8P\disc\files\startLoad.txd' }
$inputFile = (Resolve-Path -LiteralPath $TexturePath).Path
$outputDirectory = Join-Path $portRoot ('build\texture-validation\' + [IO.Path]::GetFileNameWithoutExtension($inputFile) + '-' + $TextureIndex)
New-Item -ItemType Directory -Force -Path $outputDirectory | Out-Null
$decoder = Join-Path $portRoot ('build\win32\' + $Configuration + '\HeroesTextureDecode.exe')
$hostBinary = Join-Path $portRoot ('build\win32\' + $Configuration + '\HeroesPortHost.exe')
if (-not (Test-Path -LiteralPath $decoder) -or -not (Test-Path -LiteralPath $hostBinary)) { throw 'Build the Windows port tools first.' }
& (Join-Path $PSScriptRoot 'verify-reference.ps1')
$rgbaPath = Join-Path $outputDirectory 'decoded.rgba'
$decodeReport = Join-Path $outputDirectory 'decode.json'
& $decoder --input $inputFile --index $TextureIndex --rgba $rgbaPath --report $decodeReport | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'Texture conversion failed; inspect the local decode report.' }
$metadata = Get-Content -LiteralPath $decodeReport -Raw | ConvertFrom-Json
if (-not $metadata.passed) { throw 'Texture converter did not report success.' }

$oracleReport = Join-Path $outputDirectory 'dolphin-oracle.json'
& (Join-Path $PSScriptRoot 'invoke-python.ps1') -ScriptPath (Join-Path $portRoot 'tests\reference_texture_oracle.py') -ScriptArguments @('--input',$inputFile,'--index',[string]$TextureIndex,'--port-rgba',$rgbaPath,'--report',$oracleReport)
if ($LASTEXITCODE -ne 0) { throw 'Independent Dolphin pixel comparison failed.' }
$oracle = Get-Content -LiteralPath $oracleReport -Raw | ConvertFrom-Json
if (-not $oracle.passed -or $oracle.different_bytes -ne 0) { throw 'Independent pixel report has differences.' }

$gpuReport = Join-Path $outputDirectory 'gpu.json'
$gpuCapture = Join-Path $outputDirectory 'gpu.bmp'
$gpuArguments = @('--texture-self-test', '--texture', ('"' + $inputFile + '"'), '--texture-index', $TextureIndex,
    '--report', ('"' + $gpuReport + '"'), '--capture', ('"' + $gpuCapture + '"'))
$gpuProcess = Start-Process -FilePath $hostBinary -ArgumentList $gpuArguments -WindowStyle Hidden -PassThru -Wait
if ($gpuProcess.ExitCode -ne 0) { throw 'Headless DX11 texture check failed; inspect the local GPU report.' }
$gpu = Get-Content -LiteralPath $gpuReport -Raw | ConvertFrom-Json
if (-not $gpu.passed -or $gpu.mismatched_pixels -ne 0) { throw 'DX11 texture readback has differences.' }

if ($Hardware) {
    $hardwareReport = Join-Path $outputDirectory 'hardware.json'
    $hardwareCapture = Join-Path $outputDirectory 'hardware.bmp'
    $hardwareArguments = @('--texture', ('"' + $inputFile + '"'), '--texture-index', $TextureIndex, '--frames', '120',
        '--report', ('"' + $hardwareReport + '"'), '--capture', ('"' + $hardwareCapture + '"'))
    $hardwareProcess = Start-Process -FilePath $hostBinary -ArgumentList $hardwareArguments -WindowStyle Hidden -PassThru -Wait
    if ($hardwareProcess.ExitCode -ne 0) { throw 'Bounded hardware-window texture run failed.' }
    $hardwareResult = Get-Content -LiteralPath $hardwareReport -Raw | ConvertFrom-Json
    if (-not $hardwareResult.passed -or $hardwareResult.frames -ne 120) { throw 'Hardware run did not complete its frame limit.' }
    Write-Output ('Window rendering: ' + $hardwareResult.adapter)
}
$summary = [ordered]@{
    schema_version = 1
    passed = $true
    check = 'Real texture base-level conversion, independent Dolphin pixels and DX11 rendering; no console scene comparison'
    input_name = [IO.Path]::GetFileName($inputFile)
    input_sha256 = (Get-FileHash -LiteralPath $inputFile -Algorithm SHA256).Hash.ToLowerInvariant()
    texture_index = $TextureIndex
    texture_name = $metadata.name
    width = $metadata.width
    height = $metadata.height
    gx_format = $metadata.gx_format
    palette_format = $metadata.palette_format
    transparent_pixels = $metadata.transparent_pixels
    partial_alpha_pixels = $metadata.partial_alpha_pixels
    independent_different_bytes = $oracle.different_bytes
    gpu_mismatched_pixels = $gpu.mismatched_pixels
    hardware_window_checked = [bool]$Hardware
}
[IO.File]::WriteAllText((Join-Path $outputDirectory 'summary.json'),($summary | ConvertTo-Json) + [Environment]::NewLine,(New-Object Text.UTF8Encoding($false)))
Write-Output ('Texture verified: {0}, {1}x{2}; independent pixels and DX11 readback pass.' -f $metadata.name,$metadata.width,$metadata.height)
