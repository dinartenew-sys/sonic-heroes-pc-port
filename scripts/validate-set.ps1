param(
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Release',
    [string]$BuildDirectory,
    [string]$InputDirectory
)
$ErrorActionPreference = 'Stop'
$portRoot = Split-Path -Parent $PSScriptRoot
$buildRoot = if ($BuildDirectory) { [IO.Path]::GetFullPath($BuildDirectory) } else { Join-Path $portRoot 'build\win32' }
$inputRoot = if ($InputDirectory) { (Resolve-Path -LiteralPath $InputDirectory).Path } else { Join-Path $portRoot 'orig\G9SE8P\disc\files' }
$inspector = Join-Path $buildRoot ($Configuration + '\HeroesSetInspect.exe')
if (-not (Test-Path -LiteralPath $inspector)) { throw 'Build the Windows SET tools first.' }
$results = @()
foreach ($variant in @('P1', 'P2', 'P3', 'P4', 'P5', 'PB', 'DB')) {
    $name = 's01_' + $variant
    $inputFile = (Resolve-Path -LiteralPath (Join-Path $inputRoot ($name + '.bin'))).Path
    $outputDirectory = Join-Path $portRoot ('build\set-validation\' + $name)
    New-Item -ItemType Directory -Force -Path $outputDirectory | Out-Null
    $dumpPath = Join-Path $outputDirectory 'dump.json'
    $decodeReport = Join-Path $outputDirectory 'decode.json'
    & $inspector --input $inputFile --dump $dumpPath --report $decodeReport | Out-Null
    if ($LASTEXITCODE -ne 0) { throw ('SET decode failed: ' + $name) }
    $oracleReport = Join-Path $outputDirectory 'oracle.json'
    & (Join-Path $PSScriptRoot 'invoke-python.ps1') -ScriptPath (Join-Path $portRoot 'tests\reference_set_oracle.py') -ScriptArguments @('--input', $inputFile, '--port-dump', $dumpPath, '--report', $oracleReport)
    $metadata = Get-Content -LiteralPath $decodeReport -Raw | ConvertFrom-Json
    $oracle = Get-Content -LiteralPath $oracleReport -Raw | ConvertFrom-Json
    if (-not $metadata.passed -or -not $oracle.passed) { throw ('SET comparison failed: ' + $name) }
    $results += [ordered]@{ input_name = $name + '.bin'; object_count = $metadata.object_count; misc_count = $metadata.misc_count; passed = $true }
    Write-Output ('SET verified: {0}, {1} active objects; all source bytes preserved.' -f $name, $metadata.object_count)
}
$summary = [ordered]@{ schema_version = 1; passed = $true; check = 'SET serialization and exact byte preservation; no object behavior'; layouts = $results }
[IO.File]::WriteAllText((Join-Path $portRoot 'build\set-validation\summary.json'), ($summary | ConvertTo-Json -Depth 5) + [Environment]::NewLine, (New-Object Text.UTF8Encoding($false)))
