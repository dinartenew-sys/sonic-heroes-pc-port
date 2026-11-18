param(
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Release',
    [string]$BuildDirectory,
    [switch]$Hardware
)
$ErrorActionPreference = 'Stop'
$portRoot = Split-Path -Parent $PSScriptRoot
$buildRoot = if ($BuildDirectory) { [IO.Path]::GetFullPath($BuildDirectory) } else { Join-Path $portRoot 'build\win32' }
$scenePath = & (Join-Path $PSScriptRoot 'create-world-scene.ps1') -Configuration $Configuration -BuildDirectory $buildRoot
$directory = Split-Path -Parent $scenePath
$hostBinary = Join-Path $buildRoot ($Configuration + '\HeroesPortHost.exe')
$arguments = @('--scene-self-test', '--scene', ('"' + $scenePath + '"'), '--report', ('"' + (Join-Path $directory 'gpu.json') + '"'), '--capture', ('"' + (Join-Path $directory 'gpu.bmp') + '"'))
$process = Start-Process -FilePath $hostBinary -ArgumentList $arguments -WindowStyle Hidden -PassThru -Wait
if ($process.ExitCode -ne 0) { throw 'Combined world preview GPU check failed.' }
$report = Get-Content -LiteralPath (Join-Path $directory 'gpu.json') -Raw | ConvertFrom-Json
if (-not $report.passed -or $report.scene_objects -ne 54 -or $report.scene_native_worlds -ne 52 -or $report.scene_worlds -ne 2 -or $report.scene_models -ne 0) { throw 'The selected Seaside resource collection was not established.' }
if ($report.unique_texture_uploads -ge $report.texture_bindings -or $report.verified_texture_bytes -gt 128MB) { throw 'Texture sharing or its unique-byte budget was not established.' }
if ($Hardware) {
    $arguments = @('--scene', ('"' + $scenePath + '"'), '--frames', '120', '--report', ('"' + (Join-Path $directory 'hardware.json') + '"'), '--capture', ('"' + (Join-Path $directory 'hardware.bmp') + '"'))
    $process = Start-Process -FilePath $hostBinary -ArgumentList $arguments -WindowStyle Hidden -PassThru -Wait
    if ($process.ExitCode -ne 0) { throw 'Combined world hardware preview failed.' }
    $hardwareReport = Get-Content -LiteralPath (Join-Path $directory 'hardware.json') -Raw | ConvertFrom-Json
    if (-not $hardwareReport.passed -or $hardwareReport.frames -ne 120 -or $hardwareReport.scene_objects -ne 54) { throw 'The bounded hardware collection preview was not established.' }
    Write-Output ('Combined world hardware: ' + $hardwareReport.adapter)
}
Write-Output ('World resource collection verified: {0} entries, {1} vertices, {2} triangles; {3} unique texture uploads for {4} bindings ({5} bytes).' -f $report.scene_objects, $report.model_vertices, $report.model_triangles, $report.unique_texture_uploads, $report.texture_bindings, $report.verified_texture_bytes)
